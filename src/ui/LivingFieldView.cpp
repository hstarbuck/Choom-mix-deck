#include "LivingFieldView.h"
#include "LookAndFeel.h"

namespace choom::ui
{
LivingFieldView::LivingFieldView (DeckEngine& a, DeckEngine& b,
                                  std::function<std::shared_ptr<TrackData>()> trackA,
                                  std::function<std::shared_ptr<TrackData>()> trackB,
                                  std::function<float()> crossfade,
                                  std::function<void (float)> setCrossfadeValue)
    : deckA (a), deckB (b), getTrackA (std::move (trackA)),
      getTrackB (std::move (trackB)), getCrossfade (std::move (crossfade)),
      setCrossfade (std::move (setCrossfadeValue))
{
    setOpaque (true);
    startTimerHz (30);
}

juce::Colour LivingFieldView::spectralColour (const WavePeak& p, float gain)
{
    const float low = p.low / 255.0f;
    const float mid = p.mid / 255.0f;
    const float high = p.high / 255.0f;
    const float energy = juce::jlimit (0.12f, 1.0f, std::max ({ low, mid, high, 0.12f }) * gain);
    const auto channel = [energy] (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) std::round ((24.0f + v * 231.0f) * energy)); };
    return juce::Colour::fromRGB (channel (low), channel (mid), channel (high));
}


juce::Rectangle<int> LivingFieldView::bridgeBounds() const
{
    const auto bounds = getLocalBounds();
    const int pad = 24;
    const int header = 48;
    const int footer = 30;
    const int bridgeHeight = juce::jlimit (76, 112, (int) std::round (bounds.getHeight() * 0.105f));
    const int laneGap = 13;
    const int laneHeight = (bounds.getHeight() - header - footer - bridgeHeight - laneGap - pad * 2) / 2;
    return { pad, header + pad + laneHeight + laneGap / 2,
             juce::jmax (0, bounds.getWidth() - pad * 2), bridgeHeight };
}

void LivingFieldView::updateCrossfadeFromX (int x)
{
    if (! setCrossfade) return;
    const auto area = bridgeBounds();
    if (area.getWidth() <= 0) return;
    setCrossfade ((float) juce::jlimit (0.0, 1.0,
        (double) (x - area.getX()) / (double) area.getWidth()));
}

void LivingFieldView::mouseDown (const juce::MouseEvent& e)
{
    draggingCrossfade = bridgeBounds().contains (e.getPosition());
    if (draggingCrossfade) updateCrossfadeFromX (e.x);
}

void LivingFieldView::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingCrossfade) updateCrossfadeFromX (e.x);
}

void LivingFieldView::mouseUp (const juce::MouseEvent&)
{
    draggingCrossfade = false;
}

void LivingFieldView::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (bridgeBounds().contains (e.getPosition())
        ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void LivingFieldView::drawTrack (juce::Graphics& g, juce::Rectangle<float> area,
                                 const juce::String& deckName, DeckEngine& deck,
                                 const std::shared_ptr<TrackData>& track, int deckIndex)
{
    const auto accent = Col::deck (deckIndex);
    const float halfHeight = area.getHeight() * 0.43f;

    g.setColour (accent.withAlpha (0.045f));
    g.fillRoundedRectangle (area, 12.0f);
    g.setColour (accent.withAlpha (0.24f));
    g.drawRoundedRectangle (area, 12.0f, 1.0f);

    if (track == nullptr || track->numFrames <= 0)
    {
        g.setColour (Col::dim.withAlpha (0.8f));
        g.setFont (choom::mkFont (choom::FO (15.0f, juce::Font::bold)));
        g.drawText (deckName + "  /  WAITING FOR A TRACK", area.toNearestInt().reduced (18), juce::Justification::centred);
        return;
    }

    const auto title = track->title.isNotEmpty() ? track->title : juce::File (track->path).getFileNameWithoutExtension();
    const auto artist = track->artist.isNotEmpty() ? track->artist : juce::String ("UNKNOWN ARTIST");
    const auto bpm = deck.gridBpm.load();
    const auto duration = track->durationSec();
    const auto pos = juce::jlimit (0.0, 1.0, deck.status.pos.load() / (double) track->numFrames);
    const float playX = area.getX() + (float) pos * area.getWidth();
    const float phase = (float) deck.beatPhase();
    const float beatPulse = phase >= 0.0f ? 0.5f + 0.5f * std::cos (phase * juce::MathConstants<float>::twoPi) : 0.0f;

    g.setColour (Col::text);
    g.setFont (choom::mkFont (choom::FO (17.0f, juce::Font::bold)));
    g.drawText (title, juce::Rectangle<int> ((int) area.getX() + 18, (int) area.getY() + 10,
                                             (int) (area.getWidth() * 0.62f), 25),
                juce::Justification::centredLeft, true);
    g.setColour (Col::dim);
    g.setFont (choom::mkFont (choom::FO (11.5f)));
    juce::String meta = artist + "    ";
    if (bpm > 1.0) meta << juce::String (bpm, 1) << " BPM";
    if (track->analysis.key >= 0) meta << "    KEY " << track->analysis.key;
    meta << "    " << juce::String (duration / 60.0, 1) << " MIN";
    g.drawText (meta, juce::Rectangle<int> ((int) area.getX() + 18, (int) area.getY() + 36,
                                            (int) (area.getWidth() * 0.72f), 18),
                juce::Justification::centredLeft, true);

    if (! track->peaksReady.load (std::memory_order_acquire))
    {
        g.setColour (accent.withAlpha (0.8f));
        g.setFont (choom::mkFont (choom::FO (12.0f, juce::Font::bold)));
        g.drawText ("BUILDING TRACK SHAPE", area.toNearestInt().reduced (18), juce::Justification::centred);
        return;
    }
    if (track->peaksFailed.load (std::memory_order_relaxed) || track->peaks.empty())
    {
        g.setColour (Col::dim);
        g.setFont (choom::mkFont (choom::FO (12.0f, juce::Font::bold)));
        g.drawText ("TRACK SHAPE UNAVAILABLE", area.toNearestInt().reduced (18), juce::Justification::centred);
        return;
    }

    const double framesPerPixel = (double) track->numFrames / juce::jmax (1.0f, area.getWidth());
    const auto& peaks = track->peakLevelForFramesPerPixel (framesPerPixel);
    if (peaks.empty()) return;

    const float top = area.getY() + 62.0f;
    const float bottom = area.getBottom() - 15.0f;
    const float fieldHeight = juce::jmax (12.0f, bottom - top);
    const float base = top + fieldHeight * 0.52f;
    const int pixelWidth = juce::jmax (1, (int) std::ceil (area.getWidth()));
    const float step = area.getWidth() / (float) pixelWidth;

    // Each source bin keeps its own low/mid/high signature. The field is formed
    // from the real track, not a generated envelope or decorative particle set.
    for (int x = 0; x < pixelWidth; ++x)
    {
        const size_t index = juce::jmin (peaks.size() - 1, (size_t) ((double) x * peaks.size() / pixelWidth));
        const auto& peak = peaks[index];
        const float amplitude = juce::jlimit (0.0f, 1.0f, std::max (std::abs (peak.mn), std::abs (peak.mx)));
        if (amplitude < 0.002f) continue;

        const float px = area.getX() + x * step;
        const float reach = juce::jmax (2.0f, amplitude * halfHeight);
        const auto colour = spectralColour (peak, 1.0f);
        g.setColour (colour.withAlpha (0.84f));
        g.fillRect (px, base - reach * 0.72f, juce::jmax (1.0f, step * 0.78f), reach * 1.18f);

        // Three displaced band marks make the track's spectral balance visible
        // as structure, rather than reducing everything to one coloured blob.
        const float low = peak.low / 255.0f;
        const float mid = peak.mid / 255.0f;
        const float high = peak.high / 255.0f;
        const float markW = juce::jmax (1.0f, step * 1.25f);
        g.setColour (juce::Colour (0xffff8055).withAlpha (0.18f + low * 0.72f));
        g.fillRect (px, base + 3.0f, markW, 2.0f + low * 8.0f);
        g.setColour (juce::Colour (0xffe6d66b).withAlpha (0.16f + mid * 0.72f));
        g.fillRect (px, base - 5.0f - mid * 7.0f, markW, 2.0f + mid * 5.0f);
        g.setColour (juce::Colour (0xff63d8ed).withAlpha (0.16f + high * 0.72f));
        g.fillRect (px, base - reach - high * 5.0f, markW, 2.0f + high * 4.0f);
    }

    // The moving aperture is the live deck position. Beat phase modulates its
    // physical footprint; it does not invent extra musical events.
    const float aperture = 14.0f + beatPulse * 26.0f;
    g.setColour (accent.withAlpha (0.08f + beatPulse * 0.12f));
    g.fillEllipse (playX - aperture, base - halfHeight * 0.74f, aperture * 2.0f, halfHeight * 1.48f);
    g.setColour (juce::Colours::white.withAlpha (0.86f));
    g.drawVerticalLine ((int) playX, top - 3.0f, bottom);
    g.setColour (accent.withAlpha (0.95f));
    g.fillEllipse (playX - 4.0f, top - 7.0f, 8.0f, 8.0f);

    auto cueMark = [&] (double frame, juce::Colour colour, const juce::String& label)
    {
        if (frame < 0.0) return;
        const float x = area.getX() + (float) (frame / track->numFrames) * area.getWidth();
        if (x < area.getX() || x > area.getRight()) return;
        g.setColour (colour.withAlpha (0.9f));
        g.drawVerticalLine ((int) x, top - 2.0f, bottom);
        g.fillRect (x - 5.0f, bottom - 5.0f, 10.0f, 3.0f);
        g.setFont (choom::mkFont (choom::FO (9.0f, juce::Font::bold)));
        g.drawText (label, juce::Rectangle<int> ((int) x - 9, (int) bottom - 20, 18, 12),
                    juce::Justification::centred);
    };
    cueMark (deck.status.cue.load(), juce::Colour (0xffffb04a), "C");
    for (int i = 0; i < kNumHotCues; ++i)
        cueMark (deck.status.hot[i].load(), Col::hotCue (i), juce::String (i + 1));

    const float progressY = area.getBottom() - 5.0f;
    g.setColour (Col::edge);
    g.drawLine (area.getX() + 16.0f, progressY, area.getRight() - 16.0f, progressY, 1.0f);
    g.setColour (accent);
    g.fillEllipse (playX - 3.5f, progressY - 3.5f, 7.0f, 7.0f);
}


void LivingFieldView::drawMixBridge (juce::Graphics& g, juce::Rectangle<float> area,
                                     const std::shared_ptr<TrackData>& trackA,
                                     const std::shared_ptr<TrackData>& trackB, float crossfade)
{
    // The bridge samples the actual peak pyramids around each deck's playhead.
    // It is a live visual of the music entering the mix, not a decorative animation.
    const auto ready = [] (const std::shared_ptr<TrackData>& t)
    {
        return t != nullptr && t->numFrames > 0
            && t->peaksReady.load (std::memory_order_acquire)
            && ! t->peaksFailed.load (std::memory_order_relaxed)
            && ! t->peaks.empty();
    };

    auto atmosphere = juce::ColourGradient::vertical (
        juce::Colour (0xff151d2a).withAlpha (0.94f), area.getY(),
        juce::Colour (0xff090d14).withAlpha (0.98f), area.getBottom());
    g.setGradientFill (atmosphere);
    g.fillRoundedRectangle (area, 15.0f);

    g.setColour (juce::Colours::white.withAlpha (0.075f));
    g.drawRoundedRectangle (area, 15.0f, 1.0f);

    if (! ready (trackA) || ! ready (trackB))
    {
        g.setColour (Col::dim.withAlpha (0.75f));
        g.setFont (choom::mkFont (choom::FO (10.0f, juce::Font::bold)));
        g.drawText ("THE MIXING FIELD", area.toNearestInt(), juce::Justification::centred);
        return;
    }

    const int samples = juce::jlimit (48, 220, (int) std::ceil (area.getWidth() / 5.0f));
    const float midY = area.getCentreY();
    const float maxReach = area.getHeight() * 0.37f;
    const float gainA = std::cos (crossfade * juce::MathConstants<float>::halfPi);
    const float gainB = std::sin (crossfade * juce::MathConstants<float>::halfPi);

    const auto levelA = trackA->peakLevelForFramesPerPixel ((double) trackA->numFrames / samples);
    const auto levelB = trackB->peakLevelForFramesPerPixel ((double) trackB->numFrames / samples);
    if (levelA.empty() || levelB.empty()) return;

    juce::Path spectral;
    juce::Path upperA, lowerA, upperB, lowerB;
    const double posA = juce::jlimit (0.0, 1.0, deckA.status.pos.load() / (double) trackA->numFrames);
    const double posB = juce::jlimit (0.0, 1.0, deckB.status.pos.load() / (double) trackB->numFrames);

    for (int i = 0; i <= samples; ++i)
    {
        const float t = (float) i / (float) samples;
        const size_t ia = juce::jmin (levelA.size() - 1, (size_t) (juce::jlimit (0.0, 1.0, posA + (t - 0.5) * 0.055) * (levelA.size() - 1)));
        const size_t ib = juce::jmin (levelB.size() - 1, (size_t) (juce::jlimit (0.0, 1.0, posB + (t - 0.5) * 0.055) * (levelB.size() - 1)));
        const auto& pa = levelA[ia];
        const auto& pb = levelB[ib];
        const float ampA = juce::jlimit (0.0f, 1.0f, std::max (std::abs (pa.mn), std::abs (pa.mx)));
        const float ampB = juce::jlimit (0.0f, 1.0f, std::max (std::abs (pb.mn), std::abs (pb.mx)));
        const float energyA = (pa.low * 0.42f + pa.mid * 0.36f + pa.high * 0.22f) / 255.0f;
        const float energyB = (pb.low * 0.42f + pb.mid * 0.36f + pb.high * 0.22f) / 255.0f;
        const float ya = (ampA * 0.62f + energyA * 0.38f) * gainA * maxReach;
        const float yb = (ampB * 0.62f + energyB * 0.38f) * gainB * maxReach;
        const float x = area.getX() + t * area.getWidth();

        if (i == 0)
        {
            upperA.startNewSubPath (x, midY - ya);
            lowerA.startNewSubPath (x, midY + ya);
            upperB.startNewSubPath (x, midY - yb);
            lowerB.startNewSubPath (x, midY + yb);
            spectral.startNewSubPath (x, midY - (ya + yb) * 0.52f);
        }
        else
        {
            upperA.lineTo (x, midY - ya); lowerA.lineTo (x, midY + ya);
            upperB.lineTo (x, midY - yb); lowerB.lineTo (x, midY + yb);
            spectral.lineTo (x, midY - (ya + yb) * 0.52f);
        }
    }

    g.setColour (Col::deckA.withAlpha (0.10f + gainA * 0.10f));
    g.strokePath (upperA, juce::PathStrokeType (5.0f));
    g.strokePath (lowerA, juce::PathStrokeType (5.0f));
    g.setColour (Col::deckA.withAlpha (0.58f + gainA * 0.22f));
    g.strokePath (upperA, juce::PathStrokeType (1.35f));
    g.strokePath (lowerA, juce::PathStrokeType (1.35f));
    g.setColour (Col::deckB.withAlpha (0.10f + gainB * 0.10f));
    g.strokePath (upperB, juce::PathStrokeType (5.0f));
    g.strokePath (lowerB, juce::PathStrokeType (5.0f));
    g.setColour (Col::deckB.withAlpha (0.58f + gainB * 0.22f));
    g.strokePath (upperB, juce::PathStrokeType (1.35f));
    g.strokePath (lowerB, juce::PathStrokeType (1.35f));

    // The combined contour is the visual hand-off: both real track signatures
    // contribute, weighted by the current equal-power crossfade position.
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.strokePath (spectral, juce::PathStrokeType (1.0f));
    const float markerX = area.getX() + crossfade * area.getWidth();
    g.setColour (Col::deckA.withAlpha (0.9f));
    g.drawVerticalLine ((int) markerX, area.getY() + 8.0f, area.getBottom() - 8.0f);
    g.setColour (Col::deckB.withAlpha (0.9f));
    g.fillEllipse (markerX - 3.5f, midY - 3.5f, 7.0f, 7.0f);

    g.setColour (Col::dim.withAlpha (0.85f));
    g.setFont (choom::mkFont (choom::FO (9.0f, juce::Font::bold)));
    g.drawText ("A  /  LIVE SPECTRUM", juce::Rectangle<int> ((int) area.getX() + 12, (int) area.getY() + 5, 150, 13),
                juce::Justification::centredLeft);
    g.drawText ("B  /  LIVE SPECTRUM", juce::Rectangle<int> ((int) area.getRight() - 162, (int) area.getY() + 5, 150, 13),
                juce::Justification::centredRight);

    // Make the equal-power blend visible as a live readout. These values are
    // the same gains shaping the two spectral ribbons above, not a second
    // interpretation of the crossfader position.
    const auto blendText = "A  " + juce::String (gainA * 100.0f, 0) + "%     /     B  "
                         + juce::String (gainB * 100.0f, 0) + "%";
    g.setColour (juce::Colours::white.withAlpha (0.82f));
    g.setFont (choom::mkFont (choom::FO (10.0f, juce::Font::bold)));
    g.drawText (blendText,
                juce::Rectangle<int> ((int) area.getCentreX() - 110, (int) area.getBottom() - 18, 220, 13),
                juce::Justification::centred);
}

void LivingFieldView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll (juce::Colour (0xff07090d));

    auto atmosphere = juce::ColourGradient::vertical (juce::Colour (0xff18202d), 0.0f,
                                                       juce::Colour (0xff07090d), bounds.getBottom());
    g.setGradientFill (atmosphere);
    g.fillRect (bounds);

    const float pad = 24.0f;
    const float header = 48.0f;
    const float footer = 30.0f;
    const float bridgeHeight = juce::jlimit (76.0f, 112.0f, bounds.getHeight() * 0.105f);
    const float laneGap = 13.0f;
    const float available = bounds.getHeight() - header - footer - bridgeHeight - laneGap - pad * 2.0f;
    const float laneHeight = available * 0.5f;
    auto a = juce::Rectangle<float> (pad, header + pad, bounds.getWidth() - pad * 2.0f, laneHeight);
    auto bridge = juce::Rectangle<float> (pad, a.getBottom() + laneGap * 0.5f,
                                          bounds.getWidth() - pad * 2.0f, bridgeHeight);
    auto b = juce::Rectangle<float> (pad, bridge.getBottom() + laneGap * 0.5f,
                                     bounds.getWidth() - pad * 2.0f, laneHeight);

    const auto trackA = getTrackA ? getTrackA() : nullptr;
    const auto trackB = getTrackB ? getTrackB() : nullptr;
    const float xf = getCrossfade ? juce::jlimit (0.0f, 1.0f, getCrossfade()) : 0.5f;

    drawTrack (g, a, "A", deckA, trackA, 0);
    drawMixBridge (g, bridge, trackA, trackB, xf);
    drawTrack (g, b, "B", deckB, trackB, 1);

    g.setColour (Col::text.withAlpha (0.94f));
    g.setFont (choom::mkFont (choom::FO (18.0f, juce::Font::bold)));
    g.drawText ("CHOOM  /  LIVING FIELD", juce::Rectangle<int> ((int) pad, 10, 360, 28),
                juce::Justification::centredLeft);
    g.setColour (Col::dim);
    g.setFont (choom::mkFont (choom::FO (10.5f)));
    g.drawText ("TWO TRACKS  /  ONE SHARED MUSICAL SPACE",
                juce::Rectangle<int> ((int) pad + 360, 13,
                                      juce::jmax (120, (int) bounds.getWidth() - 2 * (int) pad - 360), 22),
                juce::Justification::centredLeft);
    g.setColour (Col::dim.withAlpha (0.7f));
    g.setFont (choom::mkFont (choom::FO (10.0f)));
    g.drawText ("DRAG THE BRIDGE TO MIX  •  ESC TO RESTORE THE DECK",
                juce::Rectangle<int> ((int) pad, (int) bounds.getHeight() - 24,
                                      (int) bounds.getWidth() - 2 * (int) pad, 16),
                juce::Justification::centredRight);
}
}