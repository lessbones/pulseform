#include "app/PatternFile.h"

#include <algorithm>
#include <cmath>

namespace pulseform {
namespace {

constexpr std::size_t legacyTrackCount = 8;
constexpr std::array<std::string_view, trackCount> trackKeys {
    "kick", "snare", "clap", "closedHat", "openHat", "crash", "claves", "tom", "track9", "track10"
};

juce::var object() { return juce::var(new juce::DynamicObject); }

juce::var property(const juce::var& parent, const juce::Identifier& name)
{
    return parent.getProperty(name, {});
}

bool isNumber(const juce::var& value)
{
    return value.isInt() || value.isInt64() || value.isDouble();
}

int number(const juce::var& value, int minimum, int maximum, int fallback)
{
    if (!isNumber(value)) return fallback;
    const auto real = static_cast<double>(value);
    return std::isfinite(real) ? static_cast<int>(std::lround(std::clamp(real, double(minimum), double(maximum))))
                               : fallback;
}

bool equalsInteger(const juce::var& value, int expected)
{
    return isNumber(value) && std::abs(static_cast<double>(value) - expected) < 1.0e-9;
}

} // namespace

juce::String text(std::string_view value)
{
    return juce::String::fromUTF8(value.data(), static_cast<int>(value.size()));
}

juce::String patternJson(const PatternDocument& doc)
{
    auto result = object();
    auto& root = *result.getDynamicObject();
    const auto& pattern = doc.pattern;
    root.setProperty("version", 10);
    root.setProperty("name", doc.name);
    root.setProperty("tempo", pattern.tempo);
    root.setProperty("swing", pattern.swing);
    root.setProperty("volume", pattern.volume);
    root.setProperty("length", pattern.length);
    root.setProperty("loopStartBar", pattern.loopStartBar + 1);
    root.setProperty("tapeDrive", pattern.tapeDrive);
    root.setProperty("tapeMix", pattern.tapeMix);
    root.setProperty("tapeHiss", pattern.tapeHiss);
    root.setProperty("masterComp", pattern.masterComp);
    root.setProperty("effectsBypassed", pattern.effectsBypassed);
    root.setProperty("reverbReturn", pattern.reverbReturn);
    root.setProperty("reverbDecay", pattern.reverbDecay);
    root.setProperty("reverbBrightness", pattern.reverbBrightness);
    root.setProperty("stereoWidth", pattern.stereoWidth);
    root.setProperty("delayReturn", pattern.delayReturn);
    root.setProperty("delayMilliseconds", pattern.delayMilliseconds);
    root.setProperty("delayDivision", pattern.delayDivision);
    root.setProperty("delayFeedback", pattern.delayFeedback);
    root.setProperty("delayTone", pattern.delayTone);
    root.setProperty("delayWow", pattern.delayWow);
    root.setProperty("delayPingPong", pattern.delayPingPong);
    auto tracks = object();

    for (std::size_t i = 0; i < trackCount; ++i) {
        const auto& track = pattern.tracks[i];
        const auto& voice = spec(track.module);
        auto serialized = object();
        auto& target = *serialized.getDynamicObject();
        auto base = object();
        auto locks = object();
        auto pitchReferences = object();
        for (int step = 0; step < maxSteps; ++step) {
            const auto at = static_cast<std::size_t>(step);
            if (track.locks[at][index(Parameter::pitch)] != unlocked && track.pitchLockBases[at] > 0)
                pitchReferences.getDynamicObject()->setProperty(juce::String(step), track.pitchLockBases[at]);
        }
        juce::Array<juce::var> hits, repeats;
        for (auto count : track.ratchets) repeats.add(int(count));
        for (bool hit : track.hits) hits.add(hit);
        for (const auto controls : { voice.parameters, instabilitySpecs() })
            for (const auto& param : controls)
                base.getDynamicObject()->setProperty(text(parameterKey(param.id)), track.base[index(param.id)]);

        const auto writeLocks = [&](Parameter id) {
            auto lane = object();
            for (int step = 0; step < maxSteps; ++step) {
                const auto value = track.locks[static_cast<std::size_t>(step)][index(id)];
                if (value != unlocked) lane.getDynamicObject()->setProperty(juce::String(step), value);
            }
            if (lane.getDynamicObject()->getProperties().size() > 0)
                locks.getDynamicObject()->setProperty(text(parameterKey(id)), lane);
        };

        for (const auto controls : { voice.parameters, instabilitySpecs() })
            for (const auto& param : controls) writeLocks(param.id);
        writeLocks(Parameter::velocity);
        writeLocks(Parameter::pan);
        writeLocks(Parameter::reverbSend);
        writeLocks(Parameter::delaySend);
        writeLocks(Parameter::crush);
        target.setProperty("module", text(voice.key));
        target.setProperty("crusherOn", track.crusherOn);
        target.setProperty("crusherAge", track.crusherAge);
        target.setProperty("crusherBits", track.crusherBits);
        target.setProperty("crusherRate", track.crusherRate);
        target.setProperty("reverbSend", track.reverbSend);
        target.setProperty("delaySend", track.delaySend);
        target.setProperty("pan", track.pan);
        target.setProperty("pitchSnap", track.pitchSnap);
        target.setProperty("params", base);
        target.setProperty("steps", hits);
        target.setProperty("ratchets", repeats);
        target.setProperty("locks", locks);
        target.setProperty("pitchReferences", pitchReferences);
        target.setProperty("mute", track.mute);
        target.setProperty("solo", track.solo);
        tracks.getDynamicObject()->setProperty(text(trackKeys[i]), serialized);
    }

    root.setProperty("tracks", tracks);
    return juce::JSON::toString(result, false);
}

juce::Result parsePattern(const juce::String& source, PatternDocument& document)
{
    juce::var root;
    const auto result = juce::JSON::parse(source, root);
    if (result.failed()) return juce::Result::fail("The file does not contain valid JSON.");
    const auto tracks = property(root, "tracks");
    const auto version = property(root, "version");
    const int format = number(version, 0, 10, 0);
    if (!equalsInteger(version, format) || format < 1 || format > 10 || !tracks.isObject())
        return juce::Result::fail("Choose a Pulseform pattern file from versions 1 through 10.");

    PatternDocument candidate;
    auto& pattern = candidate.pattern;
    const auto name = property(root, "name");
    if (name.isString() && name.toString().trim().isNotEmpty())
        candidate.name = name.toString().trim().substring(0, 64);
    pattern.tempo = number(property(root, "tempo"), minTempo, maxTempo, pattern.tempo);
    pattern.swing = number(property(root, "swing"), 0, maxSwing, pattern.swing);
    pattern.volume = number(property(root, "volume"), 0, 100, pattern.volume);
    pattern.tapeDrive = number(property(root, "tapeDrive"), 0, 36, 0);
    pattern.tapeMix = number(property(root, "tapeMix"), 0, 100, 0);
    pattern.tapeHiss = number(property(root, "tapeHiss"), -96, -24, -96);
    const auto comp = property(root, "masterComp");
    pattern.masterComp = comp.isBool() && static_cast<bool>(comp);
    const auto bypass = property(root, "effectsBypassed");
    pattern.effectsBypassed = bypass.isBool() && static_cast<bool>(bypass);
    pattern.reverbReturn = number(property(root, "reverbReturn"), 0, 100, 35);
    pattern.reverbDecay = number(property(root, "reverbDecay"), 300, 6000, 1800);
    pattern.reverbBrightness = number(property(root, "reverbBrightness"), 0, 100, 60);
    pattern.stereoWidth = number(property(root, "stereoWidth"), 0, format >= 6 ? 400 : 200, 100);
    pattern.delayReturn = number(property(root, "delayReturn"), 0, 100, 45);
    pattern.delayMilliseconds = number(property(root, "delayMilliseconds"), 20, 2000, 300);
    pattern.delayDivision = number(property(root, "delayDivision"), 0, 6, 3);
    pattern.delayFeedback = number(property(root, "delayFeedback"), 0, 92, 42);
    pattern.delayTone = number(property(root, "delayTone"), 0, 100, 55);
    pattern.delayWow = number(property(root, "delayWow"), 0, 100, 14);
    const auto pingPong = property(root, "delayPingPong");
    if (pingPong.isBool()) pattern.delayPingPong = static_cast<bool>(pingPong);
    const auto length = property(root, "length");
    for (int bars = 1; bars <= maxSteps / stepsPerBar; ++bars)
        if (equalsInteger(length, bars * stepsPerBar))
            pattern.length = bars * stepsPerBar;

    const auto startBar = format >= 9 ? number(property(root, "loopStartBar"), 1, barCount, 1) : 1;
    pattern.setLoop(startBar - 1, pattern.length);

    bool foundTrack = false;
    const auto storedTrackCount = format >= 8 ? trackCount : legacyTrackCount;
    for (std::size_t i = 0; i < storedTrackCount; ++i) {
        const auto encoded = property(tracks, text(trackKeys[i]));
        const auto hits = property(encoded, "steps");
        const auto* steps = hits.getArray();
        if (steps == nullptr) continue;
        foundTrack = true;

        auto& track = pattern.tracks[i];
        const auto module = property(encoded, "module");
        if (format == 1) {
            track.setModule(voiceAt(i));
        } else {
            bool known = false;
            for (std::size_t candidateModule = 0; candidateModule < moduleCount; ++candidateModule)
                if (module.isString() && module.toString() == text(spec(voiceAt(candidateModule)).key)) {
                    track.setModule(voiceAt(candidateModule));
                    known = true;
                    break;
                }
            if (!known) return juce::Result::fail("The pattern contains an unknown drum module.");
        }
        const auto& voice = spec(track.module);
        for (int step = 0; step < std::min(maxSteps, steps->size()); ++step) {
            const auto& hit = steps->getReference(step);
            track.hits[static_cast<std::size_t>(step)] = hit.isBool() && static_cast<bool>(hit);
        }

        const auto repeats = property(encoded, "ratchets");
        if (const auto* counts = repeats.getArray())
            for (int step = 0; step < std::min(maxSteps, counts->size()); ++step)
                track.ratchets[static_cast<std::size_t>(step)] = static_cast<std::uint8_t>(
                    number(counts->getReference(step), 1, maxRatchets, 1));
        const auto crusher = property(encoded, "crusherOn");
        track.crusherOn = crusher.isBool() && static_cast<bool>(crusher);
        track.crusherAge = number(property(encoded, "crusherAge"), 0, 100, 24);
        track.crusherBits = number(property(encoded, "crusherBits"), 4, 16, 13);
        track.crusherRate = number(property(encoded, "crusherRate"), 2000, 52000, 26000);
        track.reverbSend = number(property(encoded, "reverbSend"), 0, 100, 0);
        track.delaySend = number(property(encoded, "delaySend"), 0, 100, 0);
        track.pan = number(property(encoded, "pan"), -100, 100, 0);
        const auto snap = property(encoded, "pitchSnap");
        if (snap.isBool()) track.pitchSnap = static_cast<bool>(snap);
        const auto mute = property(encoded, "mute");
        const auto solo = property(encoded, "solo");
        track.mute = mute.isBool() && static_cast<bool>(mute);
        track.solo = solo.isBool() && static_cast<bool>(solo);
        const auto params = property(encoded, "params");
        const auto locks = property(encoded, "locks");
        const auto pitchReferences = property(encoded, "pitchReferences");
        const auto readValue = [&](const juce::var& value, const ParameterSpec& param, int fallback) {
            if (param.id == Parameter::wobbleRate && format < 4 && isNumber(value))
                return number(juce::var(static_cast<double>(value) * 10.0), param.minimum, param.maximum, fallback);
            return number(value, param.minimum, param.maximum, fallback);
        };
        const auto readLocks = [&](const ParameterSpec& param) {
            const auto lane = property(locks, text(parameterKey(param.id)));
            for (int step = 0; step < maxSteps; ++step) {
                const auto value = readValue(property(lane, juce::String(step)), param, unlocked);
                if (value == unlocked) continue;
                track.setLock(param, step, value);
                if (format >= 5 && param.id == Parameter::pitch)
                    track.pitchLockBases[static_cast<std::size_t>(step)] = static_cast<std::int16_t>(
                        number(property(pitchReferences, juce::String(step)), param.minimum, param.maximum,
                               track.base[index(Parameter::pitch)]));
            }
        };

        for (const auto controls : { voice.parameters, instabilitySpecs() })
            for (const auto& param : controls) {
                track.base[index(param.id)] = static_cast<std::int16_t>(
                    readValue(property(params, text(parameterKey(param.id))), param, param.initial));
                readLocks(param);
            }
        readLocks(velocitySpec());
        if (format >= 6) {
            readLocks(panSpec());
            readLocks(reverbSendSpec());
            if (format >= 7) readLocks(delaySendSpec());
        }
        if (format >= 10) readLocks(crushSpec());
    }

    if (!foundTrack) return juce::Result::fail("The file does not contain any Pulseform tracks.");
    document = std::move(candidate);
    return juce::Result::ok();
}

} // namespace pulseform
