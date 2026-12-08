#pragma once

#include "core/Pattern.h"

namespace pulseform {

class Hit {
public:
    void start(Voice, const Patch&, double sampleRate, std::uint32_t seed, double clockSeconds = 0.0, double phaseOffset = 0.0, bool snapPitch = false) noexcept;
    float next() noexcept;
    void choke() noexcept;
    bool isActive() const noexcept { return frame < length && chokeFrames != 0; }
    Voice voice() const noexcept { return type; }

private:
    struct Lowpass {
        void reset(float frequency, float rate) noexcept;
        float next(float input) noexcept { return next(input, alpha); }
        float next(float input, float coefficient) noexcept;
        float state = 0.0f;
        float alpha = 0.0f;
    };

    float noise() noexcept;
    float noiseBand() noexcept;
    float soundAt(float time) noexcept;
    float saturate(float sample) const noexcept;

    Voice type = Voice::kick;
    Patch patch {};
    float inverseRate = 0.0f;
    float gain = 0.0f;
    float driveMix = 0.0f;
    float driveGain = 1.0f;
    float driveScale = 1.0f;
    float decaySeconds = 0.0f;
    float pitchHz = 0.0f;
    float mix = 0.0f;
    float sweepAmount = 0.0f;
    float spreadSeconds = 0.0f;
    double oscillatorTime = 0.0;
    double lfoPhase = 0.0;
    float amount = 0.0f;
    float drift = 0.0f;
    Lowpass wobbleLowpass;
    Lowpass lower;
    Lowpass upper;
    struct Mode { float frequency = 0, gain = 0, decay = 1; };
    std::array<Mode, 6> modes {};
    int frame = 0;
    int length = 0;
    int fadeFrames = 1;
    int chokeFrames = -1;
    std::uint32_t random = 1;
};

} // namespace pulseform
