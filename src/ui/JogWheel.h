#pragma once
#include "LookAndFeel.h"
#include "../engine/DeckEngine.h"
#include "../engine/JogController.h"

namespace choom::ui
{
/** Platter. Inner surface = touch/scratch (position-following: hold to stop, drag to scrub at the hand's own speed).
    Outer chrome ring = pitch bend. Mouse wheel = fine nudge. The rotation shown is the true audio position (1.8 s per turn). */
class JogWheel : public juce::Component, private juce::Timer
{
public:
    JogWheel (DeckEngine& d, JogController& j, int deckIndex);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool hitTest (int x, int y) override;
    juce::String centreText;           // set by the deck panel (e.g. BPM)

private:
    void timerCallback() override { repaint(); }
    enum class Zone { None, Platter, Ring };
    double angleAt (juce::Point<float> p) const { auto c = getLocalBounds().toFloat().getCentre(); return std::atan2 ((double) (p.y - c.y), (double) (p.x - c.x)); }
    DeckEngine& deck; JogController& jog; const int idx;
    Zone zone = Zone::None; double lastAng = 0, lastT = 0, bendFilt = 0;
};
}
