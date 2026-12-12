#include "Shortcuts.h"

namespace choom
{
void ShortcutMap::loadDefaults()
{
    map.clear();
    auto k = [] (juce::juce_wchar c) { return juce::KeyPress (c); };
    auto sk = [] (int code, juce::ModifierKeys m = {}) { return juce::KeyPress (code, m, 0); };
    // deck 1 (left hand)
    map["deck1.play"] = k ('q'); map["deck1.cue"] = k ('a'); map["deck1.sync"] = k ('w'); map["deck1.reverse"] = k ('s'); map["deck1.brake"] = k ('e');
    map["deck1.loop.4"] = k ('d'); map["deck1.loop.8"] = k ('f'); map["deck1.loop.toggle"] = k ('g'); map["deck1.loop.halve"] = k ('z'); map["deck1.loop.double"] = k ('x');
    for (int i = 0; i < 8; ++i) map["deck1.hotcue" + juce::String (i + 1)] = k ((juce::juce_wchar) ('1' + i));
    // deck 2 (right hand)
    map["deck2.play"] = k ('p'); map["deck2.cue"] = k (';'); map["deck2.sync"] = k ('['); map["deck2.reverse"] = k (']'); map["deck2.brake"] = k ('\\');
    map["deck2.loop.4"] = k ('j'); map["deck2.loop.8"] = k ('k'); map["deck2.loop.toggle"] = k ('l'); map["deck2.loop.halve"] = k ('n'); map["deck2.loop.double"] = k ('m');
    const char hk[8] = { 'y', 'u', 'i', 'o', 'h', 'b', 'v', 'c' };
    for (int i = 0; i < 8; ++i) map["deck2.hotcue" + juce::String (i + 1)] = k ((juce::juce_wchar) hk[i]);
    // crossfader / fx / global
    map["xf.toA"] = k (','); map["xf.toB"] = k ('.'); map["xf.center"] = k ('/');
    map["xf.nudgeLeft"] = sk (juce::KeyPress::leftKey); map["xf.nudgeRight"] = sk (juce::KeyPress::rightKey);
    map["fx1.toggle"] = k ('t'); map["fx2.toggle"] = k ('r' + 0 ? 'r' : 'r');
    map["rec.toggle"] = sk (juce::KeyPress::F9Key); map["load.selected.1"] = sk (juce::KeyPress::F1Key); map["load.selected.2"] = sk (juce::KeyPress::F2Key);
    map["app.settings"] = sk (juce::KeyPress::F5Key); map["app.shortcuts"] = sk (juce::KeyPress::F1Key, juce::ModifierKeys::shiftModifier);
}

bool ShortcutMap::keyPressed (const juce::KeyPress& kp)
{
    for (auto& [id, key] : map)
        if (key == kp || (key.getKeyCode() == kp.getKeyCode() && key.getModifiers() == kp.getModifiers()))
        {
            for (auto& h : held) if (h.second == id) return true;          // auto-repeat: already held
            if (auto* a = registry.find (id))
            {
                if (a->realtime) a->fn (1.0f); else { auto fn = a->fn; juce::MessageManager::callAsync ([fn] { fn (1.0f); }); }
                held.push_back ({ key, id });
            }
            return true;
        }
    return false;
}

void ShortcutMap::keyStateChanged()
{
    for (auto it = held.begin(); it != held.end();)
    {
        if (! juce::KeyPress::isKeyCurrentlyDown (it->first.getKeyCode()))
        {
            if (auto* a = registry.find (it->second)) { if (a->realtime) a->fn (0.0f); else { auto fn = a->fn; juce::MessageManager::callAsync ([fn] { fn (0.0f); }); } }
            it = held.erase (it);
        }
        else ++it;
    }
}

void ShortcutMap::set (const juce::String& action, const juce::KeyPress& k)
{
    for (auto it = map.begin(); it != map.end();) { if (it->first != action && it->second == k) it = map.erase (it); else ++it; }
    map[action] = k;
}

bool ShortcutMap::save (const juce::File& f) const
{
    auto* o = new juce::DynamicObject();
    for (auto& [id, k] : map) o->setProperty (id, k.getTextDescription());
    return f.replaceWithText (juce::JSON::toString (juce::var (o)));
}

bool ShortcutMap::load (const juce::File& f)
{
    auto v = juce::JSON::parse (f); if (auto* o = v.getDynamicObject()) { map.clear(); for (auto& p : o->getProperties()) { auto kp = juce::KeyPress::createFromDescription (p.value.toString()); if (kp != juce::KeyPress()) map[p.name.toString()] = kp; } return ! map.empty(); }
    return false;
}
}
