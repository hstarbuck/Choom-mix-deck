#pragma once
#include "../engine/Common.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace choom
{
struct Action
{
    juce::String id, label, group;
    bool realtime = true;                 // run on the MIDI thread (true) or marshal to the message thread (false)
    std::function<void (float)> fn;       // buttons: 1 = press, 0 = release; knobs: 0..1; relative encoders: signed ticks
};

class ActionRegistry
{
public:
    void add (Action a) { actions.push_back (std::move (a)); }
    const Action* find (const juce::String& id) const { for (auto& a : actions) if (a.id == id) return &a; return nullptr; }
    const std::vector<Action>& all() const { return actions; }
private:
    std::vector<Action> actions;
};

enum class MidiMode { Absolute, Button, RelativeTwosComp, RelativeOffset64 };

struct MidiBinding
{
    int type = 1;            // 0 note, 1 CC, 2 pitch-bend
    int channel = 0;         // 0..15
    int number = 0;
    juce::String action;
    MidiMode mode = MidiMode::Absolute;
};

class MidiMapper : private juce::MidiInputCallback
{
public:
    explicit MidiMapper (ActionRegistry& r) : registry (r) {}
    ~MidiMapper() override { closeAll(); }

    juce::StringArray availableDevices() const;
    void openDevices (const juce::StringArray& identifiers);
    void closeAll();
    juce::StringArray openDeviceNames() const;

    void startLearn (const juce::String& actionId, std::function<void()> onLearned);
    void cancelLearn() { const juce::ScopedLock sl (lock); learnAction.clear(); }
    bool isLearning() const { const juce::ScopedLock sl (lock); return learnAction.isNotEmpty(); }
    juce::String learnTarget() const { const juce::ScopedLock sl (lock); return learnAction; }

    std::vector<MidiBinding> getBindings() const { const juce::ScopedLock sl (lock); return bindings; }
    void setBindings (std::vector<MidiBinding> b) { const juce::ScopedLock sl (lock); bindings = std::move (b); }
    void removeBindingsFor (const juce::String& actionId);
    bool saveProfile (const juce::File& f) const;
    bool loadProfile (const juce::File& f);
    juce::String lastMessage() const { const juce::ScopedLock sl (lock); return lastDesc; }
    std::function<void()> onBindingsChanged;
    std::atomic<float> jogTicksPerRev { 1200.0f };

    /** Feed a message directly (used by tests and by the learn UI). */
    void dispatch (const juce::MidiMessage& m);

private:
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override { dispatch (m); }
    ActionRegistry& registry;
    std::vector<std::unique_ptr<juce::MidiInput>> inputs;
    mutable juce::CriticalSection lock;
    std::vector<MidiBinding> bindings;
    juce::String learnAction, lastDesc;
    std::function<void()> learnedCb;
};
}
