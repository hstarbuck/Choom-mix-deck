#include "LivingFieldView.h"
#include "LookAndFeel.h"

namespace choom::ui
{
LivingFieldView::LivingFieldView (DeckEngine& a, DeckEngine& b,
                                  std::function<std::shared_ptr<TrackData>()> trackA,
                                  std::function<std::shared_ptr<TrackData>()> trackB,
                                  std::function<float()> crossfade)
    : deckA (a), deckB (b), getTrackA (std::move (trackA)),
      getTrackB (std::move (trackB)), getCrossfade (std::move (crossfade))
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

void LivingFieldView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.fillAll (juce::Colour (0xff07090d));

    // A restrained spatial field: the track forms remain dominant; the centre
    // seam is the shared mixing territory, not a third dashboard panel.
    auto atmosphere = juce::ColourGradient::vertical (juce::Colour (0xff141923), 0.0f,
                                                       juce::Colour (0xff07090d), bounds.getBottom());
    g.setGradientFill (atmosphere);
    g.fillRect (bounds);

    const float pad = 24.0f;
    const float gap = 16.0f;
    const float header = 48.0f;
    const float footer = 36.0f;
    const float laneHeight = (bounds.getHeight() - header - footer - gap - pad * 2.0f) * 0.5f;
    auto a = juce::Rectangle<float> (pad, header + pad, bounds.getWidth() - pad * 2.0f, laneHeight);
    auto b = juce::Rectangle<float> (pad, a.getBottom() + gap, bounds.getWidth() - pad * 2.0f, laneHeight);

    drawTrack (g, a, "A", deckA, getTrackA ? getTrackA() : nullptr, 0);
    drawTrack (g, b, "B", deckB, getTrackB ? getTrackB() : nullptr, 1);

    const float xf = getCrossfade ? juce::jlimit (0.0f, 1.0f, getCrossfade()) : 0.5f;
    const float seamY = (a.getBottom() + b.getY()) * 0.5f;
    const float seamX = pad + xf * (bounds.getWidth() - pad * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.drawLine (pad + 12.0f, seamY, bounds.getWidth() - pad - 12.0f, seamY, 1.0f);
    g.setColour (Col::text.withAlpha (0.68f));
    g.setFont (choom::mkFont (choom::FO (10.0f, juce::Font::bold)));
    g.drawText ("CROSSFADE RELATION", juce::Rectangle<int> ((int) pad + 12, (int) seamY - 8, 170, 16),
                juce::Justification::centredLeft);
    g.setColour (Col::deckA.withAlpha (0.9f));
    g.fillEllipse (seamX - 6.0f, seamY - 6.0f, 12.0f, 12.0f);
    g.setColour (Col::deckB.withAlpha (0.9f));
    g.drawEllipse (seamX - 11.0f, seamY - 11.0f, 22.0f, 22.0f, 2.0f);

    g.setColour (Col::text.withAlpha (0.92f));
    g.setFont (choom::mkFont (choom::FO (18.0f, juce::Font::bold)));
    g.drawText ("CHOOM  /  LIVING FIELD", juce::Rectangle<int> ((int) pad, 10, 360, 28),
                juce::Justification::centredLeft);
    g.setColour (Col::dim);
    g.setFont (choom::mkFont (choom::FO (10.5f)));
    g.drawText ("TRACK IDENTITY  •  LIVE POSITION  •  BEAT PHASE  •  CUES  •  MIX RELATION",
                juce::Rectangle<int> ((int) pad + 360, 13,
                                      juce::jmax (120, (int) bounds.getWidth() - 2 * (int) pad - 360), 22),
                juce::Justification::centredLeft);
    g.setColour (Col::dim.withAlpha (0.7f));
    g.setFont (choom::mkFont (choom::FO (10.0f)));
    g.drawText ("EXPERIMENTAL VIEW  /  ESC OR RETURN TO RESTORE THE DECK",
                juce::Rectangle<int> ((int) pad, (int) bounds.getHeight() - 25,
                                      (int) bounds.getWidth() - 2 * (int) pad, 16),
                juce::Justification::centredRight);
}
}
