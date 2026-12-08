#include "app/AudioExport.h"
#include "core/Engine.h"
#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>

namespace pulseform {

juce::Result exportAudio(Pattern pattern, const juce::File& destination, bool includeTail)
{
    constexpr int sampleRate = 48000;
    constexpr int blockSize = 1024;
    constexpr int tailFrames = 8 * sampleRate;
    constexpr int fadeFrames = sampleRate / 50;

    juce::TemporaryFile temporary(destination);
    std::unique_ptr<juce::OutputStream> stream = temporary.getFile().createOutputStream();
    if (stream == nullptr)
        return juce::Result::fail("Could not open the WAV file for writing.");

    juce::WavAudioFormat wav;
    const auto options = juce::AudioFormatWriterOptions{}
        .withSampleRate(sampleRate).withNumChannels(2).withBitsPerSample(24);
    auto writer = wav.createWriterFor(stream, options);
    if (writer == nullptr)
        return juce::Result::fail("Could not start the WAV writer.");

    pattern.setLoop(pattern.loopStartBar, pattern.length);
    double loopSeconds = 0.0;
    for (auto step = pattern.loopStartStep(); step < pattern.loopEndStep(); ++step)
        loopSeconds += stepDurationSeconds(pattern.tempo, pattern.swing, step);

    const auto loopFrames = static_cast<int>(std::lround(loopSeconds * sampleRate));
    Engine engine;
    engine.setPattern(pattern);
    engine.prepare(sampleRate);
    engine.setPlaying(true);
    juce::AudioBuffer<float> buffer(2, blockSize);
    const auto render = [&](int frames) {
        engine.renderStereo(buffer.getWritePointer(0), buffer.getWritePointer(1), frames);
    };
    const auto write = [&](int remaining, bool fade) {
        while (remaining > 0) {
            const auto frames = std::min(remaining, blockSize);
            render(frames);
            if (fade && remaining - frames < fadeFrames) {
                const auto start = std::max(0, remaining - fadeFrames);
                buffer.applyGainRamp(start, frames - start,
                                     static_cast<float>(remaining - start) / fadeFrames,
                                     static_cast<float>(remaining - frames) / fadeFrames);
            }
            if (!writer->writeFromAudioSampleBuffer(buffer, 0, frames)) return false;
            remaining -= frames;
        }
        return true;
    };

    const auto latency = engine.latencySamples();
    render(latency);
    if (!write(loopFrames - latency, false))
        return juce::Result::fail("Could not write the WAV audio.");
    engine.endSequence();
    if (!write(latency + (includeTail ? tailFrames : 0), includeTail) || !writer->flush())
        return juce::Result::fail("Could not finish writing the WAV audio.");
    writer.reset();

    if (!temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail("Could not save the WAV to the selected location.");
    return juce::Result::ok();
}

} // namespace pulseform
