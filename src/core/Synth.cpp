#include "core/Synth.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace pulseform {
namespace {

constexpr float tau = 2.0f * std::numbers::pi_v<float>;
constexpr float unit(float value) { return value * 0.01f; }
float fall(float time, float seconds) { return std::exp(-time / seconds); }
float env(float time, float attack, float decay)
{
    return std::min(1.0f, time / attack) * fall(time, decay);
}

float bend(float time, float hz, float span, float glide)
{
    return tau * (hz * time + span * glide * (1.0f - fall(time, glide)));
}

float squareBank(float time, float pitch)
{
    constexpr std::array ratios { 1.0f, 1.342f, 1.701f, 1.962f, 2.543f, 3.417f };
    float sum = 0.0f;
    for (const auto ratio : ratios) {
        const auto phase = time * pitch * ratio;
        sum += phase - std::floor(phase) < 0.5f ? 1.0f : -1.0f;
    }
    return sum / static_cast<float>(ratios.size());
}

} // namespace

void Hit::Lowpass::reset(float frequency, float rate) noexcept
{
    state = 0.0f;
    alpha = 1.0f - std::exp(-tau * std::clamp(frequency, 0.0f, rate * 0.42f) / rate);
}

float Hit::Lowpass::next(float input, float coefficient) noexcept
{
    state += coefficient * (input - state);
    return state;
}

void Hit::start(Voice voice, const Patch& newPatch, double sampleRate, std::uint32_t seed) noexcept
{
    using enum Parameter;
    type = voice;
    patch = newPatch;
    const auto rate = static_cast<float>(sampleRate);
    inverseRate = 1.0f / rate;
    random = seed == 0 ? 1u : seed;
    decaySeconds = std::max(0.001f, patch[index(decay)] * 0.001f);
    pitchHz = patch[index(pitch)];
    sweepAmount = patch[index(sweep)];
    spreadSeconds = patch[index(spread)] * 0.001f;
    gain = unit(patch[index(level)]) * std::sqrt(unit(patch[index(velocity)]));
    driveMix = unit(patch[index(drive)]);
    driveGain = 1.0f + driveMix * 4.0f;
    driveScale = driveMix / std::tanh(driveGain);
    const auto toneHz = static_cast<float>(patch[index(tone)]);

    switch (voice) {
        case Voice::kick:
            lower.reset(1400, rate);
            upper.reset(7400, rate);
            mix = unit(patch[index(click)]);
            break;
        case Voice::snare:
            lower.reset(toneHz * 0.43f, rate);
            upper.reset(toneHz * 2.0f, rate);
            mix = unit(patch[index(snap)]);
            break;
        case Voice::clap:
            lower.reset(toneHz * 0.57f, rate);
            upper.reset(toneHz * 2.25f, rate);
            mix = unit(patch[index(tail)]);
            break;
        case Voice::closedHat:
        case Voice::openHat:
            lower.reset(toneHz, rate);
            mix = unit(patch[index(metal)]);
            break;
        case Voice::crash:
            lower.reset(toneHz, rate);
            upper.reset(toneHz * 1.85f, rate);
            mix = unit(patch[index(metal)]);
            break;
        case Voice::claves:
            mix = unit(patch[index(overtone)]);
            break;
        case Voice::tom:
            mix = unit(patch[index(fm)]);
            break;
        case Voice::count:
            break;
    }

    const auto extra = voice == Voice::clap ? spreadSeconds * 2.0f : 0.0f;
    frame = 0;
    length = static_cast<int>(std::ceil(rate * (decaySeconds * 1.4f + extra)));
    fadeFrames = std::max(1, static_cast<int>(rate * 0.006f));
    chokeFrames = -1;
}

float Hit::noise() noexcept
{
    random ^= random << 13;
    random ^= random >> 17;
    random ^= random << 5;
    return static_cast<float>(random >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

float Hit::noiseBand() noexcept
{
    const auto input = noise();
    return upper.next(input - lower.next(input));
}

float Hit::saturate(float sample) const noexcept
{
    return sample * (1.0f - driveMix) + std::tanh(sample * driveGain) * driveScale;
}

float Hit::soundAt(float time) noexcept
{
    switch (type) {
        case Voice::kick: {
            const auto body = std::sin(bend(time, pitchHz, sweepAmount * 2.5f, 0.027f)) *
                              env(time, 0.003f, decaySeconds / 4.9f);
            const auto attackTone = std::sin(bend(time, 510.0f, 1150.0f, 0.0018f));
            const auto click = (0.24f * attackTone + noiseBand()) * env(time, 0.0006f, 0.006f) * mix;
            return saturate(0.9f * body + 0.9f * click);
        }
        case Voice::snare: {
            const auto body = (std::sin(bend(time, pitchHz, 75.0f, 0.013f)) +
                              0.39f * std::sin(tau * pitchHz * 1.63f * time)) *
                              env(time, 0.001f, decaySeconds / 9.6f);
            const auto wires = noiseBand() * env(time, 0.0013f, decaySeconds / 5.5f);
            return saturate(body * (0.62f - mix * 0.46f) + wires * (0.18f + mix * 1.56f));
        }
        case Voice::clap: {
            const auto second = time - spreadSeconds;
            const auto third = time - 2.0f * spreadSeconds;
            auto bursts = env(time, 0.001f, 0.006f) * 0.75f;
            if (second >= 0.0f) bursts += env(second, 0.0008f, 0.006f) * 0.85f;
            if (third >= 0.0f)
                bursts += env(third, 0.0008f, 0.009f) + env(third, 0.008f, decaySeconds / 5.1f) * mix;
            return saturate(noiseBand() * bursts * 1.4f);
        }
        case Voice::closedHat:
        case Voice::openHat: {
            const auto signal = noise() * (1.0f - mix) + squareBank(time, pitchHz) * mix * 2.2f;
            return (signal - lower.next(signal)) * env(time, 0.0006f, decaySeconds / 4.3f) * 0.91f;
        }
        case Voice::crash: {
            const auto wash = unit(patch[index(Parameter::wash)]);
            const auto edge = noise() * (1.0f - mix) * (0.52f * fall(time, 0.047f) + wash * 0.68f);
            const auto shimmer = squareBank(time + 0.00019f * std::sin(time * 42.0f), 451.0f) * mix * 1.7f;
            const auto signal = edge + shimmer;
            const auto cutoff = std::lerp(lower.alpha, upper.alpha, fall(time, 0.063f));
            return (signal - lower.next(signal, cutoff)) * env(time, 0.0019f, decaySeconds / 3.6f) * 0.9f;
        }
        case Voice::claves:
            return std::sin(tau * pitchHz * time) * env(time, 0.0005f, decaySeconds / 6.0f) * 0.69f +
                   std::sin(tau * pitchHz * 2.47f * time) * env(time, 0.0004f, decaySeconds / 13.5f) * mix * 0.45f;
        case Voice::tom: {
            const auto modulator = std::sin(tau * pitchHz * 2.41f * time);
            const auto modulation = modulator * (mix * 4.0f) * fall(time, 0.018f);
            const auto body = std::sin(bend(time, pitchHz, sweepAmount * 2.0f, 0.042f) + modulation) *
                              env(time, 0.002f, decaySeconds / 4.9f);
            const auto overtone = std::sin(bend(time, pitchHz * 1.61f, sweepAmount * 1.7f, 0.027f)) *
                                  env(time, 0.0012f, decaySeconds / 7.5f);
            return saturate(body * 0.76f + overtone * 0.22f);
        }
        case Voice::count:
            return 0.0f;
    }
    return 0.0f;
}

void Hit::choke() noexcept
{
    if (isActive() && chokeFrames < 0)
        chokeFrames = fadeFrames;
}

float Hit::next() noexcept
{
    if (!isActive())
        return 0.0f;

    const auto remaining = std::min(length - frame - 1, chokeFrames < 0 ? length : chokeFrames - 1);
    const auto fade = std::min(1.0f, static_cast<float>(remaining) / static_cast<float>(fadeFrames));
    const auto time = static_cast<float>(frame++) * inverseRate;
    if (chokeFrames > 0)
        --chokeFrames;

    return soundAt(time) * gain * fade;
}

} // namespace pulseform
