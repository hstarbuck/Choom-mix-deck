#pragma once
#include "Controls.h"
#include "../app/DeckController.h"
#include "../app/Shortcuts.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace choom::ui
{
struct SettingsContext
{
    juce::AudioDeviceManager& devices;
    AudioEngine& engine;
    DeckController* decks[2];
    MidiMapper& midi;
    ActionRegistry& actions;
    ShortcutMap& shortcuts;
    std::function<void()> persist;           // write settings to disk
    juce::File midiProfileDir, shortcutFile;
    std::function<juce::StringArray()> getMidiSelection;
    std::function<void (const juce::StringArray&)> setMidiSelection;
};

class SettingsPanel : public juce::Component
{
public:
    explicit SettingsPanel (SettingsContext ctx);
    void resized() override { tabs.setBounds (getLocalBounds()); }
private:
    std::unique_ptr<SettingsContext> ctxHolder;      // declared first: outlives the tabs that reference it
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
};
}
