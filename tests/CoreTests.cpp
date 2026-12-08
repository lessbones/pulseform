#include "core/Engine.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <set>
#include <string_view>
#include <vector>

using namespace pulseform;

namespace {

constexpr double rate = 48000.0;

void check(bool condition, std::string_view detail)
{
    if (!condition) {
        std::cerr << detail << '\n';
        std::exit(EXIT_FAILURE);
    }
}

float renderHit(Voice voice, Patch patch, double sampleRate)
{
    Hit hit;
    hit.start(voice, patch, sampleRate, 123456u);
    float peak = 0.0f;
    float last = 0.0f;
    int frames = 0;
    while (hit.isActive() && frames < sampleRate * 4.0) {
        last = hit.next();
        check(std::isfinite(last), "Every voice sample must be finite");
        peak = std::max(peak, std::abs(last));
        ++frames;
    }
    check(!hit.isActive() && last == 0.0f, "Hits end on a silent sample with a bounded duration");
    return peak;
}

void checkVoices()
{
    const Pattern pattern;
    std::set<int> amplitudes;
    for (std::size_t i = 0; i < voiceCount; ++i) {
        const auto voice = voiceAt(i);
        const auto base = pattern.tracks[i].base;
        const auto peak = renderHit(voice, base, rate);
        check(peak > 0.035f && peak < 1.5f, "Default drum voice produces usable signal");
        amplitudes.insert(static_cast<int>(peak * 1000.0f));

        auto high = base;
        auto low = base;
        for (const auto& parameter : spec(voice).parameters) {
            high[index(parameter.id)] = static_cast<std::int16_t>(parameter.maximum);
            low[index(parameter.id)] = static_cast<std::int16_t>(parameter.minimum);
        }
        renderHit(voice, high, 44100.0);
        check(renderHit(voice, low, 44100.0) == 0.0f, "Zero voice level is silent");
    }
    check(amplitudes.size() > 4, "The default voices have different render signatures");

    const auto voice = Voice::tom;
    auto dry = pattern.tracks[index(voice)].base;
    auto modulated = dry;
    dry[index(Parameter::fm)] = 0;
    modulated[index(Parameter::fm)] = 100;
    Hit first, second;
    first.start(voice, dry, rate, 314u);
    second.start(voice, modulated, rate, 314u);
    float difference = 0.0f;
    for (int offset = 0; offset < 2400; ++offset)
        difference += std::abs(first.next() - second.next());
    check(difference > 20.0f, "The tom's enveloped FM changes its attack");
}

void checkLocks()
{
    auto pattern = Pattern::afterHours();
    auto& track = pattern.tracks[index(Voice::kick)];
    const auto& sweep = spec(Voice::kick).parameters[2];
    check(track.hits[63], "The demo programs step 64");
    check(track.patchForStep(63)[index(Parameter::sweep)] == 58, "The demo includes a lock on step 64");
    track.setLock(sweep, 63, 150);
    check(track.patchForStep(63)[index(Parameter::sweep)] == 100, "Parameter lock clamps safely");
    check(track.patchForStep(62)[index(Parameter::sweep)] == sweep.initial, "An adjacent step uses the base patch");
    track.clearLock(Parameter::sweep, 63);
    check(track.patchForStep(63)[index(Parameter::sweep)] == sweep.initial, "Clearing a lock restores the base patch");
    check(track.patchForStep(63)[index(Parameter::velocity)] == 59, "Clearing sweep preserves independent velocity");
}

void checkTiming()
{
    constexpr double timingRate = 44100.0;
    Pattern pattern;
    pattern.tempo = 127;
    pattern.swing = maxSwing;
    Engine engine;
    engine.prepare(timingRate);
    engine.setPattern(pattern);
    engine.setPlaying(true);

    double idealPosition = 0.0;
    int rendered = 0;
    for (int step = 0; step <= maxSteps * 2; ++step) {
        const auto expected = static_cast<int>(std::ceil(idealPosition - 1.0e-8));
        while (rendered < expected) {
            const auto block = std::min(113, expected - rendered);
            engine.render(nullptr, block);
            rendered += block;
        }
        if (step > 0) check(engine.currentStep() == (step - 1) % maxSteps, "No step triggers before its audio sample");
        engine.render(nullptr, 1);
        ++rendered;
        check(engine.currentStep() == step % maxSteps, "The transport enters every step and wraps after step 64");
        const auto straight = 15.0 / pattern.tempo;
        idealPosition += timingRate * straight * (step % 2 == 0 ? 1.375 : 0.625);
    }
    engine.setPlaying(false);
    check(engine.currentStep() == -1, "Stopping clears the playhead");
    pattern.length = 16;
    engine.setPattern(pattern);
    engine.setPlaying(true);
    const auto barLength = static_cast<int>(std::ceil(timingRate * (60.0 / pattern.tempo) * 4.0));
    engine.render(nullptr, barLength + 1);
    check(engine.currentStep() == 0, "A shorter pattern loops at its configured length");
}

void checkMixAndChoke()
{
    Pattern pattern;
    auto& open = pattern.tracks[index(Voice::openHat)];
    open.hits[0] = true;
    auto& closed = pattern.tracks[index(Voice::closedHat)];
    closed.hits[1] = true;
    closed.base[index(Parameter::level)] = 0;

    Engine engine;
    engine.prepare(rate);
    engine.setPattern(pattern);
    engine.setPlaying(true);
    engine.render(nullptr, 2000);
    check(engine.peak() > 0.05f, "Open hat triggers on step 1");
    engine.render(nullptr, static_cast<int>(rate * 15.0 / pattern.tempo) - 2000 + 400);
    engine.render(nullptr, 200);
    check(engine.peak() == 0.0f, "The following closed hat chokes the open hat");

    pattern.tracks[index(Voice::kick)].solo = true;
    engine.setPlaying(false);
    engine.setPattern(pattern);
    engine.setPlaying(true);
    engine.render(nullptr, 900);
    check(engine.peak() == 0.0f, "An unrelated solo excludes the sounding track");
    engine.audition(Voice::kick);
    engine.render(nullptr, 900);
    check(engine.peak() > 0.2f, "Audition works while tracks are soloed");

    pattern = Pattern{};
    auto& kick = pattern.tracks[index(Voice::kick)];
    kick.hits[0] = true;
    kick.setLock(spec(Voice::kick).parameters.back(), 0, 0);
    engine.prepare(rate);
    engine.setPattern(pattern);
    engine.setPlaying(true);
    engine.render(nullptr, 1000);
    check(engine.peak() == 0.0f, "The engine reads locks when triggering a hit");
}

void checkMailbox()
{
    PatternMailbox mailbox;
    Pattern message, delivered;
    check(!mailbox.receiveLatest(delivered), "An empty mailbox has no snapshot");
    for (int tempo : { 100, 110, 120 }) {
        message.tempo = tempo;
        check(mailbox.submit(message), "The mailbox accepts available snapshots");
    }
    check(!mailbox.submit(message), "A full mailbox never overwrites a pending snapshot");
    check(mailbox.receiveLatest(delivered) && delivered.tempo == 120, "The consumer sees the latest snapshot");
    message.tempo = 140;
    check(mailbox.submit(message) && mailbox.receiveLatest(delivered) && delivered.tempo == 140,
          "The editor can retry a pending edit after the consumer catches up");
}

} // namespace

int main()
{
    checkVoices();
    checkLocks();
    checkTiming();
    checkMixAndChoke();
    checkMailbox();
    std::cout << "Voice, sequencer, lock, choke, solo and mailbox checks passed.\n";
}
