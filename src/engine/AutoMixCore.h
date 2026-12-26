#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>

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
