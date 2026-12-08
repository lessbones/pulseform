#include "app/Studio.h"

#include <cmath>

namespace pulseform {
namespace {

class PulseformProcessor final : public juce::AudioProcessor {
public:
    PulseformProcessor()
        : AudioProcessor(BusesProperties().withOutput("Stereo Output", juce::AudioChannelSet::stereo(), true))
    {
        session.onEdit = [this] { updateHostDisplay(juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged(true)); };
    }

    const juce::String getName() const override { return "Pulseform"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 30.0; }
    bool hasEditor() const override { return true; }

    bool isBusesLayoutSupported(const BusesLayout& layout) const override
    {
        return layout.getMainInputChannelSet().isDisabled() &&
               (layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
                || layout.getMainOutputChannelSet() == juce::AudioChannelSet::mono());
    }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void prepareToPlay(double sampleRate, int) override
    {
        rate = sampleRate;
        engine.prepare(sampleRate);
        setLatencySamples(std::clamp(static_cast<int>(std::ceil(sampleRate * 0.003)), 1, 1023));
        patternRevision = 0;
        expectedBeat.reset();
        session.playback.ready.store(true);
    }

    void releaseResources() override
    {
        session.playback.ready.store(false);
        session.playback.playing.store(false);
        session.playback.step.store(-1);
        expectedBeat.reset();
    }

    using AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        const juce::ScopedNoDenormals noDenormals;
        const auto oldStart = pattern.loopStartBar;
        const auto oldLength = pattern.length;
        if (session.readAudioPattern(pattern, patternRevision)) engine.setPattern(pattern);

        const bool sync = session.hostSync.load(std::memory_order_relaxed);
        auto* host = getPlayHead();
        const auto position = sync && host ? host->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo>{};
        const auto bpm = position && position->getBpm() ? *position->getBpm() : 0.0;
        session.hostBpm.store(bpm, std::memory_order_relaxed);
        engine.setHostTempo(bpm);
        const bool playing = sync ? position && position->getIsPlaying() && session.sequencerArmed.load()
                                  : session.manualPlay.load();
        engine.setPlaying(playing);
        session.playback.playing.store(playing, std::memory_order_relaxed);
        const auto beat = position ? position->getPpqPosition() : juce::Optional<double>{};
        if (playing && beat && std::isfinite(*beat)) {
            const double tolerance = 2.0 * std::max(1.0, bpm) / (60.0 * rate) + 1.0e-7;
            if (!expectedBeat || std::abs(*beat - *expectedBeat) > tolerance ||
                oldStart != pattern.loopStartBar || oldLength != pattern.length)
                engine.seekToBeat(*beat);
            expectedBeat = *beat + (bpm > 0.0 ? bpm : pattern.tempo) * buffer.getNumSamples() / (60.0 * rate);
        } else {
            expectedBeat.reset();
        }

        const auto auditions = session.playback.auditions.exchange(0, std::memory_order_relaxed);
        for (std::size_t track = 0; track < trackCount; ++track)
            if ((auditions & (1u << track)) != 0) engine.audition(track);

        const auto channels = buffer.getNumChannels();
        auto render = [&](int offset, int count) {
            if (count <= 0) return;
            if (channels >= 2)
                engine.renderStereo(buffer.getWritePointer(0, offset), buffer.getWritePointer(1, offset), count);
            else
                engine.render(channels == 1 ? buffer.getWritePointer(0, offset) : nullptr, count);
            PlaybackSignals::accumulate(session.playback.peak, engine.peak());
            PlaybackSignals::accumulate(session.playback.reduction, engine.gainReductionDb());
        };

        int rendered = 0;
        for (const auto metadata : midi) {
            if (metadata.numBytes < 3 || (metadata.data[0] & 0xf0) != 0x90 || metadata.data[2] == 0)
                continue;
            const auto track = int(metadata.data[1]) - 36;
            if (track < 0 || track >= int(trackCount)) continue;
            const auto offset = std::clamp(metadata.samplePosition, rendered, buffer.getNumSamples());
            render(rendered, offset - rendered);
            rendered = offset;
            engine.triggerTrack(static_cast<std::size_t>(track), (int(metadata.data[2]) * 100 + 63) / 127);
        }
        render(rendered, buffer.getNumSamples() - rendered);
        midi.clear();
        session.playback.step.store(engine.currentStep(), std::memory_order_relaxed);
    }

    void getStateInformation(juce::MemoryBlock& destination) override
    {
        auto state = juce::JSON::parse(patternJson(session.snapshot().document));
        if (auto* object = state.getDynamicObject()) {
            object->setProperty("hostSync", session.hostSync.load());
            object->setProperty("sequencerArmed", session.sequencerArmed.load());
        }
        const auto json = juce::JSON::toString(state, true);
        destination.replaceAll(json.toRawUTF8(), json.getNumBytesAsUTF8());
    }

    void setStateInformation(const void* data, int size) override
    {
        if (data == nullptr || size <= 0 || size > 1024 * 1024) return;
        const auto json = juce::String::fromUTF8(static_cast<const char*>(data), size);
        PatternDocument document;
        if (parsePattern(json, document).failed()) return;
        const auto state = juce::JSON::parse(json);
        session.hostSync.store(static_cast<bool>(state.getProperty("hostSync", true)));
        session.sequencerArmed.store(static_cast<bool>(state.getProperty("sequencerArmed", true)));
        session.manualPlay.store(false);
        session.restore(document);
    }

    juce::AudioProcessorEditor* createEditor() override
    {
        class Editor final : public juce::AudioProcessorEditor {
        public:
            explicit Editor(PulseformProcessor& processor)
                : AudioProcessorEditor(processor), studio(&processor.session)
            {
                addAndMakeVisible(studio);
                setResizable(true, true);
                setResizeLimits(1080, 790, 2200, 1500);
                setSize(1280, 880);
            }

            void resized() override { studio.setBounds(getLocalBounds()); }

        private:
            Studio studio;
        };
        return new Editor(*this);
    }

private:
    PluginSession session;
    Engine engine;
    Pattern pattern;
    unsigned patternRevision = 0;
    double rate = 48000.0;
    std::optional<double> expectedBeat;
};

} // namespace
} // namespace pulseform

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new pulseform::PulseformProcessor;
}
