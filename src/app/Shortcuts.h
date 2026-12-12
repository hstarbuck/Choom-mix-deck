#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../midi/MidiMapper.h"

namespace choom
{
/** Keyboard map: action id -> key. Editable at run time, persisted as JSON. */
class ShortcutMap
{
public:
    explicit ShortcutMap (ActionRegistry& r) : registry (r) { loadDefaults(); }
    void loadDefaults();
    bool load (const juce::File& f);
    bool save (const juce::File& f) const;
    void set (const juce::String& action, const juce::KeyPress& k);
    void clear (const juce::String& action) { map.erase (action); }
    juce::String describe (const juce::String& action) const { auto it = map.find (action); return it == map.end() ? juce::String() : it->second.getTextDescription(); }
    /** returns true if consumed */
    bool keyPressed (const juce::KeyPress& k);
    /** call from keyStateChanged: fires the "release" for held keys */
    void keyStateChanged();
    const std::map<juce::String, juce::KeyPress>& all() const { return map; }
private:
    ActionRegistry& registry;
    std::map<juce::String, juce::KeyPress> map;
    std::vector<std::pair<juce::KeyPress, juce::String>> held;
};
}
