#include "AppState.h"
#include "SoundSynth.h"
#include "CoverArt.h"
#include "json.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shellapi.h>

#include <filesystem>
#include <fstream>
#include <algorithm>
#include <chrono>
#include <random>
#include <cctype>
#include <thread>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace bd {

static int64_t NowUnixSec() {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

static bool IsSupportedAudioExt(const std::string& ext) {
    std::string e = ext;
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return e == ".wav" || e == ".mp3" || e == ".flac" || e == ".ogg" ||
           e == ".m4a" || e == ".aac" || e == ".wma"  || e == ".mp4" ||
           e == ".mov" || e == ".opus" || e == ".webm";
}

static std::wstring Utf8ToWideLocal(const std::string& s) {
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(sz > 0 ? sz - 1 : 0, L'\0');
    if (sz > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), sz);
    return out;
}

static std::string WideToUtf8Local(const std::wstring& w) {
    if (w.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(sz > 0 ? sz - 1 : 0, '\0');
    if (sz > 1) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out.data(), sz, nullptr, nullptr);
    return out;
}

AppState::AppState(AudioEngine& a, VfxRenderer& v)
    : audio(a), vfx(v) {}

AppState::~AppState() {
    m_stopBgThread.store(true);
    if (m_bgScanThread.joinable()) {
        m_bgScanThread.join();
    }
}

void AppState::markKeyHeld(int vk) {
    if (vk > 0 && vk < 256) m_prevKeyState[vk] = true;
}

int AppState::CapturePressedVk() {
    if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) return -1;

    static const int kCandidateVks[] = {
        // Mouse side buttons
        VK_XBUTTON1, VK_XBUTTON2,
        // Control & navigation keys
        VK_BACK, VK_TAB, VK_RETURN, VK_PAUSE, VK_CAPITAL,
        VK_SPACE, VK_PRIOR, VK_NEXT, VK_END, VK_HOME,
        VK_LEFT, VK_UP, VK_RIGHT, VK_DOWN,
        VK_SNAPSHOT, VK_INSERT, VK_DELETE,
        VK_NUMLOCK, VK_SCROLL,
        // Left/Right modifiers (skip generic dupes)
        VK_LSHIFT, VK_RSHIFT, VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU,
        // OEM punctuation
        VK_OEM_1, VK_OEM_PLUS, VK_OEM_COMMA, VK_OEM_MINUS, VK_OEM_PERIOD,
        VK_OEM_2, VK_OEM_3, VK_OEM_4, VK_OEM_5, VK_OEM_6, VK_OEM_7
    };
    for (int vk : kCandidateVks) {
        if (GetAsyncKeyState(vk) & 0x8000) return vk;
    }
    // 0-9
    for (int vk = '0'; vk <= '9'; ++vk) {
        if (GetAsyncKeyState(vk) & 0x8000) return vk;
    }
    // A-Z
    for (int vk = 'A'; vk <= 'Z'; ++vk) {
        if (GetAsyncKeyState(vk) & 0x8000) return vk;
    }
    // Numpad 0-9, *, +, sep, -, ., /
    for (int vk = VK_NUMPAD0; vk <= VK_DIVIDE; ++vk) {
        if (GetAsyncKeyState(vk) & 0x8000) return vk;
    }
    // F1-F24
    for (int vk = VK_F1; vk <= VK_F24; ++vk) {
        if (GetAsyncKeyState(vk) & 0x8000) return vk;
    }
    return 0;
}

std::string AppState::nextId(const char* prefix) {
    return std::string(prefix) + "_" + std::to_string(NowUnixSec()) + "_" + std::to_string(m_idCounter++);
}

void AppState::initialize(const std::string& appDir) {
    m_appDir = appDir;
    m_dataFile = (fs::path(appDir) / "boomdeck_data.json").string();
    m_soundsDir = (fs::path(appDir) / "sounds").string();

    load();

    // Ensure at least one playlist exists
    if (m_playlists.empty()) {
        Playlist pl;
        pl.id = nextId("pl");
        pl.name = "Meme Bangers";
        pl.createdTimestamp = NowUnixSec();
        m_playlists.push_back(pl);
        m_activePlaylistIdx = 0;
    }

    // Generate starter sound pack if sounds folder is empty and playlist has no sounds
    auto created = EnsureStarterSounds(m_soundsDir);
    if (!created.empty() && m_playlists[0].sounds.empty()) {
        for (const auto& p : created) {
            addSoundFile(p, true);
        }
        // Assign fun default hotkeys F1..F8 to starter sounds!
        for (size_t i = 0; i < m_playlists[0].sounds.size() && i < 8; ++i) {
            m_playlists[0].sounds[i].hotkeyVk = VK_F1 + static_cast<int>(i);
        }
        addToast("Loaded 8 starter sounds (F1-F8) — Drop MP3/WAV/FLAC/OGG anytime!",
                 GetThemePalette(theme).primary, 4.5f);
        save();
    } else {
        // Offload waveform probing & embedded cover art extraction to a background thread
        // so the window opens instantaneously without blocking frame 1!
        struct ScanTask {
            std::string soundId;
            std::string filePath;
            bool needWave = false;
            bool needArt = false;
        };
        std::vector<ScanTask> tasks;
        for (const auto& pl : m_playlists) {
            for (const auto& s : pl.sounds) {
                bool nw = !s.waveformLoaded;
                bool na = s.imagePath.empty();
                if (nw || na) tasks.push_back({s.id, s.filePath, nw, na});
            }
        }
        if (!tasks.empty()) {
            std::string coversDir = (fs::path(m_appDir) / "covers").string();
            m_stopBgThread.store(false);
            if (m_bgScanThread.joinable()) m_bgScanThread.join();
            m_bgScanThread = std::thread([this, tasks = std::move(tasks), coversDir]() {
                for (const auto& t : tasks) {
                    if (m_stopBgThread.load()) break;
                    std::error_code ec;
                    fs::path fp(Utf8ToWideLocal(t.filePath));
                    if (!fs::exists(fp, ec)) continue;

                    BgScanResult res;
                    res.soundId = t.soundId;
                    if (t.needWave) {
                        double dur = 0.0;
                        if (audio.probeFile(t.filePath, dur, res.waveform)) {
                            res.durationSec = dur;
                            res.hasWaveform = true;
                        }
                    }
                    if (m_stopBgThread.load()) break;
                    if (t.needArt) {
                        res.imagePath = ExtractEmbeddedCoverArt(t.filePath, coversDir, t.soundId);
                    }
                    if (res.hasWaveform || !res.imagePath.empty()) {
                        std::lock_guard<std::mutex> lock(m_bgResultsMutex);
                        m_bgResults.push_back(std::move(res));
                    }
                }
            });
        }
    }

    if (checkUpdatesOnStartup) {
        m_updateNotified = false;
        updater.start();
    }
}

void AppState::drainBgScanResults() {
    std::vector<BgScanResult> local;
    {
        std::lock_guard<std::mutex> lock(m_bgResultsMutex);
        if (m_bgResults.empty()) return;
        local.swap(m_bgResults);
    }
    bool foundArt = false;
    for (auto& r : local) {
        if (SoundItem* s = findSoundById(r.soundId)) {
            if (r.hasWaveform && !s->waveformLoaded) {
                if (r.durationSec > 0.0) s->durationSec = r.durationSec;
                s->waveform = std::move(r.waveform);
                s->waveformLoaded = true;
            }
            if (!r.imagePath.empty() && s->imagePath.empty()) {
                s->imagePath = std::move(r.imagePath);
                foundArt = true;
            }
        }
    }
    if (foundArt) {
        dirtySave = true;
        saveCooldown = 0.5f;
    }
}

void AppState::save() {
    try {
        json j;
        j["theme"] = static_cast<int>(savedUserTheme);
        j["vfxIntensity"] = vfxIntensity;
        j["reducedMotion"] = reducedMotion;
        j["screenShakeEnabled"] = screenShakeEnabled;
        j["autoBoostOnMemePreset"] = autoBoostOnMemePreset;
        j["badMicEarrape"] = badMicEarrape;
        j["overlapMode"] = overlapMode;
        j["shuffle"] = shuffle;
        j["repeatMode"] = static_cast<int>(repeatMode);
        j["viewMode"] = static_cast<int>(viewMode);
        j["sortMode"] = static_cast<int>(sortMode);
        j["globalHotkeysEnabled"] = globalHotkeysEnabled;
        j["checkUpdatesOnStartup"] = checkUpdatesOnStartup;
        j["actionHotkeys"] = {
            {"pauseResume",    hkPauseResume},
            {"stopAll",        hkStopAll},
            {"nextSound",      hkNextSound},
            {"prevSound",      hkPrevSound},
            {"muteMic",        hkMuteMic},
            {"toggleVoiceFx",  hkToggleVoiceFx},
            {"toggleMemeBass", hkToggleMemeBass}
        };
        j["activePlaylistIdx"] = m_activePlaylistIdx;

        // Audio state (including selected devices & mute/passthrough toggles!)
        j["routeMode"] = static_cast<int>(audio.getRouteMode());
        j["speakerVol"] = audio.getSpeakerVolume();
        j["speakerMuted"] = audio.isSpeakerMuted();
        j["speakerHearFx"] = audio.getSpeakerHearFx();
        j["micSendVol"] = audio.getMicSendVolume();
        j["micSendMuted"] = audio.isMicSendMuted();
        j["micBoostDb"] = audio.getMicBoostDb();
        j["realMicPassEnabled"] = audio.isRealMicPassEnabled();
        j["realMicFxEnabled"] = audio.isRealMicFxEnabled();
        j["realMicGateDb"] = audio.getRealMicGateDb();
        j["realMicPassVol"] = audio.getRealMicPassVolume();
        j["monitorRealMic"] = audio.isMonitorRealMic();
        j["speakerDeviceName"] = audio.getSpeakerDeviceName();
        j["micOutDeviceName"] = audio.getMicOutputDeviceName();
        j["realMicDeviceName"] = audio.getRealMicInputDeviceName();

        // Stats
        j["stats"] = {
            {"totalPlaysAllTime", stats.totalPlaysAllTime},
            {"totalBassBoostPlays", stats.totalBassBoostPlays},
            {"totalPlaySeconds", stats.totalPlaySeconds},
            {"peakDbEver", stats.peakDbEver},
            {"highestCombo", stats.highestCombo}
        };

        // FX
        FxSettings fx = audio.getFxSettings();
        j["fx"] = {
            {"preset", static_cast<int>(fx.preset)},
            {"enabled", fx.enabled},
            {"subBassDb", fx.subBassDb},
            {"bassDb", fx.bassDb},
            {"midDb", fx.midDb},
            {"trebleDb", fx.trebleDb},
            {"subHarmonic", fx.subHarmonic},
            {"drive", fx.drive},
            {"bitcrush", fx.bitcrush},
            {"reverb", fx.reverb},
            {"bandpass", fx.bandpass},
            {"speed", fx.speed},
            {"clipMode", static_cast<int>(fx.clipMode)}
        };
        j["activeCustomPresetId"] = activeCustomPresetId;

        // Custom saved presets
        json cpArr = json::array();
        for (const auto& cp : customPresets) {
            cpArr.push_back({
                {"id", cp.id},
                {"name", cp.name},
                {"micBoostDb", cp.micBoostDb},
                {"fx", {
                    {"subBassDb", cp.fx.subBassDb},
                    {"bassDb", cp.fx.bassDb},
                    {"midDb", cp.fx.midDb},
                    {"trebleDb", cp.fx.trebleDb},
                    {"subHarmonic", cp.fx.subHarmonic},
                    {"drive", cp.fx.drive},
                    {"bitcrush", cp.fx.bitcrush},
                    {"reverb", cp.fx.reverb},
                    {"bandpass", cp.fx.bandpass},
                    {"speed", cp.fx.speed},
                    {"clipMode", static_cast<int>(cp.fx.clipMode)}
                }}
            });
        }
        j["customPresets"] = cpArr;

        // Playlists
        json pls = json::array();
        for (const auto& pl : m_playlists) {
            json pj;
            pj["id"] = pl.id;
            pj["name"] = pl.name;
            pj["createdTimestamp"] = pl.createdTimestamp;
            json sArr = json::array();
            for (const auto& s : pl.sounds) {
                sArr.push_back({
                    {"id", s.id},
                    {"title", s.title},
                    {"filePath", s.filePath},
                    {"imagePath", s.imagePath},
                    {"durationSec", s.durationSec},
                    {"playCount", s.playCount},
                    {"bassBoostPlays", s.bassBoostPlays},
                    {"customVolume", s.customVolume},
                    {"favorite", s.favorite},
                    {"hotkeyVk", s.hotkeyVk},
                    {"colorTag", s.colorTag},
                    {"addedTimestamp", s.addedTimestamp}
                });
            }
            pj["sounds"] = sArr;
            pls.push_back(pj);
        }
        j["playlists"] = pls;

        std::ofstream out(m_dataFile);
        if (out) {
            out << j.dump(2);
        }
        dirtySave = false;
    } catch (...) {
        // Keep app resilient on any IO glitch
    }
}

void AppState::load() {
    std::ifstream in(m_dataFile);
    if (!in) return;

    try {
        json j;
        in >> j;

        savedUserTheme = static_cast<ThemeId>(j.value("theme", 0));
        theme = savedUserTheme;
        vfxIntensity = j.value("vfxIntensity", 1.0f);
        reducedMotion = j.value("reducedMotion", false);
        screenShakeEnabled = j.value("screenShakeEnabled", true);
        autoBoostOnMemePreset = j.value("autoBoostOnMemePreset", true);
        badMicEarrape = j.value("badMicEarrape", false);
        overlapMode = j.value("overlapMode", true);
        shuffle = j.value("shuffle", false);
        repeatMode = static_cast<RepeatMode>(j.value("repeatMode", 2));
        viewMode = static_cast<ViewMode>(j.value("viewMode", 0));
        sortMode = static_cast<SortMode>(j.value("sortMode", 0));
        globalHotkeysEnabled = j.value("globalHotkeysEnabled", true);
        checkUpdatesOnStartup = j.value("checkUpdatesOnStartup", true);
        if (j.contains("actionHotkeys") && j["actionHotkeys"].is_object()) {
            const auto& ak = j["actionHotkeys"];
            hkPauseResume    = ak.value("pauseResume", 0);
            hkStopAll        = ak.value("stopAll", 0);
            hkNextSound      = ak.value("nextSound", 0);
            hkPrevSound      = ak.value("prevSound", 0);
            hkMuteMic        = ak.value("muteMic", 0);
            hkToggleVoiceFx  = ak.value("toggleVoiceFx", 0);
            hkToggleMemeBass = ak.value("toggleMemeBass", 0);
        }
        m_activePlaylistIdx = j.value("activePlaylistIdx", 0);

        audio.setRouteMode(static_cast<RouteMode>(j.value("routeMode", 2)));
        audio.setSpeakerVolume(j.value("speakerVol", 0.85f));
        audio.setSpeakerMuted(j.value("speakerMuted", false));
        audio.setSpeakerHearFx(j.value("speakerHearFx", true));
        audio.setMicSendVolume(j.value("micSendVol", 1.0f));
        audio.setMicSendMuted(j.value("micSendMuted", false));
        audio.setMicBoostDb(j.value("micBoostDb", 0.0f));
        audio.setRealMicPassEnabled(j.value("realMicPassEnabled", false));
        audio.setRealMicFxEnabled(j.value("realMicFxEnabled", false));
        audio.setRealMicGateDb(j.value("realMicGateDb", -40.0f));
        audio.setRealMicPassVolume(j.value("realMicPassVol", 1.0f));
        audio.setMonitorRealMic(j.value("monitorRealMic", false));

        // Restore saved audio device selections by name
        std::string savedSpk = j.value("speakerDeviceName", "");
        std::string savedMicOut = j.value("micOutDeviceName", "");
        std::string savedRealMic = j.value("realMicDeviceName", "");
        if (!savedSpk.empty()) audio.selectSpeakerByName(savedSpk);
        if (!savedMicOut.empty()) audio.selectMicOutputByName(savedMicOut);
        if (!savedRealMic.empty()) audio.selectRealMicByName(savedRealMic);

        if (j.contains("stats")) {
            auto& st = j["stats"];
            stats.totalPlaysAllTime = st.value("totalPlaysAllTime", 0ULL);
            stats.totalBassBoostPlays = st.value("totalBassBoostPlays", 0ULL);
            stats.totalPlaySeconds = st.value("totalPlaySeconds", 0.0);
            stats.peakDbEver = st.value("peakDbEver", -96.0f);
            stats.highestCombo = st.value("highestCombo", 0u);
        }

        if (j.contains("fx")) {
            auto& fj = j["fx"];
            FxSettings fx;
            fx.preset = static_cast<FxPresetId>(fj.value("preset", 0));
            fx.enabled = fj.value("enabled", true);
            fx.subBassDb = fj.value("subBassDb", 0.0f);
            fx.bassDb = fj.value("bassDb", 0.0f);
            fx.midDb = fj.value("midDb", 0.0f);
            fx.trebleDb = fj.value("trebleDb", 0.0f);
            fx.subHarmonic = fj.value("subHarmonic", 0.0f);
            fx.drive = fj.value("drive", 0.0f);
            fx.bitcrush = fj.value("bitcrush", 0.0f);
            fx.reverb = fj.value("reverb", 0.0f);
            fx.bandpass = fj.value("bandpass", false);
            fx.speed = fj.value("speed", 1.0f);
            fx.clipMode = static_cast<BoostClipMode>(fj.value("clipMode", 1));
            audio.setFxSettings(fx);
        }

        activeCustomPresetId = j.value("activeCustomPresetId", "");
        customPresets.clear();
        if (j.contains("customPresets") && j["customPresets"].is_array()) {
            for (const auto& cpj : j["customPresets"]) {
                CustomFxPreset cp;
                cp.id = cpj.value("id", nextId("cp"));
                cp.name = cpj.value("name", "Custom Preset");
                cp.micBoostDb = cpj.value("micBoostDb", 0.0f);
                if (cpj.contains("fx")) {
                    const auto& fj = cpj["fx"];
                    cp.fx.preset = FxPresetId::Custom;
                    cp.fx.enabled = true;
                    cp.fx.subBassDb = fj.value("subBassDb", 0.0f);
                    cp.fx.bassDb = fj.value("bassDb", 0.0f);
                    cp.fx.midDb = fj.value("midDb", 0.0f);
                    cp.fx.trebleDb = fj.value("trebleDb", 0.0f);
                    cp.fx.subHarmonic = fj.value("subHarmonic", 0.0f);
                    cp.fx.drive = fj.value("drive", 0.0f);
                    cp.fx.bitcrush = fj.value("bitcrush", 0.0f);
                    cp.fx.reverb = fj.value("reverb", 0.0f);
                    cp.fx.bandpass = fj.value("bandpass", false);
                    cp.fx.speed = fj.value("speed", 1.0f);
                    cp.fx.clipMode = static_cast<BoostClipMode>(fj.value("clipMode", 1));
                }
                customPresets.push_back(std::move(cp));
            }
        }

        m_playlists.clear();
        if (j.contains("playlists")) {
            for (const auto& pj : j["playlists"]) {
                Playlist pl;
                pl.id = pj.value("id", nextId("pl"));
                pl.name = pj.value("name", "Playlist");
                pl.createdTimestamp = pj.value("createdTimestamp", NowUnixSec());
                if (pj.contains("sounds")) {
                    for (const auto& sj : pj["sounds"]) {
                        SoundItem s;
                        s.id = sj.value("id", nextId("snd"));
                        s.title = sj.value("title", "Sound");
                        s.filePath = sj.value("filePath", "");
                        s.imagePath = sj.value("imagePath", "");
                        s.durationSec = sj.value("durationSec", 0.0);
                        s.playCount = sj.value("playCount", 0u);
                        s.bassBoostPlays = sj.value("bassBoostPlays", 0u);
                        s.customVolume = sj.value("customVolume", 1.0f);
                        s.favorite = sj.value("favorite", false);
                        s.hotkeyVk = sj.value("hotkeyVk", 0);
                        s.colorTag = sj.value("colorTag", 0);
                        s.addedTimestamp = sj.value("addedTimestamp", NowUnixSec());
                        if (!s.filePath.empty()) {
                            pl.sounds.push_back(std::move(s));
                        }
                    }
                }
                m_playlists.push_back(std::move(pl));
            }
        }
        if (m_activePlaylistIdx < 0 || m_activePlaylistIdx >= static_cast<int>(m_playlists.size())) {
            m_activePlaylistIdx = 0;
        }
    } catch (...) {
        // Ignore corrupt JSON
    }
}

float AppState::getMemeIntensity() const {
    FxSettings fx = audio.getFxSettings();
    if (!fx.enabled) return 0.f;
    float boostFactor = std::clamp((audio.getMicBoostDb() - 10.f) / 34.f, 0.f, 1.f);
    float presetFactor = 0.f;
    switch (fx.preset) {
        case FxPresetId::BassBoost:       presetFactor = 0.28f; break;
        case FxPresetId::BassBoostedMeme: presetFactor = 0.85f; break;
        case FxPresetId::DeepFried:       presetFactor = 1.15f; break;
        case FxPresetId::EarrapeWarning:  presetFactor = 1.35f; break;
        default: break;
    }
    return std::clamp(std::max(presetFactor, boostFactor * 0.8f), 0.f, 1.35f);
}

void AppState::update(float dt) {
    drainBgScanResults();

    // Check GitHub update result once when finished
    if (!m_updateNotified && updater.done()) {
        m_updateNotified = true;
        if (updater.hasUpdate()) {
            updateAvailable = true;
            updateDismissed = false;
            addToast("Update available: " + updater.latestTag(), GetThemePalette(theme).primary, 5.0f);
        } else {
            updateAvailable = false;
        }
    }
    if (updater.installReady() && !requestQuit) {
        save();
        requestQuit = true;
    }

    // Poll audio meters & FFT
    meters = audio.updateMetersAndFft(dt);
    playback = audio.getPlaybackState();

    // Update FPS tracker
    float instFps = (dt > 0.0001f) ? (1.0f / dt) : 60.f;
    fpsSmoothed = fpsSmoothed * 0.9f + instFps * 0.1f;
    frameMsSmoothed = frameMsSmoothed * 0.9f + (dt * 1000.f) * 0.1f;

    // Track total play time
    if (playback.isPlaying && !playback.isPaused) {
        stats.totalPlaySeconds += dt;
    }

    // Track peak dB ever hit (including mic boost!)
    float activePeak = std::max(meters.speakerPeakL, meters.speakerPeakR);
    float micBoostedDb = -96.f;
    if (std::max(meters.micPeakL, meters.micPeakR) > 0.001f) {
        micBoostedDb = LinearToDb(std::max(meters.micPeakL, meters.micPeakR)) + audio.getMicBoostDb();
    }
    float candDb = std::max(LinearToDb(activePeak), micBoostedDb);
    if (candDb > stats.peakDbEver) {
        stats.peakDbEver = std::min(candDb, 60.0f);
    }

    // Auto-advance on track finish
    if (playback.finishedTrackFlag && !overlapMode) {
        if (repeatMode == RepeatMode::RepeatPlaylist || shuffle) {
            playNext(true);
        }
    }

    // Combo decay
    if (comboTimer > 0.f) {
        comboTimer -= dt;
        if (comboTimer <= 0.f) comboCount = 0;
    }
    playCountPopAnim *= std::exp(-dt * 7.5f);

    // Decay per-sound press flash
    for (auto& pl : m_playlists) {
        for (auto& s : pl.sounds) {
            s.pressFlash *= std::exp(-dt * 5.0f);
        }
    }

    // Update VFX renderer
    float effVfx = reducedMotion ? (vfxIntensity * 0.25f) : vfxIntensity;
    vfx.update(dt, lastWindowW, lastWindowH, GetThemePalette(theme),
               meters.bassEnergy, meters.midEnergy, meters.highEnergy, meters.beatPunch,
               getMemeIntensity(), effVfx, screenShakeEnabled && !reducedMotion);

    // Spawn occasional shockwave from center on big bass punch
    if (meters.beatPunch > 0.65f && getMemeIntensity() > 0.5f && effVfx > 0.1f) {
        vfx.spawnShockwave(lastWindowW * 0.5f, lastWindowH * 0.35f,
                           std::min(lastWindowW, lastWindowH) * 0.55f,
                           GetThemePalette(theme).accent, 3.5f);
    }

    // Update toasts
    for (size_t i = 0; i < m_toasts.size(); ) {
        m_toasts[i].life -= dt;
        if (m_toasts[i].life <= 0.f) {
            m_toasts.erase(m_toasts.begin() + i);
        } else {
            ++i;
        }
    }

    // Global hotkeys
    if (globalHotkeysEnabled && !awaitingHotkeyCapture && awaitingActionHotkeyId.empty()) {
        checkGlobalHotkeys();
    }

    // Debounced auto-save
    if (dirtySave) {
        saveCooldown -= dt;
        if (saveCooldown <= 0.f) {
            save();
        }
    }
}

void AppState::checkGlobalHotkeys() {
    bool curDown[256]{};
    bool checked[256]{};
    auto edgePressed = [&](int vk) -> bool {
        if (vk <= 0 || vk >= 256) return false;
        if (!checked[vk]) {
            checked[vk] = true;
            curDown[vk] = (GetAsyncKeyState(vk) & 0x8000) != 0;
        }
        return curDown[vk] && !m_prevKeyState[vk];
    };

    // Global action bindings
    if (edgePressed(hkPauseResume))    togglePauseResume();
    if (edgePressed(hkStopAll))        stopAll();
    if (edgePressed(hkNextSound))      playNext(false);
    if (edgePressed(hkPrevSound))      playPrev();
    if (edgePressed(hkMuteMic))        toggleMuteMic();
    if (edgePressed(hkToggleVoiceFx))  toggleVoiceFx();
    if (edgePressed(hkToggleMemeBass)) toggleMemeBass();

    // Per-sound bindings in active playlist
    if (auto* pl = getActivePlaylist()) {
        for (auto& s : pl->sounds) {
            if (edgePressed(s.hotkeyVk)) {
                playSoundItem(s, lastWindowW * 0.5f, lastWindowH * 0.45f);
            }
        }
    }

    // Commit previous key states once (prevents duplicate-binding clobbering)
    for (int vk = 1; vk < 256; ++vk) {
        m_prevKeyState[vk] = checked[vk] ? curDown[vk] : false;
    }
}

void AppState::togglePauseResume() {
    if (playback.isPlaying) {
        audio.pauseToggle();
        addToast(playback.isPaused ? "Resumed" : "Paused", GetThemePalette(theme).primary, 1.4f);
    } else if (auto* pl = getActivePlaylist(); pl && !pl->sounds.empty()) {
        playSoundItem(pl->sounds[0]);
    }
}

void AppState::toggleMuteMic() {
    bool nxt = !audio.isMicSendMuted();
    audio.setMicSendMuted(nxt);
    addToast(nxt ? "Mic Send Muted" : "Mic Send Live",
             nxt ? GetThemePalette(theme).danger : GetThemePalette(theme).primary, 1.8f);
    dirtySave = true; saveCooldown = 0.25f;
}

void AppState::toggleVoiceFx() {
    bool nxt = !audio.isRealMicFxEnabled();
    audio.setRealMicFxEnabled(nxt);
    if (nxt && !audio.isRealMicPassEnabled()) {
        audio.setRealMicPassEnabled(true);
        if (!audio.isRealMicActive() && audio.getRealMicInputDeviceIndex() >= 0) {
            audio.setRealMicInputDevice(audio.getRealMicInputDeviceIndex());
        }
    }
    addToast(nxt ? "Voice FX ON" : "Voice FX OFF",
             nxt ? Color4{1.f, 0.46f, 0.12f, 1.f} : GetThemePalette(theme).textDim, 1.8f);
    dirtySave = true; saveCooldown = 0.25f;
}

void AppState::toggleMemeBass() {
    FxSettings fx = audio.getFxSettings();
    bool isMeme = (fx.preset == FxPresetId::BassBoostedMeme);
    applyPreset(isMeme ? FxPresetId::Clean : FxPresetId::BassBoostedMeme, true);
}

Playlist* AppState::getActivePlaylist() {
    if (m_playlists.empty()) return nullptr;
    m_activePlaylistIdx = std::clamp(m_activePlaylistIdx, 0, static_cast<int>(m_playlists.size()) - 1);
    return &m_playlists[m_activePlaylistIdx];
}

void AppState::setActivePlaylistIndex(int idx) {
    if (idx >= 0 && idx < static_cast<int>(m_playlists.size())) {
        m_activePlaylistIdx = idx;
        dirtySave = true; saveCooldown = 0.8f;
    }
}

void AppState::createPlaylist(const std::string& name) {
    Playlist pl;
    pl.id = nextId("pl");
    pl.name = name.empty() ? "New Playlist" : name;
    pl.createdTimestamp = NowUnixSec();
    m_playlists.push_back(std::move(pl));
    m_activePlaylistIdx = static_cast<int>(m_playlists.size()) - 1;
    addToast("Created playlist: " + m_playlists.back().name, GetThemePalette(theme).primary);
    dirtySave = true; saveCooldown = 0.4f;
}

void AppState::renameActivePlaylist(const std::string& name) {
    if (auto* pl = getActivePlaylist(); pl && !name.empty()) {
        pl->name = name;
        addToast("Renamed playlist to: " + name, GetThemePalette(theme).primary);
        dirtySave = true; saveCooldown = 0.4f;
    }
}

void AppState::deleteActivePlaylist() {
    if (m_playlists.size() <= 1) {
        addToast("Cannot delete the last playlist!", GetThemePalette(theme).danger);
        return;
    }
    std::string nm = m_playlists[m_activePlaylistIdx].name;
    m_playlists.erase(m_playlists.begin() + m_activePlaylistIdx);
    m_activePlaylistIdx = std::max(0, m_activePlaylistIdx - 1);
    addToast("Deleted playlist: " + nm, GetThemePalette(theme).danger);
    dirtySave = true; saveCooldown = 0.4f;
}

bool AppState::addSoundFile(const std::string& path, bool silent) {
    auto* pl = getActivePlaylist();
    if (!pl) return false;
    fs::path p(Utf8ToWideLocal(path));
    std::error_code ec;
    if (!fs::exists(p, ec)) {
        if (!silent) addToast("File not found: " + WideToUtf8Local(p.filename().wstring()), GetThemePalette(theme).danger, 3.2f);
        return false;
    }
    std::string ext = WideToUtf8Local(p.extension().wstring());
    if (!IsSupportedAudioExt(ext)) {
        if (!silent) addToast("Unsupported format (" + ext + "): " + WideToUtf8Local(p.filename().wstring()), GetThemePalette(theme).danger, 3.5f);
        return false;
    }

    SoundItem item;
    item.id = nextId("snd");
    item.title = WideToUtf8Local(p.stem().wstring());
    item.filePath = WideToUtf8Local(fs::absolute(p, ec).wstring());
    item.addedTimestamp = NowUnixSec();
    item.colorTag = static_cast<int>(pl->sounds.size() % 8);
    if (!audio.probeFile(item.filePath, item.durationSec, item.waveform)) {
        if (!silent) addToast("Could not decode: " + item.title + " (" + ext + ")", GetThemePalette(theme).danger, 4.0f);
        return false;
    }
    item.waveformLoaded = true;

    // Auto-extract embedded cover art (MP3 ID3v2 APIC / FLAC PICTURE / M4A covr)
    std::string coversDir = (fs::path(m_appDir) / "covers").string();
    std::string extractedCover = ExtractEmbeddedCoverArt(item.filePath, coversDir, item.id);
    if (!extractedCover.empty()) {
        item.imagePath = extractedCover;
    }

    pl->sounds.push_back(std::move(item));
    dirtySave = true; saveCooldown = 0.25f;
    if (!silent) {
        addToast("Added to \"" + pl->name + "\": " + pl->sounds.back().title, GetThemePalette(theme).primary, 2.6f);
    }
    return true;
}

int AppState::addSoundFolder(const std::string& folderPath) {
    int count = 0;
    int failed = 0;
    std::error_code ec;
    fs::path root(Utf8ToWideLocal(folderPath));
    for (const auto& entry : fs::recursive_directory_iterator(root, ec)) {
        if (entry.is_regular_file(ec) && IsSupportedAudioExt(WideToUtf8Local(entry.path().extension().wstring()))) {
            if (addSoundFile(WideToUtf8Local(entry.path().wstring()), true)) {
                ++count;
            } else {
                ++failed;
            }
        }
    }
    if (count > 0) {
        std::string msg = "Imported " + std::to_string(count) + " sound(s)";
        if (auto* pl = getActivePlaylist()) msg += " into \"" + pl->name + "\"";
        if (failed > 0) msg += " (" + std::to_string(failed) + " failed)";
        addToast(msg, GetThemePalette(theme).primary, 3.5f);
    } else if (failed > 0) {
        addToast("Found " + std::to_string(failed) + " audio file(s), but failed to decode them.",
                 GetThemePalette(theme).danger, 4.0f);
    } else {
        addToast("No supported audio files found in that folder.",
                 GetThemePalette(theme).danger, 3.2f);
    }
    return count;
}

void AppState::removeSound(const std::string& soundId) {
    auto* pl = getActivePlaylist();
    if (!pl) return;
    auto it = std::find_if(pl->sounds.begin(), pl->sounds.end(),
                           [&](const SoundItem& s) { return s.id == soundId; });
    if (it != pl->sounds.end()) {
        std::string title = it->title;
        pl->sounds.erase(it);
        addToast("Removed: " + title, GetThemePalette(theme).textDim);
        dirtySave = true; saveCooldown = 0.4f;
    }
}

void AppState::moveSound(int fromIdx, int toIdx) {
    auto* pl = getActivePlaylist();
    if (!pl) return;
    if (fromIdx < 0 || fromIdx >= static_cast<int>(pl->sounds.size())) return;
    if (toIdx < 0 || toIdx >= static_cast<int>(pl->sounds.size()) || fromIdx == toIdx) return;
    SoundItem item = std::move(pl->sounds[fromIdx]);
    pl->sounds.erase(pl->sounds.begin() + fromIdx);
    pl->sounds.insert(pl->sounds.begin() + toIdx, std::move(item));
    dirtySave = true; saveCooldown = 0.5f;
}

SoundItem* AppState::findSoundById(const std::string& id, Playlist** outPl) {
    for (auto& pl : m_playlists) {
        for (auto& s : pl.sounds) {
            if (s.id == id) {
                if (outPl) *outPl = &pl;
                return &s;
            }
        }
    }
    return nullptr;
}

void AppState::playSoundItem(SoundItem& item, float spawnX, float spawnY) {
    bool loopOne = (repeatMode == RepeatMode::RepeatOne);
    audio.playSound(item, overlapMode, loopOne);

    // Stats & fun combo tracking
    item.playCount++;
    item.pressFlash = 1.0f;
    stats.totalPlaysAllTime++;
    playCountPopAnim = 1.0f;

    FxSettings fx = audio.getFxSettings();
    bool isMeme = (fx.preset == FxPresetId::BassBoostedMeme ||
                   fx.preset == FxPresetId::DeepFried ||
                   fx.preset == FxPresetId::EarrapeWarning ||
                   audio.getMicBoostDb() >= 24.f);
    if (isMeme) {
        item.bassBoostPlays++;
        stats.totalBassBoostPlays++;
    }

    comboCount++;
    comboTimer = 2.6f;
    if (comboCount > stats.highestCombo) stats.highestCombo = comboCount;

    m_playHistory.push_back(item.id);
    if (m_playHistory.size() > 50) m_playHistory.erase(m_playHistory.begin());

    // VFX fireworks!
    if (spawnX < 0.f) spawnX = lastWindowW * 0.5f;
    if (spawnY < 0.f) spawnY = lastWindowH * 0.45f;
    Color4 tagCol = isMeme ? Color4{1.f, 0.35f, 0.08f, 1.f} : GetSoundTagColor(item.colorTag);
    vfx.spawnPadBurst(spawnX, spawnY, tagCol, isMeme ? 36 : 22, isMeme ? 1.35f : 1.0f);
    if (isMeme) {
        vfx.spawnMemeFlash(0.45f);
        vfx.spawnFloatingText(spawnX, spawnY - 24.f,
                              fx.preset == FxPresetId::DeepFried ? "FRIED!!" : "BOOM!!",
                              Color4{1.f, 0.72f, 0.12f, 1.f}, 1.25f);
    }
    if (comboCount >= 3) {
        std::string label = "COMBO x" + std::to_string(comboCount) + "!";
        Color4 col = (comboCount >= 10) ? Color4{1.f, 0.85f, 0.1f, 1.f} : GetThemePalette(theme).accent;
        vfx.spawnFloatingText(spawnX, spawnY - 54.f, label, col, 1.05f + std::min(0.4f, comboCount * 0.03f));
    }

    dirtySave = true; saveCooldown = 1.5f;
}

void AppState::playSoundById(const std::string& id) {
    if (auto* s = findSoundById(id)) {
        playSoundItem(*s, lastWindowW * 0.5f, lastWindowH * 0.32f);
    }
}

void AppState::playNext(bool fromAutoEnd) {
    auto* pl = getActivePlaylist();
    if (!pl || pl->sounds.empty()) return;

    int curIdx = -1;
    for (size_t i = 0; i < pl->sounds.size(); ++i) {
        if (pl->sounds[i].id == playback.activeSoundId) {
            curIdx = static_cast<int>(i);
            break;
        }
    }

    int nextIdx = 0;
    if (shuffle && pl->sounds.size() > 1) {
        static std::mt19937 rng{std::random_device{}()};
        std::uniform_int_distribution<int> dist(0, static_cast<int>(pl->sounds.size()) - 1);
        do { nextIdx = dist(rng); } while (nextIdx == curIdx);
    } else {
        nextIdx = (curIdx + 1) % static_cast<int>(pl->sounds.size());
        if (fromAutoEnd && repeatMode == RepeatMode::Off && nextIdx == 0 && curIdx >= 0) {
            return;
        }
    }
    bool prevOverlap = overlapMode;
    overlapMode = false;
    playSoundItem(pl->sounds[nextIdx], lastWindowW * 0.5f, lastWindowH * 0.32f);
    overlapMode = prevOverlap;
}

void AppState::playPrev() {
    auto* pl = getActivePlaylist();
    if (!pl || pl->sounds.empty()) return;

    int curIdx = 0;
    for (size_t i = 0; i < pl->sounds.size(); ++i) {
        if (pl->sounds[i].id == playback.activeSoundId) {
            curIdx = static_cast<int>(i);
            break;
        }
    }
    int prevIdx = (curIdx - 1 + static_cast<int>(pl->sounds.size())) % static_cast<int>(pl->sounds.size());
    bool prevOverlap = overlapMode;
    overlapMode = false;
    playSoundItem(pl->sounds[prevIdx], lastWindowW * 0.5f, lastWindowH * 0.32f);
    overlapMode = prevOverlap;
}

void AppState::stopAll() {
    audio.stopAll();
    vfx.spawnShockwave(lastWindowW * 0.5f, lastWindowH * 0.5f, 380.f, GetThemePalette(theme).danger, 3.0f);
    addToast("Stopped all sounds", GetThemePalette(theme).danger, 1.8f);
}

const char* AppState::GetPresetName(FxPresetId id) {
    switch (id) {
        case FxPresetId::Clean:           return "Clean";
        case FxPresetId::BassBoost:       return "Bass Boost";
        case FxPresetId::BassBoostedMeme: return "BASS BOOSTED MEME";
        case FxPresetId::DeepFried:       return "DEEP FRIED";
        case FxPresetId::Megaphone:       return "Megaphone";
        case FxPresetId::Nightcore:       return "Nightcore";
        case FxPresetId::SlowedReverb:    return "Slowed + Reverb";
        case FxPresetId::EarrapeWarning:  return "EARRAPE +45dB";
        case FxPresetId::Custom:          return "Custom";
        case FxPresetId::BadMic:          return "Bad Mic";
    }
    return "Custom";
}

FxSettings AppState::GetPresetSettings(FxPresetId id) {
    FxSettings fx;
    fx.preset = id;
    fx.enabled = true;
    switch (id) {
        case FxPresetId::Clean:
            fx.clipMode = BoostClipMode::Limiter;
            break;
        case FxPresetId::BassBoost:
            fx.subBassDb = 11.0f;
            fx.bassDb    = 8.5f;
            fx.midDb     = -1.5f;
            fx.trebleDb  = 2.0f;
            fx.drive     = 0.12f;
            fx.clipMode  = BoostClipMode::Saturate;
            break;
        case FxPresetId::BassBoostedMeme:
            // Loud, punchy, earth-shaking bass-boosted meme sound (keeps audible presence so it ACTUALLY hits loud!)
            fx.subBassDb   = 20.0f;
            fx.bassDb      = 17.5f;
            fx.midDb       = 1.5f;
            fx.trebleDb    = 6.5f;
            fx.subHarmonic = 1.05f;
            fx.drive       = 0.62f;
            fx.clipMode    = BoostClipMode::HardClip;
            break;
        case FxPresetId::DeepFried:
            fx.subBassDb   = 26.0f;
            fx.bassDb      = 22.0f;
            fx.midDb       = 8.0f;
            fx.trebleDb    = 10.0f;
            fx.subHarmonic = 1.45f;
            fx.drive       = 0.92f;
            fx.bitcrush    = 0.62f;
            fx.clipMode    = BoostClipMode::HardClip;
            break;
        case FxPresetId::Megaphone:
            fx.bandpass = true;
            fx.midDb    = 7.0f;
            fx.drive    = 0.42f;
            fx.clipMode = BoostClipMode::Saturate;
            break;
        case FxPresetId::Nightcore:
            fx.trebleDb = 3.5f;
            fx.bassDb   = 3.0f;
            fx.speed    = 1.26f;
            fx.clipMode = BoostClipMode::Limiter;
            break;
        case FxPresetId::SlowedReverb:
            fx.subBassDb = 5.0f;
            fx.trebleDb  = -2.0f;
            fx.reverb    = 0.58f;
            fx.speed     = 0.80f;
            fx.clipMode  = BoostClipMode::Limiter;
            break;
        case FxPresetId::EarrapeWarning:
            fx.subBassDb   = 28.0f;
            fx.bassDb      = 24.0f;
            fx.midDb       = 12.0f;
            fx.trebleDb    = 12.0f;
            fx.subHarmonic = 1.65f;
            fx.drive       = 1.0f;
            fx.bitcrush    = 0.45f;
            fx.clipMode    = BoostClipMode::HardClip;
            break;
        case FxPresetId::BadMic:
            // Classic cheap/broken headset mic: tinny bandpass + heavy bitcrush + crunch (NOT loud/earrape!)
            fx.bandpass  = true;
            fx.subBassDb = -10.0f;
            fx.bassDb    = -8.0f;
            fx.midDb     = 9.0f;
            fx.trebleDb  = -6.0f;
            fx.drive     = 0.32f;
            fx.bitcrush  = 0.72f;
            fx.clipMode  = BoostClipMode::Saturate;
            break;
        default:
            break;
    }
    return fx;
}

void AppState::applyPreset(FxPresetId id, bool triggerVfx) {
    activeCustomPresetId.clear();
    FxSettings fx = GetPresetSettings(id);
    audio.setFxSettings(fx);

    if (id == FxPresetId::BassBoostedMeme) {
        if (autoBoostOnMemePreset) audio.setMicBoostDb(32.0f);
        theme = ThemeId::InfernoMeme;
        if (triggerVfx) {
            vfx.spawnMemeFlash(0.95f);
            vfx.spawnPadBurst(lastWindowW * 0.5f, lastWindowH * 0.4f, {1.f, 0.35f, 0.05f, 1.f}, 55, 1.65f);
            vfx.spawnFloatingText(lastWindowW * 0.5f, lastWindowH * 0.32f,
                                  "BASS BOOSTED MEME ACTIVATED!", {1.f, 0.78f, 0.12f, 1.f}, 1.55f);
        }
        addToast("BASS BOOSTED MEME ON! (Mic Boost +32 dB)", {1.f, 0.42f, 0.08f, 1.f}, 3.5f);
    } else if (id == FxPresetId::DeepFried) {
        if (autoBoostOnMemePreset) audio.setMicBoostDb(40.0f);
        theme = ThemeId::InfernoMeme;
        if (triggerVfx) {
            vfx.spawnMemeFlash(1.25f);
            vfx.spawnPadBurst(lastWindowW * 0.5f, lastWindowH * 0.4f, {1.f, 0.12f, 0.25f, 1.f}, 70, 1.85f);
            vfx.spawnFloatingText(lastWindowW * 0.5f, lastWindowH * 0.32f,
                                  "DEEP FRIED +40 dB!!", {1.f, 0.25f, 0.20f, 1.f}, 1.65f);
        }
        addToast("DEEP FRIED MODE! (Mic Boost +40 dB)", {1.f, 0.20f, 0.20f, 1.f}, 3.5f);
    } else if (id == FxPresetId::EarrapeWarning) {
        audio.setMicBoostDb(45.0f);
        theme = ThemeId::InfernoMeme;
        if (triggerVfx) {
            vfx.spawnMemeFlash(1.45f);
            vfx.spawnFloatingText(lastWindowW * 0.5f, lastWindowH * 0.32f,
                                  "NUCLEAR +45 dB!!", {1.f, 0.05f, 0.15f, 1.f}, 1.8f);
        }
        addToast("WARNING: EARRAPE +45 dB HARD CLIP ACTIVE!", {1.f, 0.1f, 0.1f, 1.f}, 4.0f);
    } else if (id == FxPresetId::BadMic) {
        if (badMicEarrape) {
            fx.subBassDb = 22.0f;
            fx.bassDb    = 18.0f;
            fx.midDb     = 16.0f;
            fx.drive     = 1.0f;
            fx.bitcrush  = 0.85f;
            fx.clipMode  = BoostClipMode::HardClip;
            audio.setFxSettings(fx);
            audio.setMicBoostDb(44.0f);
            theme = ThemeId::InfernoMeme;
            if (triggerVfx) {
                vfx.spawnMemeFlash(1.35f);
                vfx.spawnFloatingText(lastWindowW * 0.5f, lastWindowH * 0.32f,
                                      "BAD MIC EARRAPE +44 dB!!", {1.f, 0.12f, 0.15f, 1.f}, 1.7f);
            }
            addToast("BAD MIC EARRAPE +44 dB ACTIVE!", {1.f, 0.12f, 0.15f, 1.f}, 3.6f);
        } else {
            audio.setMicBoostDb(6.0f);
            theme = savedUserTheme;
            addToast("Bad Mic ON (lo-fi potato quality)", GetThemePalette(theme).accent, 2.5f);
        }
    } else if (id == FxPresetId::Clean) {
        audio.setMicBoostDb(0.0f);
        theme = savedUserTheme;
        addToast("FX Reset to Clean", GetThemePalette(theme).primary, 2.0f);
    } else {
        theme = savedUserTheme;
        addToast(std::string("Preset: ") + GetPresetName(id), GetThemePalette(theme).primary, 2.2f);
    }

    dirtySave = true; saveCooldown = 0.6f;
}

void AppState::saveCustomPreset(const std::string& rawName) {
    // Trim whitespace
    std::string name = rawName;
    while (!name.empty() && std::isspace((unsigned char)name.front())) name.erase(name.begin());
    while (!name.empty() && std::isspace((unsigned char)name.back())) name.pop_back();
    if (name.empty()) {
        addToast("Enter a preset name first!", GetThemePalette(theme).danger, 2.2f);
        return;
    }

    FxSettings curFx = audio.getFxSettings();
    curFx.preset = FxPresetId::Custom;
    curFx.enabled = true;
    float curBoost = audio.getMicBoostDb();

    // Update existing preset if same name (case-insensitive)
    std::string lowerNew = name;
    std::transform(lowerNew.begin(), lowerNew.end(), lowerNew.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    for (auto& cp : customPresets) {
        std::string lowerEx = cp.name;
        std::transform(lowerEx.begin(), lowerEx.end(), lowerEx.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (lowerEx == lowerNew) {
            cp.name = name;
            cp.fx = curFx;
            cp.micBoostDb = curBoost;
            activeCustomPresetId = cp.id;
            audio.setFxSettings(curFx);
            dirtySave = true; saveCooldown = 0.2f;
            addToast("Updated preset: " + name, GetThemePalette(theme).primary, 2.4f);
            return;
        }
    }

    CustomFxPreset cp;
    cp.id = nextId("cp");
    cp.name = name;
    cp.fx = curFx;
    cp.micBoostDb = curBoost;
    activeCustomPresetId = cp.id;
    customPresets.push_back(std::move(cp));
    audio.setFxSettings(curFx);
    dirtySave = true; saveCooldown = 0.2f;
    addToast("Saved custom preset: " + name, GetThemePalette(theme).primary, 2.6f);
}

void AppState::applyCustomPreset(const std::string& id, bool triggerVfx) {
    for (const auto& cp : customPresets) {
        if (cp.id == id) {
            FxSettings fx = cp.fx;
            fx.preset = FxPresetId::Custom;
            fx.enabled = true;
            audio.setFxSettings(fx);
            audio.setMicBoostDb(cp.micBoostDb);
            activeCustomPresetId = cp.id;
            if (cp.micBoostDb >= 28.f || fx.subBassDb >= 18.f) {
                if (triggerVfx) vfx.spawnMemeFlash(0.65f);
            }
            dirtySave = true; saveCooldown = 0.3f;
            addToast("Loaded preset: " + cp.name + " (+" + std::to_string((int)std::round(cp.micBoostDb)) + " dB)",
                     GetThemePalette(theme).accent, 2.4f);
            return;
        }
    }
}

void AppState::deleteCustomPreset(const std::string& id) {
    auto it = std::find_if(customPresets.begin(), customPresets.end(),
                           [&](const CustomFxPreset& cp) { return cp.id == id; });
    if (it != customPresets.end()) {
        std::string nm = it->name;
        if (activeCustomPresetId == id) activeCustomPresetId.clear();
        customPresets.erase(it);
        dirtySave = true; saveCooldown = 0.2f;
        addToast("Deleted preset: " + nm, GetThemePalette(theme).textDim, 2.0f);
    }
}

std::string AppState::getActivePresetDisplayName() const {
    if (!activeCustomPresetId.empty()) {
        for (const auto& cp : customPresets) {
            if (cp.id == activeCustomPresetId) return cp.name;
        }
    }
    return GetPresetName(audio.getFxSettings().preset);
}

void AppState::addToast(const std::string& text, const Color4& color, float duration) {
    ToastMessage t;
    t.text = text;
    t.color = color;
    t.life = t.maxLife = duration;
    m_toasts.push_back(std::move(t));
    if (m_toasts.size() > 6) m_toasts.erase(m_toasts.begin());
}

int AppState::getTotalSoundCount() const {
    int total = 0;
    for (const auto& pl : m_playlists) total += static_cast<int>(pl.sounds.size());
    return total;
}

uint64_t AppState::getPlaylistTotalPlays() const {
    if (m_playlists.empty()) return 0;
    uint64_t sum = 0;
    for (const auto& s : m_playlists[m_activePlaylistIdx].sounds) sum += s.playCount;
    return sum;
}

double AppState::getPlaylistTotalDuration() const {
    if (m_playlists.empty()) return 0.0;
    double sum = 0.0;
    for (const auto& s : m_playlists[m_activePlaylistIdx].sounds) sum += s.durationSec;
    return sum;
}

const SoundItem* AppState::getMostPlayedInPlaylist() const {
    if (m_playlists.empty()) return nullptr;
    const SoundItem* best = nullptr;
    for (const auto& s : m_playlists[m_activePlaylistIdx].sounds) {
        if (s.playCount > 0 && (!best || s.playCount > best->playCount)) {
            best = &s;
        }
    }
    return best;
}

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(sz > 0 ? sz - 1 : 0, '\0');
    if (sz > 1) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, out.data(), sz, nullptr, nullptr);
    return out;
}

void AppState::openAddFilesDialog(HWND hwnd) {
    wchar_t fileBuf[32768]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"Audio Files (*.wav;*.mp3;*.flac;*.ogg;*.m4a;*.aac;*.wma;*.mp4;*.opus;*.webm)\0*.wav;*.mp3;*.flac;*.ogg;*.m4a;*.aac;*.wma;*.mp4;*.opus;*.webm\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = 32768;
    ofn.Flags = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle = L"Add Sounds / Music to BoomDeck";

    if (GetOpenFileNameW(&ofn)) {
        wchar_t* p = fileBuf;
        std::wstring first = p;
        p += first.size() + 1;
        int added = 0;
        int failed = 0;
        if (*p == L'\0') {
            if (addSoundFile(WideToUtf8Local(first), false)) ++added;
            else ++failed;
        } else {
            while (*p != L'\0') {
                std::wstring fn = p;
                p += fn.size() + 1;
                std::wstring full = first;
                if (!full.empty() && full.back() != L'\\' && full.back() != L'/') full += L'\\';
                full += fn;
                if (addSoundFile(WideToUtf8Local(full), false)) ++added;
                else ++failed;
            }
        }
        if (added > 1) {
            std::string msg = "Added " + std::to_string(added) + " sounds";
            if (auto* pl = getActivePlaylist()) msg += " to \"" + pl->name + "\"";
            if (failed > 0) msg += " (" + std::to_string(failed) + " failed)";
            addToast(msg, GetThemePalette(theme).primary, 3.2f);
        }
    }
}

void AppState::openAddFolderDialog(HWND hwnd) {
    IFileOpenDialog* pfd = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&pfd)))) {
        DWORD opts = 0;
        pfd->GetOptions(&opts);
        pfd->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        pfd->SetTitle(L"Select Folder of Sounds / Music");
        if (SUCCEEDED(pfd->Show(hwnd))) {
            IShellItem* psi = nullptr;
            if (SUCCEEDED(pfd->GetResult(&psi))) {
                PWSTR pathW = nullptr;
                if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &pathW))) {
                    addSoundFolder(WideToUtf8(pathW));
                    CoTaskMemFree(pathW);
                }
                psi->Release();
            }
        }
        pfd->Release();
    }
}

static bool IsSupportedImageExt(const std::string& ext) {
    std::string e = ext;
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".bmp" || e == ".gif" || e == ".tga";
}

bool AppState::openPickImageDialog(HWND hwnd, std::string& outPath) {
    wchar_t fileBuf[MAX_PATH * 2]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"Image Files (*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tga)\0*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tga\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle = L"Choose Cover Image for Sound Card";

    if (GetOpenFileNameW(&ofn)) {
        outPath = WideToUtf8(fileBuf);
        return true;
    }
    return false;
}

bool AppState::setSoundImage(const std::string& soundId, const std::string& imagePath) {
    SoundItem* item = findSoundById(soundId);
    if (!item) return false;
    if (imagePath.empty()) {
        item->imagePath.clear();
        dirtySave = true; saveCooldown = 0.4f;
        addToast("Cleared card image", GetThemePalette(theme).textDim, 1.8f);
        return true;
    }
    fs::path p(Utf8ToWideLocal(imagePath));
    std::error_code ec;
    if (!fs::exists(p, ec) || !IsSupportedImageExt(WideToUtf8Local(p.extension().wstring()))) {
        addToast("Unsupported image file (use PNG/JPG/BMP/GIF/TGA)", GetThemePalette(theme).danger, 2.8f);
        return false;
    }
    std::string full = WideToUtf8Local(fs::absolute(p, ec).wstring());
    images.invalidate(full);
    item->imagePath = full;
    dirtySave = true; saveCooldown = 0.4f;
    addToast("Updated image for: " + item->title, GetThemePalette(theme).primary, 2.2f);
    return true;
}

std::string AppState::findLocalVbCableInstaller() const {
    const fs::path candidates[] = {
        fs::path(m_appDir) / ".." / "tools" / "vbcable" / "extracted" / "VBCABLE_Setup_x64.exe",
        fs::path(m_appDir) / "tools" / "vbcable" / "extracted" / "VBCABLE_Setup_x64.exe",
        fs::path(m_appDir) / "vbcable" / "VBCABLE_Setup_x64.exe"
    };
    for (const auto& c : candidates) {
        if (fs::exists(c)) return fs::absolute(c).string();
    }
    return {};
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(sz > 0 ? sz - 1 : 0, L'\0');
    if (sz > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), sz);
    return out;
}

void AppState::launchVbCableInstaller() {
    std::string localExe = findLocalVbCableInstaller();
    if (!localExe.empty()) {
        std::wstring exeW = Utf8ToWide(localExe);
        std::wstring dirW = fs::path(exeW).parent_path().wstring();
        std::thread([exeW, dirW]() {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            ShellExecuteW(nullptr, L"runas", exeW.c_str(), nullptr, dirW.c_str(), SW_SHOWNORMAL);
            CoUninitialize();
        }).detach();
        addToast("Launched VB-CABLE installer — click Yes, Install Driver, then Refresh!",
                 GetThemePalette(theme).primary, 4.5f);
    } else {
        std::thread([]() {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            ShellExecuteW(nullptr, L"open", L"https://vb-audio.com/Cable/", nullptr, nullptr, SW_SHOWNORMAL);
            CoUninitialize();
        }).detach();
        addToast("Opened vb-audio.com/Cable in your browser!", GetThemePalette(theme).primary, 3.0f);
    }
}

void AppState::openSoundsFolder() {
    std::wstring dirW = Utf8ToWideLocal(m_soundsDir);
    std::error_code ec;
    fs::create_directories(fs::path(dirW), ec);
    ShellExecuteW(nullptr, L"open", dirW.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void AppState::openUrl(const std::string& url) {
    if (url.empty()) return;
    std::wstring urlW = Utf8ToWide(url);
    std::thread([urlW]() {
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        ShellExecuteW(nullptr, L"open", urlW.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        CoUninitialize();
    }).detach();
}

void AppState::checkForUpdatesNow() {
    m_updateNotified = false;
    updateDismissed = false;
    updater.start();
}

} // namespace bd
