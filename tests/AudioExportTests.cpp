#include "app/AudioExport.h"
#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdlib>
#include <iostream>

namespace {

void check(bool ok, const char* message)
{
    if (ok) return;
    std::cerr << message << '\n';
    std::exit(EXIT_FAILURE);
}

} // namespace

int main()
{
    pulseform::Pattern pattern;
    pattern.setLoop(1, 16);
    pattern.tempo = 125;
    pattern.swing = 60;
    auto& kick = pattern.tracks.front();
    kick.pan = -100;
    kick.hits[16] = true;
    kick.hits[31] = true;
    constexpr int loopFrames = 92160;

    juce::TemporaryFile loop(".wav"), withTail(".wav");
    juce::WavAudioFormat wav;
    check(pulseform::exportAudio(pattern, loop.getFile(), false).wasOk(), "WAV loop export succeeds");
    const std::unique_ptr<juce::AudioFormatReader> loopReader(
        wav.createReaderFor(loop.getFile().createInputStream().release(), true));
    check(loopReader && loopReader->numChannels == 2 && loopReader->bitsPerSample == 24
          && loopReader->sampleRate == 48000 && loopReader->lengthInSamples == loopFrames,
          "WAV format and loop length match the requested bar");
    juce::AudioBuffer<float> samples(2, 144);
    check(loopReader->read(&samples, 0, samples.getNumSamples(), 0, true, true)
          && samples.getMagnitude(0, 0, samples.getNumSamples()) > 0.01f
          && samples.getMagnitude(1, 0, samples.getNumSamples()) < 0.00001f,
          "Export starts at the selected bar without compressor latency and preserves stereo pan");

    kick.reverbSend = 70;
    check(pulseform::exportAudio(pattern, withTail.getFile(), true).wasOk(), "WAV export with tail succeeds");
    const std::unique_ptr<juce::AudioFormatReader> tailReader(
        wav.createReaderFor(withTail.getFile().createInputStream().release(), true));
    check(tailReader && tailReader->lengthInSamples == loopFrames + 8 * 48000,
          "Tail mode appends exactly eight seconds");
    check(tailReader->read(&samples, 0, samples.getNumSamples(), loopFrames + 100, true, true)
          && samples.getMagnitude(0, samples.getNumSamples()) > 0.0001f,
          "The final hit or its reverb continues after the loop boundary");
    std::cout << "WAV export format, selected loop, latency, stereo and effect tail passed.\n";
}
