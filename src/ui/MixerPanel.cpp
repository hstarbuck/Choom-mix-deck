#include "MixerPanel.h"

namespace choom::ui
{
MixerPanel::MixerPanel (AudioEngine& e) : audio (e)
{
    for (int d = 0; d < kNumDecks; ++d)
    {
        auto& s = strips[d]; const juce::String p = "deck" + juce::String (d + 1) + ".";
        const auto acc = Col::deck (d);
        s.trim = std::make_unique<ParamSlider> (e.params[p + "trim"], ParamSlider::Kind::Knob, acc, true); s.trim->text = [] (float v) { return juce::String (v, 1) + " dB"; };
        s.hi = std::make_unique<ParamSlider> (e.params[p + "eqHigh"], ParamSlider::Kind::Knob, acc, true);
        s.mid = std::make_unique<ParamSlider> (e.params[p + "eqMid"], ParamSlider::Kind::Knob, acc, true);
        s.lo = std::make_unique<ParamSlider> (e.params[p + "eqLow"], ParamSlider::Kind::Knob, acc, true);
        for (auto* k : { s.hi.get(), s.mid.get(), s.lo.get() })
            k->text = [] (float v) { if (v < 0.02f) return juce::String ("KILL"); return juce::String (gainToDb (eqKnobToGain (v, false)), 1) + " dB"; };
        s.filter = std::make_unique<ParamSlider> (e.params[p + "filter"], ParamSlider::Kind::Knob, Col::fx, true);
        s.filter->text = [] (float v) { return v < 0.49f ? "LPF " + juce::String ((int) ((0.5f - v) * 200)) + "%" : v > 0.51f ? "HPF " + juce::String ((int) ((v - 0.5f) * 200)) + "%" : juce::String ("OFF"); };
        s.fader = std::make_unique<ParamSlider> (e.params[p + "fader"], ParamSlider::Kind::VFader, acc);
        s.fader->text = [] (float v) { return v <= 0.001f ? juce::String ("-inf") : juce::String (gainToDb (v * v), 1) + " dB"; };
        s.kHi = std::make_unique<ParamToggle> (e.params[p + "killHigh"], "K", Col::red); s.kMid = std::make_unique<ParamToggle> (e.params[p + "killMid"], "K", Col::red); s.kLo = std::make_unique<ParamToggle> (e.params[p + "killLow"], "K", Col::red);
        s.cue = std::make_unique<ParamToggle> (e.params[p + "cue"], "CUE", Col::amber);
        for (auto* c : { (juce::Component*) s.trim.get(), (juce::Component*) s.hi.get(), (juce::Component*) s.mid.get(), (juce::Component*) s.lo.get(), (juce::Component*) s.filter.get(), (juce::Component*) s.fader.get(),
                         (juce::Component*) s.kHi.get(), (juce::Component*) s.kMid.get(), (juce::Component*) s.kLo.get(), (juce::Component*) s.cue.get() }) addAndMakeVisible (*c);
        auto* xa = &e.params[p + "xassign"];
        juce::TextButton* xb[3] = { &s.xA, &s.xT, &s.xB };
        for (int i = 0; i < 3; ++i)
        {
            xb[i]->setColour (juce::TextButton::buttonOnColourId, acc); addAndMakeVisible (*xb[i]);
            const float val = i == 0 ? 0.0f : i == 1 ? 1.0f : 2.0f;
            xb[i]->onClick = [xa, val] { xa->setActual (val); };
        }
        s.meter = std::make_unique<LevelMeter> ([&e, d] { return e.chPeak[d].exchange (0.0f); }); addAndMakeVisible (*s.meter);
    }
    master = std::make_unique<ParamSlider> (e.params["master.gain"], ParamSlider::Kind::Knob, Col::text); master->text = [] (float v) { return juce::String (v, 1) + " dB"; };
    hpVol = std::make_unique<ParamSlider> (e.params["hp.vol"], ParamSlider::Kind::Knob, Col::amber); hpVol->text = [] (float v) { return juce::String (v, 1) + " dB"; };
    hpMix = std::make_unique<ParamSlider> (e.params["hp.mix"], ParamSlider::Kind::Knob, Col::amber); hpMix->text = [] (float v) { return v < 0.02f ? juce::String ("CUE") : v > 0.98f ? juce::String ("MASTER") : juce::String ((int) (v * 100)) + "% master"; };
    xfader = std::make_unique<ParamSlider> (e.params["xf.pos"], ParamSlider::Kind::HFader, Col::text); xfader->text = [] (float v) { return juce::String ((int) (v * 100)) + "%"; };
    xfSlope = std::make_unique<ParamSlider> (e.params["xf.slope"], ParamSlider::Kind::Knob, Col::text); xfSlope->text = [] (float v) { return "cut width " + juce::String ((int) ((1.0f - v) * 100)) + "%"; };
    xfRev = std::make_unique<ParamToggle> (e.params["xf.reverse"], "REV", Col::amber);
    for (auto* c : { (juce::Component*) master.get(), (juce::Component*) hpVol.get(), (juce::Component*) hpMix.get(), (juce::Component*) xfader.get(), (juce::Component*) xfSlope.get(), (juce::Component*) xfRev.get() }) addAndMakeVisible (*c);
    mL = std::make_unique<LevelMeter> ([&e] { return e.masterPeakL.exchange (0.0f); }); mR = std::make_unique<LevelMeter> ([&e] { return e.masterPeakR.exchange (0.0f); });
    addAndMakeVisible (*mL); addAndMakeVisible (*mR);
    for (int i = 0; i < 3; ++i)
    {
        curve[i].setColour (juce::TextButton::buttonOnColourId, Col::fx); addAndMakeVisible (curve[i]);
        auto* cp = &e.params["xf.curve"]; curve[i].onClick = [cp, i] { cp->setActual ((float) i); };
    }
    limLabel.setFont (choom::mkFont (choom::FO (10.0f, juce::Font::bold))); limLabel.setColour (juce::Label::textColourId, Col::dim); limLabel.setJustificationType (juce::Justification::centred); addAndMakeVisible (limLabel);
    startTimerHz (20);
}

void MixerPanel::timerCallback()
{
    for (int d = 0; d < kNumDecks; ++d)
    {
        const int a = (int) std::lround (audio.params["deck" + juce::String (d + 1) + ".xassign"].get());
        strips[d].xA.setToggleState (a == 0, juce::dontSendNotification); strips[d].xT.setToggleState (a == 1, juce::dontSendNotification); strips[d].xB.setToggleState (a == 2, juce::dontSendNotification);
    }
    const int c = (int) std::lround (audio.params["xf.curve"].get());
    for (int i = 0; i < 3; ++i) curve[i].setToggleState (c == i, juce::dontSendNotification);
    const float mg = audio.limiterMinGain();
    limLabel.setText (mg < 0.995f ? "LIMIT -" + juce::String (-gainToDb (mg), 1) + " dB" : "LIMITER", juce::dontSendNotification);
    limLabel.setColour (juce::Label::textColourId, mg < 0.995f ? Col::red : Col::dim);
}

void MixerPanel::paint (juce::Graphics& g)
{
    paintPanel (g, getLocalBounds().toFloat());
    for (int d = 0; d < kNumDecks; ++d)
    {
        auto a = strips[d].area; g.setColour (juce::Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (a.toFloat(), 4.0f);
        g.setColour (Col::deck (d)); g.fillRoundedRectangle ((float) a.getX() + 4, (float) a.getY() + 3, (float) a.getWidth() - 8, 3.0f, 1.5f);
        drawCaption (g, { a.getX(), a.getY() + 7, a.getWidth(), 14 }, "CH " + juce::String (d + 1), 11.0f, Col::deck (d));
    }
    g.setColour (juce::Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (masterArea.toFloat(), 4.0f); g.fillRoundedRectangle (xfArea.toFloat(), 4.0f);
    for (auto& [r, t] : captions) drawCaption (g, r, t, 8.5f);
    drawCaption (g, { masterArea.getX(), masterArea.getY() + 4, masterArea.getWidth(), 12 }, "MASTER");
    drawCaption (g, { xfArea.getX(), xfArea.getY() + 3, xfArea.getWidth(), 12 }, "CROSSFADER");
}

void MixerPanel::resized()
{
    captions.clear();
    auto r = getLocalBounds().reduced (6);
    auto xf = r.removeFromBottom (int (r.getHeight() * 0.20f)); xfArea = xf.reduced (0, 1);
    auto top = r.reduced (0, 2);
    auto mid = top.withSizeKeepingCentre (int (top.getWidth() * 0.19f), top.getHeight()); masterArea = mid;
    auto left = top.removeFromLeft ((top.getWidth() - mid.getWidth()) / 2); auto right = top.removeFromRight (left.getWidth());
    strips[0].area = left.reduced (2, 0); strips[1].area = right.reduced (2, 0);
    for (int d = 0; d < kNumDecks; ++d)
    {
        auto& s = strips[d]; auto a = s.area.reduced (4, 0); a.removeFromTop (22);
        auto btns = a.removeFromBottom (24); auto assign = a.removeFromBottom (22);
        s.cue->setBounds (btns.reduced (14, 0));
        s.xA.setBounds (assign.removeFromLeft (assign.getWidth() / 3).reduced (1)); s.xT.setBounds (assign.removeFromLeft (assign.getWidth() / 2).reduced (1)); s.xB.setBounds (assign.reduced (1));
        const int knobsW = int (a.getWidth() * 0.56f);
        auto knobs = a.removeFromLeft (knobsW); auto faderCol = a;
        const int kh = knobs.getHeight() / 5;
        auto place = [&] (ParamSlider& k, ParamToggle* kill, const char* cap) { auto row = knobs.removeFromTop (kh); if (kill) { kill->setBounds (row.removeFromRight (22).reduced (1, 8)); } auto kb = row.reduced (1); kb.removeFromBottom (0); k.setBounds (kb); captions.push_back ({ juce::Rectangle<int> (kb.getX(), kb.getBottom() - 9, kb.getWidth(), 10), cap }); };
        place (*s.trim, nullptr, "TRIM"); place (*s.hi, s.kHi.get(), "HI"); place (*s.mid, s.kMid.get(), "MID"); place (*s.lo, s.kLo.get(), "LOW"); place (*s.filter, nullptr, "FILTER  LPF - HPF");
        s.meter->setBounds (faderCol.removeFromLeft (14).reduced (0, 6)); s.fader->setBounds (faderCol);
    }
    {
        auto m = masterArea.reduced (4, 0); m.removeFromTop (16);
        auto knobs = m.removeFromBottom (int (m.getHeight() * 0.56f));
        auto meters = m.reduced (4, 4); const int w = meters.getWidth() / 2;
        mL->setBounds (meters.removeFromLeft (w).reduced (3, 0)); mR->setBounds (meters.reduced (3, 0));
        limLabel.setBounds (knobs.removeFromTop (14));
        const int kh = knobs.getHeight() / 3;
        auto k1 = knobs.removeFromTop (kh), k2 = knobs.removeFromTop (kh), k3 = knobs;
        master->setBounds (k1.reduced (8, 0)); hpVol->setBounds (k2.reduced (8, 0)); hpMix->setBounds (k3.reduced (8, 0));
        captions.push_back ({ juce::Rectangle<int> (k1.getX(), k1.getBottom() - 9, k1.getWidth(), 10), "MASTER" }); captions.push_back ({ juce::Rectangle<int> (k2.getX(), k2.getBottom() - 9, k2.getWidth(), 10), "HP LEVEL" }); captions.push_back ({ juce::Rectangle<int> (k3.getX(), k3.getBottom() - 9, k3.getWidth(), 10), "HP CUE / MST" });
    }
    {
        auto x = xfArea.reduced (6, 2); x.removeFromTop (12);
        auto bar = x.removeFromTop (int (x.getHeight() * 0.58f)); xfader->setBounds (bar);
        auto row = x;
        xfSlope->setBounds (row.removeFromRight (row.getHeight() + 6).reduced (2)); xfRev->setBounds (row.removeFromRight (44).reduced (1, 6));
        for (int i = 0; i < 3; ++i) curve[i].setBounds (row.removeFromLeft (row.getWidth() / (3 - i)).reduced (1, 4));
    }
}
}
