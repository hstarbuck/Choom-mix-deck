#include "FxPanel.h"

namespace choom::ui
{
static void paramLabels (int type, juce::String& a, juce::String& b)
{
    switch ((FxType) type)
    {
        case FxType::HPF: case FxType::LPF: a = "CUTOFF"; b = "RESO"; break;
        case FxType::Echo: a = "FEEDBACK"; b = "TIME"; break;
        case FxType::Delay: a = "FEEDBACK"; b = "TIME"; break;
        case FxType::Reverb: a = "ROOM"; b = "DAMP"; break;
        case FxType::Flanger: a = "FEEDBACK"; b = "RATE"; break;
        case FxType::Phaser: a = "FEEDBACK"; b = "RATE"; break;
        case FxType::Chorus: a = "DEPTH"; b = "RATE"; break;
        case FxType::BeatRepeat: a = "-"; b = "-"; break;
        case FxType::Noise: a = "COLOUR"; b = "RESO"; break;
        default: a = "-"; b = "-"; break;
    }
}

FxPanel::FxPanel (AudioEngine& e) : audio (e)
{
    for (int k = 0; k < 2; ++k)
    {
        auto& x = u[k]; auto& f = e.fx[k]; const auto col = Col::fx;
        for (int t = 0; t < (int) FxType::Count; ++t) x.type.addItem (fxName (t), t + 1);
        x.type.setSelectedId ((int) std::lround (f.type->get()) + 1, juce::dontSendNotification);
        auto* tp = f.type; x.type.onChange = [tp, &x] { tp->setActual ((float) (x.type.getSelectedId() - 1)); };
        for (int i = 0; i < 7; ++i) x.div.addItem (juce::String (kBeatDivNames[i]) + " beat", i + 1);
        x.div.setSelectedId ((int) std::lround (f.div->get()) + 1, juce::dontSendNotification);
        auto* dp = f.div; x.div.onChange = [dp, &x] { dp->setActual ((float) (x.div.getSelectedId() - 1)); };
        x.mix = std::make_unique<ParamSlider> (*f.mix, ParamSlider::Kind::Knob, col); x.mix->text = [] (float v) { return juce::String ((int) (v * 100)) + "% wet"; };
        x.p1 = std::make_unique<ParamSlider> (*f.p1, ParamSlider::Kind::Knob, col); x.p2 = std::make_unique<ParamSlider> (*f.p2, ParamSlider::Kind::Knob, col);
        x.on = std::make_unique<ParamToggle> (*f.on, "ON", Col::led); x.sync = std::make_unique<ParamToggle> (*f.sync, "SYNC", col);
        x.a1 = std::make_unique<ParamToggle> (*f.aA, "1", Col::deckA); x.a2 = std::make_unique<ParamToggle> (*f.aB, "2", Col::deckB); x.aM = std::make_unique<ParamToggle> (*f.aM, "M", Col::amber);
        for (auto* c : { (juce::Component*) &x.type, (juce::Component*) &x.div, (juce::Component*) x.mix.get(), (juce::Component*) x.p1.get(), (juce::Component*) x.p2.get(),
                         (juce::Component*) x.on.get(), (juce::Component*) x.sync.get(), (juce::Component*) x.a1.get(), (juce::Component*) x.a2.get(), (juce::Component*) x.aM.get(), (juce::Component*) &x.l1, (juce::Component*) &x.l2, (juce::Component*) &x.lw }) addAndMakeVisible (*c);
        x.lw.setText ("WET / DRY", juce::dontSendNotification);
        for (auto* l : { &x.l1, &x.l2, &x.lw }) { l->setJustificationType (juce::Justification::centred); l->setFont (choom::mkFont (choom::FO (10.0f, juce::Font::bold))); l->setInterceptsMouseClicks (false, false); }
    }
    startTimerHz (10);
}

void FxPanel::timerCallback()
{
    for (int k = 0; k < 2; ++k)
    {
        auto& x = u[k]; const int t = (int) std::lround (audio.fx[k].type->get());
        if (x.type.getSelectedId() != t + 1) x.type.setSelectedId (t + 1, juce::dontSendNotification);
        if (t != x.lastType) { x.lastType = t; juce::String a, b; paramLabels (t, a, b); x.l1.setText (a, juce::dontSendNotification); x.l2.setText (b, juce::dontSendNotification); }
        const bool tempoFx = t == (int) FxType::Echo || t == (int) FxType::Delay || t == (int) FxType::BeatRepeat || t == (int) FxType::Flanger || t == (int) FxType::Phaser || t == (int) FxType::Chorus;
        x.div.setEnabled (tempoFx); x.sync->setEnabled (tempoFx && t != (int) FxType::BeatRepeat);
    }
}

void FxPanel::paint (juce::Graphics& g)
{
    paintPanel (g, getLocalBounds().toFloat());
    for (int k = 0; k < 2; ++k)
    {
        g.setColour (juce::Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (u[k].area.toFloat(), 4.0f);
        drawCaption (g, { u[k].area.getX(), u[k].area.getY() + 2, 60, 14 }, "FX " + juce::String (k + 1), 11.0f, Col::fx);
        drawCaption (g, { u[k].area.getRight() - 96, u[k].area.getBottom() - 18, 94, 14 }, "ASSIGN", 9.5f);
    }
}

void FxPanel::resized()
{
    auto r = getLocalBounds().reduced (6);
    const int w = r.getWidth() / 2;
    for (int k = 0; k < 2; ++k)
    {
        auto a = (k == 0 ? r.removeFromLeft (w) : r).reduced (2, 0); u[k].area = a;
        auto b = a.reduced (6, 4); b.removeFromTop (16);
        auto head = b.removeFromTop (26); u[k].on->setBounds (head.removeFromRight (46).reduced (1)); u[k].type.setBounds (head.reduced (1));
        auto sel = b.removeFromTop (24); u[k].sync->setBounds (sel.removeFromRight (50).reduced (1)); u[k].div.setBounds (sel.reduced (1));
        auto bottom = b.removeFromBottom (22);
        u[k].aM->setBounds (bottom.removeFromRight (26).reduced (2, 1)); u[k].a2->setBounds (bottom.removeFromRight (26).reduced (2, 1)); u[k].a1->setBounds (bottom.removeFromRight (26).reduced (2, 1));
        const int kw = b.getWidth() / 3;
        auto c1 = b.removeFromLeft (kw), c2 = b.removeFromLeft (kw), c3 = b;
        u[k].mix->setBounds (c1.withTrimmedBottom (12)); u[k].p1->setBounds (c2.withTrimmedBottom (12)); u[k].p2->setBounds (c3.withTrimmedBottom (12));
        u[k].lw.setBounds (c1.removeFromBottom (12)); u[k].l1.setBounds (c2.removeFromBottom (12)); u[k].l2.setBounds (c3.removeFromBottom (12));
    }
}
}
