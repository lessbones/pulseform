#pragma once

#include "core/Synth.h"
#include "core/AnalogDelay.h"
#include "core/Tape.h"
#include "core/Crusher.h"
#include "core/Plate.h"
#include "core/MasterCompressor.h"

#include <atomic>
#include <vector>

namespace pulseform {

using TrackPeaks = std::array<std::array<float, 2>, trackCount>;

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
    void prepare(double sampleRate);
    void setPattern(const Pattern&) noexcept;
    void setPlaying(bool playing) noexcept;
    void endSequence() noexcept;
    void trigger(Voice, const Patch&) noexcept;
    void audition(std::size_t track) noexcept;
    void triggerTrack(std::size_t track, int velocity) noexcept;
    void setHostTempo(double bpm) noexcept;
    void seekToBeat(double quarterNotes) noexcept;
    void render(float* mono, int sampleCount) noexcept;
    void renderStereo(float* left, float* right, int sampleCount) noexcept;
    int currentStep() const noexcept { return playhead; }
    int latencySamples() const noexcept { return compressor.latencySamples(); }
    float peak() const noexcept { return lastPeak; }
    const TrackPeaks& trackPeaks() const noexcept { return lastTrackPeaks; }
    float gainReductionDb() const noexcept { return lastReductionDb; }

private:
    struct Slot { Hit hit; bool sequenced = false; std::size_t track = 0; std::uint64_t order = 0; };

    void strike(Voice, const Patch&, bool sequenced, double phaseOffset = 0.0, std::size_t track = 0) noexcept;
    double effectiveTempo() const noexcept;
    void updateDelaySettings() noexcept;
    void advance() noexcept;
    void advanceRatchets() noexcept;
    void updateTrackMixTargets(std::size_t track) noexcept;
    struct Ratchet { int remaining = 0; double until = 0, interval = 0; };
    std::array<Ratchet, trackCount> ratchets;

    static constexpr std::size_t maxPolyphony = 6 * trackCount;
    Pattern pattern;
    void renderOutput(float* left, float* right, int sampleCount, bool mono) noexcept;
    Tape tape, tapeRight;
    std::array<std::array<float, 2>, trackCount> panGains {}, panTargets {};
    float width = 1.0f, widthTarget = 1.0f;
    std::vector<float> widthDelay;
    std::size_t widthDelayPosition = 0;
    float widthBass = 0.0f, widthBassAlpha = 0.0f;
    Plate plate;
    AnalogDelay delay;
    std::array<Crusher, trackCount> crushers;
    std::array<float, trackCount> sends {}, sendTargets {};
    std::array<float, trackCount> delaySends {}, delaySendTargets {};
    float delayReturn = 0.45f, delayReturnTarget = 0.45f;
    float plateReturn = 0.35f, plateReturnTarget = 0.35f;
    MasterCompressor compressor;
    std::uint64_t clockFrames = 0;
    std::array<Slot, maxPolyphony> slots;
    double rate = 48000.0;
    double hostTempo = 0.0;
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
    TrackPeaks lastTrackPeaks {};
    float lastReductionDb = 0.0f;
};

} // namespace pulseform
