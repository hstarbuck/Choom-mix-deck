#include "AudioEngine.h"
#include <limits>

namespace choom
{
static const float kPitchRanges[4] = { 0.06f, 0.10f, 0.16f, 0.50f };
float pitchRangeFor (float idx) { return kPitchRanges[clampv ((int) std::lround (idx), 0, 3)]; }

AudioEngine::AudioEngine()
{
    for (int d = 0; d < kNumDecks; ++d) { decks[(size_t) d] = std::make_unique<DeckEngine> (d); chPeak[d].store (0); }
    for (int d = 0; d < kNumDecks; ++d)
    {
        const juce::String p = "deck" + juce::String (d + 1) + ".", n = "Deck " + juce::String (d + 1) + " ";
        auto& q = dp[d];
        q.trim = &params.add (p + "trim", n + "Trim", -24.0f, 24.0f, 0.0f);
        q.eqHigh = &params.add (p + "eqHigh", n + "EQ High", 0.0f, 1.0f, 0.5f);
        q.eqMid  = &params.add (p + "eqMid",  n + "EQ Mid",  0.0f, 1.0f, 0.5f);
        q.eqLow  = &params.add (p + "eqLow",  n + "EQ Low",  0.0f, 1.0f, 0.5f);
        q.killHigh = &params.add (p + "killHigh", n + "Kill High", 0, 1, 0);
        q.killMid  = &params.add (p + "killMid",  n + "Kill Mid", 0, 1, 0);
        q.killLow  = &params.add (p + "killLow",  n + "Kill Low", 0, 1, 0);
        q.filter = &params.add (p + "filter", n + "Filter", 0.0f, 1.0f, 0.5f);
        q.fader = &params.add (p + "fader", n + "Channel Fader", 0.0f, 1.0f, 1.0f);
        q.cue = &params.add (p + "cue", n + "Cue (PFL)", 0, 1, 0);
        q.xassign = &params.add (p + "xassign", n + "Crossfader Assign (0 A, 1 Thru, 2 B)", 0, 2, d == 0 ? 0.0f : 2.0f);
        q.pitch = &params.add (p + "pitch", n + "Pitch Fader", -1.0f, 1.0f, 0.0f);
        q.range = &params.add (p + "range", n + "Pitch Range (0..3 = 6/10/16/50 %)", 0, 3, 1);
    }
    pXfPos = &params.add ("xf.pos", "Crossfader", 0.0f, 1.0f, 0.0f);
    pXfCurve = &params.add ("xf.curve", "Crossfader Curve (0 equal-power, 1 linear, 2 cut)", 0, 2, 0);
    pXfSlope = &params.add ("xf.slope", "Crossfader Cut Width", 0.0f, 1.0f, 0.5f);
    pXfRev = &params.add ("xf.reverse", "Crossfader Reverse", 0, 1, 0);
    pMasterGain = &params.add ("master.gain", "Master Level (dB)", -60.0f, 6.0f, -6.0f, -18.0f);
    pHpVol = &params.add ("hp.vol", "Headphone Level (dB)", -60.0f, 6.0f, -6.0f, -18.0f);
    pHpMix = &params.add ("hp.mix", "Headphone Cue/Master", 0.0f, 1.0f, 0.5f);
    pEqLoHz = &params.add ("eq.lowHz", "EQ Low/Mid Crossover (Hz)", 60.0f, 500.0f, 250.0f, 200.0f);
    pEqHiHz = &params.add ("eq.highHz", "EQ Mid/High Crossover (Hz)", 1000.0f, 8000.0f, 2500.0f, 2500.0f);
    pFilterRes = &params.add ("filter.res", "Filter Resonance", 0.5f, 4.0f, 0.9f);
    for (int u = 0; u < 2; ++u)
    {
        const juce::String p = "fx" + juce::String (u + 1) + ".", n = "FX " + juce::String (u + 1) + " ";
        fx[u].type = &params.add (p + "type", n + "Type", 0, (float) FxType::Count - 1, u == 0 ? (float) FxType::Echo : (float) FxType::Reverb);
        fx[u].on   = &params.add (p + "on", n + "On", 0, 1, 0);
        fx[u].mix  = &params.add (p + "mix", n + "Wet/Dry", 0, 1, 0.5f);
        fx[u].p1   = &params.add (p + "p1", n + "Param 1", 0, 1, 0.5f);
        fx[u].p2   = &params.add (p + "p2", n + "Param 2", 0, 1, 0.5f);
        fx[u].div  = &params.add (p + "div", n + "Beat Division", 0, 6, 2);
        fx[u].sync = &params.add (p + "sync", n + "Beat Sync", 0, 1, 1);
        fx[u].aA   = &params.add (p + "assignA", n + "Assign Deck 1", 0, 1, u == 0 ? 1.0f : 0.0f);
        fx[u].aB   = &params.add (p + "assignB", n + "Assign Deck 2", 0, 1, u == 0 ? 1.0f : 0.0f);
        fx[u].aM   = &params.add (p + "assignM", n + "Assign Master", 0, 1, u == 1 ? 1.0f : 0.0f);
    }
    masterPeakL.store (0); masterPeakR.store (0); hpPeak.store (0);
}

AudioEngine::~AudioEngine() { stopRecording(); writerThread.stopThread (2000); }

void AudioEngine::prepare (double sr, int blockSize)
{
    // JUCE supplies the maximum callback block size here; one such block is
    // enough lead for the next processChunk to snapshot a UI-thread schedule.
    maxAudioBlockSize.store (clampv (blockSize, 1, kMaxBlock), std::memory_order_release);
    // A device-rate change invalidates sample-count schedules. Fail closed rather
    // than allowing a transition to run at the wrong duration.
    clearAutoMixAutomation();
    autoMixSampleClock.store (0, std::memory_order_release);
    // A WAV header has a fixed sample rate. Never continue writing into it after a device-rate change.
    if (recording.load (std::memory_order_acquire) && std::abs (sr - recordingSampleRate.load()) > 0.5)
    {
        stopRecording();
        recordingRateChanged.store (true, std::memory_order_release);
    }
    sampleRate = sr;
    surroundLfeState = 0.0f;
    for (auto& d : decks) d->prepare (sr);
    for (auto& s : strips)
    {
        s.eq.prepare (sr); s.filt.prepare (sr);
        for (auto& f : s.fxp) f.prepare (sr);
        s.trim.reset (sr, 0.02); s.trim.setCurrentAndTargetValue (1.0f);
        s.gain.reset (sr, 0.002); s.gain.setCurrentAndTargetValue (0.0f);
    }
    for (auto& f : masterFx) f.prepare (sr);
    masterGain.reset (sr, 0.02); masterGain.setCurrentAndTargetValue (dbToGain (-6.0f));
    hpGain.reset (sr, 0.02); hpGain.setCurrentAndTargetValue (dbToGain (-6.0f));
    limiter.prepare (sr, -1.0f, 120.0f);
    for (auto& b : buf) b.setSize (2, kMaxBlock);
    cueBus.setSize (2, kMaxBlock); masterBus.setSize (2, kMaxBlock); hpBus.setSize (2, kMaxBlock);
}

void AudioEngine::crossGains (float p, int curve, float slope, bool reverse, float& gA, float& gB) noexcept
{
    if (reverse) p = 1.0f - p;
    constexpr float hp = juce::MathConstants<float>::halfPi;
    switch (curve)
    {
        case 0:  gA = std::cos (p * hp); gB = std::sin (p * hp); break;                         // equal power
        case 1:  gA = std::min (1.0f, 2.0f * (1.0f - p)); gB = std::min (1.0f, 2.0f * p); break; // constant-gain blend
        default: { const float w = 0.5f - 0.47f * slope; gA = clampv ((1.0f - p) / w, 0.0f, 1.0f); gB = clampv (p / w, 0.0f, 1.0f); break; }   // scratch cut
    }
}

FxSnapshot AudioEngine::snapshot (int u, int bit, double bpm) const
{
    FxSnapshot s;
    s.type = (FxType) clampv ((int) std::lround (fx[u].type->get()), 0, (int) FxType::Count - 1);
    const bool assigned = (bit == 0 ? fx[u].aA : bit == 1 ? fx[u].aB : fx[u].aM)->get() > 0.5f;
    s.on = fx[u].on->get() > 0.5f && assigned;
    s.mix = fx[u].mix->get(); s.p1 = fx[u].p1->get(); s.p2 = fx[u].p2->get();
    s.div = (int) std::lround (fx[u].div->get()); s.sync = fx[u].sync->get() > 0.5f;
    s.beatSec = bpm > 20.0 ? 60.0 / bpm : 0.5;
    return s;
}

void AudioEngine::alignBeat (int d)
{
    const int o = 1 - d;
    const double po = decks[(size_t) o]->beatPhase(), pd = decks[(size_t) d]->beatPhase();
    if (po < 0 || pd < 0) return;
    double diff = po - pd; diff -= std::round (diff);
    decks[(size_t) d]->jumpBy (diff * decks[(size_t) d]->framesPerBeat());
}

void AudioEngine::processBlock (float* const* outs, int numOuts, int n)
{
    const auto t0 = juce::Time::getHighResolutionTicks();
    int done = 0;
    while (done < n)
    {
        const int m = std::min (kMaxBlock, n - done);
        float* chunk[64]; const int nc = std::min (numOuts, 64);
        for (int c = 0; c < nc; ++c) chunk[c] = outs[c] != nullptr ? outs[c] + done : nullptr;
        processChunk (chunk, nc, m);
        done += m;
    }
    const double used = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
    cpuLoadPermille.store ((int) (1000.0 * used / ((double) n / sampleRate)));
}

void AudioEngine::processChunk (float* const* outs, int numOuts, int n)
{
    const bool autoMix = autoMixEnabled.load (std::memory_order_acquire);
    const bool autoMixPaused = autoMixHeld.load (std::memory_order_acquire);
    if (! autoMix)
    {
        const int curve = (int) std::lround (pXfCurve->get());
        const int reverse = pXfRev->get() > 0.5f ? 1 : 0;
        const float slope = pXfSlope->get();
        bool routingChanged = manualRouteCurve.exchange (curve, std::memory_order_acq_rel) != curve;
        routingChanged = (manualRouteReverse.exchange (reverse, std::memory_order_acq_rel) != reverse) || routingChanged;
        routingChanged = (std::abs (manualRouteSlope.exchange (slope, std::memory_order_acq_rel) - slope) > 1.0e-6f) || routingChanged;
        for (int d = 0; d < kNumDecks; ++d)
        {
            const int assignment = (int) std::lround (dp[d].xassign->get());
            routingChanged = (manualRouteAssignment[d].exchange (assignment, std::memory_order_acq_rel) != assignment) || routingChanged;
        }
        if (routingChanged)
            for (auto& reference : manualCrossfadeReference)
                reference.store (1.0f, std::memory_order_release);
    }
    const std::uint64_t autoMixBlockStart = autoMixSampleClock.load (std::memory_order_acquire);
    std::uint64_t autoMixEnvelopeSequence = autoMixScheduleSequence.load (std::memory_order_acquire);
    if (autoMix)
    {
        const auto before = autoMixEnvelopeSequence;
        if ((before & 1u) == 0u)
        {
            AutoMixEnvelopeSnapshot next[kNumDecks];
            for (int d = 0; d < kNumDecks; ++d)
            {
                next[d].state = autoMixEnvelope[d].state.load (std::memory_order_acquire);
                next[d].startSample = autoMixEnvelope[d].startSample.load (std::memory_order_relaxed);
                next[d].durationSamples = autoMixEnvelope[d].durationSamples.load (std::memory_order_relaxed);
                next[d].fadeIn = autoMixEnvelope[d].fadeIn.load (std::memory_order_relaxed);
            }
            const auto after = autoMixScheduleSequence.load (std::memory_order_acquire);
            if (before == after && (after & 1u) == 0u)
            {
                autoMixEnvelopeSequence = after;
                for (int d = 0; d < kNumDecks; ++d) autoMixCached[d] = next[d];
            }
        }
    }
    for (int c = 0; c < numOuts; ++c)
        if (outs[c] != nullptr) juce::FloatVectorOperations::clear (outs[c], n);

    for (int d = 0; d < kNumDecks; ++d)
    {
        auto& deck = *decks[(size_t) d];
        deck.drainCommands();
        // The envelope snapshot is the audio thread's authoritative transition
        // schedule. Reassert its release sample after draining deck commands so
        // a queued command cannot strand a primed incoming platter at IN.
        const auto& envelope = autoMixCached[d];
        if (autoMix && (envelope.state & 3u) == 1u && envelope.fadeIn)
            deck.scheduleAutoMixRelease (envelope.startSample);
    }
    for (int d = 0; d < kNumDecks; ++d)
        if (decks[(size_t) d]->takeSyncRequest()) alignBeat (d);

    const float loHz = pEqLoHz->get(), hiHz = pEqHiHz->get(), res = pFilterRes->get();
    float gA, gB;
    crossGains (pXfPos->get(), (int) std::lround (pXfCurve->get()), pXfSlope->get(), pXfRev->get() > 0.5f, gA, gB);

    cueBus.clear (0, n); masterBus.clear (0, n);
    double tempoMaster = 0.0;
    for (int d = 0; d < kNumDecks; ++d)
    {
        const auto& q = dp[d];
        auto& dk = *decks[(size_t) d];
        dk.pitch.store (q.pitch->get() * pitchRangeFor (q.range->get()));
        float* L = buf[d].getWritePointer (0); float* R = buf[d].getWritePointer (1);
        dk.render (L, R, n, autoMixBlockStart, autoMixPaused);
        if (tempoMaster <= 0.0 && dk.status.playing.load() && dk.effectiveBpm() > 20.0) tempoMaster = dk.effectiveBpm();

        auto& s = strips[d];
        s.trim.setTargetValue (dbToGain (q.trim->get()));
        for (int i = 0; i < n; ++i) { const float g = s.trim.getNextValue(); L[i] *= g; R[i] *= g; }

        s.eq.setCrossovers (loHz, hiHz);
        s.eq.setGains (eqKnobToGain (q.eqLow->get(),  q.killLow->get()  > 0.5f),
                       eqKnobToGain (q.eqMid->get(),  q.killMid->get()  > 0.5f),
                       eqKnobToGain (q.eqHigh->get(), q.killHigh->get() > 0.5f));
        s.eq.process (L, R, n);
        s.filt.setResonance (res); s.filt.setPosition (q.filter->get()); s.filt.process (L, R, n);

        const double bpm = dk.effectiveBpm();
        for (int u = 0; u < 2; ++u) s.fxp[u].process (L, R, n, snapshot (u, d, bpm));

        float pk = 0;                                         // channel meter: post-EQ / pre-fader
        for (int i = 0; i < n; ++i) pk = std::max (pk, std::max (std::abs (L[i]), std::abs (R[i])));
        chPeak[d].store (std::max (chPeak[d].load(), pk));

        if (q.cue->get() > 0.5f)
        { juce::FloatVectorOperations::add (cueBus.getWritePointer (0), L, n); juce::FloatVectorOperations::add (cueBus.getWritePointer (1), R, n); }

        const int assign = (int) std::lround (q.xassign->get());
        const float xg = assign == 0 ? gA : assign == 2 ? gB : 1.0f;
        const float f = q.fader->get();
        // During manual playback, normalise each deck against its own route
        // at the AutoMix handoff point. The live slider stays stationary and
        // unity at that point, while still fading normally as it moves.
        const float reference = manualCrossfadeReference[d].load (std::memory_order_acquire);
        const float manualXg = reference > 1.0e-7f ? std::min (1.0f, xg / reference) : xg;
        if (! autoMix && autoMixManualGainPending[d].exchange (false, std::memory_order_acq_rel))
            s.gain.setCurrentAndTargetValue (autoMixManualGain[d].load (std::memory_order_acquire));
        s.gain.setTargetValue ((autoMix ? 1.0f : manualXg) * f * f);
        float* mL = masterBus.getWritePointer (0); float* mR = masterBus.getWritePointer (1);
        auto envelope = autoMixCached[d];
        const float endpoint = envelope.fadeIn ? 1.0f : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float g = s.gain.getNextValue();
            const auto sample = autoMixBlockStart + (autoMixPaused ? 0u : (std::uint64_t) i);
            float fade = 1.0f;
            if (autoMix && (envelope.state & 3u) == 1u)
            {
                if (sample < envelope.startSample)
                    fade = envelope.fadeIn ? 0.0f : 1.0f;
                else if (envelope.durationSamples == 0 || sample - envelope.startSample >= envelope.durationSamples)
                {
                    fade = endpoint;
                    const auto completedState = (envelope.state & ~std::uint64_t { 3 }) | 2u;
                    auto expectedState = envelope.state;
                    autoMixEnvelope[d].state.compare_exchange_strong (
                        expectedState, completedState, std::memory_order_acq_rel, std::memory_order_acquire);
                    envelope.state = completedState;
                }
                else
                {
                    const double p = (double) (sample - envelope.startSample) / (double) envelope.durationSamples;
                    constexpr double halfPi = 1.57079632679489661923;
                    fade = (float) (envelope.fadeIn ? std::sin (p * halfPi) : std::cos (p * halfPi));
                }
            }
            else if (autoMix && (envelope.state & 3u) == 2u)
                fade = endpoint;
            const float total = g * (autoMix ? fade : 1.0f);
            mL[i] += L[i] * total; mR[i] += R[i] * total;
        }
        autoMixCached[d] = envelope;
    }

    float* mL = masterBus.getWritePointer (0); float* mR = masterBus.getWritePointer (1);
    for (int u = 0; u < 2; ++u) masterFx[u].process (mL, mR, n, snapshot (u, 2, tempoMaster));
    masterGain.setTargetValue (dbToGain (pMasterGain->get()));
    for (int i = 0; i < n; ++i) { const float g = masterGain.getNextValue(); mL[i] *= g; mR[i] *= g; }

    if (limiterEnabled.load (std::memory_order_relaxed)) limiter.process (mL, mR, n);
    float pl = 0, pr = 0;
    for (int i = 0; i < n; ++i)
    {
        mL[i] = clampv (mL[i], -1.0f, 1.0f); mR[i] = clampv (mR[i], -1.0f, 1.0f);
        pl = std::max (pl, std::abs (mL[i])); pr = std::max (pr, std::abs (mR[i]));
    }
    masterPeakL.store (std::max (masterPeakL.load(), pl)); masterPeakR.store (std::max (masterPeakR.load(), pr));

    if (autoMix && ! autoMixPaused)
        autoMixSampleClock.fetch_add ((std::uint64_t) n, std::memory_order_release);

    // ---- recording (post-limiter master) - non-blocking hand-off to the writer thread
    if (recording.load (std::memory_order_relaxed))
    {
        const juce::SpinLock::ScopedTryLockType tl (writerLock);
        if (tl.isLocked() && threadedWriter != nullptr)
        {
            const float* src[2] = { mL, mR };
            if (threadedWriter->write (src, n)) recordedFrames.fetch_add (n, std::memory_order_relaxed);
            else if (recording.load (std::memory_order_acquire)) recordingDropouts.fetch_add (1, std::memory_order_relaxed);
        }
        else if (recording.load (std::memory_order_acquire))
        {
            // stopRecording() clears recording before taking this lock. Recheck after a
            // failed try-lock so shutdown contention is not reported as an audio dropout.
            recordingDropouts.fetch_add (1, std::memory_order_relaxed);
        }
    }

    // ---- master speaker routing + headphones
    const int routing = hpRouting.load (std::memory_order_relaxed);
    const auto layout = masterOutputLayout.load (std::memory_order_acquire);
    const int surroundChannels = masterOutputChannelCount (layout);
    const int mp = layout == MasterOutputLayout::Stereo ? masterPair.load() * 2 : 0;
    const int hpp = hpPair.load() * 2;

    bool surroundOutputsAvailable = numOuts >= surroundChannels;
    for (int ch = 0; ch < surroundChannels && surroundOutputsAvailable; ++ch)
        surroundOutputsAvailable = outs[ch] != nullptr;

    if (layout != MasterOutputLayout::Stereo && surroundOutputsAvailable)
    {
        float frame[8] {};
        const float lfeAlpha = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 120.0f
                                                / (float) juce::jmax (1.0, sampleRate));
        for (int i = 0; i < n; ++i)
        {
            encodeStereoSpeakerFill (mL[i], mR[i], layout, surroundLfeState, lfeAlpha, frame);
            for (int ch = 0; ch < surroundChannels; ++ch)
                outs[ch][i] = clampv (frame[ch], -1.0f, 1.0f);
        }
    }
    else if (mp + 1 < numOuts && outs[mp] != nullptr && outs[mp + 1] != nullptr)
    {
        // A requested surround layout falls back to the configured stereo pair
        // unless the device actually has every required channel enabled.
        juce::FloatVectorOperations::copy (outs[mp], mL, n);
        juce::FloatVectorOperations::copy (outs[mp + 1], mR, n);
    }
    else if (numOuts == 1 && outs[0] != nullptr)
    {
        for (int i = 0; i < n; ++i) outs[0][i] = 0.5f * (mL[i] + mR[i]);
    }

    if (routing != 0)
    {
        hpGain.setTargetValue (dbToGain (pHpVol->get()));
        const float mix = pHpMix->get();
        float* cL = cueBus.getWritePointer (0); float* cR = cueBus.getWritePointer (1);
        float hpk = 0;
        const bool headphonePairOutsideMaster = layout == MasterOutputLayout::Stereo
            ? hpp != mp : hpp >= surroundChannels;
        if (routing == 1 && hpp + 1 < numOuts && outs[hpp] != nullptr && outs[hpp + 1] != nullptr && headphonePairOutsideMaster)
        {
            for (int i = 0; i < n; ++i)
            {
                const float g = hpGain.getNextValue();
                const float a = (cL[i] * (1.0f - mix) + mL[i] * mix) * g;
                const float b = (cR[i] * (1.0f - mix) + mR[i] * mix) * g;
                outs[hpp][i] = clampv (a, -1.0f, 1.0f);
                outs[hpp + 1][i] = clampv (b, -1.0f, 1.0f);
                hpk = std::max (hpk, std::max (std::abs (a), std::abs (b)));
            }
        }
        else if (routing == 2 && layout == MasterOutputLayout::Stereo && mp + 1 < numOuts && outs[mp] != nullptr && outs[mp + 1] != nullptr)
        {
            // Legacy split mode is meaningful only for a stereo master pair.
            for (int i = 0; i < n; ++i)
            {
                const float g = hpGain.getNextValue();
                const float h = (0.5f * (cL[i] + cR[i]) * (1.0f - mix)
                               + 0.5f * (mL[i] + mR[i]) * mix) * g;
                outs[mp][i] = clampv (h, -1.0f, 1.0f);
                outs[mp + 1][i] = 0.5f * (mL[i] + mR[i]);
                hpk = std::max (hpk, std::abs (h));
            }
        }
        hpPeak.store (std::max (hpPeak.load(), hpk));
    }
}


void AudioEngine::armAutoMixMuted (int deckIndex) noexcept
{
    if (deckIndex < 0 || deckIndex >= kNumDecks) return;
    for (auto& reference : manualCrossfadeReference)
        reference.store (1.0f, std::memory_order_release);
    manualRouteCurve.store ((int) std::lround (pXfCurve->get()), std::memory_order_release);
    manualRouteReverse.store (pXfRev->get() > 0.5f ? 1 : 0, std::memory_order_release);
    manualRouteSlope.store (pXfSlope->get(), std::memory_order_release);
    for (int d = 0; d < kNumDecks; ++d)
        manualRouteAssignment[d].store ((int) std::lround (dp[d].xassign->get()), std::memory_order_release);
    auto& envelope = autoMixEnvelope[deckIndex];
    autoMixScheduleSequence.fetch_add (1, std::memory_order_acq_rel);
    const auto generation = (envelope.state.load (std::memory_order_relaxed) >> 2) + 1;
    envelope.state.store (generation << 2, std::memory_order_release);
    envelope.fadeIn.store (true, std::memory_order_relaxed);
    envelope.startSample.store (std::numeric_limits<std::uint64_t>::max(), std::memory_order_relaxed);
    envelope.durationSamples.store (1, std::memory_order_relaxed);
    envelope.state.store ((generation << 2) | 1u, std::memory_order_release);
    autoMixScheduleSequence.fetch_add (1, std::memory_order_release);
    autoMixEnabled.store (true, std::memory_order_release);
}

bool AudioEngine::scheduleAutoMixFade (int deckIndex, bool fadeIn, std::uint64_t delaySamples,
                                       std::uint64_t durationSamples) noexcept
{
    if (deckIndex < 0 || deckIndex >= kNumDecks || durationSamples == 0)
        return false;
    auto& envelope = autoMixEnvelope[deckIndex];
    autoMixScheduleSequence.fetch_add (1, std::memory_order_acq_rel);
    const auto generation = (envelope.state.load (std::memory_order_relaxed) >> 2) + 1;
    envelope.state.store (generation << 2, std::memory_order_release);
    envelope.fadeIn.store (fadeIn, std::memory_order_relaxed);
    envelope.startSample.store (autoMixSampleClock.load (std::memory_order_acquire) + delaySamples,
                                std::memory_order_relaxed);
    envelope.durationSamples.store (durationSamples, std::memory_order_relaxed);
    envelope.state.store ((generation << 2) | 1u, std::memory_order_release);
    autoMixScheduleSequence.fetch_add (1, std::memory_order_release);
    autoMixEnabled.store (true, std::memory_order_release);
    return true;
}

bool AudioEngine::scheduleAutoMixTransition (int outgoingDeck, int incomingDeck, std::uint64_t delaySamples,
                                                  std::uint64_t outgoingDuration, std::uint64_t incomingDuration) noexcept
{
    if (outgoingDeck < 0 || outgoingDeck >= kNumDecks || incomingDeck < 0 || incomingDeck >= kNumDecks
        || outgoingDeck == incomingDeck || outgoingDuration == 0 || incomingDuration == 0)
        return false;
    const auto start = autoMixSampleClock.load (std::memory_order_acquire)
                     + delaySamples + (std::uint64_t) maxAudioBlockSize.load (std::memory_order_acquire);
    auto& outgoing = autoMixEnvelope[outgoingDeck];
    auto& incoming = autoMixEnvelope[incomingDeck];
    autoMixScheduleSequence.fetch_add (1, std::memory_order_acq_rel);
    const auto outgoingGeneration = (outgoing.state.load (std::memory_order_relaxed) >> 2) + 1;
    const auto incomingGeneration = (incoming.state.load (std::memory_order_relaxed) >> 2) + 1;
    outgoing.state.store (outgoingGeneration << 2, std::memory_order_release);
    incoming.state.store (incomingGeneration << 2, std::memory_order_release);
    outgoing.fadeIn.store (false, std::memory_order_relaxed);
    incoming.fadeIn.store (true, std::memory_order_relaxed);
    outgoing.startSample.store (start, std::memory_order_relaxed);
    incoming.startSample.store (start, std::memory_order_relaxed);
    decks[(size_t) incomingDeck]->scheduleAutoMixRelease (start);
    outgoing.durationSamples.store (outgoingDuration, std::memory_order_relaxed);
    incoming.durationSamples.store (incomingDuration, std::memory_order_relaxed);
    outgoing.state.store ((outgoingGeneration << 2) | 1u, std::memory_order_release);
    incoming.state.store ((incomingGeneration << 2) | 1u, std::memory_order_release);
    autoMixScheduleSequence.fetch_add (1, std::memory_order_release);
    autoMixEnabled.store (true, std::memory_order_release);
    return true;
}

void AudioEngine::clearAutoMixAutomation() noexcept
{
    autoMixHeld.store (false, std::memory_order_release);
    autoMixEnabled.store (false, std::memory_order_release);
    for (auto& envelope : autoMixEnvelope)
    {
        const auto generation = (envelope.state.load (std::memory_order_relaxed) >> 2) + 1;
        envelope.state.store (generation << 2, std::memory_order_release);
    }
}

void AudioEngine::primeManualGainForAutoMixRelease (int deckIndex, float gain) noexcept
{
    if (deckIndex < 0 || deckIndex >= kNumDecks) return;
    autoMixManualGain[deckIndex].store (clampv (gain, 0.0f, 1.0f), std::memory_order_release);
    autoMixManualGainPending[deckIndex].store (true, std::memory_order_release);
}

void AudioEngine::releaseAutoMixToManual (const juce::String& changedParam) noexcept
{
    const float gainA = (float) juce::jlimit (0.0, 1.0, autoMixCurrentGain (0));
    const float gainB = (float) juce::jlimit (0.0, 1.0, autoMixCurrentGain (1));
    const int assignA = (int) std::lround (params["deck1.xassign"].get());
    const int assignB = (int) std::lround (params["deck2.xassign"].get());
    // AutoMix is an independent two-deck envelope, not a motorised crossfader.
    // Never move the performer's physical crossfader as a side effect of a
    // completed transition or takeover. Keep A/B assignments intact and
    // compensate channel-strip gains against the current physical routing.
    float crossLeft = 1.0f, crossRight = 1.0f;
    const int curve = (int) std::lround (params["xf.curve"].get());
    const float slope = params["xf.slope"].get();
    const bool reverse = params["xf.reverse"].get() > 0.5f;
    crossGains (params["xf.pos"].get(), curve, slope, reverse, crossLeft, crossRight);
    const float routeA = assignA == 0 ? crossLeft : assignA == 2 ? crossRight : 1.0f;
    const float routeB = assignB == 0 ? crossLeft : assignB == 2 ? crossRight : 1.0f;
    const float referenceA = gainA > 1.0e-5f && routeA > 1.0e-7f ? routeA : 1.0f;
    const float referenceB = gainB > 1.0e-5f && routeB > 1.0e-7f ? routeB : 1.0f;
    manualCrossfadeReference[0].store (referenceA, std::memory_order_release);
    manualCrossfadeReference[1].store (referenceB, std::memory_order_release);
    const float effectiveRouteA = routeA / referenceA;
    const float effectiveRouteB = routeB / referenceB;
    if (changedParam != "deck1.fader")
    {
        const float fader = effectiveRouteA > 1.0e-7f ? std::sqrt (gainA / effectiveRouteA) : 1.0f;
        params["deck1.fader"].setActual (clampv (fader, 0.0f, 1.0f));
    }
    if (changedParam != "deck2.fader")
    {
        const float fader = effectiveRouteB > 1.0e-7f ? std::sqrt (gainB / effectiveRouteB) : 1.0f;
        params["deck2.fader"].setActual (clampv (fader, 0.0f, 1.0f));
    }

    // Prime the strip smoothers to the exact gain the manual mixer will
    // produce on its next block, avoiding a one-block jump as envelopes stop.
    primeManualGainForAutoMixRelease (0, effectiveRouteA * std::pow (params["deck1.fader"].get(), 2.0f));
    primeManualGainForAutoMixRelease (1, effectiveRouteB * std::pow (params["deck2.fader"].get(), 2.0f));
    manualRouteCurve.store (curve, std::memory_order_release);
    manualRouteReverse.store (reverse ? 1 : 0, std::memory_order_release);
    manualRouteSlope.store (slope, std::memory_order_release);
    manualRouteAssignment[0].store (assignA, std::memory_order_release);
    manualRouteAssignment[1].store (assignB, std::memory_order_release);
    clearAutoMixAutomation();
}

float AudioEngine::autoMixGainAtSample (int deckIndex, std::uint64_t sample) noexcept
{
    auto& envelope = autoMixEnvelope[deckIndex];
    const auto state = envelope.state.load (std::memory_order_acquire);
    const int phase = (int) (state & 3u);
    if (phase == 0) return 1.0f;
    const bool fadeIn = envelope.fadeIn.load (std::memory_order_relaxed);
    const float endpoint = fadeIn ? 1.0f : 0.0f;
    if (phase == 2) return endpoint;

    const auto start = envelope.startSample.load (std::memory_order_relaxed);
    if (sample < start) return fadeIn ? 0.0f : 1.0f;
    const auto duration = envelope.durationSamples.load (std::memory_order_relaxed);
    if (duration == 0 || sample - start >= duration)
    {
        auto expectedState = state;
        envelope.state.compare_exchange_strong (expectedState, (state & ~std::uint64_t { 3 }) | 2u,
                                                std::memory_order_acq_rel, std::memory_order_acquire);
        return endpoint;
    }
    const double progress = (double) (sample - start) / (double) duration;
    constexpr double halfPi = 1.57079632679489661923;
    return (float) (fadeIn ? std::sin (progress * halfPi) : std::cos (progress * halfPi));
}

bool AudioEngine::autoMixFadeFinished (int deckIndex) const noexcept
{
    return deckIndex >= 0 && deckIndex < kNumDecks
        && (autoMixEnvelope[deckIndex].state.load (std::memory_order_acquire) & 3u) == 2u;
}

double AudioEngine::autoMixCurrentGain (int deckIndex) const noexcept
{
    if (deckIndex < 0 || deckIndex >= kNumDecks || ! autoMixEnabled.load (std::memory_order_acquire))
        return 1.0;
    const auto now = autoMixSampleClock.load (std::memory_order_acquire);
    auto& envelope = const_cast<AutoMixEnvelope&> (autoMixEnvelope[deckIndex]);
    const auto state = envelope.state.load (std::memory_order_acquire);
    const int phase = (int) (state & 3u);
    if (phase == 0) return 1.0;
    const bool fadeIn = envelope.fadeIn.load (std::memory_order_relaxed);
    if (phase == 2) return fadeIn ? 1.0 : 0.0;
    const auto start = envelope.startSample.load (std::memory_order_relaxed);
    if (now < start) return fadeIn ? 0.0 : 1.0;
    const auto duration = envelope.durationSamples.load (std::memory_order_relaxed);
    if (duration == 0 || now - start >= duration) return fadeIn ? 1.0 : 0.0;
    const double p = (double) (now - start) / (double) duration;
    constexpr double halfPi = 1.57079632679489661923;
    return fadeIn ? std::sin (p * halfPi) : std::cos (p * halfPi);
}

double AudioEngine::autoMixCrossfadePosition (int outgoingDeck, int incomingDeck) const noexcept
{
    const double outgoing = autoMixCurrentGain (outgoingDeck);
    const double incoming = autoMixCurrentGain (incomingDeck);
    constexpr double halfPi = 1.57079632679489661923;
    return std::clamp (std::atan2 (incoming, outgoing) / halfPi, 0.0, 1.0);
}

void AudioEngine::renderOffline (juce::AudioBuffer<float>& out)
{
    const int total = out.getNumSamples();
    for (int pos = 0; pos < total; pos += 512)
    {
        const int m = std::min (512, total - pos);
        float* ptrs[64]; const int nc = std::min (out.getNumChannels(), 64);
        for (int c = 0; c < nc; ++c) ptrs[c] = out.getWritePointer (c) + pos;
        processBlock (ptrs, nc, m);
    }
}

bool AudioEngine::startRecording (const juce::File& f, int bits, int writerBufferFrames)
{
    stopRecording();
    f.deleteFile();
    std::unique_ptr<juce::FileOutputStream> fos (f.createOutputStream());
    if (fos == nullptr) return false;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (fos.get(), sampleRate, 2, bits, {}, 0));
    if (w == nullptr) return false;
    fos.release();
    #if JUCE_MAJOR_VERSION >= 8
    writerThread.startThread (juce::Thread::Priority::normal);
#else
    writerThread.startThread();
#endif
    const int bufferFrames = writerBufferFrames > 0 ? writerBufferFrames : (int) sampleRate * 2;
    auto tw = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (w.release(), writerThread, bufferFrames);
    recordedFrames.store (0); recordingDropouts.store (0); recordingRateChanged.store (false); recordingSampleRate.store (sampleRate); recordingFile = f;
    { const juce::SpinLock::ScopedLockType sl (writerLock); threadedWriter = std::move (tw); }
    recording.store (true);
    return true;
}

void AudioEngine::stopRecording()
{
    recording.store (false);
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> tw;
    { const juce::SpinLock::ScopedLockType sl (writerLock); tw = std::move (threadedWriter); }
    tw.reset();                    // flushes and closes the file on the calling (non-audio) thread
}
}
