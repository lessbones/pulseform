#include "core/Pattern.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace pulseform {
namespace {

using enum Parameter;
using namespace std::literals;

constexpr auto pitchControl(int lo, int hi, int value)
{
    return ParameterSpec{ pitch, "Pitch", lo, hi, value, "Hz", "Sets base pitch and transposes any programmed pitch locks." };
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
    pitchControl(400, 6800, 1700), toneControl(650, 5200, 1700), decayControl(20, 520, 235),
    ParameterSpec{ spread, "Spread", 2, 24, 11, "ms", "Sets the time between the three handclap bursts." },
    ParameterSpec{ tail, "Tail", 0, 100, 44, "%", "Sets the noise wash after the initial claps." },
    driveControl(11), levelControl(72)
};
constexpr auto tuning = pitchControl(150, 670, 345);
constexpr std::array closedHat {
    toneControl(2500, 12000, 6430), decayControl(8, 260, 67), metalControl(35), tuning, levelControl(61)
};
constexpr std::array openHat {
    toneControl(2300, 11500, 5400), decayControl(45, 1300, 465), metalControl(42), tuning, levelControl(60)
};
constexpr std::array crash {
    pitchControl(150, 1800, 451), toneControl(1000, 9500, 4120), decayControl(140, 2600, 1550), metalControl(37),
    ParameterSpec{ wash, "Wash", 0, 100, 63, "%", "Sustains the noise after the cymbal strike." },
    levelControl(62)
};
constexpr std::array claves {
    pitchControl(100, 8000, 1690), decayControl(12, 330, 94),
    ParameterSpec{ overtone, "Overtone", 0, 100, 43, "%", "Mixes in the higher wooden resonance." },
    ParameterSpec{ material, "Material", 0, 100, 0, "%", "Moves from a dry wooden clave to ringing metal." },
    levelControl(67)
};
constexpr std::array tom {
    pitchControl(54, 270, 102), decayControl(20, 1080, 420), sweepControl(27),
    ParameterSpec{ fm, "FM", 0, 100, 16, "%", "Adds a brief metallic edge to the drumhead attack." },
    driveControl(7), levelControl(76)
};

constexpr std::array block {
    pitchControl(45, 4000, 320), decayControl(30, 1800, 320),
    ParameterSpec{ material, "Material", 0, 100, 68, "%", "Morphs from hollow wood to a resonant oil drum." },
    ParameterSpec{ click, "Strike", 0, 100, 30, "%", "Sets the hardness of the impact." },
    levelControl(72)
};

constexpr std::array bass {
    ParameterSpec{ pitch, "Pitch", 327, 5233, 654, "0.1 Hz", "Sets the base pitch. Pitch locks transpose with it." },
    ParameterSpec{ attack, "Attack", 1, 120, 4, "ms", "Softens the start of the note." },
    decayControl(60, 1600, 360), driveControl(0), levelControl(72)
};

constexpr std::array<VoiceSpec, moduleCount> voices {{
    { "kick", "Kick", "Sine + pitch envelope", "A deep sine body with a sharp attack and a quick pitch drop.", 0xff806c, kick },
    { "snare", "Snare", "Dual sine + filtered noise", "Two drumhead tones under a burst of filtered noise.", 0xeab474, snare },
    { "clap", "Clap", "Multi-burst noise", "Three filtered noise bursts with a longer tail.", 0xe99dde, clap },
    { "closedHat", "Closed Hat", "Square bank + high-pass noise", "A short metallic tick that cuts off a ringing open hat.", 0x81d7b7, closedHat },
    { "openHat", "Open Hat", "Square bank + high-pass noise", "A longer metallic wash, choked by the next hi-hat hit.", 0x79cadd, openHat },
    { "crash", "Crash", "Metallic oscillators + noise", "A bright impact with a long, shifting metallic tail.", 0x8da9fa, crash },
    { "claves", "Claves", "Tuned resonances", "A short, tunable strike with a wood-to-metal material control.", 0xbc9bef, claves },
    { "tom", "Low Tom", "Detuned sine + enveloped FM", "The original rounded drumhead with a short FM attack.", 0xe699ad, tom },
    { "block", "Block", "Modal resonator", "A pitched strike that morphs from hollow wood to a ringing oil drum.", 0xe699ad, block },
    { "bass", "Sine Bass", "Sine oscillator", "A rounded bass voice with chromatic pitch and a simple attack and decay.", 0x84b8f0, bass }
}};

constexpr std::array instabilityControls {
    ParameterSpec{ instability, "Amount", 0, 100, 0, "%", "Scales all Instability modulation. Zero switches wobble off." },
    ParameterSpec{ wobbleRate, "Rate", 1, 25000, 80, "Hz", "Free-running LFO speed: 0.01 to 250 Hz, from slow drift to audio-rate modulation." },
    ParameterSpec{ wobblePitch, "Pitch drift", 0, 200, 12, "cents", "LFO pitch depth, from subtle drift to pronounced wobble." },
    ParameterSpec{ cutoff, "Cutoff", 200, 20000, 20000, "Hz", "Low-pass cutoff. Lower it to hear filter wobble more strongly." },
    ParameterSpec{ wobbleFilter, "Filter drift", 0, 100, 30, "%", "LFO cutoff depth, up to four octaves." },
    ParameterSpec{ wobbleLevel, "Level drift", 0, 100, 8, "%", "LFO amplitude depth." },
    ParameterSpec{ wobbleDrive, "Drive drift", 0, 100, 0, "%", "LFO saturation depth." }
};

constexpr std::array keys { "pitch"sv, "decay"sv, "sweep"sv, "click"sv, "drive"sv, "level"sv,
                            "tone"sv, "snap"sv, "spread"sv, "tail"sv, "metal"sv, "wash"sv,
                            "overtone"sv, "fm"sv, "velocity"sv, "instability"sv, "wobbleRate"sv, "wobblePitch"sv,
                            "wobbleFilter"sv, "wobbleLevel"sv, "wobbleDrive"sv, "cutoff"sv, "material"sv, "pan"sv, "reverbSend"sv, "attack"sv, "delaySend"sv, "crush"sv };
static_assert(keys.size() == parameterCount);

} // namespace

const VoiceSpec& spec(Voice voice) { return voices[index(voice)]; }
std::string_view parameterKey(Parameter id) { return keys[index(id)]; }

float pitchHz(Voice module, int value) noexcept
{
    return static_cast<float>(value) * (module == Voice::bass ? 0.1f : 1.0f);
}

int nearestMidiNote(float frequency) noexcept
{
    return std::clamp(static_cast<int>(std::lround(69.0f + 12.0f * std::log2(std::max(1.0f, frequency) / 440.0f))), 0, 127);
}

float midiNoteHz(int note) noexcept
{
    return 440.0f * std::exp2((std::clamp(note, 0, 127) - 69) / 12.0f);
}

const ParameterSpec& velocitySpec()
{
    static constexpr ParameterSpec velocity { Parameter::velocity, "Velocity", 1, 100, 100, "%",
                                               "Changes the strength of an individual hit." };
    return velocity;
}

const ParameterSpec& panSpec()
{
    // Store left, center and right as 0, 100 and 200 so -1 remains the empty lock.
    static constexpr ParameterSpec pan { Parameter::pan, "Pan", 0, 200, 100, {},
                                          "Places this track in the stereo mix." };
    return pan;
}

const ParameterSpec& crushSpec()
{
    static constexpr ParameterSpec crush { Parameter::crush, "Crush", 0, 100, 0, "%",
                                            "Lowers sample rate and bit depth together. Zero bypasses the crusher." };
    return crush;
}

const ParameterSpec& reverbSendSpec()
{
    static constexpr ParameterSpec send { Parameter::reverbSend, "Plate Send", 0, 100, 0, "%",
                                           "Sends this track to the shared plate reverb." };
    return send;
}

const ParameterSpec& delaySendSpec()
{
    static constexpr ParameterSpec send { Parameter::delaySend, "Delay Send", 0, 100, 0, "%",
                                           "Sends this track to the shared analog-style delay." };
    return send;
}

std::span<const ParameterSpec> instabilitySpecs() { return instabilityControls; }

void Track::setModule(Voice voice)
{
    module = voice;
    pitchSnap = voice == Voice::bass;
    base.fill(0);
    for (auto& step : locks) step.fill(unlocked);
    pitchLockBases.fill(0);
    for (const auto& control : spec(voice).parameters)
        base[index(control.id)] = static_cast<std::int16_t>(control.initial);
    for (const auto& control : instabilitySpecs())
        base[index(control.id)] = static_cast<std::int16_t>(control.initial);
    base[index(Parameter::velocity)] = 100;
}

Track::Track()
{
    ratchets.fill(1);
    for (auto& step : locks)
        step.fill(unlocked);
}

Patch Track::patchForStep(int step) const
{
    auto patch = base;
    patch[index(Parameter::pan)] = static_cast<std::int16_t>(baseValue(Parameter::pan));
    patch[index(Parameter::reverbSend)] = static_cast<std::int16_t>(baseValue(Parameter::reverbSend));
    patch[index(Parameter::delaySend)] = static_cast<std::int16_t>(baseValue(Parameter::delaySend));
    for (std::size_t parameter = 0; parameter < patch.size(); ++parameter)
        if (const auto value = lockValue(static_cast<Parameter>(parameter), step); value != unlocked)
            patch[parameter] = static_cast<std::int16_t>(value);
    return patch;
}

int Track::baseValue(Parameter id) const
{
    if (id == Parameter::pan) return pan + 100;
    if (id == Parameter::crush) return crusherOn ? std::max(1, crusherAge) : 0;
    if (id == Parameter::reverbSend) return reverbSend;
    if (id == Parameter::delaySend) return delaySend;
    return base[index(id)];
}

int Track::lockValue(Parameter parameter, int step) const
{
    const auto at = static_cast<std::size_t>(step);
    const int value = locks[at][index(parameter)];
    const int reference = pitchLockBases[at];
    if (parameter != pitch || value == unlocked || reference <= 0)
        return value;
    if (pitchSnap) {
        const auto offset = nearestMidiNote(pitchHz(module, value)) - nearestMidiNote(pitchHz(module, reference));
        const auto note = nearestMidiNote(pitchHz(module, base[index(pitch)])) + offset;
        const auto unitsPerHz = module == Voice::bass ? 10.0f : 1.0f;
        return std::clamp(static_cast<int>(std::lround(midiNoteHz(note) * unitsPerHz)), 1, 32767);
    }
    // Preserve the frequency ratio to the base at the time this step was programmed.
    return std::clamp((value * int(base[index(pitch)]) + reference / 2) / reference, 1, 32767);
}

void Track::setLock(const ParameterSpec& param, int step, int value)
{
    const auto at = static_cast<std::size_t>(step);
    locks[at][index(param.id)] =
        static_cast<std::int16_t>(std::clamp(value, param.minimum, param.maximum));
    if (param.id == pitch) pitchLockBases[at] = base[index(pitch)];
}

void Track::clearLock(Parameter param, int step)
{
    locks[static_cast<std::size_t>(step)][index(param)] = unlocked;
}

Pattern::Pattern()
{
    constexpr std::array<Voice, trackCount> defaults {
        Voice::kick, Voice::snare, Voice::clap, Voice::closedHat, Voice::openHat,
        Voice::crash, Voice::claves, Voice::block, Voice::bass, Voice::tom
    };
    for (std::size_t track = 0; track < tracks.size(); ++track)
        tracks[track].setModule(defaults[track]);
}

void Pattern::setLoop(int startBar, int stepCount) noexcept
{
    length = std::clamp(stepCount / stepsPerBar, 1, barCount) * stepsPerBar;
    loopStartBar = std::clamp(startBar, 0, lastLoopStartBar());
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

double stepDurationSeconds(double tempo, int swing, int step) noexcept
{
    const auto straight = 15.0 / std::clamp(tempo, double(minTempo), double(maxTempo));
    const auto offset = std::clamp(swing, 0, maxSwing) / 200.0;
    return straight * (1.0 + ((step % 2 == 0) ? offset : -offset));
}

} // namespace pulseform
