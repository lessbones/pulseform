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

void Hit::start(Voice voice, const Patch& newPatch, double sampleRate, std::uint32_t seed, double clockSeconds, double phaseOffset, bool snapPitch) noexcept
{
    using enum Parameter;
    type = voice;
    patch = newPatch;
    const auto rate = static_cast<float>(sampleRate);
    inverseRate = 1.0f / rate;
    random = seed == 0 ? 1u : seed;
    decaySeconds = std::max(0.001f, patch[index(decay)] * 0.001f);
    const auto frequency = pulseform::pitchHz(voice, patch[index(pitch)]);
    pitchHz = std::min(snapPitch ? midiNoteHz(nearestMidiNote(frequency)) : frequency, rate * 0.40f);
    sweepAmount = patch[index(sweep)];
    spreadSeconds = patch[index(spread)] * 0.001f;
    gain = unit(patch[index(level)]) * std::sqrt(unit(patch[index(velocity)]));
    driveMix = unit(patch[index(drive)]);
    driveGain = 1.0f + driveMix * 4.0f;
    driveScale = driveMix / std::tanh(driveGain);
    auto toneHz = static_cast<float>(patch[index(tone)]);
    if (voice == Voice::clap) toneHz *= pitchHz / 1700.0f;
    oscillatorTime = 0.0;
    amount = unit(patch[index(instability)]);
    const auto lfoRate = std::max(0.01, patch[index(wobbleRate)] * 0.01);
    lfoPhase = std::fmod(clockSeconds * lfoRate + phaseOffset, 1.0);
    wobbleLowpass.reset(static_cast<float>(patch[index(cutoff)]), rate);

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
        case Voice::block: {
            mix = unit(patch[index(overtone)]);
            const auto materialMix = unit(patch[index(material)]);
            const bool clave = voice == Voice::claves;
            const std::array woodRatios { 1.0f, clave ? 2.47f : 1.73f, 2.91f, 4.31f, 5.37f, 7.09f };
            constexpr std::array metalRatios { 1.0f, 1.51f, 2.13f, 2.76f, 3.83f, 5.14f };
            const std::array woodGains { 0.69f, clave ? mix * 0.45f : 0.30f,
                                         clave ? 0.0f : 0.18f, clave ? 0.0f : 0.09f, 0.0f, 0.0f };
            constexpr std::array metalGains { 0.48f, 0.34f, 0.23f, 0.17f, 0.12f, 0.09f };
            for (std::size_t i = 0; i < modes.size(); ++i) {
                const auto hz = pitchHz * std::lerp(woodRatios[i], metalRatios[i], materialMix);
                const auto bandLimit = std::clamp((0.42f - hz * inverseRate) / 0.08f, 0.0f, 1.0f);
                const auto metallic = metalGains[i] * (clave && i > 0 ? 0.45f + mix : 1.0f);
                const auto woodDecay = i == 0 ? 6.0f : 13.5f + float(i - 1) * 1.5f;
                modes[i] = { hz, bandLimit * std::lerp(woodGains[i], metallic, materialMix),
                             decaySeconds / std::lerp(woodDecay, 2.5f + float(i) * 0.38f, materialMix) };
            }
            lower.reset(std::lerp(1200.0f, 5500.0f, unit(patch[index(click)])), rate);
            break;
        }
        case Voice::tom:
            mix = unit(patch[index(fm)]);
            break;
        case Voice::bass:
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
    if (type == Voice::clap) {
        const auto hz = patch[index(Parameter::tone)] * pitchHz / 1700.0f
                      * std::exp2(drift * patch[index(Parameter::wobblePitch)] / 1200.0f);
        const auto lo = 1.0f - std::exp(-tau * std::clamp(hz * 0.57f * inverseRate, 0.0f, 0.42f));
        const auto hi = 1.0f - std::exp(-tau * std::clamp(hz * 2.25f * inverseRate, 0.0f, 0.42f));
        return upper.next(input - lower.next(input, lo), hi);
    }
    return upper.next(input - lower.next(input));
}

float Hit::saturate(float sample) const noexcept
{
    return sample * (1.0f - driveMix) + std::tanh(sample * driveGain) * driveScale;
}

float Hit::soundAt(float time) noexcept
{
    const auto osc = static_cast<float>(oscillatorTime);
    switch (type) {
        case Voice::kick: {
            const auto body = std::sin(bend(osc, pitchHz, sweepAmount * 2.5f, 0.027f)) *
                              env(time, 0.003f, decaySeconds / 4.9f);
            const auto attackTone = std::sin(bend(osc, 510.0f, 1150.0f, 0.0018f));
            const auto click = (0.24f * attackTone + noiseBand()) * env(time, 0.0006f, 0.006f) * mix;
            return saturate(0.9f * body + 0.9f * click);
        }
        case Voice::snare: {
            const auto body = (std::sin(bend(osc, pitchHz, 75.0f, 0.013f)) +
                              0.39f * std::sin(tau * pitchHz * 1.63f * osc)) *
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
            const auto signal = noise() * (1.0f - mix) + squareBank(osc, pitchHz) * mix * 2.2f;
            return (signal - lower.next(signal)) * env(time, 0.0006f, decaySeconds / 4.3f) * 0.91f;
        }
        case Voice::crash: {
            const auto wash = unit(patch[index(Parameter::wash)]);
            const auto edge = noise() * (1.0f - mix) * (0.52f * fall(time, 0.047f) + wash * 0.68f);
            const auto shimmer = squareBank(osc + 0.00019f * std::sin(osc * 42.0f), pitchHz) * mix * 1.7f;
            const auto signal = edge + shimmer;
            const auto cutoff = std::lerp(lower.alpha, upper.alpha, fall(time, 0.063f));
            return (signal - lower.next(signal, cutoff)) * env(time, 0.0019f, decaySeconds / 3.6f) * 0.9f;
        }
        case Voice::claves:
        case Voice::block: {
            float signal = 0.0f;
            for (std::size_t i = 0; i < modes.size(); ++i) {
                const auto& mode = modes[i];
                if (mode.gain == 0.0f) continue;
                signal += std::sin(tau * mode.frequency * osc) * mode.gain
                          * env(time, i == 0 ? 0.0005f : 0.0004f, mode.decay);
            }
            if (type == Voice::block && time < 0.014f)
                signal += lower.next(noise()) * unit(patch[index(Parameter::click)])
                          * 0.36f * env(time, 0.0003f, 0.0025f);
            return signal;
        }
        case Voice::tom: {
            const auto modulator = std::sin(tau * pitchHz * 2.41f * osc);
            const auto modulation = modulator * (mix * 4.0f) * fall(time, 0.018f);
            const auto body = std::sin(bend(osc, pitchHz, sweepAmount * 2.0f, 0.042f) + modulation) *
                              env(time, 0.002f, decaySeconds / 4.9f);
            const auto overtone = std::sin(bend(osc, pitchHz * 1.61f, sweepAmount * 1.7f, 0.027f)) *
                                  env(time, 0.0012f, decaySeconds / 7.5f);
            return saturate(body * 0.76f + overtone * 0.22f);
        }
        case Voice::bass: {
            const auto attack = std::max(1, int(patch[index(Parameter::attack)])) * 0.001f;
            return saturate(std::sin(tau * pitchHz * osc) * env(time, attack, decaySeconds / 3.0f) * 0.86f);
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

    using enum Parameter;
    drift = amount * (0.78f * std::sin(static_cast<float>(lfoPhase) * tau)
                         + 0.22f * std::sin(static_cast<float>(lfoPhase) * tau * 3.0f + 0.7f));
    auto signal = soundAt(time);
    // Integrate frequency rather than changing time*pitch: no phase jumps.
    oscillatorTime += inverseRate * std::exp2(drift * patch[index(wobblePitch)] / 1200.0f);
    lfoPhase += inverseRate * std::max(0.01, patch[index(wobbleRate)] * 0.01);
    if (lfoPhase >= 1.0) lfoPhase -= 1.0;
    const auto cutoffHz = std::max(200, int(patch[index(cutoff)]));
    if (cutoffHz < 20000 || (amount > 0 && patch[index(wobbleFilter)] > 0)) {
        const auto hz = cutoffHz * std::exp2(drift * unit(patch[index(wobbleFilter)]) * 4.0f);
        const auto coefficient = 1.0f - std::exp(-tau * std::clamp(hz * inverseRate, 0.0f, 0.42f));
        signal = wobbleLowpass.next(signal, coefficient);
    }
    const auto saturation = amount * unit(patch[index(wobbleDrive)]);
    if (saturation > 0) {
        const auto push = 1.0f + saturation * (1.0f + drift) * 6.0f;
        signal = std::lerp(signal, std::tanh(signal * push) / std::tanh(push), saturation);
    }
    signal *= 1.0f - amount * unit(patch[index(wobbleLevel)]) * (0.5f + drift * 0.5f);
    return signal * gain * fade;
}

} // namespace pulseform
