#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace choom
{
/** Pure, deterministic AutoMix timing and ownership primitives.
    No JUCE objects, audio I/O, allocation, or thread ownership. */
enum class AutoMixState
{
    Off, Armed, Priming, Ready, Mixing, Handoff, Held, ManualTakeover, Stopped, Fault
};

enum class AutoMixEvent
{
    Arm, BeginPriming, IncomingReady, BeginMix, CompleteHandoff,
    Hold, Resume, TakeOver, Stop, Fail, Reset
};

class AutoMixStateMachine
{
public:
    AutoMixState state() const noexcept { return current; }

    bool apply (AutoMixEvent event) noexcept
    {
        if (event == AutoMixEvent::TakeOver)
        {
            if (current == AutoMixState::Off || current == AutoMixState::Stopped || current == AutoMixState::Fault)
                return false;
            current = AutoMixState::ManualTakeover;
            return true;
        }
        if (event == AutoMixEvent::Stop)
        {
            if (current == AutoMixState::Off || current == AutoMixState::Stopped) return false;
            current = AutoMixState::Stopped;
            return true;
        }
        if (event == AutoMixEvent::Fail)
        {
            if (current == AutoMixState::Off || current == AutoMixState::Stopped || current == AutoMixState::ManualTakeover)
                return false;
            current = AutoMixState::Fault;
            return true;
        }
        if (event == AutoMixEvent::Reset)
        {
            if (current != AutoMixState::Stopped && current != AutoMixState::Fault && current != AutoMixState::ManualTakeover)
                return false;
            current = AutoMixState::Off;
            return true;
        }
        if (event == AutoMixEvent::Hold)
        {
            if (current != AutoMixState::Mixing && current != AutoMixState::Ready) return false;
            heldFrom = current;
            current = AutoMixState::Held;
            return true;
        }
        if (event == AutoMixEvent::Resume)
        {
            if (current != AutoMixState::Held) return false;
            current = heldFrom;
            return true;
        }

        switch (current)
        {
            case AutoMixState::Off:
                if (event == AutoMixEvent::Arm) { current = AutoMixState::Armed; return true; }
                break;
            case AutoMixState::Armed:
                if (event == AutoMixEvent::BeginPriming) { current = AutoMixState::Priming; return true; }
                break;
            case AutoMixState::Priming:
                if (event == AutoMixEvent::IncomingReady) { current = AutoMixState::Ready; return true; }
                break;
            case AutoMixState::Ready:
                if (event == AutoMixEvent::BeginMix) { current = AutoMixState::Mixing; return true; }
                break;
            case AutoMixState::Mixing:
                if (event == AutoMixEvent::CompleteHandoff) { current = AutoMixState::Handoff; return true; }
                break;
            case AutoMixState::Handoff:
                if (event == AutoMixEvent::BeginPriming) { current = AutoMixState::Priming; return true; }
                break;
            default: break;
        }
        return false;
    }

private:
    AutoMixState current = AutoMixState::Off;
    AutoMixState heldFrom = AutoMixState::Ready;
};

/** Startup reconciliation: preserve a correctly preloaded adjacent crate item on the other deck. */
struct AutoMixStartupPlan
{
    int activeDeck = 0;
    int activeIndex = -1;
    int incomingDeck = 1;
    int incomingIndex = -1;
    bool valid = false;
    bool incomingAlreadyLoaded = false;
};

inline AutoMixStartupPlan chooseAutoMixStartupPlan (const int deckIndex[2],
                                                     const bool deckLoaded[2],
                                                     const bool deckPlaying[2],
                                                     int sequenceSize) noexcept
{
    AutoMixStartupPlan p;
    if (sequenceSize < 1) return p;

    int selected = -1;
    // If both decks are playing crate tracks, programme order wins: the earlier
    // crate item is outgoing, regardless of which deck is physically A or B.
    if (deckPlaying[0] && deckLoaded[0] && deckIndex[0] >= 0
        && deckPlaying[1] && deckLoaded[1] && deckIndex[1] >= 0)
        selected = deckIndex[0] <= deckIndex[1] ? 0 : 1;
    else
    {
        for (int d = 0; d < 2; ++d)
            if (deckPlaying[d] && deckLoaded[d] && deckIndex[d] >= 0)
            { selected = d; break; }
    }

    if (selected < 0)
        for (int d = 0; d < 2; ++d)
            if (deckLoaded[d] && deckIndex[d] >= 0
                && (selected < 0 || deckIndex[d] < deckIndex[selected]))
                selected = d;

    if (selected < 0)
    {
        p.valid = true; // No crate track loaded: caller loads sequence[0].
        return p;
    }

    p.activeDeck = selected;
    p.activeIndex = deckIndex[selected];
    p.incomingDeck = 1 - selected;
    p.incomingIndex = p.activeIndex + 1;
    p.valid = p.activeIndex < sequenceSize;
    p.incomingAlreadyLoaded = p.incomingIndex < sequenceSize
        && deckLoaded[p.incomingDeck] && deckIndex[p.incomingDeck] == p.incomingIndex;
    return p;
}


/** The single sequence-advance rule used after every completed handoff.
    A valid plan always preserves the current programme deck; at the crate end
    it reports no next item rather than wrapping or incrementing past the end. */
struct AutoMixHandoffPlan
{
    int outgoingDeck = 0;
    int incomingDeck = 1;
    int nextIndex = -1;
    bool valid = false;
    bool hasNext = false;
};

inline AutoMixHandoffPlan makeAutoMixHandoffPlan (int activeDeck, int currentIndex,
                                                  int sequenceSize) noexcept
{
    AutoMixHandoffPlan p;
    // currentIndex == -1 represents a playing intro track that is not
    // part of the selected crate. In that case the first crate item is next.
    if (activeDeck < 0 || activeDeck > 1 || sequenceSize < 1
        || currentIndex < -1 || currentIndex >= sequenceSize)
        return p;
    p.outgoingDeck = activeDeck;
    p.incomingDeck = 1 - activeDeck;
    p.nextIndex = currentIndex + 1;
    p.valid = true;
    p.hasNext = p.nextIndex < sequenceSize;
    return p;
}

/** A queued Play is asynchronous; a stop is manual only after playback
    has been observed for the current deck load. */
inline bool autoMixStoppedDeckIsManualPause (bool loaded, bool playing, bool ended,
                                              bool playbackObserved) noexcept
{
    return loaded && ! playing && ! ended && playbackObserved;
}

inline double autoMixSecondsToNextBar (double beatPosition, double bpm, int beatsPerBar = 4) noexcept
{
    if (! std::isfinite (beatPosition) || ! std::isfinite (bpm)
        || bpm < 20.0 || bpm > 400.0 || beatsPerBar < 1)
        return 0.0;
    double withinBar = std::fmod (beatPosition, (double) beatsPerBar);
    if (withinBar < 0.0) withinBar += beatsPerBar;
    double beats = (double) beatsPerBar - withinBar;
    if (beats >= beatsPerBar - 1.0e-8) beats = 0.0;
    return beats * 60.0 / bpm;
}

constexpr double kAutoMixControllerLookaheadSeconds = 0.15;

/** The audio scheduler guarantees one block of lead itself. If the next
    bar is closer than that lead, schedule at the earliest safe block rather
    than skipping an entire bar and potentially losing the OUT window. */
inline double autoMixEffectiveScheduleDelay (double delayToNextBarSeconds,
                                             double scheduleLeadSeconds) noexcept
{
    if (! std::isfinite (delayToNextBarSeconds) || ! std::isfinite (scheduleLeadSeconds)
        || delayToNextBarSeconds < 0.0 || scheduleLeadSeconds < 0.0)
        return 0.0;
    return std::max (delayToNextBarSeconds, scheduleLeadSeconds);
}

/** A UI timer can wake just after a downbeat. Treat that boundary as the
    target while it is still inside the controller's bounded lateness window;
    otherwise the modulo-based next-bar calculation jumps an entire phrase. */
inline double autoMixSecondsToNextOrJustCrossedBar (double beatPosition,
                                                    double bpm,
                                                    int beatsPerBar = 4,
                                                    double lateToleranceSeconds = kAutoMixControllerLookaheadSeconds) noexcept
{
    if (! std::isfinite (beatPosition) || ! std::isfinite (bpm)
        || ! std::isfinite (lateToleranceSeconds) || bpm < 20.0 || bpm > 400.0
        || beatsPerBar < 1 || lateToleranceSeconds < 0.0)
        return 0.0;
    double withinBar = std::fmod (beatPosition, (double) beatsPerBar);
    if (withinBar < 0.0) withinBar += beatsPerBar;
    const double sinceBar = withinBar * 60.0 / bpm;
    if (sinceBar <= lateToleranceSeconds)
        return 0.0;
    return autoMixSecondsToNextBar (beatPosition, bpm, beatsPerBar);
}

/** The message-thread controller must decide one timer tick before the OUT
    threshold so it can arm the sample-accurate fade at the intended downbeat.
    Without this lookahead, a tick just after a downbeat sees the *following*
    bar and incorrectly declares the OUT window missed. */

inline bool autoMixTransitionWindowReached (double remainingSeconds,
                                            double outgoingSeconds,
                                            double delayToBarSeconds,
                                            double controllerLookaheadSeconds = kAutoMixControllerLookaheadSeconds) noexcept
{
    if (! std::isfinite (remainingSeconds) || ! std::isfinite (outgoingSeconds)
        || ! std::isfinite (delayToBarSeconds) || ! std::isfinite (controllerLookaheadSeconds)
        || outgoingSeconds < 0.0 || delayToBarSeconds < 0.0 || controllerLookaheadSeconds < 0.0)
        return false;
    return remainingSeconds <= outgoingSeconds + delayToBarSeconds + controllerLookaheadSeconds;
}

/** The controller deliberately wakes up before the phrase boundary. That lookahead
    can leave the OUT window a few milliseconds short when the timer fires; permit
    only that bounded shortening, rather than faulting after the lookahead fired. */
inline bool autoMixOutWindowCanBeScheduled (double remainingSeconds,
                                            double outgoingSeconds,
                                            double delayToBarSeconds,
                                            double allowedShorteningSeconds = kAutoMixControllerLookaheadSeconds) noexcept
{
    if (! std::isfinite (remainingSeconds) || ! std::isfinite (outgoingSeconds)
        || ! std::isfinite (delayToBarSeconds) || ! std::isfinite (allowedShorteningSeconds)
        || remainingSeconds < 0.0 || outgoingSeconds <= 0.0
        || delayToBarSeconds < 0.0 || allowedShorteningSeconds < 0.0)
        return false;
    const double available = remainingSeconds - delayToBarSeconds;
    return available >= 0.05 && available >= outgoingSeconds - allowedShorteningSeconds;
}

struct AutoMixTransitionWindowDecision
{
    double delaySeconds = 0.0;
    double availableOutSeconds = 0.0;
    double scheduledOutSeconds = 0.0;
    bool shouldBegin = false;
    bool canSchedule = false;
};

/** Shared production decision for both the READY trigger and transition commit.
    Keeping the boundary, lookahead, and OUT-window validation together prevents
    the controller and commit path from choosing different bars on adjacent ticks. */
inline AutoMixTransitionWindowDecision evaluateAutoMixTransitionWindow (
    double remainingSeconds, double beatPosition, double bpm, int beatsPerBar,
    double scheduleLeadSeconds, double requestedOutSeconds) noexcept
{
    AutoMixTransitionWindowDecision result;
    if (! std::isfinite (remainingSeconds) || remainingSeconds < 0.0
        || ! std::isfinite (requestedOutSeconds) || requestedOutSeconds <= 0.0)
        return result;

    result.delaySeconds = autoMixEffectiveScheduleDelay (
        autoMixSecondsToNextOrJustCrossedBar (beatPosition, bpm, beatsPerBar),
        scheduleLeadSeconds);
    result.availableOutSeconds = remainingSeconds - result.delaySeconds;
    result.shouldBegin = autoMixTransitionWindowReached (
        remainingSeconds, requestedOutSeconds, result.delaySeconds);
    result.canSchedule = autoMixOutWindowCanBeScheduled (
        remainingSeconds, requestedOutSeconds, result.delaySeconds);
    if (result.canSchedule)
        result.scheduledOutSeconds = std::min (requestedOutSeconds, result.availableOutSeconds);
    return result;
}

/** Resolve a transition window without abandoning a prepared incoming deck.
    If the phrase boundary was missed, start the configured OUT/IN envelopes at
    the earliest safe audio block. Keep both requested fade durations intact;
    never pause the incoming deck merely because the UI timer woke late. */
struct AutoMixSchedulePlan
{
    double delaySeconds = 0.0;
    double outgoingSeconds = 0.0;
    bool recoveredLateWindow = false;
    bool valid = false;
};

inline AutoMixSchedulePlan makeAutoMixSchedulePlan (
    const AutoMixTransitionWindowDecision& window,
    double requestedOutSeconds, double remainingSeconds) noexcept
{
    AutoMixSchedulePlan plan;
    if (! std::isfinite (requestedOutSeconds) || requestedOutSeconds <= 0.0
        || ! std::isfinite (remainingSeconds) || remainingSeconds < 0.0)
        return plan;
    if (window.canSchedule && window.scheduledOutSeconds > 0.0)
    {
        plan.delaySeconds = window.delaySeconds;
        plan.outgoingSeconds = window.scheduledOutSeconds;
        plan.valid = true;
        return plan;
    }
    // Timer missed the phrase window: catch up at the earliest safe audio
    // block rather than converting scheduling lateness into a terminal FAULT.
    plan.delaySeconds = 0.0;
    plan.outgoingSeconds = requestedOutSeconds;
    plan.recoveredLateWindow = true;
    plan.valid = true;
    return plan;
}

struct AutoMixTempoMatch
{
    int rangeIndex = 0;
    double pitch = 0.0;       // normalized control value for the selected pitch range
    double effectiveBpm = 0.0;
    bool valid = false;
};

/** AutoMix accepts musically equivalent half/double-time grids, then applies
    its strict +/-16% limit to the residual physical pitch correction. The
    multiplier changes the interpreted beat rate, never the deck's playback rate. */
inline AutoMixTempoMatch calculateAutoMixTempoMatch (double masterBpm, double trackBpm) noexcept
{
    AutoMixTempoMatch result;
    if (! std::isfinite (masterBpm) || ! std::isfinite (trackBpm)
        || masterBpm < 20.0 || masterBpm > 400.0
        || trackBpm < 20.0 || trackBpm > 400.0)
        return result;

    const double rawRatio = masterBpm / trackBpm;
    if (! std::isfinite (rawRatio) || rawRatio <= 0.0) return result;

    // Only octave-equivalent beat interpretations are folded. Do not let
    // arbitrary BPM errors escape the +/-16% pitch-correction ceiling.
    const int octave = (int) std::floor (std::log2 (rawRatio));
    double foldedRatio = 0.0;
    double bestDistance = std::numeric_limits<double>::max();
    double beatRateMultiplier = 1.0;
    for (int k = octave - 2; k <= octave + 2; ++k)
    {
        const double multiplier = std::ldexp (1.0, k);
        const double candidate = rawRatio / multiplier;
        if (candidate < 0.84 || candidate > 1.16) continue;
        const double distance = std::abs (candidate - 1.0);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            foldedRatio = candidate;
            beatRateMultiplier = multiplier;
        }
    }
    if (bestDistance == std::numeric_limits<double>::max()) return result;

    const double correction = foldedRatio - 1.0;
    static constexpr double ranges[] = { 0.06, 0.10, 0.16 };
    int rangeIndex = 2;
    for (int i = 0; i < 2; ++i)
        if (std::abs (correction) <= ranges[i] + 1.0e-9)
        {
            rangeIndex = i;
            break;
        }
    result.rangeIndex = rangeIndex;
    result.pitch = correction / ranges[rangeIndex];
    result.effectiveBpm = trackBpm * beatRateMultiplier * (1.0 + correction);
    result.valid = std::isfinite (result.pitch) && std::abs (result.pitch) <= 1.0 + 1.0e-9
        && std::isfinite (result.effectiveBpm)
        && std::abs (result.effectiveBpm - masterBpm) <= 1.0e-7 * std::max (1.0, masterBpm);
    return result;
}

struct AutoMixTransitionDefinition
{
    int outgoingBars = 16;
    int incomingBars = 16;
    int beatsPerBar = 4;
};

struct AutoMixTransitionTiming
{
    double outgoingSeconds = 0.0;
    double incomingSeconds = 0.0;
    double overlapSeconds = 0.0;
    bool valid = false;
};

/** OUT and IN are deliberately independent. The overlap is the shorter of their
    two fade windows; the later envelope determines when the handoff is complete. */
inline AutoMixTransitionTiming calculateAutoMixTiming (const AutoMixTransitionDefinition& d,
                                                        double outgoingBpm, double incomingBpm) noexcept
{
    AutoMixTransitionTiming t;
    if (d.outgoingBars < 1 || d.incomingBars < 1 || d.beatsPerBar < 1
        || ! std::isfinite (outgoingBpm) || ! std::isfinite (incomingBpm)
        || outgoingBpm < 20.0 || outgoingBpm > 400.0
        || incomingBpm < 20.0 || incomingBpm > 400.0)
        return t;

    t.outgoingSeconds = (double) d.outgoingBars * d.beatsPerBar * 60.0 / outgoingBpm;
    t.incomingSeconds = (double) d.incomingBars * d.beatsPerBar * 60.0 / incomingBpm;
    if (! std::isfinite (t.outgoingSeconds) || ! std::isfinite (t.incomingSeconds)
        || t.outgoingSeconds <= 0.0 || t.incomingSeconds <= 0.0)
        return AutoMixTransitionTiming {};

    t.overlapSeconds = std::min (t.outgoingSeconds, t.incomingSeconds);
    t.valid = true;
    return t;
}

/** Fit both fade envelopes inside the incoming track's playable runway.
    A short track cannot prove a completed handoff if either envelope outlives it.
    Preserve the requested bar timing whenever it fits; only shorten both fades
    when the remaining source audio makes the requested duration impossible. */
inline AutoMixTransitionTiming fitAutoMixTimingToIncomingRunway (
    const AutoMixTransitionTiming& requested, double incomingRunwaySeconds,
    double safetyTailSeconds = 0.25) noexcept
{
    if (! requested.valid || ! std::isfinite (requested.outgoingSeconds)
        || ! std::isfinite (requested.incomingSeconds)
        || ! std::isfinite (incomingRunwaySeconds)
        || ! std::isfinite (safetyTailSeconds)
        || requested.outgoingSeconds <= 0.0 || requested.incomingSeconds <= 0.0
        || incomingRunwaySeconds <= 0.0 || safetyTailSeconds < 0.0)
        return {};

    const double maximumFadeSeconds = incomingRunwaySeconds - safetyTailSeconds;
    if (! std::isfinite (maximumFadeSeconds) || maximumFadeSeconds < 0.05)
        return {};

    AutoMixTransitionTiming fitted = requested;
    fitted.outgoingSeconds = std::min (fitted.outgoingSeconds, maximumFadeSeconds);
    fitted.incomingSeconds = std::min (fitted.incomingSeconds, maximumFadeSeconds);
    fitted.overlapSeconds = std::min (fitted.outgoingSeconds, fitted.incomingSeconds);
    fitted.valid = fitted.outgoingSeconds > 0.0 && fitted.incomingSeconds > 0.0;
    return fitted;
}

inline double autoMixOutgoingGain (double progress) noexcept
{
    const double p = std::max (0.0, std::min (1.0, progress));
    return std::cos (p * 1.57079632679489661923);
}

inline double autoMixIncomingGain (double progress) noexcept
{
    const double p = std::max (0.0, std::min (1.0, progress));
    return std::sin (p * 1.57079632679489661923);
}

inline double autoMixEnvelopeProgress (double elapsedSeconds, double durationSeconds) noexcept
{
    if (! std::isfinite (elapsedSeconds) || ! std::isfinite (durationSeconds) || durationSeconds <= 0.0)
        return 0.0;
    return std::max (0.0, std::min (1.0, elapsedSeconds / durationSeconds));
}
}
