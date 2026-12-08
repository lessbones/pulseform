#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace pulseform {

constexpr int stepsPerBar = 16;
constexpr int maxSteps = 64;
constexpr int barCount = maxSteps / stepsPerBar;
constexpr int maxRatchets = 32;
constexpr int minTempo = 40;
constexpr int maxTempo = 240;
constexpr int maxSwing = 75;
constexpr int unlocked = -1;

enum class Voice { kick, snare, clap, closedHat, openHat, crash, claves, tom, block, bass, count };
enum class Parameter { pitch, decay, sweep, click, drive, level, tone, snap, spread, tail,
                       metal, wash, overtone, fm, velocity, instability, wobbleRate, wobblePitch, wobbleFilter, wobbleLevel, wobbleDrive, cutoff, material, pan, reverbSend, attack, delaySend, crush, count };

constexpr auto index(Voice voice) { return static_cast<std::size_t>(voice); }
constexpr auto index(Parameter param) { return static_cast<std::size_t>(param); }
constexpr std::size_t trackCount = 10;
constexpr auto moduleCount = index(Voice::count);
constexpr auto parameterCount = index(Parameter::count);
constexpr auto voiceAt(std::size_t i) { return static_cast<Voice>(i); }

struct ParameterSpec {
    Parameter id;
    std::string_view label;
    int minimum;
    int maximum;
    int initial;
    std::string_view unit;
    std::string_view help;
};

struct VoiceSpec {
    std::string_view key;
    std::string_view name;
    std::string_view source;
    std::string_view description;
    std::uint32_t colour;
    std::span<const ParameterSpec> parameters;
};

const VoiceSpec& spec(Voice);
const ParameterSpec& velocitySpec();
const ParameterSpec& panSpec();
const ParameterSpec& crushSpec();
const ParameterSpec& reverbSendSpec();
const ParameterSpec& delaySendSpec();
std::span<const ParameterSpec> instabilitySpecs();
std::string_view parameterKey(Parameter);
float pitchHz(Voice module, int value) noexcept;
int nearestMidiNote(float frequency) noexcept;
float midiNoteHz(int note) noexcept;

using Patch = std::array<std::int16_t, parameterCount>;

struct Track {
    Track();

    Voice module = Voice::kick;
    void setModule(Voice); // Reset the patch and locks; keep steps, mute and solo.
    Patch base {};
    std::array<bool, maxSteps> hits {};
    std::array<std::uint8_t, maxSteps> ratchets; // 1 = one hit, up to maxRatchets
    std::array<Patch, maxSteps> locks;
    std::array<std::int16_t, maxSteps> pitchLockBases {};
    bool crusherOn = false;
    int crusherAge = 24;
    int crusherBits = 13;
    int crusherRate = 26000;
    int reverbSend = 0;
    int delaySend = 0;
    int pan = 0;
    bool pitchSnap = false;
    bool mute = false;
    bool solo = false;

    Patch patchForStep(int step) const;
    int baseValue(Parameter) const;
    int lockValue(Parameter, int step) const;
    void setLock(const ParameterSpec&, int step, int value);
    void clearLock(Parameter, int step);
};

struct Pattern {
    Pattern();
    void setLoop(int startBar, int stepCount) noexcept;
    int loopStartStep() const noexcept { return loopStartBar * stepsPerBar; }
    int loopEndStep() const noexcept { return loopStartStep() + length; }
    bool containsLoopStep(int step) const noexcept { return step >= loopStartStep() && step < loopEndStep(); }
    int lastLoopStartBar() const noexcept { return barCount - length / stepsPerBar; }

    int tempo = 124;
    int swing = 0;
    int volume = 75;
    int length = maxSteps;
    int loopStartBar = 0;
    int reverbReturn = 35;
    int reverbDecay = 1800;
    int reverbBrightness = 60;
    int stereoWidth = 100;
    int delayReturn = 45;
    int delayMilliseconds = 300;
    int delayDivision = 3;
    int delayFeedback = 42;
    int delayTone = 55;
    int delayWow = 14;
    bool delayPingPong = true;
    bool masterComp = false;
    bool effectsBypassed = false;
    int tapeDrive = 0; // 0..36 dB
    int tapeHiss = -96; // dBFS; -96 is Off, up to -24
    int tapeMix = 0;   // 0..100 percent
    std::array<Track, trackCount> tracks;

    static Pattern afterHours();
};

double stepDurationSeconds(double tempo, int swing, int step) noexcept;

} // namespace pulseform
