#include "DeckEngine.h"
#include <limits>

namespace choom
{
DeckEngine::DeckEngine (int i) : index (i) {}

void DeckEngine::prepare (double sr) { devSR = sr; }

void DeckEngine::loadTrack (std::shared_ptr<TrackData> t, double startFrame, double cueFrame)
{
    if (t == nullptr) { unloadTrack(); return; }
    submit (std::move (t), startFrame, cueFrame);
}

void DeckEngine::unloadTrack()
{
    auto empty = std::make_shared<TrackData>();
    empty->audio.setSize (2, 2); empty->audio.clear(); empty->numFrames = 0;
    submit (std::move (empty), 0.0, 0.0);
}

void DeckEngine::submit (std::shared_ptr<TrackData> t, double startFrame, double cueFrame)
{
    ownedPending = t;
    auto request = std::make_unique<LoadRequest> (LoadRequest { std::move (t), startFrame, cueFrame, submittedSerial + 1 });
    auto* raw = request.get();
    graveyard.push_back (std::move (request));
    ++submittedSerial;
    status.loadSerial.fetch_add (1);

    // Whoever exchanges a request out of the mailbox owns the right to read it. If we get the old one back,
    // the audio thread never saw it and never will, so it can be released here.
    if (auto* superseded = mailbox.exchange (raw, std::memory_order_acq_rel))
        graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(), [superseded] (const auto& r) { return r.get() == superseded; }), graveyard.end());
}

void DeckEngine::collectGarbage()
{
    // Everything older than the request the audio thread last acknowledged is unreachable from it.
    // That request and anything newer (possibly being activated right now) are kept.
    const auto applied = appliedSerial.load (std::memory_order_acquire);
    for (const auto& r : graveyard)
        if (r->serial == applied)
            ownedActive = r->track->numFrames > 0 ? r->track : nullptr;
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(), [applied] (const auto& r) { return r->serial < applied; }), graveyard.end());
}

void DeckEngine::setGrid (double bpm, double offsetSec)
{
    const double sr = status.trackSR.load();
    gridBpm.store (bpm);
    gridOffsetFrames.store (offsetSec * sr);
}

double DeckEngine::framesPerBeat() const
{
    const double bpm = gridBpm.load();
    const double sr = status.trackSR.load();
    return bpm > 1.0 ? 60.0 / bpm * sr : 0.5 * sr;
}

double DeckEngine::nearestBeat (double frame) const
{
    const double b = framesPerBeat(), g = gridOffsetFrames.load();
    if (gridBpm.load() <= 1.0) return frame;
    return std::max (0.0, g + std::round ((frame - g) / b) * b);
}

double DeckEngine::beatPhase() const
{
    const double p = beatPosition();
    return std::isfinite (p) ? p - std::floor (p) : -1.0;
}

double DeckEngine::beatPosition() const
{
    if (gridBpm.load() <= 1.0) return std::numeric_limits<double>::quiet_NaN();
    const double b = framesPerBeat(), g = gridOffsetFrames.load();
    const double p = status.pos.load (std::memory_order_acquire);
    return (p - g) / b; // atomic position snapshot; safe for UI diagnostics and audio-thread sync
}

void DeckEngine::jumpTo (double newPos, bool declick)
{
    if (track == nullptr) return;
    const double len = (double) track->numFrames;
    if (declick) { ghostPos = pos; ghostSpeed = speed * (track->sampleRate / devSR); ghostLeft = ghostTotal = 192; }
    pos = clampv (newPos, 0.0, std::max (0.0, len - 1.0));
    // An external seek/cue/jump outside the loop is an explicit exit from that loop.
    // Natural playback wraps below without calling jumpTo(), so loop playback is unchanged.
    if (declick && loopOn && (pos < loopIn || pos >= loopOut))
    {
        loopOn = false;
        status.loopActive.store (false, std::memory_order_relaxed);
    }
}

void DeckEngine::drainCommands()
{
    if (auto* request = mailbox.exchange (nullptr, std::memory_order_acq_rel))
    {
        if (loadHook) loadHook (loadHookContext, 0);
        // Read through raw pointers only: no shared_ptr copies, so nothing can be destroyed on this thread.
        auto* p = request->track.get();
        const auto serial = request->serial;
        track = p;
        syncRequested.store (false, std::memory_order_release);
        autoMixPositionHeld = false;
        status.autoMixPositionHeld.store (false, std::memory_order_release);
        status.autoMixReleaseConsumed.store (false, std::memory_order_release);
        status.autoMixSourceReady.store (false, std::memory_order_release);
        status.autoMixAdvancedFrames.store (0.0, std::memory_order_release);
        autoMixReleaseSample.store (std::numeric_limits<std::uint64_t>::max(), std::memory_order_release);
        pos = request->startFrame; speed = sv = 0; motorOn = false; braking = false; brakeWasMotorOn = false; cuePreview = false; hotPreview = -1;
        loopOn = false; loopIn = loopOut = -1; ghostLeft = 0;
        status.trackFrames.store ((double) p->numFrames); status.trackSR.store (p->sampleRate);
        status.loaded.store (p->numFrames > 0); status.ended.store (false); status.sourceMisses.store (0); status.sourceFailure.store (false);
        status.loopIn.store (-1); status.loopOut.store (-1); status.loopActive.store (false);
        status.cue.store (request->cueFrame);
        // Acknowledge last: this releases the previous track (and this request's predecessors) for reclamation.
        appliedSerial.store (serial, std::memory_order_release);
        if (loadHook) loadHook (loadHookContext, 1);
    }
    Command c;
    while (queue.pop (c)) applyCommand (c);
}

void DeckEngine::applyCommand (const Command& c)
{
    if (track == nullptr || track->numFrames == 0) return;
    const double sr = track->sampleRate, len = (double) track->numFrames;
    const bool quant = settings.quantize.load();
    auto q = [&] (double f) { return quant ? nearestBeat (f) : f; };
    switch (c.type)
    {
        case Cmd::Play:       motorOn = true; braking = false; brakeWasMotorOn = false; autoMixPositionHeld = false; status.autoMixPositionHeld.store (false, std::memory_order_release); autoMixReleaseSample.store (std::numeric_limits<std::uint64_t>::max(), std::memory_order_release); braking = false; cuePreview = false; hotPreview = -1; status.ended.store (false); break;
        case Cmd::Pause:      motorOn = false; braking = false; brakeWasMotorOn = false; autoMixPositionHeld = false; status.autoMixPositionHeld.store (false, std::memory_order_release); autoMixReleaseSample.store (std::numeric_limits<std::uint64_t>::max(), std::memory_order_release); cuePreview = false; hotPreview = -1; break;
        case Cmd::TogglePlay: braking = false; brakeWasMotorOn = false; if (motorOn) { motorOn = false; autoMixPositionHeld = false; status.autoMixPositionHeld.store (false, std::memory_order_release); autoMixReleaseSample.store (std::numeric_limits<std::uint64_t>::max(), std::memory_order_release); } else { motorOn = true; autoMixPositionHeld = false; status.autoMixPositionHeld.store (false, std::memory_order_release); status.ended.store (false); } cuePreview = false; hotPreview = -1; break;
        case Cmd::CueDown:
        {
            const double cue = status.cue.load();
            if (motorOn && ! cuePreview) { motorOn = false; speed = 0; sv = 0; jumpTo (cue); }       // playing: return to cue and stop
            else if (! motorOn)
            {
                if (std::abs (pos - cue) > 0.01 * sr)                                                 // stopped elsewhere: set cue
                {
                    status.cue.store (q (pos)); speed = sv = 0; jumpTo (status.cue.load());           // and sit on it (matters when quantised)
                }
                else { cuePreview = true; motorOn = true; }                                          // stopped on cue: preview while held
            }
            break;
        }
        case Cmd::CueUp:
            if (cuePreview) { cuePreview = false; motorOn = false; speed = sv = 0; jumpTo (status.cue.load()); }
            break;
        case Cmd::SetCueHere: status.cue.store (q (pos)); break;
        case Cmd::HotCueDown:
        {
            const int i = clampv (c.i, 0, kNumHotCues - 1);
            const double h = status.hot[i].load();
            if (h < 0) status.hot[i].store (q (pos));
            else { jumpTo (h); if (! motorOn) { motorOn = true; hotPreview = i; } }
            break;
        }
        case Cmd::HotCueUp:
        {
            const int i = clampv (c.i, 0, kNumHotCues - 1);
            if (hotPreview == i) { hotPreview = -1; motorOn = false; speed = sv = 0; jumpTo (status.hot[i].load()); }
            break;
        }
        case Cmd::HotCueClear: status.hot[clampv (c.i, 0, kNumHotCues - 1)].store (-1.0); break;
        case Cmd::JogTouch:
            if (c.i && ! touched) { touched = true; anchor = pos; sv = speed * (sr / devSR); handFrom = handTo = handSmooth = 0; handRampLen = handRampPos = 1; samplesSinceHand = 0; lastJogSerial = jogSerial.load(); }
            else if (! c.i && touched) { touched = false; }
            break;
        case Cmd::Brake:
            if (c.i != 0)
            {
                if (! braking) brakeWasMotorOn = motorOn;
                braking = true;
                if (brakeWasMotorOn) motorOn = false;
            }
            else
            {
                braking = false;
                if (! cuePreview) motorOn = brakeWasMotorOn;
                brakeWasMotorOn = false;
            }
            break;
        case Cmd::ReverseHold: reverseHeld = (c.i != 0); break;
        case Cmd::Seek:       jumpTo (c.d); break;
        case Cmd::SeekNormalised: jumpTo (c.d * len); break;
        case Cmd::NudgeFrames: jumpTo (pos + c.d, false); break;
        case Cmd::LoopIn:     loopIn = q (pos); if (loopOut <= loopIn) { loopOn = false; loopOut = -1; } break;
        case Cmd::LoopOut:
        {
            if (loopIn < 0) loopIn = q (pos);
            const double o = q (pos);
            if (o > loopIn + 16) { loopOut = o; loopOn = true; }
            break;
        }
        case Cmd::LoopToggle:
            if (loopOn) loopOn = false;
            else if (loopIn >= 0 && loopOut > loopIn) { loopOn = true; if (pos < loopIn || pos > loopOut) jumpTo (loopIn); }
            break;
        case Cmd::AutoLoop:
        {
            const double lenF = std::max (64.0, c.d * framesPerBeat());
            loopIn = q (pos); loopOut = std::min (len - 1, loopIn + lenF); loopOn = true;
            break;
        }
        case Cmd::LoopHalve:
            if (loopIn >= 0 && loopOut > loopIn) { const double l = (loopOut - loopIn) * 0.5; if (l > 32) { loopOut = loopIn + l; if (pos >= loopOut) jumpTo (loopIn + std::fmod (pos - loopIn, l), false); } }
            break;
        case Cmd::LoopDouble:
            if (loopIn >= 0 && loopOut > loopIn) loopOut = std::min (len - 1, loopIn + (loopOut - loopIn) * 2.0);
            break;
        case Cmd::LoopClear:  loopOn = false; loopIn = loopOut = -1; break;
        case Cmd::SyncBeat:   syncRequested.store (true); break;
        case Cmd::AutoMixPrime:
            motorOn = true;
            braking = false;
            bendCur = bendTarget = 0.0f;
            lastBendSerial = bendSerial.load (std::memory_order_acquire);
            cuePreview = false;
            hotPreview = -1;
            loopOn = false;
            loopIn = loopOut = -1;
            status.loopActive.store (false, std::memory_order_release);
            autoMixPositionHeld = true;
            status.autoMixPositionHeld.store (true, std::memory_order_release);
            status.autoMixReleaseConsumed.store (false, std::memory_order_release);
            status.autoMixSourceReady.store (false, std::memory_order_release);
            status.autoMixAdvancedFrames.store (0.0, std::memory_order_release);
            autoMixReleaseSample.store (std::numeric_limits<std::uint64_t>::max(), std::memory_order_release);
            status.ended.store (false);
            break;
    }
    status.loopIn.store (loopIn); status.loopOut.store (loopOut); status.loopActive.store (loopOn);
}

bool DeckEngine::readFrame (double p, double frameVelocity, bool primaryDemand, float& l, float& r) const noexcept
{
    if (track == nullptr || track->source == nullptr)
    {
        l = r = 0.0f;
        return false;
    }

    const juce::int64 i = (juce::int64) std::floor (p);
    const float f = (float) (p - (double) i);
    float a[4], b[4];
    if (! track->source->tryRead4 (i - 1, frameVelocity, a, b, primaryDemand))
    {
        // A paged source reports a nonblocking miss here. Never wait on the
        // audio thread; its worker owns recovery and page telemetry.
        l = r = 0.0f;
        return false;
    }
    auto herm = [f] (const float* y) // Catmull-Rom; unchanged from the resident renderer
    {
        const float c0 = y[1], c1 = 0.5f * (y[2] - y[0]);
        const float c2 = y[0] - 2.5f * y[1] + 2.0f * y[2] - 0.5f * y[3];
        const float c3 = 0.5f * (y[3] - y[0]) + 1.5f * (y[1] - y[2]);
        return ((c3 * f + c2) * f + c1) * f + c0;
    };
    l = herm (a); r = herm (b);
    return true;
}

void DeckEngine::render (float* outL, float* outR, int n, std::uint64_t blockStartSample, bool autoMixClockPaused)
{
    if (track == nullptr || track->numFrames == 0)
    {
        juce::FloatVectorOperations::clear (outL, n); juce::FloatVectorOperations::clear (outR, n);
        status.playing.store (false); status.peakL.store (0); status.peakR.store (0);
        return;
    }
    const double sr = track->sampleRate;
    const double srRatio = sr / devSR;
    const double len = (double) track->numFrames;
    const float* dl = track->audio.getReadPointer (0);
    const float* dr = track->audio.getReadPointer (1);

    const float inertia = settings.inertia.load();
    const double tau = 0.004 + (double) inertia * inertia * 0.9;                    // 4 ms .. ~0.9 s
    const double alphaFine = 1.0 - std::exp (-1.0 / (tau * devSR));
    const double accelLim = 1.0 / (std::max (0.02f, settings.startTime.load()) * devSR);
    const bool vinyl = settings.vinylBrake.load();
    const double brakeLim = 1.0 / ((vinyl || braking ? std::max (0.05f, settings.brakeTime.load()) : 0.02f) * devSR);
    const double wS = juce::MathConstants<double>::twoPi * (double) settings.scratchHz.load() / devSR;
    const double pitchNow = pitch.load();
    const double dir = reverseHeld ? -1.0 : 1.0;
    const double alphaBend = 1.0 - std::exp (-1.0 / (0.012 * devSR));

    // bend is "live" for 120 ms after the last write, then decays to zero
    const unsigned bs = bendSerial.load();
    if (bs != lastBendSerial) { lastBendSerial = bs; bendHold = (int) (0.12 * devSR); }
    bendTarget = bendHold > 0 ? bend.load() : 0.0f;
    bendHold = std::max (0, bendHold - n);

    if (touched)
    {   // the UI/MIDI layer delivers hand positions at an irregular 60-1000 Hz; ramp linearly between them so the audio rate is continuous
        const unsigned js = jogSerial.load();
        if (js != lastJogSerial)
        {
            lastJogSerial = js;
            handFrom = handSmooth; handTo = jogOffsetSec.load() * sr;
            handRampLen = clampv (samplesSinceHand, 96, (int) (0.03 * devSR)); handRampPos = 0; samplesSinceHand = 0;
        }
    }
    float pkL = 0, pkR = 0;
    double autoMixAdvancedFrames = status.autoMixAdvancedFrames.load (std::memory_order_relaxed);

    for (int i = 0; i < n; ++i)
    {
        if (! autoMixClockPaused && autoMixPositionHeld
            && blockStartSample + (std::uint64_t) i >= autoMixReleaseSample.load (std::memory_order_acquire))
        {
            autoMixPositionHeld = false;
            status.autoMixPositionHeld.store (false, std::memory_order_release);
            status.autoMixReleaseConsumed.store (true, std::memory_order_release);
            autoMixReleaseSample.store (std::numeric_limits<std::uint64_t>::max(), std::memory_order_release);
        }
        const double frameStartPos = pos;
        const double frameStartSpeed = speed, frameStartSv = sv;
        const bool frameStartMotorOn = motorOn, frameStartEnded = status.ended.load (std::memory_order_relaxed);
        bendCur += (float) alphaBend * (bendTarget - bendCur);
        if (touched)
        {
            if (handRampPos < handRampLen) { ++handRampPos; handSmooth = handFrom + (handTo - handFrom) * (double) handRampPos / (double) handRampLen; }
            else handSmooth = handTo;
            ++samplesSinceHand;
            const double err = (anchor + handSmooth) - pos;
            sv += wS * wS * err - 2.0 * wS * sv;                      // critically damped servo
            double np = pos + sv;
            if (np < 0.0) { np = 0.0; sv = 0.0; } else if (np > len - 1.0) { np = len - 1.0; sv = 0.0; }
            pos = np; speed = sv / srRatio;
        }
        else
        {
            const double ts = motorOn ? dir * (1.0 + pitchNow) + (double) bendCur : 0.0;
            double dv;
            if (motorOn) dv = clampv ((ts - speed) * alphaFine, -accelLim * 4.0, accelLim);
            else         dv = clampv (ts - speed, -brakeLim, brakeLim);
            if (std::abs (ts - speed) < 1.0e-7) dv = ts - speed;
            speed += dv;
            sv = speed * srRatio;
            if (! autoMixPositionHeld) pos += sv;
            if (loopOn && loopOut > loopIn)
            {
                if (sv > 0 && pos >= loopOut)      { ghostPos = pos; ghostSpeed = sv; ghostLeft = ghostTotal = 64; pos -= (loopOut - loopIn); }
                else if (sv < 0 && pos < loopIn)   { ghostPos = pos; ghostSpeed = sv; ghostLeft = ghostTotal = 64; pos += (loopOut - loopIn); }
            }
            if (pos >= len - 1.0) { pos = len - 1.0; speed = sv = 0; if (motorOn) { motorOn = false; status.ended.store (true); } }
            else if (pos < 0.0)   { pos = 0.0; speed = sv = 0; }
        }

        float l = 0.0f, r = 0.0f;
        const bool sourceReady = readFrame (pos, sv, true, l, r);
        if (! sourceReady)
        {
            // A cache miss must not make the platter run past audio that has not arrived.
            // Hold the requested position; the page worker fills it asynchronously.
            pos = frameStartPos;
            speed = frameStartSpeed; sv = frameStartSv; motorOn = frameStartMotorOn;
            status.ended.store (frameStartEnded, std::memory_order_relaxed);
            if (ghostLeft == 0) { ghostPos = frameStartPos; ghostSpeed = frameStartSv; ghostLeft = ghostTotal = 192; }
            status.sourceMisses.fetch_add (1, std::memory_order_relaxed);
            if (track != nullptr && track->source != nullptr && track->source->hasPermanentReadFailure())
                status.sourceFailure.store (true, std::memory_order_release);
            if (ghostLeft > 0)
            {
                // During a cold seek, keep the old audio running until the destination
                // page is ready, then perform the existing 192-sample declick crossfade.
                float gl = 0.0f, gr = 0.0f;
                if (readFrame (ghostPos, ghostSpeed, false, gl, gr))
                {
                    const float gg = (float) std::min (1.0, std::abs (ghostSpeed / srRatio) * 20.0);
                    l = gl * gg; r = gr * gg;
                    ghostPos += ghostSpeed;
                }
            }
        }
        else
        {
            // A successful read at the held IN point proves that the exact source
            // page is available before AutoMix is allowed to fade the programme.
            if (autoMixPositionHeld && motorOn)
                status.autoMixSourceReady.store (true, std::memory_order_release);

            // Count only source-backed movement after AutoMix has released the held IN point.
            // Motor spin-up and nonblocking page misses are deliberately not playback evidence.
            if (! autoMixPositionHeld && motorOn && std::abs (pos - frameStartPos) > 1.0e-9)
                autoMixAdvancedFrames += std::abs (pos - frameStartPos);
            const float gate = (float) std::min (1.0, std::abs (speed) * 20.0);   // no DC when the platter is stationary
            l *= gate; r *= gate;
            if (ghostLeft > 0)
            {
                float gl = 0.0f, gr = 0.0f;
                if (readFrame (ghostPos, ghostSpeed, false, gl, gr))
                {
                    const float gg = (float) std::min (1.0, std::abs (ghostSpeed / srRatio) * 20.0);
                    const float w = (float) ghostLeft / (float) ghostTotal;
                    l = l * (1.0f - w) + gl * gg * w; r = r * (1.0f - w) + gr * gg * w;
                    ghostPos += ghostSpeed; --ghostLeft;
                }
                else ghostLeft = 0;
            }
        }
        outL[i] = l; outR[i] = r;
        pkL = std::max (pkL, std::abs (l)); pkR = std::max (pkR, std::abs (r));
    }

    status.pos.store (pos, std::memory_order_relaxed);
    status.autoMixAdvancedFrames.store (autoMixAdvancedFrames, std::memory_order_release);
    status.speed.store (speed, std::memory_order_relaxed);
    status.playing.store (motorOn, std::memory_order_relaxed);
    status.touched.store (touched, std::memory_order_relaxed);
    status.cuePreview.store (cuePreview, std::memory_order_relaxed);
    status.reverse.store (reverseHeld, std::memory_order_relaxed);
    status.effBpm.store (gridBpm.load() * (1.0 + pitchNow), std::memory_order_relaxed);
    status.peakL.store (std::max (status.peakL.load(), pkL)); status.peakR.store (std::max (status.peakR.load(), pkR));  // reader resets via exchange(0)
}
}
