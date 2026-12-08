#include "app/Studio.h"

namespace pulseform {

class Application final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "Pulseform"; }
    const juce::String getApplicationVersion() override { return PULSEFORM_VERSION; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String&) override { window = std::make_unique<Window>(); }
    void shutdown() override { window.reset(); }

private:
    class Window final : public juce::DocumentWindow {
    public:
        Window() : DocumentWindow("Pulseform", juce::Colour(0xff14131b), allButtons)
        {
            setUsingNativeTitleBar(true);
            setContentOwned(new Studio, true);
            setResizable(true, false);
            setResizeLimits(1280, 880, 2200, 1500);
            centreWithSize(1560, 960);
            setVisible(true);
        }

        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    std::unique_ptr<Window> window;
};

} // namespace pulseform

START_JUCE_APPLICATION(pulseform::Application)
