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
                     std::function<float()> crossfade);

    void paint (juce::Graphics&) override;

private:
    void timerCallback() override { repaint(); }
    void drawMixBridge (juce::Graphics&, juce::Rectangle<float>, const std::shared_ptr<TrackData>&,\n                       const std::shared_ptr<TrackData>&, float crossfade);\n    void drawTrack (juce::Graphics&, juce::Rectangle<float>, const juce::String&,
                    DeckEngine&, const std::shared_ptr<TrackData>&, int deckIndex);
    static juce::Colour spectralColour (const WavePeak&, float gain);

    DeckEngine& deckA;
    DeckEngine& deckB;
    std::function<std::shared_ptr<TrackData>()> getTrackA;
    std::function<std::shared_ptr<TrackData>()> getTrackB;
    std::function<float()> getCrossfade;
};
}