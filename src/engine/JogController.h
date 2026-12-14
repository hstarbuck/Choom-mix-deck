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

    // Each input source owns its own touch state. Releasing one source cannot
    // cancel another source that is still holding the platter.
    void touch (bool down) // mouse / direct UI ownership
    {
        const juce::ScopedLock sl (lock);
        mouseTouched = down;
        updateTouchLocked();
    }

    void touchMidi (bool down) // explicit MIDI touch-button ownership
    {
        const juce::ScopedLock sl (lock);
        midiTouched = down;
        updateTouchLocked();
    }

    void touchAuto (bool down)
    {
        const juce::ScopedLock sl (lock);
        autoTouched = down;
        updateTouchLocked();
    }
    /** radians > 0 = clockwise = forwards. dt = seconds since the previous event (for the response curve). */
    void scratchDelta (double radians, double dt)
    {
        const juce::ScopedLock sl (lock);
        if (! (mouseTouched || midiTouched || autoTouched)) return;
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
    bool isTouched() const
    {
        const juce::ScopedLock sl (lock);
        return mouseTouched || midiTouched || autoTouched;
    }
private:
    void updateTouchLocked()
    {
        const bool nowTouched = mouseTouched || midiTouched || autoTouched;
        if (nowTouched == wasTouched) return;
        if (nowTouched)
        {
            offset = 0.0;
            deck.jogOffsetSec.store (0.0);
            deck.jogSerial.fetch_add (1);
        }
        deck.post (Cmd::JogTouch, nowTouched ? 1 : 0);
        wasTouched = nowTouched;
    }

    DeckEngine& deck;
    mutable juce::CriticalSection lock;
    double offset = 0.0;
    bool mouseTouched = false, midiTouched = false, autoTouched = false, wasTouched = false;
};
}
