#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>

namespace pulseform {

// Original sampler-inspired reduction: input filtering, fractional-rate sample
// and hold, amplitude quantisation, reconstruction filtering. Not an EPS model.
class Crusher {
public:
    void prepare(double sampleRate) noexcept
    {
        *this = Crusher{};
        rate = sampleRate;
        smoothing = 1.0 - std::exp(-1.0 / (rate * 0.01));
        set(false, 13, 26000);
    }
    void set(bool enabled, int bits, int sampleRate) noexcept
    {
        targetMix = enabled ? 1.0 : 0.0;
        increment = std::clamp(double(sampleRate), 2000.0, rate) / rate;
        scale = std::exp2(std::clamp(bits, 4, 16) - 1);
        const auto cutoff = std::min({ double(sampleRate) * 0.42, rate * 0.42, 18000.0 });
        alpha = 1.0 - std::exp(-2.0 * std::numbers::pi * cutoff / rate);
    }
    float process(float input) noexcept
    {
        input1 += alpha * (input - input1);
        input2 += alpha * (input1 - input2);
        if (phase >= 1.0) {
            phase -= 1.0;
            held = std::round(std::clamp(input2, -1.0, 1.0) * scale) / scale;
        }
        phase += increment;
        output += alpha * (held - output);
        mix += smoothing * (targetMix - mix);
        return static_cast<float>(std::lerp(double(input), output, mix));
    }
    static int bitsForAge(int age) noexcept
    {
        return std::clamp(int(std::lround(13.0 - std::clamp(age, 0, 100) * 0.09)), 4, 13);
    }
    static int rateForAge(int age) noexcept
    {
        return int(std::lround(52000.0 * std::pow(3000.0 / 52000.0, std::clamp(age, 0, 100) * 0.01)));
    }
private:
    double rate = 48000, smoothing = 0.002, alpha = 0.5, increment = 1, scale = 4096;
    double phase = 1, held = 0, input1 = 0, input2 = 0, output = 0, mix = 0, targetMix = 0;
};

} // namespace pulseform
