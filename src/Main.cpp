#include <juce_gui_basics/juce_gui_basics.h>
#include "app/MainComponent.h"
#include "../tests/Selftest.h"

class ChoomApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "CHOOM MIX DECK"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String& cmd) override
    {
        if (cmd.contains ("--make-demo")) { choom::writeDemoTracks (juce::File (cmd.fromFirstOccurrenceOf ("--make-demo", false, false).trim())); quit(); return; }
        if (cmd.contains ("--selftest"))
        {   // headless engine verification: no window, no audio device
            setApplicationReturnValue (choom::runSelfTests (cmd.contains ("--verbose"), cmd.fromFirstOccurrenceOf ("--selftest", false, false).trim().upToFirstOccurrenceOf (" ", false, false)));
            quit(); return;
        }
        window = std::make_unique<MainWindow> (getApplicationName());
    }
    void shutdown() override { window.reset(); }
    void systemRequestedQuit() override { quit(); }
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
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (ChoomApplication)
