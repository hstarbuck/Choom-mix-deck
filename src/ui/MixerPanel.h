#pragma once
#include "Controls.h"
#include "../engine/AudioEngine.h"

namespace choom::ui
{
class LevelMeter : public juce::Component, private juce::Timer
{
public:
    explicit LevelMeter (std::function<float()> readAndReset) : read (std::move (readAndReset)) { startTimerHz (30); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colours::black); g.fillRoundedRectangle (r, 2.0f);
        const int segs = 18; const float sh = (r.getHeight() - 4.0f) / segs;
        const float db = 20.0f * std::log10 (std::max (level, 1.0e-4f));
        for (int i = 0; i < segs; ++i)
        {
            const float segDb = -48.0f + 48.0f * (i + 1) / segs;                         // -48 .. 0 dBFS
            const bool lit = db >= segDb - 48.0f / segs * 0.5f;
            juce::Colour c = segDb > -3.0f ? Col::red : segDb > -12.0f ? Col::amber : Col::led;
            paintLed (g, juce::Rectangle<float> (2.0f, r.getBottom() - 2.0f - (i + 1) * sh + 1.0f, r.getWidth() - 4.0f, sh - 1.5f), c, lit);
        }
        if (hold > 1.0e-4f) { const float hd = 20.0f * std::log10 (hold); const float y = r.getBottom() - 2.0f - juce::jlimit (0.0f, 1.0f, (hd + 48.0f) / 48.0f) * (r.getHeight() - 4.0f); g.setColour (juce::Colours::white); g.fillRect (2.0f, y, r.getWidth() - 4.0f, 1.5f); }
    }
private:
    void timerCallback() override
    {
        const float v = read();
        level = v > level ? v : level * 0.86f;
        if (v >= hold) { hold = v; holdTime = 30; } else if (--holdTime < 0) hold *= 0.93f;
        repaint();
    }
    std::function<float()> read; float level = 0, hold = 0; int holdTime = 0;
};

class MixerPanel : public juce::Component, private juce::Timer
{
public:
    explicit MixerPanel (AudioEngine& e);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    struct Strip
    {
        std::unique_ptr<ParamSlider> trim, hi, mid, lo, filter, fader;
        std::unique_ptr<ParamToggle> kHi, kMid, kLo, cue;
        juce::TextButton xA { "A" }, xT { "THRU" }, xB { "B" };
        std::unique_ptr<LevelMeter> meter;
        juce::Rectangle<int> area;
    };
    AudioEngine& audio;
    Strip strips[kNumDecks];
    std::unique_ptr<ParamSlider> master, hpVol, hpMix, xfader, xfSlope;
    std::unique_ptr<LevelMeter> mL, mR;
    juce::TextButton curve[3] { juce::TextButton ("SMOOTH"), juce::TextButton ("LINEAR"), juce::TextButton ("CUT") };
    std::unique_ptr<ParamToggle> xfRev;
    juce::Rectangle<int> masterArea, xfArea;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> captions;
    juce::Label limLabel;
    void timerCallback() override;
};
}
