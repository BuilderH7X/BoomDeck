#pragma once

#include "Types.h"
#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>
#include <vector>

namespace bd {

constexpr double kPi = 3.14159265358979323846;

// Fast lock-free single-producer single-consumer float ring buffer
class SpscRingBuffer {
public:
    explicit SpscRingBuffer(size_t capacityPow2 = 16384) {
        size_t cap = 1;
        while (cap < capacityPow2) cap <<= 1;
        m_buf.assign(cap, 0.0f);
        m_mask = cap - 1;
    }

    size_t write(const float* data, size_t count) {
        const size_t w = m_write.load(std::memory_order_relaxed);
        const size_t r = m_read.load(std::memory_order_acquire);
        const size_t freeSpace = (m_mask + 1) - (w - r);
        const size_t toWrite = std::min(count, freeSpace);
        for (size_t i = 0; i < toWrite; ++i) {
            m_buf[(w + i) & m_mask] = data[i];
        }
        m_write.store(w + toWrite, std::memory_order_release);
        return toWrite;
    }

    size_t read(float* out, size_t count) {
        const size_t r = m_read.load(std::memory_order_relaxed);
        const size_t w = m_write.load(std::memory_order_acquire);
        const size_t avail = w - r;
        const size_t toRead = std::min(count, avail);
        for (size_t i = 0; i < toRead; ++i) {
            out[i] = m_buf[(r + i) & m_mask];
        }
        m_read.store(r + toRead, std::memory_order_release);
        return toRead;
    }

    size_t available() const {
        return m_write.load(std::memory_order_acquire) - m_read.load(std::memory_order_relaxed);
    }

    void clear() {
        m_read.store(m_write.load(std::memory_order_acquire), std::memory_order_release);
    }

private:
    std::vector<float> m_buf;
    size_t m_mask = 0;
    std::atomic<size_t> m_write{0};
    std::atomic<size_t> m_read{0};
};

// RBJ Stereo Biquad Filter
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double x1L = 0, x2L = 0, y1L = 0, y2L = 0;
    double x1R = 0, x2R = 0, y1R = 0, y2R = 0;

    void reset() {
        x1L = x2L = y1L = y2L = 0;
        x1R = x2R = y1R = y2R = 0;
    }

    void setLowShelf(double sr, double freq, double gainDb, double slope = 0.707) {
        double A = std::pow(10.0, gainDb / 40.0);
        double w0 = 2.0 * kPi * freq / sr;
        double cosw = std::cos(w0), sinw = std::sin(w0);
        double alpha = sinw / 2.0 * std::sqrt((A + 1.0 / A) * (1.0 / slope - 1.0) + 2.0);
        double sq = 2.0 * std::sqrt(A) * alpha;
        double a0 = (A + 1) + (A - 1) * cosw + sq;
        b0 = (A * ((A + 1) - (A - 1) * cosw + sq)) / a0;
        b1 = (2 * A * ((A - 1) - (A + 1) * cosw)) / a0;
        b2 = (A * ((A + 1) - (A - 1) * cosw - sq)) / a0;
        a1 = (-2 * ((A - 1) + (A + 1) * cosw)) / a0;
        a2 = ((A + 1) + (A - 1) * cosw - sq) / a0;
    }

    void setHighShelf(double sr, double freq, double gainDb, double slope = 0.707) {
        double A = std::pow(10.0, gainDb / 40.0);
        double w0 = 2.0 * kPi * freq / sr;
        double cosw = std::cos(w0), sinw = std::sin(w0);
        double alpha = sinw / 2.0 * std::sqrt((A + 1.0 / A) * (1.0 / slope - 1.0) + 2.0);
        double sq = 2.0 * std::sqrt(A) * alpha;
        double a0 = (A + 1) - (A - 1) * cosw + sq;
        b0 = (A * ((A + 1) + (A - 1) * cosw + sq)) / a0;
        b1 = (-2 * A * ((A - 1) + (A + 1) * cosw)) / a0;
        b2 = (A * ((A + 1) + (A - 1) * cosw - sq)) / a0;
        a1 = (2 * ((A - 1) - (A + 1) * cosw)) / a0;
        a2 = ((A + 1) - (A - 1) * cosw - sq) / a0;
    }

    void setPeaking(double sr, double freq, double gainDb, double Q = 1.0) {
        double A = std::pow(10.0, gainDb / 40.0);
        double w0 = 2.0 * kPi * freq / sr;
        double cosw = std::cos(w0), sinw = std::sin(w0);
        double alpha = sinw / (2.0 * Q);
        double a0 = 1.0 + alpha / A;
        b0 = (1.0 + alpha * A) / a0;
        b1 = (-2.0 * cosw) / a0;
        b2 = (1.0 - alpha * A) / a0;
        a1 = (-2.0 * cosw) / a0;
        a2 = (1.0 - alpha / A) / a0;
    }

    void setLowPass(double sr, double freq, double Q = 0.707) {
        double w0 = 2.0 * kPi * freq / sr;
        double cosw = std::cos(w0), sinw = std::sin(w0);
        double alpha = sinw / (2.0 * Q);
        double a0 = 1.0 + alpha;
        b0 = ((1.0 - cosw) * 0.5) / a0;
        b1 = (1.0 - cosw) / a0;
        b2 = ((1.0 - cosw) * 0.5) / a0;
        a1 = (-2.0 * cosw) / a0;
        a2 = (1.0 - alpha) / a0;
    }

    void setHighPass(double sr, double freq, double Q = 0.707) {
        double w0 = 2.0 * kPi * freq / sr;
        double cosw = std::cos(w0), sinw = std::sin(w0);
        double alpha = sinw / (2.0 * Q);
        double a0 = 1.0 + alpha;
        b0 = ((1.0 + cosw) * 0.5) / a0;
        b1 = -(1.0 + cosw) / a0;
        b2 = ((1.0 + cosw) * 0.5) / a0;
        a1 = (-2.0 * cosw) / a0;
        a2 = (1.0 - alpha) / a0;
    }

    inline void process(float& chL, float& chR) {
        double inL = chL, inR = chR;
        double outL = b0 * inL + b1 * x1L + b2 * x2L - a1 * y1L - a2 * y2L;
        x2L = x1L; x1L = inL; y2L = y1L; y1L = outL;
        double outR = b0 * inR + b1 * x1R + b2 * x2R - a1 * y1R - a2 * y2R;
        x2R = x1R; x1R = inR; y2R = y1R; y1R = outR;
        chL = static_cast<float>(outL);
        chR = static_cast<float>(outR);
    }
};

// Lightweight Schroeder Reverb (zero allocations during audio processing)
class SimpleReverb {
public:
    SimpleReverb() {
        static const int kCombLensL[4] = {1557, 1617, 1491, 1422};
        static const int kCombLensR[4] = {1580, 1640, 1514, 1445};
        static const int kApLensL[2]   = {225, 556};
        static const int kApLensR[2]   = {248, 579};
        for (int i = 0; i < 4; ++i) {
            m_combL[i].assign(kCombLensL[i], 0.f);
            m_combR[i].assign(kCombLensR[i], 0.f);
        }
        for (int i = 0; i < 2; ++i) {
            m_apL[i].assign(kApLensL[i], 0.f);
            m_apR[i].assign(kApLensR[i], 0.f);
        }
    }

    void reset() {
        for (int i = 0; i < 4; ++i) {
            std::fill(m_combL[i].begin(), m_combL[i].end(), 0.f);
            std::fill(m_combR[i].begin(), m_combR[i].end(), 0.f);
            m_combIdxL[i] = m_combIdxR[i] = 0;
            m_combLpL[i] = m_combLpR[i] = 0.f;
        }
        for (int i = 0; i < 2; ++i) {
            std::fill(m_apL[i].begin(), m_apL[i].end(), 0.f);
            std::fill(m_apR[i].begin(), m_apR[i].end(), 0.f);
            m_apIdxL[i] = m_apIdxR[i] = 0;
        }
    }

    inline void process(float& chL, float& chR, float mix) {
        if (mix <= 0.001f) return;
        const float inputL = chL * 0.25f;
        const float inputR = chR * 0.25f;
        const float feedback = 0.84f;
        const float damp = 0.25f;
        float outL = 0.f, outR = 0.f;

        for (int i = 0; i < 4; ++i) {
            float bufL = m_combL[i][m_combIdxL[i]];
            m_combLpL[i] = bufL * (1.f - damp) + m_combLpL[i] * damp;
            m_combL[i][m_combIdxL[i]] = inputL + m_combLpL[i] * feedback;
            if (++m_combIdxL[i] >= m_combL[i].size()) m_combIdxL[i] = 0;
            outL += bufL;

            float bufR = m_combR[i][m_combIdxR[i]];
            m_combLpR[i] = bufR * (1.f - damp) + m_combLpR[i] * damp;
            m_combR[i][m_combIdxR[i]] = inputR + m_combLpR[i] * feedback;
            if (++m_combIdxR[i] >= m_combR[i].size()) m_combIdxR[i] = 0;
            outR += bufR;
        }

        for (int i = 0; i < 2; ++i) {
            float bufL = m_apL[i][m_apIdxL[i]];
            float vL = outL + bufL * 0.5f;
            m_apL[i][m_apIdxL[i]] = vL;
            outL = bufL - outL * 0.5f;
            if (++m_apIdxL[i] >= m_apL[i].size()) m_apIdxL[i] = 0;

            float bufR = m_apR[i][m_apIdxR[i]];
            float vR = outR + bufR * 0.5f;
            m_apR[i][m_apIdxR[i]] = vR;
            outR = bufR - outR * 0.5f;
            if (++m_apIdxR[i] >= m_apR[i].size()) m_apIdxR[i] = 0;
        }

        const float dry = 1.0f - mix * 0.45f;
        const float wet = mix * 0.85f;
        chL = chL * dry + outL * wet;
        chR = chR * dry + outR * wet;
    }

private:
    std::vector<float> m_combL[4], m_combR[4];
    std::vector<float> m_apL[2], m_apR[2];
    size_t m_combIdxL[4]{}, m_combIdxR[4]{};
    size_t m_apIdxL[2]{}, m_apIdxR[2]{};
    float m_combLpL[4]{}, m_combLpR[4]{};
};

// Full stereo DSP FX chain
class DspChain {
public:
    void prepare(double sampleRate) {
        m_sr = sampleRate;
        m_bpHigh.setHighPass(m_sr, 450.0, 0.707);
        m_bpLow.setLowPass(m_sr, 3200.0, 0.707);
        m_subExtract.setLowPass(m_sr, 95.0, 0.8);
        m_subSmooth.setLowPass(m_sr, 72.0, 0.9);
        m_dcBlock.setHighPass(m_sr, 24.0, 0.707);
        updateCoeffs(m_lastFx, true);
    }

    void reset() {
        m_subShelf.reset();
        m_bassPeak.reset();
        m_midPeak.reset();
        m_trebleShelf.reset();
        m_bpHigh.reset();
        m_bpLow.reset();
        m_subExtract.reset();
        m_subSmooth.reset();
        m_dcBlock.reset();
        m_reverb.reset();
        m_subEnv = 0.f;
        m_subFlip = 1.f;
        m_prevSub = 0.f;
        m_crushHoldL = m_crushHoldR = 0.f;
        m_crushCounter = 0;
    }

    void updateCoeffs(const FxSettings& fx, bool force = false) {
        if (force || std::fabs(fx.subBassDb - m_lastFx.subBassDb) > 0.05f) {
            m_subShelf.setLowShelf(m_sr, 60.0, std::clamp(fx.subBassDb, -24.f, 30.f), 0.75);
        }
        if (force || std::fabs(fx.bassDb - m_lastFx.bassDb) > 0.05f) {
            m_bassPeak.setPeaking(m_sr, 145.0, std::clamp(fx.bassDb, -24.f, 28.f), 0.9);
        }
        if (force || std::fabs(fx.midDb - m_lastFx.midDb) > 0.05f) {
            m_midPeak.setPeaking(m_sr, 900.0, std::clamp(fx.midDb, -24.f, 24.f), 1.0);
        }
        if (force || std::fabs(fx.trebleDb - m_lastFx.trebleDb) > 0.05f) {
            m_trebleShelf.setHighShelf(m_sr, 6000.0, std::clamp(fx.trebleDb, -24.f, 24.f), 0.707);
        }
        m_lastFx = fx;
    }

    inline void processFrame(float& chL, float& chR, const FxSettings& fx, bool isLiveVoice = false) {
        if (!fx.enabled) return;

        // 1) Optional Sub-Harmonic meme rumble generator (strictly gated so silence NEVER triggers rumble!)
        if (fx.subHarmonic > 0.01f) {
            float subL = chL, subR = chR;
            m_subExtract.process(subL, subR);
            float mono = 0.5f * (subL + subR);
            float env = std::fabs(mono);
            m_subEnv = (env > m_subEnv) ? (m_subEnv * 0.90f + env * 0.10f)
                                        : (m_subEnv * 0.9990f + env * 0.0010f);
            // Only synthesize sub-harmonic when real audio energy is present!
            if (m_subEnv > (isLiveVoice ? 0.032f : 0.012f)) {
                if (m_prevSub <= 0.f && mono > 0.f) {
                    m_subFlip = -m_subFlip;
                }
                m_prevSub = mono;
                float sL = m_subFlip * m_subEnv;
                float sR = sL;
                m_subSmooth.process(sL, sR);
                float amt = fx.subHarmonic * (isLiveVoice ? 0.85f : 2.0f);
                chL += sL * amt;
                chR += sR * amt;
            } else {
                m_prevSub = mono;
            }
        }

        // 2) 4-band EQ
        if (std::fabs(fx.subBassDb) > 0.1f) m_subShelf.process(chL, chR);
        if (std::fabs(fx.bassDb) > 0.1f)    m_bassPeak.process(chL, chR);
        if (std::fabs(fx.midDb) > 0.1f)     m_midPeak.process(chL, chR);
        if (std::fabs(fx.trebleDb) > 0.1f)  m_trebleShelf.process(chL, chR);

        // 3) Megaphone / Radio Bandpass
        if (fx.bandpass) {
            m_bpHigh.process(chL, chR);
            m_bpLow.process(chL, chR);
            chL *= 1.65f;
            chR *= 1.65f;
        }

        // 4) Zero-DC Analog Drive / Overdrive (loudness-matched, zero bias!)
        if (fx.drive > 0.01f) {
            float effDrive = isLiveVoice ? (fx.drive * 0.42f) : fx.drive;
            float k = 1.0f + effDrive * 12.0f;
            // Drive straight into tanh and scale close to full-scale 0.96f so distortion hits LOUD, not muffled!
            chL = std::tanh(chL * k) * 0.96f;
            chR = std::tanh(chR * k) * 0.96f;
        }

        // 5) Bitcrusher (Deep Fried!)
        if (fx.bitcrush > 0.01f) {
            float effBc = isLiveVoice ? (fx.bitcrush * 0.55f) : fx.bitcrush;
            int hold = 1 + static_cast<int>(effBc * 10.0f);
            float steps = std::max(3.0f, 32.0f * (1.0f - effBc * 0.85f));
            if (m_crushCounter++ >= hold) {
                m_crushCounter = 0;
                m_crushHoldL = std::round(std::clamp(chL, -1.f, 1.f) * steps) / steps;
                m_crushHoldR = std::round(std::clamp(chR, -1.f, 1.f) * steps) / steps;
            }
            chL = chL * (1.f - effBc) + m_crushHoldL * effBc;
            chR = chR * (1.f - effBc) + m_crushHoldR * effBc;
        }

        // 6) Reverb (Slowed + Reverb!)
        if (fx.reverb > 0.01f) {
            m_reverb.process(chL, chR, fx.reverb);
        }

        // 7) DC blocker / sub-sonic filter prevents thumps & mic driver corruption
        m_dcBlock.process(chL, chR);
    }

private:
    double m_sr = kSampleRate;
    FxSettings m_lastFx;
    Biquad m_subShelf, m_bassPeak, m_midPeak, m_trebleShelf;
    Biquad m_bpHigh, m_bpLow;
    Biquad m_subExtract, m_subSmooth, m_dcBlock;
    SimpleReverb m_reverb;

    float m_subEnv = 0.f;
    float m_subFlip = 1.f;
    float m_prevSub = 0.f;
    float m_crushHoldL = 0.f, m_crushHoldR = 0.f;
    int m_crushCounter = 0;
};

// Smooth low-latency Noise Gate for live microphone input (eliminates hiss & random FX triggers in silence!)
class NoiseGate {
public:
    void reset() {
        m_gain = 0.f;
        m_holdSamples = 0;
    }

    inline float process(float chL, float chR, float threshDb) {
        float threshLin = DbToLinear(std::clamp(threshDb, -70.f, -15.f));
        float peak = std::max(std::fabs(chL), std::fabs(chR));
        if (peak >= threshLin) {
            m_holdSamples = static_cast<int>(kSampleRate * 0.14); // 140ms hold avoids chopping word tails
            m_gain += (1.0f - m_gain) * 0.08f;                    // fast ~0.3ms open
        } else if (m_holdSamples > 0) {
            --m_holdSamples;
            // keep open smoothly during brief pauses between syllables
        } else {
            m_gain *= 0.9985f;                                    // smooth ~20ms close
            if (m_gain < 0.0005f) m_gain = 0.f;                   // true digital silence
        }
        return m_gain;
    }

private:
    float m_gain = 0.f;
    int m_holdSamples = 0;
};

// Apply Mic Boost gain (0..+48 dB) with fast, punchy, non-pumping limiting/saturation/hard-clip
inline void ApplyBoostLimiter(float& chL, float& chR, float gainLin, BoostClipMode mode, float& limEnv) {
    chL *= gainLin;
    chR *= gainLin;

    switch (mode) {
        case BoostClipMode::Limiter: {
            float peak = std::max(std::fabs(chL), std::fabs(chR));
            if (peak > 0.98f) {
                float target = 0.98f / peak;
                limEnv = (target < limEnv) ? target : (limEnv * 0.990f + target * 0.010f);
            } else {
                // Fast ~35ms recovery prevents a single drum hit from ducking the whole track quiet!
                limEnv = std::min(1.0f, limEnv * 0.994f + 1.0f * 0.006f);
            }
            chL = std::clamp(chL * limEnv, -0.995f, 0.995f);
            chR = std::clamp(chR * limEnv, -0.995f, 0.995f);
            break;
        }
        case BoostClipMode::Saturate: {
            // Clean full-scale soft saturation (keeps punch loud right up to 0.99!)
            chL = std::tanh(chL * 1.25f) * 0.99f;
            chR = std::tanh(chR * 1.25f) * 0.99f;
            break;
        }
        case BoostClipMode::HardClip: {
            // Full-scale brickwall meme loudness!
            chL = std::clamp(chL, -0.995f, 0.995f);
            chR = std::clamp(chR, -0.995f, 0.995f);
            break;
        }
    }
}

// Transparent soft-knee output ceiling for speaker ears (keeps clean audio 100% loud without tanh dulling!)
inline float SoftCeiling(float x) {
    float a = std::fabs(x);
    if (a <= 0.88f) return x;
    float s = (x >= 0.f) ? 1.f : -1.f;
    float excess = (a - 0.88f) / 0.12f;
    return s * (0.88f + 0.115f * std::tanh(excess));
}

// In-place radix-2 Cooley-Tukey FFT
inline void ComputeFFT(float* real, float* imag, int n) {
    // Bit-reversal permutation
    int j = 0;
    for (int i = 1; i < n; ++i) {
        int bit = n >> 1;
        while (j & bit) {
            j ^= bit;
            bit >>= 1;
        }
        j ^= bit;
        if (i < j) {
            std::swap(real[i], real[j]);
            std::swap(imag[i], imag[j]);
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        double ang = -2.0 * kPi / len;
        float wlenR = static_cast<float>(std::cos(ang));
        float wlenI = static_cast<float>(std::sin(ang));
        for (int i = 0; i < n; i += len) {
            float wR = 1.0f, wI = 0.0f;
            int half = len >> 1;
            for (int k = 0; k < half; ++k) {
                float uR = real[i + k];
                float uI = imag[i + k];
                float vR = real[i + k + half] * wR - imag[i + k + half] * wI;
                float vI = real[i + k + half] * wI + imag[i + k + half] * wR;
                real[i + k] = uR + vR;
                imag[i + k] = uI + vI;
                real[i + k + half] = uR - vR;
                imag[i + k + half] = uI - vI;
                float nxtR = wR * wlenR - wI * wlenI;
                wI = wR * wlenI + wI * wlenR;
                wR = nxtR;
            }
        }
    }
}

} // namespace bd
