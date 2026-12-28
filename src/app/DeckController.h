#pragma once
#include <mutex>
#include "../engine/AudioEngine.h"
#include "../engine/JogController.h"
#include "../library/Library.h"

namespace choom
{
/** Message-thread owner of everything about one deck that is not real-time: track loading / analysis, library
    persistence of cues and grid, tempo/beat sync helpers, memory cues. */
class DeckController
{
public:
    DeckController (int idx, AudioEngine& e, Library& lib, juce::AudioFormatManager& fm, juce::ThreadPool& pool);
    ~DeckController();

    void loadFile (const juce::File& f);
    void unload();
    std::shared_ptr<TrackData> track() const { return trk; }
    TrackInfo* info() const { return trk ? lib.find (trk->path) : nullptr; }
    void tick();                                        // ~30 Hz from the UI timer

    // beat grid
    void setBpm (double bpm);
    void scaleBpm (double factor)                       { setBpm (engine.gridBpm.load() * factor); }
    void nudgeGrid (double ms);
    void setGridToCurrentPosition();
    void tapTempo();
    // sync
    void syncTempo();
    bool syncTempoOnly();
    bool syncTempoForAutoMix (double masterBpm);
    static void drainBackgroundJobs(); // call before the shared AudioFormatManager is destroyed
    void cancelBackgroundJobs(); // invalidate this deck's workers before the shared pool is drained
    void syncBeat()                                     { engine.post (Cmd::SyncBeat); }
    // cues
    void setHotCueLabel (int i, const juce::String& s);
    juce::String hotCueLabel (int i) const;
    juce::Colour hotCueColour (int i) const;
    void cycleHotCueColour (int i);
    void addMemoryCue();
    void gotoMemoryCue (int dir);
    int numMemoryCues() const { auto* t = info(); return t ? (int) t->mem.size() : 0; }
    void toggleAutoLoop (double beats);
    void saveNow();

    DeckEngine& engine;
    JogController jog;
    const int index;
    int loadStatus() const noexcept { return asyncState->status.load (std::memory_order_acquire); }
    juce::String statusText;
    std::function<void()> onTrackChanged;
    std::function<void (const juce::String&)> onError;

private:
    void finishLoad (std::shared_ptr<TrackData> t, Analysis a, juce::String path);
    Param& P (const char* name);

    AudioEngine& audio; Library& lib; juce::AudioFormatManager& formats; juce::ThreadPool& pool;
    std::shared_ptr<TrackData> trk;
    struct AsyncState
    {
        std::mutex callbackMutex;
        std::atomic<bool> alive { true };
        std::atomic<unsigned> serial { 0 };
        std::atomic<int> status { 0 }; // 0 idle, 1 decoding / analysing
    };
    std::shared_ptr<AsyncState> asyncState { std::make_shared<AsyncState>() };
    double lastHot[kNumHotCues]; double lastCue = -2; double lastLoopAutoBeats = 0;
    std::uint64_t lastSourceMisses = 0;
    bool sourceFailureReported = false;
    std::vector<double> taps;

};
}
