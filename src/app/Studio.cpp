#include "app/Studio.h"
#include "app/AudioExport.h"

#include <algorithm>
#include <chrono>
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
const juce::Identifier displayedKnobValue { "displayedKnobValue" };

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

String trackKnobReading(bool pan, int value)
{
    if (pan) {
        if (value == 0) return "Center";
        return String(std::abs(value)) + (value < 0 ? " L" : " R");
    }
    return value == 0 ? String("Off") : String(value) + "%";
}

const ParameterSpec mixerLevel { Parameter::level, "Level", 0, 100, 75, "%", "Sets this track's loudness." };
const std::array<const ParameterSpec*, 4> mixerParameters { &mixerLevel, &panSpec(), &reverbSendSpec(), &delaySendSpec() };
constexpr std::array<std::string_view, 4> mixerLabels { "Level", "Pan", "Plate", "Delay" };
constexpr float meterFloorDb = -48.0f;
constexpr float meterSilence = 0.00398f;

int pitchInput(const String& input, bool fine)
{
    const auto value = input.trim();
    const auto first = juce::CharacterFunctions::toUpperCase(value[0]);
    int note = -1;
    switch (first) {
        case 'C': note = 0; break;
        case 'D': note = 2; break;
        case 'E': note = 4; break;
        case 'F': note = 5; break;
        case 'G': note = 7; break;
        case 'A': note = 9; break;
        case 'B': note = 11; break;
        default: break;
    }
    auto frequency = value.getDoubleValue();
    if (note >= 0) {
        int offset = 1;
        if (value[offset] == '#' || value[offset] == 'b')
            note += value[offset++] == '#' ? 1 : -1;
        const auto octave = std::clamp(value.substring(offset).getIntValue(), -1, 9);
        frequency = midiNoteHz(note + (octave + 1) * 12);
    }
    // Bound typed input before converting it to an integer.
    if (!std::isfinite(frequency)) return 0;
    return juce::roundToInt(std::clamp(frequency, 0.0, fine ? 3276.7 : 32767.0) * (fine ? 10.0 : 1.0));
}

String formatted(const ParameterSpec& param, int value)
{
    if (param.id == Parameter::pan) return trackKnobReading(true, value - 100);
    if (param.id == Parameter::crush) return trackKnobReading(false, value);
    if (param.unit == "0.1 Hz") return String(value * 0.1, 1) + " Hz";
    if (param.id == Parameter::wobbleRate) return String(value * 0.01, 2) + " Hz";
    return String(value) + (param.unit.empty() ? String() : " " + text(param.unit));
}

int dialValue(Parameter parameter, int value)
{
    return parameter == Parameter::pan ? value - 100 : value;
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
    if (button.getComponentID() == "mixerTrack") {
        const auto colour = button.findColour(juce::TextButton::buttonOnColourId);
        const auto fill = active ? colour.withAlpha(0.17f) : hover ? surface.brighter(0.12f) : surface;
        rounded(g, area, fill, button.hasKeyboardFocus(false) ? lilac : border, 4.0f);
        return;
    }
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
    const auto mixerTrack = button.getComponentID() == "mixerTrack";
    const auto active = button.getToggleState();
    auto area = button.getLocalBounds().reduced(track ? 20 : 2, 0);
    if (track) area = area.withRight(button.getWidth() - 2);
    const auto colour = (track || mixerTrack) && active ? button.findColour(juce::TextButton::buttonOnColourId)
        : button.findColour(active ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
    drawText(g, button.getButtonText(), area, track ? 13.0f : mixerTrack ? 11.5f : 12.5f,
             colour.withAlpha(button.isEnabled() ? 1.0f : 0.38f), active || track || mixerTrack,
             track ? Justification::centredLeft : Justification::centred);
}

void Studio::Theme::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float proportion,
                                     float start, float end, juce::Slider& slider)
{
    if (const auto shown = slider.getProperties()[displayedKnobValue]; !shown.isVoid())
        proportion = static_cast<float>(slider.valueToProportionOfLength(static_cast<double>(shown)));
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

void Studio::KnobDial::mouseDown(const juce::MouseEvent& event)
{
    if (!event.mods.isPopupMenu() && usePlaybackValueOnDrag && usePlaybackValueOnDrag()) {
        const auto shown = getProperties()[displayedKnobValue];
        if (!shown.isVoid()) setValue(static_cast<double>(shown), juce::dontSendNotification);
    }
    juce::Slider::mouseDown(event);
}

void Studio::Knob::showValue(const ParameterSpec& spec, int value)
{
    const auto position = std::clamp(dialValue(spec.id, value), static_cast<int>(dial.getMinimum()),
                                     static_cast<int>(dial.getMaximum()));
    if (dial.getProperties().set(displayedKnobValue, position)) dial.repaint();
    reading.setText(formatted(spec, value), juce::dontSendNotification);
}

void Studio::Theme::drawLinearSlider(Graphics& g, int x, int y, int w, int h, float position,
                                     float min, float max, juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style == juce::Slider::LinearVertical) {
        if (const auto shown = slider.getProperties()[displayedKnobValue]; !shown.isVoid())
            position = slider.getPositionOfValue(static_cast<double>(shown));
        const auto centre = static_cast<float>(x) + static_cast<float>(w) * 0.5f;
        const auto top = static_cast<float>(y);
        const auto bottom = top + static_cast<float>(h);
        const auto thumb = std::clamp(position, top, bottom);
        const auto colour = slider.findColour(juce::Slider::trackColourId);
        g.setColour(background);
        g.fillRoundedRectangle(centre - 2.0f, top, 4.0f, static_cast<float>(h), 2.0f);
        g.setColour(border);
        for (int tick = 0; tick <= 4; ++tick)
            g.drawHorizontalLine(y + h * tick / 4, centre - 7.0f, centre - 4.0f);
        g.setColour(colour.withAlpha(0.58f));
        g.fillRoundedRectangle(centre - 1.0f, thumb, 2.0f, bottom - thumb, 1.0f);
        const auto fill = slider.isMouseOverOrDragging() ? surface.brighter(0.28f) : surface.brighter(0.17f);
        rounded(g, { centre - 10.0f, thumb - 6.0f, 20.0f, 12.0f }, fill,
                slider.hasKeyboardFocus(false) ? lilac : border.brighter(0.25f), 2.0f);
        g.setColour(colour);
        g.drawLine(centre - 6.0f, thumb, centre + 6.0f, thumb, 1.5f);
        return;
    }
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
    const auto ratchets = ratcheting ? ratchetPreview : visual.ratchets;
    if (ratcheting || ratchets > 1) {
        const auto divisions = std::min(ratchets, 8);
        g.setColour((visual.hit ? darkInk : visual.colour).withAlpha(0.35f));
        for (int i = 1; i < divisions; ++i) {
            const auto x = area.getX() + area.getWidth() * float(i) / float(divisions);
            g.drawVerticalLine(juce::roundToInt(x), area.getY() + 4, area.getBottom() - 4);
        }
        drawText(g, String(ratchets), getLocalBounds().reduced(3), 12.0f,
                 visual.hit ? darkInk : visual.colour, true, Justification::centred);
    }
    if (visual.locked) {
        g.setColour(visual.hit ? darkInk : visual.colour);
        g.fillEllipse(area.getRight() - 7.0f, area.getY() + 4.0f, 3.5f, 3.5f);
    }
}

void Studio::StepButton::mouseDown(const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu()) {
        grabKeyboardFocus();
        if (onRatchetStart) onRatchetStart();
        ratcheting = true;
        ratchetEdited = false;
        ratchetStart = visual.ratchets;
        ratchetPreview = ratchetStart;
        ratchetAnchor = ratchetOffset = 0;
        repaint();
    } else if (event.mods.isShiftDown()) {
        grabKeyboardFocus();
        if (onSelect) onSelect();
    } else if (event.mods.isLeftButtonDown()) {
        grabKeyboardFocus();
        painting = true;
        if (onPaint) onPaint(event.getEventRelativeTo(getParentComponent()).getPosition(), true, event.mods.isCommandDown());
    }
}

void Studio::StepButton::mouseDrag(const juce::MouseEvent& event)
{
    if (ratcheting) {
        ratchetOffset = event.getDistanceFromDragStartY();
        // Each count gets a 32 px band, with a half-band dead zone at the start.
        const auto delta = juce::roundToInt((ratchetAnchor - ratchetOffset) / 32.0);
        const auto value = delta == 0 ? ratchetStart : std::clamp(std::min(ratchetStart, 8) + delta, 1, 8);
        if (value != ratchetPreview) {
            ratchetPreview = value;
            ratchetEdited = true;
            repaint();
        }
    } else if (painting && onPaint) {
        onPaint(event.getEventRelativeTo(getParentComponent()).getPosition(), false, false);
    }
}

void Studio::StepButton::mouseUp(const juce::MouseEvent&)
{
    painting = false;
    if (!ratcheting) return;
    ratcheting = false;
    if (ratchetEdited && ratchetPreview != visual.ratchets && onRatchetCommit)
        onRatchetCommit(ratchetPreview);
    repaint();
}

bool Studio::StepButton::keyPressed(const juce::KeyPress& key)
{
    if (!ratcheting) return juce::TextButton::keyPressed(key);
    const auto digit = key.getTextCharacter();
    const auto code = key.getKeyCode();
    if (code == juce::KeyPress::escapeKey) {
        ratcheting = false;
        repaint();
    } else if ((digit >= '1' && digit <= '8')
               || (code >= juce::KeyPress::numberPad1 && code <= juce::KeyPress::numberPad8)) {
        ratchetStart = ratchetPreview = digit >= '1' && digit <= '8'
            ? static_cast<int>(digit - '0') : code - juce::KeyPress::numberPad1 + 1;
        ratchetAnchor = ratchetOffset;
        ratchetEdited = true;
        repaint();
    }
    return true;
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
    const bool noteScale = param.id == Parameter::pitch && track.pitchSnap;
    const auto normalized = [&param, noteScale](int value) {
        if (noteScale) {
            const auto bounded = std::clamp(value, param.minimum, param.maximum);
            return std::log(float(bounded) / param.minimum) / std::log(float(param.maximum) / param.minimum);
        }
        return std::clamp(static_cast<float>(value - param.minimum) / static_cast<float>(param.maximum - param.minimum), 0.0f, 1.0f);
    };
    const auto first = studio.page * stepsPerBar;
    const auto baseline = static_cast<float>(graph.getBottom() - 4);
    const auto visibleHeight = static_cast<float>(graph.getHeight() - 8);
    const auto baseY = baseline - visibleHeight * normalized(track.baseValue(param.id));

    for (int i = 0; i < stepsPerBar; ++i) {
        const auto step = first + i;
        const auto cell = column(graph, i, stepsPerBar).reduced(2, 1);
        const auto value = track.lockValue(param.id, step);
        const auto selected = step == studio.selectedStep;
        const auto playing = step == studio.playhead;
        rounded(g, cell.toFloat(), playing ? lilac.withAlpha(0.20f) : surface,
                selected ? colour.withAlpha(0.84f) : playing ? lilac : border, 4.0f);

        g.setColour(dim.withAlpha(0.44f));
        g.drawHorizontalLine(juce::roundToInt(baseY), static_cast<float>(cell.getX() + 3), static_cast<float>(cell.getRight() - 3));

        if (value != unlocked) {
            const auto origin = param.id == Parameter::pan ? baseline - visibleHeight * 0.5f : baseline;
            const auto target = baseline - visibleHeight * normalized(value);
            const auto top = std::min(origin, target);
            const auto height = std::max(2.0f, std::abs(origin - target));
            g.setColour(colour.withAlpha(track.hits[static_cast<std::size_t>(step)] ? 0.95f : 0.50f));
            g.fillRoundedRectangle(static_cast<float>(cell.getX() + 3), top,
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
    const bool noteScale = param.id == Parameter::pitch && studio.selectedTrack().pitchSnap;
    const auto value = noteScale
        ? juce::roundToInt(param.minimum * std::pow(float(param.maximum) / param.minimum, normalized))
        : param.minimum + juce::roundToInt(normalized * static_cast<float>(param.maximum - param.minimum));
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

Studio::Studio(PluginSession* hosted)
    : plugin(hosted), standalone(hosted ? nullptr : std::make_unique<StandaloneAudio>()),
      playback(hosted ? hosted->playback : localPlayback)
{
    setLookAndFeel(&theme);
    setOpaque(true);
    setWantsKeyboardFocus(true);

    if (plugin != nullptr) {
        auto restored = plugin->snapshot();
        document = std::move(restored.document);
        restoreRevision = restored.restoreRevision;
    } else {
        const auto session = appData().getChildFile("current-pattern.json");
        if (session.existsAsFile() && session.getSize() < 1024 * 1024) {
            PatternDocument restored;
            if (parsePattern(session.loadFileAsString(), restored).wasOk()) document = std::move(restored);
        }
    }
    page = document.pattern.loopStartBar;
    selectedStep = document.pattern.loopStartStep();

    for (auto* button : { &playButton, &stopButton, &newButton, &importButton, &exportButton, &audioButton,
                          &followButton, &hitButton, &recordButton, &clearButton, &soundPageButton, &instabilityPageButton,
                          &masterCompButton, &pitchSnapButton, &pingPongButton, &bypassEffectsButton,
                          &patternViewButton, &mixerViewButton }) {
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
    playButton.onClick = [this] { setTransport(!playback.playing.load()); };
    stopButton.onClick = [this] { setTransport(false); };
    newButton.onClick = [this] { showNewMenu(); };
    importButton.onClick = [this] { openPattern(); };
    exportButton.onClick = [this] { exportPattern(); };
    if (plugin != nullptr) {
        audioButton.setButtonText("Host Sync");
        audioButton.setTooltip("Follow the DAW tempo and transport. Turn off to use Pulseform's transport.");
        audioButton.setClickingTogglesState(true);
        trackColour(audioButton, lilac);
        audioButton.onClick = [this] {
            plugin->setSync(audioButton.getToggleState());
            syncTransport();
        };
    } else {
        audioButton.onClick = [this] { openAudioSettings(); };
        addAndMakeVisible(exportAudioButton);
        exportAudioButton.setMouseClickGrabsKeyboardFocus(false);
        exportAudioButton.setTooltip("Render the current loop to a stereo WAV file.");
        exportAudioButton.setColour(juce::TextButton::textColourOffId, lilac);
        exportAudioButton.onClick = [this] { showAudioExportMenu(); };
    }
    hitButton.onClick = [this] { audition(selectedTrackIndex); };
    followButton.setClickingTogglesState(true);
    followButton.setToggleState(true, juce::dontSendNotification);
    followButton.setTooltip("Follow playback across all bars. Selecting a bar pauses follow.");
    followButton.onClick = [this] {
        if (followButton.getToggleState() && playhead >= 0)
            selectBar(playhead / stepsPerBar);
    };
    recordButton.setTooltip("Arm Record, press Play, then drag a Sound or Mixer knob to write step automation.");
    recordButton.setClickingTogglesState(true);
    recordButton.onClick = [this] {
        recording = recordButton.getToggleState();
        knobGesture.reset();
        syncVoice();
        syncLane();
    };
    trackColour(patternViewButton, lilac);
    trackColour(mixerViewButton, lilac);
    patternViewButton.setToggleState(true, juce::dontSendNotification);
    patternViewButton.setTooltip("Show the step sequencer.");
    mixerViewButton.setTooltip("Show level, pan and sends for all ten tracks.");
    patternViewButton.onClick = [this] { setMixerView(false); };
    mixerViewButton.onClick = [this] { setMixerView(true); };
    soundPageButton.onClick = [this] {
        instabilityPage = false; knobGesture.reset(); syncVoice(); resized(); repaint();
    };
    instabilityPageButton.onClick = [this] {
        instabilityPage = true; knobGesture.reset(); syncVoice(); resized(); repaint();
    };
    pitchSnapButton.setTitle("Snap pitch to piano notes");
    pitchSnapButton.setTooltip("Snap Pitch to piano notes. Turn off to edit in Hz.");
    pitchSnapButton.setClickingTogglesState(true);
    trackColour(pitchSnapButton, lilac);
    pitchSnapButton.onClick = [this] {
        selectedTrack().pitchSnap = pitchSnapButton.getToggleState();
        syncVoice();
        syncLane();
        change(true);
    };
    clearButton.onClick = [this] { lockValue(selectedStep, std::nullopt); };

    for (std::size_t id = 0; id < trackCount; ++id) {
        const auto initialVoice = document.pattern.tracks[id].module;
        auto& strip = strips[id];
        strip.name.setButtonText(text(spec(initialVoice).name));
        strip.name.setComponentID("track");
        strip.name.setTooltip("Edit the " + text(spec(initialVoice).name) + " synth.");
        trackColour(strip.name, Colour(0xff000000u | spec(initialVoice).colour));
        strip.name.setColour(juce::TextButton::textColourOnId, ink);
        strip.name.onClick = [this, id] { select(id, selectedStep); };
        strip.audition.setTitle("Audition " + text(spec(initialVoice).name));
        strip.audition.setTooltip(strip.audition.getTitle());
        strip.audition.onClick = [this, id] {
            select(id, selectedStep);
            audition(id);
        };
        strip.mute.setClickingTogglesState(true);
        strip.solo.setClickingTogglesState(true);
        strip.mute.setTitle("Mute " + text(spec(initialVoice).name));
        strip.solo.setTitle("Solo " + text(spec(initialVoice).name));
        strip.mute.setTooltip(strip.mute.getTitle());
        strip.solo.setTooltip(strip.solo.getTitle());
        trackColour(strip.mute, accent);
        trackColour(strip.solo, lilac);
        strip.mute.onClick = [this, id] {
            auto& flag = document.pattern.tracks[id].mute;
            flag = !flag;
            syncGrid();
            change();
        };
        strip.solo.onClick = [this, id] {
            auto& flag = document.pattern.tracks[id].solo;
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
            step.setTooltip("Drag a lit pad to erase or an empty pad to paint. Hold the right button and drag vertically or press 1-8 for ratchets.");
            step.onSelect = [this, id, i] { select(id, page * stepsPerBar + i); };
            step.onRatchetStart = [this, id, i] {
                ratchetStep = page * stepsPerBar + i;
                if (playback.playing.load()) followButton.setToggleState(false, juce::dontSendNotification);
                select(id, ratchetStep);
            };
            step.onRatchetCommit = [this, id](int count) {
                auto& track = document.pattern.tracks[id];
                const auto at = static_cast<std::size_t>(ratchetStep);
                track.ratchets[at] = static_cast<std::uint8_t>(count);
                if (count > 1) track.hits[at] = true;
                syncGrid();
                change();
            };
            step.onPaint = [this](juce::Point<int> position, bool start, bool erase) {
                paintSteps(position, start, erase);
            };
            step.onClick = [this, id, i] {
                const auto stepNumber = page * stepsPerBar + i;
                auto& hit = document.pattern.tracks[id].hits[static_cast<std::size_t>(stepNumber)];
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
            if (playback.playing.load()) followButton.setToggleState(false, juce::dontSendNotification);
            selectBar(i);
        };
    }

    for (auto* dropdown : { &length, &loopStart, &parameter, &module }) addAndMakeVisible(*dropdown);
    module.setTitle("Drum module for selected track");
    module.setTooltip("Load any module into this track. Resets its sound and automation; keeps steps, mute and solo.");
    for (std::size_t i = 0; i < moduleCount; ++i)
        module.addItem(text(spec(voiceAt(i)).name), static_cast<int>(i) + 1);
    module.onChange = [this] {
        if (module.getSelectedId() <= 0) return;
        const auto next = voiceAt(static_cast<std::size_t>(module.getSelectedId() - 1));
        if (next == selectedModule()) return;
        knobGesture.reset();
        selectedTrack().setModule(next);
        laneId = Parameter::pitch;
        syncVoice(); syncGrid(); syncLane(); resized(); change(true); repaint();
    };
    length.setTitle("Loop length");
    for (int bars = 1; bars <= maxSteps / stepsPerBar; ++bars)
        length.addItem(String(bars * stepsPerBar) + " steps", bars);
    length.onChange = [this] {
        if (length.getSelectedId() <= 0) return;
        document.pattern.setLoop(document.pattern.loopStartBar, length.getSelectedId() * stepsPerBar);
        syncLoopControls();
        syncGrid();
        change();
    };
    loopStart.setTitle("Loop start bar");
    loopStart.setTooltip("Choose the first bar of the loop. Use the bar buttons to browse the grid.");
    for (int bar = 1; bar <= barCount; ++bar)
        loopStart.addItem("Start Bar " + String(bar), bar);
    loopStart.onChange = [this] {
        const auto bar = loopStart.getSelectedId();
        if (bar <= 0) return;
        document.pattern.setLoop(bar - 1, document.pattern.length);
        syncLoopControls();
        selectBar(document.pattern.loopStartBar);
        change();
    };
    parameter.setTitle("Automation parameter");
    parameter.onChange = [this] {
        if (parameter.getSelectedId() <= 0) return;
        laneId = static_cast<Parameter>(parameter.getSelectedId() - 1);
        syncLane();
    };

    for (auto* slider : { &tempo, &swing, &volume, &lockEditor, &tapeDrive, &tapeMix, &tapeHiss, &reverbReturn, &reverbDecay, &reverbBrightness, &stereoWidth, &delayReturn, &delayTime, &delayFeedback, &delayTone, &delayWow }) {
        slider->setSliderStyle(juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 25);
        addAndMakeVisible(*slider);
    }
    reverbReturn.setTitle("Plate return percentage");
    reverbReturn.setTooltip("Overall level of the shared plate reverb.");
    reverbReturn.setRange(0, 100, 1); reverbReturn.setTextValueSuffix("%");
    reverbDecay.setTitle("Plate decay in milliseconds");
    reverbDecay.setRange(300, 6000, 10); reverbDecay.setTextValueSuffix(" ms");
    reverbDecay.setTextBoxStyle(juce::Slider::TextBoxRight, false, 65, 23);
    reverbBrightness.setTitle("Plate brightness percentage");
    reverbBrightness.setTooltip("High-frequency damping: dark and soft to bright and metallic.");
    reverbBrightness.setRange(0, 100, 1); reverbBrightness.setTextValueSuffix("%");
    stereoWidth.setTitle("Master stereo width");
    stereoWidth.setTooltip("Stereo expander: 0% mono, 100% natural width, up to 400% with additional spread on centered sounds.");
    stereoWidth.setRange(0, 400, 1);
    stereoWidth.setSkewFactorFromMidPoint(150);
    stereoWidth.setTextValueSuffix("%");
    stereoWidth.setDoubleClickReturnValue(true, 100);
    stereoWidth.onValueChange = [this] {
        document.pattern.stereoWidth = juce::roundToInt(stereoWidth.getValue());
        change();
    };
    reverbReturn.setDoubleClickReturnValue(true, 35);
    reverbDecay.setDoubleClickReturnValue(true, 1800);
    reverbBrightness.setDoubleClickReturnValue(true, 60);
    reverbReturn.onValueChange = [this] { document.pattern.reverbReturn = juce::roundToInt(reverbReturn.getValue()); change(); };
    reverbDecay.onValueChange = [this] { document.pattern.reverbDecay = juce::roundToInt(reverbDecay.getValue()); change(); };
    reverbBrightness.onValueChange = [this] { document.pattern.reverbBrightness = juce::roundToInt(reverbBrightness.getValue()); change(); };
    const auto configureDelay = [this](juce::Slider& slider, const String& name, int lo, int hi, int initial,
                                       const String& suffix, int Pattern::* field) {
        slider.setTitle(name);
        slider.setRange(lo, hi, 1);
        slider.setDoubleClickReturnValue(true, initial);
        slider.setTextValueSuffix(suffix);
        slider.onValueChange = [this, &slider, field] {
            document.pattern.*field = juce::roundToInt(slider.getValue());
            change();
        };
    };
    configureDelay(delayReturn, "Delay return", 0, 100, 45, "%", &Pattern::delayReturn);
    configureDelay(delayTime, "Free delay time", 20, 2000, 300, " ms", &Pattern::delayMilliseconds);
    configureDelay(delayFeedback, "Delay feedback", 0, 92, 42, "%", &Pattern::delayFeedback);
    configureDelay(delayTone, "Delay tone", 0, 100, 55, "%", &Pattern::delayTone);
    configureDelay(delayWow, "Delay wow", 0, 100, 14, "%", &Pattern::delayWow);
    delayTime.setTextBoxStyle(juce::Slider::TextBoxRight, false, 65, 23);
    delayTone.setTooltip("Darkens or brightens the repeats.");
    delayWow.setTooltip("Adds slow pitch movement to the repeats.");
    addAndMakeVisible(delayDivision);
    delayDivision.setTitle("Delay time division");
    const std::array divisions { "Free time", "1/16", "1/8 triplet", "1/8", "1/8 dotted", "1/4", "1/2" };
    for (std::size_t i = 0; i < divisions.size(); ++i)
        delayDivision.addItem(divisions[i], static_cast<int>(i) + 1);
    delayDivision.onChange = [this] {
        document.pattern.delayDivision = delayDivision.getSelectedId() - 1;
        syncDelayControls();
        change();
    };
    pingPongButton.setTitle("Delay ping-pong");
    pingPongButton.setClickingTogglesState(true);
    trackColour(pingPongButton, lilac);
    pingPongButton.onClick = [this] { document.pattern.delayPingPong = pingPongButton.getToggleState(); change(); };
    bypassEffectsButton.setTitle("Bypass Effects");
    bypassEffectsButton.setTooltip("Bypass master and send effects. Track Crush, pan and output level stay active.");
    bypassEffectsButton.setClickingTogglesState(true);
    trackColour(bypassEffectsButton, accent);
    bypassEffectsButton.onClick = [this] {
        document.pattern.effectsBypassed = bypassEffectsButton.getToggleState();
        change();
    };
    masterCompButton.setTitle("Master compressor on or off");
    masterCompButton.setTooltip("One-button mastering: clean multiband compression, automatic makeup and peak limiting. Click to compare.");
    masterCompButton.setClickingTogglesState(true);
    trackColour(masterCompButton, lilac);
    masterCompButton.onClick = [this] {
        document.pattern.masterComp = masterCompButton.getToggleState();
        change();
    };
    tapeHiss.setTitle("Master Tape hiss floor in dB");
    tapeHiss.setTooltip("Tape hiss floor: Off to -24 dBFS. Follows Tape Mix and master volume, even when stopped.");
    tapeHiss.setRange(-96, -24, 1);
    tapeHiss.setDoubleClickReturnValue(true, -96);
    tapeHiss.textFromValueFunction = [](double value) { return value <= -96 ? String("Off") : String(juce::roundToInt(value)) + " dB"; };
    tapeHiss.valueFromTextFunction = [](const String& value) { return value.containsIgnoreCase("off") ? -96.0 : value.getDoubleValue(); };
    tapeHiss.onValueChange = [this] { document.pattern.tapeHiss = juce::roundToInt(tapeHiss.getValue()); change(); };
    tapeDrive.setTitle("Master Tape drive in dB");
    tapeDrive.setTooltip("Drive the tape hysteresis model up to +36 dB. Use Tape mix to blend it in.");
    tapeMix.setTitle("Master Tape mix percentage");
    tapeMix.setTooltip("Blend in the tape recording stage. Zero bypasses tape colour; output protection remains active.");
    tapeDrive.setRange(0, 36, 1);
    tapeMix.setRange(0, 100, 1);
    tapeDrive.setTextValueSuffix(" dB");
    tapeMix.setTextValueSuffix("%");
    tapeDrive.setDoubleClickReturnValue(true, 0);
    tapeMix.setDoubleClickReturnValue(true, 0);
    tapeDrive.onValueChange = [this] { document.pattern.tapeDrive = juce::roundToInt(tapeDrive.getValue()); change(); };
    tapeMix.onValueChange = [this] { document.pattern.tapeMix = juce::roundToInt(tapeMix.getValue()); change(); };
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
        control.dial.usePlaybackValueOnDrag = [this] { return !instabilityPage && recordingKnobs(); };
        control.dial.onDragStart = [this, knob] {
            if (const auto* param = instrumentKnob(knob))
                knobGesture = KnobGesture { selectedTrackIndex, param->id, std::nullopt };
        };
        control.dial.onDragEnd = [this] { finishKnobGesture(); };
    }

    for (std::size_t track = 0; track < mixerStrips.size(); ++track) {
        for (std::size_t i = 0; i < mixerParameters.size(); ++i) {
            auto& knob = mixerStrips[track].controls[i];
            const auto& param = *mixerParameters[i];
            const auto level = param.id == Parameter::level;
            knob.dial.setSliderStyle(level ? juce::Slider::LinearVertical : juce::Slider::RotaryVerticalDrag);
            if (level) knob.dial.setSliderSnapsToMousePosition(false);
            knob.dial.setRotaryParameters(tau * 0.625f, tau * 1.375f, true);
            knob.dial.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            knob.dial.setMouseDragSensitivity(145);
            knob.dial.setTooltip(text(param.help));
            knob.dial.setRange(dialValue(param.id, param.minimum), dialValue(param.id, param.maximum), 1);
            configureLabel(knob.caption, 10.0f, dim, true);
            configureLabel(knob.reading, 11.5f, ink);
            knob.caption.setText(text(mixerLabels[i]), juce::dontSendNotification);
            if (level) knob.reading.setJustificationType(Justification::centred);
            addChildComponent(knob.dial);
            addChildComponent(knob.caption);
            addChildComponent(knob.reading);
            knob.dial.onValueChange = [this, track, i] { updateMixerKnob(track, i); };
            knob.dial.usePlaybackValueOnDrag = [this] { return recordingKnobs(); };
            knob.dial.onDragStart = [this, track, id = param.id] {
                knobGesture = KnobGesture { track, id, std::nullopt };
                if (track != selectedTrackIndex) select(track, selectedStep);
            };
            knob.dial.onDragEnd = [this] { finishKnobGesture(); };
        }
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
    if (standalone) {
        unsent = !standalone->mailbox.submit(document.pattern);
        auto audioState = juce::XmlDocument::parse(appData().getChildFile("audio-device.xml"));
        audioError = standalone->devices.initialise(0, 2, audioState.get(), true);
        standalone->devices.addAudioCallback(this);
        if (audioError.isNotEmpty()) status(audioError, true);
    }
    syncTransport();
    startTimerHz(60);
}

Studio::~Studio()
{
    stopTimer();
    if (audioDialog != nullptr) delete audioDialog.getComponent();
    chooser.reset();
    if (standalone) {
        standalone->devices.removeAudioCallback(this);
        if (sessionDirty) saveSession();
        if (auto deviceState = standalone->devices.createStateXml(); deviceState && appData().createDirectory().wasOk())
            deviceState->writeTo(appData().getChildFile("audio-device.xml"));
    }
    setLookAndFeel(nullptr);
}

void Studio::resized()
{
    auto area = getLocalBounds().reduced(24, 16);
    headerArea = area.removeFromTop(49);
    area.removeFromTop(12);
    footerArea = area.removeFromBottom(23);
    effectsArea = area.removeFromRight(278);
    area.removeFromRight(14);
    transportArea = area.removeFromTop(68);
    area.removeFromTop(14);
    gridArea = area.removeFromTop(std::clamp(getHeight() * 46 / 100, 340, 470));
    area.removeFromTop(14);
    automationArea = area.removeFromRight(area.getWidth() * 41 / 100);
    area.removeFromRight(14);
    voiceArea = area;

    auto fileTools = headerArea.withSizeKeepingCentre(headerArea.getWidth(), 32);
    audioButton.setBounds(fileTools.removeFromRight(plugin ? 88 : 65));
    fileTools.removeFromRight(8);
    if (standalone) {
        exportAudioButton.setBounds(fileTools.removeFromRight(98));
        fileTools.removeFromRight(8);
    }
    exportButton.setBounds(fileTools.removeFromRight(77));
    fileTools.removeFromRight(8);
    importButton.setBounds(fileTools.removeFromRight(67));
    fileTools.removeFromRight(8);
    newButton.setBounds(fileTools.removeFromRight(57));

    auto fx = effectsArea.reduced(14, 12);
    bypassEffectsButton.setBounds(fx.removeFromBottom(32));
    fx.removeFromBottom(8);
    const auto fxRowHeight = fx.getHeight() < 710 ? 32 : 36;
    fx.removeFromTop(28);
    meterArea = fx.removeFromTop(45);
    const auto placeFx = [&fx, fxRowHeight](juce::Slider& slider, juce::Rectangle<int>& labelArea) {
        labelArea = fx.removeFromTop(fxRowHeight);
        slider.setBounds(labelArea.withTrimmedTop(13).withTrimmedBottom(1));
    };
    placeFx(volume, volumeArea);
    fx.removeFromTop(4);
    masterCompButton.setBounds(fx.removeFromTop(29));
    reductionArea = fx.removeFromTop(34);
    placeFx(stereoWidth, stereoWidthArea);
    fx.removeFromTop(10);
    placeFx(tapeDrive, tapeDriveArea);
    placeFx(tapeMix, tapeMixArea);
    placeFx(tapeHiss, tapeHissArea);
    fx.removeFromTop(8);
    plateTitleArea = fx.removeFromTop(24);
    placeFx(reverbReturn, reverbReturnArea);
    placeFx(reverbDecay, reverbDecayArea);
    placeFx(reverbBrightness, reverbBrightnessArea);
    fx.removeFromTop(8);
    delayTitleArea = fx.removeFromTop(24);
    auto delayModeRow = fx.removeFromTop(27);
    pingPongButton.setBounds(delayModeRow.removeFromRight(96));
    delayDivision.setBounds(delayModeRow.withTrimmedRight(6));
    placeFx(delayReturn, delayReturnArea);
    placeFx(delayTime, delayTimeArea);
    placeFx(delayFeedback, delayFeedbackArea);
    placeFx(delayTone, delayToneArea);
    placeFx(delayWow, delayWowArea);

    auto transport = transportArea.reduced(16, 11);
    auto transportButtons = transport.removeFromLeft(183).withSizeKeepingCentre(183, 37);
    playButton.setBounds(transportButtons.removeFromLeft(106));
    transportButtons.removeFromLeft(8);
    stopButton.setBounds(transportButtons);
    transport.removeFromLeft(23);
    const auto transportWidth = transport.getWidth() / 2;
    tempoArea = transport.removeFromLeft(transportWidth).withTrimmedRight(12);
    swingArea = transport;
    tempo.setBounds(tempoArea.withTrimmedTop(17));
    swing.setBounds(swingArea.withTrimmedTop(17));

    auto grid = gridArea.reduced(15, 12);
    auto gridTools = grid.removeFromTop(32);
    length.setBounds(gridTools.removeFromRight(102).reduced(0, 1));
    gridTools.removeFromRight(8);
    loopStart.setBounds(gridTools.removeFromRight(115).reduced(0, 1));
    gridTools.removeFromRight(8);
    followButton.setBounds(gridTools.removeFromRight(60).reduced(0, 1));
    gridTools.removeFromRight(9);
    for (auto it = barButtons.rbegin(); it != barButtons.rend(); ++it) {
        it->setBounds(gridTools.removeFromRight(53).reduced(0, 1));
        gridTools.removeFromRight(5);
    }
    patternViewButton.setBounds(gridTools.removeFromLeft(72));
    gridTools.removeFromLeft(5);
    mixerViewButton.setBounds(gridTools.removeFromLeft(60));
    gridTools.removeFromLeft(9);
    patternName.setVisible(gridTools.getWidth() >= 70);
    patternName.setBounds(gridTools.withTrimmedRight(8));
    grid.removeFromTop(5);
    for (std::size_t track = 0; track < strips.size(); ++track) {
        for (auto& step : strips[track].steps) step.setVisible(!mixerView);
        strips[track].name.setComponentID(mixerView ? "mixerTrack" : "track");
        for (std::size_t i = 0; i < mixerParameters.size(); ++i) {
            auto& knob = mixerStrips[track].controls[i];
            knob.dial.setVisible(mixerView);
            knob.reading.setVisible(mixerView);
            knob.caption.setVisible(mixerView && i != 0);
        }
    }
    if (mixerView) layoutMixer(grid);
    else layoutPattern(grid);

    auto voice = voiceArea.reduced(16, 13);
    auto voiceHeader = voice.removeFromTop(32);
    hitButton.setBounds(voiceHeader.removeFromRight(85));
    voiceHeader.removeFromRight(8);
    module.setBounds(voiceHeader.removeFromLeft(std::clamp(voiceHeader.getWidth() - 180, 69, 150)));
    voiceHeader.removeFromLeft(7);
    soundPageButton.setBounds(voiceHeader.removeFromLeft(65));
    voiceHeader.removeFromLeft(4);
    instabilityPageButton.setBounds(voiceHeader.removeFromLeft(104));
    voice.removeFromTop(25);
    auto controls = voice.removeFromBottom(std::clamp(voice.getHeight() * 57 / 100, 75, 142));
    scopeArea = voice.withTrimmedBottom(9);
    const auto controlsInUse = static_cast<int>(knobParameters().size());
    for (int i = 0; i < controlsInUse; ++i) {
        auto bounds = column(controls, i, controlsInUse);
        auto& control = knobs[static_cast<std::size_t>(i)];
        control.caption.setBounds(bounds.removeFromTop(16));
        control.reading.setBounds(bounds.removeFromBottom(17));
        control.dial.setBounds(bounds);
    }

    auto automation = automationArea.reduced(14, 13);
    auto automationHeader = automation.removeFromTop(32);
    recordButton.setBounds(automationHeader.removeFromRight(89));
    automationHeader.removeFromRight(7);
    pitchSnapButton.setBounds(automationHeader.removeFromRight(58));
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

void Studio::layoutPattern(Rectangle<int> area)
{
    gridColumns = area.withTrimmedLeft(198);
    const auto rows = area.withTrimmedTop(23);
    for (std::size_t track = 0; track < strips.size(); ++track) {
        auto& strip = strips[track];
        const auto i = static_cast<int>(track);
        const auto y = rows.getY() + rows.getHeight() * i / static_cast<int>(trackCount);
        const auto end = rows.getY() + rows.getHeight() * (i + 1) / static_cast<int>(trackCount);
        auto row = rows.withTop(y).withBottom(end).reduced(0, 2);
        strip.audition.setBounds(row.removeFromLeft(25).reduced(0, 1));
        row.removeFromLeft(5);
        strip.name.setBounds(row.removeFromLeft(100));
        row.removeFromLeft(4);
        strip.mute.setBounds(row.removeFromLeft(25).reduced(0, 1));
        row.removeFromLeft(5);
        strip.solo.setBounds(row.removeFromLeft(25).reduced(0, 1));
        row.removeFromLeft(9);
        for (int step = 0; step < stepsPerBar; ++step) {
            auto cell = column(row, step, stepsPerBar).reduced(2, 0);
            if (step % 4 == 0 && step != 0) cell.removeFromLeft(4);
            strip.steps[static_cast<std::size_t>(step)].setBounds(cell);
        }
    }
}

void Studio::layoutMixer(Rectangle<int> area)
{
    const auto channels = area.withTrimmedLeft(22).withTrimmedTop(3);
    for (std::size_t track = 0; track < mixerStrips.size(); ++track) {
        auto& mixer = mixerStrips[track];
        auto& strip = strips[track];
        mixer.area = column(channels, static_cast<int>(track), static_cast<int>(trackCount)).reduced(2, 0);
        auto content = mixer.area.reduced(5, 6);
        strip.name.setBounds(content.removeFromTop(23));
        content.removeFromTop(5);

        auto actions = content.removeFromBottom(21);
        actions = actions.withSizeKeepingCentre(std::min(75, actions.getWidth()), actions.getHeight());
        strip.audition.setBounds(column(actions, 0, 3).reduced(1, 0));
        strip.mute.setBounds(column(actions, 1, 3).reduced(1, 0));
        strip.solo.setBounds(column(actions, 2, 3).reduced(1, 0));
        content.removeFromBottom(3);
        mixer.controls.front().reading.setBounds(content.removeFromBottom(17));

        const auto rowHeight = std::clamp(content.getHeight() / 8, 30, 38);
        for (std::size_t control = 1; control < mixer.controls.size(); ++control) {
            auto row = content.removeFromTop(rowHeight);
            row = row.withSizeKeepingCentre(std::min(78, row.getWidth()), row.getHeight());
            auto& knob = mixer.controls[control];
            knob.dial.setBounds(row.removeFromLeft(31));
            row = row.withSizeKeepingCentre(row.getWidth(), 26);
            knob.caption.setBounds(row.removeFromTop(11));
            knob.reading.setBounds(row);
        }

        auto fader = content.withTrimmedTop(4).withSizeKeepingCentre(48, std::max(0, content.getHeight() - 4));
        mixer.controls.front().dial.setBounds(fader.removeFromLeft(28));
        fader.removeFromLeft(3);
        mixer.meter = fader.withTrimmedTop(9).withTrimmedBottom(9);
    }
}

void Studio::paintMixer(Graphics& g)
{
    const Colour signal { 0xff8ed4a3 };
    const Colour loud { 0xffeab474 };
    const auto firstMeter = mixerStrips.front().meter.reduced(2);
    for (const auto db : { 0, -12, -24, -36, -48 }) {
        const auto y = firstMeter.getY() - juce::roundToInt(firstMeter.getHeight() * static_cast<float>(db) / -meterFloorDb);
        drawText(g, String(db), { gridArea.getX() + 13, y - 6, 20, 12 }, 9.5f, dim, false, Justification::centredRight);
    }

    constexpr std::array bands { 0.0f, 0.75f, 0.9375f, 1.0f };
    const std::array colours { signal, loud, accent };
    for (std::size_t track = 0; track < mixerStrips.size(); ++track) {
        const auto& strip = mixerStrips[track];
        const auto colour = Colour(0xff000000u | spec(document.pattern.tracks[track].module).colour);
        const auto isSelected = track == selectedTrackIndex;
        rounded(g, strip.area.toFloat(), isSelected ? panel.brighter(0.05f) : panel.darker(0.08f),
                isSelected ? colour.withAlpha(0.48f) : border.withAlpha(0.75f), 5.0f);
        g.setColour(colour.withAlpha(isSelected ? 0.95f : 0.57f));
        g.fillRoundedRectangle(strip.area.withHeight(2).reduced(7, 0).toFloat(), 1.0f);
        rounded(g, strip.meter.toFloat(), background, border, 2.0f);

        for (std::size_t channel = 0; channel < strip.levels.size(); ++channel) {
            const auto rail = column(strip.meter.reduced(2), static_cast<int>(channel), 2).reduced(1, 0).toFloat();
            const auto db = juce::Decibels::gainToDecibels(strip.levels[channel], meterFloorDb);
            const auto fill = std::clamp((db - meterFloorDb) / -meterFloorDb, 0.0f, 1.0f);
            for (std::size_t band = 0; band < colours.size(); ++band) {
                const auto bandTop = std::min(fill, bands[band + 1]);
                if (bandTop <= bands[band]) break;
                g.setColour(colours[band]);
                g.fillRect(rail.withY(rail.getBottom() - rail.getHeight() * bandTop)
                               .withHeight(rail.getHeight() * (bandTop - bands[band])));
            }
        }
    }
}

void Studio::paint(Graphics& g)
{
    g.fillAll(background);
    logo(g, { headerArea.getX(), headerArea.getY() + 5, 38, 38 });
    auto brand = headerArea.withTrimmedLeft(49).withWidth(240);
    drawText(g, "Pulseform", brand.removeFromTop(29), 26.0f, ink, true);
    caption(g, "DRUM SYNTHESIZER", brand.removeFromTop(15));

    for (const auto section : { transportArea, gridArea, voiceArea, automationArea, effectsArea })
        rounded(g, section.toFloat(), panel, border, 11.0f);

    drawText(g, "Effects / Output", effectsArea.reduced(14, 12).withHeight(26), 18.0f, ink, true);
    drawText(g, "Plate", plateTitleArea, 15.0f, lilac, true);
    caption(g, "RETURN", reverbReturnArea.withHeight(13));
    caption(g, "DECAY", reverbDecayArea.withHeight(13));
    caption(g, "BRIGHTNESS", reverbBrightnessArea.withHeight(13));
    caption(g, "STEREO WIDTH", stereoWidthArea.withHeight(13));
    drawText(g, "Analog Delay", delayTitleArea, 15.0f, lilac, true);
    caption(g, "RETURN", delayReturnArea.withHeight(13));
    caption(g, "FREE TIME", delayTimeArea.withHeight(13));
    caption(g, "FEEDBACK", delayFeedbackArea.withHeight(13));
    caption(g, "TONE", delayToneArea.withHeight(13));
    caption(g, "WOW", delayWowArea.withHeight(13));
    caption(g, "TEMPO / BPM", tempoArea.withHeight(16));
    caption(g, "SWING", swingArea.withHeight(16));
    caption(g, "MASTER", volumeArea.withHeight(16));
    caption(g, "OUTPUT", meterArea.withHeight(16));
    caption(g, "TAPE DRIVE", tapeDriveArea.withHeight(14));
    caption(g, "TAPE MIX", tapeMixArea.withHeight(14));
    caption(g, "TAPE HISS", tapeHissArea.withHeight(14));

    auto reduction = reductionArea;
    auto reductionHeader = reduction.removeFromTop(18);
    caption(g, "GAIN REDUCTION", reductionHeader);
    drawText(g, String(reductionMeter, 1) + " dB", reductionHeader, 11.5f, lilac, true, Justification::centredRight);
    const auto reductionBar = reduction.removeFromTop(7).toFloat();
    g.setColour(surface);
    g.fillRoundedRectangle(reductionBar, 3.0f);
    const auto reductionWidth = reductionBar.getWidth() * std::min(1.0f, reductionMeter / 18.0f);
    if (reductionWidth > 0) {
        g.setColour(lilac);
        g.fillRoundedRectangle(reductionBar.withWidth(reductionWidth), 3.0f);
    }

    auto lights = meterArea.withTrimmedTop(18).withTrimmedBottom(3);
    const auto activeLights = juce::roundToInt(std::sqrt(meter) * 16.0f);
    for (int i = 0; i < 16; ++i) {
        g.setColour(i >= activeLights ? surface.brighter(0.07f) : (i > 12 ? accent : i > 9 ? lilac : Colour(0xff87dbc0)));
        g.fillRoundedRectangle(column(lights, i, 16).reduced(1, 3).toFloat(), 1.8f);
    }

    if (patternName.isVisible()) {
        g.setColour(border);
        g.drawVerticalLine(patternName.getX() - 5, static_cast<float>(patternName.getY() + 7),
                           static_cast<float>(patternName.getBottom() - 7));
    }
    for (std::size_t i = 0; i < barButtons.size(); ++i) {
        const auto step = static_cast<int>(i) * stepsPerBar;
        if (!document.pattern.containsLoopStep(step)) continue;
        const auto bounds = barButtons[i].getBounds().toFloat().reduced(4, 0);
        g.setColour(step == document.pattern.loopStartStep() ? accent : lilac.withAlpha(0.65f));
        g.fillRoundedRectangle(bounds.getX(), bounds.getBottom() + 1, bounds.getWidth(), 2, 1);
    }
    if (mixerView) {
        paintMixer(g);
    } else {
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
    }

    const auto& voice = spec(selectedModule());
    auto title = voiceArea.reduced(16, 13);
    title.removeFromTop(29);
    drawText(g, instabilityPage ? "Free-running drift: pitch, filter, level and drive" : text(voice.description), title.removeFromTop(22), 12.0f, soft);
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
        ? (playback.playing.load() ? "Drag a Sound or Mixer knob" : "Press Play to record")
        : text("Drag to draw · Right-click to erase");
    drawText(g, message, automation.removeFromTop(33).withTrimmedLeft(parameter.getWidth() + 8),
             11.5f, recording ? accent : soft);
    const auto locked = selectedTrack().locks[static_cast<std::size_t>(selectedStep)][index(laneId)] != unlocked;
    drawText(g, "Step " + String(selectedStep + 1), lockEditor.getBounds().withX(lockEditor.getX() - 67).withWidth(64),
             12.0f, locked ? voiceColour() : dim, true);
    drawText(g, text("Space  Play/stop     ·     1-9, 0  Audition tracks"), footerArea.withLeft(footerArea.getRight() - 330),
             11.5f, dim, false, Justification::centredRight);
}

const ParameterSpec& Studio::laneParameter() const
{
    for (const auto& param : spec(selectedModule()).parameters)
        if (param.id == laneId) return param;
    if (laneId == Parameter::pan) return panSpec();
    if (laneId == Parameter::crush) return crushSpec();
    if (laneId == Parameter::reverbSend) return reverbSendSpec();
    if (laneId == Parameter::delaySend) return delaySendSpec();
    return velocitySpec();
}

const ParameterSpec* Studio::instrumentKnob(std::size_t i) const
{
    const auto controls = knobParameters();
    if (instabilityPage) return i < controls.size() ? &controls[i] : nullptr;
    for (const auto& param : controls) {
        if (param.id == Parameter::level) continue;
        if (i == 0) return &param;
        --i;
    }
    return i == 0 ? &crushSpec() : nullptr;
}

Colour Studio::voiceColour() const { return Colour(0xff000000u | spec(selectedModule()).colour); }

void Studio::select(std::size_t track, int step)
{
    const auto changed = selectedTrackIndex != track;
    selectedTrackIndex = track;
    selectedStep = std::clamp(step, 0, maxSteps - 1);
    page = selectedStep / stepsPerBar;

    if (changed) {
        if (knobGesture && knobGesture->track != selectedTrackIndex) knobGesture.reset();
        const auto options = spec(selectedModule()).parameters;
        if (laneId != Parameter::velocity && laneId != Parameter::pan && laneId != Parameter::crush
            && laneId != Parameter::reverbSend && laneId != Parameter::delaySend && !std::ranges::any_of(options,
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
    const auto bounded = std::clamp(bar, 0, barCount - 1);
    select(selectedTrackIndex, bounded * stepsPerBar + selectedStep % stepsPerBar);
}

void Studio::setTransport(bool playing)
{
    if (playing && !plugin && !playback.ready.load()) {
        status(audioError.isEmpty() ? "Select an output device in Audio." : audioError, true);
        return;
    }
    if (plugin) plugin->setPlaying(playing);
    else playback.playing.store(playing);
    syncTransport();
}

void Studio::syncTransport()
{
    const bool playing = playback.playing.load();
    const bool synced = plugin && plugin->hostSync.load();
    shownPlaying = playing;
    if (plugin) {
        audioButton.setToggleState(synced, juce::dontSendNotification);
        const auto bpm = plugin->hostBpm.load();
        tempo.setEnabled(!synced);
        tempo.setValue(synced && bpm > 0 ? bpm : document.pattern.tempo, juce::dontSendNotification);
    }
    playButton.setButtonText(playing ? text("■  Playing") : text("▶  Play"));
    syncLoopControls();
    if (playing && followButton.getToggleState())
        selectBar(document.pattern.loopStartBar);
    playButton.setToggleState(playing, juce::dontSendNotification);
    stopButton.setEnabled(playing || (synced && plugin->sequencerArmed.load()));
    if (!playing) {
        knobGesture.reset();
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
    for (std::size_t i = 0; i < trackCount; ++i) {
        const auto& track = document.pattern.tracks[i];
        auto& strip = strips[i];
        const auto& moduleSpec = spec(track.module);
        const auto trackName = String(static_cast<int>(i) + 1) + " " + text(moduleSpec.name);
        strip.name.setButtonText(trackName);
        strip.name.setTooltip("Edit track " + String(static_cast<int>(i) + 1) + ": " + text(moduleSpec.name));
        strip.audition.setTitle("Audition track " + String(static_cast<int>(i) + 1));
        strip.mute.setTitle("Mute track " + String(static_cast<int>(i) + 1));
        strip.solo.setTitle("Solo track " + String(static_cast<int>(i) + 1));
        const auto colour = Colour(0xff000000u | moduleSpec.colour);
        trackColour(strip.name, colour);
        strip.name.setToggleState(i == selectedTrackIndex, juce::dontSendNotification);
        strip.mute.setToggleState(track.mute, juce::dontSendNotification);
        strip.solo.setToggleState(track.solo, juce::dontSendNotification);
        if (mixerView) continue;
        for (int cell = 0; cell < stepsPerBar; ++cell) {
            const auto step = page * stepsPerBar + cell;
            const auto at = static_cast<std::size_t>(step);
            const auto locked = std::ranges::any_of(track.locks[at], [](int value) { return value != unlocked; });
            auto& button = strip.steps[static_cast<std::size_t>(cell)];
            const auto title = trackName + " step " + String(step + 1) + (track.ratchets[at] > 1 ? ", ratchet x" + String(int(track.ratchets[at])) : String());
            if (button.getTitle() != title) {
                button.setTitle(title);
                button.setName(title);
            }
            button.setToggleState(track.hits[at], juce::dontSendNotification);
            button.update({ colour, int(track.ratchets[at]), track.hits[at], locked, step == selectedStep && i == selectedTrackIndex,
                            step == playhead, !track.mute && (!anySolo || track.solo), cell % 4 == 0 });
        }
    }
    for (std::size_t i = 0; i < barButtons.size(); ++i) {
        barButtons[i].setToggleState(static_cast<int>(i) == page, juce::dontSendNotification);
        const auto step = static_cast<int>(i) * stepsPerBar;
        const auto description = step == document.pattern.loopStartStep() ? "Loop start."
            : document.pattern.containsLoopStep(step) ? "Inside the loop." : "Outside the loop.";
        barButtons[i].setTooltip("Edit Bar " + String(static_cast<int>(i) + 1) + ". " + description);
    }
    repaint(gridArea.withHeight(69));
}

void Studio::setMixerView(bool enabled)
{
    if (mixerView == enabled) return;
    knobGesture.reset();
    mixerView = enabled;
    patternViewButton.setToggleState(!enabled, juce::dontSendNotification);
    mixerViewButton.setToggleState(enabled, juce::dontSendNotification);
    syncMixer();
    syncKnobPlayback();
    syncGrid();
    resized();
    repaint(gridArea);
}

void Studio::syncMixer()
{
    if (!mixerView) return;
    for (std::size_t track = 0; track < mixerStrips.size(); ++track) {
        const auto& voice = spec(document.pattern.tracks[track].module);
        const auto level = std::ranges::find(voice.parameters, Parameter::level, &ParameterSpec::id);
        const auto trackName = "Track " + String(static_cast<int>(track + 1)) + " " + text(voice.name);
        for (std::size_t i = 0; i < mixerParameters.size(); ++i) {
            auto& dial = mixerStrips[track].controls[i].dial;
            const auto& param = *mixerParameters[i];
            const auto initial = param.id == Parameter::level && level != voice.parameters.end() ? level->initial : param.initial;
            dial.setDoubleClickReturnValue(true, dialValue(param.id, initial));
            dial.setTitle(trackName + " " + text(param.label));
            const auto colour = Colour(0xff000000u | voice.colour);
            dial.setColour(juce::Slider::rotarySliderFillColourId, colour);
            dial.setColour(juce::Slider::trackColourId, colour);
        }
    }
}

void Studio::syncVoice()
{
    syncMixer();
    parameter.clear(juce::dontSendNotification);
    module.setSelectedId(static_cast<int>(index(selectedModule())) + 1, juce::dontSendNotification);
    soundPageButton.setToggleState(!instabilityPage, juce::dontSendNotification);
    instabilityPageButton.setToggleState(instabilityPage, juce::dontSendNotification);
    for (const auto& control : spec(selectedModule()).parameters)
        parameter.addItem(text(control.label), static_cast<int>(index(control.id)) + 1);
    for (const auto* shared : { &velocitySpec(), &panSpec(), &crushSpec(), &reverbSendSpec(), &delaySendSpec() })
        parameter.addItem(text(shared->label), static_cast<int>(index(shared->id)) + 1);
    parameter.setSelectedId(static_cast<int>(index(laneId)) + 1, juce::dontSendNotification);

    for (std::size_t i = 0; i < knobs.size(); ++i) {
        auto& knob = knobs[i];
        const auto* param = instrumentKnob(i);
        knob.dial.setVisible(param != nullptr);
        knob.caption.setVisible(param != nullptr);
        knob.reading.setVisible(param != nullptr);
        if (param == nullptr) continue;
        knob.dial.setColour(juce::Slider::rotarySliderFillColourId, voiceColour());
        knob.dial.setSkewFactor(1.0);
        knob.dial.setTitle(text(param->label));
        knob.dial.setTooltip(text(param->help));
        knob.dial.setRange(dialValue(param->id, param->minimum), dialValue(param->id, param->maximum), 1);
        if (param->id == Parameter::wobbleRate) knob.dial.setSkewFactorFromMidPoint(1000);
        if (param->id == Parameter::pitch && param->maximum >= 4000)
            knob.dial.setSkewFactorFromMidPoint(param->initial);
        knob.dial.setDoubleClickReturnValue(true, dialValue(param->id, param->initial));
        knob.dial.setValue(dialValue(param->id, selectedTrack().baseValue(param->id)), juce::dontSendNotification);
        knob.caption.setText(text(param->label), juce::dontSendNotification);
    }
    syncKnobPlayback();
}

void Studio::syncKnobPlayback()
{
    const auto step = playback.step.load(std::memory_order_relaxed);
    const auto playing = playback.playing.load() && document.pattern.containsLoopStep(step);
    const auto show = [&](Knob& knob, std::size_t trackIndex, const ParameterSpec& param, bool canAnimate) {
        if (knobGesture && knobGesture->track == trackIndex && knobGesture->parameter == param.id) return;
        const auto& track = document.pattern.tracks[trackIndex];
        const auto base = track.baseValue(param.id);
        const auto locked = playing && canAnimate ? track.lockValue(param.id, step) : unlocked;
        knob.dial.setValue(dialValue(param.id, base), juce::dontSendNotification);
        knob.showValue(param, locked == unlocked ? base : locked);
    };
    for (std::size_t i = 0; i < knobs.size(); ++i)
        if (const auto* param = instrumentKnob(i)) show(knobs[i], selectedTrackIndex, *param, !instabilityPage);
    if (mixerView)
        for (std::size_t track = 0; track < mixerStrips.size(); ++track)
            for (std::size_t i = 0; i < mixerParameters.size(); ++i)
                show(mixerStrips[track].controls[i], track, *mixerParameters[i], true);
}

void Studio::syncDelayControls()
{
    const auto& pattern = document.pattern;
    delayDivision.setSelectedId(pattern.delayDivision + 1, juce::dontSendNotification);
    delayTime.setValue(pattern.delayMilliseconds, juce::dontSendNotification);
    delayTime.setEnabled(pattern.delayDivision == 0);
    delayReturn.setValue(pattern.delayReturn, juce::dontSendNotification);
    delayFeedback.setValue(pattern.delayFeedback, juce::dontSendNotification);
    delayTone.setValue(pattern.delayTone, juce::dontSendNotification);
    delayWow.setValue(pattern.delayWow, juce::dontSendNotification);
    pingPongButton.setToggleState(pattern.delayPingPong, juce::dontSendNotification);
}

void Studio::syncLane()
{
    const auto& param = laneParameter();
    const auto& track = selectedTrack();
    const auto value = track.lockValue(param.id, selectedStep);
    const auto hasLock = value != unlocked;
    pitchSnapButton.setVisible(param.id == Parameter::pitch);
    pitchSnapButton.setToggleState(track.pitchSnap, juce::dontSendNotification);
    const auto voice = track.module;
    const bool noteDisplay = param.id == Parameter::pitch && track.pitchSnap;
    parameter.setSelectedId(static_cast<int>(index(param.id)) + 1, juce::dontSendNotification);
    const auto minimum = hasLock ? std::min(param.minimum, value) : param.minimum;
    const auto maximum = hasLock ? std::max(param.maximum, value) : param.maximum;
    lockEditor.setRange(minimum, maximum, 1);
    lockEditor.setSkewFactor(1.0);
    if (param.id == Parameter::wobbleRate) lockEditor.setSkewFactorFromMidPoint(1000);
    lockEditor.setTextValueSuffix({});
    lockEditor.textFromValueFunction = [param, voice, noteDisplay](double value) {
        const auto rounded = juce::roundToInt(value);
        if (noteDisplay)
            return juce::MidiMessage::getMidiNoteName(nearestMidiNote(pitchHz(voice, rounded)), true, true, 4);
        return formatted(param, rounded);
    };
    lockEditor.valueFromTextFunction = [param, voice](const String& value) {
        if (param.id == Parameter::pitch) return double(pitchInput(value, voice == Voice::bass));
        if (param.id == Parameter::pan) {
            const auto position = value.getDoubleValue();
            if (value.containsIgnoreCase("L")) return 100.0 - std::abs(position);
            if (value.containsIgnoreCase("R")) return 100.0 + std::abs(position);
            return 100.0 + position;
        }
        return value.getDoubleValue();
    };
    lockEditor.setValue(hasLock ? value : track.baseValue(param.id), juce::dontSendNotification);
    lockEditor.updateText();
    lockEditor.setColour(juce::Slider::trackColourId, hasLock ? voiceColour() : dim);
    lockEditor.setTooltip(text(param.help) + " This value applies to step " + String(selectedStep + 1) + ".");
    clearButton.setEnabled(hasLock);
    lane.repaint();
    repaint(automationArea);
}

void Studio::syncLoopControls()
{
    const auto& pattern = document.pattern;
    length.setSelectedId(pattern.length / stepsPerBar, juce::dontSendNotification);
    for (int bar = 0; bar < barCount; ++bar)
        loopStart.setItemEnabled(bar + 1, bar <= pattern.lastLoopStartBar());
    loopStart.setSelectedId(pattern.loopStartBar + 1, juce::dontSendNotification);
    playButton.setTooltip(playback.playing.load() ? "Stop playback."
        : "Play from Bar " + String(pattern.loopStartBar + 1) + ".");
}

void Studio::syncSession()
{
    tempo.setValue(document.pattern.tempo, juce::dontSendNotification);
    swing.setValue(document.pattern.swing, juce::dontSendNotification);
    syncDelayControls();
    reverbReturn.setValue(document.pattern.reverbReturn, juce::dontSendNotification);
    reverbDecay.setValue(document.pattern.reverbDecay, juce::dontSendNotification);
    reverbBrightness.setValue(document.pattern.reverbBrightness, juce::dontSendNotification);
    stereoWidth.setValue(document.pattern.stereoWidth, juce::dontSendNotification);
    volume.setValue(document.pattern.volume, juce::dontSendNotification);
    tapeDrive.setValue(document.pattern.tapeDrive, juce::dontSendNotification);
    tapeMix.setValue(document.pattern.tapeMix, juce::dontSendNotification);
    tapeHiss.setValue(document.pattern.tapeHiss, juce::dontSendNotification);
    masterCompButton.setToggleState(document.pattern.masterComp, juce::dontSendNotification);
    bypassEffectsButton.setToggleState(document.pattern.effectsBypassed, juce::dontSendNotification);
    syncLoopControls();
    patternName.setText(document.name, juce::dontSendNotification);
    stopButton.setEnabled(playback.playing.load());
    syncVoice();
    syncGrid();
    syncLane();
}

void Studio::change(bool updateWave)
{
    if (standalone) unsent = !standalone->mailbox.submit(document.pattern);
    requestSave();
    waveDirty |= updateWave;
    syncKnobPlayback();
}

void Studio::requestSave()
{
    if (plugin) {
        plugin->edit(document, restoreRevision);
        return;
    }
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
    preview.start(selectedModule(), base, sampleRate, 1928543, 0, 0, selectedTrack().pitchSnap);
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

void Studio::audition(std::size_t track)
{
    if (!playback.ready.load()) {
        status(audioError.isEmpty() ? "Select an output device in Audio." : audioError, true);
        return;
    }
    playback.auditions.fetch_or(1u << track, std::memory_order_relaxed);
}

void Studio::updateKnob(std::size_t i)
{
    const auto* param = instrumentKnob(i);
    if (param == nullptr) return;
    const auto id = param->id;
    const auto value = juce::roundToInt(knobs[i].dial.getValue()) - dialValue(id, 0);
    knobs[i].showValue(*param, value);
    if (!instabilityPage && recordKnobChange(id, value)) return;

    auto& track = selectedTrack();
    if (id == Parameter::crush) {
        track.crusherOn = value > 0;
        track.crusherAge = value;
        track.crusherBits = Crusher::bitsForAge(value);
        track.crusherRate = Crusher::rateForAge(value);
    } else {
        track.base[index(id)] = static_cast<std::int16_t>(value);
    }
    if (id == laneId) syncLane();
    change(id != Parameter::crush);
}

void Studio::updateMixerKnob(std::size_t trackIndex, std::size_t control)
{
    auto& knob = mixerStrips[trackIndex].controls[control];
    const auto& param = *mixerParameters[control];
    const auto id = param.id;
    const auto value = juce::roundToInt(knob.dial.getValue()) - dialValue(id, 0);
    if (trackIndex != selectedTrackIndex) select(trackIndex, selectedStep);
    knob.showValue(param, value);
    if (recordKnobChange(id, value)) return;

    auto& track = selectedTrack();
    if (id == Parameter::level) track.base[index(id)] = static_cast<std::int16_t>(value);
    else if (id == Parameter::pan) track.pan = dialValue(id, value);
    else if (id == Parameter::reverbSend) track.reverbSend = value;
    else track.delaySend = value;
    if (id == laneId) syncLane();
    change(id == Parameter::level);
}

bool Studio::recordingKnobs() const
{
    return recording && playback.playing.load();
}

bool Studio::recordKnobChange(Parameter id, int value)
{
    if (!recordingKnobs()) return false;
    if (knobGesture && knobGesture->parameter == id) knobGesture->heldValue = value;
    recordValue(id, playback.step.load(std::memory_order_relaxed), value);
    return true;
}

void Studio::recordValue(Parameter id, int step, int value)
{
    if (!document.pattern.containsLoopStep(step)) return;
    laneId = id;
    const auto bar = step / stepsPerBar;
    if (bar == page || followButton.getToggleState()) {
        page = bar;
        selectedStep = step;
    }
    auto& track = selectedTrack();
    const auto& param = laneParameter();
    const auto at = static_cast<std::size_t>(step);
    const auto refreshPitchBase = id == Parameter::pitch && track.pitchLockBases[at] != track.baseValue(id);
    if (track.locks[at][index(id)] != value || refreshPitchBase) {
        track.setLock(param, step, value);
        change();
        status("Recorded " + text(param.label) + " at step " + String(step + 1));
    }
    syncGrid();
    syncLane();
}

void Studio::finishKnobGesture()
{
    knobGesture.reset();
    syncVoice();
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
    knobGesture.reset();
    document = std::move(fresh);
    page = document.pattern.loopStartBar;
    selectedStep = document.pattern.loopStartStep();
    syncSession();
    resized();
    change(true);
}

void Studio::paintSteps(juce::Point<int> position, bool start, bool erase)
{
    if (start) {
        previousPaint = position;
        for (std::size_t track = 0; track < trackCount; ++track)
            for (int cell = 0; cell < stepsPerBar; ++cell)
                if (strips[track].steps[static_cast<std::size_t>(cell)].getBounds().contains(position))
                    paintValue = !erase && !document.pattern.tracks[track].hits[static_cast<std::size_t>(page * stepsPerBar + cell)];
        if (playback.playing.load()) followButton.setToggleState(false, juce::dontSendNotification);
    }
    const juce::Line<float> stroke(previousPaint.toFloat(), position.toFloat());
    bool changed = false;
    auto lastTrack = selectedTrackIndex;
    int lastStep = selectedStep;
    for (std::size_t track = 0; track < trackCount; ++track)
        for (int cell = 0; cell < stepsPerBar; ++cell) {
            const auto box = strips[track].steps[static_cast<std::size_t>(cell)].getBounds().toFloat();
            const auto crosses = box.contains(position.toFloat()) || box.contains(previousPaint.toFloat())
                || stroke.intersects({ box.getTopLeft(), box.getTopRight() })
                || stroke.intersects({ box.getTopRight(), box.getBottomRight() })
                || stroke.intersects({ box.getBottomRight(), box.getBottomLeft() })
                || stroke.intersects({ box.getBottomLeft(), box.getTopLeft() });
            if (!crosses) continue;
            const auto step = page * stepsPerBar + cell;
            auto& hit = document.pattern.tracks[track].hits[static_cast<std::size_t>(step)];
            if (hit != paintValue) { hit = paintValue; changed = true; }
            lastTrack = track; lastStep = step;
        }
    previousPaint = position;
    if (changed || start) select(lastTrack, lastStep);
    if (changed) change();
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

void Studio::showAudioExportMenu()
{
    if (chooser || audioExportTask.valid()) return;
    juce::PopupMenu menu;
    menu.addItem(1, "Loop only");
    menu.addItem(2, "Loop with 8-second tail");
    const auto self = juce::Component::SafePointer<Studio>(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(exportAudioButton),
        [self](int choice) {
            if (self != nullptr && choice != 0) self->chooseAudioExportFile(choice == 2);
        });
}

void Studio::chooseAudioExportFile(bool includeTail)
{
    if (chooser || audioExportTask.valid()) return;
    const auto name = juce::File::createLegalFileName(document.name);
    const auto initial = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                             .getChildFile(name.isEmpty() ? "Pulseform.wav" : name + ".wav");
    chooser = std::make_unique<juce::FileChooser>("Export Pulseform audio", initial, "*.wav");
    const auto self = juce::Component::SafePointer<Studio>(this);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
                         juce::FileBrowserComponent::warnAboutOverwriting,
        [self, pattern = document.pattern, includeTail](const juce::FileChooser& dialog) {
            if (self == nullptr) return;
            const auto destination = dialog.getResult();
            self->chooser.reset();
            if (destination == juce::File{}) return;
            const auto file = destination.hasFileExtension("wav") ? destination : destination.withFileExtension("wav");
            if (file != destination && file.exists()) {
                self->status("Select the existing .wav file to confirm replacing it.", true);
                return;
            }
            try {
                self->audioExportName = file.getFileName();
                self->audioExportTask = std::async(std::launch::async, [pattern, file, includeTail] {
                    return exportAudio(pattern, file, includeTail);
                });
                self->exportAudioButton.setEnabled(false);
                self->status("Rendering " + self->audioExportName);
            } catch (const std::exception&) {
                self->status("Could not start the audio export.", true);
            }
        });
}

void Studio::openAudioSettings()
{
    if (audioDialog != nullptr) {
        audioDialog->toFront(true);
        return;
    }
    auto settings = std::make_unique<juce::AudioDeviceSelectorComponent>(standalone->devices, 0, 0, 1, 2, false, false, true, false);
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
        setTransport(!playback.playing.load());
        return true;
    }
    const auto digit = key.getTextCharacter();
    if (digit < '0' || digit > '9') return false;
    const auto track = digit == '0' ? trackCount - 1 : static_cast<std::size_t>(digit - '1');
    select(track, selectedStep);
    audition(track);
    return true;
}

void Studio::timerCallback()
{
    if (audioExportTask.valid() && audioExportTask.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        exportAudioButton.setEnabled(true);
        try {
            const auto result = audioExportTask.get();
            status(result.wasOk() ? "Exported " + audioExportName : result.getErrorMessage(), result.failed());
        } catch (const std::exception&) {
            status("Could not render the WAV audio.", true);
        }
    }
    if (plugin) {
        if (plugin->restoreRevision.load(std::memory_order_acquire) != restoreRevision) {
            auto restored = plugin->snapshot();
            knobGesture.reset();
            restoreRevision = restored.restoreRevision;
            document = std::move(restored.document);
            page = document.pattern.loopStartBar;
            selectedStep = document.pattern.loopStartStep();
            waveDirty = true;
            syncSession();
            syncTransport();
            resized();
            repaint();
        }
        if (shownPlaying != playback.playing.load()) syncTransport();
        const auto bpm = plugin->hostBpm.load();
        if (plugin->hostSync.load() && bpm > 0) tempo.setValue(bpm, juce::dontSendNotification);
    } else if (unsent) {
        unsent = !standalone->mailbox.submit(document.pattern);
    }
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (sessionDirty && now >= saveAfter) saveSession();
    if (statusUntil > 0.0 && now >= statusUntil) {
        statusUntil = 0.0;
        statusLabel.setText({}, juce::dontSendNotification);
    }
    if (waveDirty) buildWaveform();

    const auto next = playback.playing.load() ? playback.step.load(std::memory_order_relaxed) : -1;
    if (next != playhead) {
        playhead = next;
        if (followButton.getToggleState() && document.pattern.containsLoopStep(next) && next / stepsPerBar != page)
            selectBar(next / stepsPerBar);
        if (recordingKnobs() && knobGesture && knobGesture->heldValue)
            recordValue(knobGesture->parameter, next, *knobGesture->heldValue);
        syncKnobPlayback();
        syncGrid();
        lane.repaint();
    }

    const auto reduction = playback.reduction.exchange(0.0f, std::memory_order_relaxed);
    const auto newReduction = std::max(reduction, reductionMeter * 0.91f);
    if (std::abs(newReduction - reductionMeter) > 0.002f) {
        reductionMeter = newReduction < 0.05f ? 0.0f : newReduction;
        repaint(reductionArea);
    }

    const auto amplitude = playback.peak.exchange(0.0f, std::memory_order_relaxed);
    const auto newMeter = std::max(amplitude, meter * 0.86f);
    if (std::abs(newMeter - meter) > 0.0003f) {
        meter = newMeter < 0.002f ? 0.0f : newMeter;
        repaint(meterArea);
    }
    for (std::size_t track = 0; track < mixerStrips.size(); ++track) {
        auto& strip = mixerStrips[track];
        bool changed = false;
        for (std::size_t channel = 0; channel < strip.levels.size(); ++channel) {
            const auto peak = playback.trackPeaks[track][channel].exchange(0.0f, std::memory_order_relaxed);
            const auto level = std::max(peak, strip.levels[channel] * 0.91f);
            const auto display = level >= meterSilence ? level : 0.0f;
            changed |= std::abs(display - strip.levels[channel]) > 0.0001f;
            strip.levels[channel] = display;
        }
        if (mixerView && changed) repaint(strip.meter);
    }
}

void Studio::audioDeviceAboutToStart(juce::AudioIODevice* device)
{
    standalone->engine.prepare(device->getCurrentSampleRate());
    playback.ready.store(true);
}

void Studio::audioDeviceStopped()
{
    playback.ready.store(false);
    playback.step.store(-1, std::memory_order_relaxed);
}

void Studio::audioDeviceIOCallbackWithContext(const float* const*, int, float* const* outputs, int channels,
                                             int samples, const juce::AudioIODeviceCallbackContext&)
{
    const juce::ScopedNoDenormals noDenormals;
    auto& engine = standalone->engine;
    if (standalone->mailbox.receiveLatest(standalone->audioPattern)) engine.setPattern(standalone->audioPattern);
    engine.setPlaying(playback.playing.load(std::memory_order_relaxed));
    const auto requested = playback.auditions.exchange(0, std::memory_order_relaxed);
    for (std::size_t voice = 0; voice < trackCount; ++voice)
        if ((requested & (1u << voice)) != 0)
            engine.audition(voice);

    if (channels >= 2) {
        engine.renderStereo(outputs[0], outputs[1], samples);
        for (int channel = 2; channel < channels; ++channel)
            if (outputs[channel] != nullptr)
                juce::FloatVectorOperations::clear(outputs[channel], samples);
    } else {
        engine.render(channels == 1 ? outputs[0] : nullptr, samples);
    }

    playback.step.store(engine.currentStep(), std::memory_order_relaxed);
    playback.captureMeters(engine);
}

} // namespace pulseform
