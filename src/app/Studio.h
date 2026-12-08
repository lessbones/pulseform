#pragma once

#include "app/PluginSession.h"
#include "core/Engine.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <future>
#include <optional>

namespace pulseform {

class Studio final : public juce::Component,
                     private juce::AudioIODeviceCallback,
                     private juce::Timer {
public:
    explicit Studio(PluginSession* hosted = nullptr);
    ~Studio() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    class Theme final : public juce::LookAndFeel_V4 {
    public:
        Theme();
        void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
        void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
        void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
        void drawLinearSlider(juce::Graphics&, int, int, int, int, float, float, float,
                              juce::Slider::SliderStyle, juce::Slider&) override;
    };

    class StepButton final : public juce::TextButton {
    public:
        struct State {
            juce::Colour colour;
            int ratchets = 1;
            bool hit = false, locked = false, selected = false, playing = false, audible = true, quarter = false;
            bool operator==(const State&) const = default;
        };
        void update(State);
        void paintButton(juce::Graphics&, bool, bool) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        bool keyPressed(const juce::KeyPress&) override;

        std::function<void()> onSelect;
        std::function<void()> onRatchetStart;
        std::function<void(int)> onRatchetCommit;
        std::function<void(juce::Point<int>, bool, bool)> onPaint;

    private:
        State visual;
        bool painting = false, ratcheting = false, ratchetEdited = false;
        int ratchetPreview = 1, ratchetStart = 1;
        int ratchetAnchor = 0, ratchetOffset = 0;
    };

    class Lane final : public juce::Component, public juce::SettableTooltipClient {
    public:
        explicit Lane(Studio&);
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override;
        void mouseDrag(const juce::MouseEvent&) override;

    private:
        void write(juce::Point<float>);
        Studio& studio;
        bool erasing = false;
        int lastColumn = -1;
        int lastValue = 0;
    };

    struct TrackStrip {
        juce::TextButton audition { text("▶") };
        juce::TextButton name;
        juce::TextButton mute { "M" };
        juce::TextButton solo { "S" };
        std::array<StepButton, stepsPerBar> steps;
    };

    class KnobDial final : public juce::Slider {
    public:
        void mouseDown(const juce::MouseEvent&) override;
        std::function<bool()> usePlaybackValueOnDrag;
    };

    struct Knob {
        void showValue(const ParameterSpec&, int value);
        KnobDial dial;
        juce::Label caption;
        juce::Label reading;
    };

    struct MixerStrip {
        std::array<Knob, 4> controls;
        juce::Rectangle<int> area, meter;
        std::array<float, 2> levels {};
    };

    struct KnobGesture {
        std::size_t track;
        Parameter parameter;
        std::optional<int> heldValue;
    };

    const ParameterSpec& laneParameter() const;
    const ParameterSpec* instrumentKnob(std::size_t) const;
    Voice selectedModule() const { return selectedTrack().module; }
    std::span<const ParameterSpec> knobParameters() const { return instabilityPage ? instabilitySpecs() : spec(selectedModule()).parameters; }
    Track& selectedTrack() { return document.pattern.tracks[selectedTrackIndex]; }
    const Track& selectedTrack() const { return document.pattern.tracks[selectedTrackIndex]; }
    juce::Colour voiceColour() const;
    void select(std::size_t track, int step);
    void selectBar(int bar);
    void setTransport(bool);
    void syncTransport();
    void syncGrid();
    void syncVoice();
    void syncKnobPlayback();
    void syncLane();
    void syncSession();
    void syncLoopControls();
    void syncMixer();
    void setMixerView(bool enabled);
    void layoutMixer(juce::Rectangle<int> area);
    void layoutPattern(juce::Rectangle<int> area);
    void paintMixer(juce::Graphics&);
    void syncDelayControls();
    void change(bool waveformChanged = false);
    void requestSave();
    void saveSession();
    void buildWaveform();
    void audition(std::size_t track);
    void updateKnob(std::size_t);
    void updateMixerKnob(std::size_t track, std::size_t control);
    bool recordingKnobs() const;
    bool recordKnobChange(Parameter, int value);
    void recordValue(Parameter, int step, int value);
    void finishKnobGesture();
    void lockValue(int step, std::optional<int> value);
    void load(PatternDocument);
    void showNewMenu();
    void paintSteps(juce::Point<int>, bool start, bool erase);
    void openPattern();
    void exportPattern();
    void showAudioExportMenu();
    void chooseAudioExportFile(bool includeTail);
    void openAudioSettings();
    void status(juce::String, bool error = false);
    void timerCallback() override;

    void audioDeviceAboutToStart(juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const*, int, int,
                                          const juce::AudioIODeviceCallbackContext&) override;

    struct StandaloneAudio {
        juce::AudioDeviceManager devices;
        PatternMailbox mailbox;
        Engine engine;
        Pattern audioPattern;
    };
    Theme theme;
    PatternDocument document { "After Hours", Pattern::afterHours() };
    PluginSession* const plugin;
    std::unique_ptr<StandaloneAudio> standalone;
    PlaybackSignals localPlayback;
    PlaybackSignals& playback;
    unsigned restoreRevision = 0;
    bool shownPlaying = false;
    bool unsent = false;
    bool sessionDirty = false;
    double saveAfter = 0.0, statusUntil = 0.0;
    bool waveDirty = true;
    float meter = 0.0f, reductionMeter = 0.0f;
    int playhead = -1;
    int page = 0;
    int selectedStep = 0;
    std::size_t selectedTrackIndex = 0;
    Parameter laneId = Parameter::sweep;
    bool recording = false;
    std::optional<KnobGesture> knobGesture;
    int ratchetStep = 0;
    bool instabilityPage = false;
    bool mixerView = false;
    bool paintValue = false;
    juce::Point<int> previousPaint;
    juce::String audioError;

    std::array<TrackStrip, trackCount> strips;
    std::array<juce::TextButton, maxSteps / stepsPerBar> barButtons;
    std::array<Knob, 9> knobs;
    std::array<MixerStrip, trackCount> mixerStrips;
    juce::TextButton playButton { text("▶  Play") }, stopButton { text("■  Stop") };
    juce::TextButton newButton { "New" }, importButton { "Import" }, exportButton { "Export" }, audioButton { "Audio" };
    juce::TextButton exportAudioButton { "Export WAV" };
    juce::TextButton followButton { "Follow" }, hitButton { text("▶  Audition") };
    juce::TextButton recordButton { text("●  Record") }, clearButton { "Clear step" };
    juce::TextButton soundPageButton { "Sound" }, instabilityPageButton { "Instability" };
    juce::TextButton patternViewButton { "Pattern" }, mixerViewButton { "Mixer" };
    juce::TextButton masterCompButton { "Master Comp" }, pitchSnapButton { "Snap" }, pingPongButton { "Ping-pong" };
    juce::TextButton bypassEffectsButton { "Bypass Effects" };
    juce::Slider tempo, swing, volume, lockEditor, tapeDrive, tapeMix, tapeHiss, reverbReturn, reverbDecay, reverbBrightness, stereoWidth,
        delayReturn, delayTime, delayFeedback, delayTone, delayWow;
    juce::ComboBox length, loopStart, parameter, module, delayDivision;
    juce::Label patternName, statusLabel;
    Lane lane { *this };
    juce::TooltipWindow tooltips { this, 550 };
    juce::Rectangle<int> headerArea, transportArea, gridArea, voiceArea, automationArea, footerArea;
    juce::Rectangle<int> effectsArea, plateTitleArea, reductionArea, reverbReturnArea, reverbDecayArea, reverbBrightnessArea,
        stereoWidthArea, delayTitleArea, delayReturnArea, delayTimeArea, delayFeedbackArea, delayToneArea, delayWowArea;
    juce::Rectangle<int> meterArea, tempoArea, swingArea, volumeArea, tapeDriveArea, tapeMixArea, tapeHissArea, gridColumns, scopeArea;
    std::array<float, 260> waveMin {}, waveMax {};
    std::unique_ptr<juce::FileChooser> chooser;
    std::future<juce::Result> audioExportTask;
    juce::String audioExportName;
    juce::Component::SafePointer<juce::DialogWindow> audioDialog;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Studio)
};

} // namespace pulseform
