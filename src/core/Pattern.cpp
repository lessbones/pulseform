#include "core/Pattern.h"

#include <algorithm>
#include <initializer_list>

namespace pulseform {
namespace {

using enum Parameter;
using namespace std::literals;

constexpr auto pitchControl(int lo, int hi, int value)
{
    return ParameterSpec{ pitch, "Pitch", lo, hi, value, "Hz", "Sets the pitch of the body tone." };
}

constexpr auto decayControl(int lo, int hi, int value)
{
    return ParameterSpec{ decay, "Decay", lo, hi, value, "ms", "Changes how long the sound rings." };
}

constexpr auto toneControl(int lo, int hi, int value)
{
    return ParameterSpec{ tone, "Tone", lo, hi, value, "Hz", "Moves the filter to change brightness." };
}

constexpr auto levelControl(int value)
{
    return ParameterSpec{ level, "Level", 0, 100, value, "%", "Sets this voice's loudness." };
}

constexpr auto metalControl(int value)
{
    return ParameterSpec{ metal, "Metal", 0, 100, value, "%", "Blends in a bank of detuned square waves." };
}

constexpr auto sweepControl(int value)
{
    return ParameterSpec{ sweep, "Sweep", 0, 100, value, "%", "Sets the depth of the downward pitch bend." };
}

constexpr auto driveControl(int value)
{
    return ParameterSpec{ drive, "Drive", 0, 100, value, "%", "Adds saturation and harmonics." };
}

constexpr std::array kick {
    pitchControl(30, 110, 52), decayControl(20, 950, 380), sweepControl(48),
    ParameterSpec{ click, "Click", 0, 100, 20, "%", "Adds a short, bright transient." },
    driveControl(12), levelControl(86)
};
constexpr std::array snare {
    pitchControl(95, 330, 174), decayControl(20, 560, 220), toneControl(650, 6200, 2750),
    ParameterSpec{ snap, "Snap", 0, 100, 67, "%", "Balances snare-wire noise against the drumhead." },
    driveControl(9), levelControl(76)
};
constexpr std::array clap {
    toneControl(650, 5200, 1700), decayControl(20, 520, 235),
    ParameterSpec{ spread, "Spread", 2, 24, 11, "ms", "Sets the time between the three handclap bursts." },
    ParameterSpec{ tail, "Tail", 0, 100, 44, "%", "Sets the noise wash after the initial claps." },
    driveControl(11), levelControl(72)
};
constexpr auto tuning = ParameterSpec{ pitch, "Tuning", 150, 670, 345, "Hz", "Tunes the square-wave bank." };
constexpr std::array closedHat {
    toneControl(2500, 12000, 6430), decayControl(8, 260, 67), metalControl(35), tuning, levelControl(61)
};
constexpr std::array openHat {
    toneControl(2300, 11500, 5400), decayControl(45, 1300, 465), metalControl(42), tuning, levelControl(60)
};
constexpr std::array crash {
    toneControl(1000, 9500, 4120), decayControl(140, 2600, 1550), metalControl(37),
    ParameterSpec{ wash, "Wash", 0, 100, 63, "%", "Sustains the noise after the cymbal strike." },
    levelControl(62)
};
constexpr std::array claves {
    pitchControl(600, 3700, 1690), decayControl(12, 330, 94),
    ParameterSpec{ overtone, "Overtone", 0, 100, 43, "%", "Mixes in the higher wooden resonance." },
    levelControl(67)
};
constexpr std::array tom {
    pitchControl(54, 270, 102), decayControl(20, 1080, 420), sweepControl(27),
    ParameterSpec{ fm, "FM", 0, 100, 16, "%", "Adds a brief metallic edge to the drumhead attack." },
    driveControl(7), levelControl(76)
};

constexpr std::array<VoiceSpec, voiceCount> voices {{
    { "kick", "Kick", "Sine + pitch envelope", "A deep sine body with a sharp attack and a quick pitch drop.", 0xff806c, kick },
    { "snare", "Snare", "Dual sine + filtered noise", "Two drumhead tones under a burst of filtered noise.", 0xeab474, snare },
    { "clap", "Clap", "Multi-burst noise", "Three filtered noise bursts with a longer tail.", 0xe99dde, clap },
    { "closedHat", "Closed Hat", "Square bank + high-pass noise", "A short metallic tick that cuts off a ringing open hat.", 0x81d7b7, closedHat },
    { "openHat", "Open Hat", "Square bank + high-pass noise", "A longer metallic wash, choked by the next hi-hat hit.", 0x79cadd, openHat },
    { "crash", "Crash", "Metallic oscillators + noise", "A bright impact with a long, shifting metallic tail.", 0x8da9fa, crash },
    { "claves", "Claves", "Two resonant sine tones", "A short wooden knock built from two pitched resonances.", 0xbc9bef, claves },
    { "tom", "Low Tom", "Detuned sine + enveloped FM", "A rounded drumhead with a short burst of FM for attack.", 0xe699ad, tom }
}};

constexpr std::array keys { "pitch"sv, "decay"sv, "sweep"sv, "click"sv, "drive"sv, "level"sv,
                            "tone"sv, "snap"sv, "spread"sv, "tail"sv, "metal"sv, "wash"sv,
                            "overtone"sv, "fm"sv, "velocity"sv };
static_assert(keys.size() == parameterCount);

} // namespace

const VoiceSpec& spec(Voice voice) { return voices[index(voice)]; }
std::string_view parameterKey(Parameter id) { return keys[index(id)]; }

const ParameterSpec& velocitySpec()
{
    static constexpr ParameterSpec velocity { Parameter::velocity, "Velocity", 1, 100, 100, "%",
                                               "Changes the strength of an individual hit." };
    return velocity;
}

Track::Track()
{
    for (auto& step : locks)
        step.fill(unlocked);
}

Patch Track::patchForStep(int step) const
{
    auto patch = base;
    for (std::size_t parameter = 0; parameter < patch.size(); ++parameter)
        if (const auto value = locks[static_cast<std::size_t>(step)][parameter]; value != unlocked)
            patch[parameter] = value;
    return patch;
}

void Track::setLock(const ParameterSpec& param, int step, int value)
{
    locks[static_cast<std::size_t>(step)][index(param.id)] =
        static_cast<std::int16_t>(std::clamp(value, param.minimum, param.maximum));
}

void Track::clearLock(Parameter param, int step)
{
    locks[static_cast<std::size_t>(step)][index(param)] = unlocked;
}

Pattern::Pattern()
{
    for (std::size_t voice = 0; voice < voiceCount; ++voice) {
        auto& base = tracks[voice].base;
        for (const auto& control : spec(voiceAt(voice)).parameters)
            base[index(control.id)] = static_cast<std::int16_t>(control.initial);
        base[index(velocity)] = static_cast<std::int16_t>(velocitySpec().initial);
    }
}

Pattern Pattern::afterHours()
{
    Pattern pattern;
    pattern.swing = 12;
    const auto setHits = [&pattern](Voice voice, int bar, std::initializer_list<int> steps) {
        for (auto step : steps)
            pattern.tracks[index(voice)].hits[static_cast<std::size_t>(bar * stepsPerBar + step)] = true;
    };

    for (int bar = 0; bar < maxSteps / stepsPerBar; ++bar) {
        setHits(Voice::kick, bar, { 0, 4, 8, 12 });
        setHits(Voice::snare, bar, { 4, 12 });
        setHits(Voice::clap, bar, { 4, 12 });
        setHits(Voice::closedHat, bar, { 0, 2, 4, 6, 8, 10, 12, 15 });
        setHits(Voice::openHat, bar, { 7, 14 });
        setHits(Voice::claves, bar, { 3, 10 });
    }

    setHits(Voice::kick, 0, { 11 });
    setHits(Voice::kick, 1, { 14 });
    setHits(Voice::kick, 2, { 11 });
    setHits(Voice::kick, 3, { 3, 15 });
    setHits(Voice::closedHat, 3, { 13 });
    setHits(Voice::crash, 0, { 0 });
    setHits(Voice::tom, 0, { 15 });
    setHits(Voice::tom, 2, { 15 });
    setHits(Voice::tom, 3, { 11, 14, 15 });
    setHits(Voice::snare, 3, { 14 });

    auto& kickTrack = pattern.tracks[index(Voice::kick)];
    kickTrack.setLock(kick[2], 11, 37);
    kickTrack.setLock(kick[2], 30, 39);
    kickTrack.setLock(kick[2], 43, 32);
    kickTrack.setLock(kick[2], 63, 58);
    kickTrack.setLock(velocitySpec(), 11, 62);
    kickTrack.setLock(velocitySpec(), 63, 59);
    auto& hatTrack = pattern.tracks[index(Voice::closedHat)];
    for (int step = 0; step < maxSteps; ++step)
        if (hatTrack.hits[static_cast<std::size_t>(step)] && step % 4 != 2)
            hatTrack.setLock(velocitySpec(), step, step % 4 == 3 ? 50 : 74);
    pattern.tracks[index(Voice::snare)].setLock(velocitySpec(), 62, 43);
    return pattern;
}

double stepDurationSeconds(int tempo, int swing, int step) noexcept
{
    const auto straight = 15.0 / std::clamp(tempo, minTempo, maxTempo);
    const auto offset = std::clamp(swing, 0, maxSwing) / 200.0;
    return straight * (1.0 + ((step % 2 == 0) ? offset : -offset));
}

} // namespace pulseform
