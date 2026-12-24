#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>

#define MINIAUDIO_IMPLEMENTATION
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#include "miniaudio.h"
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include "AudioEngine.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace bd {

struct AudioEngine::RawDevices {
    std::vector<ma_device_info> playback;
    std::vector<ma_device_info> capture;
};

static bool ContainsInsensitive(const std::string& haystack, const char* needle) {
    std::string h = haystack;
    std::string n = needle;
    std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return h.find(n) != std::string::npos;
}

static bool IsVirtualCableName(const std::string& name) {
    return ContainsInsensitive(name, "cable input") ||
           ContainsInsensitive(name, "vb-audio") ||
           ContainsInsensitive(name, "virtual audio") ||
           ContainsInsensitive(name, "voicemeeter") ||
           ContainsInsensitive(name, "virtual cable") ||
           ContainsInsensitive(name, "soundpad");
}

static int PickBestVirtualCable(const std::vector<AudioDeviceInfo>& devices) {
    int fallback = -1;
    for (const auto& d : devices) {
        if (!d.isVirtualCable) continue;
        // Prefer standard stereo "CABLE Input" or "Speakers (VB-Audio Virtual Cable)" over "16 Ch"
        if (!ContainsInsensitive(d.name, "16 ch")) {
            return d.deviceIndex;
        }
        if (fallback < 0) fallback = d.deviceIndex;
    }
    return fallback;
}

static void SpeakerDataCallback(ma_device* pDevice, void* pOutput, const void* /*pInput*/, ma_uint32 frameCount) {
    auto* engine = static_cast<AudioEngine*>(pDevice->pUserData);
    if (engine && pOutput) {
        engine->onSpeakerCallback(static_cast<float*>(pOutput), frameCount);
    }
}

static void MicOutDataCallback(ma_device* pDevice, void* pOutput, const void* /*pInput*/, ma_uint32 frameCount) {
    auto* engine = static_cast<AudioEngine*>(pDevice->pUserData);
    if (engine && pOutput) {
        engine->onMicOutputCallback(static_cast<float*>(pOutput), frameCount);
    }
}

static void RealMicCaptureCallback(ma_device* pDevice, void* /*pOutput*/, const void* pInput, ma_uint32 frameCount) {
    auto* engine = static_cast<AudioEngine*>(pDevice->pUserData);
    if (engine && pInput) {
        engine->onRealMicCaptureCallback(static_cast<const float*>(pInput), frameCount);
    }
}

AudioEngine::AudioEngine()
    : m_context(std::make_unique<ma_context>())
    , m_rawDevices(std::make_unique<RawDevices>()) {
    m_dspSpeaker.prepare(kSampleRate);
    m_dspMic.prepare(kSampleRate);
    m_dspRealMic.prepare(kSampleRate);
    m_dspRealMicMon.prepare(kSampleRate);
}

AudioEngine::~AudioEngine() {
    shutdown();
}

bool AudioEngine::initialize() {
    ma_context_config ctxConfig = ma_context_config_init();
    if (ma_context_init(nullptr, 0, &ctxConfig, m_context.get()) != MA_SUCCESS) {
        m_lastError = "Failed to initialize WASAPI audio context.";
        return false;
    }

    refreshDevices();

    // Auto-select default speaker
    int defaultSpk = -1;
    for (const auto& d : m_playbackDevices) {
        if (d.isDefault) { defaultSpk = d.deviceIndex; break; }
    }
    if (defaultSpk < 0 && !m_playbackDevices.empty()) defaultSpk = 0;
    if (defaultSpk >= 0) openSpeakerDevice(defaultSpk);

    // Auto-select best stereo virtual cable if found
    int virtIdx = PickBestVirtualCable(m_playbackDevices);
    if (virtIdx >= 0) {
        openMicOutputDevice(virtIdx);
    }

    // Auto-select default real mic (but passthrough defaults OFF until user enables)
    int defMic = -1;
    for (const auto& d : m_captureDevices) {
        if (d.isDefault && !ContainsInsensitive(d.name, "cable output")) {
            defMic = d.deviceIndex;
            break;
        }
    }
    if (defMic < 0 && !m_captureDevices.empty()) defMic = 0;
    m_realMicInIdx = defMic;

    return true;
}

void AudioEngine::shutdown() {
    closeDevice(m_speakerDev);
    closeDevice(m_micOutDev);
    closeDevice(m_realMicInDev);
    if (m_context) {
        ma_context_uninit(m_context.get());
    }
}

void AudioEngine::closeDevice(ma_device*& dev) {
    if (dev) {
        ma_device_stop(dev);
        ma_device_uninit(dev);
        delete dev;
        dev = nullptr;
    }
}

void AudioEngine::refreshDevices() {
    // Remember currently selected device names so indices stay valid after refresh!
    std::string prevSpkName, prevMicOutName, prevRealMicName;
    if (m_speakerIdx >= 0 && m_speakerIdx < (int)m_playbackDevices.size())
        prevSpkName = m_playbackDevices[m_speakerIdx].name;
    if (m_micOutIdx >= 0 && m_micOutIdx < (int)m_playbackDevices.size())
        prevMicOutName = m_playbackDevices[m_micOutIdx].name;
    if (m_realMicInIdx >= 0 && m_realMicInIdx < (int)m_captureDevices.size())
        prevRealMicName = m_captureDevices[m_realMicInIdx].name;

    m_playbackDevices.clear();
    m_captureDevices.clear();
    m_rawDevices->playback.clear();
    m_rawDevices->capture.clear();
    m_virtualCableDetected = false;

    ma_device_info* pPlayInfos = nullptr;
    ma_uint32 playCount = 0;
    ma_device_info* pCapInfos = nullptr;
    ma_uint32 capCount = 0;

    if (ma_context_get_devices(m_context.get(), &pPlayInfos, &playCount, &pCapInfos, &capCount) == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < playCount; ++i) {
            m_rawDevices->playback.push_back(pPlayInfos[i]);
            AudioDeviceInfo info;
            info.name = pPlayInfos[i].name;
            info.id = std::to_string(i) + ":" + info.name;
            info.isDefault = pPlayInfos[i].isDefault != 0;
            info.isVirtualCable = IsVirtualCableName(info.name);
            info.deviceIndex = static_cast<int>(i);
            if (info.isVirtualCable) m_virtualCableDetected = true;
            m_playbackDevices.push_back(info);
        }
        for (ma_uint32 i = 0; i < capCount; ++i) {
            m_rawDevices->capture.push_back(pCapInfos[i]);
            AudioDeviceInfo info;
            info.name = pCapInfos[i].name;
            info.id = std::to_string(i) + ":" + info.name;
            info.isDefault = pCapInfos[i].isDefault != 0;
            info.isVirtualCable = IsVirtualCableName(info.name);
            info.deviceIndex = static_cast<int>(i);
            m_captureDevices.push_back(info);
        }
    }

    // Re-match selected indices by name
    m_speakerIdx = -1;
    m_micOutIdx = -1;
    m_realMicInIdx = -1;
    for (const auto& d : m_playbackDevices) {
        if (!prevSpkName.empty() && d.name == prevSpkName) m_speakerIdx = d.deviceIndex;
        if (!prevMicOutName.empty() && d.name == prevMicOutName) m_micOutIdx = d.deviceIndex;
    }
    for (const auto& d : m_captureDevices) {
        if (!prevRealMicName.empty() && d.name == prevRealMicName) m_realMicInIdx = d.deviceIndex;
    }
    // Auto-select best stereo virtual cable if newly installed and nothing selected yet
    if (m_micOutIdx < 0) {
        int virtIdx = PickBestVirtualCable(m_playbackDevices);
        if (virtIdx >= 0) {
            openMicOutputDevice(virtIdx);
        }
    }
}

bool AudioEngine::openSpeakerDevice(int idx) {
    closeDevice(m_speakerDev);
    if (idx < 0 || idx >= static_cast<int>(m_rawDevices->playback.size())) {
        m_speakerIdx = -1;
        return false;
    }

    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.pDeviceID = &m_rawDevices->playback[idx].id;
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = kChannels;
    cfg.sampleRate = kSampleRate;
    cfg.periodSizeInFrames = 256; // ultra-low latency (~5.3ms!)
    cfg.dataCallback = SpeakerDataCallback;
    cfg.pUserData = this;

    auto* dev = new ma_device();
    if (ma_device_init(m_context.get(), &cfg, dev) != MA_SUCCESS) {
        delete dev;
        m_lastError = "Could not open speaker device: " + m_playbackDevices[idx].name;
        return false;
    }
    if (ma_device_start(dev) != MA_SUCCESS) {
        ma_device_uninit(dev);
        delete dev;
        m_lastError = "Could not start speaker device.";
        return false;
    }
    m_speakerDev = dev;
    m_speakerIdx = idx;
    m_lastError.clear();
    return true;
}

bool AudioEngine::openMicOutputDevice(int idx) {
    closeDevice(m_micOutDev);
    m_micOutActive.store(false);
    m_micBusRing.clear();

    if (idx < 0 || idx >= static_cast<int>(m_rawDevices->playback.size())) {
        m_micOutIdx = -1;
        return false;
    }

    // Avoid opening exact same endpoint as speaker (would double-play on same speaker)
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.pDeviceID = &m_rawDevices->playback[idx].id;
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = kChannels;
    cfg.sampleRate = kSampleRate;
    cfg.periodSizeInFrames = 256;
    cfg.dataCallback = MicOutDataCallback;
    cfg.pUserData = this;

    auto* dev = new ma_device();
    if (ma_device_init(m_context.get(), &cfg, dev) != MA_SUCCESS) {
        delete dev;
        m_lastError = "Could not open mic output device: " + m_playbackDevices[idx].name;
        return false;
    }
    if (ma_device_start(dev) != MA_SUCCESS) {
        ma_device_uninit(dev);
        delete dev;
        m_lastError = "Could not start mic output device.";
        return false;
    }
    m_micOutDev = dev;
    m_micOutIdx = idx;
    m_micOutActive.store(true);
    m_lastError.clear();
    return true;
}

bool AudioEngine::openRealMicInputDevice(int idx) {
    closeDevice(m_realMicInDev);
    m_realMicActive.store(false);
    m_realMicRing.clear();
    m_realMicMonRing.clear();

    if (idx < 0 || idx >= static_cast<int>(m_rawDevices->capture.size())) {
        m_realMicInIdx = -1;
        return false;
    }

    ma_device_config cfg = ma_device_config_init(ma_device_type_capture);
    cfg.capture.pDeviceID = &m_rawDevices->capture[idx].id;
    cfg.capture.format = ma_format_f32;
    cfg.capture.channels = kChannels;
    cfg.sampleRate = kSampleRate;
    cfg.periodSizeInFrames = 256;
    cfg.dataCallback = RealMicCaptureCallback;
    cfg.pUserData = this;

    auto* dev = new ma_device();
    if (ma_device_init(m_context.get(), &cfg, dev) != MA_SUCCESS) {
        delete dev;
        m_lastError = "Could not open microphone input: " + m_captureDevices[idx].name;
        return false;
    }
    if (ma_device_start(dev) != MA_SUCCESS) {
        ma_device_uninit(dev);
        delete dev;
        m_lastError = "Could not start microphone input.";
        return false;
    }
    m_realMicInDev = dev;
    m_realMicInIdx = idx;
    m_realMicActive.store(true);
    m_lastError.clear();
    return true;
}

bool AudioEngine::setSpeakerDevice(int deviceIndex) {
    return openSpeakerDevice(deviceIndex);
}

bool AudioEngine::setMicOutputDevice(int deviceIndex) {
    if (deviceIndex < 0) {
        closeDevice(m_micOutDev);
        m_micOutActive.store(false);
        m_micOutIdx = -1;
        return true;
    }
    return openMicOutputDevice(deviceIndex);
}

bool AudioEngine::setRealMicInputDevice(int deviceIndex) {
    if (deviceIndex < 0) {
        closeDevice(m_realMicInDev);
        m_realMicActive.store(false);
        m_realMicInIdx = -1;
        return true;
    }
    return openRealMicInputDevice(deviceIndex);
}

bool AudioEngine::selectSpeakerByName(const std::string& name) {
    if (name.empty()) return false;
    for (const auto& d : m_playbackDevices) {
        if (d.name == name) return openSpeakerDevice(d.deviceIndex);
    }
    return false;
}

bool AudioEngine::selectMicOutputByName(const std::string& name) {
    if (name.empty()) return false;
    for (const auto& d : m_playbackDevices) {
        if (d.name == name) return openMicOutputDevice(d.deviceIndex);
    }
    return false;
}

bool AudioEngine::selectRealMicByName(const std::string& name) {
    if (name.empty()) return false;
    for (const auto& d : m_captureDevices) {
        if (d.name == name) {
            m_realMicInIdx = d.deviceIndex;
            if (m_realMicPassEnabled.load() || m_monitorRealMic.load()) {
                return openRealMicInputDevice(d.deviceIndex);
            }
            return true;
        }
    }
    return false;
}

std::string AudioEngine::getSpeakerDeviceName() const {
    if (m_speakerIdx >= 0 && m_speakerIdx < (int)m_playbackDevices.size())
        return m_playbackDevices[m_speakerIdx].name;
    return {};
}

std::string AudioEngine::getMicOutputDeviceName() const {
    if (m_micOutIdx >= 0 && m_micOutIdx < (int)m_playbackDevices.size())
        return m_playbackDevices[m_micOutIdx].name;
    return {};
}

std::string AudioEngine::getRealMicInputDeviceName() const {
    if (m_realMicInIdx >= 0 && m_realMicInIdx < (int)m_captureDevices.size())
        return m_captureDevices[m_realMicInIdx].name;
    return {};
}

static std::wstring AudioUtf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int sz = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(sz > 0 ? sz - 1 : 0, L'\0');
    if (sz > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), sz);
    return out;
}

// Windows Media Foundation fallback decoder: handles M4A, AAC, WMA, MP4, MOV, renamed MP3s, etc.
static bool DecodeWithMediaFoundation(const std::wstring& pathW, std::vector<float>& outPcmStereo48k) {
    outPcmStereo48k.clear();
    static bool s_mfStarted = false;
    if (!s_mfStarted) {
        if (SUCCEEDED(MFStartup(MF_VERSION))) s_mfStarted = true;
        else return false;
    }

    IMFSourceReader* reader = nullptr;
    if (FAILED(MFCreateSourceReaderFromURL(pathW.c_str(), nullptr, &reader)) || !reader) {
        return false;
    }

    reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);
    if (FAILED(reader->SetStreamSelection(MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE))) {
        reader->Release();
        return false;
    }

    // Request IEEE Float PCM output (stereo 48 kHz; MF handles resampling & channel conversion!)
    IMFMediaType* outType = nullptr;
    MFCreateMediaType(&outType);
    outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    outType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
    outType->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, kChannels);
    outType->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kSampleRate);
    outType->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 32);
    outType->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, kChannels * 4);
    outType->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, kSampleRate * kChannels * 4);

    if (FAILED(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, outType))) {
        // Fallback: ask for any float PCM format and resample/upmix ourselves
        outType->Release();
        MFCreateMediaType(&outType);
        outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        outType->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
        if (FAILED(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, outType))) {
            outType->Release();
            reader->Release();
            return false;
        }
    }
    outType->Release();

    IMFMediaType* actualType = nullptr;
    UINT32 srcCh = kChannels;
    UINT32 srcSr = kSampleRate;
    if (SUCCEEDED(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, &actualType)) && actualType) {
        actualType->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &srcCh);
        actualType->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &srcSr);
        actualType->Release();
    }
    if (srcCh == 0) srcCh = 1;
    if (srcSr == 0) srcSr = kSampleRate;

    std::vector<float> rawInterleaved;
    const size_t maxBytes = 48000ULL * 2 * 4 * 60 * 15; // safety cap (~15 min)
    while (rawInterleaved.size() * sizeof(float) < maxBytes) {
        DWORD flags = 0;
        IMFSample* sample = nullptr;
        HRESULT hr = reader->ReadSample(MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, nullptr, &sample);
        if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
            if (sample) sample->Release();
            break;
        }
        if (sample) {
            IMFMediaBuffer* buf = nullptr;
            if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf)) && buf) {
                BYTE* data = nullptr;
                DWORD curLen = 0;
                if (SUCCEEDED(buf->Lock(&data, nullptr, &curLen)) && data && curLen >= 4) {
                    size_t floatCnt = curLen / sizeof(float);
                    size_t oldSz = rawInterleaved.size();
                    rawInterleaved.resize(oldSz + floatCnt);
                    std::memcpy(rawInterleaved.data() + oldSz, data, floatCnt * sizeof(float));
                    buf->Unlock();
                }
                buf->Release();
            }
            sample->Release();
        }
    }
    reader->Release();

    size_t srcFrames = rawInterleaved.size() / srcCh;
    if (srcFrames == 0) return false;

    if (srcCh == kChannels && srcSr == kSampleRate) {
        outPcmStereo48k = std::move(rawInterleaved);
        return true;
    }

    // Simple linear resample + stereo map
    size_t dstFrames = static_cast<size_t>(static_cast<double>(srcFrames) * kSampleRate / srcSr);
    if (dstFrames == 0) return false;
    outPcmStereo48k.resize(dstFrames * kChannels);
    double ratio = static_cast<double>(srcSr) / kSampleRate;
    for (size_t i = 0; i < dstFrames; ++i) {
        double pos = i * ratio;
        size_t i0 = std::min(srcFrames - 1, static_cast<size_t>(pos));
        size_t i1 = std::min(srcFrames - 1, i0 + 1);
        float frac = static_cast<float>(pos - i0);
        float l0 = rawInterleaved[i0 * srcCh];
        float r0 = (srcCh > 1) ? rawInterleaved[i0 * srcCh + 1] : l0;
        float l1 = rawInterleaved[i1 * srcCh];
        float r1 = (srcCh > 1) ? rawInterleaved[i1 * srcCh + 1] : l1;
        outPcmStereo48k[i * 2]     = l0 * (1.f - frac) + l1 * frac;
        outPcmStereo48k[i * 2 + 1] = r0 * (1.f - frac) + r1 * frac;
    }
    return true;
}

std::shared_ptr<DecodedClip> AudioEngine::loadClip(const std::string& path) {
    {
        std::lock_guard<std::mutex> lock(m_cacheMutex);
        for (size_t i = 0; i < m_clipCache.size(); ++i) {
            if (m_clipCache[i]->filePath == path) {
                auto hit = m_clipCache[i];
                // Move hit to back (MRU)
                if (i + 1 < m_clipCache.size()) {
                    m_clipCache.erase(m_clipCache.begin() + static_cast<ptrdiff_t>(i));
                    m_clipCache.push_back(hit);
                }
                return hit;
            }
        }
    }

    std::wstring pathW = AudioUtf8ToWide(path);
    auto clip = std::make_shared<DecodedClip>();
    clip->filePath = path;

    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, kChannels, kSampleRate);
    ma_decoder decoder;
    if (ma_decoder_init_file_w(pathW.c_str(), &cfg, &decoder) == MA_SUCCESS) {
        constexpr ma_uint64 kChunk = 4096;
        std::vector<float> tmp(kChunk * kChannels);
        ma_uint64 framesRead = 0;
        while (true) {
            ma_result res = ma_decoder_read_pcm_frames(&decoder, tmp.data(), kChunk, &framesRead);
            if (framesRead > 0) {
                clip->pcm.insert(clip->pcm.end(), tmp.begin(), tmp.begin() + framesRead * kChannels);
            }
            if (res != MA_SUCCESS || framesRead == 0) break;
        }
        ma_decoder_uninit(&decoder);
    }

    // Fallback to Windows Media Foundation for M4A / AAC / WMA / MP4 / misnamed files!
    if (clip->pcm.empty()) {
        DecodeWithMediaFoundation(pathW, clip->pcm);
    }

    clip->pcm.shrink_to_fit();
    clip->frameCount = clip->pcm.size() / kChannels;
    clip->durationSec = static_cast<double>(clip->frameCount) / kSampleRate;

    if (clip->frameCount == 0) {
        m_lastError = "Failed to decode audio file: " + path;
        return nullptr;
    }

    // Byte-budget LRU cache (48 MB max) so huge tracks never balloon RAM
    constexpr size_t kMaxClipCacheBytes = 48ULL * 1024ULL * 1024ULL;
    size_t clipBytes = clip->pcm.size() * sizeof(float);
    if (clipBytes <= kMaxClipCacheBytes) {
        std::lock_guard<std::mutex> lock(m_cacheMutex);
        size_t totalBytes = clipBytes;
        for (const auto& c : m_clipCache) {
            totalBytes += c->pcm.size() * sizeof(float);
        }
        while (!m_clipCache.empty() && totalBytes > kMaxClipCacheBytes) {
            totalBytes -= m_clipCache.front()->pcm.size() * sizeof(float);
            m_clipCache.erase(m_clipCache.begin());
        }
        m_clipCache.push_back(clip);
    }
    return clip;
}

bool AudioEngine::probeFile(const std::string& path, double& outDurationSec, std::vector<float>& outWaveform) {
    std::wstring pathW = AudioUtf8ToWide(path);
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, kChannels, kSampleRate);
    ma_decoder decoder;
    bool maOk = (ma_decoder_init_file_w(pathW.c_str(), &cfg, &decoder) == MA_SUCCESS);

    outWaveform.assign(kWaveformPeaks, 0.0f);
    ma_uint64 totalFrames = 0;

    if (maOk) {
        if (ma_decoder_get_length_in_pcm_frames(&decoder, &totalFrames) != MA_SUCCESS) {
            totalFrames = 0;
        }
        std::vector<float> tmp(4096 * kChannels);
        ma_uint64 framesRead = 0;
        ma_uint64 runningFrame = 0;
        std::vector<float> rawSamples;
        if (totalFrames > 0 && totalFrames < kSampleRate * 60 * 12) {
            while (true) {
                ma_result res = ma_decoder_read_pcm_frames(&decoder, tmp.data(), 4096, &framesRead);
                if (framesRead == 0) break;
                for (ma_uint64 i = 0; i < framesRead; ++i) {
                    float p = std::max(std::fabs(tmp[i * 2]), std::fabs(tmp[i * 2 + 1]));
                    size_t bin = std::min<size_t>(kWaveformPeaks - 1,
                        static_cast<size_t>((runningFrame + i) * kWaveformPeaks / totalFrames));
                    if (p > outWaveform[bin]) outWaveform[bin] = p;
                }
                runningFrame += framesRead;
                if (res != MA_SUCCESS) break;
            }
            totalFrames = std::max(totalFrames, runningFrame);
        } else {
            size_t stride = 512;
            while (true) {
                ma_result res = ma_decoder_read_pcm_frames(&decoder, tmp.data(), 4096, &framesRead);
                if (framesRead == 0) break;
                for (ma_uint64 i = 0; i < framesRead; i += stride) {
                    float p = std::max(std::fabs(tmp[i * 2]), std::fabs(tmp[i * 2 + 1]));
                    rawSamples.push_back(p);
                }
                runningFrame += framesRead;
                if (res != MA_SUCCESS) break;
            }
            totalFrames = runningFrame;
            if (!rawSamples.empty()) {
                for (int b = 0; b < kWaveformPeaks; ++b) {
                    size_t s0 = b * rawSamples.size() / kWaveformPeaks;
                    size_t s1 = std::min(rawSamples.size(), (b + 1) * rawSamples.size() / kWaveformPeaks);
                    float mx = 0.f;
                    for (size_t s = s0; s < s1; ++s) mx = std::max(mx, rawSamples[s]);
                    outWaveform[b] = mx;
                }
            }
        }
        ma_decoder_uninit(&decoder);
    }

    // Fallback to Windows Media Foundation if miniaudio couldn't open it
    if (totalFrames == 0) {
        std::vector<float> mfPcm;
        if (DecodeWithMediaFoundation(pathW, mfPcm)) {
            totalFrames = mfPcm.size() / kChannels;
            if (totalFrames > 0) {
                for (ma_uint64 i = 0; i < totalFrames; ++i) {
                    float p = std::max(std::fabs(mfPcm[i * 2]), std::fabs(mfPcm[i * 2 + 1]));
                    size_t bin = std::min<size_t>(kWaveformPeaks - 1,
                        static_cast<size_t>(i * kWaveformPeaks / totalFrames));
                    if (p > outWaveform[bin]) outWaveform[bin] = p;
                }
            }
        }
    }

    float maxPeak = 0.001f;
    for (float v : outWaveform) maxPeak = std::max(maxPeak, v);
    for (float& v : outWaveform) v = std::clamp(v / maxPeak, 0.06f, 1.0f);

    outDurationSec = static_cast<double>(totalFrames) / kSampleRate;
    return totalFrames > 0;
}

void AudioEngine::playSound(const SoundItem& item, bool overlapMode, bool loopOne) {
    auto clip = loadClip(item.filePath);
    if (!clip) return;

    std::lock_guard<std::mutex> lock(m_voiceMutex);
    if (!overlapMode) {
        for (auto& v : m_voices) {
            v.fadeOut = true;
            v.isPrimary = false;
        }
    } else {
        for (auto& v : m_voices) v.isPrimary = false;
        // Cap simultaneous voices at 16 for clean CPU usage
        if (m_voices.size() >= 16) {
            m_voices.erase(m_voices.begin());
        }
    }

    ActiveVoice voice;
    voice.clip = clip;
    voice.soundId = item.id;
    voice.title = item.title;
    voice.cursor = 0.0;
    voice.volume = item.customVolume;
    voice.paused = false;
    voice.loop = loopOne;
    voice.fadeOut = false;
    voice.fadeGain = 1.0f;
    voice.isPrimary = true;
    m_voices.push_back(std::move(voice));
}

void AudioEngine::stopAll() {
    std::lock_guard<std::mutex> lock(m_voiceMutex);
    for (auto& v : m_voices) {
        v.fadeOut = true;
    }
    m_micBusRing.clear();
}

void AudioEngine::pauseToggle() {
    std::lock_guard<std::mutex> lock(m_voiceMutex);
    for (auto& v : m_voices) {
        if (v.isPrimary) {
            v.paused = !v.paused;
            return;
        }
    }
    if (!m_voices.empty()) {
        m_voices.back().paused = !m_voices.back().paused;
    }
}

void AudioEngine::seek(double positionSec) {
    std::lock_guard<std::mutex> lock(m_voiceMutex);
    for (auto& v : m_voices) {
        if (v.isPrimary && v.clip) {
            double target = std::clamp(positionSec * kSampleRate, 0.0,
                                       static_cast<double>(v.clip->frameCount > 0 ? v.clip->frameCount - 1 : 0));
            v.cursor = target;
            break;
        }
    }
}

void AudioEngine::setLoopActiveVoice(bool loop) {
    std::lock_guard<std::mutex> lock(m_voiceMutex);
    for (auto& v : m_voices) {
        if (v.isPrimary) v.loop = loop;
    }
}

PlaybackState AudioEngine::getPlaybackState() {
    PlaybackState st;
    {
        std::lock_guard<std::mutex> lock(m_voiceMutex);
        st.activeVoiceCount = static_cast<int>(m_voices.size());
        for (const auto& v : m_voices) {
            if (v.isPrimary && v.clip) {
                st.isPlaying = true;
                st.isPaused = v.paused;
                st.positionSec = v.cursor / kSampleRate;
                st.durationSec = v.clip->durationSec;
                st.activeSoundId = v.soundId;
                st.activeTitle = v.title;
                break;
            }
        }
        if (!st.isPlaying && !m_voices.empty()) {
            const auto& v = m_voices.back();
            if (v.clip) {
                st.isPlaying = true;
                st.isPaused = v.paused;
                st.positionSec = v.cursor / kSampleRate;
                st.durationSec = v.clip->durationSec;
                st.activeSoundId = v.soundId;
                st.activeTitle = v.title;
            }
        }
    }
    {
        std::lock_guard<std::mutex> lock(m_finishMutex);
        if (m_finishedFlag) {
            st.finishedTrackFlag = true;
            st.finishedSoundId = m_finishedSoundId;
            m_finishedFlag = false;
            m_finishedSoundId.clear();
        }
    }
    return st;
}

void AudioEngine::setRouteMode(RouteMode mode) {
    m_routeMode.store(static_cast<int>(mode));
}

void AudioEngine::setRealMicFxEnabled(bool e) {
    bool prev = m_realMicFxEnabled.exchange(e);
    if (prev != e) {
        m_dspRealMic.reset();
        m_dspRealMicMon.reset();
        m_voiceGate.reset();
        m_voiceMonGate.reset();
        m_realMicLimiterEnv = 1.0f;
        m_realMicMonLimEnv = 1.0f;
    }
}

void AudioEngine::setFxSettings(const FxSettings& fx) {
    std::lock_guard<std::mutex> lock(m_fxMutex);
    m_fxSettings = fx;
}

FxSettings AudioEngine::getFxSettings() {
    std::lock_guard<std::mutex> lock(m_fxMutex);
    return m_fxSettings;
}

void AudioEngine::onRealMicCaptureCallback(const float* input, uint32_t frameCount) {
    const float vol = m_realMicPassVol.load(std::memory_order_relaxed);
    float peak = 0.f;
    for (uint32_t i = 0; i < frameCount; ++i) {
        float l = input[i * 2] * vol;
        float r = input[i * 2 + 1] * vol;
        peak = std::max(peak, std::max(std::fabs(l), std::fabs(r)));
    }
    float prev = m_realMicPeak.load(std::memory_order_relaxed);
    if (peak > prev) m_realMicPeak.store(peak, std::memory_order_relaxed);

    if (m_realMicPassEnabled.load(std::memory_order_relaxed) && m_micOutActive.load(std::memory_order_relaxed)) {
        m_realMicRing.write(input, static_cast<size_t>(frameCount) * 2);
    }
    if (m_monitorRealMic.load(std::memory_order_relaxed)) {
        m_realMicMonRing.write(input, static_cast<size_t>(frameCount) * 2);
    }
}

void AudioEngine::onSpeakerCallback(float* output, uint32_t frameCount) {
    // Grab current FX snapshot without holding lock across sample loop
    FxSettings fx;
    {
        std::lock_guard<std::mutex> lock(m_fxMutex);
        fx = m_fxSettings;
    }
    m_dspSpeaker.updateCoeffs(fx);
    m_dspMic.updateCoeffs(fx);

    const float speed = std::clamp(fx.enabled ? fx.speed : 1.0f, 0.5f, 2.0f);
    const RouteMode route = static_cast<RouteMode>(m_routeMode.load(std::memory_order_relaxed));
    const bool sendToSpk = (route == RouteMode::SpeakerOnly || route == RouteMode::Both) &&
                           !m_speakerMuted.load(std::memory_order_relaxed);
    const bool sendToMic = (route == RouteMode::MicOnly || route == RouteMode::Both) &&
                           !m_micSendMuted.load(std::memory_order_relaxed);

    const float spkVol = sendToSpk ? m_speakerVol.load(std::memory_order_relaxed) : 0.0f;
    const bool hearFx = m_speakerHearFx.load(std::memory_order_relaxed);
    const float micVol = sendToMic ? m_micSendVol.load(std::memory_order_relaxed) : 0.0f;
    const float micBoostLin = DbToLinear(m_micBoostDb.load(std::memory_order_relaxed));
    const bool monRealMic = m_monitorRealMic.load(std::memory_order_relaxed);
    const bool realMicFx = m_realMicFxEnabled.load(std::memory_order_relaxed);
    const float realMicVol = m_realMicPassVol.load(std::memory_order_relaxed);
    if (monRealMic && realMicFx) m_dspRealMicMon.updateCoeffs(fx);

    // Scratch buffers on stack (period size is <= 2048)
    const uint32_t nFrames = std::min<uint32_t>(frameCount, 2048);
    float dryMix[2048 * 2]{};
    float realMonBuf[2048 * 2]{};
    float micBusBuf[2048 * 2]{};
    float fftMono[2048]{};

    if (monRealMic) {
        m_realMicMonRing.read(realMonBuf, nFrames * 2);
    }

    // 1) Mix active soundpad voices into dryMix
    std::string finishedId;
    {
        std::lock_guard<std::mutex> lock(m_voiceMutex);
        for (size_t vi = 0; vi < m_voices.size(); ) {
            auto& v = m_voices[vi];
            if (!v.clip || v.clip->frameCount == 0) {
                m_voices.erase(m_voices.begin() + vi);
                continue;
            }
            if (v.paused && !v.fadeOut) {
                ++vi;
                continue;
            }

            const float* pcm = v.clip->pcm.data();
            const size_t maxF = v.clip->frameCount;
            bool kill = false;

            for (uint32_t i = 0; i < nFrames; ++i) {
                size_t idx0 = static_cast<size_t>(v.cursor);
                if (idx0 >= maxF) {
                    if (v.loop && !v.fadeOut) {
                        v.cursor = 0.0;
                        idx0 = 0;
                    } else {
                        kill = true;
                        if (v.isPrimary && !v.fadeOut) {
                            finishedId = v.soundId;
                        }
                        break;
                    }
                }
                size_t idx1 = (idx0 + 1 < maxF) ? (idx0 + 1) : idx0;
                float frac = static_cast<float>(v.cursor - static_cast<double>(idx0));

                float sL = pcm[idx0 * 2]     * (1.f - frac) + pcm[idx1 * 2]     * frac;
                float sR = pcm[idx0 * 2 + 1] * (1.f - frac) + pcm[idx1 * 2 + 1] * frac;

                if (v.fadeOut) {
                    v.fadeGain -= 0.0012f; // ~17ms smooth de-click ramp
                    if (v.fadeGain <= 0.f) {
                        kill = true;
                        break;
                    }
                }

                float g = v.volume * v.fadeGain;
                dryMix[i * 2]     += sL * g;
                dryMix[i * 2 + 1] += sR * g;
                v.cursor += speed;
            }

            if (kill) {
                m_voices.erase(m_voices.begin() + vi);
            } else {
                ++vi;
            }
        }
    }

    if (!finishedId.empty()) {
        std::lock_guard<std::mutex> lock(m_finishMutex);
        m_finishedFlag = true;
        m_finishedSoundId = std::move(finishedId);
    }

    // 2) Process Speaker Bus & prepare Mic Bus
    float spkPkL = 0.f, spkPkR = 0.f, spkSumL = 0.f, spkSumR = 0.f;
    bool spkClip = false;
    float micPkL = 0.f, micPkR = 0.f, micSumL = 0.f, micSumR = 0.f;
    bool micClip = false;

    const bool micOutRunning = m_micOutActive.load(std::memory_order_relaxed);

    for (uint32_t i = 0; i < nFrames; ++i) {
        float dryL = dryMix[i * 2];
        float dryR = dryMix[i * 2 + 1];

        // Speaker path
        float sL = dryL, sR = dryR;
        if (hearFx && fx.enabled) {
            m_dspSpeaker.processFrame(sL, sR, fx);
        }
        sL *= spkVol;
        sR *= spkVol;
        if (monRealMic) {
            float mvL = realMonBuf[i * 2] * realMicVol;
            float mvR = realMonBuf[i * 2 + 1] * realMicVol;
            if (realMicFx && fx.enabled) {
                float gate = m_voiceMonGate.process(mvL, mvR, m_realMicGateDb.load(std::memory_order_relaxed));
                mvL *= gate;
                mvR *= gate;
                if (gate > 0.001f) {
                    m_dspRealMicMon.processFrame(mvL, mvR, fx, true);
                    float voiceBoostDb = std::min(m_micBoostDb.load(std::memory_order_relaxed), 20.0f);
                    ApplyBoostLimiter(mvL, mvR, DbToLinear(voiceBoostDb * 0.55f), fx.clipMode, m_realMicMonLimEnv);
                } else {
                    mvL = mvR = 0.f;
                }
            }
            sL += mvL;
            sR += mvR;
        }
        if (std::fabs(sL) > 0.99f || std::fabs(sR) > 0.99f) spkClip = true;
        // Transparent soft-knee ceiling instead of full-range tanh so audio stays full punch & LOUD!
        sL = SoftCeiling(sL);
        sR = SoftCeiling(sR);

        output[i * 2]     = sL;
        output[i * 2 + 1] = sR;

        spkPkL = std::max(spkPkL, std::fabs(sL));
        spkPkR = std::max(spkPkR, std::fabs(sR));
        spkSumL += sL * sL;
        spkSumR += sR * sR;

        // Mic Bus path (processed with FX + up to +48 dB Boost!)
        float mL = dryL, mR = dryR;
        if (fx.enabled) {
            m_dspMic.processFrame(mL, mR, fx);
        }
        float preClipL = mL * micVol * micBoostLin;
        float preClipR = mR * micVol * micBoostLin;
        if (std::fabs(preClipL) > 0.99f || std::fabs(preClipR) > 0.99f) micClip = true;

        mL *= micVol;
        mR *= micVol;
        ApplyBoostLimiter(mL, mR, micBoostLin, fx.clipMode, m_micLimiterEnv);

        micBusBuf[i * 2]     = mL;
        micBusBuf[i * 2 + 1] = mR;

        micPkL = std::max(micPkL, std::fabs(mL));
        micPkR = std::max(micPkR, std::fabs(mR));
        micSumL += mL * mL;
        micSumR += mR * mR;

        // Feed FFT visualizer from active visual signal (prefer FX signal so bass boost explodes visually!)
        if (sendToSpk) {
            fftMono[i] = 0.5f * (sL + sR);
        } else if (sendToMic) {
            fftMono[i] = 0.5f * (mL + mR);
        } else {
            fftMono[i] = 0.5f * (dryL + dryR);
        }
    }

    // Zero any excess frames if host requested > 2048
    if (frameCount > nFrames) {
        std::memset(output + nFrames * 2, 0, (frameCount - nFrames) * 2 * sizeof(float));
    }

    // Push Mic Bus to secondary device ring buffer (or drain if inactive)
    if (micOutRunning) {
        m_micBusRing.write(micBusBuf, nFrames * 2);
    }

    // Push mono waveform to UI FFT ring buffer
    m_fftRing.write(fftMono, nFrames);

    // Update atomic meters
    float invN = 1.0f / std::max<uint32_t>(1, nFrames);
    auto updateMax = [](std::atomic<float>& a, float v) {
        if (v > a.load(std::memory_order_relaxed)) a.store(v, std::memory_order_relaxed);
    };
    updateMax(m_spkPeakL, spkPkL);
    updateMax(m_spkPeakR, spkPkR);
    m_spkRmsL.store(std::sqrt(spkSumL * invN), std::memory_order_relaxed);
    m_spkRmsR.store(std::sqrt(spkSumR * invN), std::memory_order_relaxed);
    if (spkClip) m_spkClip.store(true, std::memory_order_relaxed);

    updateMax(m_micPeakL, micPkL);
    updateMax(m_micPeakR, micPkR);
    m_micRmsL.store(std::sqrt(micSumL * invN), std::memory_order_relaxed);
    m_micRmsR.store(std::sqrt(micSumR * invN), std::memory_order_relaxed);
    if (micClip) m_micClip.store(true, std::memory_order_relaxed);
}

void AudioEngine::onMicOutputCallback(float* output, uint32_t frameCount) {
    const uint32_t nFrames = std::min<uint32_t>(frameCount, 2048);
    float padBuf[2048 * 2]{};
    float realBuf[2048 * 2]{};

    m_micBusRing.read(padBuf, nFrames * 2);

    const bool passReal = m_realMicPassEnabled.load(std::memory_order_relaxed);
    const bool voiceFx = m_realMicFxEnabled.load(std::memory_order_relaxed);
    const float realVol = m_realMicPassVol.load(std::memory_order_relaxed);
    const float gateDb = m_realMicGateDb.load(std::memory_order_relaxed);
    // Keep live-mic boost punchy & intelligible (prevents raw hiss -> 0dB white-noise corruption)
    const float rawBoostDb = m_micBoostDb.load(std::memory_order_relaxed);
    const float voiceBoostLin = DbToLinear(std::min(rawBoostDb * 0.55f, 22.0f));

    FxSettings fx;
    if (passReal && voiceFx) {
        std::lock_guard<std::mutex> lock(m_fxMutex);
        fx = m_fxSettings;
        m_dspRealMic.updateCoeffs(fx);
    }

    if (passReal) {
        // Prevent clock-drift buildup between hardware mic and VB-CABLE
        size_t avail = m_realMicRing.available();
        if (avail > 8192) {
            float dropBuf[2048];
            size_t toDrop = avail - 2048;
            while (toDrop > 0) {
                size_t chunk = std::min<size_t>(toDrop, 2048);
                if (m_realMicRing.read(dropBuf, chunk) == 0) break;
                toDrop -= chunk;
            }
        }
        m_realMicRing.read(realBuf, nFrames * 2);
    }

    float voicePkL = 0.f, voicePkR = 0.f;
    bool voiceClip = false;

    for (uint32_t i = 0; i < nFrames; ++i) {
        float vL = 0.f, vR = 0.f;
        if (passReal) {
            vL = realBuf[i * 2] * realVol;
            vR = realBuf[i * 2 + 1] * realVol;
            if (voiceFx && fx.enabled) {
                // Smooth noise gate silences room hiss & fan hum so FX NEVER plays random noise in silence!
                float gate = m_voiceGate.process(vL, vR, gateDb);
                vL *= gate;
                vR *= gate;
                // Only run distortion/sub-harmonic when gate is open (still tail reverb cleanly if enabled)
                if (gate > 0.0005f || fx.reverb > 0.01f) {
                    m_dspRealMic.processFrame(vL, vR, fx, true);
                    if (std::fabs(vL * voiceBoostLin) > 0.99f || std::fabs(vR * voiceBoostLin) > 0.99f) {
                        voiceClip = true;
                    }
                    ApplyBoostLimiter(vL, vR, voiceBoostLin, fx.clipMode, m_realMicLimiterEnv);
                    if (gate <= 0.0005f && fx.reverb <= 0.01f) {
                        vL = vR = 0.f;
                    }
                } else {
                    vL = vR = 0.f;
                }
            }
            voicePkL = std::max(voicePkL, std::fabs(vL));
            voicePkR = std::max(voicePkR, std::fabs(vR));
        }

        output[i * 2]     = std::clamp(padBuf[i * 2] + vL, -1.0f, 1.0f);
        output[i * 2 + 1] = std::clamp(padBuf[i * 2 + 1] + vR, -1.0f, 1.0f);
    }

    // Light up the MIC SEND meter when speaking with Voice FX active
    if (passReal && voiceFx) {
        if (voicePkL > m_micPeakL.load(std::memory_order_relaxed)) m_micPeakL.store(voicePkL, std::memory_order_relaxed);
        if (voicePkR > m_micPeakR.load(std::memory_order_relaxed)) m_micPeakR.store(voicePkR, std::memory_order_relaxed);
        if (voiceClip) m_micClip.store(true, std::memory_order_relaxed);
    }

    if (frameCount > nFrames) {
        std::memset(output + nFrames * 2, 0, (frameCount - nFrames) * 2 * sizeof(float));
    }
}

MeterSnapshot AudioEngine::updateMetersAndFft(float dt) {
    float decay = std::exp(-dt * 9.5f);
    auto pullPeak = [&](std::atomic<float>& src, float& dst) {
        float p = src.exchange(0.f, std::memory_order_relaxed);
        dst = std::max(p, dst * decay);
    };

    pullPeak(m_spkPeakL, m_smoothedMeters.speakerPeakL);
    pullPeak(m_spkPeakR, m_smoothedMeters.speakerPeakR);
    pullPeak(m_micPeakL, m_smoothedMeters.micPeakL);
    pullPeak(m_micPeakR, m_smoothedMeters.micPeakR);
    pullPeak(m_realMicPeak, m_smoothedMeters.realMicPeak);

    m_smoothedMeters.speakerRmsL = m_smoothedMeters.speakerRmsL * 0.7f + m_spkRmsL.load() * 0.3f;
    m_smoothedMeters.speakerRmsR = m_smoothedMeters.speakerRmsR * 0.7f + m_spkRmsR.load() * 0.3f;
    m_smoothedMeters.micRmsL = m_smoothedMeters.micRmsL * 0.7f + m_micRmsL.load() * 0.3f;
    m_smoothedMeters.micRmsR = m_smoothedMeters.micRmsR * 0.7f + m_micRmsR.load() * 0.3f;

    m_smoothedMeters.speakerClip = m_spkClip.exchange(false, std::memory_order_relaxed);
    m_smoothedMeters.micClip = m_micClip.exchange(false, std::memory_order_relaxed);

    // Pull audio samples from FFT ring
    float incoming[1024];
    size_t readN = m_fftRing.read(incoming, 1024);
    for (size_t i = 0; i < readN; ++i) {
        m_fftTimeBuf[m_fftWritePos] = incoming[i];
        m_fftWritePos = (m_fftWritePos + 1) % kFftSize;
    }

    // Oscilloscope slice (most recent 128 samples)
    for (int i = 0; i < 128; ++i) {
        int idx = (m_fftWritePos - 128 + i + kFftSize) % kFftSize;
        m_smoothedMeters.oscilloscope[i] = m_fftTimeBuf[idx];
    }

    // Hann-windowed FFT
    float re[kFftSize];
    float im[kFftSize]{};
    for (int i = 0; i < kFftSize; ++i) {
        int idx = (m_fftWritePos + i) % kFftSize;
        float w = 0.5f * (1.0f - std::cos(2.0f * static_cast<float>(kPi) * i / (kFftSize - 1)));
        re[i] = m_fftTimeBuf[idx] * w;
    }
    ComputeFFT(re, im, kFftSize);

    // Bin into kSpectrumBars logarithmically (30 Hz .. 16 kHz)
    constexpr int half = kFftSize / 2;
    const float minFreq = 32.0f;
    const float maxFreq = 16000.0f;
    float bassSum = 0.f, midSum = 0.f, highSum = 0.f;
    int bassCnt = 0, midCnt = 0, highCnt = 0;

    for (int b = 0; b < kSpectrumBars; ++b) {
        float t0 = static_cast<float>(b) / kSpectrumBars;
        float t1 = static_cast<float>(b + 1) / kSpectrumBars;
        float f0 = minFreq * std::pow(maxFreq / minFreq, t0);
        float f1 = minFreq * std::pow(maxFreq / minFreq, t1);
        int i0 = std::clamp(static_cast<int>(f0 * kFftSize / kSampleRate), 1, half - 1);
        int i1 = std::clamp(static_cast<int>(f1 * kFftSize / kSampleRate), i0 + 1, half);

        float mag = 0.f;
        for (int k = i0; k < i1; ++k) {
            float m = std::sqrt(re[k] * re[k] + im[k] * im[k]) / (kFftSize * 0.22f);
            if (m > mag) mag = m;
        }
        // Perceptual tilt so highs look vibrant too
        mag *= (0.75f + t0 * 1.15f);
        float dbVal = std::clamp(1.0f + std::log10(std::max(mag, 0.001f)) * 0.42f, 0.0f, 1.0f);
        float cur = m_smoothedMeters.spectrum[b];
        if (dbVal > cur) {
            m_smoothedMeters.spectrum[b] = cur * 0.28f + dbVal * 0.72f;
        } else {
            m_smoothedMeters.spectrum[b] = cur * std::exp(-dt * 11.0f);
        }

        if (b < 10) { bassSum += m_smoothedMeters.spectrum[b]; ++bassCnt; }
        else if (b < 36) { midSum += m_smoothedMeters.spectrum[b]; ++midCnt; }
        else { highSum += m_smoothedMeters.spectrum[b]; ++highCnt; }
    }

    float bass = bassCnt ? bassSum / bassCnt : 0.f;
    float mid  = midCnt  ? midSum  / midCnt  : 0.f;
    float high = highCnt ? highSum / highCnt : 0.f;

    m_smoothedMeters.bassEnergy = m_smoothedMeters.bassEnergy * 0.4f + bass * 0.6f;
    m_smoothedMeters.midEnergy  = m_smoothedMeters.midEnergy  * 0.5f + mid  * 0.5f;
    m_smoothedMeters.highEnergy = m_smoothedMeters.highEnergy * 0.5f + high * 0.5f;

    // Beat transient detector for VFX shockwaves & screen shake!
    m_beatCooldown = std::max(0.f, m_beatCooldown - dt);
    float delta = bass - m_prevBassEnergy;
    if (delta > 0.14f && bass > 0.38f && m_beatCooldown <= 0.f) {
        m_smoothedMeters.beatPunch = std::clamp(bass * 1.35f, 0.35f, 1.0f);
        m_beatCooldown = 0.16f;
    } else {
        m_smoothedMeters.beatPunch *= std::exp(-dt * 6.5f);
    }
    m_prevBassEnergy = bass * 0.85f + m_prevBassEnergy * 0.15f;

    return m_smoothedMeters;
}

} // namespace bd
