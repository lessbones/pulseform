#pragma once

#include "core/ChowHysteresis.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace pulseform {

// Jiles-Atherton magnetisation and NR4 integration adapted from CHOW Tape
// (Jatin Chowdhury, GPL-3.0); see THIRD_PARTY.md. Pulseform adds its own
// four-times resampling, soft input conditioning, tone loss and output stage.
class Tape {
public:
    void prepare(double sampleRate) noexcept
    {
        *this = Tape{};
        dt = 1.0 / (sampleRate * 4.0);
        smoothing = 1.0 - std::exp(-1.0 / (0.015 * sampleRate));
        toneAlpha = 1.0 - std::exp(-2.0 * std::numbers::pi * 14000.0 * dt);
        hissHighAlpha = 1.0 - std::exp(-2.0 * std::numbers::pi * 350.0 / sampleRate);
        hissLowAlpha = 1.0 - std::exp(-2.0 * std::numbers::pi * std::min(12000.0, sampleRate * 0.4) / sampleRate);
        dcAlpha = 1.0 - std::exp(-2.0 * std::numbers::pi * 12.0 * dt);
        // Fixed tape formulation; drive is the recording level feeding it.
        hp.M_s = 1.25;
        hp.a = 0.52;
        hp.c = 0.65;
        hp.nc = 1.0 - hp.c;
        hp.M_s_oa = hp.M_s / hp.a;
        hp.M_s_oa_talpha = hp.alpha * hp.M_s_oa;
        hp.M_s_oa_tc = hp.c * hp.M_s_oa;
        hp.M_s_oa_tc_talpha = hp.alpha * hp.M_s_oa_tc;
        hp.M_s_oaSq_tc_talpha = hp.M_s_oa_tc_talpha / hp.a;
        hp.M_s_oaSq_tc_talphaSq = hp.alpha * hp.M_s_oaSq_tc_talpha;
    }

    void set(int driveDb, int wetPercent, int hissDb = -96) noexcept
    {
        targetDrive = std::pow(10.0, std::clamp(driveDb, 0, 36) / 20.0);
        targetHiss = hissDb <= -96 ? 0.0 : std::pow(10.0, std::clamp(hissDb, -95, -24) / 20.0);
        targetMix = std::clamp(wetPercent, 0, 100) * 0.01;
    }

    float process(float input, float noiseGain = 1.0f) noexcept
    {
        drive += smoothing * (targetDrive - drive);
        mix += smoothing * (targetMix - mix);
        hiss += smoothing * (targetHiss - hiss);
        noiseState ^= noiseState << 13;
        noiseState ^= noiseState >> 17;
        noiseState ^= noiseState << 5;
        const auto white = double(noiseState >> 8) * (2.0 / 16777216.0) - 1.0;
        hissHigh += hissHighAlpha * (white - hissHigh);
        hissLow += hissLowAlpha * ((white - hissHigh) - hissLow);
        // Always clock the tape state so bypass and mix moves have no stale tail.
        double wet = 0.0;
        for (int sub = 1; sub <= 4; ++sub) {
            const auto up = std::lerp(previous, double(input), sub * 0.25);
            // Smoothly bound the field for solver stability even at +36 dB.
            const auto field = 6.0 * std::tanh(up * drive / 6.0);
            const auto derivative = 1.75 * (field - lastField) / dt - 0.75 * lastDerivative;
            const auto lastSlope = HysteresisOps::hysteresisFunc<double>(magnetisation, lastField, lastDerivative, hp);
            auto next = magnetisation;
            for (int iteration = 0; iteration < 4; ++iteration) {
                const auto slope = HysteresisOps::hysteresisFunc<double>(next, field, derivative, hp);
                const auto prime = HysteresisOps::hysteresisFuncPrime<double>(derivative, slope, hp);
                next -= (next - magnetisation - dt / 1.9 * (slope + lastSlope)) / (1.0 - dt / 1.9 * prime);
            }
            if (!std::isfinite(next) || std::abs(next) > 3.0) {
                // Deterministic bounded fallback for an ill-conditioned solve.
                next = hp.M_s * std::tanh(field / hp.a);
            }
            magnetisation = next;
            lastField = field;
            lastDerivative = derivative;
            dc += dcAlpha * (next - dc);
            // Cascaded one-poles remove ultrasonic products before decimation.
            loss1 += toneAlpha * ((next - dc) - loss1);
            loss2 += toneAlpha * (loss1 - loss2);
            wet = loss2;
        }
        previous = input;
        const auto blended = std::lerp(double(input), wet * 1.25 + hissLow * 1.732 * hiss * noiseGain, mix);
        // Smooth, bounded safety curve with no hard-clipped samples. Dry path
        // uses this too, so simultaneous loud modules remain safe.
        return static_cast<float>(blended / std::sqrt(1.0 + blended * blended));
    }

private:
    HysteresisOps::HysteresisState hp;
    double dt = 1.0 / 192000.0, smoothing = 0.001, toneAlpha = 0.3, dcAlpha = 0.0004;
    double magnetisation = 0, lastField = 0, lastDerivative = 0;
    double previous = 0, dc = 0, loss1 = 0, loss2 = 0;
    std::uint32_t noiseState = 0x71a9c3u;
    double hiss = 0, targetHiss = 0, hissHigh = 0, hissLow = 0;
    double hissHighAlpha = 0.04, hissLowAlpha = 0.8;
    double drive = 1, targetDrive = 1, mix = 0, targetMix = 0;
};

} // namespace pulseform
