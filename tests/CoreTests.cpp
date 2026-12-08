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
    for (std::size_t i = 0; i < trackCount; ++i) {
        const auto voice = pattern.tracks[i].module;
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
    Track legacyTom;
    legacyTom.setModule(voice);
    auto dry = legacyTom.base;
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

void checkLoopStart()
{
    constexpr double sampleRate = 8000;
    Engine engine;
    engine.prepare(sampleRate);
    Pattern pattern;
    pattern.tempo = 240;
    pattern.swing = 40;

    const auto checkWindow = [&](int bar, int length) {
        pattern.setLoop(bar, length);
        engine.setPlaying(false);
        engine.setPattern(pattern);
        engine.setPlaying(true);
        int rendered = 0;
        double position = 0;
        for (int step = 0; step <= length * 2; ++step) {
            const auto expected = bar * stepsPerBar + step % length;
            const auto count = static_cast<int>(std::ceil(position - 1.0e-8)) + 1 - rendered;
            engine.render(nullptr, count);
            rendered += count;
            check(engine.currentStep() == expected, "The playhead stays within the chosen bars and wraps to the loop start");
            position += sampleRate * stepDurationSeconds(pattern.tempo, pattern.swing, expected);
        }
    };
    checkWindow(1, 16);
    checkWindow(2, 32);

    pattern.setLoop(0, 64);
    engine.setPlaying(false);
    engine.setPattern(pattern);
    engine.setPlaying(true);
    engine.render(nullptr, 600);
    check(engine.currentStep() == 0, "Changing the start while playing takes effect at the next step");
    pattern.setLoop(3, 16);
    engine.setPattern(pattern);
    engine.render(nullptr, 1);
    check(engine.currentStep() == 48, "A running loop jumps to the newly selected bar at the next step");
    engine.setPlaying(false);
    engine.setPlaying(true);
    engine.render(nullptr, 1);
    check(engine.currentStep() == 48, "Restarting begins at the selected bar");

    pattern.setLoop(3, 32);
    check(pattern.loopStartBar == 2 && pattern.loopEndStep() == maxSteps,
          "Growing the loop moves an invalid start to the latest bar that fits");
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
    engine.render(nullptr, static_cast<int>(rate * 15.0 / pattern.tempo) - 2000 + 650);
    engine.render(nullptr, 200);
    check(engine.peak() == 0.0f, "The following closed hat chokes the open hat");

    pattern.tracks[index(Voice::kick)].solo = true;
    engine.setPlaying(false);
    engine.setPattern(pattern);
    engine.setPlaying(true);
    engine.render(nullptr, 900);
    check(engine.peak() == 0.0f, "An unrelated solo excludes the sounding track");
    engine.audition(0);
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

void checkModulesAndInstability()
{
    Pattern pattern;
    for (std::size_t i = 0; i < trackCount; ++i) {
        auto track = pattern.tracks[i];
        const auto module = track.module;
        check(std::ranges::any_of(spec(module).parameters, [](const ParameterSpec& p) { return p.id == Parameter::pitch; }),
              "Every module exposes pitch");
        auto high = track.base;
        high[index(Parameter::pitch)] *= 2;
        Hit a, b;
        a.start(module, track.base, rate, 987u);
        b.start(module, high, rate, 987u);
        double difference = 0;
        for (int n = 0; n < 8000; ++n) difference += std::abs(a.next() - b.next());
        check(difference > 1.0, "Pitch changes the rendered sound of every module, including clap and crash");
        for (auto target : { Parameter::wobblePitch, Parameter::wobbleFilter, Parameter::wobbleLevel, Parameter::wobbleDrive }) {
            auto wet = track.base;
            wet[index(Parameter::instability)] = 100;
            wet[index(Parameter::cutoff)] = 4500;
            wet[index(Parameter::wobbleRate)] = 45;
            for (auto id : { Parameter::wobblePitch, Parameter::wobbleFilter, Parameter::wobbleLevel, Parameter::wobbleDrive })
                wet[index(id)] = 0;
            auto dry = wet;
            wet[index(target)] = target == Parameter::wobblePitch ? 180 : 90;
            a.start(module, dry, rate, 111u);
            b.start(module, wet, rate, 111u);
            difference = 0;
            for (int n = 0; n < 10000; ++n) {
                const auto first = a.next(), second = b.next();
                check(std::isfinite(second), "Instability renders finite audio");
                difference += std::abs(first - second);
            }
            check(difference > 0.05, "Each Instability destination changes every module");
        }
    }

    for (std::size_t slot = 0; slot < trackCount; ++slot) {
        Pattern reassigned;
        reassigned.tracks[slot].setModule(Voice::kick);
        reassigned.tracks[slot].base[index(Parameter::pitch)] = 82;
        Engine auditioned, directlyTriggered;
        auditioned.prepare(rate); directlyTriggered.prepare(rate);
        auditioned.setPattern(reassigned); directlyTriggered.setPattern(reassigned);
        auditioned.audition(slot);
        directlyTriggered.trigger(Voice::kick, reassigned.tracks[slot].base);
        std::vector<float> a(4000), b(4000);
        auditioned.render(a.data(), int(a.size())); directlyTriggered.render(b.data(), int(b.size()));
        check(a == b, "Audition uses the assigned module and independent patch in every track slot");
    }

    for (std::size_t i = 0; i < trackCount; ++i)
        for (int rateValue : { 1, 25000 }) {
            auto extreme = pattern.tracks[i].base;
            extreme[index(Parameter::instability)] = 100;
            extreme[index(Parameter::wobbleRate)] = static_cast<std::int16_t>(rateValue);
            extreme[index(Parameter::wobblePitch)] = 200;
            extreme[index(Parameter::wobbleFilter)] = 100;
            renderHit(pattern.tracks[i].module, extreme, 44100);
        }

    auto& replaced = pattern.tracks[3];
    replaced.hits[63] = true;
    replaced.mute = true;
    replaced.setLock(velocitySpec(), 63, 20);
    replaced.setModule(Voice::kick);
    check(replaced.hits[63] && replaced.mute && replaced.module == Voice::kick,
          "Module changes retain the sequence and mute state");
    check(replaced.locks[63][index(Parameter::velocity)] == unlocked,
          "Module changes clear old sound automation");
    Engine mapped, reference;
    Pattern kicks, single;
    for (auto& track : kicks.tracks) { track.setModule(Voice::kick); track.hits[0] = true; }
    single.tracks[0].hits[0] = true;
    mapped.prepare(rate); mapped.setPattern(kicks); mapped.setPlaying(true);
    reference.prepare(rate); reference.setPattern(single); reference.setPlaying(true);
    std::vector<float> many(5000), one(5000);
    mapped.render(many.data(), int(many.size())); reference.render(one.data(), int(one.size()));
    double energyMany = 0, energyOne = 0;
    for (std::size_t n = 0; n < one.size(); ++n) { energyMany += many[n] * many[n]; energyOne += one[n] * one[n]; }
    check(energyMany > energyOne * 2.0, "Ten kick modules render simultaneously");
    for (std::size_t track = 0; track < trackCount; ++track) {
        auto muted = kicks;
        muted.tracks[track].mute = true;
        Engine mix;
        mix.prepare(rate);
        mix.setPattern(muted);
        mix.setPlaying(true);
        std::vector<float> withoutTrack(many.size());
        mix.render(withoutTrack.data(), int(withoutTrack.size()));
        check(many != withoutTrack, "Each of the ten simultaneous tracks contributes to the output");
    }
}

void checkTape()
{
    for (double sampleRate : { 8000.0, 44100.0, 48000.0, 96000.0 }) {
        Tape tape;
        tape.prepare(sampleRate);
        tape.set(36, 100);
        double energy = 0;
        for (int n = 0; n < 30000; ++n) {
            const auto input = float((n % 271 < 135 ? 8.0 : -8.0) + 0.3 * std::sin(n * 0.731));
            const auto output = tape.process(input);
            check(std::isfinite(output) && std::abs(output) < 1.0f, "Hard-driven tape stays finite below full scale");
            energy += output * output;
        }
        check(energy > 100.0, "Tape remains audible under extreme drive");
        float tail = 0;
        for (int n = 0; n < int(sampleRate * 2); ++n) tail = tape.process(0);
        check(std::abs(tail) < 0.0001f, "Tape settles back to silence without DC");
    }
    Pattern stressed = Pattern::afterHours();
    stressed.tapeDrive = 36; stressed.tapeMix = 100;
    for (auto& track : stressed.tracks) {
        track.setModule(Voice::kick);
        track.base[index(Parameter::instability)] = 100;
        track.base[index(Parameter::wobblePitch)] = 200;
        track.hits.fill(true);
    }
    Engine whole, split;
    whole.prepare(rate); split.prepare(rate);
    whole.setPattern(stressed); split.setPattern(stressed);
    whole.setPlaying(true); split.setPlaying(true);
    std::vector<float> a(24000), b(24000);
    whole.render(a.data(), int(a.size()));
    for (int offset = 0; offset < int(b.size());) {
        const auto count = std::min(137, int(b.size()) - offset);
        split.render(b.data() + offset, count); offset += count;
    }
    check(a == b, "Tape and instability are independent of callback block size");
    check(std::ranges::all_of(a, [](float x) { return std::isfinite(x) && std::abs(x) < 1; }),
          "Ten hard-driven kick modules cannot hard-clip the output");
}

void checkRatchetsAndHiss()
{
    Pattern pattern;
    pattern.length = 16;
    pattern.tempo = 137;
    pattern.swing = 65;
    auto& track = pattern.tracks[0];
    track.hits.fill(true);
    constexpr std::array counts { 1, 2, 3, 7, 32 };
    for (int step = 0; step < maxSteps; ++step)
        track.ratchets[static_cast<std::size_t>(step)] = static_cast<std::uint8_t>(counts[step % counts.size()]);
    constexpr int frames = 190000;
    Engine sequenced, manual, blocked;
    for (auto* engine : { &sequenced, &manual, &blocked }) { engine->prepare(44100); engine->setPattern(pattern); }
    sequenced.setPlaying(true); blocked.setPlaying(true);
    std::vector<float> actual(frames), expected(frames), split(frames);
    sequenced.render(actual.data(), frames);
    for (int offset = 0; offset < frames;) {
        const auto count = std::min(113, frames - offset);
        blocked.render(split.data() + offset, count); offset += count;
    }
    check(actual == split, "Ratchet scheduling is independent of callback block sizes");
    int rendered = 0;
    double start = 0;
    for (int step = 0; rendered < frames; ++step) {
        const auto duration = 44100 * stepDurationSeconds(pattern.tempo, pattern.swing, step % pattern.length);
        const auto count = track.ratchets[static_cast<std::size_t>(step % pattern.length)];
        for (int repeat = 0; repeat < count; ++repeat) {
            const auto position = std::min(frames, int(std::ceil(start + duration * repeat / count - 1.0e-8)));
            if (position > rendered) manual.render(expected.data() + rendered, position - rendered);
            rendered = position;
            if (rendered == frames) break;
            manual.trigger(Voice::kick, track.patchForStep(step % pattern.length));
        }
        start += duration;
    }
    check(actual == expected, "1, 2, 3, 7 and 32 ratchets land at exact swung fractional sample times across loops");
    sequenced.setPlaying(false);
    sequenced.render(nullptr, 44100);
    sequenced.render(nullptr, 1000);
    check(sequenced.peak() == 0, "Stopping cancels pending ratchets and fades sequenced tails");

    Tape off, hiss, louder, dry;
    for (auto* tape : { &off, &hiss, &louder, &dry }) tape->prepare(rate);
    off.set(0, 100, -96); hiss.set(0, 100, -60); louder.set(0, 100, -36); dry.set(36, 0, -24);
    double quietEnergy = 0, loudEnergy = 0, mean = 0;
    for (int n = 0; n < 48000; ++n) {
        check(off.process(0) == 0, "Hiss Off preserves digital silence");
        check(dry.process(0) == 0, "Zero Tape Mix silences tape hiss");
        const auto low = hiss.process(0), high = louder.process(0);
        check(std::isfinite(high) && std::abs(high) < 1, "Hiss output remains finite and safe");
        if (n > 4000) { quietEnergy += low * low; loudEnergy += high * high; mean += low; }
    }
    check(quietEnergy > 0.001 && loudEnergy > quietEnergy * 100, "Tape hiss produces an adjustable continuous noise floor");
    check(std::abs(mean / 44000) < 0.00001, "Tape hiss has negligible DC offset");
    for (int n = 0; n < 2000; ++n) check(hiss.process(0, 0) == 0, "Master gain zero silences hiss");
}

void checkMasterCompressor()
{
    for (double sampleRate : { 8000.0, 44100.0, 48000.0, 96000.0 }) {
        MasterCompressor dry, wet;
        dry.prepare(sampleRate); wet.prepare(sampleRate); wet.setEnabled(true);
        double dryEnergy = 0, wetEnergy = 0;
        for (int n = 0; n < int(sampleRate * 0.5); ++n) {
            const auto input = float(0.08 * std::sin(n * 2.0 * 3.141592653589793 * 997.0 / sampleRate));
            const auto a = dry.process(input), b = wet.process(input);
            if (n > int(sampleRate * 0.2)) { dryEnergy += a * a; wetEnergy += b * b; }
        }
        check(wetEnergy > dryEnergy * 1.3, "Master Comp increases low-level average loudness");
        for (int n = 0; n < int(sampleRate * 0.25); ++n) {
            const auto input = float(n % 67 == 0 ? 0.999 : 0.7 * std::sin(n * 0.41));
            const auto output = wet.process(input);
            check(std::isfinite(output) && std::abs(output) <= 0.89127f,
                  "Look-ahead mastering limiter respects its -1 dBFS sample ceiling");
        }
        for (int n = 0; n < int(sampleRate * 0.5); ++n) wet.process(0);
        check(wet.process(0) == 0, "Master Comp settles to exact silence");
    }
    MasterCompressor toggled;
    toggled.prepare(rate);
    for (int n = 0; n < 4000; ++n) toggled.process(0.2f);
    auto previous = toggled.process(0.2f);
    for (int mode = 0; mode < 4; ++mode) {
        toggled.setEnabled(mode % 2 == 0);
        for (int n = 0; n < 4000; ++n) {
            const auto sample = toggled.process(0.2f);
            check(std::abs(sample - previous) < 0.005f, "Master Comp toggles smoothly without timeline jumps");
            previous = sample;
        }
    }
    Pattern pattern = Pattern::afterHours();
    pattern.masterComp = true; pattern.tapeMix = 100; pattern.tapeHiss = -36;
    pattern.tracks[0].ratchets[0] = 7;
    Engine whole, split;
    whole.prepare(rate); split.prepare(rate); whole.setPattern(pattern); split.setPattern(pattern);
    whole.setPlaying(true); split.setPlaying(true);
    std::vector<float> a(24000), b(24000);
    whole.render(a.data(), int(a.size()));
    for (int offset = 0; offset < int(b.size());) {
        const auto count = std::min(107, int(b.size()) - offset);
        split.render(b.data() + offset, count); offset += count;
    }
    check(a == b, "Combined ratchets, tape hiss and mastering stay independent of block size");
}

void checkTrackMeters()
{
    Pattern mix;
    mix.volume = 0;
    mix.tracks[0].pan = -100;
    mix.tracks[0].hits[0] = true;
    mix.tracks[1].pan = 100;
    mix.tracks[1].hits[0] = true;
    Engine engine;
    engine.setPattern(mix);
    engine.prepare(rate);
    engine.setPlaying(true);
    engine.renderStereo(nullptr, nullptr, 1024);
    const auto& peaks = engine.trackPeaks();
    check(peaks[0][0] > 0.01f && peaks[0][1] < 0.00001f && peaks[1][1] > 0.01f && peaks[1][0] < 0.00001f,
          "Track meters measure their own stereo signals after pan");
    check(peaks[2][0] == 0.0f && peaks[2][1] == 0.0f && engine.peak() == 0.0f,
          "Silent tracks stay dark and master volume does not affect track meters");
    engine.renderStereo(nullptr, nullptr, 0);
    check(engine.trackPeaks() == TrackPeaks{}, "A new render block resets its track peaks");
}

void checkCrusherAndPlate()
{
    Crusher dry, fine, coarse;
    for (auto* crusher : { &dry, &fine, &coarse }) crusher->prepare(rate);
    dry.set(false, 4, 3000); fine.set(true, 16, 52000); coarse.set(true, 4, 3000);
    float high = 0, low = 0;
    for (int n = 0; n < 12000; ++n) {
        check(dry.process(0.08f) == 0.08f, "Bypassed crusher preserves the input exactly");
        high = fine.process(0.08f); low = coarse.process(0.08f);
    }
    check(std::abs(high - 0.08f) < 0.0001f && std::abs(high - low) > 0.01f,
          "Lower bit depth audibly changes quantisation levels");
    check(Crusher::bitsForAge(0) == 13 && Crusher::bitsForAge(100) == 4
          && Crusher::rateForAge(0) == 52000 && Crusher::rateForAge(100) == 3000,
          "Linked Crush lowers bit depth and sample rate together");
    for (double sampleRate : { 8000.0, 44100.0, 96000.0 }) {
        Plate plate;
        plate.prepare(sampleRate); plate.set(1200, 70);
        double early = 0, late = 0;
        for (int n = 0; n < int(sampleRate * 3); ++n) {
            const auto value = plate.process(n == 0 ? 1.0f : 0.0f);
            check(std::isfinite(value) && std::abs(value) < 1.0f, "Plate impulse response is bounded and finite");
            if (n > sampleRate * 0.1 && n < sampleRate * 0.7) early += value * value;
            if (n > sampleRate * 2.4) late += value * value;
        }
        check(early > 0.001 && late < early * 0.02, "Plate builds a diffuse tail that decays toward silence");
    }
    Plate dark, bright;
    dark.prepare(rate); bright.prepare(rate); dark.set(2500, 0); bright.set(2500, 100);
    double darkHighs = 0, brightHighs = 0;
    float previousDark = 0, previousBright = 0;
    for (int n = 0; n < 48000; ++n) {
        const auto a = dark.process(n == 0 ? 1.0f : 0.0f), b = bright.process(n == 0 ? 1.0f : 0.0f);
        if (n > 4800) { darkHighs += (a - previousDark) * (a - previousDark); brightHighs += (b - previousBright) * (b - previousBright); }
        previousDark = a; previousBright = b;
    }
    check(brightHighs > darkHighs * 1.3, "Plate brightness changes high-frequency decay");

    Pattern pattern;
    pattern.tracks[0].hits[0] = true;
    pattern.tracks[0].crusherOn = true; pattern.tracks[0].crusherBits = 9; pattern.tracks[0].crusherRate = 12000;
    pattern.tracks[0].reverbSend = 83; pattern.masterComp = true;
    Engine whole, split;
    whole.prepare(rate); split.prepare(rate); whole.setPattern(pattern); split.setPattern(pattern);
    whole.setPlaying(true); split.setPlaying(true);
    std::vector<float> a(72000), b(72000);
    whole.render(a.data(), int(a.size()));
    for (int offset = 0; offset < int(b.size());) {
        const auto count = std::min(127, int(b.size()) - offset);
        split.render(b.data() + offset, count); offset += count;
    }
    check(a == b, "Crushers, sends, modulated plate and mastering are callback-size independent");
    double tail = 0;
    for (int n = 48000; n < 72000; ++n) tail += a[std::size_t(n)] * a[std::size_t(n)];
    check(tail > 0.00001, "A nonzero per-track send produces a plate tail after the drum ends");
    pattern.tracks[0].reverbSend = 0;
    Engine noSend;
    noSend.prepare(rate); noSend.setPattern(pattern); noSend.setPlaying(true);
    noSend.render(nullptr, 48000); noSend.render(nullptr, 24000);
    check(noSend.peak() < 1.0e-12f, "A zero send keeps the shared reverb silent");

    const auto render = [](const Pattern& settings, int frames) {
        Engine engine;
        engine.setPattern(settings);
        engine.prepare(rate);
        engine.setPlaying(true);
        std::vector<float> output(static_cast<std::size_t>(frames));
        engine.render(output.data(), frames);
        return output;
    };
    Pattern crushed;
    auto& kick = crushed.tracks[0];
    kick.hits[0] = true;
    kick.crusherOn = true;
    kick.crusherBits = Crusher::bitsForAge(100);
    kick.crusherRate = Crusher::rateForAge(100);
    auto automated = crushed;
    automated.tracks[0].crusherOn = false;
    automated.tracks[0].setLock(crushSpec(), 0, 100);
    check(render(automated, 5000) == render(crushed, 5000), "Crush automation controls the crusher on its step");
    automated.tracks[0].clearLock(Parameter::crush, 0);
    check(render(automated, 5000) != render(crushed, 5000), "Clearing a Crush lock restores the base setting");

    auto wet = crushed;
    wet.tracks[0].reverbSend = wet.tracks[0].delaySend = 100;
    wet.tapeDrive = 30;
    wet.tapeMix = 100;
    wet.tapeHiss = -32;
    wet.stereoWidth = 300;
    wet.masterComp = true;
    const auto effected = render(wet, 24000);
    wet.effectsBypassed = true;
    const auto bypassed = render(wet, 24000);
    check(bypassed == render(crushed, 24000) && effected != bypassed,
          "FX bypass leaves the track crusher and removes master and send effects");
}

void checkPitchContourAndStereo()
{
    Pattern pattern;
    auto& track = pattern.tracks[index(Voice::claves)];
    const auto& pitchSpec = spec(Voice::claves).parameters.front();
    const auto pitch = index(Parameter::pitch);
    track.base[pitch] = 500;
    track.setLock(pitchSpec, 0, 750);
    track.setLock(pitchSpec, 1, 250);
    track.base[pitch] = 1000;
    check(track.patchForStep(0)[pitch] == 1500 && track.patchForStep(1)[pitch] == 500
          && track.patchForStep(2)[pitch] == 1000, "Base pitch transposes locks and sustains their intervals");
    track.setLock(pitchSpec, 0, 800);
    track.base[pitch] = 500;
    check(track.patchForStep(0)[pitch] == 400 && track.patchForStep(1)[pitch] == 250,
          "Pitch edits use the base at the time of editing and leave other locks intact");

    for (const auto module : { Voice::claves, Voice::block }) {
        Track sound;
        sound.setModule(module);
        auto wood = sound.base, metal = sound.base;
        wood[index(Parameter::material)] = 0;
        metal[index(Parameter::material)] = 100;
        Hit a, b;
        a.start(module, wood, rate, 314);
        b.start(module, metal, rate, 314);
        double woodTail = 0, metalTail = 0;
        for (int n = 0; n < 8000; ++n) {
            const auto dry = a.next(), ring = b.next();
            if (n >= 2800) { woodTail += dry * dry; metalTail += ring * ring; }
        }
        check(metalTail > woodTail * 2 && metalTail > 0.001,
              "Metal material rings longer than wood on both percussion modules");
    }

    auto stereoEnergy = [](int width, int pan, bool comp) {
        Pattern settings;
        settings.stereoWidth = width;
        settings.masterComp = comp;
        settings.tracks.front().pan = pan;
        Engine engine;
        engine.setPattern(settings);
        engine.prepare(rate);
        engine.audition(0);
        std::vector<float> left(9000), right(9000);
        engine.renderStereo(left.data(), right.data(), int(left.size()));
        double l = 0, r = 0, side = 0;
        for (std::size_t i = 0; i < left.size(); ++i) {
            check(std::abs(left[i]) < 1 && std::abs(right[i]) < 1, "Stereo outputs remain bounded");
            l += left[i] * left[i];
            r += right[i] * right[i];
            const auto difference = left[i] - right[i];
            side += difference * difference;
        }
        return std::array { l, r, side };
    };
    const auto panned = stereoEnergy(100, -100, true);
    check(panned[0] > 0.1 && panned[1] < 1.0e-10, "Master comp preserves hard panning");
    check(stereoEnergy(0, 70, false)[2] == 0, "Zero stereo width yields identical channels");
    check(stereoEnergy(200, 45, false)[2] > stereoEnergy(100, 45, false)[2] * 2,
          "Stereo expansion increases the difference of the channels");
}

void checkMixerAutomationAndMeter()
{
    Pattern pattern;
    pattern.length = 16;
    auto& kick = pattern.tracks.front();
    kick.hits[0] = kick.hits[1] = true;
    kick.setLock(panSpec(), 0, 0);
    kick.setLock(panSpec(), 1, 200);
    const auto render = [](const Pattern& settings) {
        Engine engine;
        engine.setPattern(settings);
        engine.prepare(rate);
        engine.setPlaying(true);
        std::array<std::vector<float>, 2> audio { std::vector<float>(32000), std::vector<float>(32000) };
        engine.renderStereo(audio[0].data(), audio[1].data(), int(audio[0].size()));
        return audio;
    };
    const auto audio = render(pattern);
    const auto energy = [](const auto& channel, int start, int end) {
        double sum = 0;
        for (int i = start; i < end; ++i) sum += channel[i] * channel[i];
        return sum;
    };
    check(energy(audio[0], 1200, 3500) > 25 * energy(audio[1], 1200, 3500)
          && energy(audio[1], 7000, 9000) > 25 * energy(audio[0], 7000, 9000),
          "Pan locks route successive steps to their programmed channels");
    kick.setLock(reverbSendSpec(), 0, 100);
    const auto wet = render(pattern);
    check(energy(wet[0], 28500, 32000) > energy(audio[0], 28500, 32000) + 0.0001,
          "A send locked on one step feeds the shared plate despite the zero base send");

    kick.clearLock(Parameter::pan, 0);
    kick.clearLock(Parameter::pan, 1);
    kick.clearLock(Parameter::reverbSend, 0);
    const auto centered = render(pattern);
    check(centered[0] == centered[1], "Natural width leaves a centered dry instrument centered");
    pattern.stereoWidth = 400;
    const auto wide = render(pattern);
    double sideEnergy = 0;
    for (std::size_t i = 0; i < wide[0].size(); ++i) {
        const auto side = wide[0][i] - wide[1][i];
        sideEnergy += side * side;
    }
    check(sideEnergy > 0.05, "The expander creates spread from centered sounds");

    MasterCompressor comp;
    comp.prepare(rate);
    for (int i = 0; i < 5000; ++i) comp.process(0.85f);
    check(comp.gainReductionDb() == 0.0f, "Bypass reports zero gain reduction");
    comp.setEnabled(true);
    for (int i = 0; i < 5000; ++i) comp.process(0.85f);
    check(comp.gainReductionDb() > 3.0f, "Loud signals show gain reduction with Master Comp on");
}

void checkBassNotesAndDelay()
{
    Track bass;
    bass.setModule(Voice::bass);
    check(bass.pitchSnap && nearestMidiNote(pitchHz(Voice::bass, bass.baseValue(Parameter::pitch))) == 36,
          "Sine Bass defaults to C2 with note snap on");
    auto a440 = bass.base, nearA = bass.base;
    a440[index(Parameter::pitch)] = 4400;
    nearA[index(Parameter::pitch)] = 4450;
    Hit exact, snapped, free;
    exact.start(Voice::bass, a440, rate, 1, 0, 0, true);
    snapped.start(Voice::bass, nearA, rate, 1, 0, 0, true);
    free.start(Voice::bass, nearA, rate, 1);
    float difference = 0;
    for (int i = 0; i < 4800; ++i) {
        const auto sample = exact.next();
        check(sample == snapped.next(), "Snap uses the exact frequency of the nearest piano note");
        difference += std::abs(sample - free.next());
    }
    check(difference > 1.0f, "Free pitch preserves fractional-Hz tuning");
    const auto& pitch = spec(Voice::bass).parameters.front();
    bass.setLock(pitch, 0, 981); // G2
    bass.base[index(Parameter::pitch)] = 1308; // C3
    check(nearestMidiNote(pitchHz(Voice::bass, bass.lockValue(Parameter::pitch, 0))) == 55,
          "Transposing a snapped bass pattern preserves semitone intervals");

    AnalogDelay delay;
    delay.prepare(rate);
    const auto eighth = echoSeconds(DelayDivision::eighth, 120, 300);
    check(eighth == 0.25 && echoSeconds(DelayDivision::dottedEighth, 120, 300) == 0.375,
          "Delay divisions follow tempo");
    delay.set(eighth, 70, 70, 0, true);
    delay.snapControls();
    float firstLeft = 0, firstRight = 0, nextLeft = 0, nextRight = 0;
    for (int i = 0; i < 24100; ++i) {
        const auto stereo = delay.process({ i == 0 ? 1.0f : 0.0f, 0.0f });
        if (i < 12000) check(stereo[0] == 0 && stereo[1] == 0, "No echo before the delay interval");
        else if (i < 12100) {
            firstLeft = std::max(firstLeft, std::abs(stereo[0]));
            firstRight = std::max(firstRight, std::abs(stereo[1]));
        } else if (i >= 24000) {
            nextLeft = std::max(nextLeft, std::abs(stereo[0]));
            nextRight = std::max(nextRight, std::abs(stereo[1]));
        }
    }
    check(firstLeft > 0.02f && firstRight == 0 && nextRight > 0.01f
          && nextRight > nextLeft && nextRight < firstLeft, "Ping-pong repeats alternate with decay");
}

} // namespace

int main()
{
    checkVoices();
    checkLocks();
    checkTiming();
    checkLoopStart();
    checkMixAndChoke();
    checkMailbox();
    checkModulesAndInstability();
    checkTape();
    checkRatchetsAndHiss();
    checkMasterCompressor();
    checkTrackMeters();
    checkCrusherAndPlate();
    checkPitchContourAndStereo();
    checkMixerAutomationAndMeter();
    checkBassNotesAndDelay();
    std::cout << "Voice, sequencer, lock, choke, solo and mailbox checks passed.\n";
}
