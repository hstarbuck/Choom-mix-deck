#include "ControlSurface.h"

namespace choom
{
bool ControlSurface::isToggleParam (const Param& p)
{
    if (p.range.start != 0.0f || p.range.end != 1.0f || p.def > 1.0f) return false;
    static const char* k[] = { ".kill", ".cue", ".on", ".sync", ".assign", "reverse" };
    for (auto* s : k) if (p.id.contains (s)) return true;
    return false;
}

ControlSurface::ControlSurface (ActionRegistry& reg, AudioEngine& e, DeckController* d0, DeckController* d1, SurfaceHooks h) : audio (e), hooks (std::move (h))
{
    decks[0] = d0; decks[1] = d1;
    auto add = [&reg] (const juce::String& id, const juce::String& label, const juce::String& group, bool rt, std::function<void (float)> fn) { reg.add ({ id, label, group, rt, std::move (fn) }); };
    static const double loopBeats[6] = { 0.5, 1, 2, 4, 8, 16 }; static const char* loopNames[6] = { "1/2", "1", "2", "4", "8", "16" };

    for (int d = 0; d < kNumDecks; ++d)
    {
        DeckController* dc = decks[d]; DeckEngine* en = &dc->engine;
        const juce::String p = "deck" + juce::String (d + 1) + ".", g = "Deck " + juce::String (d + 1), n = g + " ";
        add (p + "play", n + "Play/Pause", g, true, [en] (float v) { if (v > 0.5f) en->post (Cmd::TogglePlay); });
        add (p + "cue", n + "Cue (hold)", g, true, [en] (float v) { en->post (v > 0.5f ? Cmd::CueDown : Cmd::CueUp); });
        add (p + "sync", n + "Sync (tempo + beat)", g, false, [dc] (float v) { if (v > 0.5f) dc->syncTempo(); });
        add (p + "sync.tempo", n + "Sync tempo only", g, false, [dc] (float v) { if (v > 0.5f) { dc->syncTempo(); } });
        add (p + "reverse", n + "Reverse (hold)", g, true, [en] (float v) { en->post (Cmd::ReverseHold, v > 0.5f ? 1 : 0); });
        add (p + "brake", n + "Vinyl brake (hold)", g, true, [en] (float v) { en->post (Cmd::Brake, v > 0.5f ? 1 : 0); });
        add (p + "quantise", n + "Quantise toggle", g, true, [en] (float v) { if (v > 0.5f) en->settings.quantize = ! en->settings.quantize.load(); });
        add (p + "bend.up", n + "Pitch bend + (hold)", g, true, [en] (float v) { en->bend.store (v > 0.5f ? 0.08f : 0.0f); en->bendSerial.fetch_add (1); });
        add (p + "bend.down", n + "Pitch bend - (hold)", g, true, [en] (float v) { en->bend.store (v > 0.5f ? -0.08f : 0.0f); en->bendSerial.fetch_add (1); });
        for (int i = 0; i < kNumHotCues; ++i)
        {
            add (p + "hotcue" + juce::String (i + 1), n + "Hot cue " + juce::String (i + 1) + " (hold)", g, true, [en, i] (float v) { en->post (v > 0.5f ? Cmd::HotCueDown : Cmd::HotCueUp, i); });
            add (p + "hotcue" + juce::String (i + 1) + ".clear", n + "Hot cue " + juce::String (i + 1) + " clear", g, true, [en, i] (float v) { if (v > 0.5f) en->post (Cmd::HotCueClear, i); });
        }
        for (int i = 0; i < 6; ++i) { const double b = loopBeats[i]; add (p + "loop." + loopNames[i], n + "Loop " + loopNames[i] + " beat(s)", g, true, [dc, b] (float v) { if (v > 0.5f) dc->toggleAutoLoop (b); }); }
        add (p + "loop.in", n + "Loop in", g, true, [en] (float v) { if (v > 0.5f) en->post (Cmd::LoopIn); });
        add (p + "loop.out", n + "Loop out", g, true, [en] (float v) { if (v > 0.5f) en->post (Cmd::LoopOut); });
        add (p + "loop.toggle", n + "Loop on/off (reloop)", g, true, [en] (float v) { if (v > 0.5f) en->post (Cmd::LoopToggle); });
        add (p + "loop.halve", n + "Loop halve", g, true, [en] (float v) { if (v > 0.5f) en->post (Cmd::LoopHalve); });
        add (p + "loop.double", n + "Loop double", g, true, [en] (float v) { if (v > 0.5f) en->post (Cmd::LoopDouble); });
        add (p + "mem.set", n + "Memory cue set", g, false, [dc] (float v) { if (v > 0.5f) dc->addMemoryCue(); });
        add (p + "mem.prev", n + "Memory cue previous", g, false, [dc] (float v) { if (v > 0.5f) dc->gotoMemoryCue (-1); });
        add (p + "mem.next", n + "Memory cue next", g, false, [dc] (float v) { if (v > 0.5f) dc->gotoMemoryCue (1); });
        add (p + "grid.nudgeLeft", n + "Beat grid nudge -5 ms", g, false, [dc] (float v) { if (v > 0.5f) dc->nudgeGrid (-5); });
        add (p + "grid.nudgeRight", n + "Beat grid nudge +5 ms", g, false, [dc] (float v) { if (v > 0.5f) dc->nudgeGrid (5); });
        add (p + "load.selected", n + "Load selected library track", g, false, [this, d] (float v) { if (v > 0.5f && hooks.loadSelected) hooks.loadSelected (d); });
        // jog
        auto js = jog[d]; auto ticks = hooks.jogTicksPerRev;
        auto radians = [ticks] (float t) { return (double) t * juce::MathConstants<double>::twoPi / (double) (ticks ? ticks->load() : 1200.0f); };
        add (p + "jog.touch", n + "Jog touch", g, true, [dc, js] (float v)
        {
            const juce::ScopedLock sl (js->lock);
            dc->jog.touchMidi (v > 0.5f);
        });
        add (p + "jog.scratch", n + "Jog scratch (relative)", g, true, [dc, js, radians] (float t)
        {
            const juce::ScopedLock sl (js->lock);
            const double now = juce::Time::getMillisecondCounterHiRes(); const double dt = js->lastT > 0 ? (now - js->lastT) / 1000.0 : 0.005; js->lastT = now; js->lastScratchT = now;
            if (! dc->jog.isTouched()) dc->jog.touchAuto (true);
            dc->jog.scratchDelta (radians (t), clampv (dt, 0.0005, 0.05));
        });
        add (p + "jog.bend", n + "Jog pitch bend (relative)", g, true, [dc, js, radians] (float t)
        {
            const juce::ScopedLock sl (js->lock);
            const double now = juce::Time::getMillisecondCounterHiRes(); const double dt = js->lastT > 0 ? (now - js->lastT) / 1000.0 : 0.01; js->lastT = now;
            dc->jog.bendVelocity (radians (t) / clampv (dt, 0.002, 0.1));
        });
        add (p + "jog.wheel", n + "Jog wheel (relative; scratch when touched, else bend)", g, true, [dc, js, radians] (float t)
        {
            const juce::ScopedLock sl (js->lock);
            const double now = juce::Time::getMillisecondCounterHiRes(); const double dt = js->lastT > 0 ? (now - js->lastT) / 1000.0 : 0.01; js->lastT = now;
            if (dc->jog.isTouched()) { js->lastScratchT = now; dc->jog.scratchDelta (radians (t), clampv (dt, 0.0005, 0.05)); } else dc->jog.bendVelocity (radians (t) / clampv (dt, 0.002, 0.1));
        });
    }
    // mixer / fx / master parameters: one absolute (or toggle) action per Param
    for (int i = 0; i < e.params.size(); ++i)
    {
        Param* pp = &e.params.at (i);
        const juce::String grp = pp->id.startsWith ("fx") ? "FX" : pp->id.startsWith ("deck") ? "Mixer / " + pp->id.upToFirstOccurrenceOf (".", false, false) : "Mixer";
        if (isToggleParam (*pp)) add ("btn:" + pp->id, pp->name + " (toggle)", grp, true, [pp] (float v) { if (v > 0.5f) pp->setActual (pp->get() > 0.5f ? 0.0f : 1.0f); });
        else                      add ("param:" + pp->id, pp->name, grp, true, [pp] (float v) { pp->setNorm (v); });
    }
    add ("xf.toA", "Crossfader cut to A", "Mixer", true, [this] (float v) { if (v > 0.5f) audio.params["xf.pos"].setNorm (0.0f); });
    add ("xf.toB", "Crossfader cut to B", "Mixer", true, [this] (float v) { if (v > 0.5f) audio.params["xf.pos"].setNorm (1.0f); });
    add ("xf.center", "Crossfader centre", "Mixer", true, [this] (float v) { if (v > 0.5f) audio.params["xf.pos"].setNorm (0.5f); });
    add ("xf.nudgeLeft", "Crossfader nudge left", "Mixer", true, [this] (float v) { if (v > 0.5f) { auto& p = audio.params["xf.pos"]; p.setNorm (p.getNorm() - 0.05f); } });
    add ("xf.nudgeRight", "Crossfader nudge right", "Mixer", true, [this] (float v) { if (v > 0.5f) { auto& p = audio.params["xf.pos"]; p.setNorm (p.getNorm() + 0.05f); } });
    add ("fx1.toggle", "FX 1 on/off", "FX", true, [this] (float v) { if (v > 0.5f) { auto* p = audio.fx[0].on; p->setActual (p->get() > 0.5f ? 0.0f : 1.0f); } });
    add ("fx2.toggle", "FX 2 on/off", "FX", true, [this] (float v) { if (v > 0.5f) { auto* p = audio.fx[1].on; p->setActual (p->get() > 0.5f ? 0.0f : 1.0f); } });
    add ("rec.toggle", "Record on/off", "Global", false, [this] (float v) { if (v > 0.5f && hooks.toggleRecord) hooks.toggleRecord(); });
    add ("load.selected.1", "Load selected track to Deck 1", "Global", false, [this] (float v) { if (v > 0.5f && hooks.loadSelected) hooks.loadSelected (0); });
    add ("load.selected.2", "Load selected track to Deck 2", "Global", false, [this] (float v) { if (v > 0.5f && hooks.loadSelected) hooks.loadSelected (1); });
    add ("app.settings", "Open settings", "Global", false, [this] (float v) { if (v > 0.5f && hooks.openSettings) hooks.openSettings(); });
    add ("app.shortcuts", "Show keyboard shortcuts", "Global", false, [this] (float v) { if (v > 0.5f && hooks.showShortcuts) hooks.showShortcuts(); });
}

void ControlSurface::tick()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    for (int d = 0; d < kNumDecks; ++d)
    {
        const juce::ScopedLock sl (jog[d]->lock);
        if (jog[d]->lastScratchT > 0.0 && now - jog[d]->lastScratchT > 140.0)
        {
            decks[d]->jog.touchAuto (false);
            jog[d]->lastScratchT = 0.0;
        }
    }
}
}
