#include "app/PatternFile.h"

#include <algorithm>
#include <cmath>

namespace pulseform {
namespace {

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
    root.setProperty("version", 1);
    root.setProperty("name", doc.name);
    root.setProperty("tempo", pattern.tempo);
    root.setProperty("swing", pattern.swing);
    root.setProperty("volume", pattern.volume);
    root.setProperty("length", pattern.length);
    auto tracks = object();

    for (std::size_t i = 0; i < voiceCount; ++i) {
        const auto& voice = spec(voiceAt(i));
        const auto& track = pattern.tracks[i];
        auto serialized = object();
        auto& target = *serialized.getDynamicObject();
        auto base = object();
        auto locks = object();
        juce::Array<juce::var> hits;
        for (bool hit : track.hits) hits.add(hit);
        for (const auto& param : voice.parameters)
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

        for (const auto& param : voice.parameters) writeLocks(param.id);
        writeLocks(Parameter::velocity);
        target.setProperty("params", base);
        target.setProperty("steps", hits);
        target.setProperty("locks", locks);
        target.setProperty("mute", track.mute);
        target.setProperty("solo", track.solo);
        tracks.getDynamicObject()->setProperty(text(voice.key), serialized);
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
    if (!equalsInteger(version, 1) || !tracks.isObject())
        return juce::Result::fail("Choose a Pulseform version 1 pattern file.");

    PatternDocument candidate;
    auto& pattern = candidate.pattern;
    const auto name = property(root, "name");
    if (name.isString() && name.toString().trim().isNotEmpty())
        candidate.name = name.toString().trim().substring(0, 64);
    pattern.tempo = number(property(root, "tempo"), minTempo, maxTempo, pattern.tempo);
    pattern.swing = number(property(root, "swing"), 0, maxSwing, pattern.swing);
    pattern.volume = number(property(root, "volume"), 0, 100, pattern.volume);
    const auto length = property(root, "length");
    for (int bars = 1; bars <= maxSteps / stepsPerBar; ++bars)
        if (equalsInteger(length, bars * stepsPerBar))
            pattern.length = bars * stepsPerBar;

    bool foundTrack = false;
    for (std::size_t i = 0; i < voiceCount; ++i) {
        const auto& voice = spec(voiceAt(i));
        const auto encoded = property(tracks, text(voice.key));
        const auto hits = property(encoded, "steps");
        const auto* steps = hits.getArray();
        if (steps == nullptr) continue;
        foundTrack = true;

        auto& track = pattern.tracks[i];
        for (int step = 0; step < std::min(maxSteps, steps->size()); ++step) {
            const auto& hit = steps->getReference(step);
            track.hits[static_cast<std::size_t>(step)] = hit.isBool() && static_cast<bool>(hit);
        }

        const auto mute = property(encoded, "mute");
        const auto solo = property(encoded, "solo");
        track.mute = mute.isBool() && static_cast<bool>(mute);
        track.solo = solo.isBool() && static_cast<bool>(solo);
        const auto params = property(encoded, "params");
        const auto locks = property(encoded, "locks");
        const auto readLocks = [&](const ParameterSpec& param) {
            const auto lane = property(locks, text(parameterKey(param.id)));
            for (int step = 0; step < maxSteps; ++step) {
                const auto value = number(property(lane, juce::String(step)), param.minimum, param.maximum, unlocked);
                if (value != unlocked) track.setLock(param, step, value);
            }
        };

        for (const auto& param : voice.parameters) {
            track.base[index(param.id)] = static_cast<std::int16_t>(
                number(property(params, text(parameterKey(param.id))), param.minimum, param.maximum, param.initial));
            readLocks(param);
        }
        readLocks(velocitySpec());
    }

    if (!foundTrack) return juce::Result::fail("The file does not contain any Pulseform tracks.");
    document = std::move(candidate);
    return juce::Result::ok();
}

} // namespace pulseform
