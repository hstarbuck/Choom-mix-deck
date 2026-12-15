#include "WaveformView.h"

namespace choom::ui
{
WaveformView::WaveformView (DeckEngine& d, JogController& j, int i) : deck (d), jog (j), idx (i)
{ setOpaque (true); startTimerHz (60); setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); }

static juce::Colour bandColour (int lo, int mid, int hi, float bright)
{
    float r = (float) lo, g = (float) mid, b = (float) hi;
    const float m = std::max ({ r, g, b, 1.0f });
    r /= m; g /= m; b /= m;
    // low = warm red/orange, mid = green/yellow, high = cyan/blue, like club-player colour waveforms
    return juce::Colour::fromFloatRGBA (juce::jlimit (0.f, 1.f, 0.95f * r + 0.35f * g), juce::jlimit (0.f, 1.f, 0.25f * r + 0.9f * g + 0.45f * b), juce::jlimit (0.f, 1.f, 0.1f * r + 0.15f * g + 1.0f * b), 1.0f).withMultipliedBrightness (bright);
}

void WaveformView::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds();
    g.fillAll (juce::Colour (0xff07080a));
    const int W = b.getWidth(), H = b.getHeight(), mid = H / 2;
    auto t = track;
    if (t == nullptr || t->numFrames == 0)
    { g.setColour (Col::dim); g.setFont (choom::mkFont (choom::FO (14.0f, juce::Font::bold))); g.drawText ("DECK " + juce::String::charToString ((juce::juce_wchar) ('A' + idx)) + "  -  NO TRACK LOADED", b, juce::Justification::centred); return; }

    const double sr = t->sampleRate, pos = deck.status.pos.load();
    const double fpp = zoomSec * sr / W;                          // source frames per pixel
    const double left = pos - fpp * W * 0.5;
    const juce::int64 n = t->numFrames;
    const float amp = (float) (H * 0.46);
    const auto accent = Col::deck (idx);

    // beat grid
    const double bpm = deck.gridBpm.load();
    if (bpm > 1.0)
    {
        const double bf = deck.framesPerBeat(), g0 = deck.gridOffsetFrames.load();
        const long k0 = (long) std::floor ((left - g0) / bf), k1 = (long) std::ceil ((left + fpp * W - g0) / bf);
        for (long k = k0; k <= k1; ++k)
        {
            const double f = g0 + k * bf; if (f < 0 || f > n) continue;
            const float x = (float) ((f - left) / fpp);
            const bool bar = ((k % 4) + 4) % 4 == 0;
            g.setColour (bar ? juce::Colours::white.withAlpha (0.42f) : juce::Colours::white.withAlpha (0.14f));
            g.drawVerticalLine ((int) x, bar ? 0.0f : (float) H * 0.25f, bar ? (float) H : (float) H * 0.75f);
        }
    }
    // loop region
    {
        const double li = deck.status.loopIn.load(), lo = deck.status.loopOut.load();
        if (li >= 0 && lo > li)
        {
            const float x0 = (float) ((li - left) / fpp), x1 = (float) ((lo - left) / fpp);
            g.setColour ((deck.status.loopActive.load() ? Col::led : Col::dim).withAlpha (0.18f)); g.fillRect (x0, 0.0f, x1 - x0, (float) H);
            g.setColour (deck.status.loopActive.load() ? Col::led : Col::dim); g.drawVerticalLine ((int) x0, 0, (float) H); g.drawVerticalLine ((int) x1, 0, (float) H);
        }
    }
    // Waveform indexing is asynchronous for paged tracks. The release/acquire flag
    // publishes the completed vector; paint never reads it while a worker is mutating it.
    if (! t->peaksReady.load (std::memory_order_acquire))
    {
        g.setColour (Col::dim); g.setFont (choom::mkFont (choom::FO (11.0f, juce::Font::bold)));
        g.drawText ("BUILDING WAVEFORM INDEX", 0, H - 18, W, 16, juce::Justification::centred);
    }
    else if (t->peaksFailed.load (std::memory_order_relaxed))
    {
        g.setColour (Col::dim); g.setFont (choom::mkFont (choom::FO (11.0f, juce::Font::bold)));
        g.drawText ("WAVEFORM INDEX UNAVAILABLE", 0, H - 18, W, 16, juce::Justification::centred);
    }
    else
    {
        const auto& pk = t->peaks;
        for (int x = 0; x < W; ++x)
        {
            const double f0 = left + x * fpp, f1 = f0 + fpp;
            if (f1 < 0 || f0 >= (double) n) continue;
            float mn = 1e9f, mx = -1e9f; int lo = 0, md = 0, hi = 0;
            if (fpp >= TrackData::kPeakStride)
            {
                const int b0 = std::max (0, (int) (f0 / TrackData::kPeakStride)), b1 = std::min ((int) pk.size() - 1, (int) (f1 / TrackData::kPeakStride));
                for (int k = b0; k <= b1; ++k) { const auto& p = pk[(size_t) k]; mn = std::min (mn, p.mn); mx = std::max (mx, p.mx); lo = std::max (lo, (int) p.low); md = std::max (md, (int) p.mid); hi = std::max (hi, (int) p.high); }
            }
            else
            {
                // Fine zoom also uses the multiresolution peak index. Reading raw PCM here
                // would make waveform painting depend on whole-track RAM residency.
                const int b0 = juce::jlimit (0, (int) pk.size() - 1, (int) (std::max (0.0, f0) / TrackData::kPeakStride));
                const int b1 = juce::jlimit (0, (int) pk.size() - 1, (int) (std::max (0.0, f1) / TrackData::kPeakStride));
                for (int k = b0; k <= b1; ++k)
                {
                    const auto& p = pk[(size_t) k];
                    mn = std::min (mn, p.mn); mx = std::max (mx, p.mx);
                    lo = std::max (lo, (int) p.low); md = std::max (md, (int) p.mid); hi = std::max (hi, (int) p.high);
                }
            }
            if (mn > mx) continue;
            const bool played = (f0 + fpp * 0.5) < pos;
            g.setColour (bandColour (lo, md, hi, played ? 0.55f : 1.0f));
            const float y0 = mid - juce::jlimit (-1.0f, 1.0f, mx) * amp, y1 = mid - juce::jlimit (-1.0f, 1.0f, mn) * amp;
            g.drawVerticalLine (x, y0, std::max (y1, y0 + 1.0f));
        }
    }
    // cue + hot cues
    auto flag = [&] (double f, juce::Colour c, const juce::String& label)
    {
        if (f < 0) return; const float x = (float) ((f - left) / fpp); if (x < -20 || x > W + 20) return;
        g.setColour (c); g.drawVerticalLine ((int) x, 0, (float) H);
        juce::Path p; p.addRectangle (x, 0.0f, 16.0f, 14.0f); g.fillPath (p);
        g.setColour (juce::Colours::black); g.setFont (choom::mkFont (choom::FO (11.0f, juce::Font::bold))); g.drawText (label, (int) x, 0, 16, 14, juce::Justification::centred);
    };
    flag (deck.status.cue.load(), juce::Colour (0xffffa31a), "C");
    for (int i = 0; i < kNumHotCues; ++i) flag (deck.status.hot[i].load(), hotCueColour ? hotCueColour (i) : Col::hotCue (i), juce::String (i + 1));
    // playhead
    g.setColour (juce::Colours::white.withAlpha (0.25f)); g.fillRect (W / 2 - 2, 0, 5, H);
    g.setColour (juce::Colours::white); g.drawVerticalLine (W / 2, 0, (float) H);
    juce::Path tri; tri.addTriangle ((float) W / 2 - 6, 0, (float) W / 2 + 6, 0, (float) W / 2, 8); g.setColour (accent); g.fillPath (tri);
    g.setColour (accent.withAlpha (0.8f)); g.drawRect (b, 1);
}

void WaveformView::mouseDown (const juce::MouseEvent& e) { lastX = e.position.x; jog.touch (true); }
void WaveformView::mouseDrag (const juce::MouseEvent& e)
{
    const double dx = e.position.x - lastX; lastX = e.position.x;
    auto t = track; if (t == nullptr || getWidth() <= 0) return;
    const double secPerPx = zoomSec / getWidth();
    const double sens = std::max (0.01f, deck.settings.jogSensitivity.load());
    jog.scratchDelta (-dx * secPerPx / JogController::kSecondsPerRev * juce::MathConstants<double>::twoPi / sens, 0.0);
}
void WaveformView::mouseUp (const juce::MouseEvent&) { jog.touch (false); }
void WaveformView::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) { setZoomSeconds (zoomSec * (w.deltaY > 0 ? 0.8 : 1.25)); }

// ------------------------------------------------------------------------------ overview
OverviewView::OverviewView (DeckEngine& d, int i) : deck (d), idx (i) { startTimerHz (30); setMouseCursor (juce::MouseCursor::PointingHandCursor); }

void OverviewView::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds(); g.fillAll (juce::Colour (0xff07080a));
    auto t = track; if (t == nullptr || b.getWidth() < 4) return;
    if (! t->peaksReady.load (std::memory_order_acquire))
    {
        g.setColour (Col::dim); g.setFont (choom::mkFont (choom::FO (10.0f, juce::Font::bold)));
        g.drawText ("BUILDING WAVEFORM", b, juce::Justification::centred); return;
    }
    if (t->peaksFailed.load (std::memory_order_relaxed))
    {
        g.setColour (Col::dim); g.setFont (choom::mkFont (choom::FO (10.0f, juce::Font::bold)));
        g.drawText ("WAVEFORM UNAVAILABLE", b, juce::Justification::centred); return;
    }
    if (t->peaks.empty()) return;
    const int W = b.getWidth(), H = b.getHeight();
    if (cache.isNull() || cache.getWidth() != W || cache.getHeight() != H)
    {
        cache = juce::Image (juce::Image::ARGB, W, H, true);
        juce::Graphics cg (cache);
        const auto& pk = t->peaks; const double per = (double) pk.size() / W;
        for (int x = 0; x < W; ++x)
        {
            float mx = 0; int lo = 0, md = 0, hi = 0;
            for (int k = (int) (x * per); k < std::min ((int) pk.size(), (int) ((x + 1) * per) + 1); ++k) { mx = std::max (mx, std::max (std::abs (pk[(size_t) k].mn), std::abs (pk[(size_t) k].mx))); lo = std::max (lo, (int) pk[(size_t) k].low); md = std::max (md, (int) pk[(size_t) k].mid); hi = std::max (hi, (int) pk[(size_t) k].high); }
            const float m = std::max ({ (float) lo, (float) md, (float) hi, 1.0f });
            cg.setColour (juce::Colour::fromFloatRGBA (0.2f + 0.75f * lo / m, 0.25f + 0.7f * md / m, 0.3f + 0.7f * hi / m, 1.0f));
            const float h = std::min (1.0f, mx) * H * 0.48f; cg.drawVerticalLine (x, H * 0.5f - h, H * 0.5f + h);
        }
    }
    g.drawImageAt (cache, 0, 0);
    const double nf = (double) t->numFrames, pos = deck.status.pos.load();
    const float px = (float) (pos / nf * W);
    g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRect (0.0f, 0.0f, px, (float) H);
    auto mark = [&] (double f, juce::Colour c) { if (f < 0) return; g.setColour (c); g.fillRect ((float) (f / nf * W) - 1.0f, 0.0f, 2.0f, (float) H); };
    const double li = deck.status.loopIn.load(), lo = deck.status.loopOut.load();
    if (li >= 0 && lo > li) { g.setColour (Col::led.withAlpha (0.25f)); g.fillRect ((float) (li / nf * W), 0.0f, (float) ((lo - li) / nf * W), (float) H); }
    mark (deck.status.cue.load(), juce::Colour (0xffffa31a));
    for (int i = 0; i < kNumHotCues; ++i) mark (deck.status.hot[i].load(), Col::hotCue (i));
    g.setColour (juce::Colours::white); g.fillRect (px - 1.0f, 0.0f, 2.0f, (float) H);
    g.setColour (Col::deck (idx).withAlpha (0.6f)); g.drawRect (b, 1);
}
}
