#include "MidiMapper.h"

namespace choom
{
juce::StringArray MidiMapper::availableDevices() const
{
    juce::StringArray out; for (auto& d : juce::MidiInput::getAvailableDevices()) out.add (d.identifier + "|" + d.name); return out;
}
void MidiMapper::openDevices (const juce::StringArray& ids)
{
    closeAll();
    for (auto& d : juce::MidiInput::getAvailableDevices())
        if (ids.contains (d.identifier)) if (auto in = juce::MidiInput::openDevice (d.identifier, this)) { in->start(); inputs.push_back (std::move (in)); }
}
void MidiMapper::closeAll() { for (auto& i : inputs) i->stop(); inputs.clear(); }
juce::StringArray MidiMapper::openDeviceNames() const { juce::StringArray n; for (auto& i : inputs) n.add (i->getName()); return n; }

void MidiMapper::startLearn (const juce::String& id, std::function<void()> cb)
{ const juce::ScopedLock sl (lock); learnAction = id; learnedCb = std::move (cb); }

void MidiMapper::removeBindingsFor (const juce::String& id)
{
    const juce::ScopedLock sl (lock);
    bindings.erase (std::remove_if (bindings.begin(), bindings.end(), [&] (auto& b) { return b.action == id; }), bindings.end());
}

void MidiMapper::dispatch (const juce::MidiMessage& m)
{
    int type = -1, number = 0; float value = 0; bool pressed = false;
    if (m.isNoteOn())            { type = 0; number = m.getNoteNumber(); value = m.getVelocity() / 127.0f; pressed = true; }
    else if (m.isNoteOff())      { type = 0; number = m.getNoteNumber(); value = 0; }
    else if (m.isController())   { type = 1; number = m.getControllerNumber(); value = m.getControllerValue() / 127.0f; pressed = value > 0; }
    else if (m.isPitchWheel())   { type = 2; number = 0; value = m.getPitchWheelValue() / 16383.0f; }
    else return;
    const int ch = m.getChannel() - 1;
    const int raw = m.isController() ? m.getControllerValue() : m.isPitchWheel() ? m.getPitchWheelValue() : m.getVelocity();

    std::function<void()> learned;
    const Action* act = nullptr; MidiBinding bnd;
    {
        const juce::ScopedLock sl (lock);
        lastDesc = juce::String (type == 0 ? "Note " : type == 1 ? "CC " : "PitchBend ") + juce::String (number) + "  ch " + juce::String (ch + 1) + "  val " + juce::String (raw);
        if (learnAction.isNotEmpty() && (m.isNoteOn() || m.isController() || m.isPitchWheel()))
        {
            const auto a = registry.find (learnAction);
            MidiBinding b; b.type = type; b.channel = ch; b.number = number; b.action = learnAction;
            // notes are buttons; CCs default to absolute unless the action is a relative/jog action
            const bool rel = learnAction.contains (".jog.");
            b.mode = type == 0 ? MidiMode::Button : (rel ? MidiMode::RelativeTwosComp : MidiMode::Absolute);
            if (type == 1 && a != nullptr && ! rel && learnAction.startsWith ("btn:")) b.mode = MidiMode::Button;
            bindings.erase (std::remove_if (bindings.begin(), bindings.end(), [&] (auto& x) { return x.type == b.type && x.channel == b.channel && x.number == b.number; }), bindings.end());
            bindings.push_back (b);
            learnAction.clear(); learned = learnedCb; learnedCb = nullptr;
        }
        else
            for (auto& b : bindings) if (b.type == type && b.channel == ch && b.number == number) { bnd = b; act = registry.find (b.action); break; }
    }
    if (learned) juce::MessageManager::callAsync ([this, learned] { learned(); if (onBindingsChanged) onBindingsChanged(); });
    if (act == nullptr || ! act->fn) return;

    float v = value;
    switch (bnd.mode)
    {
        case MidiMode::Absolute: break;
        case MidiMode::Button:   v = (type == 0 ? (m.isNoteOn() ? 1.0f : 0.0f) : (pressed ? 1.0f : 0.0f)); break;
        case MidiMode::RelativeTwosComp:   v = (float) (raw < 64 ? raw : raw - 128); break;
        case MidiMode::RelativeOffset64:   v = (float) (raw - 64); break;
    }
    if (act->realtime) act->fn (v);
    else { auto fn = act->fn; juce::MessageManager::callAsync ([fn, v] { fn (v); }); }
}

bool MidiMapper::saveProfile (const juce::File& f) const
{
    juce::Array<juce::var> arr;
    { const juce::ScopedLock sl (lock);
      for (auto& b : bindings)
      { auto* o = new juce::DynamicObject(); o->setProperty ("type", b.type); o->setProperty ("channel", b.channel); o->setProperty ("number", b.number); o->setProperty ("action", b.action); o->setProperty ("mode", (int) b.mode); arr.add (juce::var (o)); } }
    auto* root = new juce::DynamicObject(); root->setProperty ("name", f.getFileNameWithoutExtension()); root->setProperty ("jogTicksPerRev", (double) jogTicksPerRev.load()); root->setProperty ("bindings", arr);
    return f.replaceWithText (juce::JSON::toString (juce::var (root)));
}

bool MidiMapper::loadProfile (const juce::File& f)
{
    auto v = juce::JSON::parse (f);
    if (! v.isObject()) return false;
    std::vector<MidiBinding> nb;
    if (auto* arr = v["bindings"].getArray())
        for (auto& e : *arr) { MidiBinding b; b.type = e["type"]; b.channel = e["channel"]; b.number = e["number"]; b.action = e["action"].toString(); b.mode = (MidiMode) (int) e["mode"]; nb.push_back (b); }
    if (v.hasProperty ("jogTicksPerRev")) jogTicksPerRev.store ((float) (double) v["jogTicksPerRev"]);
    setBindings (std::move (nb));
    return true;
}
}
