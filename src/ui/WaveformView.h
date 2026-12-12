#pragma once
#include "LookAndFeel.h"
#include "../engine/DeckEngine.h"
#include "../engine/JogController.h"

namespace choom::ui
{
/** Scrolling waveform (playhead fixed at the centre), frequency-coloured, with beat grid, cues and loops. Drag to scratch. */
class WaveformView : public juce::Component, private juce::Timer
{
public:
    WaveformView (DeckEngine& d, JogController& j, int idx);
    void setTrack (std::shared_ptr<TrackData> t) { track = t; repaint(); }
    void setZoomSeconds (double s) { zoomSec = juce::jlimit (1.0, 40.0, s); }
    double getZoomSeconds() const { return zoomSec; }
    std::function<juce::Colour (int)> hotCueColour;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    void timerCallback() override { repaint(); }
    DeckEngine& deck; JogController& jog; const int idx;
    std::shared_ptr<TrackData> track;
    double zoomSec = 6.0; float lastX = 0;
};

/** Whole-track overview; click or drag to seek. */
class OverviewView : public juce::Component, private juce::Timer
{
public:
    OverviewView (DeckEngine& d, int idx);
    void setTrack (std::shared_ptr<TrackData> t) { track = t; cache = {}; repaint(); }
    void paint (juce::Graphics&) override;
    void resized() override { cache = {}; }
    void mouseDown (const juce::MouseEvent& e) override { seek (e); }
    void mouseDrag (const juce::MouseEvent& e) override { seek (e); }
private:
    void seek (const juce::MouseEvent& e) { if (track && getWidth() > 0) deck.post (Cmd::SeekNormalised, 0, juce::jlimit (0.0, 1.0, (double) e.position.x / getWidth())); }
    void timerCallback() override { repaint(); }
    DeckEngine& deck; const int idx;
    std::shared_ptr<TrackData> track; juce::Image cache;
};
}
