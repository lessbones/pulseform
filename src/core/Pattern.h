#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace pulseform {

constexpr int stepsPerBar = 16;
constexpr int maxSteps = 64;
constexpr int minTempo = 40;
constexpr int maxTempo = 240;
constexpr int maxSwing = 75;
constexpr int unlocked = -1;

enum class Voice { kick, snare, clap, closedHat, openHat, crash, claves, tom, count };
enum class Parameter { pitch, decay, sweep, click, drive, level, tone, snap, spread, tail,
                       metal, wash, overtone, fm, velocity, count };

constexpr auto index(Voice voice) { return static_cast<std::size_t>(voice); }
constexpr auto index(Parameter param) { return static_cast<std::size_t>(param); }
constexpr auto voiceCount = index(Voice::count);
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
std::string_view parameterKey(Parameter);

using Patch = std::array<std::int16_t, parameterCount>;

struct Track {
    Track();

    Patch base {};
    std::array<bool, maxSteps> hits {};
    std::array<Patch, maxSteps> locks;
    bool mute = false;
    bool solo = false;

    Patch patchForStep(int step) const;
    void setLock(const ParameterSpec&, int step, int value);
    void clearLock(Parameter, int step);
};

struct Pattern {
    Pattern();

    int tempo = 124;
    int swing = 0;
    int volume = 75;
    int length = maxSteps;
    std::array<Track, voiceCount> tracks;

    static Pattern afterHours();
};

double stepDurationSeconds(int tempo, int swing, int step) noexcept;

} // namespace pulseform
