#include "LibraryPanel.h"
#include "../engine/TrackData.h"
#include <unordered_set>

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
    table.setRowHeight (22); table.setMultipleSelectionEnabled (false);
    crateList.setRowHeight (22);
    for (auto* c : { (juce::Component*) &table, (juce::Component*) &crateList, (juce::Component*) &search, (juce::Component*) &addFiles, (juce::Component*) &addFolder, (juce::Component*) &loadA, (juce::Component*) &loadB, (juce::Component*) &newCrateBtn }) addAndMakeVisible (*c);
    search.setTextToShowWhenEmpty ("Search title / artist...", Col::dim); search.addListener (this);
    loadA.setColour (juce::TextButton::buttonOnColourId, Col::deckA); loadB.setColour (juce::TextButton::buttonOnColourId, Col::deckB);
    loadA.onClick = [this] { loadRow (table.getSelectedRow(), 0); }; loadB.onClick = [this] { loadRow (table.getSelectedRow(), 1); };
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
    startTimerHz (4);
    refresh();
}

void LibraryPanel::import (const juce::Array<juce::File>& files, bool folder)
{
    if (files.isEmpty()) return;
    const unsigned generation = ++importGeneration;
    auto aliveFlag = alive; auto* fm = &formats; auto* self = this;
    std::vector<juce::File> roots;
    for (const auto& f : files) roots.push_back (f);
    addFiles.setButtonText ("SCANNING...");
    addFolder.setButtonText ("SCANNING...");
    pool.addJob ([roots = std::move (roots), folder, aliveFlag, fm, self, generation]
    {
        auto prepared = std::make_shared<std::vector<PreparedTrackInfo>>();
        std::unordered_set<std::string> seen;
        for (const auto& root : roots)
        {
            if (! aliveFlag->load() || self->importGeneration.load() != generation) return;
            std::vector<juce::File> candidates;
            if (folder || root.isDirectory())
            {
                juce::Array<juce::File> found;
                root.findChildFiles (found, juce::File::findFiles, true, "*");
                for (const auto& f : found) candidates.push_back (f);
            }
            else candidates.push_back (root);

            for (const auto& f : candidates)
            {
                if (! aliveFlag->load() || self->importGeneration.load() != generation) return;
                if (! Library::isAudioFile (f) || ! seen.insert (f.getFullPathName().toStdString()).second) continue;
                PreparedTrackInfo p;
                p.path = f.getFullPathName(); p.size = f.getSize(); p.mtime = f.getLastModificationTime().toMilliseconds();
                const auto tags = TrackData::readTags (f, *fm);
                p.title = tags.title; p.artist = tags.artist; p.album = tags.album;
                if (std::unique_ptr<juce::AudioFormatReader> reader { fm->createReaderFor (f) })
                {
                    p.sampleRate = reader->sampleRate;
                    p.duration = reader->sampleRate > 0.0 ? (double) reader->lengthInSamples / reader->sampleRate : 0.0;
                }
                if (p.title.isEmpty()) p.title = f.getFileNameWithoutExtension();
                prepared->push_back (std::move (p));
            }
        }
        juce::MessageManager::callAsync ([aliveFlag, self, prepared, generation]
        {
            if (! aliveFlag->load() || self->importGeneration.load() != generation) return;
            self->applyImportBatch (prepared, 0, generation);
        });
    });
}

void LibraryPanel::applyImportBatch (std::shared_ptr<std::vector<PreparedTrackInfo>> prepared, size_t offset, unsigned generation)
{
    if (! alive->load() || importGeneration.load() != generation) return;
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
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<LibraryPanel> (this), prepared, end, generation]
        {
            if (safe != nullptr) safe->applyImportBatch (prepared, end, generation);
        });
        refresh();
        return;
    }
    addFiles.setButtonText ("+ FILES");
    addFolder.setButtonText ("+ FOLDER");
    lib.saveIfDirty();
    refresh();
}

void LibraryPanel::filesDropped (const juce::StringArray& paths, int, int)
{
    juce::Array<juce::File> files;
    for (const auto& path : paths) files.add (juce::File (path));
    import (files, false);
}

void LibraryPanel::refresh()
{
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
    table.updateContent(); crateList.updateContent(); table.repaint(); crateList.repaint();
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
    if (rows.size() == 0 || rows[0] >= (int) view.size()) return {};
    return "choom-track:" + view[(size_t) rows[0]]->path;
}

void LibraryPanel::loadRow (int row, int deck)
{
    if (row < 0 || row >= (int) view.size() || ! onLoad) return;
    onLoad (deck, juce::File (view[(size_t) row]->path));
}

void LibraryPanel::rowMenu (int row)
{
    if (row < 0 || row >= (int) view.size()) return;
    juce::PopupMenu m, crates;
    m.addItem (1, "Load to Deck A"); m.addItem (2, "Load to Deck B"); m.addSeparator();
    for (int i = 0; i < (int) lib.crates.size(); ++i) crates.addItem (100 + i, lib.crates[(size_t) i].name);
    crates.addSeparator(); crates.addItem (99, "New crate...");
    m.addSubMenu ("Add to crate", crates);
    if (crateSel >= 2) m.addItem (3, "Remove from this crate");
    m.addItem (4, "Analyse BPM / key"); m.addItem (5, "Remove from library");
    const auto path = view[(size_t) row]->path;
    m.showMenuAsync (juce::PopupMenu::Options(), [this, row, path] (int r)
    {
        if (r == 1) loadRow (row, 0); else if (r == 2) loadRow (row, 1);
        else if (r == 3 && crateSel >= 2) { lib.crates[(size_t) crateSel - 2].paths.removeString (path); lib.markDirty(); lib.save(); refresh(); }
        else if (r == 4) analyseRow (row);
        else if (r == 5) { lib.remove (path); lib.save(); refresh(); }
        else if (r == 99) newCrate ({ path });
        else if (r >= 100) addToCrate (lib.crates[(size_t) r - 100].name, row);
    });
}

void LibraryPanel::addToCrate (const juce::String& name, int row)
{
    if (auto* c = lib.findCrate (name)) if (row >= 0 && row < (int) view.size()) { c->paths.addIfNotAlreadyThere (view[(size_t) row]->path); lib.markDirty(); lib.save(); refresh(); }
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
        Crate c; c.name = n; c.paths = paths; sp->lib.crates.push_back (c); sp->lib.markDirty(); sp->lib.save(); sp->refresh();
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
        auto r = BpmAnalyzer::analyse (t->audio.getReadPointer (0), t->audio.getReadPointer (1), t->numFrames, t->sampleRate, cancelled);
        if (cancelled()) return;
        Analysis a; a.valid = r.valid; a.bpm = r.bpm; a.gridOffsetSec = r.gridOffsetSec;
        a.key = KeyAnalyzer::analyse (t->audio.getReadPointer (0), t->audio.getReadPointer (1), t->numFrames, t->sampleRate);
        t.reset();   // free the decoded audio and its budget reservation before queuing UI work
        juce::MessageManager::callAsync ([=] { if (cancelled()) return; self->lib.storeAnalysis (f.getFullPathName(), a, f); self->lib.save(); self->dirtyTick = true; });
    });
}

void LibraryPanel::updateArtwork()
{
    const auto p = selectedPath(); if (p == artFor) return; artFor = p; artwork = {};
    if (p.isNotEmpty()) artwork = TrackData::readTags (juce::File (p), formats).artwork;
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
    m.showMenuAsync (juce::PopupMenu::Options(), [this, row] (int r) { if (r == 1 && row - 2 < (int) lib.crates.size()) { lib.crates.erase (lib.crates.begin() + (row - 2)); crateSel = 0; lib.markDirty(); lib.save(); refresh(); } });
}

void LibraryPanel::paint (juce::Graphics& g)
{
    paintPanel (g, getLocalBounds().toFloat());
    if (artwork.isValid()) { auto r = getLocalBounds().removeFromRight (96).removeFromTop (96).reduced (6).toFloat(); g.drawImage (artwork, r, juce::RectanglePlacement::centred); }
    else if (selectedPath().isNotEmpty()) { auto r = getLocalBounds().removeFromRight (96).removeFromTop (96).reduced (6); g.setColour (Col::panelHi); g.fillRoundedRectangle (r.toFloat(), 4.0f); drawCaption (g, r, "NO ART"); }
}

void LibraryPanel::resized()
{
    auto r = getLocalBounds().reduced (6);
    auto right = r.removeFromRight (96); right.removeFromTop (96);
    loadA.setBounds (right.removeFromTop (28).reduced (2)); loadB.setBounds (right.removeFromTop (28).reduced (2));
    auto bar = r.removeFromTop (26); addFiles.setBounds (bar.removeFromLeft (78).reduced (1)); addFolder.setBounds (bar.removeFromLeft (84).reduced (1)); newCrateBtn.setBounds (bar.removeFromLeft (84).reduced (1)); search.setBounds (bar.reduced (3, 1));
    r.removeFromTop (3);
    crateList.setBounds (r.removeFromLeft (130)); r.removeFromLeft (4); table.setBounds (r);
}
}
