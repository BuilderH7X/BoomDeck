#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <array>
#include <cmath>
#include <algorithm>

namespace bd {

inline constexpr const char* kAppVersion = "1.5.1";

constexpr int kSampleRate = 48000;
constexpr int kChannels = 2;
constexpr int kFftSize = 1024;
constexpr int kSpectrumBars = 64;
constexpr int kWaveformPeaks = 200;

enum class RouteMode : int {
    SpeakerOnly = 0,
    MicOnly     = 1,
    Both        = 2
};

enum class RepeatMode : int {
    Off            = 0,
    RepeatOne      = 1,
    RepeatPlaylist = 2
};

enum class BoostClipMode : int {
    Limiter  = 0,
    Saturate = 1,
    HardClip = 2
};

enum class ViewMode : int {
    Grid = 0,
    List = 1
};

enum class SortMode : int {
    CustomOrder = 0,
    NameAsc     = 1,
    DurationAsc = 2,
    MostPlayed  = 3,
    Newest      = 4
};

enum class ThemeId : int {
    CyberNeon     = 0,
    InfernoMeme   = 1,
    Vaporwave     = 2,
    EmeraldMatrix = 3,
    IceAurora     = 4
};

enum class FxPresetId : int {
    Clean           = 0,
    BassBoost       = 1,
    BassBoostedMeme = 2,
    DeepFried       = 3,
    Megaphone       = 4,
    Nightcore       = 5,
    SlowedReverb    = 6,
    EarrapeWarning  = 7,
    Custom          = 8,
    BadMic          = 9
};

struct Color4 {
    float r = 1.f, g = 1.f, b = 1.f, a = 1.f;
    Color4() = default;
    Color4(float r_, float g_, float b_, float a_ = 1.f) : r(r_), g(g_), b(b_), a(a_) {}
    static Color4 Lerp(const Color4& a, const Color4& b, float t) {
        t = std::clamp(t, 0.f, 1.f);
        return {
            a.r + (b.r - a.r) * t,
            a.g + (b.g - a.g) * t,
            a.b + (b.b - a.b) * t,
            a.a + (b.a - a.a) * t
        };
    }
};

struct ThemePalette {
    const char* name;
    Color4 bgDeep;
    Color4 bgMid;
    Color4 primary;
    Color4 secondary;
    Color4 accent;
    Color4 danger;
    Color4 panelBg;
    Color4 textMain;
    Color4 textDim;
};

struct FxSettings {
    FxPresetId preset = FxPresetId::Clean;
    bool enabled = true;

    // EQ gains in dB
    float subBassDb = 0.0f;    // 60 Hz low shelf
    float bassDb    = 0.0f;    // 145 Hz peaking
    float midDb     = 0.0f;    // 900 Hz peaking
    float trebleDb  = 0.0f;    // 6000 Hz high shelf

    // Special meme processors
    float subHarmonic = 0.0f;  // 0..2.0 octave-down rumble
    float drive       = 0.0f;  // 0..1.0 waveshaper overdrive
    float bitcrush    = 0.0f;  // 0..1.0 sample-rate & bit reduction
    float reverb      = 0.0f;  // 0..1.0 algorithmic reverb mix
    bool  bandpass    = false; // megaphone/radio bandpass 450..3200Hz
    float speed       = 1.0f;  // 0.5..2.0 playback speed/pitch

    // Clipping behavior for Mic Boost stage
    BoostClipMode clipMode = BoostClipMode::Saturate;
};

struct CustomFxPreset {
    std::string id;
    std::string name;
    FxSettings fx;
    float micBoostDb = 0.0f;
};

struct AudioDeviceInfo {
    std::string id;        // stable UTF-8 string representation of ma_device_id
    std::string name;
    bool isDefault = false;
    bool isVirtualCable = false;
    int deviceIndex = -1;
};

struct SoundItem {
    std::string id;
    std::string title;
    std::string filePath;
    std::string imagePath;      // optional custom card cover image (PNG/JPG/BMP/GIF/TGA)
    double durationSec = 0.0;
    uint32_t playCount = 0;
    uint32_t bassBoostPlays = 0;
    float customVolume = 1.0f;  // 0..2.0
    bool favorite = false;
    int hotkeyVk = 0;           // Win32 virtual key code (0 = none)
    int colorTag = 0;           // 0..7 neon tag palette
    int64_t addedTimestamp = 0;
    std::vector<float> waveform; // cached kWaveformPeaks values in 0..1
    bool waveformLoaded = false;

    // Runtime-only animation state
    float hoverAnim = 0.0f;
    float pressFlash = 0.0f;
    float coverFade = 0.0f;
};

struct Playlist {
    std::string id;
    std::string name;
    std::vector<SoundItem> sounds;
    int64_t createdTimestamp = 0;
};

struct GlobalStats {
    uint64_t totalPlaysAllTime = 0;
    uint64_t totalBassBoostPlays = 0;
    double totalPlaySeconds = 0.0;
    float peakDbEver = -96.0f;
    uint32_t highestCombo = 0;
};

struct MeterSnapshot {
    float speakerPeakL = 0.f;
    float speakerPeakR = 0.f;
    float speakerRmsL  = 0.f;
    float speakerRmsR  = 0.f;
    bool  speakerClip  = false;

    float micPeakL = 0.f;
    float micPeakR = 0.f;
    float micRmsL  = 0.f;
    float micRmsR  = 0.f;
    bool  micClip  = false;

    float realMicPeak = 0.f;

    float bassEnergy = 0.f;   // 0..1+ normalized
    float midEnergy  = 0.f;
    float highEnergy = 0.f;
    float beatPunch  = 0.f;   // transient hit 0..1

    std::array<float, kSpectrumBars> spectrum{};
    std::array<float, 128> oscilloscope{};
};

struct PlaybackState {
    bool isPlaying = false;
    bool isPaused  = false;
    int activeVoiceCount = 0;
    double positionSec = 0.0;
    double durationSec = 0.0;
    std::string activeSoundId;
    std::string activeTitle;
    bool finishedTrackFlag = false;
    std::string finishedSoundId;
};

struct ToastMessage {
    std::string text;
    Color4 color;
    float life = 0.0f;
    float maxLife = 3.0f;
};

inline float DbToLinear(float db) {
    if (db <= -90.0f) return 0.0f;
    return std::pow(10.0f, db / 20.0f);
}

inline float LinearToDb(float lin) {
    if (lin <= 0.00001f) return -96.0f;
    return 20.0f * std::log10(lin);
}

inline std::string FormatDuration(double sec) {
    if (sec < 0.0) sec = 0.0;
    int total = static_cast<int>(std::floor(sec));
    int mins = total / 60;
    int secs = total % 60;
    char buf[32];
    if (mins >= 60) {
        int hrs = mins / 60;
        mins %= 60;
        snprintf(buf, sizeof(buf), "%d:%02d:%02d", hrs, mins, secs);
    } else {
        snprintf(buf, sizeof(buf), "%d:%02d", mins, secs);
    }
    return buf;
}

inline std::string FormatDurationPrecise(double sec) {
    if (sec < 0.0) sec = 0.0;
    int mins = static_cast<int>(sec) / 60;
    double rem = sec - mins * 60.0;
    char buf[32];
    snprintf(buf, sizeof(buf), "%d:%04.1f", mins, rem);
    return buf;
}

inline const char* VkToShortName(int vk) {
    if (vk == 0) return "";
    switch (vk) {
        case 0x05: return "X1";
        case 0x06: return "X2";
        case 0x08: return "Bksp";
        case 0x09: return "Tab";
        case 0x0D: return "Enter";
        case 0x13: return "Pause";
        case 0x14: return "Caps";
        case 0x20: return "Space";
        case 0x21: return "PgUp";
        case 0x22: return "PgDn";
        case 0x23: return "End";
        case 0x24: return "Home";
        case 0x25: return "Left";
        case 0x26: return "Up";
        case 0x27: return "Right";
        case 0x28: return "Down";
        case 0x2C: return "PrtSc";
        case 0x2D: return "Ins";
        case 0x2E: return "Del";
        case 0x60: return "Num0";  case 0x61: return "Num1";  case 0x62: return "Num2";
        case 0x63: return "Num3";  case 0x64: return "Num4";  case 0x65: return "Num5";
        case 0x66: return "Num6";  case 0x67: return "Num7";  case 0x68: return "Num8";
        case 0x69: return "Num9";
        case 0x6A: return "Num*";  case 0x6B: return "Num+";  case 0x6C: return "NumSep";
        case 0x6D: return "Num-";  case 0x6E: return "Num.";  case 0x6F: return "Num/";
        case 0x70: return "F1";    case 0x71: return "F2";    case 0x72: return "F3";
        case 0x73: return "F4";    case 0x74: return "F5";    case 0x75: return "F6";
        case 0x76: return "F7";    case 0x77: return "F8";    case 0x78: return "F9";
        case 0x79: return "F10";   case 0x7A: return "F11";   case 0x7B: return "F12";
        case 0x7C: return "F13";   case 0x7D: return "F14";   case 0x7E: return "F15";
        case 0x7F: return "F16";   case 0x80: return "F17";   case 0x81: return "F18";
        case 0x82: return "F19";   case 0x83: return "F20";   case 0x84: return "F21";
        case 0x85: return "F22";   case 0x86: return "F23";   case 0x87: return "F24";
        case 0x90: return "NumLk";
        case 0x91: return "ScrLk";
        case 0xA0: return "LShift"; case 0xA1: return "RShift";
        case 0xA2: return "LCtrl";  case 0xA3: return "RCtrl";
        case 0xA4: return "LAlt";   case 0xA5: return "RAlt";
        case 0xBA: return ";";     case 0xBB: return "=";     case 0xBC: return ",";
        case 0xBD: return "-";     case 0xBE: return ".";     case 0xBF: return "/";
        case 0xC0: return "`";     case 0xDB: return "[";     case 0xDC: return "\\";
        case 0xDD: return "]";     case 0xDE: return "'";
        default: break;
    }
    static char buf[8];
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        snprintf(buf, sizeof(buf), "%c", vk);
        return buf;
    }
    snprintf(buf, sizeof(buf), "K%d", vk);
    return buf;
}

inline const ThemePalette& GetThemePalette(ThemeId id) {
    static const ThemePalette kThemes[] = {
        // Cyber Neon
        {
            "Cyber Neon",
            {0.03f, 0.04f, 0.09f, 1.f},
            {0.08f, 0.04f, 0.16f, 1.f},
            {0.00f, 0.90f, 1.00f, 1.f}, // cyan
            {0.68f, 0.25f, 1.00f, 1.f}, // violet
            {1.00f, 0.20f, 0.65f, 1.f}, // hot pink
            {1.00f, 0.22f, 0.28f, 1.f},
            {0.05f, 0.06f, 0.13f, 0.78f},
            {0.94f, 0.96f, 1.00f, 1.f},
            {0.58f, 0.64f, 0.80f, 1.f}
        },
        // Inferno Meme (Bass Boosted)
        {
            "Inferno Meme",
            {0.09f, 0.02f, 0.02f, 1.f},
            {0.20f, 0.04f, 0.01f, 1.f},
            {1.00f, 0.36f, 0.08f, 1.f}, // fiery orange
            {1.00f, 0.10f, 0.24f, 1.f}, // crimson
            {1.00f, 0.82f, 0.10f, 1.f}, // gold
            {1.00f, 0.15f, 0.15f, 1.f},
            {0.10f, 0.03f, 0.04f, 0.80f},
            {1.00f, 0.95f, 0.90f, 1.f},
            {0.82f, 0.60f, 0.52f, 1.f}
        },
        // Vaporwave
        {
            "Vaporwave",
            {0.06f, 0.02f, 0.12f, 1.f},
            {0.18f, 0.04f, 0.22f, 1.f},
            {1.00f, 0.35f, 0.78f, 1.f}, // neon magenta
            {0.28f, 0.88f, 0.96f, 1.f}, // turquoise
            {1.00f, 0.75f, 0.25f, 1.f}, // sunset amber
            {1.00f, 0.25f, 0.35f, 1.f},
            {0.09f, 0.03f, 0.14f, 0.78f},
            {0.98f, 0.92f, 1.00f, 1.f},
            {0.72f, 0.58f, 0.82f, 1.f}
        },
        // Emerald Matrix
        {
            "Emerald Matrix",
            {0.01f, 0.06f, 0.04f, 1.f},
            {0.03f, 0.13f, 0.08f, 1.f},
            {0.10f, 1.00f, 0.55f, 1.f}, // neon mint
            {0.00f, 0.75f, 0.85f, 1.f}, // teal
            {0.78f, 1.00f, 0.15f, 1.f}, // lime
            {1.00f, 0.28f, 0.24f, 1.f},
            {0.02f, 0.08f, 0.05f, 0.80f},
            {0.91f, 1.00f, 0.95f, 1.f},
            {0.50f, 0.75f, 0.62f, 1.f}
        },
        // Ice Aurora
        {
            "Ice Aurora",
            {0.02f, 0.05f, 0.10f, 1.f},
            {0.04f, 0.12f, 0.20f, 1.f},
            {0.35f, 0.82f, 1.00f, 1.f}, // ice blue
            {0.25f, 0.98f, 0.80f, 1.f}, // aurora teal
            {0.72f, 0.55f, 1.00f, 1.f}, // periwinkle
            {1.00f, 0.30f, 0.40f, 1.f},
            {0.03f, 0.07f, 0.13f, 0.78f},
            {0.93f, 0.98f, 1.00f, 1.f},
            {0.58f, 0.72f, 0.85f, 1.f}
        }
    };
    int idx = static_cast<int>(id);
    if (idx < 0 || idx >= 5) idx = 0;
    return kThemes[idx];
}

inline Color4 GetSoundTagColor(int idx) {
    static const Color4 kTags[8] = {
        {0.00f, 0.88f, 1.00f, 1.f}, // cyan
        {1.00f, 0.24f, 0.62f, 1.f}, // hot pink
        {0.68f, 0.30f, 1.00f, 1.f}, // purple
        {1.00f, 0.42f, 0.12f, 1.f}, // orange
        {0.18f, 0.98f, 0.56f, 1.f}, // mint
        {1.00f, 0.84f, 0.16f, 1.f}, // gold
        {1.00f, 0.18f, 0.26f, 1.f}, // crimson
        {0.36f, 0.64f, 1.00f, 1.f}, // royal blue
    };
    return kTags[((idx % 8) + 8) % 8];
}

} // namespace bd
