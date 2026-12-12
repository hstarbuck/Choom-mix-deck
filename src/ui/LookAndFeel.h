#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../engine/Common.h"

namespace choom
{
/** Font construction that compiles against both JUCE 8 (FontOptions) and JUCE 7 (Font ctor) - the Windows MinGW build uses JUCE 7. */
struct FO
{
    float h; int style = 0; juce::String name; bool named = false;
    FO (float height, int s = 0) : h (height), style (s) {}
    FO (const juce::String& n, float height, int s) : h (height), style (s), name (n), named (true) {}
};
inline juce::Font mkFont (const FO& o)
{
#if JUCE_MAJOR_VERSION >= 8
    return o.named ? juce::Font (juce::FontOptions (o.name, o.h, o.style))
                   : juce::Font (juce::FontOptions (o.h, o.style));
#else
    return o.named ? juce::Font (o.name, o.h, o.style) : juce::Font (o.h, o.style);
#endif
}
}

namespace choom::ui
{
namespace Col
{
    const juce::Colour bg       { 0xff0a0b0d };
    const juce::Colour panel    { 0xff15171b };
    const juce::Colour panelHi  { 0xff202328 };
    const juce::Colour edge     { 0xff2d3138 };
    const juce::Colour text     { 0xffd9dde3 };
    const juce::Colour dim      { 0xff7b818b };
    const juce::Colour deckA    { 0xff2cb6ff };
    const juce::Colour deckB    { 0xffff7a2c };
    const juce::Colour fx       { 0xffb45cff };
    const juce::Colour led      { 0xff44ff8f };
    const juce::Colour red      { 0xffff3b4a };
    const juce::Colour amber    { 0xffffc23a };
    inline juce::Colour deck (int i) { return i == 0 ? deckA : deckB; }
    inline juce::Colour hotCue (int i)
    {
        static const juce::uint32 c[8] = { 0xffff3b4a, 0xffff9a2c, 0xffffe03a, 0xff44ff8f, 0xff2cd5ff, 0xff4a78ff, 0xffb45cff, 0xffff5cc8 };
        return juce::Colour (c[i & 7]);
    }
}

class ChoomLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ChoomLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool hover, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool hover, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return choom::mkFont (choom::FO ((float) juce::jmin (13, h / 2 + 2), juce::Font::bold)); }
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;
    juce::Slider::SliderLayout getSliderLayout (juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 14; }
};

/** Brushed-metal panel background used behind each hardware section. */
void paintPanel (juce::Graphics&, juce::Rectangle<float> r, float corner = 6.0f);
void paintLed (juce::Graphics&, juce::Rectangle<float> r, juce::Colour c, bool on);
}
