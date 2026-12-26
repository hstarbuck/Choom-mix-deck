#include "MainComponent.h"
#include "../util/AtomicXmlFile.h"

namespace choom
{
using namespace ui;

MainComponent::MainComponent()
{
    setLookAndFeel (&laf); juce::LookAndFeel::setDefaultLookAndFeel (&laf);
    formats.registerBasicFormats();
    library.load();
    for (int d = 0; d < kNumDecks; ++d) decks[d] = std::make_unique<DeckController> (d, engine, library, formats, pool);
    SurfaceHooks hooks;
    hooks.loadSelected = [this] (int d) { if (libraryPanel) { auto p = libraryPanel->selectedPath(); if (p.isNotEmpty()) loadToDeck (d, juce::File (p)); } };
    hooks.toggleRecord = [this] { toggleRecord(); }; hooks.openSettings = [this] { openSettings(); }; hooks.showShortcuts = [this] { showShortcuts(); };
    hooks.jogTicksPerRev = &midi.jogTicksPerRev;
    surface = std::make_unique<ControlSurface> (actions, engine, decks[0].get(), decks[1].get(), hooks);

    for (int d = 0; d < kNumDecks; ++d)
    {
        deckPanels[d] = std::make_unique<DeckPanel> (*decks[d], engine);
        waves[d] = std::make_unique<WaveformView> (decks[d]->engine, decks[d]->jog, d);
        waves[d]->hotCueColour = [this, d] (int i) { return decks[d]->hotCueColour (i); };
        overviews[d] = std::make_unique<OverviewView> (decks[d]->engine, d);
        decks[d]->onTrackChanged = [this, d] { auto t = decks[d]->track(); waves[d]->setTrack (t); overviews[d]->setTrack (t); persist(); if (libraryPanel) libraryPanel->refresh(); };
        decks[d]->onError = [this] (const juce::String& e) { toast.setText (e, juce::dontSendNotification); toastTicks = 150; };
    }
    mixer = std::make_unique<MixerPanel> (engine);
    fxPanel = std::make_unique<FxPanel> (engine);
    libraryPanel = std::make_unique<LibraryPanel> (library, formats, pool);
    libraryPanel->onLoad = [this] (int d, const juce::File& f) { loadToDeck (d, f); };

    // Hosts borrow the content; MainComponent remains its sole owner.
    auto makeHost = [this] (int slot, const juce::String& name, juce::Component& content)
    {
        auto selectGroup = [this] (PanelHost& selected, bool additiveToggle)
        {
            if (additiveToggle)
                selected.setGroupSelected (! selected.isGroupSelected());
            else if (! selected.isGroupSelected())
                for (auto& host : panelHosts) if (host != nullptr) host->setGroupSelected (false);
        };
        auto moveGroup = [this] (PanelHost& source, juce::Point<int> delta)
        {
            const auto area = getLocalBounds();
            for (auto& host : panelHosts)
            {
                if (host == nullptr || host.get() == &source || ! host->isGroupSelected())
                    continue;

                auto bounds = host->getBounds();
                bounds.translate (delta.x, delta.y);
                bounds.setX (juce::jlimit (area.getX() - bounds.getWidth() + 48,
                                           area.getRight() - 48, bounds.getX()));
                bounds.setY (juce::jlimit (area.getY(), area.getBottom() - 25, bounds.getY()));
                host->setBounds (bounds);
                host->toFront (false);
            }
        };

        panelHosts[slot] = std::make_unique<PanelHost> (
            name, content, [this] { persist(); }, std::move (selectGroup), std::move (moveGroup));
        addAndMakeVisible (*panelHosts[slot]);
    };
    makeHost (0, "DECK A", *deckPanels[0]);
    makeHost (1, "DECK B", *deckPanels[1]);
    makeHost (2, "WAVEFORM A", *waves[0]);
    makeHost (3, "WAVEFORM B", *waves[1]);
    makeHost (4, "OVERVIEW A", *overviews[0]);
    makeHost (5, "OVERVIEW B", *overviews[1]);
    makeHost (6, "MIXER", *mixer);
    makeHost (7, "EFFECTS", *fxPanel);
    makeHost (8, "LIBRARY / WALL", *libraryPanel);

    for (auto* l : { &statusLabel, &recTime, &midiLabel, &toast }) addAndMakeVisible (*l);
    if (library.loadWarning().isNotEmpty()) { toast.setText (library.loadWarning(), juce::dontSendNotification); toastTicks = 900; }
    statusLabel.setColour (juce::Label::textColourId, Col::dim); statusLabel.setJustificationType (juce::Justification::centredRight); statusLabel.setFont (choom::mkFont (choom::FO (12.0f)));
    recTime.setColour (juce::Label::textColourId, Col::red); recTime.setFont (choom::mkFont (choom::FO (15.0f, juce::Font::bold)));
    midiLabel.setColour (juce::Label::textColourId, Col::amber); midiLabel.setFont (choom::mkFont (choom::FO (12.0f, juce::Font::bold)));
    toast.setColour (juce::Label::textColourId, Col::amber); toast.setFont (choom::mkFont (choom::FO (13.0f, juce::Font::bold)));
    recBtn.setColour (juce::TextButton::buttonOnColourId, Col::red); recBtn.onClick = [this] { toggleRecord(); };
    settingsBtn.onClick = [this] { openSettings(); }; keysBtn.onClick = [this] { showShortcuts(); };
    folderBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Recording folder", recDir);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc) { if (fc.getResult().isDirectory()) { recDir = fc.getResult(); persist(); } });
    };
    for (auto* b : { &recBtn, &settingsBtn, &keysBtn, &folderBtn }) addAndMakeVisible (*b);

    loadState();
    {   // audio: restore the saved device, fall back to the default, else run a silent clock so the UI and engine stay alive
        std::unique_ptr<juce::XmlElement> audioXml;
        if (auto st = juce::XmlDocument::parse (appDataDir().getChildFile ("state.xml"))) if (auto* a = st->getChildByName ("Audio")) if (auto* dv = a->getFirstChildElement()) audioXml = std::make_unique<juce::XmlElement> (*dv);
        const auto err = deviceManager.initialise (0, 2, audioXml.get(), true);
        if (err.isNotEmpty()) { toast.setText ("Audio: " + err, juce::dontSendNotification); toastTicks = 200; }
        deviceManager.addAudioCallback (this);
        if (deviceManager.getCurrentAudioDevice() == nullptr) { engine.prepare (48000.0, 480); silent.e = &engine; silent.startTimer (10); }
    }
    midi.openDevices (midiDevices);
    { auto f = appDataDir().getChildFile ("midi_default.json"); if (f.existsAsFile()) midi.loadProfile (f); }
    { auto f = appDataDir().getChildFile ("shortcuts.json"); if (f.existsAsFile()) shortcuts.load (f); }
    midi.onBindingsChanged = [this] { midi.saveProfile (appDataDir().getChildFile ("midi_default.json")); };

    setWantsKeyboardFocus (true); setSize (1500, 940);
    startTimerHz (30);

    if (auto* p = std::getenv ("CHOOM_DEBUG_LOG")) { juce::File lf (p); lf.deleteFile(); debugLog = lf.createOutputStream(); }
    for (int d = 0; d < kNumDecks; ++d) if (auto* a = std::getenv (d == 0 ? "CHOOM_AUTOLOAD_A" : "CHOOM_AUTOLOAD_B")) { library.addOrUpdate (juce::File (a), formats); decks[d]->loadFile (juce::File (a)); }
}

MainComponent::~MainComponent()
{
    stopTimer(); silent.stopTimer(); midi.closeAll();
    engine.stopRecording();
    // Stop further device callbacks before taking the final settings snapshot,
    // but keep the device open long enough to capture its state XML.
    deviceManager.removeAudioCallback (this);
    saveState();
    deviceManager.closeAudioDevice();
    library.save();
    for (auto& host : panelHosts) host.reset(); // detach borrowed content before destroying owners
    if (libraryPanel) libraryPanel->cancelBackgroundJobs();
    for (auto& d : decks) if (d) d->cancelBackgroundJobs();
    pool.removeAllJobs (true, -1); // drain decode/analysis/import workers while owners and dependencies remain alive
    libraryPanel.reset();
    for (auto& d : decks) d.reset();
    DeckController::drainBackgroundJobs(); // waveform workers also hold the shared format manager
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr); setLookAndFeel (nullptr);
}

void MainComponent::audioDeviceAboutToStart (juce::AudioIODevice* d)
{ silent.stopTimer(); engine.prepare (d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples()); persist(); }

void MainComponent::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int nOut, int n, const juce::AudioIODeviceCallbackContext&)
{ engine.processBlock (out, nOut, n); }

void MainComponent::loadToDeck (int deck, const juce::File& f)
{
    if (deck < 0)
    {   // pick an empty deck, else a stopped deck, else A
        deck = 0;
        if (decks[0]->engine.status.loaded.load() || decks[0]->loadStatus() != 0) { if (! decks[1]->engine.status.loaded.load()) deck = 1; else if (decks[0]->engine.status.playing.load() && ! decks[1]->engine.status.playing.load()) deck = 1; }
    }
    decks[deck]->loadFile (f);
}

void MainComponent::toggleRecord()
{
    if (engine.isRecording()) { engine.stopRecording(); toast.setText ("Saved " + engine.recordingFile.getFullPathName(), juce::dontSendNotification); toastTicks = 240; return; }
    recDir.createDirectory();
    auto f = recDir.getNonexistentChildFile ("CHOOM_" + juce::Time::getCurrentTime().formatted ("%Y-%m-%d_%H-%M-%S"), ".wav");
    if (! engine.startRecording (f, 24)) { toast.setText ("Could not start recording to " + f.getFullPathName(), juce::dontSendNotification); toastTicks = 240; }
}

void MainComponent::timerCallback()
{
    for (auto& d : decks) d->tick();
    surface->tick();
    recBtn.setToggleState (engine.isRecording(), juce::dontSendNotification);
    const double rs = engine.recordedSeconds();
    recTime.setText (engine.isRecording() ? juce::String ((int) rs / 60).paddedLeft ('0', 2) + ":" + juce::String (std::fmod (rs, 60.0), 1).paddedLeft ('0', 4) : juce::String(), juce::dontSendNotification);
    midiLabel.setText (midi.isLearning() ? "MIDI LEARN" : midi.openDeviceNames().isEmpty() ? "" : "MIDI: " + midi.openDeviceNames().joinIntoString (", "), juce::dontSendNotification);
    if (auto* dev = deviceManager.getCurrentAudioDevice())
        statusLabel.setText (dev->getTypeName() + "  " + juce::String (dev->getCurrentSampleRate() / 1000.0, 1) + " kHz  " + juce::String (dev->getCurrentBufferSizeSamples()) + " smp  out "
                             + juce::String (1000.0 * dev->getOutputLatencyInSamples() / dev->getCurrentSampleRate(), 1) + " ms  CPU " + juce::String (engine.cpuLoadPermille.load() / 10.0, 0) + "%", juce::dontSendNotification);
    else statusLabel.setText ("NO AUDIO DEVICE (silent clock)  CPU " + juce::String (engine.cpuLoadPermille.load() / 10.0, 0) + "%", juce::dontSendNotification);
    if (engine.takeRecordingRateChange())
    {
        toast.setText ("Recording stopped: audio device sample rate changed. The WAV was closed at its original rate.", juce::dontSendNotification);
        toastTicks = 900;
    }
    const auto dropouts = engine.recordingDropoutCount();
    if (dropouts < shownRecordingDropouts) shownRecordingDropouts = 0;
    if (dropouts > shownRecordingDropouts)
    {
        shownRecordingDropouts = dropouts;
        toast.setText ("WARNING: recording audio was dropped (" + juce::String ((juce::int64) dropouts) + " buffer write failures). Stop and check the WAV.", juce::dontSendNotification);
        toastTicks = 900;
    }
    if (toastTicks > 0 && --toastTicks == 0) toast.setText ({}, juce::dontSendNotification);
    if (++stateTicks > 60)
    {
        stateTicks = 0;
        if (stateRevision.load (std::memory_order_acquire) != savedStateRevision && ! saveState())
        {
            toast.setText ("Settings save failed. Changes remain pending and will be retried.", juce::dontSendNotification);
            toastTicks = 900;
        }
        if (! library.saveIfDirty())
        {
            toast.setText ("Library save failed. Changes remain pending and will be retried.", juce::dontSendNotification);
            toastTicks = 900;
        }
    }
    if (debugLog && ++debugTick % 3 == 0)
    {
        juce::String s; s << (juce::int64) juce::Time::getMillisecondCounter();
        for (auto& d : decks) s << " | pos=" << juce::String (d->engine.status.pos.load() / std::max (1.0, d->engine.status.trackSR.load()), 4) << " spd=" << juce::String (d->engine.status.speed.load(), 3) << " play=" << (int) d->engine.status.playing.load() << " touch=" << (int) d->engine.status.touched.load() << " bpm=" << juce::String (d->engine.gridBpm.load(), 2) << " loop=" << (int) d->engine.status.loopActive.load() << " hot0=" << juce::String (d->engine.status.hot[0].load() / std::max (1.0, d->engine.status.trackSR.load()), 3);
        s << " | xf=" << juce::String (engine.params["xf.pos"].get(), 3) << " fx1=" << (int) (engine.fx[0].on->get() > 0.5f) << " rec=" << (int) engine.isRecording() << "\n"; debugLog->writeText (s, false, false, nullptr); debugLog->flush();
    }
}

bool MainComponent::keyPressed (const juce::KeyPress& k) { return shortcuts.keyPressed (k); }
bool MainComponent::keyStateChanged (bool) { shortcuts.keyStateChanged(); return false; }

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (Col::bg);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b1d22), 0, 0, juce::Colour (0xff0d0e10), 0, 38, false)); g.fillRect (0, 0, getWidth(), 38);
    g.setColour (Col::edge); g.drawHorizontalLine (37, 0, (float) getWidth());
    g.setColour (Col::text); g.setFont (choom::mkFont (choom::FO (20.0f, juce::Font::bold))); g.drawText ("CHOOM", 14, 0, 90, 38, juce::Justification::centredLeft);
    g.setColour (Col::deckA); g.drawText ("MIX DECK", 84, 0, 120, 38, juce::Justification::centredLeft);
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    auto head = r.removeFromTop (38).reduced (6, 5);
    settingsBtn.setBounds (head.removeFromRight (92).reduced (2)); keysBtn.setBounds (head.removeFromRight (60).reduced (2));
    folderBtn.setBounds (head.removeFromRight (30).reduced (2)); recBtn.setBounds (head.removeFromRight (58).reduced (2)); recTime.setBounds (head.removeFromRight (70));
    head.removeFromLeft (190); midiLabel.setBounds (head.removeFromLeft (200)); statusLabel.setBounds (head.removeFromRight (460)); toast.setBounds (head);
    r.reduce (6, 6);

    if (workspaceLaidOut && ! workspaceArea.isEmpty())
    {
        const float scaleX = (float) r.getWidth() / (float) workspaceArea.getWidth();
        const float scaleY = (float) r.getHeight() / (float) workspaceArea.getHeight();
        for (auto& host : panelHosts)
        {
            if (host == nullptr) continue;
            auto bounds = host->getBounds();
            bounds.setX (r.getX() + juce::roundToInt ((bounds.getX() - workspaceArea.getX()) * scaleX));
            bounds.setY (r.getY() + juce::roundToInt ((bounds.getY() - workspaceArea.getY()) * scaleY));
            bounds.setWidth (juce::jmax (180, juce::roundToInt (bounds.getWidth() * scaleX)));
            bounds.setHeight (juce::jmax (100, juce::roundToInt (bounds.getHeight() * scaleY)));
            bounds.setX (juce::jlimit (r.getX() - bounds.getWidth() + 48, r.getRight() - 48, bounds.getX()));
            bounds.setY (juce::jlimit (r.getY(), r.getBottom() - 25, bounds.getY()));
            host->resizeWorkspace (bounds, scaleY);
        }
        workspaceArea = r;
        return;
    }

    // Establish the familiar CHOOM starting arrangement exactly once. Subsequent
    // parent resizes transform the user's workspace instead of rebuilding this grid.
    const int gap = 6;
    auto top = r.removeFromTop (juce::jmax (260, (int) (r.getHeight() * 0.43f)));
    auto bottom = r.removeFromBottom (juce::jmax (170, (int) (r.getHeight() * 0.28f)));
    auto middle = r;
    const int col = (top.getWidth() - 2 * gap) / 3;
    panelHosts[0]->setBounds (top.removeFromLeft (col)); top.removeFromLeft (gap);
    panelHosts[6]->setBounds (top.removeFromLeft (col)); top.removeFromLeft (gap);
    panelHosts[1]->setBounds (top);
    const int halfH = (middle.getHeight() - gap) / 2;
    auto waveA = middle.removeFromTop (halfH); middle.removeFromTop (gap); auto waveB = middle;
    const int waveW = (waveA.getWidth() - 2 * gap) / 3;
    panelHosts[2]->setBounds (waveA.removeFromLeft (waveW)); waveA.removeFromLeft (gap);
    panelHosts[4]->setBounds (waveA.removeFromLeft (waveW)); waveA.removeFromLeft (gap);
    panelHosts[7]->setBounds (waveA);
    panelHosts[3]->setBounds (waveB.removeFromLeft (waveW)); waveB.removeFromLeft (gap);
    panelHosts[5]->setBounds (waveB.removeFromLeft (waveW)); waveB.removeFromLeft (gap);
    panelHosts[8]->setBounds (bottom);
    workspaceArea = getLocalBounds().withTrimmedTop (38).reduced (6, 6);
    workspaceLaidOut = true;
}

void MainComponent::openSettings()
{
    if (settingsWin != nullptr) { settingsWin->toFront (true); return; }
    SettingsContext ctx { deviceManager, engine, { decks[0].get(), decks[1].get() }, midi, actions, shortcuts, [this] { persist(); shortcuts.save (appDataDir().getChildFile ("shortcuts.json")); },
                          appDataDir().getChildFile ("midi"), appDataDir().getChildFile ("shortcuts.json"), [this] { return midiDevices; }, [this] (const juce::StringArray& s) { midiDevices = s; midi.openDevices (s); persist(); } };
    auto* panel = new SettingsPanel (std::move (ctx)); panel->setSize (940, 680);
    juce::DialogWindow::LaunchOptions o; o.content.setOwned (panel); o.dialogTitle = "CHOOM MIX DECK - Settings"; o.dialogBackgroundColour = Col::bg;
    o.escapeKeyTriggersCloseButton = true; o.useNativeTitleBar = true; o.resizable = true;
    settingsWin = o.launchAsync();
}

void MainComponent::showShortcuts()
{
    juce::String t;
    juce::String lastGroup;
    std::vector<const Action*> v; for (auto& a : actions.all()) if (shortcuts.describe (a.id).isNotEmpty()) v.push_back (&a);
    std::stable_sort (v.begin(), v.end(), [] (auto* a, auto* b) { return a->group < b->group; });
    for (auto* a : v) { if (a->group != lastGroup) { lastGroup = a->group; t << "\n" << lastGroup.toUpperCase() << "\n"; } t << "  " << shortcuts.describe (a->id).paddedRight (' ', 10) << "  " << a->label << "\n"; }
    t << "\nEdit shortcuts in Settings > SHORTCUTS.  Hold-type actions (Cue, Reverse, Brake, hot cues) act while the key is held.";
    auto* ed = new juce::TextEditor(); ed->setMultiLine (true); ed->setReadOnly (true); ed->setFont (choom::mkFont (choom::FO (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain))); ed->setText (t, false); ed->setSize (620, 640);
    juce::DialogWindow::LaunchOptions o; o.content.setOwned (ed); o.dialogTitle = "Keyboard shortcuts"; o.dialogBackgroundColour = Col::bg; o.useNativeTitleBar = true; o.resizable = true; o.escapeKeyTriggersCloseButton = true;
    o.launchAsync();
}

// ---------------------------------------------------------------------------------------------- persistence
bool MainComponent::saveState()
{
    const auto revision = stateRevision.load (std::memory_order_acquire);
    juce::XmlElement s ("ChoomState");
    for (int i = 0; i < engine.params.size(); ++i) { auto& p = engine.params.at (i); auto* e = s.createNewChildElement ("Param"); e->setAttribute ("id", p.id); e->setAttribute ("v", p.get()); }
    for (int d = 0; d < kNumDecks; ++d)
    {
        auto& st = decks[d]->engine.settings; auto* e = s.createNewChildElement ("Deck"); e->setAttribute ("i", d);
        e->setAttribute ("sens", st.jogSensitivity.load()); e->setAttribute ("curve", st.jogCurve.load()); e->setAttribute ("inertia", st.inertia.load()); e->setAttribute ("start", st.startTime.load());
        e->setAttribute ("brake", st.brakeTime.load()); e->setAttribute ("vinyl", st.vinylBrake.load() ? 1 : 0); e->setAttribute ("quant", st.quantize.load() ? 1 : 0); e->setAttribute ("servo", st.scratchHz.load()); e->setAttribute ("bend", st.bendGain.load());
    }
    auto* r = s.createNewChildElement ("Routing"); r->setAttribute ("master", engine.masterPair.load()); r->setAttribute ("hp", engine.hpPair.load()); r->setAttribute ("mode", engine.hpRouting.load());
    s.createNewChildElement ("Midi")->setAttribute ("devices", midiDevices.joinIntoString ("\n"));
    s.createNewChildElement ("Rec")->setAttribute ("dir", recDir.getFullPathName());
    if (getWindowState) s.createNewChildElement ("Window")->setAttribute ("state", getWindowState());
    if (auto dev = deviceManager.createStateXml()) s.createNewChildElement ("Audio")->addChildElement (dev.release());
    if (! writeXmlAtomically (s, appDataDir().getChildFile ("state.xml")))
        return false;
    savedStateRevision = revision;
    return true;
}

void MainComponent::loadState()
{
    auto st = juce::XmlDocument::parse (appDataDir().getChildFile ("state.xml"));
    if (st == nullptr) return;
    for (auto* e : st->getChildWithTagNameIterator ("Param")) if (auto* p = engine.params.find (e->getStringAttribute ("id"))) p->setActual ((float) e->getDoubleAttribute ("v"));
    for (auto* e : st->getChildWithTagNameIterator ("Deck"))
    {
        const int d = e->getIntAttribute ("i"); if (d < 0 || d >= kNumDecks) continue; auto& s = decks[d]->engine.settings;
        s.jogSensitivity = (float) e->getDoubleAttribute ("sens", 1.0); s.jogCurve = (float) e->getDoubleAttribute ("curve", 1.0); s.inertia = (float) e->getDoubleAttribute ("inertia", 0.25); s.startTime = (float) e->getDoubleAttribute ("start", 0.15);
        s.brakeTime = (float) e->getDoubleAttribute ("brake", 0.6); s.vinylBrake = e->getBoolAttribute ("vinyl"); s.quantize = e->getBoolAttribute ("quant"); s.scratchHz = (float) e->getDoubleAttribute ("servo", 70.0); s.bendGain = (float) e->getDoubleAttribute ("bend", 0.12);
    }
    if (auto* r = st->getChildByName ("Routing")) { engine.masterPair = r->getIntAttribute ("master", 0); engine.hpPair = r->getIntAttribute ("hp", 1); engine.hpRouting = r->getIntAttribute ("mode", 1); }
    if (auto* m = st->getChildByName ("Midi")) midiDevices = juce::StringArray::fromLines (m->getStringAttribute ("devices"));
    if (auto* r = st->getChildByName ("Rec")) { juce::File f (r->getStringAttribute ("dir")); if (f != juce::File()) recDir = f; }
    if (auto* w = st->getChildByName ("Window")) pendingWindowState = w->getStringAttribute ("state");
}

void MainComponent::restoreWindow() { if (pendingWindowState.isNotEmpty() && setWindowState) setWindowState (pendingWindowState); }
}
