#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../engine/DeckEngine.h"

namespace choom::ui
{
/**
    Full-window experimental view driven by the real deck snapshots and immutable
    TrackData peak pyramids. It is presentation-only: it never touches the audio
    callback, decoders, or track storage.
*/
class LivingFieldView : public juce::Component, private juce::Timer
{
public:
    LivingFieldView (DeckEngine& a, DeckEngine& b,
                     std::function<std::shared_ptr<TrackData>()> trackA,
                     std::function<std::shared_ptr<TrackData>()> trackB,
                     std::function<float()> crossfade, std::function<void (float)> setCrossfade);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

private:
    void timerCallback() override { repaint(); }
    juce::Rectangle<int> bridgeBounds() const;
    void updateCrossfadeFromX (int x);
    void drawMixBridge (juce::Graphics&, juce::Rectangle<float>, const std::shared_ptr<TrackData>&,
                       const std::shared_ptr<TrackData>&, float crossfade);
    void drawTrack (juce::Graphics&, juce::Rectangle<float>, const juce::String&,
                    DeckEngine&, const std::shared_ptr<TrackData>&, int deckIndex);
    static juce::Colour spectralColour (const WavePeak&, float gain);

    DeckEngine& deckA;
    DeckEngine& deckB;
    std::function<std::shared_ptr<TrackData>()> getTrackA;
    std::function<std::shared_ptr<TrackData>()> getTrackB;
    std::function<float()> getCrossfade;
    std::function<void (float)> setCrossfade;
    bool draggingCrossfade = false;
};
}