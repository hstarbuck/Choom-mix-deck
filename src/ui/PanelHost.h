#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "LookAndFeel.h"

namespace choom::ui
{
// A chrome-only host. The MainComponent retains ownership of the content component;
// this class only reparents it and controls its presentation on the message thread.
class PanelHost final : public juce::Component
{
public:
    PanelHost (juce::String panelTitle, juce::Component& panelContent, std::function<void()> changed = {})
        : title (std::move (panelTitle)), content (panelContent), onChanged (std::move (changed))
    {
        setOpaque (false);
        addAndMakeVisible (content);\n        content.addMouseListener (this, true);
        setSize (320, 220);
    }

    ~PanelHost() override
    {
        // Content lifetime belongs to MainComponent. Detach before the host is destroyed.
        content.setVisible (false);
        content.setBounds (0, 0, 0, 0);
        content.removeMouseListener (this);\n        removeChildComponent (&content);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Col::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
        g.setColour (Col::edge);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 5.0f, 1.0f);
        g.setColour (Col::panelHi);
        g.fillRoundedRectangle (getLocalBounds().removeFromTop (headerHeight).toFloat(), 5.0f);
        g.setColour (Col::text);
        g.setFont (choom::mkFont (choom::FO (12.0f, juce::Font::bold)));
        g.drawText (title, 10, 0, juce::jmax (0, getWidth() - 30), headerHeight, juce::Justification::centredLeft);
        g.setColour (Col::dim);
        g.drawLine ((float) getWidth() - 12.0f, (float) getHeight() - 5.0f,
                    (float) getWidth() - 5.0f, (float) getHeight() - 12.0f, 1.4f);
        g.drawLine ((float) getWidth() - 17.0f, (float) getHeight() - 5.0f,
                    (float) getWidth() - 5.0f, (float) getHeight() - 17.0f, 1.4f);
    }

    void resized() override
    {
        content.setBounds (getLocalBounds().withTrimmedTop (headerHeight).reduced (2));
        content.setVisible (! collapsed);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragStart = getBounds();
        pointerStart = e.getScreenPosition();
        resizing = ! collapsed && e.x >= getWidth() - resizeGrip && e.y >= getHeight() - resizeGrip;
        dragging = ! resizing && e.y < headerHeight;
        if (dragging || resizing) toFront (false);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging && ! resizing) return;
        auto delta = e.getScreenPosition() - pointerStart;
        auto b = dragStart;
        if (dragging)
            b.setPosition (dragStart.getPosition() + delta);
        else
        {
            b.setSize (juce::jmax (minimumWidth, dragStart.getWidth() + delta.x),
                       juce::jmax (minimumHeight, dragStart.getHeight() + delta.y));
        }
        if (auto* p = getParentComponent())
        {
            auto parentBounds = p->getLocalBounds();
            b.setX (juce::jlimit (parentBounds.getX() - b.getWidth() + 48, parentBounds.getRight() - 48, b.getX()));
            b.setY (juce::jlimit (parentBounds.getY(), parentBounds.getBottom() - headerHeight, b.getY()));
        }
        setBounds (b);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging || resizing)
        {
            dragging = resizing = false;
            if (onChanged) onChanged();
        }
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.y >= headerHeight) return;
        collapsed = ! collapsed;
        if (collapsed) expandedHeight = getHeight();
        setSize (getWidth(), collapsed ? headerHeight : juce::jmax (minimumHeight, expandedHeight));
        resized();
        if (onChanged) onChanged();
    }

    bool isCollapsed() const noexcept { return collapsed; }

private:
    static constexpr int headerHeight = 25, resizeGrip = 18, minimumWidth = 180, minimumHeight = 100;
    juce::String title;
    juce::Component& content;
    std::function<void()> onChanged;
    juce::Rectangle<int> dragStart;
    juce::Point<int> pointerStart;
    int expandedHeight = 220;
    bool dragging = false, resizing = false, collapsed = false;
};
}
