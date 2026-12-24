#pragma once

#include "Types.h"
#include "DspProcessor.h"
#include <memory>
#include <mutex>
#include <atomic>
#include <string>
#include <vector>

struct ma_context;
struct ma_device;

namespace bd {

struct DecodedClip {
    std::string filePath;
    std::vector<float> pcm; // interleaved stereo at kSampleRate
    size_t frameCount = 0;
    double durationSec = 0.0;
};

struct ActiveVoice {
    std::shared_ptr<DecodedClip> clip;
    std::string soundId;
    std::string title;
    double cursor = 0.0;       // fractional frame cursor for pitch/speed
    float volume = 1.0f;
    bool paused = false;
    bool loop = false;
    bool fadeOut = false;
    float fadeGain = 1.0f;
    bool isPrimary = false;    // tracked by seek slider
};

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    bool initialize();
    void shutdown();

    void refreshDevices();
    const std::vector<AudioDeviceInfo>& getPlaybackDevices() const { return m_playbackDevices; }
    const std::vector<AudioDeviceInfo>& getCaptureDevices() const { return m_captureDevices; }

    bool setSpeakerDevice(int deviceIndex);
    bool setMicOutputDevice(int deviceIndex);
    bool setRealMicInputDevice(int deviceIndex);
    bool selectSpeakerByName(const std::string& name);
    bool selectMicOutputByName(const std::string& name);
    bool selectRealMicByName(const std::string& name);

    int getSpeakerDeviceIndex() const { return m_speakerIdx; }
    int getMicOutputDeviceIndex() const { return m_micOutIdx; }
    int getRealMicInputDeviceIndex() const { return m_realMicInIdx; }
    std::string getSpeakerDeviceName() const;
    std::string getMicOutputDeviceName() const;
    std::string getRealMicInputDeviceName() const;

    bool isMicOutputActive() const { return m_micOutActive.load(); }
    bool isRealMicActive() const { return m_realMicActive.load(); }
    bool hasVirtualCableDetected() const { return m_virtualCableDetected; }
    const std::string& getLastError() const { return m_lastError; }

    // Decoding & metadata helpers
    std::shared_ptr<DecodedClip> loadClip(const std::string& path);
    bool probeFile(const std::string& path, double& outDurationSec, std::vector<float>& outWaveform);

    // Transport
    void playSound(const SoundItem& item, bool overlapMode, bool loopOne);
    void stopAll();
    void pauseToggle();
    void seek(double positionSec);
    PlaybackState getPlaybackState();

    // Parameters (thread-safe)
    void setRouteMode(RouteMode mode);
    RouteMode getRouteMode() const { return static_cast<RouteMode>(m_routeMode.load()); }

    void setSpeakerVolume(float vol) { m_speakerVol.store(std::clamp(vol, 0.f, 2.f)); }
    float getSpeakerVolume() const { return m_speakerVol.load(); }
    void setSpeakerMuted(bool m) { m_speakerMuted.store(m); }
    bool isSpeakerMuted() const { return m_speakerMuted.load(); }
    void setSpeakerHearFx(bool h) { m_speakerHearFx.store(h); }
    bool getSpeakerHearFx() const { return m_speakerHearFx.load(); }

    void setMicSendVolume(float vol) { m_micSendVol.store(std::clamp(vol, 0.f, 2.f)); }
    float getMicSendVolume() const { return m_micSendVol.load(); }
    void setMicSendMuted(bool m) { m_micSendMuted.store(m); }
    bool isMicSendMuted() const { return m_micSendMuted.load(); }

    void setMicBoostDb(float db) { m_micBoostDb.store(std::clamp(db, 0.f, 48.f)); }
    float getMicBoostDb() const { return m_micBoostDb.load(); }

    void setRealMicPassEnabled(bool e) { m_realMicPassEnabled.store(e); }
    bool isRealMicPassEnabled() const { return m_realMicPassEnabled.load(); }
    void setRealMicFxEnabled(bool e);
    bool isRealMicFxEnabled() const { return m_realMicFxEnabled.load(); }
    void setRealMicGateDb(float db) { m_realMicGateDb.store(std::clamp(db, -70.f, -15.f)); }
    float getRealMicGateDb() const { return m_realMicGateDb.load(); }
    void setRealMicPassVolume(float v) { m_realMicPassVol.store(std::clamp(v, 0.f, 3.f)); }
    float getRealMicPassVolume() const { return m_realMicPassVol.load(); }
    void setMonitorRealMic(bool m) { m_monitorRealMic.store(m); }
    bool isMonitorRealMic() const { return m_monitorRealMic.load(); }

    void setFxSettings(const FxSettings& fx);
    FxSettings getFxSettings();

    void setLoopActiveVoice(bool loop);

    // UI Metering & FFT (call once per frame from UI thread)
    MeterSnapshot updateMetersAndFft(float dt);

    // Called internally by miniaudio callbacks
    void onSpeakerCallback(float* output, uint32_t frameCount);
    void onMicOutputCallback(float* output, uint32_t frameCount);
    void onRealMicCaptureCallback(const float* input, uint32_t frameCount);

private:
    bool openSpeakerDevice(int idx);
    bool openMicOutputDevice(int idx);
    bool openRealMicInputDevice(int idx);
    void closeDevice(ma_device*& dev);

    std::unique_ptr<ma_context> m_context;
    ma_device* m_speakerDev = nullptr;
    ma_device* m_micOutDev = nullptr;
    ma_device* m_realMicInDev = nullptr;

    std::vector<AudioDeviceInfo> m_playbackDevices;
    std::vector<AudioDeviceInfo> m_captureDevices;
    // Keep raw ma_device_info blobs via opaque storage in cpp
    struct RawDevices;
    std::unique_ptr<RawDevices> m_rawDevices;

    int m_speakerIdx = -1;
    int m_micOutIdx = -1;
    int m_realMicInIdx = -1;
    bool m_virtualCableDetected = false;
    std::string m_lastError;

    std::atomic<bool> m_micOutActive{false};
    std::atomic<bool> m_realMicActive{false};

    // Controls
    std::atomic<int> m_routeMode{static_cast<int>(RouteMode::Both)};
    std::atomic<float> m_speakerVol{0.85f};
    std::atomic<bool> m_speakerMuted{false};
    std::atomic<bool> m_speakerHearFx{true};

    std::atomic<float> m_micSendVol{1.0f};
    std::atomic<bool> m_micSendMuted{false};
    std::atomic<float> m_micBoostDb{0.0f};

    std::atomic<bool> m_realMicPassEnabled{false};
    std::atomic<bool> m_realMicFxEnabled{false};
    std::atomic<float> m_realMicGateDb{-40.0f};
    std::atomic<float> m_realMicPassVol{1.0f};
    std::atomic<bool> m_monitorRealMic{false};

    // Voices & DSP
    std::mutex m_voiceMutex;
    std::vector<ActiveVoice> m_voices;
    std::vector<std::shared_ptr<DecodedClip>> m_clipCache;
    std::mutex m_cacheMutex;

    std::mutex m_fxMutex;
    FxSettings m_fxSettings;
    DspChain m_dspSpeaker;
    DspChain m_dspMic;
    DspChain m_dspRealMic;
    DspChain m_dspRealMicMon;
    NoiseGate m_voiceGate;
    NoiseGate m_voiceMonGate;
    float m_micLimiterEnv = 1.0f;
    float m_realMicLimiterEnv = 1.0f;
    float m_realMicMonLimEnv = 1.0f;
    float m_spkLimiterEnv = 1.0f;

    // Cross-device lock-free ring buffers (stereo interleaved)
    SpscRingBuffer m_micBusRing{32768};
    SpscRingBuffer m_realMicRing{16384};
    SpscRingBuffer m_realMicMonRing{16384};
    SpscRingBuffer m_fftRing{8192};

    // Finished notification
    std::mutex m_finishMutex;
    bool m_finishedFlag = false;
    std::string m_finishedSoundId;

    // Metering atomics (audio thread writes max/rms, UI thread reads & decays)
    std::atomic<float> m_spkPeakL{0.f}, m_spkPeakR{0.f};
    std::atomic<float> m_spkRmsL{0.f},  m_spkRmsR{0.f};
    std::atomic<bool>  m_spkClip{false};
    std::atomic<float> m_micPeakL{0.f}, m_micPeakR{0.f};
    std::atomic<float> m_micRmsL{0.f},  m_micRmsR{0.f};
    std::atomic<bool>  m_micClip{false};
    std::atomic<float> m_realMicPeak{0.f};

    // UI-thread smoothed meters & FFT state
    MeterSnapshot m_smoothedMeters;
    std::array<float, kFftSize> m_fftTimeBuf{};
    int m_fftWritePos = 0;
    float m_prevBassEnergy = 0.f;
    float m_beatCooldown = 0.f;
};

} // namespace bd
