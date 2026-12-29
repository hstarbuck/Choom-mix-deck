#include "DeckPanel.h"
#include "../analysis/BpmAnalyzer.h"
#include "TrackDrag.h"

namespace choom::ui
{
// -------------------------------------------------------------------- hot cue pad
void HotCuePad::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.5f);
    const double h = dc.engine.status.hot[idx].load();
    const bool set = h >= 0;
    const auto c = dc.hotCueColour (idx);
    g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.translated (0, 1.5f), 4.0f);
    if (set)
    {
        g.setColour (c.withAlpha (held ? 0.5f : 0.3f)); g.fillRoundedRectangle (r.expanded (1.5f), 5.0f);
        g.setGradientFill (juce::ColourGradient (c.brighter (held ? 0.5f : 0.15f), r.getX(), r.getY(), c.darker (0.4f), r.getX(), r.getBottom(), false));
    }
    else g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2d33), r.getX(), r.getY(), juce::Colour (0xff17181c), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (set ? c.brighter (0.4f) : Col::edge); g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.setColour (set ? juce::Colours::black : Col::dim);
    g.setFont (choom::mkFont (choom::FO (13.0f, juce::Font::bold)));
    auto lbl = dc.hotCueLabel (idx);
    g.drawText (juce::String (idx + 1) + (lbl.isNotEmpty() ? "  " + lbl : ""), getLocalBounds().reduced (4, 0).removeFromTop (getHeight() / 2 + 5), juce::Justification::centredLeft, true);
    if (set)
    {
        const double sr = std::max (1.0, dc.engine.status.trackSR.load()); const double s = h / sr;
        g.setFont (choom::mkFont (choom::FO (10.5f, juce::Font::plain)));
        g.drawText (juce::String ((int) s / 60) + ":" + juce::String (std::fmod (s, 60.0), 1).paddedLeft ('0', 4), getLocalBounds().reduced (4, 0).removeFromBottom (getHeight() / 2), juce::Justification::centredLeft);
    }
}

void HotCuePad::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isShiftDown()) { dc.engine.post (Cmd::HotCueClear, idx); repaint(); return; }
    if (e.mods.isCtrlDown()) { dc.cycleHotCueColour (idx); repaint(); return; }
    held = true; dc.engine.post (Cmd::HotCueDown, idx); repaint();
}
void HotCuePad::mouseUp (const juce::MouseEvent&) { if (held) { held = false; dc.engine.post (Cmd::HotCueUp, idx); repaint(); } }
void HotCuePad::mouseDoubleClick (const juce::MouseEvent&)
{
    if (dc.engine.status.hot[idx].load() < 0) return;
    auto* w = new juce::AlertWindow ("Hot cue " + juce::String (idx + 1), "Label:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("label", dc.hotCueLabel (idx)); w->addButton ("OK", 1); w->addButton ("Cancel", 0);
    juce::Component::SafePointer<HotCuePad> sp (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([sp, w] (int r) { if (r == 1 && sp) { sp->dc.setHotCueLabel (sp->idx, w->getTextEditorContents ("label")); sp->repaint(); } }), true);
}

// -------------------------------------------------------------------- knob with caption
SettingKnob::SettingKnob (const juce::String& cap, double lo, double hi, double def, juce::Colour accent, std::function<void (double)> set, std::function<juce::String (double)> fmt) : caption (cap)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    s.setRange (lo, hi, 0.0); s.setValue (def, juce::dontSendNotification); s.setDoubleClickReturnValue (true, def);
    s.setColour (juce::Slider::rotarySliderFillColourId, accent); s.setPopupDisplayEnabled (true, true, nullptr);
    if (fmt) s.textFromValueFunction = fmt;
    s.onValueChange = [this, set] { set (s.getValue()); };
    addAndMakeVisible (s);
}

// -------------------------------------------------------------------- deck panel
void DeckPanel::mouseDown (const juce::MouseEvent& e)
{
    const auto local = e.getEventRelativeTo (this).getPosition();
    if (bpmLabel.getBounds().contains (local)) dc.tapTempo();
    dragTrackPath.clear();
    dragStarted = false;
    if (title.getBounds().contains (local))
        if (auto track = dc.track()) dragTrackPath = track->path;
}

void DeckPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (dragTrackPath.isEmpty() || dragStarted || e.getDistanceFromDragStart() < 6) return;
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        juce::StringArray paths;
        paths.add (dragTrackPath);
        container->startDragging (makeTrackDragDescription (paths), this);
        dragStarted = true;
    }
}

void DeckPanel::mouseUp (const juce::MouseEvent&)
{
    dragTrackPath.clear();
    dragStarted = false;
}

static juce::String fmtTime (double s, bool neg = false)
{
    if (s < 0) s = 0; const int m = (int) s / 60; const double sec = s - m * 60;
    return juce::String (neg ? "-" : "") + juce::String (m).paddedLeft ('0', 2) + ":" + juce::String (sec, 1).paddedLeft ('0', 4);
}

DeckPanel::DeckPanel (DeckController& d, AudioEngine& e)
    : jogWheel (d.engine, d.jog, d.index), dc (d), eng (d.engine), audio (e), idx (d.index), accent (Col::deck (d.index))
{
    const juce::String p = "deck" + juce::String (idx + 1) + ".";
    for (auto* l : { &title, &artist, &keyLabel, &bpmLabel, &elapsed, &remaining, &pitchText, &status }) { addAndMakeVisible (*l); l->setInterceptsMouseClicks (false, false); }
    title.setFont (choom::mkFont (choom::FO (17.0f, juce::Font::bold))); title.setColour (juce::Label::textColourId, Col::text);
    artist.setFont (choom::mkFont (choom::FO (13.0f))); artist.setColour (juce::Label::textColourId, Col::dim);
    keyLabel.setJustificationType (juce::Justification::centred); keyLabel.setFont (choom::mkFont (choom::FO (15.0f, juce::Font::bold))); keyLabel.setColour (juce::Label::textColourId, Col::amber);
    bpmLabel.setJustificationType (juce::Justification::centredRight); bpmLabel.setFont (choom::mkFont (choom::FO (26.0f, juce::Font::bold))); bpmLabel.setColour (juce::Label::textColourId, accent);
    elapsed.setFont (choom::mkFont (choom::FO (22.0f, juce::Font::bold))); elapsed.setColour (juce::Label::textColourId, Col::text);
    remaining.setFont (choom::mkFont (choom::FO (15.0f))); remaining.setColour (juce::Label::textColourId, Col::dim); remaining.setJustificationType (juce::Justification::centredRight);
    pitchText.setJustificationType (juce::Justification::centred); pitchText.setFont (choom::mkFont (choom::FO (13.0f, juce::Font::bold))); pitchText.setColour (juce::Label::textColourId, Col::text);
    status.setFont (choom::mkFont (choom::FO (12.0f, juce::Font::bold))); status.setColour (juce::Label::textColourId, Col::amber);

    addAndMakeVisible (jogWheel);

    for (auto* b : { &cueBtn, &revBtn, &brakeBtn }) addAndMakeVisible (*b);
    cueBtn.setButtonText ("CUE"); revBtn.setButtonText ("REV"); brakeBtn.setButtonText ("BRAKE");
    cueBtn.setColour (juce::TextButton::buttonOnColourId, Col::amber); revBtn.setColour (juce::TextButton::buttonOnColourId, Col::amber); brakeBtn.setColour (juce::TextButton::buttonOnColourId, Col::red);
    cueBtn.onHold = [this] (bool dn) { eng.post (dn ? Cmd::CueDown : Cmd::CueUp); };
    revBtn.onHold = [this] (bool dn) { eng.post (Cmd::ReverseHold, dn ? 1 : 0); };
    brakeBtn.onHold = [this] (bool dn) { eng.post (Cmd::Brake, dn ? 1 : 0); };
    playBtn.setColour (juce::TextButton::buttonOnColourId, Col::led); addAndMakeVisible (playBtn);
    playBtn.onClick = [this] { eng.post (Cmd::TogglePlay); };
    syncBtn.onClick = [this] { dc.syncTempo(); }; addAndMakeVisible (syncBtn);
    quantBtn.setClickingTogglesState (true); quantBtn.setColour (juce::TextButton::buttonOnColourId, Col::led);
    quantBtn.onClick = [this] { eng.settings.quantize = quantBtn.getToggleState(); }; addAndMakeVisible (quantBtn);
    rangeBtn.setColour (juce::TextButton::buttonOnColourId, accent);
    rangeBtn.onClick = [this, p] { auto& r = audio.params[p + "range"]; r.setActual (std::fmod (r.get() + 1.0f, 4.0f)); };
    addAndMakeVisible (rangeBtn);

    pitch = std::make_unique<ParamSlider> (audio.params[p + "pitch"], ParamSlider::Kind::VFader, accent, true, true);
    pitch->text = [] (float v) { return juce::String (v * 100.0f, 0) + "%"; };
    addAndMakeVisible (*pitch);

    for (int i = 0; i < kNumHotCues; ++i) { pads.push_back (std::make_unique<HotCuePad> (dc, i)); addAndMakeVisible (*pads.back()); }

    static const char* names[6] = { "1/2", "1", "2", "4", "8", "16" }; static const double beats[6] = { 0.5, 1, 2, 4, 8, 16 };
    for (int i = 0; i < 6; ++i)
    {
        loopBtns[i].setButtonText (names[i]); loopBtns[i].setColour (juce::TextButton::buttonOnColourId, Col::led); addAndMakeVisible (loopBtns[i]);
        const double b = beats[i]; loopBtns[i].onClick = [this, b] { dc.toggleAutoLoop (b); };
    }
    loopIn.onClick = [this] { eng.post (Cmd::LoopIn); }; loopOut.onClick = [this] { eng.post (Cmd::LoopOut); }; reloop.onClick = [this] { eng.post (Cmd::LoopToggle); };
    loopHalf.onClick = [this] { eng.post (Cmd::LoopHalve); }; loopDouble.onClick = [this] { eng.post (Cmd::LoopDouble); };
    for (auto* b : { &loopIn, &loopOut, &reloop, &loopHalf, &loopDouble }) addAndMakeVisible (*b);
    reloop.setColour (juce::TextButton::buttonOnColourId, Col::led);

    memSet.onClick = [this] { dc.addMemoryCue(); }; memPrev.onClick = [this] { dc.gotoMemoryCue (-1); }; memNext.onClick = [this] { dc.gotoMemoryCue (1); };
    gridL.onClick = [this] { dc.nudgeGrid (-5.0); }; gridR.onClick = [this] { dc.nudgeGrid (5.0); };
    bpmHalf.onClick = [this] { dc.scaleBpm (0.5); }; bpmDouble.onClick = [this] { dc.scaleBpm (2.0); };
    gridSet.onClick = [this] { dc.setGridToCurrentPosition(); };

    for (auto* b : { &memSet, &memPrev, &memNext, &gridL, &gridR, &bpmHalf, &bpmDouble, &gridSet, &bendDown, &bendUp }) addAndMakeVisible (*b);
    auto bendHold = [this] (juce::TextButton& b, float dir)
    {   // momentary pitch-bend buttons
        b.onStateChange = [this, &b, dir] { eng.bend.store (b.isDown() ? dir * 0.08f : 0.0f); eng.bendSerial.fetch_add (1); };
    };
    bendHold (bendDown, -1.0f); bendHold (bendUp, 1.0f);

    sensKnob = std::make_unique<SettingKnob> ("SENS", 0.25, 3.0, 1.0, accent, [this] (double v) { eng.settings.jogSensitivity = (float) v; }, [] (double v) { return juce::String (v, 2) + "x"; });
    inertiaKnob = std::make_unique<SettingKnob> ("INERTIA", 0.0, 1.0, 0.25, accent, [this] (double v) { eng.settings.inertia = (float) v; }, [] (double v) { return juce::String ((int) (v * 100)) + "%"; });
    brakeKnob = std::make_unique<SettingKnob> ("BRAKE", 0.1, 4.0, 0.6, accent, [this] (double v) { eng.settings.brakeTime = (float) v; }, [] (double v) { return juce::String (v, 1) + " s"; });
    for (auto* k : { sensKnob.get(), inertiaKnob.get(), brakeKnob.get() }) addAndMakeVisible (*k);
    vinylBtn.setClickingTogglesState (true); vinylBtn.setColour (juce::TextButton::buttonOnColourId, accent);
    vinylBtn.onClick = [this] { eng.settings.vinylBrake = vinylBtn.getToggleState(); }; addAndMakeVisible (vinylBtn);
    startTimerHz (30);
}

void DeckPanel::timerCallback()
{
    refreshTexts();
    repaint (sectionInfo);
}

void DeckPanel::refreshTexts()
{
    const bool loaded = eng.status.loaded.load();
    const double sr = std::max (1.0, eng.status.trackSR.load());
    const double pos = eng.status.pos.load() / sr, len = eng.status.trackFrames.load() / sr;
    const int loadState = dc.loadStatus();
    if (loadState != 0) { status.setText (loadState == 1 ? "DECODING..." : "ANALYSING BPM / KEY...", juce::dontSendNotification); title.setText (dc.statusText, juce::dontSendNotification); }
    else status.setText ({}, juce::dontSendNotification);
    if (loaded && loadState == 0)
    {
        auto t = dc.track();
        if (t) { title.setText (t->title, juce::dontSendNotification); artist.setText (t->artist.isEmpty() ? "-" : t->artist, juce::dontSendNotification); keyLabel.setText (KeyAnalyzer::camelot (t->analysis.key) + "  " + KeyAnalyzer::name (t->analysis.key), juce::dontSendNotification); }
        elapsed.setText (fmtTime (pos), juce::dontSendNotification); remaining.setText (fmtTime (len - pos, true), juce::dontSendNotification);
    }
    else if (loadState == 0) { title.setText ("DECK " + juce::String::charToString ((juce::juce_wchar) ('A' + idx)) + " - drop a track here", juce::dontSendNotification); artist.setText ({}, juce::dontSendNotification); keyLabel.setText ({}, juce::dontSendNotification); elapsed.setText ("--:--.-", juce::dontSendNotification); remaining.setText ({}, juce::dontSendNotification); }
    const double eff = eng.effectiveBpm(), base = eng.gridBpm.load();
    bpmLabel.setText (base > 1 ? juce::String (eff, 2) : "---", juce::dontSendNotification);
    jogWheel.centreText = base > 1 ? juce::String (eff, 1) : "";
    const float rng = std::array<float, 4> { 0.06f, 0.10f, 0.16f, 0.50f }[(size_t) clampv ((int) std::lround (audio.params["deck" + juce::String (idx + 1) + ".range"].get()), 0, 3)];
    rangeBtn.setButtonText ("+/-" + juce::String ((int) std::lround (rng * 100)) + "%");
    pitchText.setText ((eng.pitch.load() >= 0 ? "+" : "") + juce::String (eng.pitch.load() * 100.0f, 2) + "%", juce::dontSendNotification);
    playBtn.setToggleState (eng.status.playing.load(), juce::dontSendNotification);
    cueBtn.setToggleState (eng.status.cuePreview.load(), juce::dontSendNotification);
    revBtn.setToggleState (eng.status.reverse.load(), juce::dontSendNotification);
    const bool la = eng.status.loopActive.load();
    reloop.setToggleState (la, juce::dontSendNotification);
    const double lb = eng.status.loopOut.load() > 0 && eng.framesPerBeat() > 0 ? (eng.status.loopOut.load() - eng.status.loopIn.load()) / eng.framesPerBeat() : 0;
    static const double beats[6] = { 0.5, 1, 2, 4, 8, 16 };
    for (int i = 0; i < 6; ++i) loopBtns[i].setToggleState (la && std::abs (lb - beats[i]) < 0.02, juce::dontSendNotification);
    quantBtn.setToggleState (eng.settings.quantize.load(), juce::dontSendNotification);
    memSet.setButtonText ("MEM " + juce::String (dc.numMemoryCues()));
    for (auto& pd : pads) pd->repaint();
}

void DeckPanel::paint (juce::Graphics& g)
{
    paintPanel (g, getLocalBounds().toFloat());
    g.setColour (accent.withAlpha (hover ? 0.9f : 0.35f)); g.fillRoundedRectangle (0, 6, 4, 46, 2.0f);
    if (hover) { g.setColour (accent.withAlpha (0.2f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f); }
    for (auto r : { sectionHot, sectionLoop, sectionJog })
    { g.setColour (juce::Colours::black.withAlpha (0.28f)); g.fillRoundedRectangle (r.toFloat(), 4.0f); }
    { auto a = sectionHot;  drawCaption (g, a.removeFromTop (14), "HOT CUES"); }
    { auto a = sectionLoop; drawCaption (g, a.removeFromTop (14), "LOOP  /  MEMORY  /  GRID"); }
    { auto a = sectionJog;  drawCaption (g, a.removeFromTop (14), "JOG ADJUST"); }
}

void DeckPanel::resized()
{
    auto r = getLocalBounds().reduced (8);
    auto top = r.removeFromTop (54); sectionInfo = top;
    {
        auto left = top.removeFromLeft (int (top.getWidth() * 0.50f)); title.setBounds (left.removeFromTop (28).withTrimmedLeft (8)); artist.setBounds (left.withTrimmedLeft (8));
        status.setBounds (left.withTrimmedLeft (8).translated (0, 0));
        auto mid = top.removeFromLeft (int (top.getWidth() * 0.22f)); keyLabel.setBounds (mid);
        auto right = top; bpmLabel.setBounds (right.removeFromTop (30)); elapsed.setBounds (right.removeFromLeft (right.getWidth() / 2)); remaining.setBounds (right);
    }
    r.removeFromTop (4);
    auto leftCol = r.removeFromLeft (int (r.getWidth() * 0.585f));
    auto pitchCol = r.removeFromRight (62);
    auto ctrlCol = r;
    // platter + transport
    auto transport = leftCol.removeFromBottom (64);
    auto jogAdj = leftCol.removeFromBottom (74); sectionJog = jogAdj.reduced (0, 1);
    const int side = std::min (leftCol.getWidth(), leftCol.getHeight());
    jogWheel.setBounds (leftCol.withSizeKeepingCentre (side, side));
    {
        auto j = sectionJog.reduced (6, 2); j.removeFromTop (12);
        const int kw = j.getWidth() / 4;
        sensKnob->setBounds (j.removeFromLeft (kw)); inertiaKnob->setBounds (j.removeFromLeft (kw)); brakeKnob->setBounds (j.removeFromLeft (kw)); vinylBtn.setBounds (j.reduced (2, 8));
    }
    {
        auto t = transport.reduced (2, 4); const int w = t.getWidth();
        cueBtn.setBounds (t.removeFromLeft (w * 28 / 100).reduced (3));
        playBtn.setBounds (t.removeFromLeft (w * 28 / 100).reduced (3));
        auto s = t; const int h = s.getHeight() / 2;
        auto row1 = s.removeFromTop (h), row2 = s;
        syncBtn.setBounds (row1.removeFromLeft (row1.getWidth() / 2).reduced (2)); quantBtn.setBounds (row1.reduced (2));
        revBtn.setBounds (row2.removeFromLeft (row2.getWidth() / 2).reduced (2)); brakeBtn.setBounds (row2.reduced (2));
    }
    // pitch column
    {
        auto p = pitchCol; rangeBtn.setBounds (p.removeFromTop (26).reduced (1)); pitchText.setBounds (p.removeFromTop (20));
        auto bb = p.removeFromBottom (30); bendDown.setBounds (bb.removeFromLeft (bb.getWidth() / 2).reduced (1)); bendUp.setBounds (bb.reduced (1));
        pitch->setBounds (p);
    }
    // control column: hot cues, loops, memory, grid
    {
        auto c = ctrlCol.reduced (0, 0);
        sectionHot = c.removeFromTop (int (c.getHeight() * 0.40f)).reduced (0, 1);
        auto hot = sectionHot.reduced (4, 2); hot.removeFromTop (12);
        const int pw = hot.getWidth() / 2, ph = hot.getHeight() / 4;
        for (int i = 0; i < 8; ++i) pads[(size_t) i]->setBounds (hot.getX() + (i % 2) * pw, hot.getY() + (i / 2) * ph, pw, ph);
        sectionLoop = c.reduced (0, 1);
        auto l = sectionLoop.reduced (4, 2); l.removeFromTop (12);
        const int rowH = l.getHeight() / 6;
        auto row = [&] { return l.removeFromTop (rowH); };
        auto r1 = row(); for (int i = 0; i < 3; ++i) loopBtns[i].setBounds (r1.removeFromLeft (r1.getWidth() / (3 - i)).reduced (1));
        auto r2 = row(); for (int i = 3; i < 6; ++i) loopBtns[i].setBounds (r2.removeFromLeft (r2.getWidth() / (6 - i)).reduced (1));
        auto r3 = row(); loopIn.setBounds (r3.removeFromLeft (r3.getWidth() / 3).reduced (1)); loopOut.setBounds (r3.removeFromLeft (r3.getWidth() / 2).reduced (1)); reloop.setBounds (r3.reduced (1));
        auto r4 = row(); loopHalf.setBounds (r4.removeFromLeft (r4.getWidth() / 2).reduced (1)); loopDouble.setBounds (r4.reduced (1));
        auto r5 = row(); memSet.setBounds (r5.removeFromLeft (r5.getWidth() / 2).reduced (1)); memPrev.setBounds (r5.removeFromLeft (r5.getWidth() / 2).reduced (1)); memNext.setBounds (r5.reduced (1));
        auto r6 = row(); gridL.setBounds (r6.removeFromLeft (r6.getWidth() / 5).reduced (1)); gridR.setBounds (r6.removeFromLeft (r6.getWidth() / 4).reduced (1)); bpmHalf.setBounds (r6.removeFromLeft (r6.getWidth() / 3).reduced (1)); bpmDouble.setBounds (r6.removeFromLeft (r6.getWidth() / 2).reduced (1)); gridSet.setBounds (r6.reduced (1));
    }
}
}
