#pragma once
#include "../engine/AudioEngine.h"
#include "../engine/JogController.h"
#include "../library/Library.h"
#include <limits>

namespace choom
{
// Fold tempo ratios by octave so half/double-time matches remain within pitch range.
inline double foldSyncRatio (double ratio)
{
    if (! std::isfinite (ratio) || ratio <= 0.0) return 0.0;
    const int octave = (int) std::floor (std::log2 (ratio));
    double best = 0.0, bestMovement = std::numeric_limits<double>::max();
    for (int k = octave - 2; k <= octave + 2; ++k)
    {
        const double candidate = std::ldexp (ratio, -k);
        if (candidate < 0.5 || candidate > 1.5) continue;
        const double movement = std::abs (std::log (candidate));
        if (movement < bestMovement) { bestMovement = movement; best = candidate; }
    }
    return best;
}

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
    void cancelBackgroundJobs();

    DeckEngine& engine;
    JogController jog;
    const int index;
    std::atomic<int> loadState { 0 };                   // 0 idle, 1 decoding, 2 analysing
    juce::String statusText;
    std::function<void()> onTrackChanged;
    std::function<void (const juce::String&)> onError;

private:
    void finishLoad (std::shared_ptr<TrackData> t, Analysis a, juce::String path);
    Param& P (const char* name);

    AudioEngine& audio; Library& lib; juce::AudioFormatManager& formats; juce::ThreadPool& pool;
    std::shared_ptr<TrackData> trk;
    std::shared_ptr<std::atomic<bool>> alive { std::make_shared<std::atomic<bool>> (true) };
    std::atomic<unsigned> loadSerial { 0 };
    double lastHot[kNumHotCues]; double lastCue = -2; double lastLoopAutoBeats = 0;
    std::vector<double> taps;
};
}
