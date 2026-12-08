#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace pulseform {

// Original plate-style FDN: four input all-passes, eight modulated delay
// lines, orthogonal feedback and frequency-dependent decay. Buffers are only
// allocated in prepare(), never in the audio callback.
class Plate {
public:
    void prepare(double sampleRate)
    {
        rate = sampleRate;
        constexpr std::array diffusionMs { 4.77, 6.91, 10.31, 12.97 };
        constexpr std::array delayMs { 29.7, 37.1, 41.1, 43.7, 53.3, 59.9, 67.7, 73.9 };
        for (std::size_t i = 0; i < diffusers.size(); ++i)
            diffusers[i].prepare(std::max(1, int(rate * diffusionMs[i] * 0.001)));
        for (std::size_t i = 0; i < lines.size(); ++i) {
            lengths[i] = std::max(2, int(rate * delayMs[i] * 0.001));
            lines[i].prepare(lengths[i] + int(rate * 0.001) + 3);
        }
        damp.fill(0); phase = 0; highpass = 0;
        smoothing = 1.0 - std::exp(-1.0 / (rate * 0.03));
        hpAlpha = 1.0 - std::exp(-2.0 * std::numbers::pi * 100.0 / rate);
        set(1800, 60);
        alpha = targetAlpha;
        feedback = targetFeedback;
    }
    void set(int decayMs, int brightness) noexcept
    {
        const auto seconds = std::clamp(decayMs, 300, 6000) * 0.001;
        for (std::size_t i = 0; i < lines.size(); ++i)
            targetFeedback[i] = std::pow(10.0, -3.0 * lengths[i] / (rate * seconds));
        const auto hz = 900.0 * std::pow(16000.0 / 900.0, std::clamp(brightness, 0, 100) * 0.01);
        targetAlpha = 1.0 - std::exp(-2.0 * std::numbers::pi * std::min(hz, rate * 0.4) / rate);
    }
    float process(float input) noexcept
    {
        const auto output = processStereo(input);
        return (output[0] + output[1]) * 0.5f;
    }

    std::array<float, 2> processStereo(float input) noexcept
    {
        highpass += hpAlpha * (input - highpass);
        auto diffused = double(input) - highpass;
        for (auto& diffuser : diffusers) {
            const auto delayed = diffuser.read();
            const auto out = delayed - 0.65 * diffused;
            diffuser.write(static_cast<float>(diffused + 0.65 * out));
            diffused = out;
        }
        alpha += smoothing * (targetAlpha - alpha);
        std::array<double, 8> scatter {};
        double wet = 0, side = 0;
        for (std::size_t i = 0; i < lines.size(); ++i) {
            const auto modulation = std::sin(phase * (1.0 + i * 0.071) + i * 1.7) * rate * 0.00025;
            const auto signal = lines[i].readFractional(lengths[i] + modulation);
            damp[i] += alpha * (signal - damp[i]);
            feedback[i] += smoothing * (targetFeedback[i] - feedback[i]);
            scatter[i] = damp[i] * feedback[i];
            wet += signal * (i % 3 == 0 ? -1.0 : 1.0);
            side += signal * (i % 2 == 0 ? -1.0 : 1.0);
        }
        // Normalised Hadamard transform preserves feedback energy.
        for (int stride = 1; stride < 8; stride *= 2)
            for (int base = 0; base < 8; base += stride * 2)
                for (int j = 0; j < stride; ++j) {
                    const auto a = scatter[std::size_t(base + j)], b = scatter[std::size_t(base + j + stride)];
                    scatter[std::size_t(base + j)] = a + b;
                    scatter[std::size_t(base + j + stride)] = a - b;
                }
        for (std::size_t i = 0; i < lines.size(); ++i)
            lines[i].write(static_cast<float>(scatter[i] * 0.35355339059 + diffused * (i % 2 == 0 ? 0.25 : -0.25)));
        phase += 2.0 * std::numbers::pi * 0.17 / rate;
        // No phase wrapping: all modulation frequencies remain continuous.
        return { static_cast<float>(wet * 0.22 + side * 0.14), static_cast<float>(wet * 0.22 - side * 0.14) };
    }
private:
    struct Delay {
        std::vector<float> samples;
        int position = 0;
        void prepare(int size) { samples.assign(std::size_t(size), 0); position = 0; }
        float read() const noexcept { return samples[std::size_t(position)]; }
        float readFractional(double delay) const noexcept
        {
            const auto size = int(samples.size());
            auto readPosition = position - delay;
            if (readPosition < 0) readPosition += size;
            const auto first = int(readPosition);
            const auto fraction = static_cast<float>(readPosition - first);
            return std::lerp(samples[std::size_t(first)], samples[std::size_t((first + 1) % size)], fraction);
        }
        void write(float value) noexcept { samples[std::size_t(position)] = value; position = (position + 1) % int(samples.size()); }
    };
    std::array<Delay, 4> diffusers;
    std::array<Delay, 8> lines;
    std::array<int, 8> lengths {};
    std::array<double, 8> damp {}, feedback {}, targetFeedback {};
    double rate = 48000, alpha = 0.5, targetAlpha = 0.5, smoothing = 0.001, phase = 0, hpAlpha = 0.01, highpass = 0;
};

} // namespace pulseform
