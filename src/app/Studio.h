#pragma once

#include "app/PatternFile.h"
#include "core/Engine.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <optional>

namespace pulseform {

class Studio final : public juce::Component,
                     private juce::AudioIODeviceCallback,
                     private juce::Timer {
public:
    Studio();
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
            bool hit = false, locked = false, selected = false, playing = false, audible = true, quarter = false;
            bool operator==(const State&) const = default;
        };
        void update(State);
        void paintButton(juce::Graphics&, bool, bool) override;
        void mouseDown(const juce::MouseEvent&) override;

        std::function<void()> onSelect;

    private:
        State visual;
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

    struct Knob {
        juce::Slider dial;
        juce::Label caption;
        juce::Label reading;
    };

    const ParameterSpec& laneParameter() const;
    Track& selectedTrack() { return document.pattern.tracks[index(selectedVoice)]; }
    const Track& selectedTrack() const { return document.pattern.tracks[index(selectedVoice)]; }
    juce::Colour voiceColour() const;
    void select(Voice, int step);
    void selectBar(int bar);
    void setTransport(bool);
    void syncGrid();
    void syncVoice();
    void syncLane();
    void syncSession();
    void change(bool waveformChanged = false);
    void requestSave();
    void saveSession();
    void buildWaveform();
    void audition(Voice);
    void updateKnob(std::size_t);
    void recordValue(Parameter, int);
    void lockValue(int step, std::optional<int> value);
    void load(PatternDocument);
    void showNewMenu();
    void openPattern();
    void exportPattern();
    void openAudioSettings();
    void status(juce::String, bool error = false);
    void timerCallback() override;

    void audioDeviceAboutToStart(juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const*, int, int,
                                          const juce::AudioIODeviceCallbackContext&) override;

    Theme theme;
    PatternDocument document { "After Hours", Pattern::afterHours() };
    juce::AudioDeviceManager devices;
    PatternMailbox mailbox;
    Engine engine;
    Pattern audioPattern;
    std::atomic<bool> wantsPlayback { false };
    std::atomic<unsigned> auditions { 0 };
    std::atomic<int> audioStep { -1 };
    std::atomic<float> peak { 0.0f };
    std::atomic<bool> deviceReady { false };
    bool unsent = false;
    bool sessionDirty = false;
    double saveAfter = 0.0, statusUntil = 0.0;
    bool waveDirty = true;
    float meter = 0.0f;
    int playhead = -1;
    int page = 0;
    int selectedStep = 0;
    Voice selectedVoice = Voice::kick;
    Parameter laneId = Parameter::sweep;
    bool recording = false;
    std::optional<std::size_t> draggedKnob;
    juce::String audioError;

    std::array<TrackStrip, voiceCount> strips;
    std::array<juce::TextButton, maxSteps / stepsPerBar> barButtons;
    std::array<Knob, 6> knobs;
    juce::TextButton playButton { text("▶  Play") }, stopButton { text("■  Stop") };
    juce::TextButton newButton { "New" }, importButton { "Import" }, exportButton { "Export" }, audioButton { "Audio" };
    juce::TextButton followButton { "Follow" }, hitButton { text("▶  Audition") };
    juce::TextButton recordButton { text("●  Record") }, clearButton { "Clear step" };
    juce::Slider tempo, swing, volume, lockEditor;
    juce::ComboBox length, parameter;
    juce::Label patternName, statusLabel;
    Lane lane { *this };
    juce::TooltipWindow tooltips { this, 550 };
    juce::Rectangle<int> headerArea, transportArea, gridArea, voiceArea, automationArea, footerArea;
    juce::Rectangle<int> meterArea, tempoArea, swingArea, volumeArea, gridColumns, scopeArea;
    std::array<float, 260> waveMin {}, waveMax {};
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Component::SafePointer<juce::DialogWindow> audioDialog;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Studio)
};

} // namespace pulseform
