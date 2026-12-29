#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "LookAndFeel.h"

namespace choom::ui
{
// A chrome-only host. MainComponent owns the content; this class controls presentation.
class PanelHost final : public juce::Component
{
public:
    using GroupSelection = std::function<void (PanelHost&, bool additiveToggle)>;
    using GroupDrag = std::function<void (PanelHost&, juce::Point<int>)>;

    PanelHost (juce::String panelTitle, juce::Component& panelContent,
               std::function<void()> changed = {},
               GroupSelection selection = {}, GroupDrag groupDrag = {})
        : title (std::move (panelTitle)), content (panelContent), onChanged (std::move (changed)),
          onGroupSelection (std::move (selection)), onGroupDrag (std::move (groupDrag))
    {
        setOpaque (false);
        addAndMakeVisible (content);
        content.addMouseListener (this, true);
        resizeGripComponent.setInterceptsMouseClicks (true, false);
        resizeGripComponent.setMouseCursor (juce::MouseCursor::BottomRightCornerResizeCursor);
        addAndMakeVisible (resizeGripComponent);
        resizeGripComponent.addMouseListener (this, false);
        setSize (320, 220);
    }

    ~PanelHost() override
    {
        content.setVisible (false);
        content.setBounds (0, 0, 0, 0);
        content.removeMouseListener (this);
        resizeGripComponent.removeMouseListener (this);
        removeChildComponent (&resizeGripComponent);
        removeChildComponent (&content);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Col::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
        g.setColour (groupSelected ? Col::deckA : Col::edge);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (groupSelected ? 1.5f : 0.5f),
                                5.0f, groupSelected ? 2.0f : 1.0f);
        g.setColour (Col::panelHi);
        g.fillRoundedRectangle (getLocalBounds().removeFromTop (headerHeight).toFloat(), 5.0f);
        g.setColour (Col::text);
        g.setFont (choom::mkFont (choom::FO (12.0f, juce::Font::bold)));
        g.drawText (title, 10, 0, juce::jmax (0, getWidth() - 30), headerHeight,
                    juce::Justification::centredLeft);
        g.setColour (Col::dim);
        g.drawLine ((float) getWidth() - 12.0f, (float) getHeight() - 5.0f,
                    (float) getWidth() - 5.0f, (float) getHeight() - 12.0f, 1.4f);
        g.drawLine ((float) getWidth() - 17.0f, (float) getHeight() - 5.0f,
                    (float) getWidth() - 5.0f, (float) getHeight() - 17.0f, 1.4f);
    }

    void resized() override
    {
        content.setBounds (getLocalBounds().withTrimmedTop (headerHeight).reduced (2));
        resizeGripComponent.setBounds (getWidth() - resizeGrip, getHeight() - resizeGrip, resizeGrip, resizeGrip);
        content.setVisible (! collapsed);
    }

    void setGroupSelected (bool shouldBeSelected)
    {
        if (groupSelected == shouldBeSelected) return;
        groupSelected = shouldBeSelected;
        repaint();
    }

    bool isGroupSelected() const noexcept { return groupSelected; }
    bool isCollapsed() const noexcept { return collapsed; }
    int expandedHeightForState() const noexcept { return expandedHeight; }
    void restoreWorkspaceState (juce::Rectangle<int> bounds, bool shouldCollapse, int savedExpandedHeight)
    {
        collapsed = shouldCollapse;
        expandedHeight = juce::jmax (minimumHeight, savedExpandedHeight);
        if (collapsed) bounds.setHeight (headerHeight);
        else bounds.setHeight (juce::jmax (minimumHeight, bounds.getHeight()));
        setBounds (bounds);
        resized();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto local = e.getEventRelativeTo (this);
        const bool inHeader = local.y >= 0 && local.y < headerHeight;
        // Resizing is only initiated by the dedicated grip, never by a control
        // that happens to occupy the panel's bottom-right corner.
        resizing = ! collapsed && e.eventComponent == &resizeGripComponent;
        dragging = ! resizing && inHeader;

        if (dragging)
        {
            const bool additive = e.mods.isCtrlDown();
            if (onGroupSelection) onGroupSelection (*this, additive);
            dragging = ! additive;
        }

        dragStart = getBounds();
        pointerStart = e.getScreenPosition();
        if (dragging || resizing) toFront (false);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging && ! resizing) return;
        const auto delta = e.getScreenPosition() - pointerStart;
        if (dragging)
        {
            auto b = dragStart;
            b.setPosition (dragStart.getPosition() + delta);
            constrainToParent (b);
            const auto appliedDelta = b.getPosition() - getBounds().getPosition();
            setBounds (b);
            if (onGroupDrag && appliedDelta != juce::Point<int>())
                onGroupDrag (*this, appliedDelta);
        }
        else
        {
            auto b = dragStart;
            b.setSize (juce::jmax (minimumWidth, dragStart.getWidth() + delta.x),
                       juce::jmax (minimumHeight, dragStart.getHeight() + delta.y));
            constrainToParent (b);
            setBounds (b);
        }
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
        const auto local = e.getEventRelativeTo (this);
        if (local.y < 0 || local.y >= headerHeight) return;
        collapsed = ! collapsed;
        if (collapsed) expandedHeight = getHeight();
        setSize (getWidth(), collapsed ? headerHeight : juce::jmax (minimumHeight, expandedHeight));
        resized();
        if (onChanged) onChanged();
    }

private:
    static constexpr int headerHeight = 25, resizeGrip = 18, minimumWidth = 180, minimumHeight = 100;

    void constrainToParent (juce::Rectangle<int>& bounds) const
    {
        if (auto* parent = getParentComponent())
        {
            const auto area = parent->getLocalBounds();
            bounds.setX (juce::jlimit (area.getX() - bounds.getWidth() + 48,
                                       area.getRight() - 48, bounds.getX()));
            bounds.setY (juce::jlimit (area.getY(), area.getBottom() - headerHeight, bounds.getY()));
        }
    }

    juce::String title;
    juce::Component& content;
    juce::Component resizeGripComponent;
    std::function<void()> onChanged;
    GroupSelection onGroupSelection;
    GroupDrag onGroupDrag;
    juce::Rectangle<int> dragStart;
    juce::Point<int> pointerStart;
    int expandedHeight = 220;
    bool dragging = false, resizing = false, collapsed = false, groupSelected = false;
};
}
