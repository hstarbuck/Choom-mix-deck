#include "LibraryPanel.h"
#include "../engine/TrackData.h"

namespace choom::ui
{
LibraryPanel::LibraryPanel (Library& l, juce::AudioFormatManager& fm, juce::ThreadPool& p)
    : lib (l), formats (fm), pool (p), table ("tracks", this), crateList ("crates", &crateModel)
{
    auto& h = table.getHeader();
    h.addColumn ("TITLE", 1, 260, 80, 600, juce::TableHeaderComponent::defaultFlags);
    h.addColumn ("ARTIST", 2, 160, 60, 400, juce::TableHeaderComponent::defaultFlags);
    h.addColumn ("BPM", 3, 60, 40, 120, juce::TableHeaderComponent::defaultFlags);
    h.addColumn ("KEY", 4, 70, 40, 140, juce::TableHeaderComponent::defaultFlags);
    h.addColumn ("TIME", 5, 56, 40, 120, juce::TableHeaderComponent::defaultFlags);
    h.setSortColumnId (1, true);
    table.setRowHeight (22); table.setMultipleSelectionEnabled (true);
    crateList.setRowHeight (22);
    for (auto* c : { (juce::Component*) &table, (juce::Component*) &crateList, (juce::Component*) &search, (juce::Component*) &addFiles, (juce::Component*) &addFolder, (juce::Component*) &loadA, (juce::Component*) &loadB, (juce::Component*) &newCrateBtn, (juce::Component*) &wallBtn, (juce::Component*) &wallContext, (juce::Component*) &wallJourney, (juce::Component*) &wallPriority, (juce::Component*) &buildWallBtn, (juce::Component*) &skipWallBtn, (juce::Component*) &wallGoodBtn, (juce::Component*) &wallBadBtn, (juce::Component*) &selectAllBtn, (juce::Component*) &clearSelectionBtn, (juce::Component*) &removeSelectedBtn }) addAndMakeVisible (*c);
    search.setTextToShowWhenEmpty ("Search title / artist...", Col::dim); search.addListener (this);
    loadA.setColour (juce::TextButton::buttonOnColourId, Col::deckA); loadB.setColour (juce::TextButton::buttonOnColourId, Col::deckB);
    loadA.onClick = [this] { loadRow (wallMode ? wallSelected : table.getSelectedRow(), 0); }; loadB.onClick = [this] { loadRow (wallMode ? wallSelected : table.getSelectedRow(), 1); };
    addFiles.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Add audio files", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectMultipleItems | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc) { import (fc.getResults(), false); });
    };
    addFolder.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Add folder", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc) { import (fc.getResults(), true); });
    };
    newCrateBtn.onClick = [this] { newCrate(); };
    selectAllBtn.onClick = [this] { selectAllVisibleRows(); };
    clearSelectionBtn.onClick = [this] { clearTableSelection(); };
    removeSelectedBtn.setColour (juce::TextButton::buttonOnColourId, Col::red);
    removeSelectedBtn.onClick = [this] { removeSelectedRows(); };
    wallContext.addItem ("AT HOME", 1); wallContext.addItem ("AT THE STUDIO", 2); wallContext.addItem ("LIVE", 3);
    wallJourney.addItem ("FAMILIAR TERRITORY", 1); wallJourney.addItem ("CROSS-GENRE EXPLORATION", 2);
    wallJourney.addItem ("CONTRAST & SURPRISE", 3); wallJourney.addItem ("OPEN EXPLORATION", 4);
    wallPriority.addItem ("RHYTHM & BPM", 1); wallPriority.addItem ("HARMONIC FLOW", 2);
    wallPriority.addItem ("GENRE & IDENTITY", 3); wallPriority.addItem ("ENERGY & ATMOSPHERE", 4);
    wallPriority.addItem ("UNEXPECTED CONNECTIONS", 5);
    wallContext.setSelectedId (1); wallJourney.setSelectedId (4); wallPriority.setSelectedId (5);
    for (auto* combo : { &wallContext, &wallJourney, &wallPriority })
    {
        combo->setColour (juce::ComboBox::backgroundColourId, Col::panelHi);
        combo->setColour (juce::ComboBox::textColourId, Col::text);
        combo->setColour (juce::ComboBox::outlineColourId, Col::edge);
        combo->setColour (juce::ComboBox::arrowColourId, Col::amber);
    }
    buildWallBtn.setColour (juce::TextButton::buttonOnColourId, Col::deckA);
    wallGoodBtn.setClickingTogglesState (true);
    wallBadBtn.setClickingTogglesState (true);
    wallGoodBtn.setColour (juce::TextButton::buttonOnColourId, Col::led);
    wallGoodBtn.setColour (juce::TextButton::textColourOffId, Col::dim);
    wallBadBtn.setColour (juce::TextButton::buttonOnColourId, Col::red);
    wallBadBtn.setColour (juce::TextButton::textColourOffId, Col::dim);
    wallGoodBtn.onClick = [this]
    {
        const auto path = selectedPath();
        if (path.isEmpty()) return;
        if (wallGoodBtn.getToggleState())
        {
            wallPositive.addIfNotAlreadyThere (path); wallNegative.removeString (path);
            wallBadBtn.setToggleState (false, juce::dontSendNotification);
        }
        else wallPositive.removeString (path);
        while (wallPositive.size() > 16) wallPositive.remove (0);
        rebuildWallOrder(); repaint();
    };
    wallBadBtn.onClick = [this]
    {
        const auto path = selectedPath();
        if (path.isEmpty()) return;
        if (wallBadBtn.getToggleState())
        {
            wallNegative.addIfNotAlreadyThere (path); wallPositive.removeString (path);
            wallGoodBtn.setToggleState (false, juce::dontSendNotification);
        }
        else wallNegative.removeString (path);
        while (wallNegative.size() > 16) wallNegative.remove (0);
        rebuildWallOrder(); repaint();
    };

    skipWallBtn.setColour (juce::TextButton::buttonColourId, Col::panelHi);
    skipWallBtn.setColour (juce::TextButton::textColourOffId, Col::dim);
    buildWallBtn.onClick = [this]
    {
        wallSetupComplete = true;
        wallContext.setVisible (false); wallJourney.setVisible (false); wallPriority.setVisible (false); buildWallBtn.setVisible (false); skipWallBtn.setVisible (false);
        rebuildWallOrder(); requestVisibleArtwork(); loadA.setEnabled (wallSelected >= 0); loadB.setEnabled (wallSelected >= 0);
        wallGoodBtn.setEnabled (wallSelected >= 0); wallBadBtn.setEnabled (wallSelected >= 0); resized(); repaint();
    };
    skipWallBtn.onClick = [this]
    {
        wallContext.setSelectedId (1); wallJourney.setSelectedId (4); wallPriority.setSelectedId (5);
        wallSetupComplete = true;
        rebuildWallOrder(); requestVisibleArtwork(); loadA.setEnabled (wallSelected >= 0); loadB.setEnabled (wallSelected >= 0);
        wallGoodBtn.setEnabled (wallSelected >= 0); wallBadBtn.setEnabled (wallSelected >= 0); resized(); repaint();
    };
    wallBtn.setClickingTogglesState (true); wallBtn.setToggleState (true, juce::dontSendNotification);
    wallBtn.setColour (juce::TextButton::buttonOnColourId, Col::deckA);
    wallBtn.setButtonText ("SHOW LIST");
    wallContext.setVisible (true); wallJourney.setVisible (true); wallPriority.setVisible (true); buildWallBtn.setVisible (true); skipWallBtn.setVisible (true);
    wallBtn.onClick = [this] { wallMode = wallBtn.getToggleState(); wallBtn.setButtonText (wallMode ? "SHOW LIST" : "SHOW WALL"); table.setVisible (! wallMode); resized(); repaint(); };
    startTimerHz (4);
    refresh();
}

void LibraryPanel::import (const juce::Array<juce::File>& files, bool folder)
{
    if (files.isEmpty()) return;

    const auto aliveFlag = alive;
    const auto generation = importGeneration;
    const unsigned myGeneration = generation->fetch_add (1, std::memory_order_acq_rel) + 1;
    auto* self = this;
    auto* fm = &formats;
    const auto inputs = files;
    addFiles.setEnabled (false);
    addFolder.setEnabled (false);
    addFiles.setButtonText ("IMPORTING...");
    addFolder.setButtonText (folder ? "SCANNING..." : "IMPORTING...");

    pool.addJob ([aliveFlag, generation, myGeneration, self, fm, inputs, folder]
    {
        const auto cancelled = [aliveFlag, generation, myGeneration]
        {
            return ! aliveFlag->load (std::memory_order_acquire)
                || generation->load (std::memory_order_acquire) != myGeneration;
        };

        juce::Array<juce::File> candidates;
        for (const auto& input : inputs)
        {
            if (cancelled()) return;
            if (input.isDirectory())
                input.findChildFiles (candidates, juce::File::findFiles, folder, "*");
            else
                candidates.add (input);
        }

        std::vector<PreparedTrackInfo> prepared;
        prepared.reserve ((size_t) candidates.size());
        for (const auto& file : candidates)
        {
            if (cancelled()) return;
            if (! Library::isAudioFile (file)) continue;

            PreparedTrackInfo item;
            item.path = file.getFullPathName();
            try
            {
                const auto tags = TrackData::readTags (file, *fm);
                item.title = tags.title;
                item.artist = tags.artist;
                item.album = tags.album;
            }
            catch (...) {}

            try
            {
                std::unique_ptr<juce::AudioFormatReader> reader (fm->createReaderFor (file));
                if (reader != nullptr && reader->sampleRate > 0.0)
                {
                    item.sampleRate = reader->sampleRate;
                    item.duration = (double) reader->lengthInSamples / reader->sampleRate;
                }
            }
            catch (...) {}

            // Snapshot file identity after metadata extraction so a concurrently
            // replaced file is not cached against the earlier version's timestamp.
            item.size = file.getSize();
            item.mtime = file.getLastModificationTime().toMilliseconds();
            if (cancelled()) return;
            prepared.push_back (std::move (item));
        }

        auto batchSource = std::make_shared<std::vector<PreparedTrackInfo>> (std::move (prepared));
        juce::MessageManager::callAsync ([aliveFlag, generation, myGeneration, self, batchSource]
        {
            if (! aliveFlag->load (std::memory_order_acquire)
                || generation->load (std::memory_order_acquire) != myGeneration) return;
            self->applyImportBatch (batchSource, 0, generation, myGeneration);
        });
    });
}

void LibraryPanel::applyImportBatch (std::shared_ptr<std::vector<PreparedTrackInfo>> prepared,
                                         size_t offset, std::shared_ptr<std::atomic<unsigned>> generation, unsigned myGeneration)
{
    if (! alive->load (std::memory_order_acquire)
        || generation->load (std::memory_order_acquire) != myGeneration) return;
    constexpr size_t batchSize = 48;
    const size_t end = std::min (offset + batchSize, prepared->size());
    if (end > offset)
    {
        std::vector<PreparedTrackInfo> batch (prepared->begin() + (std::ptrdiff_t) offset,
                                              prepared->begin() + (std::ptrdiff_t) end);
        lib.importPrepared (batch);
    }
    if (end < prepared->size())
    {
        const auto progress = juce::String ((int) end) + "/" + juce::String ((int) prepared->size());
        addFiles.setButtonText ("IMPORT " + progress);
        addFolder.setButtonText ("IMPORT " + progress);
        refresh();
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<LibraryPanel> (this), prepared, end, generation, myGeneration]
        {
            if (safe != nullptr) safe->applyImportBatch (prepared, end, generation, myGeneration);
        });
        return;
    }
    lib.saveIfDirty();
    addFiles.setEnabled (true); addFolder.setEnabled (true);
    addFiles.setButtonText ("+ FILES"); addFolder.setButtonText ("+ FOLDER");
    refresh();
}

void LibraryPanel::filesDropped (const juce::StringArray& paths, int, int)
{
    juce::Array<juce::File> files;
    for (const auto& path : paths) files.add (juce::File (path));
    import (files, true);
}

void LibraryPanel::refresh()
{
    // Table selection is stored as row indices by JUCE. Preserve the selected
    // track identities across refreshes so sorting, crate actions and removals
    // never silently transfer selection to different files.
    juce::StringArray previouslySelectedPaths;
    const auto selectedRows = table.getSelectedRows();
    for (int i = 0; i < selectedRows.size(); ++i)
    {
        const int row = selectedRows[i];
        if (row >= 0 && row < (int) view.size())
            previouslySelectedPaths.addIfNotAlreadyThere (view[(size_t) row]->path);
    }
    const auto previousFocus = selectedPath();
    view.clear();
    const juce::String q = search.getText().trim().toLowerCase();
    auto match = [&] (TrackInfo& t) { return q.isEmpty() || t.title.toLowerCase().contains (q) || t.artist.toLowerCase().contains (q) || t.album.toLowerCase().contains (q); };
    if (crateSel >= 2 && crateSel - 2 < (int) lib.crates.size())
    {
        for (auto& pth : lib.crates[(size_t) crateSel - 2].paths) if (auto* t = lib.find (pth)) if (match (*t)) view.push_back (t);   // crates keep their own order (playlist)
    }
    else if (crateSel == 1)
    { for (auto& pth : lib.recent) if (auto* t = lib.find (pth)) if (match (*t)) view.push_back (t); }
    else
    {
        for (auto& t : lib.tracks()) if (match (*t)) view.push_back (t.get());
        auto key = [&] (TrackInfo* a, TrackInfo* b)
        {
            int c = 0;
            switch (sortCol)
            {
                case 1: c = a->title.compareIgnoreCase (b->title); break;
                case 2: c = a->artist.compareIgnoreCase (b->artist); break;
                case 3: c = a->bpm < b->bpm ? -1 : a->bpm > b->bpm ? 1 : 0; break;
                case 4: c = a->key - b->key; break;
                case 5: c = a->duration < b->duration ? -1 : a->duration > b->duration ? 1 : 0; break;
            }
            return sortFwd ? c < 0 : c > 0;
        };
        std::stable_sort (view.begin(), view.end(), key);
    }
    wallSelected = -1;
    if (previousFocus.isNotEmpty())
        for (int i = 0; i < (int) view.size(); ++i) if (view[(size_t) i]->path == previousFocus) { wallSelected = i; break; }
    wallScrollY = 0;
    wallOrder.clear();
    rebuildWallOrder();
    table.updateContent();
    table.deselectAllRows();
    for (const auto& path : previouslySelectedPaths)
        for (int row = 0; row < (int) view.size(); ++row)
            if (view[(size_t) row]->path == path)
            {
                table.selectRow (row, false, false);
                break;
            }
    crateList.updateContent(); table.repaint(); crateList.repaint();
    const bool hasSelection = wallMode ? (wallSetupComplete && wallSelected >= 0) : table.getSelectedRow() >= 0;
    loadA.setEnabled (hasSelection); loadB.setEnabled (hasSelection);
    updateArtwork();
    const auto focusPath = selectedPath();
    wallGoodBtn.setToggleState (wallPositive.contains (focusPath), juce::dontSendNotification);
    wallBadBtn.setToggleState (wallNegative.contains (focusPath), juce::dontSendNotification);
    const bool feedbackEnabled = wallSetupComplete && focusPath.isNotEmpty();
    wallGoodBtn.setEnabled (feedbackEnabled); wallBadBtn.setEnabled (feedbackEnabled);
    repaint();
}

void LibraryPanel::paintRowBackground (juce::Graphics& g, int row, int, int, bool sel)
{ g.fillAll (sel ? Col::deckA.withAlpha (0.28f) : (row & 1 ? juce::Colour (0xff101215) : juce::Colour (0xff0b0c0e))); }

void LibraryPanel::paintCell (juce::Graphics& g, int row, int col, int w, int h, bool)
{
    if (row >= (int) view.size()) return;
    auto& t = *view[(size_t) row];
    juce::String s; auto c = Col::text;
    switch (col)
    {
        case 1: s = t.title; break;
        case 2: s = t.artist; c = Col::dim; break;
        case 3: s = t.analysed && t.bpm > 0 ? juce::String (t.bpm, 1) : "-"; c = Col::deckA; break;
        case 4: s = t.analysed && t.key >= 0 ? KeyAnalyzer::camelot (t.key) + " " + KeyAnalyzer::name (t.key) : "-"; c = Col::amber; break;
        case 5: s = juce::String ((int) t.duration / 60) + ":" + juce::String ((int) t.duration % 60).paddedLeft ('0', 2); c = Col::dim; break;
    }
    g.setColour (c); g.setFont (choom::mkFont (choom::FO (13.0f))); g.drawText (s, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
}

juce::var LibraryPanel::getDragSourceDescription (const juce::SparseSet<int>& rows)
{
    juce::StringArray paths;
    for (int i = 0; i < rows.size(); ++i)
        if (rows[i] >= 0 && rows[i] < (int) view.size())
            paths.addIfNotAlreadyThere (view[(size_t) rows[i]]->path);
    return makeTrackDragDescription (paths);
}

void LibraryPanel::loadRow (int row, int deck)
{
    if (row < 0 || row >= (int) view.size() || ! onLoad) return;
    onLoad (deck, juce::File (view[(size_t) row]->path));
}

void LibraryPanel::selectAllVisibleRows()
{
    if (wallMode || view.empty()) return;
    table.deselectAllRows();
    for (int row = 0; row < (int) view.size(); ++row)
        table.selectRow (row, false, false);
}

void LibraryPanel::clearTableSelection()
{
    table.deselectAllRows();
}

void LibraryPanel::removeSelectedRows()
{
    if (wallMode) return;
    const auto selected = table.getSelectedRows();
    juce::StringArray paths;
    for (int i = 0; i < selected.size(); ++i)
    {
        const int row = selected[i];
        if (row >= 0 && row < (int) view.size())
            paths.addIfNotAlreadyThere (view[(size_t) row]->path);
    }
    confirmAndRemovePaths (paths);
}

void LibraryPanel::confirmAndRemovePaths (const juce::StringArray& paths)
{
    if (paths.isEmpty()) return;
    auto* alert = new juce::AlertWindow ("Remove tracks from CHOOM?",
        "Remove " + juce::String (paths.size()) + " selected track(s) from the library?\n\n"
        "Your audio files will NOT be deleted from your computer.",
        juce::MessageBoxIconType::WarningIcon);
    alert->addButton ("Remove from library", 1);
    alert->addButton ("Cancel", 0);
    juce::Component::SafePointer<LibraryPanel> safe (this);
    alert->enterModalState (true, juce::ModalCallbackFunction::create ([safe, paths] (int result)
    {
        if (result != 1 || safe == nullptr) return;
        for (const auto& path : paths) safe->lib.remove (path);
        safe->lib.saveIfDirty();
        safe->refresh();
        if (safe->onCratesChanged) safe->onCratesChanged();
    }), true);
}

void LibraryPanel::rowMenu (int row)
{
    if (row < 0 || row >= (int) view.size()) return;
    juce::PopupMenu m, crates;
    m.addItem (1, "Load to Deck A"); m.addItem (2, "Load to Deck B"); m.addSeparator();
    juce::StringArray crateNames;
    for (int i = 0; i < (int) lib.crates.size(); ++i)
    {
        const auto name = lib.crates[(size_t) i].name;
        crateNames.add (name);
        crates.addItem (100 + i, name);
    }
    crates.addSeparator(); crates.addItem (99, "New crate...");
    m.addSubMenu ("Add to crate", crates);
    if (crateSel >= 2) m.addItem (3, "Remove from this crate");
    m.addItem (4, "Analyse BPM / key");

    const auto path = view[(size_t) row]->path;
    juce::StringArray removalPaths;
    const auto selected = table.getSelectedRows();
    if (! wallMode && table.isRowSelected (row) && selected.size() > 1)
    {
        for (int i = 0; i < selected.size(); ++i)
        {
            const int selectedRow = selected[i];
            if (selectedRow >= 0 && selectedRow < (int) view.size())
                removalPaths.addIfNotAlreadyThere (view[(size_t) selectedRow]->path);
        }
        m.addItem (5, "Remove " + juce::String (removalPaths.size()) + " selected tracks...");
    }
    else
    {
        removalPaths.add (path);
        m.addItem (5, "Remove from library...");
    }

    const int capturedCrate = crateSel;
    const juce::String capturedCrateName = capturedCrate >= 2 && capturedCrate - 2 < (int) lib.crates.size()
        ? lib.crates[(size_t) capturedCrate - 2].name : juce::String();
    juce::Component::SafePointer<LibraryPanel> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options(), [safe, row, path, removalPaths, crateNames, capturedCrate, capturedCrateName] (int r)
    {
        if (safe == nullptr) return;
        auto currentRow = [&]() -> int
        {
            for (int i = 0; i < (int) safe->view.size(); ++i)
                if (safe->view[(size_t) i]->path == path) return i;
            return -1;
        };
        const int liveRow = currentRow();
        if (r == 1 && liveRow >= 0) safe->loadRow (liveRow, 0);
        else if (r == 2 && liveRow >= 0) safe->loadRow (liveRow, 1);
        else if (r == 3 && capturedCrateName.isNotEmpty())
        {
            if (auto* crate = safe->lib.findCrate (capturedCrateName))
            {
                crate->paths.removeString (path); safe->lib.markDirty(); safe->lib.saveIfDirty();
                safe->refresh(); if (safe->onCratesChanged) safe->onCratesChanged();
            }
        }
        else if (r == 4 && liveRow >= 0) safe->analyseRow (liveRow);
        else if (r == 5) safe->confirmAndRemovePaths (removalPaths);
        else if (r == 99 && liveRow >= 0) safe->newCrate ({ path });
        else if (r >= 100 && r - 100 < crateNames.size() && liveRow >= 0)
            safe->addToCrate (crateNames[r - 100], liveRow);
    });
}

void LibraryPanel::addToCrate (const juce::String& name, int row)
{
    if (auto* c = lib.findCrate (name)) if (row >= 0 && row < (int) view.size()) { c->paths.addIfNotAlreadyThere (view[(size_t) row]->path); lib.markDirty(); lib.save(); refresh(); if (onCratesChanged) onCratesChanged(); }
}

void LibraryPanel::newCrate (const juce::StringArray& paths)
{
    auto* w = new juce::AlertWindow ("New crate / playlist", "Name:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", "New crate"); w->addButton ("Create", 1); w->addButton ("Cancel", 0);
    juce::Component::SafePointer<LibraryPanel> sp (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([sp, w, paths] (int r)
    {
        if (r != 1 || sp == nullptr) return;
        const auto n = w->getTextEditorContents ("name").trim(); if (n.isEmpty() || sp->lib.findCrate (n)) return;
        Crate c; c.name = n; c.paths = paths; sp->lib.crates.push_back (c); sp->lib.markDirty(); sp->lib.save(); sp->refresh(); if (sp->onCratesChanged) sp->onCratesChanged();
    }), true);
}

// Library analysis lifecycle.  Latest request wins: starting a newer analysis, or destroying the panel (which clears
// 'alive'), makes cancelled() true.  cancelled() is polled between decode blocks and inside BpmAnalyzer, so it stops
// the work itself rather than only suppressing the UI update.  The job thread touches only the AudioFormatManager
// (declared before, so destroyed after, the ThreadPool in MainComponent) and its own TrackData; the panel and Library
// are used only on the message thread after an 'alive' check, and the panel is destroyed on that same thread.
// The generation counter is file-scope because the app has a single LibraryPanel.
static std::atomic<unsigned> g_analysisGen { 0 };

void LibraryPanel::analyseRow (int row)
{
    if (row < 0 || row >= (int) view.size()) return;
    const juce::File f (view[(size_t) row]->path); auto aliveFlag = alive; auto* fm = &formats; auto* self = this;
    const unsigned myGen = ++g_analysisGen;
    const auto cancelled = [aliveFlag, myGen] { return ! aliveFlag->load() || g_analysisGen.load() != myGen; };
    pool.addJob ([=]
    {
        if (cancelled()) return;
        juce::String err;
        auto t = TrackData::decode (f, *fm, err, cancelled);     // reserves from the shared decode budget; failure is logged by decode()
        if (! t || cancelled()) return;
        Analysis a;
        if (! BpmAnalyzer::analyseTrack (*t, *fm, a, cancelled) || cancelled()) return;
        t.reset();   // free the decoded audio and its budget reservation before queuing UI work
        juce::MessageManager::callAsync ([=] { if (cancelled()) return; self->lib.storeAnalysis (f.getFullPathName(), a, f); self->lib.save(); self->dirtyTick = true; });
    });
}

void LibraryPanel::rebuildWallOrder()
{
    if (wallSelected < 0 || wallSelected >= (int) view.size())
    {
        wallOrder.resize (view.size());
        for (int i = 0; i < (int) wallOrder.size(); ++i) wallOrder[(size_t) i] = i;
        return;
    }

    // Keep the focused card in its current physical position. Its neighbours reorganise around it,
    // but the card does not jump under the cursor (important for double-click-to-load).
    int anchorPosition = 0;
    if (wallOrder.size() == view.size())
        for (int i = 0; i < (int) wallOrder.size(); ++i)
            if (wallOrder[(size_t) i] == wallSelected) { anchorPosition = i; break; }

    const auto& anchor = *view[(size_t) wallSelected];
    const int priority = wallPriority.getSelectedId();
    const int journey = wallJourney.getSelectedId();
    double bpmWeight = priority == 1 ? 3.0 : priority == 2 ? 0.7 : priority == 3 ? 0.8 : priority == 4 ? 0.9 : 0.55;
    double keyWeight = priority == 2 ? 2.4 : priority == 1 ? 0.35 : priority == 3 ? 0.8 : priority == 4 ? 0.45 : 0.55;
    if (journey == 1) { bpmWeight *= 1.5; keyWeight *= 1.5; }
    if (journey == 2) { bpmWeight *= 0.65; keyWeight *= 0.65; }
    const bool contrast = journey == 3 || priority == 5;

    auto musicalDistance = [bpmWeight, keyWeight] (const TrackInfo& reference, const TrackInfo& candidate)
    {
        double score = 0.0;
        if (reference.analysed && candidate.analysed && reference.bpm > 0.0 && candidate.bpm > 0.0)
        {
            double ratio = candidate.bpm / reference.bpm;
            // Fold half/double-time equivalents onto the same tempo neighbourhood.
            constexpr double octaveFoldLow = 0.7071067811865476;
            constexpr double octaveFoldHigh = 1.4142135623730951;
            while (ratio < octaveFoldLow) ratio *= 2.0;
            while (ratio > octaveFoldHigh) ratio *= 0.5;
            score += std::abs (std::log2 (ratio)) * bpmWeight;
        }
        else score += 1.25;

        if (reference.key >= 0 && candidate.key >= 0)
        {
            const int a = reference.key % 12, b = candidate.key % 12;
            const int delta = std::abs (a - b);
            score += (double) juce::jmin (delta, 12 - delta) * 0.22 * keyWeight;
            if (reference.key / 12 != candidate.key / 12) score += 0.18 * keyWeight;
        }
        else score += 0.8;
        return score;
    };

    std::vector<const TrackInfo*> positiveRefs, negativeRefs;
    for (const auto& path : wallPositive) if (auto* signal = lib.find (path)) positiveRefs.push_back (signal);
    for (const auto& path : wallNegative) if (auto* signal = lib.find (path)) negativeRefs.push_back (signal);

    auto rank = [&anchor, &musicalDistance, &positiveRefs, &negativeRefs, contrast] (const TrackInfo& candidate)
    {
        double score = musicalDistance (anchor, candidate);
        if (contrast) score = -score;
        // Session feedback gently propagates to tracks with similar tempo/key signatures.
        for (const auto* signal : positiveRefs) score -= 0.45 / (1.0 + musicalDistance (*signal, candidate));
        for (const auto* signal : negativeRefs) score += 0.65 / (1.0 + musicalDistance (*signal, candidate));
        return score;
    };

    std::vector<int> neighbours;
    std::vector<double> scores (view.size(), 0.0);
    neighbours.reserve (view.size() > 0 ? view.size() - 1 : 0);
    for (int i = 0; i < (int) view.size(); ++i)
        if (i != wallSelected) { neighbours.push_back (i); scores[(size_t) i] = rank (*view[(size_t) i]); }
    std::stable_sort (neighbours.begin(), neighbours.end(), [&scores] (int a, int b)
    {
        return scores[(size_t) a] < scores[(size_t) b];
    });
    anchorPosition = juce::jlimit (0, (int) neighbours.size(), anchorPosition);
    wallOrder = std::move (neighbours);
    wallOrder.insert (wallOrder.begin() + anchorPosition, wallSelected);
}

juce::Image LibraryPanel::cachedArtworkFor (const juce::String& path) const
{
    for (const auto& item : wallArtCache) if (item.path == path) return item.image;
    return {};
}

void LibraryPanel::requestVisibleArtwork()
{
    if (! wallMode || ! wallSetupComplete || wallBounds.isEmpty() || view.empty()) return;
    constexpr int tileH = 178, gap = 12, inset = 12, tileW = 148;
    const int columns = juce::jmax (1, (wallBounds.getWidth() - inset * 2 + gap) / (tileW + gap));
    const int firstRow = juce::jmax (0, wallScrollY / (tileH + gap));
    const int lastRow = juce::jmin ((int) view.size() / columns + 1,
                                    (wallScrollY + wallBounds.getHeight()) / (tileH + gap) + 1);
    const int first = firstRow * columns;
    const int last = juce::jmin ((int) view.size(), lastRow * columns);
    auto request = [this] (const juce::String& path)
    {
        if (path.isEmpty() || cachedArtworkFor (path).isValid() || wallArtPending.contains (path) || wallArtAttempted.contains (path)) return;
        wallArtPending.add (path);
        wallArtAttempted.add (path);
        const auto aliveFlag = alive;
        auto* self = this;
        auto* fm = &formats;
        pool.addJob ([aliveFlag, self, fm, path]
        {
            juce::Image image;
            try
            {
                image = TrackData::readTags (juce::File (path), *fm).artwork;
                if (image.isValid())
                {
                    const float scale = juce::jmin (1.0f, 256.0f / (float) juce::jmax (image.getWidth(), image.getHeight()));
                    if (scale < 1.0f)
                        image = image.rescaled (juce::jmax (1, juce::roundToInt (image.getWidth() * scale)),
                                                juce::jmax (1, juce::roundToInt (image.getHeight() * scale)),
                                                juce::Graphics::highResamplingQuality);
                }
            }
            catch (...) {}
            juce::MessageManager::callAsync ([aliveFlag, self, path, image]
            {
                if (! aliveFlag->load (std::memory_order_acquire)) return;
                self->wallArtPending.removeString (path);
                if (image.isValid())
                {
                    self->wallArtCache.push_back ({ path, image });
                    if (self->wallArtCache.size() > 256)
                    {
                        const auto evictedPath = self->wallArtCache.front().path;
                        self->wallArtCache.erase (self->wallArtCache.begin());
                        self->wallArtAttempted.removeString (evictedPath);
                    }
                }
                if (self->artFor == path) self->artwork = image;
                self->repaint();
            });
        });
    };
    for (int i = first; i < last && i < (int) wallOrder.size(); ++i) request (view[(size_t) wallOrder[(size_t) i]]->path);
    if (wallSelected >= 0 && wallSelected < (int) view.size()) request (view[(size_t) wallSelected]->path);
}

void LibraryPanel::updateArtwork()
{
    const auto p = selectedPath();
    if (p == artFor) return;
    artFor = p;
    artwork = p.isNotEmpty() ? cachedArtworkFor (p) : juce::Image();
    requestVisibleArtwork();
    repaint();
}

void LibraryPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) {
    const bool sel = row == crateSel;
    g.fillAll (sel ? Col::fx.withAlpha (0.3f) : juce::Colours::transparentBlack);
    juce::String n = row == 0 ? "ALL TRACKS" : row == 1 ? "RECENT" : lib.crates[(size_t) row - 2].name;
    g.setColour (row >= 2 ? Col::text : Col::amber); g.setFont (choom::mkFont (choom::FO (12.5f, juce::Font::bold)));
    g.drawText (n, 8, 0, w - 10, h, juce::Justification::centredLeft, true);
}
void LibraryPanel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{ if (row < 0) return; crateSel = row; crateList.selectRow (row); if (e.mods.isPopupMenu() && row >= 2) crateMenu (row); refresh(); }

void LibraryPanel::crateMenu (int row)
{
    juce::PopupMenu m; m.addItem (1, "Delete crate");
    m.showMenuAsync (juce::PopupMenu::Options(), [this, row] (int r) { if (r == 1 && row - 2 < (int) lib.crates.size()) { lib.crates.erase (lib.crates.begin() + (row - 2)); crateSel = 0; lib.markDirty(); lib.save(); refresh(); if (onCratesChanged) onCratesChanged(); } });
}

void LibraryPanel::paint (juce::Graphics& g)
{
    paintPanel (g, getLocalBounds().toFloat());
    if (! wallMode) return;
    if (! wallSetupComplete)
    {
        const auto hero = wallBounds.getUnion (wallDetailBounds);
        g.setColour (Col::panel); g.fillRoundedRectangle (hero.toFloat(), 10.0f);
        g.setColour (Col::edge); g.drawRoundedRectangle (hero.toFloat().reduced (0.5f), 10.0f, 1.0f);
        g.setColour (Col::amber); g.setFont (choom::mkFont (choom::FO (10.0f, juce::Font::bold)));
        g.drawText ("WELCOME TO CHOOM", hero.getX() + 24, hero.getY() + 10, hero.getWidth() - 48, 14, juce::Justification::centredLeft);
        g.setColour (Col::text); g.setFont (choom::mkFont (choom::FO (19.0f, juce::Font::bold)));
        g.drawText ("LET'S SET THE SCENE.", hero.getX() + 24, hero.getY() + 27, hero.getWidth() - 48, 24, juce::Justification::centredLeft);
        g.setColour (Col::dim); g.setFont (choom::mkFont (choom::FO (10.5f)));
        g.drawText ("BPM and key seed the first pass. Genre and energy cues can join as Choom learns your library.",
                   hero.getX() + 24, hero.getY() + 52, hero.getWidth() - 48, 15, juce::Justification::centredLeft);
        g.setFont (choom::mkFont (choom::FO (9.5f, juce::Font::bold)));
        g.drawText ("01  WHERE DO YOU USE CHOOM?", wallContext.getX(), wallContext.getY() - 17, wallContext.getWidth(), 14, juce::Justification::centredLeft);
        g.drawText ("02  WHAT JOURNEY ARE YOU EXPLORING?", wallJourney.getX(), wallJourney.getY() - 17, wallJourney.getWidth(), 14, juce::Justification::centredLeft);
        g.drawText ("03  WHAT CATCHES YOUR EAR?", wallPriority.getX(), wallPriority.getY() - 17, wallPriority.getWidth(), 14, juce::Justification::centredLeft);
        return;
    }

    g.setColour (Col::text);
    g.setFont (choom::mkFont (choom::FO (16.0f, juce::Font::bold)));
    g.drawText ("THE WALL", wallBounds.getX(), wallBounds.getY() - 45, 180, 24, juce::Justification::centredLeft);
    g.setColour (Col::dim);
    g.setFont (choom::mkFont (choom::FO (10.5f, juce::Font::bold)));
    const auto profileLine = wallContext.getText().toUpperCase() + "  /  " + wallJourney.getText().toUpperCase() + "  /  " + wallPriority.getText().toUpperCase();
    g.drawText (profileLine, wallBounds.getX(), wallBounds.getY() - 23, wallBounds.getWidth() - 110, 16, juce::Justification::centredLeft);
    g.drawText (juce::String (view.size()) + " TRACKS", wallBounds.getRight() - 100, wallBounds.getY() - 23, 94, 16, juce::Justification::centredRight);

    g.setColour (Col::panel.withAlpha (0.8f));
    g.fillRoundedRectangle (wallBounds.toFloat(), 7.0f);
    g.saveState();
    g.reduceClipRegion (wallBounds);

    constexpr int tileW = 148, tileH = 178, gap = 12, inset = 12;
    const int columns = juce::jmax (1, (wallBounds.getWidth() - inset * 2 + gap) / (tileW + gap));
    wallContentHeight = inset * 2 + ((int) view.size() + columns - 1) / columns * (tileH + gap);
    for (int position = 0; position < (int) wallOrder.size(); ++position)
    {
        const int i = wallOrder[(size_t) position];
        const int x = wallBounds.getX() + inset + (position % columns) * (tileW + gap);
        const int y = wallBounds.getY() + inset + (position / columns) * (tileH + gap) - wallScrollY;
        juce::Rectangle<int> card (x, y, tileW, tileH);
        if (! wallBounds.intersects (card)) continue;
        const auto& t = *view[(size_t) i];
        const auto hue = (float) (std::abs (t.title.hashCode()) % 360) / 360.0f;
        const auto tint = juce::Colour::fromHSV (hue, 0.56f, 0.62f, 1.0f);
        const bool focused = i == wallSelected;
        const bool hovered = i == wallHover;
        auto cardF = card.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.30f));
        g.fillRoundedRectangle (cardF.translated (0.0f, 3.0f), 9.0f);
        g.setColour (focused ? Col::deckA.withAlpha (0.22f) : hovered ? Col::panelHi.brighter (0.18f) : Col::panelHi);
        g.fillRoundedRectangle (cardF, 9.0f);

        auto cover = card.removeFromTop (118).reduced (5);
        juce::ColourGradient coverGradient (tint.brighter (0.28f), cover.getTopLeft().toFloat(),
                                            tint.darker (0.78f), cover.getBottomRight().toFloat(), false);
        g.setGradientFill (coverGradient);
        g.fillRoundedRectangle (cover.toFloat(), 6.0f);
        const auto coverArt = cachedArtworkFor (t.path);
        if (coverArt.isValid()) g.drawImage (coverArt, cover.toFloat(), juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize);
        // Graphic cover treatment keeps the wall visually rich even when a file has no embedded artwork.
        if (! coverArt.isValid())
        {
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.fillEllipse (cover.getRight() - 66, cover.getY() - 22, 92.0f, 92.0f);
        g.fillEllipse (cover.getX() - 30, cover.getBottom() - 48, 82.0f, 82.0f);
        g.setColour (juce::Colours::white.withAlpha (0.88f));
        g.setFont (choom::mkFont (choom::FO (34.0f, juce::Font::bold)));
        const auto glyph = t.title.isNotEmpty() ? t.title.substring (0, 1).toUpperCase() : juce::String ("♪");
        g.drawText (glyph, cover.reduced (8), juce::Justification::centred);
        }

        auto info = card.withTrimmedTop (120).reduced (9, 2);
        g.setColour (Col::text);
        g.setFont (choom::mkFont (choom::FO (12.0f, juce::Font::bold)));
        g.drawFittedText (t.title.isNotEmpty() ? t.title : juce::File (t.path).getFileNameWithoutExtension(),
                          info.removeFromTop (18), juce::Justification::centredLeft, 1);
        g.setColour (Col::dim);
        g.setFont (choom::mkFont (choom::FO (10.5f)));
        g.drawFittedText (t.artist.isNotEmpty() ? t.artist : "UNKNOWN ARTIST",
                          info.removeFromTop (15), juce::Justification::centredLeft, 1);

        juce::String tags;
        if (t.analysed && t.bpm > 0.0) tags << juce::String (t.bpm, 1);
        if (t.analysed && t.key >= 0) tags << (tags.isEmpty() ? "" : "  /  ") << KeyAnalyzer::camelot (t.key);
        g.setColour (focused ? Col::deckA : Col::amber);
        g.setFont (choom::mkFont (choom::FO (10.0f, juce::Font::bold)));
        g.drawFittedText (tags.isEmpty() ? "NOT ANALYSED" : tags, info, juce::Justification::centredLeft, 1);

        if (focused)
        {
            g.setColour (Col::deckA);
            g.drawRoundedRectangle (cardF.reduced (1.0f), 9.0f, 2.0f);
            g.setColour (Col::deckA.withAlpha (0.10f));
            g.fillRoundedRectangle (juce::Rectangle<float> (cardF.getX(), cardF.getY(), cardF.getWidth(), 3.0f), 1.5f);
        }
        else if (hovered)
        {
            g.setColour (Col::text.withAlpha (0.45f));
            g.drawRoundedRectangle (cardF.reduced (0.5f), 9.0f, 1.0f);
        }
    }
    if (view.empty())
    {
        g.setColour (Col::dim);
        g.setFont (choom::mkFont (choom::FO (15.0f)));
        g.drawText ("YOUR WALL IS WAITING", wallBounds.reduced (20), juce::Justification::centred);
    }
    g.restoreState();
    if (wallContentHeight > wallBounds.getHeight())
    {
        const auto rail = juce::Rectangle<float> ((float) wallBounds.getRight() - 6.0f,
                                                   (float) wallBounds.getY() + 8.0f, 3.0f,
                                                   (float) wallBounds.getHeight() - 16.0f);
        const float thumbH = juce::jmax (24.0f, rail.getHeight() * (float) wallBounds.getHeight() / (float) wallContentHeight);
        const float maxScroll = (float) (wallContentHeight - wallBounds.getHeight());
        const float thumbY = rail.getY() + (rail.getHeight() - thumbH) * ((float) wallScrollY / maxScroll);
        g.setColour (Col::edge); g.fillRoundedRectangle (rail, 1.5f);
        g.setColour (Col::deckA.withAlpha (0.78f));
        g.fillRoundedRectangle (juce::Rectangle<float> (rail.getX(), thumbY, rail.getWidth(), thumbH), 1.5f);
    }

    // Compact focus rail: the selected tile carries the artwork; this rail carries the decision.
    g.setColour (Col::panel);
    g.fillRoundedRectangle (wallDetailBounds.toFloat(), 8.0f);
    g.setColour (Col::edge);
    g.drawRoundedRectangle (wallDetailBounds.toFloat().reduced (0.5f), 8.0f, 1.0f);
    auto detail = wallDetailBounds.reduced (8);
    const bool compact = wallDetailBounds.getHeight() < 190;
    g.setColour (Col::amber);
    g.setFont (choom::mkFont (choom::FO (10.0f, juce::Font::bold)));
    g.drawText ("IN FOCUS", detail.removeFromTop (15), juce::Justification::centredLeft);

    if (wallSelected >= 0 && wallSelected < (int) view.size())
    {
        const auto& t = *view[(size_t) wallSelected];
        const auto bpm = t.analysed && t.bpm > 0.0 ? juce::String (t.bpm, 1) + " BPM" : "BPM —";
        const auto key = t.analysed && t.key >= 0 ? KeyAnalyzer::camelot (t.key) : "KEY —";
        g.setColour (Col::text);
        g.setFont (choom::mkFont (choom::FO (compact ? 12.0f : 14.0f, juce::Font::bold)));
        const auto titleLine = compact ? t.title + "  /  " + t.artist : t.title;
        g.drawFittedText (titleLine, detail.removeFromTop (compact ? 28 : 24), juce::Justification::centredLeft, 2);
        if (! compact)
        {
            g.setColour (Col::dim);
            g.setFont (choom::mkFont (choom::FO (10.5f)));
            g.drawFittedText (t.artist.isNotEmpty() ? t.artist : "Unknown artist", detail.removeFromTop (18), juce::Justification::centredLeft, 1);
        }
        g.setColour (Col::deckA);
        g.setFont (choom::mkFont (choom::FO (compact ? 10.5f : 11.5f, juce::Font::bold)));
        g.drawText (bpm + "   /   " + key, detail.removeFromTop (compact ? 18 : 20), juce::Justification::centredLeft);

        if (! compact)
        {
            g.setColour (Col::dim);
            g.setFont (choom::mkFont (choom::FO (10.0f)));
            const auto duration = juce::String ((int) t.duration / 60) + ":" + juce::String ((int) t.duration % 60).paddedLeft ('0', 2);
            g.drawFittedText (duration + "  /  " + juce::File (t.path).getFileName(), detail.removeFromTop (18), juce::Justification::centredLeft, 1);
            auto miniArt = detail.removeFromTop (58).reduced (1);
            const auto focusedArt = artwork.isValid() ? artwork : cachedArtworkFor (t.path);
            if (focusedArt.isValid())
                g.drawImage (focusedArt, miniArt.toFloat(), juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize);
            else
            {
                const auto hue = (float) (std::abs (t.title.hashCode()) % 360) / 360.0f;
                const auto tint = juce::Colour::fromHSV (hue, 0.55f, 0.55f, 1.0f);
                g.setGradientFill (juce::ColourGradient (tint.brighter (0.2f), miniArt.getTopLeft().toFloat(),
                                                        tint.darker (0.6f), miniArt.getBottomRight().toFloat(), false));
                g.fillRoundedRectangle (miniArt.toFloat(), 4.0f);
            }
            g.setColour (Col::dim);
            g.setFont (choom::mkFont (choom::FO (9.5f, juce::Font::bold)));
            g.drawText ("YOUR SIGNAL", wallGoodBtn.getX(), wallGoodBtn.getY() - 13, wallGoodBtn.getWidth(), 12, juce::Justification::centredLeft);
            g.drawText ("LOAD TO DECK", loadA.getX(), loadA.getY() - 13, loadA.getWidth(), 12, juce::Justification::centredLeft);
        }
    }
    else
    {
        g.setColour (Col::dim);
        g.setFont (choom::mkFont (choom::FO (11.0f)));
        g.drawFittedText ("Choose a track on the wall to set the musical anchor.", detail, juce::Justification::topLeft, 3);
    }
}

void LibraryPanel::resized()
{
    auto r = getLocalBounds().reduced (8);
    auto bar = r.removeFromTop (28);
    wallBtn.setBounds (bar.removeFromRight (76).reduced (1));
    addFiles.setBounds (bar.removeFromLeft (76).reduced (1));
    addFolder.setBounds (bar.removeFromLeft (82).reduced (1));
    newCrateBtn.setBounds (bar.removeFromLeft (82).reduced (1));
    search.setBounds (bar.reduced (3, 1));
    r.removeFromTop (8);
    crateList.setBounds (r.removeFromLeft (118));
    r.removeFromLeft (8);
    wallDetailBounds = r.removeFromRight (196);
    r.removeFromRight (8);
    wallBounds = r;

    auto welcome = wallBounds.getUnion (wallDetailBounds);
    const int sidePad = 24, gap = 10, buildWidth = 128, skipWidth = 78;
    const int comboWidth = juce::jmax (100, (welcome.getWidth() - sidePad * 2 - gap * 4 - buildWidth - skipWidth) / 3);
    const int comboY = welcome.getY() + 88;
    int comboX = welcome.getX() + sidePad;
    wallContext.setBounds (comboX, comboY, comboWidth, 28); comboX += comboWidth + gap;
    wallJourney.setBounds (comboX, comboY, comboWidth, 28); comboX += comboWidth + gap;
    wallPriority.setBounds (comboX, comboY, comboWidth, 28); comboX += comboWidth + gap;
    buildWallBtn.setBounds (comboX, comboY, buildWidth, 28); comboX += buildWidth + gap;
    skipWallBtn.setBounds (comboX, comboY, skipWidth, 28);

    const bool showWelcome = ! wallSetupComplete && wallMode;
    wallContext.setVisible (showWelcome); wallJourney.setVisible (showWelcome); wallPriority.setVisible (showWelcome);
    buildWallBtn.setVisible (showWelcome); skipWallBtn.setVisible (showWelcome);

    const auto inner = wallDetailBounds.reduced (8);
    const int actionHeight = wallDetailBounds.getHeight() < 190 ? 22 : 25;
    const int buttonGap = 4;
    const int halfWidth = (inner.getWidth() - buttonGap) / 2;
    const int loadY = inner.getBottom() - actionHeight;
    const int feedbackY = loadY - buttonGap - actionHeight;
    wallGoodBtn.setBounds (inner.getX(), feedbackY, halfWidth, actionHeight);
    wallBadBtn.setBounds (inner.getX() + halfWidth + buttonGap, feedbackY, halfWidth, actionHeight);
    loadA.setBounds (inner.getX(), loadY, halfWidth, actionHeight);
    loadB.setBounds (inner.getX() + halfWidth + buttonGap, loadY, halfWidth, actionHeight);
    wallGoodBtn.setVisible (wallMode && wallSetupComplete); wallBadBtn.setVisible (wallMode && wallSetupComplete);
    loadA.setVisible (! wallMode || wallSetupComplete); loadB.setVisible (! wallMode || wallSetupComplete);
    auto tableArea = r;
    auto listActions = tableArea.removeFromBottom (30);
    listActions.removeFromTop (4);
    selectAllBtn.setBounds (listActions.removeFromLeft (104).reduced (1));
    clearSelectionBtn.setBounds (listActions.removeFromLeft (76).reduced (1));
    removeSelectedBtn.setBounds (listActions.removeFromLeft (158).reduced (1));
    selectAllBtn.setVisible (! wallMode);
    clearSelectionBtn.setVisible (! wallMode);
    removeSelectedBtn.setVisible (! wallMode);
    table.setBounds (tableArea);
    table.setVisible (! wallMode);
}
void LibraryPanel::mouseDown (const juce::MouseEvent& e)
{
    wallDragPath.clear();
    wallDragStarted = false;
    if (! wallMode || ! wallSetupComplete || ! wallBounds.contains (e.getPosition())) return;
    constexpr int tileW = 148, tileH = 178, gap = 12, inset = 12;
    const int columns = juce::jmax (1, (wallBounds.getWidth() - inset * 2 + gap) / (tileW + gap));
    const int x = e.x - wallBounds.getX() - inset;
    const int y = e.y - wallBounds.getY() - inset + wallScrollY;
    if (x < 0 || y < 0) return;
    const int col = x / (tileW + gap), row = y / (tileH + gap);
    if (col >= columns || x % (tileW + gap) >= tileW || y % (tileH + gap) >= tileH) return;
    const int position = row * columns + col;
    if (position < 0 || position >= (int) wallOrder.size()) return;
    const int index = wallOrder[(size_t) position];
    wallSelected = index;
    wallDragPath = view[(size_t) index]->path;
    rebuildWallOrder();
    loadA.setEnabled (true); loadB.setEnabled (true);
    wallGoodBtn.setToggleState (wallPositive.contains (selectedPath()), juce::dontSendNotification);
    wallBadBtn.setToggleState (wallNegative.contains (selectedPath()), juce::dontSendNotification);
    wallGoodBtn.setEnabled (true); wallBadBtn.setEnabled (true);
    updateArtwork();
    if (e.mods.isPopupMenu()) rowMenu (index);
    repaint();
}

void LibraryPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (wallDragPath.isEmpty() || wallDragStarted || e.getDistanceFromDragStart() < 6) return;
    if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
    {
        juce::StringArray paths;
        paths.add (wallDragPath);
        container->startDragging (makeTrackDragDescription (paths), this);
        wallDragStarted = true;
    }
}

void LibraryPanel::mouseUp (const juce::MouseEvent&)
{
    wallDragPath.clear();
    wallDragStarted = false;
}

void LibraryPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (wallMode && wallSetupComplete && wallBounds.contains (e.getPosition()) && wallSelected >= 0)
        loadRow (wallSelected, -1);
}

void LibraryPanel::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! wallMode || ! wallSetupComplete || ! wallBounds.contains (e.getPosition())) return;
    const int maxScroll = juce::jmax (0, wallContentHeight - wallBounds.getHeight());
    wallScrollY = juce::jlimit (0, maxScroll, wallScrollY - (int) (wheel.deltaY * 220.0f));
    repaint (wallBounds);
}

void LibraryPanel::mouseMove (const juce::MouseEvent& e)
{
    int nextHover = -1;
    if (wallMode && wallSetupComplete && wallBounds.contains (e.getPosition()))
    {
        constexpr int tileW = 148, tileH = 178, gap = 12, inset = 12;
        const int columns = juce::jmax (1, (wallBounds.getWidth() - inset * 2 + gap) / (tileW + gap));
        const int x = e.x - wallBounds.getX() - inset;
        const int y = e.y - wallBounds.getY() - inset + wallScrollY;
        if (x >= 0 && y >= 0)
        {
            const int col = x / (tileW + gap), row = y / (tileH + gap);
            if (col < columns && x % (tileW + gap) < tileW && y % (tileH + gap) < tileH)
            {
                const int position = row * columns + col;
                if (position >= 0 && position < (int) wallOrder.size()) nextHover = wallOrder[(size_t) position];
            }
        }
    }
    if (nextHover != wallHover) { wallHover = nextHover; repaint (wallBounds); }
}

void LibraryPanel::mouseExit (const juce::MouseEvent&)
{
    if (wallHover >= 0) { wallHover = -1; repaint (wallBounds); }
}

} // namespace choom::ui
