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
    phoneController = std::make_unique<PhoneControllerServer> (engine, actions, decks[0].get(), decks[1].get());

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
    autoMixPanel = std::make_unique<AutoMixPanel> (library);
    libraryPanel->onCratesChanged = [this] { if (autoMixPanel != nullptr) autoMixPanel->refreshCrates(); };
    autoMixPanel->onStart = [this] (const juce::String& crate, const juce::StringArray& sequence, int outBars, int inBars)
        { startAutoMix (crate, sequence, outBars, inBars); };
    autoMixPanel->onHold = [this] { autoMixHoldOrResume(); };
    autoMixPanel->onTakeover = [this] { autoMixTakeover(); };
    autoMixPanel->onNext = [this] { autoMixNext(); };
    autoMixPanel->onStop = [this] { autoMixStop(); };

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
    makeHost (9, "AUTOMIX", *autoMixPanel);

    livingField = std::make_unique<LivingFieldView> (decks[0]->engine, decks[1]->engine,
        [this] { return decks[0]->track(); }, [this] { return decks[1]->track(); },
        [this] { return engine.params["xf.pos"].get(); });
    addAndMakeVisible (*livingField);
    livingField->setVisible (false);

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
    fieldBtn.setColour (juce::TextButton::buttonOnColourId, Col::deckA);
    fieldBtn.onClick = [this] { setFieldMode (! fieldMode); };
    for (auto* b : { &fieldBtn, &recBtn, &settingsBtn, &keysBtn, &folderBtn }) addAndMakeVisible (*b);

    loadState();
    {   // audio: restore the saved device, fall back to the default, else run a silent clock so the UI and engine stay alive
        std::unique_ptr<juce::XmlElement> audioXml;
        if (auto st = juce::XmlDocument::parse (appDataDir().getChildFile ("state.xml"))) if (auto* a = st->getChildByName ("Audio")) if (auto* dv = a->getFirstChildElement()) audioXml = std::make_unique<juce::XmlElement> (*dv);
        // Older saved JUCE states may pin output channels to stereo. Keep the
        // selected device/rate, but allow the device to expose a multichannel set.
        if (audioXml != nullptr) audioXml->removeAttribute ("audioDeviceOutChans");
        auto err = deviceManager.initialise (0, 16, audioXml.get(), true);
        if (err.isNotEmpty())
        {
            const auto stereoError = deviceManager.initialise (0, 2, audioXml.get(), true);
            if (stereoError.isEmpty()) err.clear();
            else err = stereoError;
        }
        if (err.isNotEmpty()) { toast.setText ("Audio: " + err, juce::dontSendNotification); toastTicks = 200; }

        // Some drivers reopen with their old stereo mask even when they expose
        // more channels. Negotiate the largest common even channel set first,
        // preserving spare pairs for headphones; never leave a partial mask.
        if (auto* currentDevice = deviceManager.getCurrentAudioDevice())
        {
            const auto originalSetup = deviceManager.getAudioDeviceSetup();
            const int availableOutputs = currentDevice->getOutputChannelNames().size();
            bool configured = false;
            for (const int requested : { 16, 14, 12, 10, 8, 6, 4, 2 })
            {
                if (availableOutputs < requested) continue;
                auto setup = originalSetup;
                setup.useDefaultOutputChannels = false;
                setup.outputChannels.clear();
                for (int ch = 0; ch < requested; ++ch) setup.outputChannels.setBit (ch, true);
                if (deviceManager.setAudioDeviceSetup (setup, true).isEmpty())
                {
                    configured = true;
                    break;
                }
            }
            if (! configured)
            {
                deviceManager.setAudioDeviceSetup (originalSetup, true);
                toast.setText ("Multichannel output unavailable; using the device's default output setup.",
                               juce::dontSendNotification);
                toastTicks = 240;
            }
        }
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
    stopTimer(); silent.stopTimer();
    phoneController.reset(); // stop network callbacks before actions and deck owners are destroyed
    midi.closeAll();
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
    autoMixPanel.reset();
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
    const bool automaticSelection = deck < 0;
    if (automaticSelection)
    {
        const bool playingA = decks[0]->engine.status.playing.load (std::memory_order_acquire);
        const bool playingB = decks[1]->engine.status.playing.load (std::memory_order_acquire);
        if (playingA && playingB)
        {
            toast.setText ("Both decks are playing. Stop one before loading another track.", juce::dontSendNotification);
            toastTicks = 180;
            return;
        }
        if (playingA) deck = 1;
        else if (playingB) deck = 0;
        else
        {
            const bool readyA = decks[0]->loadStatus() == 0;
            const bool readyB = decks[1]->loadStatus() == 0;
            const bool emptyA = ! decks[0]->engine.status.loaded.load (std::memory_order_acquire);
            const bool emptyB = ! decks[1]->engine.status.loaded.load (std::memory_order_acquire);
            if (! readyA && ! readyB)
            {
                toast.setText ("Both decks are loading. Wait for one to finish before loading another track.", juce::dontSendNotification);
                toastTicks = 180;
                return;
            }
            if (readyA && emptyA) deck = 0;
            else if (readyB && emptyB) deck = 1;
            else if (readyA) deck = 0;
            else deck = 1;
        }
        if (decks[deck]->loadStatus() != 0)
        {
            toast.setText ("The available deck is still loading. Wait for it to finish before loading another track.",
                           juce::dontSendNotification);
            toastTicks = 180;
            return;
        }
    }

    if (deck < 0 || deck >= kNumDecks) return;
    if (decks[deck]->engine.status.playing.load (std::memory_order_acquire))
    {
        toast.setText ("Deck " + juce::String (deck + 1) + " is playing. Stop it before replacing its track.",
                       juce::dontSendNotification);
        toastTicks = 180;
        return;
    }

    const auto state = autoMixState.state();
    if (state != AutoMixState::Off && state != AutoMixState::Stopped
        && state != AutoMixState::Fault && state != AutoMixState::ManualTakeover)
        autoMixTakeover();
    decks[deck]->loadFile (f);
}

void MainComponent::startAutoMix (const juce::String& crateName, const juce::StringArray& sequence,
                                  int outBars, int inBars)
{
    if (sequence.size() < 2)
    {
        toast.setText ("AutoMix needs at least two tracks in the selected crate.", juce::dontSendNotification);
        toastTicks = 180;
        return;
    }
    for (const auto& path : sequence)
        if (! juce::File (path).existsAsFile())
        {
            toast.setText ("AutoMix stopped: missing playlist file " + juce::File (path).getFileName(), juce::dontSendNotification);
            toastTicks = 240;
            return;
        }

    const auto current = autoMixState.state();
    if (current != AutoMixState::Off && current != AutoMixState::Stopped
        && current != AutoMixState::Fault && current != AutoMixState::ManualTakeover)
    {
        toast.setText ("AutoMix is already active. Use TAKE OVER or STOP first.", juce::dontSendNotification);
        toastTicks = 180;
        return;
    }
    if (current != AutoMixState::Off)
        autoMixState.apply (AutoMixEvent::Reset);

    autoMixSequence = sequence;
    autoMixDefinition.outgoingBars = juce::jlimit (1, 64, outBars);
    autoMixDefinition.incomingBars = juce::jlimit (1, 64, inBars);
    autoMixDefinition.beatsPerBar = 4;
    autoMixTrackIndex = -1;
    autoMixTargetIndex = -1;
    autoMixInitialLoad = false;
    autoMixHeld = false;
    autoMixTransitionStarted = false;
    autoMixIncomingStarted = false;
    autoMixNextRequested = false;
    autoMixTempoMatched = false;
    autoMixLateWindowRecovery = false;
    autoMixLateWindowRecovery = false;
    autoMixPrerollStartMs = 0;
    autoMixAlignmentStableTicks = 0;
    autoMixControlSnapshotValid = false;
    for (int d = 0; d < kNumDecks; ++d)
    {
        const auto prefix = "deck" + juce::String (d + 1) + ".";
        autoMixOriginalPitch[d] = engine.params[prefix + "pitch"].get();
        autoMixOriginalRange[d] = engine.params[prefix + "range"].get();
    }
    engine.clearAutoMixAutomation();

    int deckIndices[kNumDecks] = { -1, -1 };
    bool deckLoaded[kNumDecks] = { false, false };
    bool deckPlaying[kNumDecks] = { false, false };
    for (int d = 0; d < kNumDecks; ++d)
    {
        const auto track = decks[d]->track();
        deckLoaded[d] = track != nullptr
            && decks[d]->engine.status.loaded.load (std::memory_order_acquire);
        deckPlaying[d] = decks[d]->engine.status.playing.load (std::memory_order_acquire);
        autoMixPlaybackObserved[d] = deckPlaying[d];
        if (deckLoaded[d]) deckIndices[d] = autoMixSequence.indexOf (track->path);
    }

    const auto startup = chooseAutoMixStartupPlan (deckIndices, deckLoaded, deckPlaying, autoMixSequence.size());
    autoMixActiveDeck = startup.activeDeck;
    autoMixTrackIndex = startup.activeIndex;
    bool foundCurrent = startup.activeIndex >= 0;

    // Preserve a playing non-crate track as an intro; the crate begins on the
    // opposite deck at item zero. It must not be mistaken for a crate position.
    if (! foundCurrent)
        for (int d = 0; d < kNumDecks; ++d)
            if (deckLoaded[d] && deckPlaying[d] && deckIndices[d] < 0)
            {
                autoMixActiveDeck = d;
                autoMixTrackIndex = -1;
                foundCurrent = true;
                break;
            }

    if (foundCurrent
        && decks[autoMixActiveDeck]->engine.status.reverse.load (std::memory_order_acquire))
    {
        toast.setText ("AutoMix needs the programme deck in forward transport.", juce::dontSendNotification);
        toastTicks = 180;
        return;
    }

    // AutoMix mixes its two decks with independent sample-accurate envelopes.
    // Keep the channel strips open, but do not seize or reposition the user's
    // physical crossfader or deck assignments.
    for (int d = 0; d < kNumDecks; ++d)
        engine.params["deck" + juce::String (d + 1) + ".fader"].setActual (1.0f);
    autoMixControlSnapshot.resize ((size_t) engine.params.size());
    for (int i = 0; i < engine.params.size(); ++i)
        autoMixControlSnapshot[(size_t) i] = engine.params.at (i).get();
    autoMixControlSnapshotValid = true;

    autoMixState.apply (AutoMixEvent::Arm);
    autoMixState.apply (AutoMixEvent::BeginPriming);

    if (! foundCurrent)
    {
        autoMixActiveDeck = 0;
        autoMixTrackIndex = -1;
        autoMixInitialLoad = true;
        autoMixPlaybackObserved[0] = false;
        decks[0]->loadFile (juce::File (autoMixSequence[0]));
    }
    else
    {
        if (! decks[autoMixActiveDeck]->engine.status.playing.load())
            decks[autoMixActiveDeck]->engine.post (Cmd::Play);
        autoMixPrimeNext();
    }

    autoMixPanel->setStatus ("PRIMING  /  " + crateName, true, false);
}

void MainComponent::autoMixPrimeNext()
{
    if (autoMixState.state() == AutoMixState::Handoff)
        autoMixState.apply (AutoMixEvent::BeginPriming);
    const auto handoff = makeAutoMixHandoffPlan (autoMixActiveDeck, autoMixTrackIndex,
                                                   autoMixSequence.size());
    if (! handoff.valid)
    {
        autoMixReleaseToManual (autoMixActiveDeck, false);
        autoMixState.apply (AutoMixEvent::Fail);
        autoMixPanel->setStatus ("FAULT  /  invalid crate sequence position", false, false);
        return;
    }
    autoMixOutgoingDeck = handoff.outgoingDeck;
    autoMixIncomingDeck = handoff.incomingDeck;
    autoMixTargetIndex = handoff.nextIndex;
    autoMixTransitionStarted = false;
    autoMixIncomingStarted = false;
    autoMixNextRequested = false;
    autoMixTempoMatched = false;
    autoMixPrerollStartMs = 0;
    autoMixAlignmentStableTicks = 0;
    if (! handoff.hasNext)
    {
        autoMixState.apply (AutoMixEvent::Stop);
        autoMixReleaseToManual (autoMixActiveDeck, false);
        autoMixPanel->setStatus ("END OF CRATE  /  programme continues", false, false);
        return;
    }
    const juce::File next (autoMixSequence[autoMixTargetIndex]);
    if (! next.existsAsFile())
    {
        autoMixReleaseToManual (autoMixActiveDeck, false);
        autoMixState.apply (AutoMixEvent::Fail);
        autoMixPanel->setStatus ("FAULT  /  playlist file missing", false, false);
        return;
    }

    // The user may have loaded the next crate item onto the spare deck before
    // pressing START. Adopt it; never reload/replace a correct preloaded track.
    const auto incomingTrack = decks[autoMixIncomingDeck]->track();
    const bool alreadyLoaded = incomingTrack != nullptr
        && incomingTrack->path == next.getFullPathName()
        && decks[autoMixIncomingDeck]->engine.status.loaded.load (std::memory_order_acquire);
    autoMixPlaybackObserved[autoMixIncomingDeck] = alreadyLoaded
        && decks[autoMixIncomingDeck]->engine.status.playing.load (std::memory_order_acquire);
    if (! alreadyLoaded)
        decks[autoMixIncomingDeck]->loadFile (next);
    autoMixPanel->setStatus ("PRIMING  /  " + next.getFileNameWithoutExtension(), true, false);
}

void MainComponent::tickAutoMix()
{
    if (autoMixPanel == nullptr) return;
    const auto state = autoMixState.state();
    if (state == AutoMixState::Off || state == AutoMixState::Stopped
        || state == AutoMixState::ManualTakeover || state == AutoMixState::Fault)
        return;

    // Play is posted to the audio thread. A stopped status immediately after
    // posting is not a user pause; acknowledge actual playback before watching
    // for a later stop/pause.
    for (int d = 0; d < kNumDecks; ++d)
        if (decks[d]->engine.status.playing.load (std::memory_order_acquire))
            autoMixPlaybackObserved[d] = true;

    // Only controls that alter the programme mix or deck performance take
    // control away from AutoMix. Headphone level/mix and PFL cue are monitor
    // controls; changing them must never interrupt the room programme.
    if (autoMixControlSnapshotValid)
    {
        for (int i = 0; i < engine.params.size(); ++i)
        {
            const auto& id = engine.params.at (i).id;
            const bool monitorOnly = id == "hp.vol" || id == "hp.mix"
                || id == "deck1.cue" || id == "deck2.cue";
            if (! monitorOnly
                && std::abs (engine.params.at (i).get() - autoMixControlSnapshot[(size_t) i]) > 1.0e-4f)
            {
                autoMixTakeover (id);
                return;
            }
        }
    }
    if (decks[0]->engine.status.touched.load (std::memory_order_acquire)
        || decks[1]->engine.status.touched.load (std::memory_order_acquire))
    {
        autoMixTakeover();
        return;
    }

    if (state == AutoMixState::Held) return;

    if (state == AutoMixState::Priming && ! autoMixInitialLoad
        && autoMixStoppedDeckIsManualPause (
            decks[autoMixActiveDeck]->engine.status.loaded.load (std::memory_order_acquire),
            decks[autoMixActiveDeck]->engine.status.playing.load (std::memory_order_acquire),
            decks[autoMixActiveDeck]->engine.status.ended.load (std::memory_order_acquire),
            autoMixPlaybackObserved[autoMixActiveDeck]))
    {
        autoMixTakeover();
        return;
    }
    if (state == AutoMixState::Mixing && autoMixTransitionStarted)
    {
        for (int d : { autoMixOutgoingDeck, autoMixIncomingDeck })
            if (autoMixStoppedDeckIsManualPause (
                    decks[d]->engine.status.loaded.load (std::memory_order_acquire),
                    decks[d]->engine.status.playing.load (std::memory_order_acquire),
                    decks[d]->engine.status.ended.load (std::memory_order_acquire),
                    autoMixPlaybackObserved[d]))
            {
                autoMixTakeover();
                return;
            }
    }

    if (state == AutoMixState::Priming)
    {
        if (autoMixInitialLoad)
        {
            auto& initial = *decks[autoMixActiveDeck];
            if (initial.loadStatus() == 0 && initial.engine.loadSettled())
            {
                const auto track = initial.track();
                if (track != nullptr && initial.engine.status.loaded.load (std::memory_order_acquire)
                    && track->path == autoMixSequence[0])
                {
                    initial.engine.post (Cmd::Play);
                    autoMixInitialLoad = false;
                    autoMixTrackIndex = 0;
                    autoMixPrimeNext();
                }
                else if (initial.statusText == "ERROR")
                {
                    autoMixReleaseToManual (autoMixActiveDeck, false);
                    autoMixState.apply (AutoMixEvent::Fail);
                    autoMixPanel->setStatus ("FAULT  /  first track could not load", false, false);
                }
            }
            return;
        }

        auto& incoming = *decks[autoMixIncomingDeck];
        if (incoming.loadStatus() == 0 && incoming.engine.loadSettled())
        {
            const auto track = incoming.track();
            if (track != nullptr && incoming.engine.status.loaded.load (std::memory_order_acquire)
                && autoMixTargetIndex >= 0 && track->path == autoMixSequence[autoMixTargetIndex])
            {
                const double gridOffset = incoming.engine.gridOffsetFrames.load (std::memory_order_acquire);
                const double trackFrames = incoming.engine.status.trackFrames.load (std::memory_order_acquire);
                if (incoming.engine.status.reverse.load (std::memory_order_acquire))
                {
                    autoMixReleaseToManual (autoMixActiveDeck, false);
                    autoMixState.apply (AutoMixEvent::Fail);
                    autoMixPanel->setStatus ("FAULT  /  incoming deck is in reverse; restore forward transport", false, false);
                    return;
                }
                if (! std::isfinite (gridOffset) || trackFrames <= 1.0
                    || gridOffset < 0.0 || gridOffset >= trackFrames - 1.0)
                {
                    autoMixReleaseToManual (autoMixActiveDeck, false);
                    autoMixState.apply (AutoMixEvent::Fail);
                    autoMixPanel->setStatus ("FAULT  /  incoming IN grid is outside the track", false, false);
                    return;
                }
                // Claim the exact crate item before doing any tempo work. A loaded,
                // validated track is now the scheduled incoming item; tempo matching
                // belongs to its playback/preroll lifecycle, not queue admission.
                autoMixState.apply (AutoMixEvent::IncomingReady);
                autoMixPanel->setStatus ("QUEUED  /  " + track->title + "  /  waiting for programme cue", true, false);
            }
            else if (incoming.statusText == "ERROR")
            {
                autoMixReleaseToManual (autoMixActiveDeck, false);
                autoMixState.apply (AutoMixEvent::Fail);
                autoMixPanel->setStatus ("FAULT  /  next track failed; current track retained", false, false);
            }
        }
        return;
    }

    if (state == AutoMixState::Ready)
    {
        auto& outgoing = decks[autoMixOutgoingDeck]->engine;
        const bool ended = outgoing.status.ended.load (std::memory_order_acquire);
        if (outgoing.status.reverse.load (std::memory_order_acquire))
        {
            autoMixTakeover();
            return;
        }
        if (autoMixStoppedDeckIsManualPause (
                outgoing.status.loaded.load (std::memory_order_acquire),
                outgoing.status.playing.load (std::memory_order_acquire),
                ended, autoMixPlaybackObserved[autoMixOutgoingDeck]))
        {
            autoMixTakeover();
            return;
        }
        if (outgoing.status.loopActive.load (std::memory_order_acquire)) return;

        // As soon as the next crate item is loaded and admitted, start its
        // silent/held platter preroll. Do not make queue progression depend on
        // the outgoing track's remaining-time calculation. The incoming deck
        // remains muted and pinned at IN until the sample-accurate transition
        // scheduler releases it; this is preparation, not an early audible mix.
        if (! autoMixIncomingStarted)
        {
            autoMixStartIncoming();
            return;
        }

        const double frames = outgoing.status.trackFrames.load (std::memory_order_relaxed);
        const double position = outgoing.status.pos.load (std::memory_order_relaxed);
        const double sr = outgoing.status.trackSR.load (std::memory_order_relaxed);
        const double speed = std::max (0.05, std::abs (outgoing.status.speed.load (std::memory_order_relaxed)));
        double bpm = outgoing.effectiveBpm();
        if (bpm < 20.0)
            bpm = outgoing.gridBpm.load (std::memory_order_acquire)
                * (1.0 + outgoing.pitch.load (std::memory_order_acquire));
        if (frames <= 0.0 || sr <= 0.0 || bpm < 20.0) return;
        auto& incoming = *decks[autoMixIncomingDeck];
        double incomingBpm = incoming.engine.effectiveBpm();
        if (incomingBpm < 20.0)
            incomingBpm = incoming.engine.gridBpm.load (std::memory_order_acquire)
                * (1.0 + incoming.engine.pitch.load (std::memory_order_acquire));
        const auto requestedTiming = calculateAutoMixTiming (autoMixDefinition, bpm, incomingBpm);
        const double incomingFrames = incoming.engine.status.trackFrames.load (std::memory_order_acquire);
        const double incomingCue = incoming.engine.gridOffsetFrames.load (std::memory_order_acquire);
        const double incomingSr = incoming.engine.status.trackSR.load (std::memory_order_acquire);
        const double incomingSpeed = std::max (0.05, std::abs (incoming.engine.status.speed.load (std::memory_order_acquire)));
        const double incomingRunway = incomingSr > 0.0 && incomingFrames > incomingCue
            ? (incomingFrames - incomingCue) / (incomingSr * incomingSpeed) : 0.0;
        const auto timing = fitAutoMixTimingToIncomingRunway (requestedTiming, incomingRunway);
        if (! timing.valid)
        {
            autoMixReleaseToManual (autoMixActiveDeck, false);
            autoMixState.apply (AutoMixEvent::Fail);
            autoMixPanel->setStatus ("FAULT  /  incoming track has insufficient playable runway after its IN cue", false, false);
            return;
        }
        const double remaining = std::max (0.0, (frames - position) / (sr * speed));
        if (incoming.engine.status.sourceFailure.load (std::memory_order_acquire))
        {
            autoMixReleaseToManual (autoMixActiveDeck, false);
            autoMixState.apply (AutoMixEvent::Fail);
            autoMixPanel->setStatus ("FAULT  /  incoming audio source failed; programme retained", false, false);
            return;
        }
        if (autoMixIncomingStarted
            && autoMixStoppedDeckIsManualPause (
                incoming.engine.status.loaded.load (std::memory_order_acquire),
                incoming.engine.status.playing.load (std::memory_order_acquire),
                incoming.engine.status.ended.load (std::memory_order_acquire),
                autoMixPlaybackObserved[autoMixIncomingDeck]))
        {
            autoMixTakeover();
            return;
        }

        if (autoMixIncomingStarted)
        {
            const double actualSpeed = incoming.engine.status.speed.load (std::memory_order_acquire);
            const double firstBeat = incoming.engine.gridOffsetFrames.load (std::memory_order_acquire);
            const double currentPosition = incoming.engine.status.pos.load (std::memory_order_acquire);
            const bool heldAtIN = incoming.engine.status.autoMixPositionHeld.load (std::memory_order_acquire);
            if (autoMixAlignmentStableTicks > 0
                && (! heldAtIN || std::abs (currentPosition - firstBeat) > 1.0))
            {
                autoMixTakeover();
                return;
            }
            const bool sourceReadyAtIN = incoming.engine.status.autoMixSourceReady.load (std::memory_order_acquire);

            // AutoMix does not tempo-sync decks or write pitch/range controls.
            // Each track keeps its own BPM and the user's existing pitch setting;
            // only the independent IN/OUT envelope durations follow each grid.
            // Mark this incoming deck's tempo decision complete once its source
            // is ready at IN, without changing playback speed.
            if (heldAtIN && sourceReadyAtIN && ! autoMixTempoMatched)
            {
                for (int i = 0; i < engine.params.size(); ++i)
                    autoMixControlSnapshot[(size_t) i] = engine.params.at (i).get();
                autoMixTempoMatched = true;
                autoMixAlignmentStableTicks = 0;
            }

            const double matchedTargetSpeed = 1.0 + incoming.engine.pitch.load (std::memory_order_acquire);
            const bool aligned = heldAtIN && sourceReadyAtIN
                && incoming.engine.status.playing.load (std::memory_order_acquire)
                && std::abs (actualSpeed - matchedTargetSpeed) <= 0.001
                && std::abs (currentPosition - firstBeat) <= 1.0;
            if (aligned)
            {
                ++autoMixAlignmentStableTicks;
                autoMixPrerollStartMs = 0;
            }
            else
            {
                autoMixAlignmentStableTicks = 0;
                const auto nowMs = juce::Time::getMillisecondCounter();
                if (autoMixPrerollStartMs != 0
                    && (std::uint32_t) (nowMs - autoMixPrerollStartMs) > 8000u)
                {
                    autoMixReleaseToManual (autoMixActiveDeck, false);
                    autoMixState.apply (AutoMixEvent::Fail);
                    autoMixPanel->setStatus ("FAULT  /  incoming platter did not reach stable IN speed", false, false);
                    return;
                }
            }
            if (autoMixAlignmentStableTicks >= 2)
            {
                const double scheduleLead = (double) engine.autoMixScheduleLeadSamples() / engine.getSampleRate();
                const auto window = evaluateAutoMixTransitionWindow (
                    remaining, outgoing.beatPosition(), bpm, autoMixDefinition.beatsPerBar,
                    scheduleLead, timing.outgoingSeconds);
                if (autoMixNextRequested || window.shouldBegin)
                    autoMixBeginTransition();
            }
        }
        return;
    }

    if (state == AutoMixState::Mixing && autoMixTransitionStarted)
    {
        auto& incoming = *decks[autoMixIncomingDeck];
        if (! engine.autoMixAutomationEnabled())
        {
            autoMixReleaseToManual (autoMixActiveDeck, false);
            autoMixState.apply (AutoMixEvent::Fail);
            autoMixTransitionStarted = false;
            autoMixPanel->setStatus ("FAULT  /  audio device changed; manual control restored", false, false);
            return;
        }
        if (incoming.engine.status.sourceFailure.load (std::memory_order_acquire))
        {
            incoming.engine.post (Cmd::Pause);
            autoMixReleaseToManual (autoMixActiveDeck, false);
            autoMixState.apply (AutoMixEvent::Fail);
            autoMixTransitionStarted = false;
            autoMixPanel->setStatus ("FAULT  /  incoming source failed during fade; programme retained", false, false);
            return;
        }
        if (engine.autoMixFadeFinished (autoMixOutgoingDeck)
            && engine.autoMixFadeFinished (autoMixIncomingDeck))
        {
            const double incomingSampleRate = incoming.engine.status.trackSR.load (std::memory_order_acquire);
            const double advancedFrames = incoming.engine.status.autoMixAdvancedFrames.load (std::memory_order_acquire);
            const bool releaseConsumed = incoming.engine.status.autoMixReleaseConsumed.load (std::memory_order_acquire)
                && ! incoming.engine.status.autoMixPositionHeld.load (std::memory_order_acquire);
            const bool sourceBackedPlayback = incoming.engine.status.loaded.load (std::memory_order_acquire)
                && incoming.engine.status.playing.load (std::memory_order_acquire)
                && ! incoming.engine.status.ended.load (std::memory_order_acquire)
                && std::isfinite (incomingSampleRate) && incomingSampleRate > 0.0
                && advancedFrames >= incomingSampleRate * 0.05; // require 50 ms of live, source-backed movement
            if (! releaseConsumed || ! sourceBackedPlayback)
            {
                // Keep the programme-ownership proof strict, but report which
                // lifecycle condition failed so short-track and source faults
                // can be distinguished without relying on hidden diagnostics.
                juce::String reason;
                if (! releaseConsumed) reason = "scheduled release was not consumed";
                else if (! incoming.engine.status.loaded.load (std::memory_order_acquire)) reason = "incoming deck is no longer loaded";
                else if (incoming.engine.status.ended.load (std::memory_order_acquire)) reason = "incoming track ended before handoff";
                else if (! incoming.engine.status.playing.load (std::memory_order_acquire)) reason = "incoming transport stopped before handoff";
                else if (! std::isfinite (incomingSampleRate) || incomingSampleRate <= 0.0) reason = "incoming track sample rate is invalid";
                else reason = "incoming source-backed movement was below 50 ms";
                const double advancedMs = std::isfinite (incomingSampleRate) && incomingSampleRate > 0.0
                    ? advancedFrames * 1000.0 / incomingSampleRate : 0.0;
                const juce::String diagnostic = reason + " / source movement "
                    + juce::String (advancedMs, 1) + " ms / release="
                    + (releaseConsumed ? "yes" : "no") + " / held="
                    + (incoming.engine.status.autoMixPositionHeld.load (std::memory_order_acquire) ? "yes" : "no")
                    + " / ended=" + (incoming.engine.status.ended.load (std::memory_order_acquire) ? "yes" : "no");
                incoming.engine.post (Cmd::Pause);
                autoMixReleaseToManual (autoMixActiveDeck, false);
                autoMixState.apply (AutoMixEvent::Fail);
                autoMixTransitionStarted = false;
                autoMixPanel->setStatus ("FAULT  /  " + reason + "; outgoing programme retained", false, false, diagnostic);
                return;
            }
            decks[autoMixOutgoingDeck]->engine.post (Cmd::Pause);
            autoMixActiveDeck = autoMixIncomingDeck;
            autoMixTrackIndex = autoMixTargetIndex;
            autoMixState.apply (AutoMixEvent::CompleteHandoff);
            autoMixTransitionStarted = false;
            autoMixPrimeNext();
        }
    }
}

void MainComponent::autoMixStartIncoming()
{
    if (autoMixState.state() != AutoMixState::Ready || autoMixIncomingStarted) return;
    auto& incoming = *decks[autoMixIncomingDeck];
    engine.armAutoMixMuted (autoMixIncomingDeck);
    const double trackFrames = incoming.engine.status.trackFrames.load (std::memory_order_acquire);
    const double firstBeat = juce::jlimit (0.0, std::max (0.0, trackFrames - 1.0),
        incoming.engine.gridOffsetFrames.load (std::memory_order_acquire));
    const bool seekQueued = incoming.engine.post (Cmd::Seek, 0, firstBeat);
    const bool primeQueued = seekQueued && incoming.engine.post (Cmd::AutoMixPrime);
    if (! primeQueued)
    {
        autoMixIncomingStarted = true;
        autoMixReleaseToManual (autoMixActiveDeck, false);
        const auto prefix = "deck" + juce::String (autoMixIncomingDeck + 1) + ".";
        engine.params[prefix + "pitch"].setActual (autoMixOriginalPitch[autoMixIncomingDeck]);
        engine.params[prefix + "range"].setActual (autoMixOriginalRange[autoMixIncomingDeck]);
        autoMixState.apply (AutoMixEvent::Fail);
        autoMixPanel->setStatus ("FAULT  /  incoming deck command queue rejected preroll", false, false);
        return;
    }
    autoMixPlaybackObserved[autoMixIncomingDeck] = false;
    autoMixIncomingStarted = true;
    autoMixPrerollStartMs = juce::Time::getMillisecondCounter();
    if (autoMixPrerollStartMs == 0) autoMixPrerollStartMs = 1;
    autoMixAlignmentStableTicks = 0;
    autoMixPanel->setStatus ("SPIN-UP  /  incoming deck held at IN point; verifying source audio", true, false);
}

void MainComponent::autoMixBeginTransition()
{
    if (autoMixState.state() != AutoMixState::Ready || autoMixTransitionStarted || ! autoMixIncomingStarted) return;
    auto& outgoing = *decks[autoMixOutgoingDeck];
    auto& incoming = *decks[autoMixIncomingDeck];
    double outBpm = outgoing.engine.effectiveBpm();
    if (outBpm < 20.0)
        outBpm = outgoing.engine.gridBpm.load (std::memory_order_acquire)
               * (1.0 + outgoing.engine.pitch.load (std::memory_order_acquire));
    // Keep the incoming track at its own tempo. AutoMix never calculates a
    // cross-deck pitch correction; IN timing uses the incoming deck's actual
    // grid BPM and its existing user-selected pitch, if any.
    double inBpm = incoming.engine.effectiveBpm();
    if (inBpm < 20.0)
        inBpm = incoming.engine.gridBpm.load (std::memory_order_acquire)
              * (1.0 + incoming.engine.pitch.load (std::memory_order_acquire));
    const auto requestedTiming = calculateAutoMixTiming (autoMixDefinition, outBpm, inBpm);
    const double incomingFrames = incoming.engine.status.trackFrames.load (std::memory_order_acquire);
    const double incomingCue = incoming.engine.gridOffsetFrames.load (std::memory_order_acquire);
    const double incomingSr = incoming.engine.status.trackSR.load (std::memory_order_acquire);
    const double incomingSpeed = std::max (0.05, std::abs (incoming.engine.status.speed.load (std::memory_order_acquire)));
    const double incomingRunway = incomingSr > 0.0 && incomingFrames > incomingCue
        ? (incomingFrames - incomingCue) / (incomingSr * incomingSpeed) : 0.0;
    const auto timing = fitAutoMixTimingToIncomingRunway (requestedTiming, incomingRunway);
    if (! timing.valid || engine.getSampleRate() <= 0.0)
    {
        autoMixReleaseToManual (autoMixActiveDeck, false);
        autoMixState.apply (AutoMixEvent::Fail);
        autoMixPanel->setStatus (requestedTiming.valid
            ? "FAULT  /  incoming track has insufficient playable runway after its IN cue"
            : "FAULT  /  BPM grid unavailable", false, false);
        return;
    }
    const bool shortTrackAdjusted = timing.outgoingSeconds + 1.0e-6 < requestedTiming.outgoingSeconds
        || timing.incomingSeconds + 1.0e-6 < requestedTiming.incomingSeconds;

    const double frames = outgoing.engine.status.trackFrames.load (std::memory_order_relaxed);
    const double position = outgoing.engine.status.pos.load (std::memory_order_relaxed);
    const double sr = outgoing.engine.status.trackSR.load (std::memory_order_relaxed);
    const double speed = std::max (0.05, std::abs (outgoing.engine.status.speed.load (std::memory_order_relaxed)));
    const double remaining = frames > position && sr > 0.0 ? (frames - position) / (sr * speed) : timing.outgoingSeconds;

    const bool outgoingEnded = outgoing.engine.status.ended.load (std::memory_order_acquire);
    double delaySeconds = 0.0;
    double outgoingSeconds = 0.05;
    if (! outgoingEnded)
    {
        const double scheduleLead = (double) engine.autoMixScheduleLeadSamples() / engine.getSampleRate();
        const auto window = evaluateAutoMixTransitionWindow (
            remaining, outgoing.engine.beatPosition(), outBpm, autoMixDefinition.beatsPerBar,
            scheduleLead, timing.outgoingSeconds);
        const auto schedulePlan = makeAutoMixSchedulePlan (window, timing.outgoingSeconds, remaining);
        if (! schedulePlan.valid)
        {
            autoMixPanel->setStatus ("FAULT  /  invalid OUT schedule; programme retained", false, false);
            autoMixReleaseToManual (autoMixActiveDeck, false);
            autoMixState.apply (AutoMixEvent::Fail);
            return;
        }
        delaySeconds = schedulePlan.delaySeconds;
        outgoingSeconds = schedulePlan.outgoingSeconds;
        autoMixLateWindowRecovery = schedulePlan.recoveredLateWindow;
    }
    const auto desiredStartSamples = (std::uint64_t) std::llround (delaySeconds * engine.getSampleRate());
    const auto scheduleLeadSamples = (std::uint64_t) engine.autoMixScheduleLeadSamples();
    const auto delaySamples = desiredStartSamples > scheduleLeadSamples
        ? desiredStartSamples - scheduleLeadSamples : 0;
    const auto outSamples = (std::uint64_t) std::max<long long> (1LL, std::llround (outgoingSeconds * engine.getSampleRate()));
    const auto inSamples = (std::uint64_t) std::max<long long> (1LL, std::llround (timing.incomingSeconds * engine.getSampleRate()));
    if (! engine.scheduleAutoMixTransition (autoMixOutgoingDeck, autoMixIncomingDeck,
                                             delaySamples, outSamples, inSamples))
    {
        autoMixReleaseToManual (autoMixActiveDeck, false);
        autoMixState.apply (AutoMixEvent::Fail);
        autoMixPanel->setStatus ("FAULT  /  transition schedule rejected", false, false);
        return;
    }
    autoMixNextRequested = false;
    autoMixTransitionStarted = true;
    autoMixState.apply (AutoMixEvent::BeginMix);
    if (shortTrackAdjusted)
        autoMixPanel->setStatus ("MIXING  /  SHORT TRACK SAFE FADE  /  OUT "
            + juce::String (outgoingSeconds, 1) + "s  /  IN "
            + juce::String (timing.incomingSeconds, 1) + "s", true, false);
    else
        autoMixPanel->setStatus (autoMixLateWindowRecovery
            ? "MIXING  /  phrase catch-up  /  OUT " + juce::String (autoMixDefinition.outgoingBars)
                + " bars  /  IN " + juce::String (autoMixDefinition.incomingBars) + " bars"
            : "MIXING  /  OUT " + juce::String (autoMixDefinition.outgoingBars)
                + " bars  /  IN " + juce::String (autoMixDefinition.incomingBars) + " bars", true, false);
}

void MainComponent::autoMixHoldOrResume()
{
    if (autoMixState.state() == AutoMixState::Held)
    {
        engine.setAutoMixHeld (false);
        autoMixHeld = false;
        autoMixState.apply (AutoMixEvent::Resume);
    }
    else
    {
        if (! autoMixState.apply (AutoMixEvent::Hold)) return;
        engine.setAutoMixHeld (true);
        autoMixHeld = true;
    }
    const auto s = autoMixState.state();
    autoMixPanel->setStatus (s == AutoMixState::Held ? "HELD  /  playback continues" :
                             s == AutoMixState::Ready ? "READY  /  next transition armed" : "MIXING  /  automation resumed",
                             true, autoMixHeld);
}

void MainComponent::autoMixReleaseToManual (int activeDeck, bool preserveTransition, const juce::String& changedParam)
{
    (void) activeDeck;
    (void) preserveTransition;
    autoMixControlSnapshotValid = false;
    const bool stoppingUnreleasedIncoming = autoMixIncomingStarted
        && (! autoMixTransitionStarted
            || decks[autoMixIncomingDeck]->engine.status.autoMixPositionHeld.load (std::memory_order_acquire));
    const int unreleasedIncomingDeck = autoMixIncomingDeck;
    if (stoppingUnreleasedIncoming)
        decks[unreleasedIncomingDeck]->engine.post (Cmd::Pause);
    autoMixIncomingStarted = false;
    autoMixPrerollStartMs = 0;
    autoMixAlignmentStableTicks = 0;
    for (int d = 0; d < kNumDecks; ++d)
    {
        const auto prefix = "deck" + juce::String (d + 1) + ".";
        const bool userChangedThisPitch = changedParam == prefix + "pitch" || changedParam == prefix + "range";
        // Never snap the live programme deck back to its old tempo: that
        // would create an audible speed discontinuity at STOP/TAKE OVER/end.
        // Restore only an inactive deck, unless the user explicitly changed it.
        const bool deckWillBeInactive = ! decks[d]->engine.status.playing.load (std::memory_order_acquire)
            || (stoppingUnreleasedIncoming && d == unreleasedIncomingDeck);
        if (! userChangedThisPitch && deckWillBeInactive)
        {
            engine.params[prefix + "pitch"].setActual (autoMixOriginalPitch[d]);
            engine.params[prefix + "range"].setActual (autoMixOriginalRange[d]);
        }
    }
    engine.releaseAutoMixToManual (changedParam);
}

void MainComponent::autoMixTakeover (const juce::String& changedParam)
{
    if (autoMixState.state() == AutoMixState::Off || autoMixState.state() == AutoMixState::Stopped
        || autoMixState.state() == AutoMixState::Fault || autoMixState.state() == AutoMixState::ManualTakeover)
        return;
    autoMixReleaseToManual (autoMixActiveDeck, autoMixTransitionStarted, changedParam);
    autoMixState.apply (AutoMixEvent::TakeOver);
    autoMixTransitionStarted = false;
    autoMixHeld = false;
    autoMixPanel->setStatus ("MANUAL TAKEOVER  /  automation released", false, false);
}

void MainComponent::autoMixNext()
{
    if (autoMixState.state() == AutoMixState::Ready)
    {
        autoMixNextRequested = true;
        autoMixStartIncoming();
    }
}

void MainComponent::autoMixStop()
{
    if (autoMixState.state() == AutoMixState::Off || autoMixState.state() == AutoMixState::Stopped)
        return;
    autoMixReleaseToManual (autoMixActiveDeck, autoMixTransitionStarted);
    autoMixState.apply (AutoMixEvent::Stop);
    autoMixTransitionStarted = false;
    autoMixHeld = false;
    autoMixPanel->setStatus ("STOPPED  /  decks continue under manual control", false, false);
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
    tickAutoMix();
    surface->tick();
    recBtn.setToggleState (engine.isRecording(), juce::dontSendNotification);
    const double rs = engine.recordedSeconds();
    recTime.setText (engine.isRecording() ? juce::String ((int) rs / 60).paddedLeft ('0', 2) + ":" + juce::String (std::fmod (rs, 60.0), 1).paddedLeft ('0', 4) : juce::String(), juce::dontSendNotification);
    const bool phoneReady = phoneController != nullptr && phoneController->isListening();
    const auto phoneStatus = ! phoneReady ? "PHONE OFFLINE"
        : phoneController->isPaired() ? "PHONE PAIRED"
        : phoneController->isConnected() ? "PHONE WAITING"
        : "PHONE PIN " + phoneController->pairingCode();
    midiLabel.setText ((midi.isLearning() ? "MIDI LEARN" : midi.openDeviceNames().isEmpty() ? "" : "MIDI: " + midi.openDeviceNames().joinIntoString (", "))
        + "  " + phoneStatus, juce::dontSendNotification);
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
        s << " | automixState=" << (int) autoMixState.state()
          << " index=" << autoMixTrackIndex << " target=" << autoMixTargetIndex
          << " active=" << autoMixActiveDeck << " out=" << autoMixOutgoingDeck << " in=" << autoMixIncomingDeck
          << " initialLoad=" << (int) autoMixInitialLoad << " incomingStarted=" << (int) autoMixIncomingStarted
          << " alignedTicks=" << autoMixAlignmentStableTicks
          << " transition=" << (int) autoMixTransitionStarted
          << " autoGainA=" << juce::String (engine.autoMixCurrentGain (0), 4)
          << " autoGainB=" << juce::String (engine.autoMixCurrentGain (1), 4)
          << " inHeld=" << (int) decks[autoMixIncomingDeck]->engine.status.autoMixPositionHeld.load()
          << " inSourceReady=" << (int) decks[autoMixIncomingDeck]->engine.status.autoMixSourceReady.load()
          << " inReleased=" << (int) decks[autoMixIncomingDeck]->engine.status.autoMixReleaseConsumed.load()
          << " inAdvanced=" << juce::String (decks[autoMixIncomingDeck]->engine.status.autoMixAdvancedFrames.load(), 0);
        s << " | xf=" << juce::String (engine.params["xf.pos"].get(), 3) << " fx1=" << (int) (engine.fx[0].on->get() > 0.5f) << " rec=" << (int) engine.isRecording() << "\n"; debugLog->writeText (s, false, false, nullptr); debugLog->flush();
    }
}

bool MainComponent::keyPressed (const juce::KeyPress& k)
{
    if (fieldMode && k == juce::KeyPress::escapeKey) { setFieldMode (false); return true; }
    return shortcuts.keyPressed (k);
}

void MainComponent::setFieldMode (bool enabled)
{
    fieldMode = enabled;
    for (auto& host : panelHosts) if (host != nullptr) host->setVisible (! fieldMode);
    if (livingField != nullptr) { livingField->setVisible (fieldMode); if (fieldMode) livingField->toFront (false); }
    fieldBtn.setButtonText (fieldMode ? "RETURN" : "FIELD");
    resized();
    repaint();
}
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
    fieldBtn.setBounds (head.removeFromRight (76).reduced (2));
    folderBtn.setBounds (head.removeFromRight (30).reduced (2)); recBtn.setBounds (head.removeFromRight (58).reduced (2)); recTime.setBounds (head.removeFromRight (70));
    head.removeFromLeft (190); midiLabel.setBounds (head.removeFromLeft (200)); statusLabel.setBounds (head.removeFromRight (460)); toast.setBounds (head);
    r.reduce (6, 6);
    if (livingField != nullptr) livingField->setBounds (r);

    if (! workspaceLayoutRestored)
    {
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
        const int autoMixWidth = juce::jlimit (330, 460, bottom.getWidth() / 3);
        panelHosts[8]->setBounds (bottom.removeFromLeft (bottom.getWidth() - autoMixWidth - gap));
        bottom.removeFromLeft (gap);
        panelHosts[9]->setBounds (bottom);
        workspaceLayoutRestored = true;
    }
    else
    {
        // Preserve free placement across Field toggles and window resizes.
        for (auto& host : panelHosts)
        {
            if (host == nullptr) continue;
            auto bounds = host->getBounds();
            bounds.setX (juce::jlimit (r.getX() - bounds.getWidth() + 48, r.getRight() - 48, bounds.getX()));
            bounds.setY (juce::jlimit (r.getY(), r.getBottom() - 25, bounds.getY()));
            host->setBounds (bounds);
        }
    }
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
    auto* r = s.createNewChildElement ("Routing"); r->setAttribute ("master", engine.masterPair.load()); r->setAttribute ("hp", engine.hpPair.load()); r->setAttribute ("mode", engine.hpRouting.load()); r->setAttribute ("layout", (int) engine.masterOutputLayout.load());
    s.createNewChildElement ("Midi")->setAttribute ("devices", midiDevices.joinIntoString ("\n"));
    s.createNewChildElement ("Rec")->setAttribute ("dir", recDir.getFullPathName());
    auto* workspace = s.createNewChildElement ("Workspace");
    workspace->setAttribute ("version", 1);
    for (int i = 0; i < 10; ++i)
    {
        if (panelHosts[i] == nullptr) continue;
        const auto bounds = panelHosts[i]->getBounds();
        auto* panel = workspace->createNewChildElement ("Panel");
        panel->setAttribute ("slot", i);
        panel->setAttribute ("x", bounds.getX()); panel->setAttribute ("y", bounds.getY());
        panel->setAttribute ("w", bounds.getWidth()); panel->setAttribute ("h", bounds.getHeight());
        panel->setAttribute ("collapsed", panelHosts[i]->isCollapsed());
        panel->setAttribute ("expandedHeight", panelHosts[i]->expandedHeightForState());
    }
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
    if (auto* r = st->getChildByName ("Routing")) { engine.masterPair = r->getIntAttribute ("master", 0); engine.hpPair = r->getIntAttribute ("hp", 1); engine.hpRouting = r->getIntAttribute ("mode", 1); engine.masterOutputLayout.store ((MasterOutputLayout) juce::jlimit (0, 2, r->getIntAttribute ("layout", 0)), std::memory_order_release); }
    if (auto* m = st->getChildByName ("Midi")) midiDevices = juce::StringArray::fromLines (m->getStringAttribute ("devices"));
    if (auto* r = st->getChildByName ("Rec")) { juce::File f (r->getStringAttribute ("dir")); if (f != juce::File()) recDir = f; }
    if (auto* workspace = st->getChildByName ("Workspace"))
    {
        int restoredPanels = 0;
        for (auto* panel : workspace->getChildWithTagNameIterator ("Panel"))
        {
            const int slot = panel->getIntAttribute ("slot", -1);
            if (slot < 0 || slot >= 10 || panelHosts[slot] == nullptr) continue;
            const int width = panel->getIntAttribute ("w", 0);
            const int height = panel->getIntAttribute ("h", 0);
            if (width < 180 || height < 25) continue;
            panelHosts[slot]->restoreWorkspaceState (
                { panel->getIntAttribute ("x"), panel->getIntAttribute ("y"), width, height },
                panel->getBoolAttribute ("collapsed"),
                panel->getIntAttribute ("expandedHeight", juce::jmax (100, height)));
            ++restoredPanels;
        }
        workspaceLayoutRestored = restoredPanels == 10;
    }
    if (auto* w = st->getChildByName ("Window")) pendingWindowState = w->getStringAttribute ("state");
}

void MainComponent::restoreWindow() { if (pendingWindowState.isNotEmpty() && setWindowState) setWindowState (pendingWindowState); }
}
