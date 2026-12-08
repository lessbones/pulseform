#include "core/Engine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace pulseform {

bool PatternMailbox::submit(const Pattern& pattern) noexcept
{
    const auto write = writeOffset.load(std::memory_order_relaxed);
    const auto next = (write + 1) % capacity;
    if (next == readOffset.load(std::memory_order_acquire))
        return false;
    snapshots[write] = pattern;
    writeOffset.store(next, std::memory_order_release);
    return true;
}

bool PatternMailbox::receiveLatest(Pattern& pattern) noexcept
{
    const auto read = readOffset.load(std::memory_order_relaxed);
    const auto write = writeOffset.load(std::memory_order_acquire);
    if (read == write)
        return false;
    pattern = snapshots[(write + capacity - 1) % capacity];
    readOffset.store(write, std::memory_order_release);
    return true;
}

void Engine::prepare(double sampleRate)
{
    rate = std::isfinite(sampleRate) && sampleRate >= 8000.0 ? sampleRate : 48000.0;
    masterSmoothing = static_cast<float>(1.0 - std::exp(-1.0 / (0.008 * rate)));
    slots = {};
    ratchets = {};
    clockFrames = 0;
    hostTempo = 0.0;
    tape.prepare(rate);
    tapeRight.prepare(rate);
    plate.prepare(rate);
    delay.prepare(rate);
    for (auto& crusher : crushers) crusher.prepare(rate);
    compressor.prepare(rate);
    widthDelay.assign(static_cast<std::size_t>(std::max(1.0, std::round(rate * 0.011))), 0.0f);
    widthDelayPosition = 0;
    widthBass = 0.0f;
    widthBassAlpha = static_cast<float>(1.0 - std::exp(-2.0 * std::numbers::pi * 260.0 / rate));
    playhead = -1;
    running = false;
    setPattern(pattern);
    sends = sendTargets;
    delaySends = delaySendTargets;
    delayReturn = delayReturnTarget;
    delay.snapControls();
    panGains = panTargets;
    width = widthTarget;
    plateReturn = plateReturnTarget;
    nextStep = pattern.loopStartStep();
    untilStep = 0.0;
    master = masterTarget;
    lastPeak = 0.0f;
    lastTrackPeaks = {};
    lastReductionDb = 0.0f;
}

void Engine::setPattern(const Pattern& fresh) noexcept
{
    const auto previousStart = pattern.loopStartBar;
    const auto previousLength = pattern.length;
    pattern = fresh;
    pattern.setLoop(fresh.loopStartBar, fresh.length);
    if (pattern.loopStartBar != previousStart || !pattern.containsLoopStep(playhead)) {
        nextStep = pattern.loopStartStep();
    } else if (pattern.length != previousLength) {
        nextStep = pattern.containsLoopStep(playhead + 1) ? playhead + 1 : pattern.loopStartStep();
    }
    const auto bypassed = pattern.effectsBypassed;
    const auto tapeMix = bypassed ? 0 : pattern.tapeMix;
    tape.set(pattern.tapeDrive, tapeMix, pattern.tapeHiss);
    tapeRight.set(pattern.tapeDrive, tapeMix, pattern.tapeHiss);
    compressor.setEnabled(!bypassed && pattern.masterComp);
    plate.set(pattern.reverbDecay, pattern.reverbBrightness);
    updateDelaySettings();
    delayReturnTarget = bypassed ? 0.0f : std::clamp(pattern.delayReturn, 0, 100) * 0.01f;
    widthTarget = bypassed ? 1.0f : std::clamp(pattern.stereoWidth, 0, 400) * 0.01f;
    plateReturnTarget = bypassed ? 0.0f : std::clamp(pattern.reverbReturn, 0, 100) * 0.01f;
    for (std::size_t i = 0; i < trackCount; ++i)
        updateTrackMixTargets(i);
    anySolo = std::ranges::any_of(pattern.tracks, &Track::solo);
    masterTarget = static_cast<float>(std::clamp(pattern.volume, 0, 100)) * 0.01f;
}

void Engine::updateTrackMixTargets(std::size_t index) noexcept
{
    const auto& track = pattern.tracks[index];
    const auto lock = [&](Parameter parameter) {
        return running && pattern.containsLoopStep(playhead) ? track.lockValue(parameter, playhead) : unlocked;
    };
    const auto value = [&](Parameter parameter) {
        const auto locked = lock(parameter);
        return locked == unlocked ? track.baseValue(parameter) : locked;
    };
    const auto crush = lock(Parameter::crush);
    if (crush == unlocked) crushers[index].set(track.crusherOn, track.crusherBits, track.crusherRate);
    else crushers[index].set(crush > 0, Crusher::bitsForAge(crush), Crusher::rateForAge(crush));
    const auto position = value(Parameter::pan);
    sendTargets[index] = std::clamp(value(Parameter::reverbSend), 0, 100) * 0.01f;
    delaySendTargets[index] = std::clamp(value(Parameter::delaySend), 0, 100) * 0.01f;
    const auto angle = std::clamp(position, 0, 200) * std::numbers::pi / 400.0;
    panTargets[index] = { static_cast<float>(std::cos(angle) * std::numbers::sqrt2),
                          static_cast<float>(std::sin(angle) * std::numbers::sqrt2) };
}

void Engine::setPlaying(bool playing) noexcept
{
    if (running == playing)
        return;
    running = playing;
    ratchets = {};
    nextStep = pattern.loopStartStep();
    untilStep = 0.0;
    playhead = -1;
    if (!running) {
        for (std::size_t i = 0; i < trackCount; ++i) updateTrackMixTargets(i);
        for (auto& slot : slots)
            if (slot.sequenced) slot.hit.choke();
    }
}

void Engine::endSequence() noexcept
{
    // Leave voices and their final mix targets in place so an offline bounce can ring out.
    running = false;
    playhead = -1;
    ratchets = {};
}

void Engine::strike(Voice voice, const Patch& patch, bool sequenced, double phaseOffset, std::size_t track) noexcept
{
    if (voice == Voice::closedHat || voice == Voice::openHat)
        for (auto& slot : slots)
            if (slot.hit.voice() == Voice::openHat)
                slot.hit.choke();

    if (voice == Voice::bass)
        for (auto& slot : slots)
            if (slot.track == track && slot.hit.voice() == Voice::bass)
                slot.hit.choke();

    Slot* destination = &slots.front();
    for (auto& slot : slots) {
        if (!slot.hit.isActive()) {
            destination = &slot;
            break;
        }
        if (slot.order < destination->order)
            destination = &slot;
    }

    seed = seed * 1664525u + 1013904223u;
    destination->hit.start(voice, patch, rate, seed, static_cast<double>(clockFrames) / rate, phaseOffset, pattern.tracks[track].pitchSnap);
    destination->sequenced = sequenced;
    destination->track = track;
    destination->order = ++triggerOrder;
}

void Engine::audition(std::size_t trackIndex) noexcept
{
    if (trackIndex >= pattern.tracks.size()) return;
    const auto& track = pattern.tracks[trackIndex];
    strike(track.module, track.base, false, trackIndex * 0.113, trackIndex);
}

void Engine::triggerTrack(std::size_t trackIndex, int velocity) noexcept
{
    if (trackIndex >= pattern.tracks.size() || velocity <= 0) return;
    const auto& track = pattern.tracks[trackIndex];
    if (track.mute || (anySolo && !track.solo)) return;
    auto patch = track.base;
    patch[index(Parameter::velocity)] = static_cast<std::int16_t>(std::clamp(velocity, 1, 100));
    strike(track.module, patch, false, trackIndex * 0.113, trackIndex);
}

double Engine::effectiveTempo() const noexcept
{
    return hostTempo > 0.0 ? hostTempo : pattern.tempo;
}

void Engine::updateDelaySettings() noexcept
{
    delay.set(echoSeconds(static_cast<DelayDivision>(pattern.delayDivision), effectiveTempo(), pattern.delayMilliseconds),
              pattern.delayFeedback, pattern.delayTone, pattern.delayWow, pattern.delayPingPong);
}

void Engine::setHostTempo(double bpm) noexcept
{
    bpm = std::isfinite(bpm) && bpm > 0.0 ? std::clamp(bpm, double(minTempo), double(maxTempo)) : 0.0;
    if (bpm == hostTempo) return;
    hostTempo = bpm;
    updateDelaySettings();
}

void Engine::seekToBeat(double quarterNotes) noexcept
{
    if (!std::isfinite(quarterNotes)) return;
    // The host's beat zero is the first step of the selected Pulseform loop.
    auto position = std::fmod(quarterNotes * 4.0, static_cast<double>(pattern.length));
    if (position < 0) position += pattern.length;
    if (pattern.length - position < 1.0e-8) position = 0.0;
    const auto ratio = std::clamp(pattern.swing, 0, maxSwing) / 200.0;
    const auto pair = static_cast<int>(position / 2.0) * 2;
    const auto oddStart = pair + 1.0 + ratio;
    const bool odd = position + 1.0e-8 >= oddStart;
    const auto step = pair + static_cast<int>(odd);
    const auto stepStart = odd ? oddStart : static_cast<double>(pair);
    const auto samplesPerStep = 15.0 * rate / effectiveTempo();
    const auto elapsed = std::max(0.0, (position - stepStart) * samplesPerStep);
    if (playhead != pattern.loopStartStep() + step)
        for (auto& slot : slots)
            if (slot.sequenced) slot.hit.choke();
    nextStep = pattern.loopStartStep() + step;
    untilStep = -elapsed;
    advance();
    // Leave only repeats that have yet to occur at this host position.
    for (auto& ratchet : ratchets) {
        while (ratchet.remaining > 0 && ratchet.until < -1.0e-8) {
            --ratchet.remaining;
            ratchet.until += ratchet.interval;
        }
    }
}

void Engine::trigger(Voice voice, const Patch& patch) noexcept
{
    const auto track = std::min(index(voice), trackCount - 1);
    strike(voice, patch, false, track * 0.113, track);
}

void Engine::advance() noexcept
{
    playhead = nextStep;
    const auto step = static_cast<std::size_t>(playhead);
    const auto shouldPlay = [&](const Track& track) {
        return track.hits[step] && !track.mute && (!anySolo || track.solo);
    };

    const auto duration = rate * stepDurationSeconds(effectiveTempo(), pattern.swing, playhead);
    for (std::size_t voice = 0; voice < trackCount; ++voice) {
        const auto& track = pattern.tracks[voice];
        const auto count = std::clamp(int(track.ratchets[step]), 1, maxRatchets);
        updateTrackMixTargets(voice);
        ratchets[voice] = { shouldPlay(track) ? count : 0, untilStep, duration / count };
    }

    nextStep = playhead + 1 < pattern.loopEndStep() ? playhead + 1 : pattern.loopStartStep();
    untilStep += rate * stepDurationSeconds(effectiveTempo(), pattern.swing, playhead);
}

void Engine::advanceRatchets() noexcept
{
    std::array<bool, trackCount> due {};
    bool closedHatNow = false;
    for (std::size_t i = 0; i < trackCount; ++i) {
        auto& ratchet = ratchets[i];
        if (ratchet.remaining == 0 || ratchet.until > 1.0e-8) continue;
        --ratchet.remaining;
        ratchet.until += ratchet.interval;
        const auto& track = pattern.tracks[i];
        due[i] = !track.mute && (!anySolo || track.solo);
        closedHatNow |= due[i] && track.module == Voice::closedHat;
    }
    for (std::size_t i = 0; i < trackCount; ++i) {
        const auto& track = pattern.tracks[i];
        if (due[i] && !(closedHatNow && track.module == Voice::openHat))
            strike(track.module, track.patchForStep(playhead), true, i * 0.113, i);
    }
}

void Engine::render(float* mono, int sampleCount) noexcept
{
    renderOutput(mono, nullptr, sampleCount, true);
}

void Engine::renderStereo(float* left, float* right, int sampleCount) noexcept
{
    renderOutput(left, right, sampleCount, false);
}

void Engine::renderOutput(float* left, float* right, int sampleCount, bool mono) noexcept
{
    lastPeak = 0.0f;
    lastTrackPeaks = {};
    lastReductionDb = 0.0f;
    for (int sample = 0; sample < sampleCount; ++sample) {
        if (running && untilStep <= 1.0e-8)
            advance();
        if (running) advanceRatchets();

        std::array<float, trackCount> tracks {};
        for (auto& slot : slots)
            if (slot.hit.isActive())
                tracks[slot.track] += slot.hit.next();
        std::array<float, 2> mixed {}, echoInput {};
        float send = 0.0f;
        for (std::size_t i = 0; i < trackCount; ++i) {
            const auto sound = crushers[i].process(tracks[i]);
            sends[i] += (sendTargets[i] - sends[i]) * masterSmoothing;
            send += sound * sends[i];
            delaySends[i] += (delaySendTargets[i] - delaySends[i]) * masterSmoothing;
            for (std::size_t channel = 0; channel < mixed.size(); ++channel) {
                auto& gain = panGains[i][channel];
                gain += (panTargets[i][channel] - gain) * masterSmoothing;
                const auto panned = sound * gain;
                lastTrackPeaks[i][channel] = std::max(lastTrackPeaks[i][channel], std::abs(panned));
                mixed[channel] += panned;
                echoInput[channel] += panned * delaySends[i];
            }
        }
        plateReturn += (plateReturnTarget - plateReturn) * masterSmoothing;
        delayReturn += (delayReturnTarget - delayReturn) * masterSmoothing;
        const auto wet = plate.processStereo(send);
        const auto echoes = delay.process(echoInput);
        for (std::size_t channel = 0; channel < mixed.size(); ++channel)
            mixed[channel] += wet[channel] * plateReturn + echoes[channel] * delayReturn;

        width += (widthTarget - width) * masterSmoothing;
        const auto mid = (mixed[0] + mixed[1]) * 0.5f;
        // An all-pass decorrelates the upper part of the center signal. Adding
        // it with opposite polarity preserves the mid before master processing.
        widthBass += widthBassAlpha * (mid - widthBass);
        const auto highMid = mid - widthBass;
        const auto delayed = widthDelay[widthDelayPosition];
        const auto decorrelated = delayed - 0.55f * highMid;
        widthDelay[widthDelayPosition] = highMid + 0.55f * decorrelated;
        if (++widthDelayPosition == widthDelay.size()) widthDelayPosition = 0;
        const auto spread = std::max(0.0f, width - 1.0f) * 0.5f;
        const auto side = (mixed[0] - mixed[1]) * 0.5f * width + decorrelated * spread;
        master += (masterTarget - master) * masterSmoothing;
        const auto gain = master * 0.88f;
        const auto safe = compressor.process(tape.process((mid + side) * gain, master),
                                             tapeRight.process((mid - side) * gain, master));
        lastReductionDb = std::max(lastReductionDb, compressor.gainReductionDb());
        ++clockFrames;
        const auto downmix = (safe[0] + safe[1]) * 0.5f;
        if (left != nullptr) left[sample] = mono ? downmix : safe[0];
        if (right != nullptr) right[sample] = safe[1];
        const auto peak = mono ? std::abs(downmix) : std::max(std::abs(safe[0]), std::abs(safe[1]));
        lastPeak = std::max(lastPeak, peak);
        if (running) {
            untilStep -= 1.0;
            for (auto& ratchet : ratchets) ratchet.until -= 1.0;
        }
    }
}

} // namespace pulseform
