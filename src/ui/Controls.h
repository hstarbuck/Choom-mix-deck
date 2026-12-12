#pragma once
#include "LookAndFeel.h"

namespace choom::ui
{
/** Slider/knob/fader bound to an engine Param. Polls the param so MIDI-driven changes move the control. */
class ParamSlider : public juce::Slider, private juce::Timer
{
public:
    enum class Kind { Knob, VFader, HFader };
    ParamSlider (Param& p, Kind k, juce::Colour accent, bool bipolar = false, bool inverted = false) : param (p), inv (inverted)
    {
        setSliderStyle (k == Kind::Knob ? juce::Slider::RotaryHorizontalVerticalDrag : k == Kind::VFader ? juce::Slider::LinearVertical : juce::Slider::LinearHorizontal);
        setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
        setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        setRange (0.0, 1.0, 0.0);
        setColour (juce::Slider::rotarySliderFillColourId, accent);
        getProperties().set ("bipolar", bipolar);
        setValue (inv ? 1.0 - p.getNorm() : p.getNorm(), juce::dontSendNotification);
        setDoubleClickReturnValue (true, inv ? 1.0 - p.range.convertTo0to1 (p.def) : p.range.convertTo0to1 (p.def));
        setVelocityBasedMode (k == Kind::Knob); setVelocityModeParameters (1.0, 1, 0.0, true);
        setPopupDisplayEnabled (true, true, nullptr);
        textFromValueFunction = [this] (double v) { const float n = (float) (inv ? 1.0 - v : v); return text ? text (param.range.convertFrom0to1 (n)) : juce::String (param.range.convertFrom0to1 (n), 2); };
        onValueChange = [this] { param.setNorm ((float) (inv ? 1.0 - getValue() : getValue())); };
        startTimerHz (30);
    }
    std::function<juce::String (float)> text;
    Param& param;
private:
    void timerCallback() override
    {
        if (isMouseButtonDown()) return;
        const double n = inv ? 1.0 - param.getNorm() : param.getNorm();
        if (std::abs (n - getValue()) > 1.0e-4) setValue (n, juce::dontSendNotification);
    }
    bool inv;
};

class ParamToggle : public juce::TextButton, private juce::Timer
{
public:
    ParamToggle (Param& p, const juce::String& label, juce::Colour on) : param (p)
    {
        setButtonText (label); setClickingTogglesState (false);
        setColour (juce::TextButton::buttonOnColourId, on);
        setToggleState (p.get() > 0.5f, juce::dontSendNotification);
        onClick = [this] { param.setActual (param.get() > 0.5f ? 0.0f : 1.0f); setToggleState (param.get() > 0.5f, juce::dontSendNotification); if (onToggle) onToggle(); };
        startTimerHz (20);
    }
    std::function<void()> onToggle;
    Param& param;
private:
    void timerCallback() override { const bool v = param.get() > 0.5f; if (v != getToggleState()) setToggleState (v, juce::dontSendNotification); }
};

/** Small caption drawn under controls. */
inline void drawCaption (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& t, float size = 10.5f, juce::Colour c = Col::dim)
{
    g.setColour (c); g.setFont (choom::mkFont (choom::FO (size, juce::Font::bold))); g.drawText (t, r, juce::Justification::centred, false);
}
}
