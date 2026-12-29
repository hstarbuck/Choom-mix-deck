#include "SettingsPanel.h"

namespace choom::ui
{
namespace
{
struct Row : public juce::Component
{
    juce::Label label; juce::Slider slider;
    Row (const juce::String& name, double lo, double hi, double def, double step, std::function<void (double)> set, const juce::String& suffix = {})
    {
        label.setText (name, juce::dontSendNotification); label.setColour (juce::Label::textColourId, Col::text); addAndMakeVisible (label);
        slider.setSliderStyle (juce::Slider::LinearHorizontal); slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
        slider.setRange (lo, hi, step); slider.setValue (def, juce::dontSendNotification); slider.setTextValueSuffix (suffix);
        slider.setColour (juce::Slider::trackColourId, Col::deckA); slider.setColour (juce::Slider::textBoxTextColourId, Col::text); slider.setColour (juce::Slider::textBoxOutlineColourId, Col::edge);
        slider.onValueChange = [this, set] { set (slider.getValue()); }; addAndMakeVisible (slider);
    }
    void resized() override { auto r = getLocalBounds(); label.setBounds (r.removeFromLeft (190)); slider.setBounds (r); }
};

// ------------------------------------------------------------------------------------------ audio
struct AudioTab : public juce::Component, private juce::Timer
{
    SettingsContext& c;
    juce::AudioDeviceSelectorComponent selector;
    juce::Label routingLabel { {}, "OUTPUT ROUTING" }, status;
    juce::ComboBox outputLayout, masterPair, hpMode, hpPair;
    juce::Label l0 { {}, "Master speaker layout" }, l1 { {}, "Master output pair" }, l2 { {}, "Headphone mode" }, l3 { {}, "Headphone output pair" };
    juce::TextEditor note;
    AudioTab (SettingsContext& ctx) : c (ctx), selector (ctx.devices, 0, 0, 2, 16, false, false, true, false)
    {
        addAndMakeVisible (selector);
        for (auto* l : { &routingLabel, &l0, &l1, &l2, &l3, &status })
        { addAndMakeVisible (*l); l->setColour (juce::Label::textColourId, Col::text); }
        routingLabel.setFont (choom::mkFont (choom::FO (13.0f, juce::Font::bold)));
        routingLabel.setColour (juce::Label::textColourId, Col::deckA);

        outputLayout.addItem ("Stereo (2.0)", 1);
        outputLayout.addItem ("5.1 speaker fill (6 outputs)", 2);
        outputLayout.addItem ("7.1 speaker fill (8 outputs)", 3);
        outputLayout.setSelectedId ((int) c.engine.masterOutputLayout.load() + 1, juce::dontSendNotification);
        outputLayout.onChange = [this]
        {
            const auto layout = (MasterOutputLayout) (outputLayout.getSelectedId() - 1);
            c.engine.masterOutputLayout.store (layout, std::memory_order_release);
            masterPair.setEnabled (layout == MasterOutputLayout::Stereo);
            c.persist();
        };

        for (int i = 0; i < 8; ++i)
        {
            masterPair.addItem ("Outputs " + juce::String (2 * i + 1) + " / " + juce::String (2 * i + 2), i + 1);
            hpPair.addItem ("Outputs " + juce::String (2 * i + 1) + " / " + juce::String (2 * i + 2), i + 1);
        }
        hpMode.addItem ("Off", 1);
        hpMode.addItem ("Separate output pair (requires spare channels)", 2);
        hpMode.addItem ("Split stereo master pair (stereo layout only)", 3);
        masterPair.setSelectedId (c.engine.masterPair.load() + 1, juce::dontSendNotification);
        masterPair.setEnabled (c.engine.masterOutputLayout.load() == MasterOutputLayout::Stereo);
        hpPair.setSelectedId (c.engine.hpPair.load() + 1, juce::dontSendNotification);
        hpMode.setSelectedId (c.engine.hpRouting.load() + 1, juce::dontSendNotification);
        masterPair.onChange = [this] { c.engine.masterPair = masterPair.getSelectedId() - 1; c.persist(); };
        hpPair.onChange = [this] { c.engine.hpPair = hpPair.getSelectedId() - 1; c.persist(); };
        hpMode.onChange = [this] { c.engine.hpRouting = hpMode.getSelectedId() - 1; c.persist(); };
        for (auto* cb : { &outputLayout, &masterPair, &hpMode, &hpPair }) addAndMakeVisible (*cb);

        note.setMultiLine (true);
        note.setReadOnly (true);
        note.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        note.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        note.setText ("CHOOM's 5.1 and 7.1 modes expand its stereo master programme to the selected speaker layout. "
                      "7.1 uses outputs 1-8 in Windows speaker order: front L/R, centre, LFE, back L/R, side L/R. "
                      "Select a device that exposes at least 8 output channels, then enable all eight in the device selector. "
                      "The front pair carries the original stereo mix; centre carries a reduced mono sum, LFE a low-passed mono feed, "
                      "and rear/side pairs carry attenuated left/right ambience. This is speaker-fill, not discrete 7.1 source playback. "
                      "A separate headphone pair must be outside the surround channels (outputs 9/10 or later).\n"
                      "Low latency: choose a suitable driver and reduce the buffer size only while playback remains clean.", false);
        addAndMakeVisible (note);
        startTimerHz (4);
    }
    void timerCallback() override
    {
        auto* d = c.devices.getCurrentAudioDevice();
        if (d == nullptr)
        {
            status.setText ("No audio device open - engine is running on a silent internal clock.", juce::dontSendNotification);
            return;
        }
        const double sr = d->getCurrentSampleRate();
        const int buf = d->getCurrentBufferSizeSamples();
        const auto activeChannels = d->getActiveOutputChannels();
        const int outputs = activeChannels.countNumberOfSetBits();
        int contiguousOutputs = 0;
        while (contiguousOutputs < 16 && activeChannels[contiguousOutputs]) ++contiguousOutputs;
        const auto layout = c.engine.masterOutputLayout.load (std::memory_order_acquire);
        const int required = masterOutputChannelCount (layout);
        const juce::String layoutName = layout == MasterOutputLayout::Surround71 ? "7.1"
                                      : layout == MasterOutputLayout::Surround51 ? "5.1" : "stereo";
        const juce::String routeStatus = contiguousOutputs < required
            ? " | NEEDS first " + juce::String (required) + " outputs enabled - stereo fallback"
            : " | " + layoutName + " speaker routing active";
        status.setText (d->getTypeName() + " | " + d->getName() + " | "
                        + juce::String (outputs) + " active outputs" + routeStatus + " | "
                        + juce::String (sr / 1000.0, 1) + " kHz | buffer "
                        + juce::String (buf) + " smp (" + juce::String (1000.0 * buf / sr, 1)
                        + " ms) | output latency " + juce::String (1000.0 * d->getOutputLatencyInSamples() / sr, 1)
                        + " ms | engine load " + juce::String (c.engine.cpuLoadPermille.load() / 10.0, 1) + " %",
                        juce::dontSendNotification);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto bottom = r.removeFromBottom (198);
        selector.setBounds (r);
        status.setBounds (bottom.removeFromTop (22));
        routingLabel.setBounds (bottom.removeFromTop (22));
        auto a = bottom.removeFromTop (26); l0.setBounds (a.removeFromLeft (170)); outputLayout.setBounds (a.removeFromLeft (300));
        a = bottom.removeFromTop (26); l1.setBounds (a.removeFromLeft (170)); masterPair.setBounds (a.removeFromLeft (260));
        a = bottom.removeFromTop (26); l2.setBounds (a.removeFromLeft (170)); hpMode.setBounds (a.removeFromLeft (520));
        a = bottom.removeFromTop (26); l3.setBounds (a.removeFromLeft (170)); hpPair.setBounds (a.removeFromLeft (260));
        note.setBounds (bottom);
    }
};

// ------------------------------------------------------------------------------------------ decks / mixer
struct DeckTab : public juce::Component
{
    std::vector<std::unique_ptr<Row>> rows; juce::TextButton vinyl[2], quant[2];
    DeckTab (SettingsContext& c)
    {
        for (int d = 0; d < 2; ++d)
        {
            auto* e = &c.decks[d]->engine; auto persist = c.persist; const juce::String p = "Deck " + juce::String (d + 1) + "  ";
            auto add = [&] (const juce::String& n, double lo, double hi, double def, double step, std::function<void (double)> f, const juce::String& suf = {})
            { rows.push_back (std::make_unique<Row> (p + n, lo, hi, def, step, [f, persist] (double v) { f (v); persist(); }, suf)); addAndMakeVisible (*rows.back()); };
            auto& s = e->settings;
            add ("platter sensitivity", 0.25, 3.0, s.jogSensitivity.load(), 0.01, [e] (double v) { e->settings.jogSensitivity = (float) v; }, "x");
            add ("response curve (1 = linear)", 0.6, 1.8, s.jogCurve.load(), 0.01, [e] (double v) { e->settings.jogCurve = (float) v; });
            add ("platter inertia", 0.0, 1.0, s.inertia.load(), 0.01, [e] (double v) { e->settings.inertia = (float) v; });
            add ("spin-up time", 0.02, 2.0, s.startTime.load(), 0.01, [e] (double v) { e->settings.startTime = (float) v; }, " s");
            add ("vinyl brake time", 0.05, 4.0, s.brakeTime.load(), 0.01, [e] (double v) { e->settings.brakeTime = (float) v; }, " s");
            add ("scratch servo bandwidth", 20.0, 200.0, s.scratchHz.load(), 1.0, [e] (double v) { e->settings.scratchHz = (float) v; }, " Hz");
            add ("pitch-bend strength", 0.02, 0.4, s.bendGain.load(), 0.01, [e] (double v) { e->settings.bendGain = (float) v; });
        }
    }
    void resized() override { auto r = getLocalBounds().reduced (12); const int h = 28; int i = 0; for (auto& row : rows) { row->setBounds (r.getX(), r.getY() + (i++) * (h + 2) + (i > 7 ? 14 : 0), r.getWidth(), h); } }
};

struct MixerTab : public juce::Component
{
    std::vector<std::unique_ptr<Row>> rows;
    MixerTab (SettingsContext& c)
    {
        auto addP = [&] (const juce::String& label, const char* id, double step, const juce::String& suf)
        {
            Param* p = &c.engine.params[id]; auto persist = c.persist;
            rows.push_back (std::make_unique<Row> (label, p->range.start, p->range.end, p->get(), step, [p, persist] (double v) { p->setActual ((float) v); persist(); }, suf)); addAndMakeVisible (*rows.back());
        };
        addP ("EQ low / mid crossover", "eq.lowHz", 1.0, " Hz");
        addP ("EQ mid / high crossover", "eq.highHz", 10.0, " Hz");
        addP ("DJ filter resonance", "filter.res", 0.01, "");
        addP ("Crossfader cut width (cut curve)", "xf.slope", 0.01, "");
    }
    void resized() override { auto r = getLocalBounds().reduced (12); int i = 0; for (auto& row : rows) row->setBounds (r.getX(), r.getY() + (i++) * 32, r.getWidth(), 28); }
};

// ------------------------------------------------------------------------------------------ MIDI
struct MidiTab : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
    SettingsContext& c; juce::ListBox list { "actions", this }; juce::TextButton learn { "LEARN" }, clear { "CLEAR" }, save { "SAVE PROFILE..." }, load { "LOAD PROFILE..." }; juce::Label info, devLabel { {}, "MIDI INPUT DEVICES" };
    juce::OwnedArray<juce::ToggleButton> devs; juce::StringArray devIds; std::unique_ptr<juce::FileChooser> fc; Row ticks;
    std::vector<const Action*> acts;
    MidiTab (SettingsContext& ctx) : c (ctx), ticks ("Jog ticks per revolution", 100, 4000, ctx.midi.jogTicksPerRev.load(), 1, [&ctx] (double v) { ctx.midi.jogTicksPerRev = (float) v; })
    {
        for (auto& a : c.actions.all()) acts.push_back (&a);
        std::stable_sort (acts.begin(), acts.end(), [] (auto* a, auto* b) { return a->group < b->group; });
        addAndMakeVisible (list); list.setRowHeight (22);
        for (auto* b : { &learn, &clear, &save, &load }) addAndMakeVisible (*b);
        addAndMakeVisible (info); addAndMakeVisible (devLabel); addAndMakeVisible (ticks);
        devLabel.setColour (juce::Label::textColourId, Col::deckA); info.setColour (juce::Label::textColourId, Col::amber);
        const auto sel = c.getMidiSelection();
        for (auto& d : c.midi.availableDevices())
        {
            auto* t = devs.add (new juce::ToggleButton (d.fromFirstOccurrenceOf ("|", false, false))); devIds.add (d.upToFirstOccurrenceOf ("|", false, false));
            t->setToggleState (sel.contains (devIds[devIds.size() - 1]), juce::dontSendNotification); t->setColour (juce::ToggleButton::textColourId, Col::text); addAndMakeVisible (t);
            t->onClick = [this] { juce::StringArray s; for (int i = 0; i < devs.size(); ++i) if (devs[i]->getToggleState()) s.add (devIds[i]); c.setMidiSelection (s); };
        }
        if (devs.isEmpty()) devLabel.setText ("MIDI INPUT DEVICES  (none detected)", juce::dontSendNotification);
        learn.onClick = [this]
        {
            const int r = list.getSelectedRow(); if (r < 0) { info.setText ("Select an action in the list first, then press LEARN and move a control on your controller.", juce::dontSendNotification); return; }
            if (c.midi.isLearning()) { c.midi.cancelLearn(); learn.setToggleState (false, juce::dontSendNotification); return; }
            learn.setToggleState (true, juce::dontSendNotification);
            c.midi.startLearn (acts[(size_t) r]->id, [this] { learn.setToggleState (false, juce::dontSendNotification); list.repaint(); c.persist(); });
        };
        learn.setClickingTogglesState (false); learn.setColour (juce::TextButton::buttonOnColourId, Col::red);
        clear.onClick = [this] { const int r = list.getSelectedRow(); if (r >= 0) { c.midi.removeBindingsFor (acts[(size_t) r]->id); list.repaint(); c.persist(); } };
        save.onClick = [this] { c.midiProfileDir.createDirectory(); fc = std::make_unique<juce::FileChooser> ("Save MIDI mapping", c.midiProfileDir.getChildFile ("my-controller.json"), "*.json");
                                fc->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& f) { if (f.getResult() != juce::File()) c.midi.saveProfile (f.getResult()); }); };
        load.onClick = [this] { c.midiProfileDir.createDirectory(); fc = std::make_unique<juce::FileChooser> ("Load MIDI mapping", c.midiProfileDir, "*.json");
                                fc->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& f) { if (f.getResult().existsAsFile()) { c.midi.loadProfile (f.getResult()); list.repaint(); c.persist(); } }); };
        startTimerHz (5);
    }
    void timerCallback() override { if (! c.midi.isLearning()) learn.setToggleState (false, juce::dontSendNotification); info.setText (c.midi.isLearning() ? "Learning '" + c.midi.learnTarget() + "' - move a knob / press a button..." : "Last MIDI message: " + c.midi.lastMessage(), juce::dontSendNotification); }
    int getNumRows() override { return (int) acts.size(); }
    void paintListBoxItem (int r, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (r >= (int) acts.size()) return; g.fillAll (sel ? Col::deckA.withAlpha (0.3f) : (r & 1 ? juce::Colour (0xff101215) : juce::Colour (0xff0b0c0e)));
        auto* a = acts[(size_t) r]; juce::String bind;
        for (auto& b : c.midi.getBindings()) if (b.action == a->id) bind = juce::String (b.type == 0 ? "Note " : b.type == 1 ? "CC " : "PB ") + juce::String (b.number) + " ch" + juce::String (b.channel + 1);
        g.setFont (choom::mkFont (choom::FO (12.5f))); g.setColour (Col::dim); g.drawText (a->group, 6, 0, 150, h, juce::Justification::centredLeft, true);
        g.setColour (Col::text); g.drawText (a->label, 160, 0, w - 330, h, juce::Justification::centredLeft, true);
        g.setColour (bind.isEmpty() ? Col::dim : Col::led); g.drawText (bind.isEmpty() ? "-" : bind, w - 160, 0, 150, h, juce::Justification::centredRight);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        devLabel.setBounds (r.removeFromTop (20)); for (auto* d : devs) d->setBounds (r.removeFromTop (22));
        auto bar = r.removeFromBottom (30); learn.setBounds (bar.removeFromLeft (90).reduced (2)); clear.setBounds (bar.removeFromLeft (80).reduced (2)); save.setBounds (bar.removeFromLeft (140).reduced (2)); load.setBounds (bar.removeFromLeft (140).reduced (2));
        ticks.setBounds (r.removeFromBottom (28)); info.setBounds (r.removeFromBottom (24)); list.setBounds (r);
    }
};

// ------------------------------------------------------------------------------------------ shortcuts
struct KeysTab : public juce::Component, private juce::ListBoxModel
{
    SettingsContext& c; juce::ListBox list { "keys", this }; juce::TextButton rebind { "REBIND (then press a key)" }, clear { "CLEAR" }, defaults { "RESET TO DEFAULTS" }; juce::Label info;
    std::vector<const Action*> acts; bool waiting = false;
    KeysTab (SettingsContext& ctx) : c (ctx)
    {
        for (auto& a : c.actions.all()) if (! a.id.startsWith ("param:") && ! a.id.startsWith ("btn:") && ! a.id.contains (".jog.") && ! a.id.endsWith (".clear")) acts.push_back (&a);
        std::stable_sort (acts.begin(), acts.end(), [] (auto* a, auto* b) { return a->group < b->group; });
        addAndMakeVisible (list); list.setRowHeight (22); addAndMakeVisible (rebind); addAndMakeVisible (clear); addAndMakeVisible (defaults); addAndMakeVisible (info);
        info.setColour (juce::Label::textColourId, Col::amber); setWantsKeyboardFocus (true);
        rebind.onClick = [this] { if (list.getSelectedRow() < 0) { info.setText ("Select an action first.", juce::dontSendNotification); return; } waiting = true; info.setText ("Press the new key now (Esc cancels)...", juce::dontSendNotification); grabKeyboardFocus(); };
        clear.onClick = [this] { const int r = list.getSelectedRow(); if (r >= 0) { c.shortcuts.clear (acts[(size_t) r]->id); list.repaint(); c.persist(); } };
        defaults.onClick = [this] { c.shortcuts.loadDefaults(); list.repaint(); c.persist(); };
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (! waiting) return false; waiting = false;
        if (k == juce::KeyPress::escapeKey) { info.setText ({}, juce::dontSendNotification); return true; }
        const int r = list.getSelectedRow(); if (r >= 0) { c.shortcuts.set (acts[(size_t) r]->id, k); c.persist(); }
        info.setText ({}, juce::dontSendNotification); list.repaint(); return true;
    }
    int getNumRows() override { return (int) acts.size(); }
    void paintListBoxItem (int r, juce::Graphics& g, int w, int h, bool sel) override
    {
        if (r >= (int) acts.size()) return; g.fillAll (sel ? Col::deckA.withAlpha (0.3f) : (r & 1 ? juce::Colour (0xff101215) : juce::Colour (0xff0b0c0e)));
        auto* a = acts[(size_t) r]; const auto k = c.shortcuts.describe (a->id);
        g.setFont (choom::mkFont (choom::FO (12.5f))); g.setColour (Col::dim); g.drawText (a->group, 6, 0, 100, h, juce::Justification::centredLeft, true);
        g.setColour (Col::text); g.drawText (a->label, 110, 0, w - 250, h, juce::Justification::centredLeft, true);
        g.setColour (k.isEmpty() ? Col::dim : Col::amber); g.drawText (k.isEmpty() ? "-" : k, w - 140, 0, 130, h, juce::Justification::centredRight);
    }
    void resized() override { auto r = getLocalBounds().reduced (10); auto bar = r.removeFromBottom (30); rebind.setBounds (bar.removeFromLeft (210).reduced (2)); clear.setBounds (bar.removeFromLeft (80).reduced (2)); defaults.setBounds (bar.removeFromLeft (170).reduced (2)); info.setBounds (r.removeFromBottom (24)); list.setBounds (r); }
};

struct AboutTab : public juce::Component
{
    juce::TextEditor t;
    AboutTab() { t.setMultiLine (true); t.setReadOnly (true); t.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0b0c0e));
        t.setText (juce::String (JUCE_APPLICATION_NAME_STRING) + "  v" + JUCE_APPLICATION_VERSION_STRING + "\n\n"
            "Native C++/JUCE dual-deck DJ application.\n\n"
            "Not implemented / known limits (see docs/KNOWN_LIMITATIONS.md):\n"
            " - No key-lock / master-tempo (pitch and tempo are coupled, like a turntable).\n"
            " - Tracks are decoded fully into memory (hard limit ~1 GB per track); there is no streaming playback.\n"
            " - ASIO needs a build with the Steinberg ASIO SDK; the default build uses WASAPI / DirectSound.\n"
            " - BPM/key analysis is automatic but heuristic; always check the grid on unfamiliar material and use the grid tools.\n"
            " - Sync is tempo match + one-shot beat alignment, not a continuous phase lock.\n", false);
        addAndMakeVisible (t); }
    void resized() override { t.setBounds (getLocalBounds().reduced (10)); }
};
}

SettingsPanel::SettingsPanel (SettingsContext ctx)
{
    auto* shared = new SettingsContext (std::move (ctx));
    auto bg = Col::panel;
    tabs.setTabBarDepth (32); tabs.setColour (juce::TabbedComponent::backgroundColourId, bg);
    tabs.addTab ("AUDIO", bg, new AudioTab (*shared), true);
    tabs.addTab ("DECKS / JOG", bg, new DeckTab (*shared), true);
    tabs.addTab ("MIXER", bg, new MixerTab (*shared), true);
    tabs.addTab ("MIDI", bg, new MidiTab (*shared), true);
    tabs.addTab ("SHORTCUTS", bg, new KeysTab (*shared), true);
    tabs.addTab ("ABOUT", bg, new AboutTab(), true);
    addAndMakeVisible (tabs);
    ctxHolder.reset (shared);
}
}
