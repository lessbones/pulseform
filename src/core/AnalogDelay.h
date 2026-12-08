#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace pulseform {

enum class DelayDivision { free, sixteenth, eighthTriplet, eighth, dottedEighth, quarter, half, count };

inline double echoSeconds(DelayDivision division, double tempo, int milliseconds) noexcept
{
    constexpr std::array beats { 0.0, 0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 2.0 };
    const auto mode = std::clamp(static_cast<int>(division), 0, static_cast<int>(beats.size()) - 1);
    if (mode == 0) return std::clamp(milliseconds, 20, 2000) * 0.001;
    return beats[static_cast<std::size_t>(mode)] * 60.0 / std::clamp(tempo, 40.0, 240.0);
}

class AnalogDelay {
public:
    void prepare(double sampleRate)
    {
        rate = sampleRate;
        buffer.assign(static_cast<std::size_t>(std::ceil(rate * 3.02)) + 2, {});
        position = 0;
        phase = 0;
        low = {};
        bass = {};
        smoothing = static_cast<float>(1.0 - std::exp(-1.0 / (rate * 0.025)));
        highpass = coefficient(105.0);
    }

    void set(double seconds, int repeats, int tone, int wow, bool pingPong) noexcept
    {
        targetTime = static_cast<float>(std::clamp(seconds, 0.020, 3.0) * rate);
        targetFeedback = std::clamp(repeats, 0, 92) * 0.01f;
        const auto cutoff = 650.0 * std::pow(10500.0 / 650.0, std::clamp(tone, 0, 100) * 0.01);
        targetLowpass = coefficient(cutoff);
        targetMod = std::clamp(wow, 0, 100) * 0.000025f * static_cast<float>(rate);
        targetCross = pingPong ? 1.0f : 0.0f;
    }

    void snapControls() noexcept
    {
        time = targetTime;
        feedback = targetFeedback;
        lowpass = targetLowpass;
        modulation = targetMod;
        cross = targetCross;
    }

    std::array<float, 2> process(const std::array<float, 2>& input) noexcept
    {
        time += smoothing * (targetTime - time);
        feedback += smoothing * (targetFeedback - feedback);
        lowpass += smoothing * (targetLowpass - lowpass);
        modulation += smoothing * (targetMod - modulation);
        cross += smoothing * (targetCross - cross);

        std::array<float, 2> wet {};
        const auto wobble = modulation == 0 ? 0.0f : modulation * std::sin(phase);
        for (std::size_t channel = 0; channel < wet.size(); ++channel) {
            const auto delay = time + (channel == 0 ? wobble : -wobble);
            auto read = static_cast<double>(position) - delay;
            if (read < 0) read += static_cast<double>(buffer.size());
            const auto first = static_cast<std::size_t>(read);
            const auto second = first + 1 == buffer.size() ? 0 : first + 1;
            const auto sample = std::lerp(buffer[first][channel], buffer[second][channel],
                                          static_cast<float>(read - first));
            bass[channel] += highpass * (sample - bass[channel]);
            low[channel] += lowpass * ((sample - bass[channel]) - low[channel]);
            wet[channel] = low[channel];
        }

        // Cross-feed sends each repeat to the opposite side in ping-pong mode.
        const std::array pingInput { (input[0] + input[1]) * 0.70710678f, 0.0f };
        for (std::size_t channel = 0; channel < wet.size(); ++channel) {
            const auto loop = feedback * std::lerp(wet[channel], wet[1 - channel], cross);
            buffer[position][channel] = soften(std::lerp(input[channel], pingInput[channel], cross) + loop);
        }
        if (++position == buffer.size()) position = 0;
        phase += static_cast<float>(2.0 * std::numbers::pi * 0.42 / rate);
        if (phase >= 2.0f * std::numbers::pi_v<float>) phase -= 2.0f * std::numbers::pi_v<float>;
        return wet;
    }

private:
    float coefficient(double hz) const noexcept
    {
        return static_cast<float>(1.0 - std::exp(-2.0 * std::numbers::pi * std::min(hz, rate * 0.42) / rate));
    }

    static float soften(float sample) noexcept
    {
        return sample / (1.0f + 0.32f * std::abs(sample));
    }

    std::vector<std::array<float, 2>> buffer;
    std::array<float, 2> bass {}, low {};
    std::size_t position = 0;
    double rate = 48000;
    float phase = 0, smoothing = 0.001f, highpass = 0.01f;
    float time = 12000, feedback = 0, lowpass = 0.2f, modulation = 0, cross = 0;
    float targetTime = 12000, targetFeedback = 0, targetLowpass = 0.2f, targetMod = 0, targetCross = 0;
};

} // namespace pulseform
