#include "core/Engine.h"

#include <algorithm>
#include <cmath>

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

void Engine::prepare(double sampleRate) noexcept
{
    rate = std::isfinite(sampleRate) && sampleRate >= 8000.0 ? sampleRate : 48000.0;
    masterSmoothing = static_cast<float>(1.0 - std::exp(-1.0 / (0.008 * rate)));
    slots = {};
    playhead = -1;
    nextStep = 0;
    untilStep = 0.0;
    master = masterTarget;
    lastPeak = 0.0f;
    running = false;
}

void Engine::setPattern(const Pattern& fresh) noexcept
{
    pattern = fresh;
    pattern.length = std::clamp(pattern.length, stepsPerBar, maxSteps);
    anySolo = std::ranges::any_of(pattern.tracks, &Track::solo);
    masterTarget = static_cast<float>(std::clamp(pattern.volume, 0, 100)) * 0.01f;
}

void Engine::setPlaying(bool playing) noexcept
{
    if (running == playing)
        return;
    running = playing;
    nextStep = 0;
    untilStep = 0.0;
    playhead = -1;
    if (!running)
        for (auto& slot : slots)
            if (slot.sequenced)
                slot.hit.choke();
}

void Engine::strike(Voice voice, const Patch& patch, bool sequenced) noexcept
{
    if (voice == Voice::closedHat || voice == Voice::openHat)
        for (auto& slot : slots)
            if (slot.hit.voice() == Voice::openHat)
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
    destination->hit.start(voice, patch, rate, seed);
    destination->sequenced = sequenced;
    destination->order = ++triggerOrder;
}

void Engine::trigger(Voice voice, const Patch& patch) noexcept
{
    strike(voice, patch, false);
}

void Engine::advance() noexcept
{
    playhead = nextStep % pattern.length;
    const auto step = static_cast<std::size_t>(playhead);
    const auto shouldPlay = [&](const Track& track) {
        return track.hits[step] && !track.mute && (!anySolo || track.solo);
    };

    for (std::size_t voice = 0; voice < voiceCount; ++voice) {
        const auto& track = pattern.tracks[voice];
        if (!shouldPlay(track))
            continue;
        if (voiceAt(voice) == Voice::openHat && shouldPlay(pattern.tracks[index(Voice::closedHat)]))
            continue;
        strike(voiceAt(voice), track.patchForStep(playhead), true);
    }

    nextStep = (playhead + 1) % pattern.length;
    untilStep += rate * stepDurationSeconds(pattern.tempo, pattern.swing, playhead);
}

void Engine::render(float* mono, int sampleCount) noexcept
{
    lastPeak = 0.0f;
    for (int sample = 0; sample < sampleCount; ++sample) {
        if (running && untilStep <= 1.0e-8)
            advance();

        float mixed = 0.0f;
        for (auto& slot : slots)
            if (slot.hit.isActive())
                mixed += slot.hit.next();

        master += (masterTarget - master) * masterSmoothing;
        const auto amplified = mixed * master * 0.88f;
        const auto output = amplified / (1.0f + 0.35f * std::abs(amplified));
        const auto safe = std::clamp(output, -1.0f, 1.0f);
        if (mono != nullptr)
            mono[sample] = safe;
        lastPeak = std::max(lastPeak, std::abs(safe));
        if (running)
            untilStep -= 1.0;
    }
}

} // namespace pulseform
