#include "SoundSynth.h"
#include "Types.h"
#include <cmath>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <functional>

namespace fs = std::filesystem;

namespace bd {

static constexpr double kTwoPi = 6.28318530717958647692;

static bool WriteWav16(const std::string& path, const std::vector<float>& stereoPcm, int sampleRate) {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;

    const uint32_t numSamples = static_cast<uint32_t>(stereoPcm.size());
    const uint16_t channels = 2;
    const uint16_t bitsPerSample = 16;
    const uint32_t dataSize = numSamples * sizeof(int16_t);
    const uint32_t byteRate = sampleRate * channels * bitsPerSample / 8;
    const uint16_t blockAlign = channels * bitsPerSample / 8;
    const uint32_t riffSize = 36 + dataSize;

    out.write("RIFF", 4);
    out.write(reinterpret_cast<const char*>(&riffSize), 4);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    uint32_t fmtSize = 16;
    uint16_t audioFmt = 1;
    out.write(reinterpret_cast<const char*>(&fmtSize), 4);
    out.write(reinterpret_cast<const char*>(&audioFmt), 2);
    out.write(reinterpret_cast<const char*>(&channels), 2);
    out.write(reinterpret_cast<const char*>(&sampleRate), 4);
    out.write(reinterpret_cast<const char*>(&byteRate), 4);
    out.write(reinterpret_cast<const char*>(&blockAlign), 2);
    out.write(reinterpret_cast<const char*>(&bitsPerSample), 2);
    out.write("data", 4);
    out.write(reinterpret_cast<const char*>(&dataSize), 4);

    std::vector<int16_t> buf(numSamples);
    for (uint32_t i = 0; i < numSamples; ++i) {
        float v = std::clamp(stereoPcm[i], -1.0f, 1.0f);
        buf[i] = static_cast<int16_t>(v * 32767.0f);
    }
    out.write(reinterpret_cast<const char*>(buf.data()), dataSize);
    return true;
}

static std::vector<float> SynthSound(double durationSec, std::function<void(double t, float& L, float& R)> fn) {
    size_t frames = static_cast<size_t>(durationSec * kSampleRate);
    std::vector<float> pcm(frames * 2, 0.f);
    for (size_t i = 0; i < frames; ++i) {
        double t = static_cast<double>(i) / kSampleRate;
        float L = 0.f, R = 0.f;
        fn(t, L, R);
        pcm[i * 2]     = std::clamp(L, -1.f, 1.f);
        pcm[i * 2 + 1] = std::clamp(R, -1.f, 1.f);
    }
    return pcm;
}

static float Noise(uint32_t& s) {
    s = s * 1664525u + 1013904223u;
    return (static_cast<float>((s >> 8) & 0xFFFF) / 32768.0f) - 1.0f;
}

std::vector<std::string> EnsureStarterSounds(const std::string& soundsDir) {
    std::vector<std::string> created;
    std::error_code ec;
    fs::create_directories(soundsDir, ec);

    // If user already has audio files, don't overwrite or duplicate
    bool hasAny = false;
    for (const auto& e : fs::directory_iterator(soundsDir, ec)) {
        if (e.is_regular_file()) {
            hasAny = true;
            break;
        }
    }
    if (hasAny) return created;

    auto make = [&](const std::string& filename, double dur, std::function<void(double, float&, float&)> fn) {
        std::string full = (fs::path(soundsDir) / filename).string();
        if (WriteWav16(full, SynthSound(dur, fn), kSampleRate)) {
            created.push_back(full);
        }
    };

    // 1. Vine Boom (iconic deep sub drop + transient thump)
    {
        double ph = 0.0;
        uint32_t rng = 12345;
        make("Vine Boom.wav", 1.85, [&](double t, float& L, float& R) {
            double freq = 145.0 * std::exp(-t * 4.8) + 38.0;
            ph += kTwoPi * freq / kSampleRate;
            float sub = static_cast<float>(std::sin(ph) * std::exp(-t * 2.1));
            float hit = Noise(rng) * static_cast<float>(std::exp(-t * 52.0)) * 0.65f;
            float click = static_cast<float>(std::sin(kTwoPi * 190.0 * t) * std::exp(-t * 36.0)) * 0.55f;
            float s = std::tanh((sub * 2.4f + hit + click) * 1.4f) * 0.92f;
            L = R = s;
        });
    }

    // 2. MLG Airhorn (triple-blast detuned brass chord!)
    {
        make("MLG Airhorn.wav", 1.9, [&](double t, float& L, float& R) {
            float env = 0.f;
            if (t < 0.22) env = 1.f;
            else if (t >= 0.26 && t < 0.48) env = 1.f;
            else if (t >= 0.52 && t < 1.85) env = static_cast<float>(std::exp(-(t - 0.52) * 1.35));
            float att = std::min(1.f, static_cast<float>(t * 90.0));
            const double freqs[5] = {466.16, 470.5, 462.0, 587.33, 932.33};
            float sumL = 0.f, sumR = 0.f;
            for (int k = 0; k < 5; ++k) {
                double f = freqs[k] * (1.0 + 0.008 * std::sin(kTwoPi * 7.5 * t + k));
                double saw = 2.0 * std::fmod(f * t, 1.0) - 1.0;
                double sq  = (std::sin(kTwoPi * f * t) > 0.0) ? 1.0 : -1.0;
                float w = static_cast<float>(saw * 0.65 + sq * 0.35);
                if (k % 2 == 0) sumL += w; else sumR += w;
            }
            float l = std::tanh((sumL * 0.5f + sumR * 0.25f) * 1.6f) * env * att * 0.72f;
            float r = std::tanh((sumR * 0.5f + sumL * 0.25f) * 1.6f) * env * att * 0.72f;
            L = l; R = r;
        });
    }

    // 3. 808 Bass Drop (long chest-shaking trap sub)
    {
        double ph = 0.0;
        make("808 Bass Drop.wav", 2.4, [&](double t, float& L, float& R) {
            double freq = 220.0 * std::exp(-t * 2.6) + 33.0;
            ph += kTwoPi * freq / kSampleRate;
            float s = static_cast<float>(std::sin(ph) * std::exp(-t * 0.85));
            s += static_cast<float>(std::sin(ph * 2.0) * std::exp(-t * 1.9)) * 0.35f;
            s = std::tanh(s * 2.1f) * 0.90f;
            L = R = s;
        });
    }

    // 4. Bruhh Sub Wobble
    {
        double ph = 0.0;
        make("Bruhh Wobble.wav", 1.5, [&](double t, float& L, float& R) {
            double lfo = std::sin(kTwoPi * (6.5 + t * 5.0) * t);
            double freq = 95.0 - t * 32.0 + lfo * 18.0;
            ph += kTwoPi * std::max(30.0, freq) / kSampleRate;
            float s = static_cast<float>(std::sin(ph) * 0.8 + std::sin(ph * 3.0) * 0.35);
            float env = static_cast<float>(std::min(1.0, t * 40.0) * std::exp(-t * 1.4));
            L = R = std::tanh(s * 2.0f) * env * 0.86f;
        });
    }

    // 5. Laser Zap Pew
    {
        double ph = 0.0;
        make("Laser Zap.wav", 0.55, [&](double t, float& L, float& R) {
            double freq = 1800.0 * std::exp(-t * 8.5) + 90.0;
            ph += kTwoPi * freq / kSampleRate;
            float s = static_cast<float>(std::sin(ph) * 0.7 + (2.0 * std::fmod(ph / kTwoPi, 1.0) - 1.0) * 0.3);
            float env = static_cast<float>(std::exp(-t * 4.5));
            L = s * env * 0.8f;
            R = s * env * 0.75f;
        });
    }

    // 6. Arcade Coin
    {
        make("Arcade Coin.wav", 0.65, [&](double t, float& L, float& R) {
            double f = (t < 0.09) ? 987.77 : 1318.51;
            double env = (t < 0.09) ? 1.0 : std::exp(-(t - 0.09) * 6.5);
            float s = static_cast<float>((std::sin(kTwoPi * f * t) > 0.0 ? 0.5 : -0.5) +
                                         0.5 * std::sin(kTwoPi * f * t));
            L = R = s * static_cast<float>(env) * 0.52f;
        });
    }

    // 7. Dramatic Dun-Dun-Dun!
    {
        make("Dramatic Hit.wav", 2.2, [&](double t, float& L, float& R) {
            float s = 0.f;
            auto hit = [&](double start, double root, double decay) {
                if (t < start) return 0.f;
                double dt = t - start;
                float env = static_cast<float>(std::exp(-dt * decay));
                double w = std::sin(kTwoPi * root * dt) +
                           0.6 * std::sin(kTwoPi * root * 1.189 * dt) + // minor 3rd
                           0.5 * std::sin(kTwoPi * root * 1.498 * dt) + // fifth
                           0.4 * std::sin(kTwoPi * root * 0.5 * dt);    // octave bass
                return std::tanh(static_cast<float>(w) * 1.35f) * env * 0.55f;
            };
            s += hit(0.00, 110.0, 5.5);
            s += hit(0.32, 103.8, 5.5);
            s += hit(0.64, 98.0,  1.8);
            L = R = std::clamp(s, -0.95f, 0.95f);
        });
    }

    // 8. Synth Beat Loop (great for testing Loop, Track Slider, FFT & Bass Boosted Meme!)
    {
        make("Neon Bass Beat.wav", 4.0, [&](double t, float& L, float& R) {
            double beatDur = 0.5; // 120 BPM
            double b = std::fmod(t, beatDur);
            int step = static_cast<int>(t / beatDur) % 8;
            // Kick on every beat
            double kFreq = 160.0 * std::exp(-b * 18.0) + 46.0;
            float kick = static_cast<float>(std::sin(kTwoPi * kFreq * b) * std::exp(-b * 7.5)) * 0.85f;
            // Bassline notes
            static const double notes[8] = {55.0, 55.0, 65.41, 73.42, 55.0, 55.0, 82.41, 73.42};
            double nf = notes[step];
            double saw = 2.0 * std::fmod(nf * t, 1.0) - 1.0;
            float bassEnv = static_cast<float>(std::exp(-std::fmod(t, 0.25) * 6.0));
            float bass = static_cast<float>(saw * 0.42 + std::sin(kTwoPi * nf * t) * 0.58) * bassEnv * 0.55f;
            // Lead arp
            double arpF = nf * (step % 2 == 0 ? 4.0 : 6.0);
            float arp = static_cast<float>(std::sin(kTwoPi * arpF * t) * std::exp(-std::fmod(t, 0.125) * 14.0)) * 0.22f;
            // Hi-hat on offbeat
            uint32_t hatRng = static_cast<uint32_t>(t * kSampleRate) * 747796405u + 2891336453u;
            double off = std::fmod(t + 0.25, 0.5);
            float hat = Noise(hatRng) * static_cast<float>(std::exp(-off * 42.0)) * 0.22f;
            L = std::tanh((kick + bass + arp * 1.15f + hat * 0.7f) * 1.15f) * 0.85f;
            R = std::tanh((kick + bass + arp * 0.85f + hat * 1.1f) * 1.15f) * 0.85f;
        });
    }

    return created;
}

} // namespace bd
