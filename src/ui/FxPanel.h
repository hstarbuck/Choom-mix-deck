#pragma once
#include "Controls.h"
#include "../engine/AudioEngine.h"

namespace choom::ui
{
class FxPanel : public juce::Component, private juce::Timer
{
public:
    explicit FxPanel (AudioEngine& e);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    struct Unit
    {
        juce::ComboBox type, div;
        std::unique_ptr<ParamSlider> mix, p1, p2;
        std::unique_ptr<ParamToggle> on, sync, a1, a2, aM;
        juce::Label l1, l2, lw;
        juce::Rectangle<int> area;
        int lastType = -1;
    };
    AudioEngine& audio; Unit u[2];
};
}
