#include "app/Studio.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace pulseform {
namespace {

using juce::Colour;
using juce::Graphics;
using juce::Justification;
using juce::Rectangle;
using juce::String;

const Colour background { 0xff14131b };
const Colour panel { 0xff1d1b25 };
const Colour surface { 0xff252230 };
const Colour border { 0xff373342 };
const Colour ink { 0xfff4f0f8 };
const Colour soft { 0xffbdb4c9 };
const Colour dim { 0xff9c93a9 };
const Colour accent { 0xffff806c };
const Colour lilac { 0xffc2a8fc };
const Colour darkInk { 0xff241720 };
constexpr float tau = 2.0f * std::numbers::pi_v<float>;

juce::Font font(float size, bool bold = false)
{
    return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
}

void drawText(Graphics& g, const String& value, Rectangle<int> area, float size,
              Colour colour = ink, bool bold = false, Justification alignment = Justification::centredLeft)
{
    g.setFont(font(size, bold));
    g.setColour(colour);
    g.drawFittedText(value, area, alignment, 1);
}

void caption(Graphics& g, const String& value, Rectangle<int> area)
{
    drawText(g, value, area, 11.5f, dim, true);
}

void rounded(Graphics& g, Rectangle<float> area, Colour fill, Colour line, float radius = 9.0f)
{
    g.setColour(fill);
    g.fillRoundedRectangle(area, radius);
    g.setColour(line);
    g.drawRoundedRectangle(area.reduced(0.5f), radius, 1.0f);
}

void logo(Graphics& g, Rectangle<int> area)
{
    rounded(g, area.toFloat(), accent.withAlpha(0.14f), accent.withAlpha(0.34f), 10.0f);
    constexpr std::array heights { 8, 15, 23, 13, 7 };
    const auto mid = area.getCentreY();
    auto x = area.getX() + 8;
    g.setColour(accent);
    for (const auto height : heights) {
        g.fillRoundedRectangle(static_cast<float>(x), static_cast<float>(mid) - static_cast<float>(height) * 0.5f,
                               2.4f, static_cast<float>(height), 1.2f);
        x += 4;
    }
}

void trackColour(juce::Button& button, Colour colour)
{
    button.setColour(juce::TextButton::buttonOnColourId, colour);
}

String formatted(const ParameterSpec& param, int value)
{
    return String(value) + (param.unit.empty() ? String() : " " + text(param.unit));
}

Rectangle<int> column(Rectangle<int> area, int i, int columns)
{
    const auto width = area.getWidth();
    return area.withLeft(area.getX() + width * i / columns)
               .withRight(area.getX() + width * (i + 1) / columns);
}

juce::File appData()
{
    const auto overridePath = juce::SystemStats::getEnvironmentVariable("PULSEFORM_DATA_DIR", {});
    if (juce::File::isAbsolutePath(overridePath))
        return juce::File(overridePath);
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Pulseform");
}

void configureLabel(juce::Label& label, float size, Colour colour, bool bold = false)
{
    label.setColour(juce::Label::textColourId, colour);
    label.setFont(font(size, bold));
    label.setBorderSize(juce::BorderSize<int>());
}

} // namespace

Studio::Theme::Theme()
{
    setColour(juce::TextButton::buttonColourId, surface);
    setColour(juce::TextButton::buttonOnColourId, lilac);
    setColour(juce::TextButton::textColourOffId, ink);
    setColour(juce::TextButton::textColourOnId, darkInk);
    setColour(juce::ComboBox::backgroundColourId, surface);
    setColour(juce::ComboBox::outlineColourId, border);
    setColour(juce::ComboBox::textColourId, ink);
    setColour(juce::ComboBox::arrowColourId, soft);
    setColour(juce::PopupMenu::backgroundColourId, panel);
    setColour(juce::PopupMenu::textColourId, ink);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, surface.brighter(0.25f));
    setColour(juce::PopupMenu::highlightedTextColourId, ink);
    setColour(juce::Slider::textBoxTextColourId, ink);
    setColour(juce::Slider::textBoxOutlineColourId, border);
    setColour(juce::Slider::textBoxBackgroundColourId, background);
    setColour(juce::Slider::trackColourId, lilac);
    setColour(juce::Label::textColourId, ink);
    setColour(juce::TextEditor::backgroundColourId, background);
    setColour(juce::TextEditor::textColourId, ink);
    setColour(juce::TextEditor::outlineColourId, border);
    setColour(juce::TextEditor::focusedOutlineColourId, lilac);
    setColour(juce::ResizableWindow::backgroundColourId, panel);
}

void Studio::Theme::drawButtonBackground(Graphics& g, juce::Button& button, const Colour& base,
                                         bool hover, bool pressed)
{
    const auto area = button.getLocalBounds().toFloat();
    const auto active = button.getToggleState();
    if (button.getComponentID() == "track") {
        const auto colour = button.findColour(juce::TextButton::buttonOnColourId);
        const auto fill = active ? colour.withAlpha(0.13f) : hover ? surface : panel.withAlpha(0.0f);
        rounded(g, area, fill, active ? colour.withAlpha(0.42f) : border.withAlpha(0.0f), 6.0f);
        g.setColour(colour);
        g.fillEllipse(9.0f, area.getCentreY() - 3.0f, 6.0f, 6.0f);
        if (button.hasKeyboardFocus(false)) {
            g.setColour(soft);
            g.drawRoundedRectangle(area.reduced(1.0f), 6.0f, 1.0f);
        }
        return;
    }

    const auto enabled = button.isEnabled();
    const auto fill = enabled ? base.brighter(pressed ? 0.22f : hover ? 0.11f : 0.0f) : surface.darker(0.16f);
    const auto line = button.hasKeyboardFocus(false) ? lilac : active ? fill.brighter(0.15f) : border;
    rounded(g, area, fill, line, 6.0f);
}

void Studio::Theme::drawButtonText(Graphics& g, juce::TextButton& button, bool, bool)
{
    const auto track = button.getComponentID() == "track";
    const auto active = button.getToggleState();
    auto area = button.getLocalBounds().reduced(track ? 20 : 2, 0);
    if (track) area = area.withRight(button.getWidth() - 2);
    const auto colour = track && active ? button.findColour(juce::TextButton::buttonOnColourId)
        : button.findColour(active ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
    drawText(g, button.getButtonText(), area, track ? 13.0f : 12.5f,
             colour.withAlpha(button.isEnabled() ? 1.0f : 0.38f), active || track,
             track ? Justification::centredLeft : Justification::centred);
}

void Studio::Theme::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float proportion,
                                     float start, float end, juce::Slider& slider)
{
    const auto area = Rectangle<int>(x, y, w, h).toFloat().reduced(5.0f);
    const auto centre = area.getCentre();
    const auto radius = std::max(3.0f, std::min(area.getWidth(), area.getHeight()) / 2.0f - 2.0f);
    const auto colour = slider.findColour(juce::Slider::rotarySliderFillColourId);
    const auto angle = start + (end - start) * proportion;
    juce::Path ring;
    ring.addCentredArc(centre.x, centre.y, radius, radius, 0, start, end, true);
    g.setColour(border.brighter(0.20f));
    g.strokePath(ring, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    ring.clear();
    if (angle > start) {
        ring.addCentredArc(centre.x, centre.y, radius, radius, 0, start, angle, true);
        g.setColour(colour);
        g.strokePath(ring, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const auto face = radius * 0.77f;
    const Rectangle<float> dial(centre.x - face, centre.y - face, face * 2.0f, face * 2.0f);
    g.setColour(surface.brighter(slider.isMouseOverOrDragging() ? 0.16f : 0.04f));
    g.fillEllipse(dial);
    g.setColour(slider.hasKeyboardFocus(false) ? lilac : border);
    g.drawEllipse(dial, 1.0f);
    const juce::Point<float> tip(std::sin(angle), -std::cos(angle));
    g.setColour(colour);
    g.drawLine({ centre + tip * (face * 0.35f), centre + tip * (face * 0.77f) }, 2.4f);
}

void Studio::Theme::drawLinearSlider(Graphics& g, int x, int y, int w, int h, float position,
                                     float min, float max, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearHorizontal) {
        LookAndFeel_V4::drawLinearSlider(g, x, y, w, h, position, min, max, style, slider);
        return;
    }
    const auto centerY = static_cast<float>(y) + static_cast<float>(h) * 0.5f;
    const auto left = static_cast<float>(x);
    const auto colour = slider.findColour(juce::Slider::trackColourId);
    g.setColour(border);
    g.fillRoundedRectangle(left, centerY - 2.0f, static_cast<float>(w), 4.0f, 2.0f);
    g.setColour(colour);
    g.fillRoundedRectangle(left, centerY - 2.0f, std::max(0.0f, position - left), 4.0f, 2.0f);
    g.fillEllipse(position - 4.0f, centerY - 4.0f, 8.0f, 8.0f);
    if (slider.hasKeyboardFocus(false))
        g.drawEllipse(position - 7.0f, centerY - 7.0f, 14.0f, 14.0f, 1.0f);
}

void Studio::StepButton::update(State fresh)
{
    if (visual != fresh) {
        visual = fresh;
        repaint();
    }
}

void Studio::StepButton::paintButton(Graphics& g, bool hover, bool down)
{
    const auto area = getLocalBounds().toFloat();
    const auto colour = visual.audible ? visual.colour : visual.colour.withMultipliedSaturation(0.3f).darker(0.52f);
    auto fill = visual.hit ? colour : (visual.quarter ? Colour(0xff322d3e) : Colour(0xff292633));
    if (visual.playing) fill = visual.hit ? fill.brighter(0.20f) : Colour(0xff433954);
    if (hover || down) fill = fill.brighter(down ? 0.28f : 0.15f);
    const auto line = visual.selected || hasKeyboardFocus(false) ? ink
        : visual.playing ? lilac : visual.hit ? colour.brighter(0.15f) : border;
    rounded(g, area, fill, line, 5.0f);

    if (visual.hit) {
        g.setColour(darkInk.withAlpha(0.36f));
        g.fillRoundedRectangle(area.getCentreX() - 4.0f, area.getCentreY() - 1.0f, 8.0f, 2.0f, 1.0f);
    }
    if (visual.locked) {
        g.setColour(visual.hit ? darkInk : visual.colour);
        g.fillEllipse(area.getRight() - 7.0f, area.getY() + 4.0f, 3.5f, 3.5f);
    }
}

void Studio::StepButton::mouseDown(const juce::MouseEvent& event)
{
    if (event.mods.isShiftDown() || event.mods.isPopupMenu()) {
        grabKeyboardFocus();
        if (onSelect) onSelect();
    } else {
        juce::TextButton::mouseDown(event);
    }
}

Studio::Lane::Lane(Studio& owner) : studio(owner)
{
    setTooltip("Drag to draw parameter locks. Right-click or Shift-drag to erase them.");
}

void Studio::Lane::paint(Graphics& g)
{
    const auto bounds = getLocalBounds();
    const auto graph = bounds.withTrimmedBottom(18);
    const auto colour = studio.voiceColour();
    const auto& track = studio.selectedTrack();
    const auto& param = studio.laneParameter();
    const auto normalized = [&param](int value) {
        return static_cast<float>(value - param.minimum) / static_cast<float>(param.maximum - param.minimum);
    };
    const auto first = studio.page * stepsPerBar;
    const auto baseline = static_cast<float>(graph.getBottom() - 4);
    const auto visibleHeight = static_cast<float>(graph.getHeight() - 8);
    const auto baseY = baseline - visibleHeight * normalized(track.base[index(param.id)]);

    for (int i = 0; i < stepsPerBar; ++i) {
        const auto step = first + i;
        const auto cell = column(graph, i, stepsPerBar).reduced(2, 1);
        const auto value = track.locks[static_cast<std::size_t>(step)][index(param.id)];
        const auto selected = step == studio.selectedStep;
        const auto playing = step == studio.playhead;
        rounded(g, cell.toFloat(), playing ? lilac.withAlpha(0.20f) : surface,
                selected ? colour.withAlpha(0.84f) : playing ? lilac : border, 4.0f);

        g.setColour(dim.withAlpha(0.44f));
        g.drawHorizontalLine(juce::roundToInt(baseY), static_cast<float>(cell.getX() + 3), static_cast<float>(cell.getRight() - 3));

        if (value != unlocked) {
            const auto height = std::max(2.0f, visibleHeight * normalized(value));
            g.setColour(colour.withAlpha(track.hits[static_cast<std::size_t>(step)] ? 0.95f : 0.50f));
            g.fillRoundedRectangle(static_cast<float>(cell.getX() + 3), baseline - height,
                static_cast<float>(std::max(2, cell.getWidth() - 6)), height, 2.0f);
        }

        drawText(g, String(step + 1), column(bounds.withTop(graph.getBottom()), i, stepsPerBar),
                 10.5f, selected ? colour : dim, selected, Justification::centred);
    }
}

void Studio::Lane::mouseDown(const juce::MouseEvent& event)
{
    lastColumn = -1;
    erasing = event.mods.isPopupMenu() || event.mods.isShiftDown();
    write(event.position);
}

void Studio::Lane::mouseDrag(const juce::MouseEvent& event) { write(event.position); }

void Studio::Lane::write(juce::Point<float> position)
{
    const auto graphHeight = static_cast<float>(std::max(1, getHeight() - 26));
    const auto i = std::clamp(static_cast<int>(position.x * stepsPerBar / static_cast<float>(getWidth())), 0, stepsPerBar - 1);
    const auto normalized = std::clamp(1.0f - (position.y - 4.0f) / graphHeight, 0.0f, 1.0f);
    const auto& param = studio.laneParameter();
    const auto value = param.minimum + juce::roundToInt(normalized * static_cast<float>(param.maximum - param.minimum));
    const auto first = studio.page * stepsPerBar;
    if (lastColumn >= 0 && std::abs(i - lastColumn) > 1) {
        const auto direction = i > lastColumn ? 1 : -1;
        const auto count = std::abs(i - lastColumn);
        for (int distance = 1; distance < count; ++distance) {
            const auto step = first + lastColumn + direction * distance;
            if (erasing)
                studio.selectedTrack().clearLock(param.id, step);
            else
                studio.selectedTrack().setLock(param, step, lastValue + (value - lastValue) * distance / count);
        }
    }
    lastColumn = i;
    lastValue = value;
    studio.lockValue(first + i, erasing ? std::nullopt : std::optional<int>(value));
}

Studio::Studio()
{
    setLookAndFeel(&theme);
    setOpaque(true);
    setWantsKeyboardFocus(true);

    const auto session = appData().getChildFile("current-pattern.json");
    if (session.existsAsFile() && session.getSize() < 1024 * 1024) {
        PatternDocument restored;
        if (parsePattern(session.loadFileAsString(), restored).wasOk()) document = std::move(restored);
    }

    for (auto* button : { &playButton, &stopButton, &newButton, &importButton, &exportButton, &audioButton,
                          &followButton, &hitButton, &recordButton, &clearButton }) {
        addAndMakeVisible(*button);
        button->setMouseClickGrabsKeyboardFocus(false);
    }
    playButton.setTitle("Play or stop");
    stopButton.setTitle("Stop");
    hitButton.setTitle("Audition selected voice");
    recordButton.setTitle("Record parameter automation");
    playButton.setColour(juce::TextButton::buttonColourId, accent);
    playButton.setColour(juce::TextButton::textColourOffId, darkInk);
    trackColour(playButton, accent.brighter(0.23f));
    trackColour(recordButton, accent);
    exportButton.setColour(juce::TextButton::textColourOffId, lilac);
    playButton.onClick = [this] { setTransport(!wantsPlayback.load()); };
    stopButton.onClick = [this] { setTransport(false); };
    newButton.onClick = [this] { showNewMenu(); };
    importButton.onClick = [this] { openPattern(); };
    exportButton.onClick = [this] { exportPattern(); };
    audioButton.onClick = [this] { openAudioSettings(); };
    hitButton.onClick = [this] { audition(selectedVoice); };
    followButton.setClickingTogglesState(true);
    followButton.setToggleState(true, juce::dontSendNotification);
    followButton.setTooltip("Follow playback across all bars. Selecting a bar pauses follow.");
    followButton.onClick = [this] {
        if (followButton.getToggleState() && playhead >= 0)
            selectBar(playhead / stepsPerBar);
    };
    recordButton.setTooltip("Arm automation recording. Play the pattern and move a voice knob.");
    recordButton.setClickingTogglesState(true);
    recordButton.onClick = [this] {
        recording = recordButton.getToggleState();
        draggedKnob.reset();
        syncVoice();
        syncLane();
    };
    clearButton.onClick = [this] { lockValue(selectedStep, std::nullopt); };

    for (std::size_t voice = 0; voice < voiceCount; ++voice) {
        const auto id = voiceAt(voice);
        auto& strip = strips[voice];
        strip.name.setButtonText(text(spec(id).name));
        strip.name.setComponentID("track");
        strip.name.setTooltip("Edit the " + text(spec(id).name) + " synth.");
        trackColour(strip.name, Colour(0xff000000u | spec(id).colour));
        strip.name.setColour(juce::TextButton::textColourOnId, ink);
        strip.name.onClick = [this, id] { select(id, selectedStep); };
        strip.audition.setTitle("Audition " + text(spec(id).name));
        strip.audition.setTooltip(strip.audition.getTitle());
        strip.audition.onClick = [this, id] {
            select(id, selectedStep);
            audition(id);
        };
        strip.mute.setClickingTogglesState(true);
        strip.solo.setClickingTogglesState(true);
        strip.mute.setTitle("Mute " + text(spec(id).name));
        strip.solo.setTitle("Solo " + text(spec(id).name));
        strip.mute.setTooltip(strip.mute.getTitle());
        strip.solo.setTooltip(strip.solo.getTitle());
        trackColour(strip.mute, accent);
        trackColour(strip.solo, lilac);
        strip.mute.onClick = [this, voice] {
            auto& flag = document.pattern.tracks[voice].mute;
            flag = !flag;
            syncGrid();
            change();
        };
        strip.solo.onClick = [this, voice] {
            auto& flag = document.pattern.tracks[voice].solo;
            flag = !flag;
            syncGrid();
            change();
        };
        for (auto* button : { &strip.audition, &strip.name, &strip.mute, &strip.solo }) {
            addAndMakeVisible(*button);
            button->setMouseClickGrabsKeyboardFocus(false);
        }
        for (int i = 0; i < stepsPerBar; ++i) {
            auto& step = strip.steps[static_cast<std::size_t>(i)];
            addAndMakeVisible(step);
            step.setMouseClickGrabsKeyboardFocus(false);
            step.setClickingTogglesState(true);
            step.setTooltip("Toggle hit. Shift-click or right-click to select the step for automation.");
            step.onSelect = [this, id, i] { select(id, page * stepsPerBar + i); };
            step.onClick = [this, id, i] {
                const auto stepNumber = page * stepsPerBar + i;
                auto& hit = document.pattern.tracks[index(id)].hits[static_cast<std::size_t>(stepNumber)];
                hit = !hit;
                select(id, stepNumber);
                change();
            };
        }
    }

    for (int i = 0; i < static_cast<int>(barButtons.size()); ++i) {
        auto& button = barButtons[static_cast<std::size_t>(i)];
        addAndMakeVisible(button);
        button.setMouseClickGrabsKeyboardFocus(false);
        button.setButtonText("Bar " + String(i + 1));
        button.onClick = [this, i] {
            if (wantsPlayback.load()) followButton.setToggleState(false, juce::dontSendNotification);
            selectBar(i);
        };
    }

    for (auto* dropdown : { &length, &parameter }) addAndMakeVisible(*dropdown);
    length.setTitle("Pattern length");
    for (int bars = 1; bars <= maxSteps / stepsPerBar; ++bars)
        length.addItem(String(bars * stepsPerBar) + " steps", bars);
    length.onChange = [this] {
        if (length.getSelectedId() <= 0) return;
        document.pattern.length = length.getSelectedId() * stepsPerBar;
        selectBar(page);
        change();
    };
    parameter.setTitle("Automation parameter");
    parameter.onChange = [this] {
        if (parameter.getSelectedId() <= 0) return;
        laneId = static_cast<Parameter>(parameter.getSelectedId() - 1);
        syncLane();
    };

    for (auto* slider : { &tempo, &swing, &volume, &lockEditor }) {
        slider->setSliderStyle(juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 25);
        addAndMakeVisible(*slider);
    }
    tempo.setTitle("Tempo in beats per minute");
    swing.setTitle("Swing percentage");
    volume.setTitle("Master volume percentage");
    tempo.setRange(minTempo, maxTempo, 1);
    swing.setRange(0, maxSwing, 1);
    volume.setRange(0, 100, 1);
    swing.setTextValueSuffix("%");
    volume.setTextValueSuffix("%");
    tempo.setDoubleClickReturnValue(true, 124);
    swing.setDoubleClickReturnValue(true, 0);
    volume.setDoubleClickReturnValue(true, 75);
    volume.setColour(juce::Slider::trackColourId, accent);
    lockEditor.setTitle("Selected step value");
    lockEditor.setTextBoxStyle(juce::Slider::TextBoxRight, false, 63, 24);
    tempo.onValueChange = [this] { document.pattern.tempo = juce::roundToInt(tempo.getValue()); change(); };
    swing.onValueChange = [this] { document.pattern.swing = juce::roundToInt(swing.getValue()); change(); };
    volume.onValueChange = [this] { document.pattern.volume = juce::roundToInt(volume.getValue()); change(); };
    lockEditor.onValueChange = [this] { lockValue(selectedStep, juce::roundToInt(lockEditor.getValue())); };

    for (std::size_t knob = 0; knob < knobs.size(); ++knob) {
        auto& control = knobs[knob];
        control.dial.setSliderStyle(juce::Slider::RotaryVerticalDrag);
        control.dial.setRotaryParameters(tau * 0.625f, tau * 1.375f, true);
        control.dial.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        control.dial.setMouseDragSensitivity(145);
        configureLabel(control.caption, 12.5f, soft, true);
        configureLabel(control.reading, 12.5f, ink);
        control.caption.setJustificationType(Justification::centred);
        control.reading.setJustificationType(Justification::centred);
        addAndMakeVisible(control.dial);
        addAndMakeVisible(control.caption);
        addAndMakeVisible(control.reading);
        control.dial.onValueChange = [this, knob] { updateKnob(knob); };
        control.dial.onDragStart = [this, knob] { draggedKnob = knob; };
        control.dial.onDragEnd = [this] {
            draggedKnob.reset();
            if (recording && wantsPlayback.load()) syncVoice();
        };
    }

    configureLabel(patternName, 13.0f, ink, true);
    patternName.setEditable(false, true, false);
    patternName.setTitle("Pattern name");
    patternName.setTooltip("Double-click to rename this pattern.");
    patternName.onTextChange = [this] {
        auto name = patternName.getText().trim().substring(0, 64);
        if (name.isEmpty()) name = "Untitled pattern";
        document.name = name;
        patternName.setText(name, juce::dontSendNotification);
        requestSave();
    };
    configureLabel(statusLabel, 12.0f, soft);
    statusLabel.setTitle("Pattern and audio status");
    addAndMakeVisible(patternName);
    addAndMakeVisible(statusLabel);
    addAndMakeVisible(lane);

    syncSession();
    unsent = !mailbox.submit(document.pattern);
    auto audioState = juce::XmlDocument::parse(appData().getChildFile("audio-device.xml"));
    audioError = devices.initialise(0, 2, audioState.get(), true);
    devices.addAudioCallback(this);
    if (audioError.isNotEmpty()) status(audioError, true);
    startTimerHz(60);
}

Studio::~Studio()
{
    stopTimer();
    if (audioDialog != nullptr) delete audioDialog.getComponent();
    chooser.reset();
    devices.removeAudioCallback(this);
    if (sessionDirty) saveSession();
    if (auto deviceState = devices.createStateXml(); deviceState && appData().createDirectory().wasOk())
        deviceState->writeTo(appData().getChildFile("audio-device.xml"));
    setLookAndFeel(nullptr);
}

void Studio::resized()
{
    auto area = getLocalBounds().reduced(24, 16);
    headerArea = area.removeFromTop(49);
    area.removeFromTop(12);
    transportArea = area.removeFromTop(68);
    area.removeFromTop(14);
    footerArea = area.removeFromBottom(23);
    gridArea = area.removeFromTop(std::clamp(getHeight() * 42 / 100, 304, 435));
    area.removeFromTop(14);
    automationArea = area.removeFromRight(area.getWidth() * 41 / 100);
    area.removeFromRight(14);
    voiceArea = area;

    auto fileTools = headerArea.withSizeKeepingCentre(headerArea.getWidth(), 32);
    audioButton.setBounds(fileTools.removeFromRight(65));
    fileTools.removeFromRight(8);
    exportButton.setBounds(fileTools.removeFromRight(77));
    fileTools.removeFromRight(8);
    importButton.setBounds(fileTools.removeFromRight(67));
    fileTools.removeFromRight(8);
    newButton.setBounds(fileTools.removeFromRight(57));

    auto transport = transportArea.reduced(16, 11);
    auto transportButtons = transport.removeFromLeft(183).withSizeKeepingCentre(183, 37);
    playButton.setBounds(transportButtons.removeFromLeft(106));
    transportButtons.removeFromLeft(8);
    stopButton.setBounds(transportButtons);
    transport.removeFromLeft(23);
    meterArea = transport.removeFromRight(std::clamp(transport.getWidth() / 5, 84, 155));
    transport.removeFromRight(18);
    const auto transportWidth = transport.getWidth() / 3;
    tempoArea = transport.removeFromLeft(transportWidth).withTrimmedRight(12);
    swingArea = transport.removeFromLeft(transportWidth).withTrimmedRight(12);
    volumeArea = transport;
    tempo.setBounds(tempoArea.withTrimmedTop(17));
    swing.setBounds(swingArea.withTrimmedTop(17));
    volume.setBounds(volumeArea.withTrimmedTop(17));

    auto grid = gridArea.reduced(15, 12);
    auto gridTools = grid.removeFromTop(32);
    length.setBounds(gridTools.removeFromRight(102).reduced(0, 1));
    gridTools.removeFromRight(8);
    followButton.setBounds(gridTools.removeFromRight(60).reduced(0, 1));
    gridTools.removeFromRight(9);
    for (auto it = barButtons.rbegin(); it != barButtons.rend(); ++it) {
        it->setBounds(gridTools.removeFromRight(53).reduced(0, 1));
        gridTools.removeFromRight(5);
    }
    patternName.setBounds(gridTools.withTrimmedLeft(191).withTrimmedRight(8));
    grid.removeFromTop(5);
    gridColumns = grid;
    gridColumns.removeFromLeft(198);
    auto rows = grid.withTrimmedTop(23);

    for (std::size_t voice = 0; voice < strips.size(); ++voice) {
        auto& strip = strips[voice];
        const auto y = rows.getY() + rows.getHeight() * static_cast<int>(voice) / static_cast<int>(voiceCount);
        const auto nextY = rows.getY() + rows.getHeight() * static_cast<int>(voice + 1) / static_cast<int>(voiceCount);
        auto row = rows.withTop(y).withBottom(nextY).reduced(0, 2);
        strip.audition.setBounds(row.removeFromLeft(25).reduced(0, 1));
        row.removeFromLeft(5);
        strip.name.setBounds(row.removeFromLeft(100));
        row.removeFromLeft(4);
        strip.mute.setBounds(row.removeFromLeft(25).reduced(0, 1));
        row.removeFromLeft(5);
        strip.solo.setBounds(row.removeFromLeft(25).reduced(0, 1));
        row.removeFromLeft(9);
        for (int i = 0; i < stepsPerBar; ++i) {
            auto cell = column(row, i, stepsPerBar).reduced(2, 0);
            if (i % 4 == 0 && i != 0) cell.removeFromLeft(4);
            strip.steps[static_cast<std::size_t>(i)].setBounds(cell);
        }
    }

    auto voice = voiceArea.reduced(16, 13);
    hitButton.setBounds(voice.removeFromTop(32).removeFromRight(95));
    voice.removeFromTop(25);
    auto controls = voice.removeFromBottom(std::clamp(voice.getHeight() * 57 / 100, 75, 142));
    scopeArea = voice.withTrimmedBottom(9);
    const auto controlsInUse = static_cast<int>(spec(selectedVoice).parameters.size());
    for (int i = 0; i < controlsInUse; ++i) {
        auto bounds = column(controls, i, controlsInUse);
        auto& control = knobs[static_cast<std::size_t>(i)];
        control.caption.setBounds(bounds.removeFromTop(16));
        control.reading.setBounds(bounds.removeFromBottom(17));
        control.dial.setBounds(bounds);
    }

    auto automation = automationArea.reduced(14, 13);
    recordButton.setBounds(automation.removeFromTop(32).removeFromRight(89));
    automation.removeFromTop(5);
    auto selector = automation.removeFromTop(28);
    parameter.setBounds(selector.removeFromLeft(std::min(133, selector.getWidth() * 2 / 5)));
    automation.removeFromTop(7);
    auto laneFooter = automation.removeFromBottom(28);
    clearButton.setBounds(laneFooter.removeFromRight(78));
    laneFooter.removeFromRight(8);
    lockEditor.setBounds(laneFooter.withTrimmedLeft(69));
    lane.setBounds(automation.withTrimmedBottom(5));
    statusLabel.setBounds(footerArea.withTrimmedLeft(2).withTrimmedRight(338));
}

void Studio::paint(Graphics& g)
{
    g.fillAll(background);
    logo(g, { headerArea.getX(), headerArea.getY() + 5, 38, 38 });
    auto brand = headerArea.withTrimmedLeft(49).withWidth(240);
    drawText(g, "Pulseform", brand.removeFromTop(29), 26.0f, ink, true);
    caption(g, "DRUM SYNTHESIZER", brand.removeFromTop(15));

    for (const auto section : { transportArea, gridArea, voiceArea, automationArea })
        rounded(g, section.toFloat(), panel, border, 11.0f);

    caption(g, "TEMPO / BPM", tempoArea.withHeight(16));
    caption(g, "SWING", swingArea.withHeight(16));
    caption(g, "MASTER", volumeArea.withHeight(16));
    caption(g, "OUTPUT", meterArea.withHeight(16));
    auto lights = meterArea.withTrimmedTop(18).withTrimmedBottom(3);
    const auto activeLights = juce::roundToInt(std::sqrt(meter) * 16.0f);
    for (int i = 0; i < 16; ++i) {
        g.setColour(i >= activeLights ? surface.brighter(0.07f) : (i > 12 ? accent : i > 9 ? lilac : Colour(0xff87dbc0)));
        g.fillRoundedRectangle(column(lights, i, 16).reduced(1, 3).toFloat(), 1.8f);
    }

    drawText(g, "Pattern sequencer", { gridArea.getX() + 15, gridArea.getY() + 13, 186, 31 }, 18.0f, ink, true);
    g.setColour(border);
    g.drawVerticalLine(patternName.getX() - 8, static_cast<float>(patternName.getY() + 7),
                       static_cast<float>(patternName.getBottom() - 7));
    caption(g, "VOICE", { gridArea.getX() + 46, gridColumns.getY(), 96, 22 });
    for (int i = 0; i < stepsPerBar; ++i) {
        const auto bounds = column(gridColumns.withHeight(22), i, stepsPerBar);
        const auto step = page * stepsPerBar + i;
        if (step == playhead) {
            g.setColour(lilac);
            g.fillRoundedRectangle(bounds.getCentreX() - 6.0f, static_cast<float>(bounds.getY() + 1), 12.0f, 2.0f, 1.0f);
        }
        drawText(g, String(step + 1).paddedLeft('0', 2), bounds, 11.5f,
                 step == playhead ? lilac : i % 4 == 0 ? ink : dim, i % 4 == 0, Justification::centred);
    }

    const auto& voice = spec(selectedVoice);
    auto title = voiceArea.reduced(16, 13);
    const auto titleRow = title.removeFromTop(29).withTrimmedRight(105);
    drawText(g, text(voice.name), titleRow, 22.0f, voiceColour(), true);
    drawText(g, text(voice.description), title.removeFromTop(22), 12.0f, soft);
    const auto graph = scopeArea.toFloat();
    rounded(g, graph, background, border, 6.0f);
    if (graph.getHeight() > 12.0f) {
        const auto mid = graph.getCentreY();
        const auto inner = graph.reduced(9.0f, 4.0f);
        g.setColour(border);
        for (int divider = 1; divider < 8; ++divider) {
            const auto x = juce::roundToInt(inner.getX() + inner.getWidth() * static_cast<float>(divider) / 8.0f);
            g.drawVerticalLine(x, inner.getY(), inner.getBottom());
        }
        g.drawHorizontalLine(juce::roundToInt(mid), inner.getX(), inner.getRight());
        g.setColour(voiceColour().withAlpha(0.78f));
        const auto spread = inner.getHeight() * 0.49f;
        for (std::size_t i = 0; i < waveMin.size(); ++i) {
            const auto x = inner.getX() + inner.getWidth() * static_cast<float>(i) / static_cast<float>(waveMin.size() - 1);
            g.drawLine(x, mid - waveMax[i] * spread, x, mid - waveMin[i] * spread, 1.25f);
        }
        auto labelArea = scopeArea.reduced(8, 3).removeFromTop(16).removeFromRight(std::min(194, scopeArea.getWidth() / 2));
        drawText(g, text(voice.source), labelArea, 10.5f, soft, false, Justification::centredRight);
    }

    auto automation = automationArea.reduced(14, 13);
    drawText(g, "Automation", automation.removeFromTop(31).withTrimmedRight(96), 18.0f, ink, true);
    const String message = recording
        ? (wantsPlayback.load() ? "Move a voice knob to record" : "Press Play to record")
        : text("Drag to draw · Right-click to erase");
    drawText(g, message, automation.removeFromTop(33).withTrimmedLeft(parameter.getWidth() + 8),
             11.5f, recording ? accent : soft);
    const auto locked = selectedTrack().locks[static_cast<std::size_t>(selectedStep)][index(laneId)] != unlocked;
    drawText(g, "Step " + String(selectedStep + 1), lockEditor.getBounds().withX(lockEditor.getX() - 67).withWidth(64),
             12.0f, locked ? voiceColour() : dim, true);
    drawText(g, text("Space  Play/stop     ·     1–8  Audition voices"), footerArea.withLeft(footerArea.getRight() - 330),
             11.5f, dim, false, Justification::centredRight);
}

const ParameterSpec& Studio::laneParameter() const
{
    for (const auto& param : spec(selectedVoice).parameters)
        if (param.id == laneId) return param;
    return velocitySpec();
}

Colour Studio::voiceColour() const { return Colour(0xff000000u | spec(selectedVoice).colour); }

void Studio::select(Voice voice, int step)
{
    const auto changed = selectedVoice != voice;
    selectedVoice = voice;
    selectedStep = std::clamp(step, 0, document.pattern.length - 1);
    page = selectedStep / stepsPerBar;

    if (changed) {
        const auto options = spec(voice).parameters;
        if (laneId != Parameter::velocity && !std::ranges::any_of(options,
            [this](const ParameterSpec& param) { return param.id == laneId; }))
            laneId = Parameter::decay;
        syncVoice();
        resized();
        waveDirty = true;
    }
    syncGrid();
    syncLane();
    repaint();
}

void Studio::selectBar(int bar)
{
    const auto bounded = std::clamp(bar, 0, document.pattern.length / stepsPerBar - 1);
    select(selectedVoice, bounded * stepsPerBar + selectedStep % stepsPerBar);
}

void Studio::setTransport(bool playing)
{
    if (playing && !deviceReady.load()) {
        status(audioError.isEmpty() ? "Select an output device in Audio." : audioError, true);
        return;
    }
    wantsPlayback.store(playing);
    playButton.setButtonText(playing ? text("■  Playing") : text("▶  Play"));
    playButton.setTooltip(playing ? "Stop playback. Play starts from step 1." : "Play from step 1.");
    playButton.setToggleState(playing, juce::dontSendNotification);
    stopButton.setEnabled(playing);
    if (!playing) {
        draggedKnob.reset();
        playhead = -1;
        syncVoice();
        syncGrid();
    }
    repaint(automationArea);
    lane.repaint();
}

void Studio::syncGrid()
{
    const auto anySolo = std::ranges::any_of(document.pattern.tracks, &Track::solo);
    for (std::size_t i = 0; i < voiceCount; ++i) {
        const auto id = voiceAt(i);
        const auto& track = document.pattern.tracks[i];
        auto& strip = strips[i];
        const auto colour = Colour(0xff000000u | spec(id).colour);
        strip.name.setToggleState(id == selectedVoice, juce::dontSendNotification);
        strip.mute.setToggleState(track.mute, juce::dontSendNotification);
        strip.solo.setToggleState(track.solo, juce::dontSendNotification);
        for (int cell = 0; cell < stepsPerBar; ++cell) {
            const auto step = page * stepsPerBar + cell;
            const auto at = static_cast<std::size_t>(step);
            const auto locked = std::ranges::any_of(track.locks[at], [](int value) { return value != unlocked; });
            auto& button = strip.steps[static_cast<std::size_t>(cell)];
            const auto title = text(spec(id).name) + " step " + String(step + 1);
            if (button.getTitle() != title) {
                button.setTitle(title);
                button.setName(title);
            }
            button.setToggleState(track.hits[at], juce::dontSendNotification);
            button.update({ colour, track.hits[at], locked, step == selectedStep && id == selectedVoice,
                            step == playhead, !track.mute && (!anySolo || track.solo), cell % 4 == 0 });
        }
    }
    for (std::size_t i = 0; i < barButtons.size(); ++i) {
        barButtons[i].setToggleState(static_cast<int>(i) == page, juce::dontSendNotification);
        barButtons[i].setEnabled(static_cast<int>(i) < document.pattern.length / stepsPerBar);
    }
    repaint(gridArea.withHeight(69));
}

void Studio::syncVoice()
{
    parameter.clear(juce::dontSendNotification);
    const auto controls = spec(selectedVoice).parameters;
    for (const auto& control : controls)
        parameter.addItem(text(control.label), static_cast<int>(index(control.id)) + 1);
    parameter.addItem("Velocity", static_cast<int>(index(Parameter::velocity)) + 1);
    parameter.setSelectedId(static_cast<int>(index(laneId)) + 1, juce::dontSendNotification);

    for (std::size_t i = 0; i < knobs.size(); ++i) {
        auto& knob = knobs[i];
        const auto valid = i < controls.size();
        knob.dial.setVisible(valid);
        knob.caption.setVisible(valid);
        knob.reading.setVisible(valid);
        if (!valid) continue;
        const auto& specForKnob = controls[i];
        const auto value = selectedTrack().base[index(specForKnob.id)];
        knob.dial.setTitle(text(specForKnob.label));
        knob.dial.setTooltip(text(specForKnob.help));
        knob.dial.setColour(juce::Slider::rotarySliderFillColourId, voiceColour());
        knob.dial.setRange(specForKnob.minimum, specForKnob.maximum, 1);
        knob.dial.setDoubleClickReturnValue(true, specForKnob.initial);
        knob.dial.setValue(value, juce::dontSendNotification);
        knob.caption.setText(text(specForKnob.label), juce::dontSendNotification);
        knob.reading.setText(formatted(specForKnob, value), juce::dontSendNotification);
    }
}

void Studio::syncLane()
{
    const auto& param = laneParameter();
    const auto& track = selectedTrack();
    const auto value = track.locks[static_cast<std::size_t>(selectedStep)][index(param.id)];
    const auto hasLock = value != unlocked;
    parameter.setSelectedId(static_cast<int>(index(param.id)) + 1, juce::dontSendNotification);
    lockEditor.setRange(param.minimum, param.maximum, 1);
    lockEditor.setTextValueSuffix(param.unit.empty() ? String() : " " + text(param.unit));
    lockEditor.setValue(hasLock ? value : track.base[index(param.id)], juce::dontSendNotification);
    lockEditor.setColour(juce::Slider::trackColourId, hasLock ? voiceColour() : dim);
    lockEditor.setTooltip(text(param.help) + " This value applies to step " + String(selectedStep + 1) + ".");
    clearButton.setEnabled(hasLock);
    lane.repaint();
    repaint(automationArea);
}

void Studio::syncSession()
{
    tempo.setValue(document.pattern.tempo, juce::dontSendNotification);
    swing.setValue(document.pattern.swing, juce::dontSendNotification);
    volume.setValue(document.pattern.volume, juce::dontSendNotification);
    length.setSelectedId(document.pattern.length / stepsPerBar, juce::dontSendNotification);
    patternName.setText(document.name, juce::dontSendNotification);
    stopButton.setEnabled(wantsPlayback.load());
    syncVoice();
    syncGrid();
    syncLane();
}

void Studio::change(bool updateWave)
{
    unsent = !mailbox.submit(document.pattern);
    requestSave();
    waveDirty |= updateWave;
}

void Studio::requestSave()
{
    sessionDirty = true;
    saveAfter = juce::Time::getMillisecondCounterHiRes() + 600.0;
}

void Studio::saveSession()
{
    const auto dir = appData();
    sessionDirty = false;
    if (dir.createDirectory().failed() || !dir.getChildFile("current-pattern.json").replaceWithText(patternJson(document)))
        status("The current session could not be saved.", true);
}

void Studio::buildWaveform()
{
    waveDirty = false;
    Hit preview;
    auto base = selectedTrack().base;
    base[index(Parameter::velocity)] = 100;
    constexpr int sampleRate = 24000;
    preview.start(selectedVoice, base, sampleRate, 1928543);
    const auto lengthMs = base[index(Parameter::decay)] * 1.4 + 2.0 * base[index(Parameter::spread)];
    const auto samples = std::max(static_cast<int>(waveMin.size()), static_cast<int>(std::ceil(lengthMs * sampleRate / 1000.0)));
    float maximum = 0.26f;
    for (std::size_t bin = 0; bin < waveMin.size(); ++bin) {
        const auto start = samples * static_cast<int>(bin) / static_cast<int>(waveMin.size());
        const auto end = samples * static_cast<int>(bin + 1) / static_cast<int>(waveMin.size());
        float low = 0.0f, high = 0.0f;
        for (int sample = start; sample < end; ++sample) {
            const auto value = preview.next();
            low = std::min(low, value);
            high = std::max(high, value);
        }
        waveMin[bin] = low;
        waveMax[bin] = high;
        maximum = std::max({ maximum, high, -low });
    }
    for (std::size_t bin = 0; bin < waveMin.size(); ++bin) {
        waveMin[bin] /= maximum;
        waveMax[bin] /= maximum;
    }
    repaint(scopeArea);
}

void Studio::audition(Voice voice)
{
    if (!deviceReady.load()) {
        status(audioError.isEmpty() ? "Select an output device in Audio." : audioError, true);
        return;
    }
    auditions.fetch_or(1u << index(voice), std::memory_order_relaxed);
}

void Studio::updateKnob(std::size_t i)
{
    const auto controls = spec(selectedVoice).parameters;
    if (i >= controls.size()) return;
    const auto& param = controls[i];
    const auto value = juce::roundToInt(knobs[i].dial.getValue());
    knobs[i].reading.setText(formatted(param, value), juce::dontSendNotification);
    if (recording && wantsPlayback.load() && audioStep.load() >= 0) {
        recordValue(param.id, value);
    } else {
        selectedTrack().base[index(param.id)] = static_cast<std::int16_t>(value);
        if (param.id == laneId) syncLane();
        change(true);
    }
}

void Studio::recordValue(Parameter id, int value)
{
    const auto step = audioStep.load(std::memory_order_relaxed);
    if (step < 0 || step >= document.pattern.length) return;
    laneId = id;
    auto& track = selectedTrack();
    if (track.locks[static_cast<std::size_t>(step)][index(id)] != value) {
        track.setLock(laneParameter(), step, value);
        syncGrid();
        change();
    }
    syncLane();
}

void Studio::lockValue(int step, std::optional<int> value)
{
    selectedStep = step;
    const auto& param = laneParameter();
    if (value.has_value())
        selectedTrack().setLock(param, step, *value);
    else
        selectedTrack().clearLock(param.id, step);
    syncLane();
    syncGrid();
    change();
}

void Studio::load(PatternDocument fresh)
{
    setTransport(false);
    document = std::move(fresh);
    page = 0;
    selectedStep = 0;
    syncSession();
    change(true);
}

void Studio::showNewMenu()
{
    juce::PopupMenu menu;
    menu.addItem(1, "Empty pattern");
    menu.addItem(2, "Load After Hours demo");
    const auto self = juce::Component::SafePointer<Studio>(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(newButton),
        [self](int choice) {
            if (self == nullptr || choice == 0) return;
            const auto options = juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::QuestionIcon)
                .withTitle("Replace the current pattern?")
                .withMessage("Export the current pattern first if you want to keep a copy.")
                .withButton("Replace").withButton("Cancel").withAssociatedComponent(self.getComponent());
            juce::AlertWindow::showAsync(options, [self, choice](int answer) {
                if (self != nullptr && answer == 1)
                    self->load(choice == 1 ? PatternDocument{} : PatternDocument{ "After Hours", Pattern::afterHours() });
            });
        });
}

void Studio::openPattern()
{
    if (chooser) return;
    chooser = std::make_unique<juce::FileChooser>("Import a Pulseform pattern", juce::File{}, "*.json");
    const auto self = juce::Component::SafePointer<Studio>(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [self](const juce::FileChooser& dialog) {
            if (self == nullptr) return;
            const auto file = dialog.getResult();
            self->chooser.reset();
            if (file == juce::File{}) return;
            if (!file.existsAsFile() || file.getSize() >= 1024 * 1024) {
                self->status("Choose a readable Pulseform JSON file under 1 MB.", true);
                return;
            }
            PatternDocument fresh;
            const auto result = parsePattern(file.loadFileAsString(), fresh);
            if (result.failed()) {
                self->status(result.getErrorMessage(), true);
                return;
            }
            self->load(std::move(fresh));
            self->status("Imported " + file.getFileName());
        });
}

void Studio::exportPattern()
{
    if (chooser) return;
    const auto name = juce::File::createLegalFileName(document.name);
    const auto initial = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                             .getChildFile(name.isEmpty() ? "Pulseform.json" : name + ".json");
    chooser = std::make_unique<juce::FileChooser>("Export a Pulseform pattern", initial, "*.json");
    const auto self = juce::Component::SafePointer<Studio>(this);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
                         juce::FileBrowserComponent::warnAboutOverwriting,
        [self](const juce::FileChooser& dialog) {
            if (self == nullptr) return;
            const auto destination = dialog.getResult();
            self->chooser.reset();
            if (destination == juce::File{}) return;
            const auto file = destination.hasFileExtension("json") ? destination : destination.withFileExtension("json");
            if (file != destination && file.exists()) {
                self->status("Select the existing .json file to confirm replacing it.", true);
                return;
            }
            const auto success = file.replaceWithText(patternJson(self->document));
            self->status(success ? "Exported " + file.getFileName() : "The pattern could not be exported.", !success);
        });
}

void Studio::openAudioSettings()
{
    if (audioDialog != nullptr) {
        audioDialog->toFront(true);
        return;
    }
    auto settings = std::make_unique<juce::AudioDeviceSelectorComponent>(devices, 0, 0, 1, 2, false, false, true, false);
    settings->setSize(460, 310);
    juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Audio settings";
    options.dialogBackgroundColour = panel;
    options.componentToCentreAround = this;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.content.setOwned(settings.release());
    audioDialog = options.launchAsync();
}

void Studio::status(String message, bool error)
{
    statusLabel.setColour(juce::Label::textColourId, error ? accent : soft);
    statusLabel.setText(std::move(message), juce::dontSendNotification);
    statusUntil = juce::Time::getMillisecondCounterHiRes() + (error ? 8000.0 : 4200.0);
}

bool Studio::keyPressed(const juce::KeyPress& key)
{
    if (key.getModifiers().isAnyModifierKeyDown()) return false;
    if (key.getKeyCode() == juce::KeyPress::spaceKey) {
        setTransport(!wantsPlayback.load());
        return true;
    }
    const auto digit = key.getTextCharacter();
    if (digit < '1' || digit > '8') return false;
    const auto voice = voiceAt(static_cast<std::size_t>(digit - '1'));
    select(voice, selectedStep);
    audition(voice);
    return true;
}

void Studio::timerCallback()
{
    if (unsent) unsent = !mailbox.submit(document.pattern);
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (sessionDirty && now >= saveAfter) saveSession();
    if (statusUntil > 0.0 && now >= statusUntil) {
        statusUntil = 0.0;
        statusLabel.setText({}, juce::dontSendNotification);
    }
    if (waveDirty) buildWaveform();

    const auto next = wantsPlayback.load() ? audioStep.load(std::memory_order_relaxed) : -1;
    if (next != playhead) {
        playhead = next;
        if (followButton.getToggleState() && next >= 0 && next < document.pattern.length && next / stepsPerBar != page)
            selectBar(next / stepsPerBar);
        if (recording && draggedKnob.has_value() && next >= 0) {
            const auto i = *draggedKnob;
            const auto controls = spec(selectedVoice).parameters;
            if (i < controls.size())
                recordValue(controls[i].id, juce::roundToInt(knobs[i].dial.getValue()));
        }
        syncGrid();
        lane.repaint();
    }

    const auto amplitude = peak.exchange(0.0f, std::memory_order_relaxed);
    const auto newMeter = std::max(amplitude, meter * 0.86f);
    if (std::abs(newMeter - meter) > 0.0003f) {
        meter = newMeter < 0.002f ? 0.0f : newMeter;
        repaint(meterArea);
    }
}

void Studio::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    engine.prepare(device->getCurrentSampleRate());
    deviceReady.store(true);
}

void Studio::audioDeviceStopped()
{
    deviceReady.store(false);
    audioStep.store(-1, std::memory_order_relaxed);
}

void Studio::audioDeviceIOCallbackWithContext(const float* const*, int, float* const* outputs, int channels,
                                             int samples, const juce::AudioIODeviceCallbackContext&)
{
    const juce::ScopedNoDenormals noDenormals;
    if (mailbox.receiveLatest(audioPattern)) engine.setPattern(audioPattern);
    engine.setPlaying(wantsPlayback.load(std::memory_order_relaxed));
    const auto requested = auditions.exchange(0, std::memory_order_relaxed);
    for (std::size_t voice = 0; voice < voiceCount; ++voice)
        if ((requested & (1u << voice)) != 0)
            engine.audition(voiceAt(voice));

    float* primary = nullptr;
    for (int channel = 0; channel < channels && primary == nullptr; ++channel)
        primary = outputs[channel];
    engine.render(primary, samples);
    if (primary != nullptr)
        for (int channel = 0; channel < channels; ++channel)
            if (outputs[channel] != nullptr && outputs[channel] != primary)
                juce::FloatVectorOperations::copy(outputs[channel], primary, samples);

    audioStep.store(engine.currentStep(), std::memory_order_relaxed);
    const auto previous = peak.load(std::memory_order_relaxed);
    peak.store(std::max(previous, engine.peak()), std::memory_order_relaxed);
}

} // namespace pulseform
