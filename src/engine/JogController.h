#pragma once
#include "DeckEngine.h"

namespace choom
{
/** Turns hand movement (mouse, touch, MIDI jog ticks) into the platter messages the deck engine understands.
    Usable from any non-audio thread. Position-based scratching: while touched, the audio position follows the accumulated
    hand displacement, so holding the platter still stops the audio and moving it plays audio at exactly the hand's speed. */
class JogController
{
public:
    explicit JogController (DeckEngine& d) : deck (d) {}
    static constexpr double kSecondsPerRev = 1.8;          // 33 1/3 rpm
    static constexpr double kNominalRadPerSec = 3.4907;    // one 33 1/3 rpm revolution per 1.8 s

    void touch (bool down)
    {
        if (down) { offset = 0.0; deck.jogOffsetSec.store (0.0); deck.jogSerial.fetch_add (1); }
        deck.post (Cmd::JogTouch, down ? 1 : 0);
        touched = down;
    }
    /** radians > 0 = clockwise = forwards. dt = seconds since the previous event (for the response curve). */
    void scratchDelta (double radians, double dt)
    {
        if (! touched) return;
        const double sens = deck.settings.jogSensitivity.load(), curve = deck.settings.jogCurve.load();
        double gain = 1.0;
        if (dt > 1.0e-4 && curve != 1.0) gain = clampv (std::pow (std::abs (radians) / dt / kNominalRadPerSec, curve - 1.0), 0.25, 4.0);
        offset += radians / juce::MathConstants<double>::twoPi * kSecondsPerRev * sens * gain;
        deck.jogOffsetSec.store (offset);
        deck.jogSerial.fetch_add (1);
    }
    /** Pitch bend from rotating the platter's outer ring / jog wheel while the track plays. */
    void bendVelocity (double radPerSec)
    {
        const float g = deck.settings.bendGain.load();
        deck.bend.store ((float) clampv (radPerSec / kNominalRadPerSec * (double) g, -0.5, 0.5));
        deck.bendSerial.fetch_add (1);
    }
    bool isTouched() const { return touched; }
private:
    DeckEngine& deck;
    double offset = 0.0;
    bool touched = false;
};
}
