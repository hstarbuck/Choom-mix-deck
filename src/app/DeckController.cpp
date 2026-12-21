#include "DeckController.h"
#include "../analysis/BpmAnalyzer.h"
#include "../ui/LookAndFeel.h"

namespace choom
{
DeckController::DeckController (int idx, AudioEngine& e, Library& l, juce::AudioFormatManager& fm, juce::ThreadPool& p)
    : engine (e.deck (idx)), jog (e.deck (idx)), index (idx), audio (e), lib (l), formats (fm), pool (p)
{ for (auto& h : lastHot) h = -1; }

DeckController::~DeckController() { cancelBackgroundJobs(); }

void DeckController::cancelBackgroundJobs()
{
    alive->store (false, std::memory_order_release);
    ++loadSerial;
}

Param& DeckController::P (const char* name) { return audio.params["deck" + juce::String (index + 1) + "." + name]; }

void DeckController::loadFile (const juce::File& f)
{
    if (! f.existsAsFile()) { if (onError) onError ("File not found: " + f.getFullPathName()); return; }
    const unsigned serial = ++loadSerial;
    loadState = 1; statusText = "LOADING  " + f.getFileNameWithoutExtension();
    Analysis cached; bool haveCache = false;
    if (auto* t = lib.find (f.getFullPathName())) if (t->cacheValid()) { cached.valid = true; cached.bpm = t->bpm; cached.gridOffsetSec = t->gridOffset; cached.key = t->key; haveCache = true; }
    auto aliveFlag = alive; auto* self = this; auto* fm = &formats;
    pool.addJob ([=]
    {
        juce::String err;
        auto t = TrackData::decode (f, *fm, err, [aliveFlag, self, serial] { return ! aliveFlag->load() || self->loadSerial.load() != serial; });
        if (t == nullptr)
        {
            juce::MessageManager::callAsync ([=] { if (! aliveFlag->load() || self->loadSerial.load() != serial) return; self->loadState = 0; self->statusText = "ERROR"; if (self->onError) self->onError (err); });
            return;
        }
        if (! aliveFlag->load() || self->loadSerial.load() != serial) return;
        Analysis a = cached;
        if (! haveCache)
        {
            self->loadState = 2;
            auto r = BpmAnalyzer::analyse (t->audio.getReadPointer (0), t->audio.getReadPointer (1), t->numFrames, t->sampleRate, [aliveFlag, self, serial] { return ! aliveFlag->load() || self->loadSerial.load() != serial; });
            if (! aliveFlag->load() || self->loadSerial.load() != serial) return;
            a.valid = r.valid; a.bpm = r.bpm; a.gridOffsetSec = r.gridOffsetSec; a.confidence = r.confidence;
            a.key = KeyAnalyzer::analyse (t->audio.getReadPointer (0), t->audio.getReadPointer (1), t->numFrames, t->sampleRate);
            if (! aliveFlag->load() || self->loadSerial.load() != serial) return;
        }
        juce::MessageManager::callAsync ([=] { if (! aliveFlag->load() || self->loadSerial.load() != serial) return; self->finishLoad (t, a, f.getFullPathName()); });
    });
}

void DeckController::finishLoad (std::shared_ptr<TrackData> t, Analysis a, juce::String path)
{
    const juce::File f (path);
    auto& ti = lib.addOrUpdate (f, formats);
    if (! ti.cacheValid() && a.valid) lib.storeAnalysis (path, a, f);
    t->analysis = a; trk = t;
    const double cueFrame = ti.cue > 0 ? ti.cue * t->sampleRate : 0.0;     // library stores seconds, engine wants frames
    engine.loadTrack (t, 0.0, cueFrame);
    engine.gridBpm.store (ti.bpm); engine.gridOffsetFrames.store (ti.gridOffset * t->sampleRate);
    for (int i = 0; i < kNumHotCues; ++i) { engine.setHotCue (i, ti.hot[i]); lastHot[i] = ti.hot[i]; }
    lastCue = ti.cue > 0 ? ti.cue : 0.0;
    lib.noteLoaded (path);
    loadState = 0; statusText = (t->decoderBackend.containsIgnoreCase ("ffmpeg") ? "[FFMPEG] " : "") + t->title;
    lib.saveIfDirty();
    if (onTrackChanged) onTrackChanged();
}

void DeckController::unload() { ++loadSerial; trk.reset(); engine.unloadTrack(); engine.gridBpm.store (0); loadState = 0; statusText = {}; if (onTrackChanged) onTrackChanged(); }

void DeckController::tick()
{
    engine.collectGarbage();
    auto* ti = info(); if (ti == nullptr) return;
    bool changed = false;
    for (int i = 0; i < kNumHotCues; ++i)
    {
        const double h = engine.status.hot[i].load();
        if (std::abs (h - lastHot[i]) > 0.5) { ti->hot[i] = h; lastHot[i] = h; if (h >= 0 && ti->hotColour[i] == 0) ti->hotColour[i] = ui::Col::hotCue (i).getARGB(); changed = true; }
    }
    const double cueSec = engine.status.cue.load() / std::max (1.0, engine.status.trackSR.load());
    if (std::abs (cueSec - lastCue) > 1.0e-4 && engine.status.loaded.load() && engine.loadSettled()) { ti->cue = cueSec; lastCue = cueSec; changed = true; }
    if (changed) { lib.markDirty(); }
}

void DeckController::saveNow() { lib.saveIfDirty(); }

void DeckController::setBpm (double bpm)
{
    bpm = clampv (bpm, 30.0, 300.0);
    engine.gridBpm.store (bpm);
    if (auto* t = info()) { t->bpm = bpm; t->analysed = true; lib.markDirty(); }
}

void DeckController::nudgeGrid (double ms)
{
    const double sr = engine.status.trackSR.load();
    const double off = engine.gridOffsetFrames.load() + ms * 0.001 * sr;
    engine.gridOffsetFrames.store (off);
    if (auto* t = info()) { t->gridOffset = off / sr; lib.markDirty(); }
}

void DeckController::setGridToCurrentPosition()
{
    const double pos = engine.status.pos.load(), sr = engine.status.trackSR.load();
    engine.gridOffsetFrames.store (pos);
    if (auto* t = info()) { t->gridOffset = pos / sr; lib.markDirty(); }
}

void DeckController::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (! taps.empty() && now - taps.back() > 2500) taps.clear();
    taps.push_back (now);
    if (taps.size() > 8) taps.erase (taps.begin());
    if (taps.size() >= 3) setBpm (60000.0 / ((taps.back() - taps.front()) / (double) (taps.size() - 1)));
}

void DeckController::syncTempo()
{
    auto& other = audio.deck (1 - index);
    const double ob = other.effectiveBpm(), mb = engine.gridBpm.load();
    if (ob < 20 || mb < 20) return;
    const double foldedRatio = foldSyncRatio (ob / mb);
    if (foldedRatio <= 0.0) return;
    const double needed = foldedRatio - 1.0;
    static const double ranges[4] = { 0.06, 0.10, 0.16, 0.50 };
    int ri = 3; for (int i = 0; i < 4; ++i) if (std::abs (needed) <= ranges[i] * 0.995) { ri = i; break; }
    P ("range").setActual ((float) ri);
    P ("pitch").setActual ((float) clampv (needed / ranges[ri], -1.0, 1.0));
    engine.post (Cmd::SyncBeat);
}

void DeckController::setHotCueLabel (int i, const juce::String& s) { if (auto* t = info()) { t->hotLabel[i] = s; lib.markDirty(); } }
juce::String DeckController::hotCueLabel (int i) const { auto* t = info(); return t ? t->hotLabel[i] : juce::String(); }
juce::Colour DeckController::hotCueColour (int i) const { auto* t = info(); return (t && t->hotColour[i] != 0) ? juce::Colour (t->hotColour[i]) : ui::Col::hotCue (i); }
void DeckController::cycleHotCueColour (int i)
{
    if (auto* t = info()) { int k = 0; for (int j = 0; j < 8; ++j) if (ui::Col::hotCue (j).getARGB() == hotCueColour (i).getARGB()) k = j; t->hotColour[i] = ui::Col::hotCue ((k + 1) % 8).getARGB(); lib.markDirty(); }
}

void DeckController::addMemoryCue()
{
    if (auto* t = info()) { const double pos = engine.status.pos.load(); t->mem.push_back ({ pos, "M" + juce::String ((int) t->mem.size() + 1) });
        std::sort (t->mem.begin(), t->mem.end(), [] (auto& a, auto& b) { return a.frame < b.frame; }); lib.markDirty(); }
}

void DeckController::gotoMemoryCue (int dir)
{
    auto* t = info(); if (t == nullptr || t->mem.empty()) return;
    const double pos = engine.status.pos.load(), tol = 0.05 * engine.status.trackSR.load();
    double target = -1;
    if (dir > 0) { for (auto& m : t->mem) if (m.frame > pos + tol) { target = m.frame; break; } if (target < 0) target = t->mem.front().frame; }
    else         { for (auto it = t->mem.rbegin(); it != t->mem.rend(); ++it) if (it->frame < pos - tol) { target = it->frame; break; } if (target < 0) target = t->mem.back().frame; }
    engine.post (Cmd::Seek, 0, target);
}

void DeckController::toggleAutoLoop (double beats)
{
    if (engine.status.loopActive.load() && std::abs (lastLoopAutoBeats - beats) < 1e-9) { engine.post (Cmd::LoopToggle); return; }
    lastLoopAutoBeats = beats; engine.post (Cmd::AutoLoop, 0, beats);
}
}
