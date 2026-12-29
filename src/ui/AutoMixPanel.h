#pragma once
#include "LookAndFeel.h"
#include "../library/Library.h"
#include "TrackDrag.h"

namespace choom::ui
{
class AutoMixPanel final : public juce::Component, private juce::ListBoxModel, public juce::DragAndDropTarget
{
public:
    explicit AutoMixPanel (Library& library) : lib (library), queueList ("AutoMix sequence", this)
    {
        addAndMakeVisible (crateBox);
        addAndMakeVisible (outBars);
        addAndMakeVisible (inBars);
        addAndMakeVisible (queueList);
        addAndMakeVisible (startButton);
        addAndMakeVisible (holdButton);
        addAndMakeVisible (takeoverButton);
        addAndMakeVisible (nextButton);
        addAndMakeVisible (stopButton);
        addAndMakeVisible (upButton);
        addAndMakeVisible (downButton);
        addAndMakeVisible (status);

        crateBox.setTextWhenNothingSelected ("Choose a crate");
        outBars.addItem ("OUT 8 bars", 8);
        outBars.addItem ("OUT 16 bars", 16);
        outBars.addItem ("OUT 32 bars", 32);
        inBars.addItem ("IN 8 bars", 8);
        inBars.addItem ("IN 16 bars", 16);
        inBars.addItem ("IN 32 bars", 32);
        outBars.setSelectedId (16, juce::dontSendNotification);
        inBars.setSelectedId (16, juce::dontSendNotification);

        startButton.setButtonText ("START AUTOMIX");
        holdButton.setButtonText ("HOLD");
        takeoverButton.setButtonText ("TAKE OVER");
        nextButton.setButtonText ("NEXT");
        stopButton.setButtonText ("STOP");
        upButton.setButtonText ("UP");
        downButton.setButtonText ("DOWN");
        startButton.setColour (juce::TextButton::buttonOnColourId, Col::deckA);
        takeoverButton.setColour (juce::TextButton::buttonOnColourId, Col::amber);

        crateBox.onChange = [this] { loadCrate(); };
        startButton.onClick = [this]
        {
            if (onStart && crateBox.getSelectedId() > 0)
                onStart (crateBox.getText(), sequence, outBars.getSelectedId(), inBars.getSelectedId());
        };
        holdButton.onClick = [this] { if (onHold) onHold(); };
        takeoverButton.onClick = [this] { if (onTakeover) onTakeover(); };
        nextButton.onClick = [this] { if (onNext) onNext(); };
        stopButton.onClick = [this] { if (onStop) onStop(); };
        upButton.onClick = [this] { moveSelected (-1); };
        downButton.onClick = [this] { moveSelected (1); };

        refreshCrates();
        status.setText ("OFF  /  choose a crate", juce::dontSendNotification);
        status.setColour (juce::Label::textColourId, Col::dim);
        status.setFont (choom::mkFont (choom::FO (11.0f, juce::Font::bold)));
    }

    bool isInterestedInDragSource (const SourceDetails& details) override
    {
        return ! isRunning && ! trackPathsFromDragDescription (details.description).isEmpty();
    }
    void itemDragEnter (const SourceDetails&) override { dropHover = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { dropHover = false; repaint(); }
    void itemDropped (const SourceDetails& details) override
    {
        dropHover = false;
        if (isRunning) { repaint(); return; }
        const auto paths = trackPathsFromDragDescription (details.description);
        if (paths.isEmpty()) return;
        const auto local = details.localPosition;
        int insertAt = sequence.size();
        if (queueList.getBounds().contains (local))
        {
            const int row = queueList.getRowContainingPosition (local.x - queueList.getX(), local.y - queueList.getY());
            if (row >= 0) insertAt = row;
        }
        for (const auto& path : paths)
        {
            const juce::File file (path);
            if (! file.existsAsFile() || ! Library::isAudioFile (file)) continue;
            const int existing = sequence.indexOf (path);
            if (existing >= 0)
            {
                sequence.remove (existing);
                if (existing < insertAt) --insertAt;
            }
            sequence.insert (juce::jlimit (0, sequence.size(), insertAt++), path);
        }
        commitSequence();
    }

    std::function<void (const juce::String&, const juce::StringArray&, int, int)> onStart;
    std::function<void()> onHold, onTakeover, onNext, onStop;
    std::function<void (const juce::StringArray&)> onSequenceChanged;

    void refreshCrates()
    {
        const auto previous = crateBox.getText();
        crateBox.clear (juce::dontSendNotification);
        int id = 1;
        for (const auto& crate : lib.crates)
            crateBox.addItem (crate.name, id++);
        if (crateBox.getNumItems() > 0)
        {
            int oldId = 0;
            for (int i = 0; i < crateBox.getNumItems(); ++i)
                if (crateBox.getItemText (i) == previous)
                {
                    oldId = i + 1;
                    break;
                }
            crateBox.setSelectedId (oldId > 0 ? oldId : 1, juce::dontSendNotification);
            loadCrate();
        }
        else
        {
            sequence.clear();
            queueList.updateContent();
            startButton.setEnabled (false);
        }
    }

    void setStatus (const juce::String& text, bool running = false, bool held = false,
                    const juce::String& diagnosticTooltip = {})
    {
        status.setText (text, juce::dontSendNotification);
        status.setTooltip (diagnosticTooltip.isEmpty() ? text : diagnosticTooltip);
        holdButton.setButtonText (held ? "RESUME" : "HOLD");
        startButton.setEnabled (! running && sequence.size() >= 2);
        crateBox.setEnabled (! running);
        upButton.setEnabled (! running);
        downButton.setEnabled (! running);
        nextButton.setEnabled (text.startsWithIgnoreCase ("READY") && ! held);
        holdButton.setEnabled (running && (held || text.startsWithIgnoreCase ("READY")
                                           || text.startsWithIgnoreCase ("MIXING")));
        takeoverButton.setEnabled (running);
        stopButton.setEnabled (running);
        isRunning = running;
    }

    const juce::StringArray& getSequence() const noexcept { return sequence; }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Col::panel);
        g.setColour (Col::edge);
        g.drawRect (getLocalBounds());
        if (dropHover)
        {
            g.setColour (Col::deckA.withAlpha (0.8f));
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), 5.0f, 2.0f);
        }
        g.setColour (Col::deckA);
        g.setFont (choom::mkFont (choom::FO (12.0f, juce::Font::bold)));
        g.drawText ("AUTOMIX  /  TWO-DECK PERFORMANCE", 8, 4, getWidth() - 16, 18,
                    juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        r.removeFromTop (20);
        auto source = r.removeFromTop (25);
        crateBox.setBounds (source.removeFromTop (25));
        r.removeFromTop (4);
        auto timing = r.removeFromTop (24);
        outBars.setBounds (timing.removeFromLeft (timing.getWidth() / 2).reduced (1));
        inBars.setBounds (timing.reduced (1));
        r.removeFromTop (4);
        auto actions = r.removeFromBottom (27);
        const int w = actions.getWidth() / 5;
        startButton.setBounds (actions.removeFromLeft (w).reduced (1));
        holdButton.setBounds (actions.removeFromLeft (w).reduced (1));
        takeoverButton.setBounds (actions.removeFromLeft (w).reduced (1));
        nextButton.setBounds (actions.removeFromLeft (w).reduced (1));
        stopButton.setBounds (actions.reduced (1));
        r.removeFromBottom (4);
        auto reorder = r.removeFromBottom (22);
        upButton.setBounds (reorder.removeFromLeft (44).reduced (1));
        downButton.setBounds (reorder.removeFromLeft (54).reduced (1));
        status.setBounds (reorder.reduced (2, 0));
        r.removeFromBottom (3);
        queueList.setBounds (r);
    }

private:
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override
    {
        juce::StringArray paths;
        for (int i = 0; i < rows.size(); ++i)
            if (rows[i] >= 0 && rows[i] < sequence.size())
                paths.addIfNotAlreadyThere (sequence[rows[i]]);
        return makeTrackDragDescription (paths);
    }

    void commitSequence()
    {
        if (auto* crate = lib.findCrate (crateBox.getText()))
        {
            crate->paths = sequence;
            lib.markDirty();
            lib.saveIfDirty();
        }
        queueList.updateContent();
        if (sequence.size() > 0)
            queueList.selectRow (juce::jlimit (0, sequence.size() - 1, queueList.getSelectedRow()));
        startButton.setEnabled (! isRunning && sequence.size() >= 2);
        if (onSequenceChanged) onSequenceChanged (sequence);
    }

    int getNumRows() override { return sequence.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, sequence.size())) return;
        if (selected) g.fillAll (Col::deckA.withAlpha (0.18f));
        else if ((row & 1) != 0) g.fillAll (Col::panelHi.withAlpha (0.35f));
        const juce::File file (sequence[row]);
        auto* info = lib.find (sequence[row]);
        const auto title = info != nullptr ? info->title : file.getFileNameWithoutExtension();
        const auto artist = info != nullptr ? info->artist : juce::String();
        g.setColour (selected ? Col::text : Col::dim);
        g.setFont (choom::mkFont (choom::FO (10.5f, selected ? juce::Font::bold : juce::Font::plain)));
        g.drawFittedText (juce::String (row + 1).paddedLeft ('0', 2) + "   " + title
                          + (artist.isNotEmpty() ? "  /  " + artist : ""),
                          5, 0, width - 10, height, juce::Justification::centredLeft, 1);
    }

    void loadCrate()
    {
        sequence.clear();
        if (auto* crate = lib.findCrate (crateBox.getText()))
            sequence = crate->paths;
        queueList.updateContent();
        if (sequence.size() > 0) queueList.selectRow (0);
        startButton.setEnabled (sequence.size() >= 2);
        if (onSequenceChanged) onSequenceChanged (sequence);
    }

    void moveSelected (int direction)
    {
        const int selected = queueList.getSelectedRow();
        const int target = selected + direction;
        if (! juce::isPositiveAndBelow (selected, sequence.size())
            || ! juce::isPositiveAndBelow (target, sequence.size())) return;
        const auto previous = sequence[selected];
        sequence.set (selected, sequence[target]);
        sequence.set (target, previous);
        queueList.updateContent();
        queueList.selectRow (target);
        commitSequence();
    }

    Library& lib;
    juce::ComboBox crateBox, outBars, inBars;
    juce::ListBox queueList;
    juce::TextButton startButton, holdButton, takeoverButton, nextButton, stopButton, upButton, downButton;
    juce::Label status;
    juce::StringArray sequence;
    bool isRunning = false, dropHover = false;
};
}
