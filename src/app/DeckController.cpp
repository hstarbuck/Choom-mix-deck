#include "DeckController.h"
#include "../engine/AutoMixCore.h"
#include "../analysis/BpmAnalyzer.h"
#include "../ui/LookAndFeel.h"
#include <limits>
#include <cmath>

namespace choom
{
namespace
{
juce::ThreadPool& sharedWaveformPool()
{
    // One process-wide waveform lane prevents each deck from creating its own
    // full-track scanner. Jobs are cancellable and never run on the audio thread.
    static juce::ThreadPool pool (1);
    return pool;
}
}

void DeckController::drainBackgroundJobs()
{
    // Deck owners must first be destroyed (which cancels their jobs) and their
    // decode pool drained, so no later task can enqueue another waveform job.
    sharedWaveformPool().removeAllJobs (true, -1);
}
DeckController::DeckController (int idx, AudioEngine& e, Library& l, juce::AudioFormatManager& fm, juce::ThreadPool& p)
    : engine (e.deck (idx)), jog (e.deck (idx)), index (idx), audio (e), lib (l), formats (fm), pool (p)
{ for (auto& h : lastHot) h = -1; }

DeckController::~DeckController() { cancelBackgroundJobs(); }

void DeckController::cancelBackgroundJobs()
{
    std::lock_guard<std::mutex> callbackLock (asyncState->callbackMutex);
    asyncState->alive.store (false, std::memory_order_release);
    asyncState->serial.fetch_add (1, std::memory_order_acq_rel);
    asyncState->status.store (0, std::memory_order_release);
    if (trk) trk->backgroundCancel.store (true, std::memory_order_release);
}

Param& DeckController::P (const char* name) { return audio.params["deck" + juce::String (index + 1) + "." + name]; }

void DeckController::loadFile (const juce::File& f)
{
    if (! f.existsAsFile()) { if (onError) onError ("File not found: " + f.getFullPathName()); return; }
    const auto state = asyncState;
    const unsigned serial = state->serial.fetch_add (1, std::memory_order_acq_rel) + 1;
    state->status.store (1, std::memory_order_release); statusText = "LOADING  " + f.getFileNameWithoutExtension();
    Analysis cached; bool haveCache = false;
    if (auto* t = lib.find (f.getFullPathName())) if (t->cacheValid()) { cached.valid = true; cached.bpm = t->bpm; cached.gridOffsetSec = t->gridOffset; cached.key = t->key; haveCache = true; }
    auto* self = this; auto* fm = &formats;
    pool.addJob ([state, serial, f, cached, haveCache, self, fm]
    {
        juce::String err;
        auto cancelled = [state, serial]
        {
            return ! state->alive.load (std::memory_order_acquire)
                || state->serial.load (std::memory_order_acquire) != serial;
        };
        auto t = TrackData::decode (f, *fm, err, cancelled);
        if (t == nullptr)
        {
            juce::MessageManager::callAsync ([state, serial, self, err]
            {
                std::lock_guard<std::mutex> callbackLock (state->callbackMutex);
                if (! state->alive.load (std::memory_order_acquire)
                    || state->serial.load (std::memory_order_acquire) != serial) return;
                state->status.store (0, std::memory_order_release);
                self->statusText = "ERROR"; if (self->onError) self->onError (err);
            });
            return;
        }
        const bool paged = t->audio.getNumSamples() == 0;
        Analysis a = cached;
        if (! paged && ! haveCache)
        {
            state->status.store (2, std::memory_order_release);
            auto r = BpmAnalyzer::analyse (t->audio.getReadPointer (0), t->audio.getReadPointer (1), t->numFrames, t->sampleRate, cancelled);
            if (cancelled()) return;
            a.valid = r.valid; a.bpm = r.bpm; a.gridOffsetSec = r.gridOffsetSec; a.confidence = r.confidence;
            a.key = KeyAnalyzer::analyse (t->audio.getReadPointer (0), t->audio.getReadPointer (1), t->numFrames, t->sampleRate);
        }
        if (cancelled()) return;

        // Activate a paged track as soon as its opening pages are ready. Waveform indexing
        // and musical analysis are independent background consumers; neither gates playback.
        juce::MessageManager::callAsync ([state, serial, self, t, a, path = f.getFullPathName()]
        {
            std::lock_guard<std::mutex> callbackLock (state->callbackMutex);
            if (! state->alive.load (std::memory_order_acquire)
                || state->serial.load (std::memory_order_acquire) != serial) return;
            self->finishLoad (t, a, path);
        });

        if (paged)
        {
            // Playback may be reading an FFmpeg-generated WAV rather than the original MP3.
            // Every background consumer must reopen the exact decoded source and retain TrackData.
            const juce::File decoderFile = t->decodedAudioFile();
            std::lock_guard<std::mutex> callbackLock (state->callbackMutex);
            if (! state->alive.load (std::memory_order_acquire)
                || state->serial.load (std::memory_order_acquire) != serial) return;

            sharedWaveformPool().addJob ([state, t, decoderFile, fm]
            {
                auto cancelled = [state, t]
                {
                    return ! state->alive.load (std::memory_order_acquire)
                        || t->backgroundCancel.load (std::memory_order_acquire);
                };
                if (cancelled()) return;
                std::unique_ptr<juce::AudioFormatReader> reader (fm->createReaderFor (decoderFile));
                juce::int64 failedAt = -1;
                bool ok = false;
                juce::String failure;
                try
                {
                    if (reader == nullptr) failure = "Could not reopen decoded audio for waveform scan";
                    else
                    {
                        ok = t->buildPeaksFromReader (*reader, cancelled, &failedAt);
                        if (! ok) failure = cancelled() ? juce::String() : (failedAt >= 0
                            ? "Decoder read failed at " + juce::String (failedAt) + " frames"
                            : "Waveform peak allocation or indexing failed");
                    }
                }
                catch (const std::bad_alloc&) { failure = "Not enough memory to allocate waveform index"; }
                catch (...) { failure = "Unexpected exception while building waveform index"; }
                if (cancelled()) return;
                if (! ok)
                {
                    t->peaks.clear(); t->peakPyramid.clear();
                    t->peaksFailedAtFrame = failedAt;
                    t->peaksFailureReason = failure.isNotEmpty() ? failure : "Unknown waveform indexing failure";
                    juce::Logger::writeToLog ("[waveform] " + decoderFile.getFileName() + ": " + t->peaksFailureReason);
                    t->peaksFailed.store (true, std::memory_order_relaxed);
                }
                else
                {
                    t->peaksFailedAtFrame = -1; t->peaksFailureReason.clear();
                    t->peaksFailed.store (false, std::memory_order_relaxed);
                }
                t->peaksReady.store (true, std::memory_order_release);
            });

            if (! haveCache)
            {
                const juce::String originalPath = f.getFullPathName();
                self->pool.addJob ([state, self, t, decoderFile, originalPath, fm]
                {
                    auto cancelled = [state, t]
                    {
                        return ! state->alive.load (std::memory_order_acquire)
                            || t->backgroundCancel.load (std::memory_order_acquire);
                    };
                    if (cancelled()) return;
                    std::unique_ptr<juce::AudioFormatReader> reader (fm->createReaderFor (decoderFile));
                    if (reader == nullptr || reader->sampleRate <= 0.0 || cancelled()) return;

                    const auto analysisFrames = std::min<juce::int64> (t->numFrames, (juce::int64) std::ceil (reader->sampleRate * 240.0));
                    if (analysisFrames <= 0 || analysisFrames > std::numeric_limits<int>::max()) return;
                    const auto scratchBytes = DecodeBudget::safeBytes ((std::uint64_t) analysisFrames, 2, sizeof (float), 65536ull * 2ull * sizeof (float));
                    auto scratch = TrackData::budget().acquire (scratchBytes, cancelled, std::chrono::milliseconds (60000));
                    if (scratch.status != DecodeBudget::Status::Granted) return;

                    juce::AudioBuffer<float> window (2, (int) analysisFrames);
                    juce::AudioBuffer<float> chunk (2, 65536);
                    bool readOk = true;
                    for (juce::int64 pos = 0; pos < analysisFrames; pos += 65536)
                    {
                        if (cancelled()) return;
                        const int count = (int) std::min<juce::int64> (65536, analysisFrames - pos);
                        chunk.clear();
                        if (! reader->read (&chunk, 0, count, pos, true, reader->numChannels > 1)) { readOk = false; break; }
                        if (reader->numChannels == 1) chunk.copyFrom (1, 0, chunk, 0, 0, count);
                        window.copyFrom (0, (int) pos, chunk, 0, 0, count);
                        window.copyFrom (1, (int) pos, chunk, 1, 0, count);
                    }
                    if (! readOk || cancelled())
                    {
                        if (! cancelled()) juce::Logger::writeToLog ("[analysis] paged-track analysis read failed: " + decoderFile.getFileName());
                        return;
                    }

                    Analysis analysed;
                    const auto bpm = BpmAnalyzer::analyse (window.getReadPointer (0), window.getReadPointer (1), analysisFrames, reader->sampleRate, cancelled);
                    if (cancelled()) return;
                    analysed.valid = bpm.valid; analysed.bpm = bpm.bpm; analysed.gridOffsetSec = bpm.gridOffsetSec; analysed.confidence = bpm.confidence;
                    analysed.key = KeyAnalyzer::analyse (window.getReadPointer (0), window.getReadPointer (1), analysisFrames, reader->sampleRate);
                    if (cancelled() || (! analysed.valid && analysed.key < 0)) return;

                    juce::MessageManager::callAsync ([state, self, t, analysed, originalPath]
                    {
                        std::lock_guard<std::mutex> callbackLock (state->callbackMutex);
                        if (! state->alive.load (std::memory_order_acquire) || self->trk != t) return;
                        t->analysis = analysed;
                        // A manual BPM edit made while analysis was running takes precedence.
                        if (analysed.valid && self->engine.gridBpm.load() <= 1.0)
                        {
                            self->lib.storeAnalysis (originalPath, analysed, juce::File (originalPath));
                            self->engine.gridBpm.store (analysed.bpm);
                            self->engine.gridOffsetFrames.store (analysed.gridOffsetSec * t->sampleRate);
                            self->lib.saveIfDirty();
                        }
                        if (self->onTrackChanged) self->onTrackChanged();
                    });
                });
            }
        }
    });
}

void DeckController::finishLoad (std::shared_ptr<TrackData> t, Analysis a, juce::String path)
{
    const juce::File f (path);
    auto& ti = lib.addOrUpdate (f, formats);
    if (! ti.cacheValid() && a.valid) lib.storeAnalysis (path, a, f);
    if (trk && trk != t) trk->backgroundCancel.store (true, std::memory_order_release);
    t->backgroundCancel.store (false, std::memory_order_release);
    lastSourceMisses = 0; sourceFailureReported = false;
    engine.status.sourceMisses.store (0, std::memory_order_relaxed);
    engine.status.sourceFailure.store (false, std::memory_order_release);
    t->analysis = a; trk = t;
    const double cueFrame = ti.cue > 0 ? ti.cue * t->sampleRate : 0.0;     // library stores seconds, engine wants frames
    engine.loadTrack (t, 0.0, cueFrame);
    engine.gridBpm.store (ti.bpm); engine.gridOffsetFrames.store (ti.gridOffset * t->sampleRate);
    for (int i = 0; i < kNumHotCues; ++i) { engine.setHotCue (i, ti.hot[i]); lastHot[i] = ti.hot[i]; }
    lastCue = ti.cue > 0 ? ti.cue : 0.0;
    lib.noteLoaded (path);
    asyncState->status.store (0, std::memory_order_release); statusText = (t->decoderBackend.containsIgnoreCase ("ffmpeg") ? "[FFMPEG] " : "") + t->title;
    lib.saveIfDirty();
    if (onTrackChanged) onTrackChanged();
}

void DeckController::unload() { asyncState->serial.fetch_add (1, std::memory_order_acq_rel); if (trk) trk->backgroundCancel.store (true, std::memory_order_release); trk.reset(); lastSourceMisses = 0; sourceFailureReported = false; engine.status.sourceMisses.store (0, std::memory_order_relaxed); engine.status.sourceFailure.store (false, std::memory_order_release); statusText.clear(); engine.unloadTrack(); engine.gridBpm.store (0); asyncState->status.store (0, std::memory_order_release); statusText = {}; if (onTrackChanged) onTrackChanged(); }

void DeckController::tick()
{
    engine.collectGarbage();
    auto* ti = info(); if (ti == nullptr) return;
    if (engine.loadSettled() && engine.status.sourceFailure.load (std::memory_order_acquire) && ! sourceFailureReported)
    {
        sourceFailureReported = true;
        statusText = "AUDIO READ ERROR";
        if (onError) onError ("An audio page could not be decoded for " + (trk != nullptr ? trk->path : juce::String ("this track")) + ". Playback has held its position rather than skipping the damaged audio.");
    }
    if (sourceFailureReported) statusText = "AUDIO READ ERROR";
    else
    {
        const auto misses = engine.status.sourceMisses.load (std::memory_order_relaxed);
        if (misses > lastSourceMisses) statusText = "BUFFERING";
        else if (statusText == "BUFFERING") statusText = ti->title;
        lastSourceMisses = misses;
    }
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

bool DeckController::syncTempoForAutoMix (double masterBpm)
{
    const auto match = calculateAutoMixTempoMatch (masterBpm, engine.gridBpm.load (std::memory_order_acquire));
    if (! match.valid) return false;
    P ("range").setActual ((float) match.rangeIndex);
    P ("pitch").setActual ((float) match.pitch);
    return true;
}

void DeckController::syncTempoOnly()
{
    auto& other = audio.deck (1 - index);
    const double ob = other.effectiveBpm(), mb = engine.gridBpm.load();
    if (! std::isfinite (ob) || ! std::isfinite (mb) || ob < 20 || mb < 20) return;

    // DJs commonly treat half/double-time grids as equivalent. Fold the raw
    // ratio by powers of two before calculating pitch, choosing the equivalent
    // inside the supported 0.5x..1.5x playback interval with the least movement.
    const double ratio = ob / mb;
    if (! std::isfinite (ratio) || ratio <= 0.0) return;
    const int octave = (int) std::floor (std::log2 (ratio));
    double folded = 0.0, bestDistance = std::numeric_limits<double>::max();
    for (int k = octave - 2; k <= octave + 2; ++k)
    {
        const double candidate = std::ldexp (ratio, -k);
        if (candidate < 0.5 || candidate > 1.5) continue;
        const double distance = std::abs (candidate - 1.0);
        if (distance < bestDistance) { bestDistance = distance; folded = candidate; }
    }
    if (bestDistance == std::numeric_limits<double>::max()) return;

    const double needed = folded - 1.0;
    static const double ranges[4] = { 0.06, 0.10, 0.16, 0.50 };
    if (std::abs (needed) > ranges[3] + 1.0e-9) return;
    int ri = 3;
    for (int i = 0; i < 3; ++i)
        if (std::abs (needed) <= ranges[i] * 0.995) { ri = i; break; }
    P ("range").setActual ((float) ri);
    P ("pitch").setActual ((float) clampv (needed / ranges[ri], -1.0, 1.0));
}


void DeckController::syncTempo()
{
    syncTempoOnly();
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
