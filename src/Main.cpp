#include <juce_gui_basics/juce_gui_basics.h>
#include "app/MainComponent.h"
#include "ui/LookAndFeel.h"
#include <cmath>
#include <cstdio>
#include "../tests/Selftest.h"

class ChoomApplication : public juce::JUCEApplication, private juce::Timer
{
public:
    const juce::String getApplicationName() override    { return "CHOOM MIX DECK"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String& cmd) override
    {
        if (cmd.contains ("--version"))
        {
            std::puts (getApplicationVersion().toRawUTF8());
            quit();
            return;
        }
        if (cmd.contains ("--make-demo")) { choom::writeDemoTracks (juce::File (cmd.fromFirstOccurrenceOf ("--make-demo", false, false).trim())); quit(); return; }
        if (cmd.contains ("--ui-smoke"))
        {
            uiSmoke = true;
            window = std::make_unique<MainWindow> (getApplicationName());
            startTimer (750);
            return;
        }
        if (cmd.contains ("--selftest"))
        {   // headless engine verification: no window, no audio device
            setApplicationReturnValue (choom::runSelfTests (cmd.contains ("--verbose"), cmd.fromFirstOccurrenceOf ("--selftest", false, false).trim().upToFirstOccurrenceOf (" ", false, false)));
            quit(); return;
        }
        window = std::make_unique<MainWindow> (getApplicationName());
    }
    void shutdown() override { stopTimer(); window.reset(); }
    void systemRequestedQuit() override { quit(); }
    void timerCallback() override
    {
        stopTimer();
        if (! uiSmoke) return;
        auto* content = window != nullptr ? window->getContentComponent() : nullptr;
        if (content == nullptr || content->getWidth() <= 0 || content->getHeight() <= 0)
        {
            std::fprintf (stderr, "[FAIL] UI smoke: MainWindow content component unavailable\\n");
            setApplicationReturnValue (1); quit(); return;
        }
        const auto plain = choom::mkFont (choom::FO (17.5f));
        const auto named = choom::mkFont (choom::FO (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::bold));
        if (std::abs (plain.getHeight() - 17.5f) > 0.1f || (named.getStyleFlags() & juce::Font::bold) == 0)
        {
            std::fprintf (stderr, "[FAIL] UI smoke: font options did not preserve height/style\\n");
            setApplicationReturnValue (1); quit(); return;
        }
        juce::Image image (juce::Image::ARGB, content->getWidth(), content->getHeight(), true);
        juce::Graphics graphics (image);
        content->paintEntireComponent (graphics, true);
        const bool ok = image.isValid();
        std::fprintf (ok ? stdout : stderr, "%s UI smoke: MainWindow + MainComponent constructed; named/unnamed fonts created; component tree painted (%d x %d)\\n",
                      ok ? "[PASS]" : "[FAIL]", content->getWidth(), content->getHeight());
        setApplicationReturnValue (ok ? 0 : 1);
        quit();
    }
    void anotherInstanceStarted (const juce::String&) override {}

    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (juce::String name) : DocumentWindow (name, choom::ui::Col::bg, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            auto* mc = new choom::MainComponent();
            mc->getWindowState = [this] { return getWindowStateAsString(); };
            mc->setWindowState = [this] (const juce::String& s) { restoreWindowStateFromString (s); };
            setContentOwned (mc, true);
            setResizable (true, true); setResizeLimits (1100, 720, 4000, 2400);
            centreWithSize (getWidth(), getHeight()); setVisible (true);
            mc->restoreWindow();
            mc->grabKeyboardFocus();
        }
        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
private:
    bool uiSmoke = false;
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (ChoomApplication)
