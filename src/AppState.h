#pragma once

#include "Types.h"
#include "AudioEngine.h"
#include "VfxRenderer.h"
#include "ImageCache.h"
#include "UpdateChecker.h"
#include <string>
#include <vector>
#include <deque>
#include <cstdint>
#include <thread>
#include <mutex>
#include <atomic>

struct HWND__;
typedef HWND__* HWND;

namespace bd {

class AppState {
public:
    AppState(AudioEngine& audio, VfxRenderer& vfx);
    ~AppState();

    void initialize(const std::string& appDir);
    void save();
    void load();

    void update(float dt);

    // Playlists
    std::vector<Playlist>& getPlaylists() { return m_playlists; }
    Playlist* getActivePlaylist();
    int getActivePlaylistIndex() const { return m_activePlaylistIdx; }
    void setActivePlaylistIndex(int idx);
    void createPlaylist(const std::string& name);
    void renameActivePlaylist(const std::string& name);
    void deleteActivePlaylist();

    // Sounds
    bool addSoundFile(const std::string& path, bool silent = false);
    int  addSoundFolder(const std::string& folderPath);
    void removeSound(const std::string& soundId);
    void moveSound(int fromIdx, int toIdx);
    SoundItem* findSoundById(const std::string& id, Playlist** outPl = nullptr);

    // Playback actions
    void playSoundItem(SoundItem& item, float spawnX = -1.f, float spawnY = -1.f);
    void playSoundById(const std::string& id);
    void playNext(bool fromAutoEnd = false);
    void playPrev();
    void stopAll();
    void togglePauseResume();
    void toggleMuteMic();
    void toggleVoiceFx();
    void toggleMemeBass();
    void markKeyHeld(int vk);
    static int CapturePressedVk();

    // Presets
    void applyPreset(FxPresetId id, bool triggerVfx = true);
    void saveCustomPreset(const std::string& name);
    void applyCustomPreset(const std::string& id, bool triggerVfx = true);
    void deleteCustomPreset(const std::string& id);
    std::string getActivePresetDisplayName() const;
    static FxSettings GetPresetSettings(FxPresetId id);
    static const char* GetPresetName(FxPresetId id);

    std::vector<CustomFxPreset> customPresets;
    std::string activeCustomPresetId;

    // Native file/folder dialogs
    void openAddFilesDialog(HWND hwnd);
    void openAddFolderDialog(HWND hwnd);
    bool openPickImageDialog(HWND hwnd, std::string& outPath);
    bool setSoundImage(const std::string& soundId, const std::string& imagePath);

    // Toasts
    void addToast(const std::string& text, const Color4& color, float duration = 2.8f);
    std::vector<ToastMessage>& getToasts() { return m_toasts; }

    // Fun stats helpers
    int getTotalSoundCount() const;
    uint64_t getPlaylistTotalPlays() const;
    double getPlaylistTotalDuration() const;
    const SoundItem* getMostPlayedInPlaylist() const;
    float getMemeIntensity() const;

    // UI/App settings
    ThemeId theme = ThemeId::CyberNeon;
    ThemeId savedUserTheme = ThemeId::CyberNeon;
    float vfxIntensity = 1.0f;
    bool reducedMotion = false;
    bool screenShakeEnabled = true;
    bool autoBoostOnMemePreset = true;
    bool badMicEarrape = false;
    bool overlapMode = true;
    bool shuffle = false;
    RepeatMode repeatMode = RepeatMode::RepeatPlaylist;
    ViewMode viewMode = ViewMode::Grid;
    SortMode sortMode = SortMode::CustomOrder;
    bool favoritesOnly = false;
    bool globalHotkeysEnabled = true;
    bool checkUpdatesOnStartup = true;
    bool updateAvailable = false;
    bool updateDismissed = false;
    bool showUpdateModal = false;
    bool requestQuit = false;
    int hkPauseResume = 0;
    int hkStopAll = 0;
    int hkNextSound = 0;
    int hkPrevSound = 0;
    int hkMuteMic = 0;
    int hkToggleVoiceFx = 0;
    int hkToggleMemeBass = 0;
    char searchQuery[128]{};

    // Modals & popups
    bool showStatsModal = false;
    bool showVirtualCableModal = false;
    bool showFxFineTune = true;
    bool showNewPlaylistPopup = false;
    bool showRenamePlaylistPopup = false;
    std::string editingSoundId;       // for hotkey/volume/tag modal
    bool awaitingHotkeyCapture = false;
    std::string awaitingActionHotkeyId; // for Settings -> Keybindings capture
    bool dragOverlayActive = false;

    // Live runtime state
    MeterSnapshot meters;
    PlaybackState playback;
    GlobalStats stats;
    uint32_t comboCount = 0;
    float comboTimer = 0.f;
    float playCountPopAnim = 0.f;
    float fpsSmoothed = 60.f;
    float frameMsSmoothed = 16.6f;
    bool dirtySave = false;
    float saveCooldown = 0.f;
    float lastWindowW = 1360.f;
    float lastWindowH = 820.f;

    // Helpers for local bundled VB-CABLE installer & QOL
    std::string findLocalVbCableInstaller() const;
    void launchVbCableInstaller();
    void openSoundsFolder();
    void openUrl(const std::string& url);
    void checkForUpdatesNow();
    const std::string& getAppDir() const { return m_appDir; }
    const std::string& getSoundsDir() const { return m_soundsDir; }

    AudioEngine& audio;
    VfxRenderer& vfx;
    ImageCache images;
    UpdateChecker updater;

private:
    std::string m_appDir;
    std::string m_dataFile;
    std::string m_soundsDir;
    std::vector<Playlist> m_playlists;
    int m_activePlaylistIdx = 0;
    std::vector<std::string> m_playHistory;
    std::vector<ToastMessage> m_toasts;
    uint64_t m_idCounter = 1;
    std::string nextId(const char* prefix);
    void checkGlobalHotkeys();
    void drainBgScanResults();
    bool m_prevKeyState[256]{};
    bool m_updateNotified = false;

    struct BgScanResult {
        std::string soundId;
        double durationSec = 0.0;
        std::vector<float> waveform;
        bool hasWaveform = false;
        std::string imagePath;
    };
    std::atomic<bool> m_stopBgThread{false};
    std::thread m_bgScanThread;
    std::mutex m_bgResultsMutex;
    std::vector<BgScanResult> m_bgResults;
};

} // namespace bd
