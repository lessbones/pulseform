#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace pulseform {

// Original fixed mastering preset: five complementary bands, gentle soft-knee
// compression and 3 ms look-ahead peak limiting. Not a Waves preset/algorithm.
// The dry signal shares the delay so switching never jumps the audio timeline.
class MasterCompressor {
public:
    void prepare(double sampleRate) noexcept
    {
        *this = MasterCompressor{};
        delay = std::clamp(int(std::ceil(sampleRate * 0.003)), 1, int(capacity) - 1);
        constexpr std::array cutoffs { 120.0, 500.0, 2000.0, 8000.0 };
        for (std::size_t i = 0; i < cutoffs.size(); ++i)
            alpha[i] = 1.0 - std::exp(-2.0 * std::numbers::pi * std::min(cutoffs[i], sampleRate * 0.4) / sampleRate);
        attack = 1.0 - std::exp(-1.0 / (sampleRate * 0.004));
        release = 1.0 - std::exp(-1.0 / (sampleRate * 0.14));
        limiterRelease = 1.0 - std::exp(-1.0 / (sampleRate * 0.08));
        blendSmoothing = 1.0 - std::exp(-1.0 / (sampleRate * 0.015));
    }

    void setEnabled(bool enabled) noexcept { targetBlend = enabled ? 1.0 : 0.0; }

    int latencySamples() const noexcept { return delay; }
    float gainReductionDb() const noexcept { return reductionDb; }

    float process(float input) noexcept { return process(input, input)[0]; }

    std::array<float, 2> process(float left, float right) noexcept
    {
        const std::array<double, 2> input { left, right };
        std::array<std::array<double, 5>, 2> bands {};
        for (std::size_t channel = 0; channel < input.size(); ++channel) {
            double previous = 0;
            for (std::size_t i = 0; i < alpha.size(); ++i) {
                auto& first = filter1[channel][i];
                auto& second = filter2[channel][i];
                first += alpha[i] * (input[channel] - first);
                second += alpha[i] * (first - second);
                bands[channel][i] = second - previous;
                previous = second;
            }
            bands[channel].back() = input[channel] - previous;
        }
        constexpr std::array thresholds { -22.0, -23.0, -24.0, -25.0, -27.0 };
        std::array<double, 2> compressed {};
        double strongestReduction = 0;
        for (std::size_t i = 0; i < envelope.size(); ++i) {
            const auto magnitude = std::max(std::abs(bands[0][i]), std::abs(bands[1][i]));
            // Slow decay follows sustained energy, with a faster response to peaks.
            envelope[i] += (magnitude > envelope[i] ? attack : release) * (magnitude - envelope[i]);
            const auto over = 20.0 * std::log10(std::max(envelope[i], 1.0e-12)) - thresholds[i];
            constexpr double knee = 6.0, slope = 1.0 - 1.0 / 2.5;
            const auto reduction = over <= -knee * 0.5 ? 0.0
                : over >= knee * 0.5 ? slope * over
                : slope * (over + knee * 0.5) * (over + knee * 0.5) / (2.0 * knee);
            strongestReduction = std::max(strongestReduction, reduction);
            const auto gain = reduction == 0 ? 1.0 : std::pow(10.0, -reduction / 20.0);
            for (std::size_t channel = 0; channel < input.size(); ++channel)
                compressed[channel] += bands[channel][i] * gain;
        }
        constexpr double makeup = 1.883649089; // +5.5 dB
        for (std::size_t channel = 0; channel < input.size(); ++channel)
            wet[position][channel] = compressed[channel] * makeup;
        dry[position] = input;
        bandReduction[position] = strongestReduction;
        peaks[position] = std::max(std::abs(wet[position][0]), std::abs(wet[position][1]));
        double peak = 0;
        for (int i = 0; i <= delay; ++i)
            peak = std::max(peak, peaks[(position + capacity - std::size_t(i)) % capacity]);
        constexpr double ceiling = 0.891250938; // -1 dBFS sample-peak ceiling
        const auto targetGain = std::min(1.0, ceiling / std::max(peak, 1.0e-12));
        limiterGain = targetGain < limiterGain ? targetGain
            : limiterGain + limiterRelease * (targetGain - limiterGain);
        const auto read = (position + capacity - std::size_t(delay)) % capacity;
        blend += blendSmoothing * (targetBlend - blend);
        const auto limitingDb = limiterGain < 1.0 ? -20.0 * std::log10(limiterGain) : 0.0;
        const auto appliedDb = bandReduction[read] + limitingDb;
        reductionDb = static_cast<float>(appliedDb * blend);
        std::array<float, 2> output {};
        for (std::size_t channel = 0; channel < output.size(); ++channel)
            output[channel] = static_cast<float>(std::lerp(dry[read][channel], wet[read][channel] * limiterGain, blend));
        position = (position + 1) % capacity;
        return output;
    }

private:
    static constexpr std::size_t capacity = 1024;
    std::array<std::array<double, 2>, capacity> wet {}, dry {};
    std::array<double, capacity> peaks {}, bandReduction {};
    float reductionDb = 0.0f;
    std::array<double, 4> alpha {};
    std::array<std::array<double, 4>, 2> filter1 {}, filter2 {};
    std::array<double, 5> envelope {};
    std::size_t position = 0;
    int delay = 144;
    double attack = 0.005, release = 0.0001, limiterRelease = 0.0002, blendSmoothing = 0.001;
    double blend = 0, targetBlend = 0, limiterGain = 1;
};

} // namespace pulseform
