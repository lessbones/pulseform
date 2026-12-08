#pragma once

#include "core/Synth.h"

#include <atomic>

namespace pulseform {

// One producer (the editor) and one consumer (the audio thread).
class PatternMailbox {
public:
    bool submit(const Pattern&) noexcept;
    bool receiveLatest(Pattern&) noexcept;

private:
    static constexpr unsigned capacity = 4;
    std::array<Pattern, capacity> snapshots;
    std::atomic<unsigned> writeOffset { 0 };
    std::atomic<unsigned> readOffset { 0 };
};

class Engine {
public:
    void prepare(double sampleRate) noexcept;
    void setPattern(const Pattern&) noexcept;
    void setPlaying(bool playing) noexcept;
    void trigger(Voice, const Patch&) noexcept;
    void audition(Voice voice) noexcept { trigger(voice, pattern.tracks[index(voice)].base); }
    void render(float* mono, int sampleCount) noexcept;
    int currentStep() const noexcept { return playhead; }
    float peak() const noexcept { return lastPeak; }

private:
    struct Slot { Hit hit; bool sequenced = false; std::uint64_t order = 0; };

    void strike(Voice, const Patch&, bool sequenced) noexcept;
    void advance() noexcept;

    static constexpr std::size_t maxPolyphony = 48;
    Pattern pattern;
    std::array<Slot, maxPolyphony> slots;
    double rate = 48000.0;
    double untilStep = 0.0;
    std::uint64_t triggerOrder = 0;
    std::uint32_t seed = 937153;
    int nextStep = 0;
    int playhead = -1;
    bool running = false;
    bool anySolo = false;
    float master = 0.75f;
    float masterTarget = 0.75f;
    float masterSmoothing = 0.0f;
    float lastPeak = 0.0f;
};

} // namespace pulseform
