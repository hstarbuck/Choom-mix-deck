#include "JogWheel.h"

namespace choom::ui
{
JogWheel::JogWheel (DeckEngine& d, JogController& j, int i) : deck (d), jog (j), idx (i)
{ setOpaque (false); startTimerHz (60); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

bool JogWheel::hitTest (int x, int y)
{
    const auto c = getLocalBounds().toFloat().getCentre(); const float R = std::min (getWidth(), getHeight()) * 0.5f;
    return std::hypot ((float) x - c.x, (float) y - c.y) <= R;
}

void JogWheel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre(); const float R = std::min (b.getWidth(), b.getHeight()) * 0.5f - 2.0f;
    const auto accent = Col::deck (idx);
    const bool touched = deck.status.touched.load();
    const double sr = deck.status.trackSR.load(), pos = deck.status.pos.load(), spd = deck.status.speed.load();
    const float ang = (float) (pos / sr / JogController::kSecondsPerRev * juce::MathConstants<double>::twoPi);

    // base / shadow
    g.setColour (juce::Colours::black.withAlpha (0.65f)); g.fillEllipse (c.x - R - 3, c.y - R + 3, 2 * R + 6, 2 * R + 6);
    // outer bend ring (chrome with ridges that rotate with the audio)
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6b7079), c.x - R, c.y - R, juce::Colour (0xff1b1c20), c.x + R, c.y + R, false));
    g.fillEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    for (int i = 0; i < 90; ++i)
    {
        const float a = ang + i * juce::MathConstants<float>::twoPi / 90.0f;
        g.drawLine (c.x + std::cos (a) * R * 0.76f, c.y + std::sin (a) * R * 0.76f, c.x + std::cos (a) * R * 0.99f, c.y + std::sin (a) * R * 0.99f, 1.0f);
    }
    g.setColour (juce::Colours::black); g.drawEllipse (c.x - R, c.y - R, 2 * R, 2 * R, 1.5f);
    if (zone == Zone::Ring) { g.setColour (accent.withAlpha (0.55f)); g.drawEllipse (c.x - R + 2, c.y - R + 2, 2 * R - 4, 2 * R - 4, 3.0f); }

    // platter
    const float Rp = R * 0.74f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (touched ? 0xff2d3138 : 0xff1c1e22), c.x - Rp, c.y - Rp, juce::Colour (0xff060607), c.x + Rp, c.y + Rp, false));
    g.fillEllipse (c.x - Rp, c.y - Rp, 2 * Rp, 2 * Rp);
    g.setColour (touched ? accent : juce::Colour (0xff3a3e46)); g.drawEllipse (c.x - Rp, c.y - Rp, 2 * Rp, 2 * Rp, touched ? 3.0f : 1.5f);
    // vinyl grooves
    for (float rr = Rp * 0.46f; rr < Rp * 0.96f; rr += 3.2f)
    { g.setColour (juce::Colours::white.withAlpha ((((int) (rr * 10)) % 3 == 0) ? 0.07f : 0.03f)); g.drawEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr, 0.6f); }
    // strobe dots
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    for (int i = 0; i < 60; ++i) { const float a = ang + i * juce::MathConstants<float>::twoPi / 60.0f; const float rr = Rp * 0.93f; g.fillEllipse (c.x + std::cos (a) * rr - 1.4f, c.y + std::sin (a) * rr - 1.4f, 2.8f, 2.8f); }
    // light-catching sweep (static, gives the glossy feel)
    juce::Path sweep; sweep.addPieSegment (c.x - Rp, c.y - Rp, 2 * Rp, 2 * Rp, -0.9f, -0.35f, 0.0f);
    g.setColour (juce::Colours::white.withAlpha (0.04f)); g.fillPath (sweep);
    sweep.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi, c.x, c.y)); g.fillPath (sweep);

    // slipmat / label
    const float Rl = Rp * 0.50f;
    g.setGradientFill (juce::ColourGradient (accent.darker (0.7f), c.x - Rl, c.y - Rl, accent.darker (1.6f), c.x + Rl, c.y + Rl, false));
    g.fillEllipse (c.x - Rl, c.y - Rl, 2 * Rl, 2 * Rl);
    g.setColour (accent.withAlpha (0.6f)); g.drawEllipse (c.x - Rl, c.y - Rl, 2 * Rl, 2 * Rl, 1.2f);
    g.saveState(); g.addTransform (juce::AffineTransform::rotation (ang, c.x, c.y));
    g.setColour (juce::Colours::white.withAlpha (0.85f)); g.fillRoundedRectangle (c.x - 2.0f, c.y - Rl + 3, 4.0f, Rl * 0.45f, 2.0f);    // position marker
    g.setColour (juce::Colours::white.withAlpha (0.22f)); g.setFont (choom::mkFont (choom::FO (Rl * 1.1f, juce::Font::bold)));
    g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + idx)), juce::Rectangle<float> (c.x - Rl, c.y - Rl * 0.55f, 2 * Rl, Rl * 1.1f), juce::Justification::centred);
    g.restoreState();
    g.setColour (juce::Colours::black); g.fillEllipse (c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);                 // spindle
    g.setColour (juce::Colour (0xffc9ced6)); g.fillEllipse (c.x - 2.0f, c.y - 2.0f, 4.0f, 4.0f);

    // readouts on the slipmat
    g.setColour (juce::Colours::white.withAlpha (0.92f));
    g.setFont (choom::mkFont (choom::FO (R * 0.115f, juce::Font::bold)));
    g.drawText (centreText, juce::Rectangle<float> (c.x - Rl, c.y + Rl * 0.18f, 2 * Rl, Rl * 0.4f), juce::Justification::centred);
    g.setFont (choom::mkFont (choom::FO (R * 0.085f, juce::Font::plain)));
    g.setColour (std::abs (spd) < 0.01 ? Col::dim : (spd < 0 ? Col::amber : Col::led));
    g.drawText (juce::String (spd, 2) + "x", juce::Rectangle<float> (c.x - Rl, c.y + Rl * 0.52f, 2 * Rl, Rl * 0.3f), juce::Justification::centred);

    // cue-point and playhead marks around the rim (fixed: 12 o'clock is "now")
    juce::Path tri; tri.addTriangle (c.x - 6, c.y - R + 1, c.x + 6, c.y - R + 1, c.x, c.y - R + 11);
    g.setColour (accent.brighter (0.3f)); g.fillPath (tri);
    if (touched) { g.setColour (accent); g.setFont (choom::mkFont (choom::FO (11.0f, juce::Font::bold))); g.drawText ("SCRATCH", juce::Rectangle<float> (c.x - 40, c.y - Rl * 0.72f, 80, 14), juce::Justification::centred); }
    else if (zone == Zone::Ring) { g.setColour (accent); g.setFont (choom::mkFont (choom::FO (11.0f, juce::Font::bold))); g.drawText ("BEND", juce::Rectangle<float> (c.x - 40, c.y - Rl * 0.72f, 80, 14), juce::Justification::centred); }
}

void JogWheel::mouseDown (const juce::MouseEvent& e)
{
    const auto c = getLocalBounds().toFloat().getCentre(); const float R = std::min (getWidth(), getHeight()) * 0.5f;
    const float r = e.position.getDistanceFrom (c);
    zone = r > R * 0.76f ? Zone::Ring : Zone::Platter;
    lastAng = angleAt (e.position); lastT = juce::Time::getMillisecondCounterHiRes(); bendFilt = 0;
    if (zone == Zone::Platter) jog.touch (true);
}

void JogWheel::mouseDrag (const juce::MouseEvent& e)
{
    if (zone == Zone::None) return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    double a = angleAt (e.position), d = a - lastAng;
    while (d > juce::MathConstants<double>::pi)  d -= juce::MathConstants<double>::twoPi;
    while (d < -juce::MathConstants<double>::pi) d += juce::MathConstants<double>::twoPi;
    const double dt = std::max (0.001, (now - lastT) / 1000.0);
    if (zone == Zone::Platter) jog.scratchDelta (d, dt);
    else { bendFilt += 0.5 * (d / dt - bendFilt); jog.bendVelocity (bendFilt); }
    lastAng = a; lastT = now;
}

void JogWheel::mouseUp (const juce::MouseEvent&)
{
    if (zone == Zone::Platter) jog.touch (false);
    else if (zone == Zone::Ring) { deck.bend.store (0.0f); deck.bendSerial.fetch_add (1); }
    zone = Zone::None;
}

void JogWheel::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{ jog.bendVelocity (-w.deltaY * 14.0); }
}
