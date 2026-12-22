#include "LookAndFeel.h"

namespace choom::ui
{
ChoomLookAndFeel::ChoomLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Col::bg);
    setColour (juce::Slider::rotarySliderFillColourId, Col::deckA);
    setColour (juce::Slider::thumbColourId, Col::text);
    setColour (juce::TextButton::buttonColourId, Col::panelHi);
    setColour (juce::TextButton::buttonOnColourId, Col::deckA);
    setColour (juce::TextButton::textColourOffId, Col::text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    setColour (juce::Label::textColourId, Col::dim);
    setColour (juce::ComboBox::backgroundColourId, Col::panelHi);
    setColour (juce::ComboBox::textColourId, Col::text);
    setColour (juce::ComboBox::outlineColourId, Col::edge);
    setColour (juce::PopupMenu::backgroundColourId, Col::panel);
    setColour (juce::PopupMenu::textColourId, Col::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Col::deckA.darker (0.5f));
    setColour (juce::TextEditor::backgroundColourId, Col::bg);
    setColour (juce::TextEditor::textColourId, Col::text);
    setColour (juce::TextEditor::outlineColourId, Col::edge);
    setColour (juce::ListBox::backgroundColourId, Col::bg);
    setColour (juce::TableHeaderComponent::backgroundColourId, Col::panelHi);
    setColour (juce::TableHeaderComponent::textColourId, Col::text);
    {   // prefer the Windows UI font when present, otherwise keep the platform default so text is never lost
        const auto names = juce::Font::findAllTypefaceNames();
        for (auto* n : { "Segoe UI", "Inter", "Open Sans", "DejaVu Sans" }) if (names.contains (n)) { setDefaultSansSerifTypefaceName (n); break; }
    }
}

void paintPanel (juce::Graphics& g, juce::Rectangle<float> r, float c)
{
    g.setGradientFill (juce::ColourGradient (Col::panelHi.brighter (0.05f), r.getX(), r.getY(), Col::panel.darker (0.2f), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, c);
    juce::Random rnd (42);                                  // fine brushed-metal streaks
    g.setColour (juce::Colours::white.withAlpha (0.018f));
    for (int i = 0; i < (int) r.getHeight(); i += 3) g.drawHorizontalLine ((int) r.getY() + i, r.getX() + 2, r.getRight() - 2);
    g.setColour (Col::edge); g.drawRoundedRectangle (r.reduced (0.5f), c, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.05f)); g.drawLine (r.getX() + c, r.getY() + 1.5f, r.getRight() - c, r.getY() + 1.5f);
}

void paintLed (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, bool on)
{
    if (on)
    {
        g.setColour (c.withAlpha (0.25f)); g.fillRoundedRectangle (r.expanded (2.5f), 3.0f);
        g.setColour (c); g.fillRoundedRectangle (r, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.5f)); g.fillRoundedRectangle (r.reduced (r.getWidth() * 0.3f, r.getHeight() * 0.3f), 1.0f);
    }
    else { g.setColour (c.darker (2.2f)); g.fillRoundedRectangle (r, 2.0f); }
}

void ChoomLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float d = std::min (b.getWidth(), b.getHeight()), r = d * 0.5f;
    const auto c = b.getCentre();
    const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    const bool bipolar = s.getProperties().getWithDefault ("bipolar", false);
    const float ang = a0 + pos * (a1 - a0);

    // value ring
    juce::Path track; track.addCentredArc (c.x, c.y, r - 1.5f, r - 1.5f, 0, a0, a1, true);
    g.setColour (juce::Colours::black.withAlpha (0.8f)); g.strokePath (track, juce::PathStrokeType (3.5f));
    juce::Path val;
    const float from = bipolar ? (a0 + a1) * 0.5f : a0;
    val.addCentredArc (c.x, c.y, r - 1.5f, r - 1.5f, 0, std::min (from, ang), std::max (from, ang), true);
    g.setColour (accent); g.strokePath (val, juce::PathStrokeType (3.5f));

    // metal body
    const float br = r - 6.0f;
    g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillEllipse (c.x - br - 1, c.y - br + 2, br * 2 + 2, br * 2 + 2);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4b4f57), c.x - br * 0.6f, c.y - br, juce::Colour (0xff17181c), c.x + br * 0.6f, c.y + br, false));
    g.fillEllipse (c.x - br, c.y - br, br * 2, br * 2);
    g.setColour (juce::Colour (0xff0d0e10)); g.drawEllipse (c.x - br, c.y - br, br * 2, br * 2, 1.2f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3d44), c.x, c.y - br * 0.8f, juce::Colour (0xff202227), c.x, c.y + br * 0.8f, false));
    g.fillEllipse (c.x - br * 0.78f, c.y - br * 0.78f, br * 1.56f, br * 1.56f);
    for (int i = 0; i < 36; ++i)                                           // knurled rim
    {
        const float a = i * juce::MathConstants<float>::twoPi / 36.0f;
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawLine (c.x + std::cos (a) * br * 0.80f, c.y + std::sin (a) * br * 0.80f, c.x + std::cos (a) * br * 0.97f, c.y + std::sin (a) * br * 0.97f, 0.7f);
    }
    // pointer
    const float pa = ang - juce::MathConstants<float>::halfPi;
    g.setColour (juce::Colours::white); g.drawLine (c.x + std::cos (pa) * br * 0.35f, c.y + std::sin (pa) * br * 0.35f, c.x + std::cos (pa) * br * 0.86f, c.y + std::sin (pa) * br * 0.86f, 2.4f);
}

void ChoomLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle st, juce::Slider& s)
{
    const bool vert = (st == juce::Slider::LinearVertical);
    const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    if (vert)
    {
        const float cx = b.getCentreX(), top = b.getY() + 10.0f, bot = b.getBottom() - 10.0f;
        g.setColour (juce::Colours::black); g.fillRoundedRectangle (cx - 3.0f, top - 4, 6.0f, bot - top + 8, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        for (int i = 0; i <= 10; ++i) { const float ty = top + (bot - top) * i / 10.0f; g.drawHorizontalLine ((int) ty, cx - 12.0f, cx - 6.0f); g.drawHorizontalLine ((int) ty, cx + 6.0f, cx + 12.0f); }
        g.setColour (accent.withAlpha (0.8f)); g.drawHorizontalLine ((int) (top + (bot - top) * 0.5f), cx - 14.0f, cx + 14.0f);
        const float cw = juce::jmin (b.getWidth() - 2.0f, 34.0f), ch = 40.0f, cy = pos - ch * 0.5f;
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (cx - cw * 0.5f + 1, cy + 3, cw, ch, 3.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a5e66), cx, cy, juce::Colour (0xff1c1d21), cx, cy + ch, false));
        g.fillRoundedRectangle (cx - cw * 0.5f, cy, cw, ch, 3.0f);
        g.setColour (juce::Colours::black); g.drawRoundedRectangle (cx - cw * 0.5f, cy, cw, ch, 3.0f, 1.0f);
        for (int i = 0; i < 5; ++i) { g.setColour (juce::Colours::black.withAlpha (0.55f)); g.drawHorizontalLine ((int) (cy + 6 + i * 6), cx - cw * 0.5f + 3, cx + cw * 0.5f - 3); }
        g.setColour (juce::Colours::white); g.fillRect (cx - cw * 0.5f + 2, cy + ch * 0.5f - 1.0f, cw - 4, 2.0f);
    }
    else
    {
        const float cy = b.getCentreY(), l = b.getX() + 16.0f, r = b.getRight() - 16.0f;
        g.setColour (juce::Colours::black); g.fillRoundedRectangle (l - 4, cy - 3.5f, r - l + 8, 7.0f, 3.5f);
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        for (int i = 0; i <= 10; ++i) { const float tx = l + (r - l) * i / 10.0f; g.drawVerticalLine ((int) tx, cy - 14.0f, cy - 7.0f); g.drawVerticalLine ((int) tx, cy + 7.0f, cy + 14.0f); }
        const float cw = 30.0f, ch = juce::jmin (b.getHeight() - 2.0f, 40.0f), cx = pos;
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (cx - cw * 0.5f + 1, cy - ch * 0.5f + 3, cw, ch, 3.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a5e66), cx - cw * 0.5f, cy, juce::Colour (0xff1c1d21), cx + cw * 0.5f, cy, false));
        g.fillRoundedRectangle (cx - cw * 0.5f, cy - ch * 0.5f, cw, ch, 3.0f);
        g.setColour (juce::Colours::black); g.drawRoundedRectangle (cx - cw * 0.5f, cy - ch * 0.5f, cw, ch, 3.0f, 1.0f);
        for (int i = 0; i < 4; ++i) { g.setColour (juce::Colours::black.withAlpha (0.55f)); g.drawVerticalLine ((int) (cx - 9 + i * 6), cy - ch * 0.5f + 4, cy + ch * 0.5f - 4); }
        g.setColour (juce::Colours::white); g.fillRect (cx - 1.0f, cy - ch * 0.5f + 2, 2.0f, ch - 4);
    }
}

void ChoomLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hover, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool enabled = b.isEnabled();
    const bool on = b.getToggleState();
    const auto accent = b.findColour (juce::TextButton::buttonOnColourId).withMultipliedSaturation (enabled ? 1.0f : 0.25f);
    auto base = b.findColour (juce::TextButton::buttonColourId);
    if (! enabled) base = base.darker (0.65f);
    if (down && enabled) base = base.darker (0.3f); else if (hover && enabled) base = base.brighter (0.12f);
    g.setColour (juce::Colours::black.withAlpha (enabled ? 0.5f : 0.22f)); g.fillRoundedRectangle (r.translated (0, 1.5f), 4.0f);
    if (on)
    {
        g.setColour (accent.withAlpha (enabled ? 0.28f : 0.08f)); g.fillRoundedRectangle (r.expanded (enabled ? 1.5f : 0.0f), 5.0f);
        g.setGradientFill (juce::ColourGradient (accent.brighter (enabled ? 0.25f : 0.05f), r.getX(), r.getY(), accent.darker (0.35f), r.getX(), r.getBottom(), false));
    }
    else g.setGradientFill (juce::ColourGradient (base.brighter (enabled ? 0.18f : 0.02f), r.getX(), r.getY(), base.darker (0.35f), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour ((on ? accent.brighter (0.4f) : Col::edge).withAlpha (enabled ? 1.0f : 0.35f)); g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (enabled ? (on ? 0.25f : 0.08f) : 0.025f)); g.drawLine (r.getX() + 4, r.getY() + 1.5f, r.getRight() - 4, r.getY() + 1.5f);
}

void ChoomLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const auto colour = b.getToggleState() ? b.findColour (juce::TextButton::textColourOnId) : b.findColour (juce::TextButton::textColourOffId);
    g.setColour (colour.withAlpha (b.isEnabled() ? 1.0f : 0.35f));
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.drawText (b.getButtonText(), b.getLocalBounds().reduced (2, 0), juce::Justification::centred, true);
}

void ChoomLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& cb)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setGradientFill (juce::ColourGradient (Col::panelHi.brighter (0.1f), 0, 0, Col::panel, 0, (float) h, false)); g.fillRoundedRectangle (r, 4.0f);
    g.setColour (Col::edge); g.drawRoundedRectangle (r, 4.0f, 1.0f);
    juce::Path p; const float cx = w - 12.0f, cy = h * 0.5f; p.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
    g.setColour (cb.findColour (juce::ComboBox::textColourId)); g.fillPath (p);
}

void ChoomLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& l)
{
    g.fillAll (l.findColour (juce::Label::backgroundColourId));
    g.setColour (l.findColour (juce::Label::textColourId));
    g.setFont (l.getFont());
    g.drawText (l.getText(), l.getLocalBounds(), l.getJustificationType(), true);
}

juce::Slider::SliderLayout ChoomLookAndFeel::getSliderLayout (juce::Slider& s)
{
    juce::Slider::SliderLayout l; l.sliderBounds = s.getLocalBounds(); return l;
}
}
