#pragma once
#include "Controls.h"
#include "../library/Library.h"
#include "../analysis/BpmAnalyzer.h"

namespace choom::ui
{
class LibraryPanel : public juce::Component, public juce::TableListBoxModel, private juce::TextEditor::Listener,
                     public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    LibraryPanel (Library& l, juce::AudioFormatManager& fm, juce::ThreadPool& pool);
    ~LibraryPanel() override { cancelBackgroundJobs(); }
    void cancelBackgroundJobs()
    {
        alive->store (false, std::memory_order_release);
        importGeneration->fetch_add (1, std::memory_order_acq_rel);
    }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void refresh();
    // Resolve user actions by the track's stable source path, never by a transient row index.
    bool loadPath (const juce::String& path, int deck);
    juce::String selectedPath() const { const int r = wallMode ? wallSelected : table.getSelectedRow(); return (r >= 0 && r < (int) view.size()) ? view[(size_t) r]->path : juce::String(); }
    std::function<void (int, const juce::File&)> onLoad;

    // TableListBoxModel
    int getNumRows() override { return (int) view.size(); }
    void paintRowBackground (juce::Graphics&, int row, int w, int h, bool selected) override;
    void paintCell (juce::Graphics&, int row, int col, int w, int h, bool selected) override;
    void sortOrderChanged (int col, bool fwd) override { sortCol = col; sortFwd = fwd; refresh(); }
    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;
    void cellDoubleClicked (int row, int, const juce::MouseEvent&) override { loadRow (row, -1); }
    void cellClicked (int row, int, const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) { table.selectRow (row); rowMenu (row); } }
    void selectedRowsChanged (int) override { updateLoadButtons(); updateArtwork(); }
    // files from the OS
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& f, int, int) override;

private:
    struct ImportProgress
    {
        std::atomic<unsigned> scanned { 0 }, total { 0 };
        std::atomic<bool> scanning { false };
    };
    // crate list model (nested to avoid ambiguous overrides)
    int getNumRows_crates() const { return 2 + (int) lib.crates.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool sel);
    void listBoxItemClicked (int row, const juce::MouseEvent& e);
    struct CrateModel : public juce::ListBoxModel
    {
        LibraryPanel& o; explicit CrateModel (LibraryPanel& p) : o (p) {}
        int getNumRows() override { return o.getNumRows_crates(); }
        void paintListBoxItem (int r, juce::Graphics& g, int w, int h, bool s) override { o.paintListBoxItem (r, g, w, h, s); }
        void listBoxItemClicked (int r, const juce::MouseEvent& e) override { o.listBoxItemClicked (r, e); }
    } crateModel { *this };
    void textEditorTextChanged (juce::TextEditor&) override { refresh(); }
    void timerCallback() override
    {
        if (dirtyTick) { dirtyTick = false; refresh(); }
        if (importInProgress && importProgress->scanning.load (std::memory_order_acquire))
        {
            const auto total = importProgress->total.load (std::memory_order_acquire);
            const auto done = importProgress->scanned.load (std::memory_order_acquire);
            const auto label = importRejectNotice ? juce::String ("IMPORT BUSY - WAIT")
                : (total == 0 ? juce::String ("SCANNING...") : "SCANNING " + juce::String (done) + "/" + juce::String (total));
            importProgressLabel.setText (label, juce::dontSendNotification);
            importProgressLabel.setVisible (true);
        }
        if (wallMode) requestVisibleArtwork();
    }
    void loadRow (int row, int deck);
    void rowMenu (int row);
    void crateMenu (int row);
    void addToCrate (const juce::String& crate, const juce::String& path);
    void analysePath (const juce::String& path);
    void newCrate (const juce::StringArray& paths = {});
    void analyseRow (int row);
    void updateLoadButtons();
    void updateArtwork();
    void requestVisibleArtwork();
    void rebuildWallOrder();
    juce::Image cachedArtworkFor (const juce::String& path) const;
    void import (const juce::Array<juce::File>& files, bool folder);
    void applyImportBatch (std::shared_ptr<std::vector<PreparedTrackInfo>> prepared,
                           size_t offset, std::shared_ptr<std::atomic<unsigned>> generation, unsigned myGeneration);

    Library& lib; juce::AudioFormatManager& formats; juce::ThreadPool& pool;
    juce::TableListBox table;
    juce::ListBox crateList;
    juce::TextEditor search;
    juce::Label importProgressLabel;
    juce::TextButton wallBtn { "WALL" }, buildWallBtn { "BUILD MY WALL" }, skipWallBtn { "SKIP FOR NOW" }, wallGoodBtn { "THIS WORKS" }, wallBadBtn { "NOT THIS SET" };
    juce::ComboBox wallContext, wallJourney, wallPriority;
    bool wallSetupComplete = false;
    juce::Rectangle<int> wallBounds, wallDetailBounds;
    int wallSelected = -1, wallHover = -1, wallScrollY = 0;
    int wallContentHeight = 0;
    bool wallMode = true;
    juce::TextButton addFiles { "+ FILES" }, addFolder { "+ FOLDER" }, loadA { "LOAD A" }, loadB { "LOAD B" }, newCrateBtn { "+ CRATE" };
    std::vector<TrackInfo*> view;
    std::vector<int> wallOrder;
    juce::StringArray wallPositive, wallNegative;
    int sortCol = 1; bool sortFwd = true; int crateSel = 0;   // 0 all, 1 recent, 2.. crates
    struct CachedArtwork { juce::String path; juce::Image image; };
    std::vector<CachedArtwork> wallArtCache;
    juce::StringArray wallArtPending, wallArtAttempted;
    juce::Image artwork; juce::String artFor;
    std::unique_ptr<juce::FileChooser> chooser;
    std::shared_ptr<std::atomic<bool>> alive { std::make_shared<std::atomic<bool>> (true) };
    std::shared_ptr<std::atomic<unsigned>> importGeneration { std::make_shared<std::atomic<unsigned>> (0) };
    std::shared_ptr<ImportProgress> importProgress { std::make_shared<ImportProgress>() };
    bool importInProgress = false, importRejectNotice = false;
    bool dirtyTick = false;
};
}
