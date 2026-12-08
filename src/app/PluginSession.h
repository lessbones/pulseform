#pragma once

#include "app/PatternFile.h"

#include <atomic>
#include <functional>
#include <mutex>

namespace pulseform {

struct PlaybackSignals {
    std::atomic<bool> playing { false }, ready { false };
    std::atomic<unsigned> auditions { 0 };
    std::atomic<int> step { -1 };
    std::atomic<float> peak { 0 }, reduction { 0 };

    static void accumulate(std::atomic<float>& meter, float value) noexcept
    {
        auto previous = meter.load(std::memory_order_relaxed);
        while (previous < value &&
               !meter.compare_exchange_weak(previous, value, std::memory_order_relaxed)) {}
    }
};

class PluginSession {
public:
    struct Snapshot { PatternDocument document; unsigned restoreRevision; };

    Snapshot snapshot() const
    {
        const std::scoped_lock lock(documentMutex);
        return { document, restoreRevision.load(std::memory_order_relaxed) };
    }

    void edit(const PatternDocument& next, unsigned editorRevision)
    {
        {
            const std::scoped_lock lock(documentMutex);
            if (editorRevision != restoreRevision.load(std::memory_order_relaxed)) return;
            updateDocument(next);
        }
        if (onEdit) onEdit();
    }

    void restore(const PatternDocument& next)
    {
        const std::scoped_lock lock(documentMutex);
        updateDocument(next);
        restoreRevision.fetch_add(1, std::memory_order_release);
    }

    bool readAudioPattern(Pattern& destination, unsigned& seen) noexcept
    {
        if (audioRevision.load(std::memory_order_acquire) == seen) return false;
        const juce::SpinLock::ScopedTryLockType lock(audioLock);
        if (!lock.isLocked()) return false;
        destination = audioPattern;
        seen = audioRevision.load(std::memory_order_relaxed);
        return true;
    }

    void setSync(bool sync)
    {
        manualPlay.store(false);
        hostSync.store(sync);
        if (onEdit) onEdit();
    }

    void setPlaying(bool play)
    {
        if (hostSync.load()) {
            sequencerArmed.store(play);
            if (onEdit) onEdit();
        } else {
            manualPlay.store(play);
        }
    }

    PlaybackSignals playback;
    std::atomic<bool> hostSync { true }, sequencerArmed { true }, manualPlay { false };
    std::atomic<double> hostBpm { 0 };
    std::atomic<unsigned> restoreRevision { 0 };
    std::function<void()> onEdit;

private:
    void updateDocument(const PatternDocument& next)
    {
        document = next;
        const juce::SpinLock::ScopedLockType lock(audioLock);
        audioPattern = next.pattern;
        audioRevision.fetch_add(1, std::memory_order_release);
    }

    mutable std::mutex documentMutex;
    PatternDocument document { "After Hours", Pattern::afterHours() };
    juce::SpinLock audioLock;
    Pattern audioPattern { document.pattern };
    std::atomic<unsigned> audioRevision { 1 };
};

} // namespace pulseform
