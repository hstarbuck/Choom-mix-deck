#pragma once

namespace choom
{
/**
 * Reserved boundary for the forthcoming MIDI sequencer.
 *
 * This is intentionally an inert placeholder, not a partial implementation:
 * start() cannot schedule or emit MIDI and reports NotImplemented.
 *
 * Before implementation, establish and test these invariants:
 * - sequence editing and persistence have explicit ownership and validation;
 * - transport timing uses a monotonic clock and has a defined tempo/clock source;
 * - note-ons have tracked ownership and are always paired with note-offs on
 *   stop, panic, pattern replacement, and device disconnect;
 * - scheduling never blocks, allocates, or takes a lock on the audio callback;
 * - MIDI output is isolated from the existing input mapper and action registry;
 * - start/stop, seek, tempo changes, and device loss have deterministic semantics.
 *
 * Do not wire this placeholder into the UI or claim sequencing is available.
 */
class MidiSequencer final
{
public:
    enum class StartResult { NotImplemented };

    [[nodiscard]] constexpr StartResult start() noexcept
    {
        return StartResult::NotImplemented;
    }

    constexpr void stop() noexcept {}
    [[nodiscard]] constexpr bool isRunning() const noexcept { return false; }
};
}
