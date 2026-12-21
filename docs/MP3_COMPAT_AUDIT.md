# MP3 Compatibility / Reliability Audit

Branch: audit/mp3-compat

This branch contains targeted fixes from the source audit. It is deliberately not merged into main.

## Implemented

### 1. Loop exit on external jumps
- A declicked, user-directed jump outside the active loop now disables the loop immediately.
- Internal no-declick operations used by loop editing and nudging retain their existing semantics.
- Added self-test coverage for an external seek and a hot-cue jump outside the loop.
- Existing in-range loop wrapping, halve/double and reloop behaviour remain covered by the loop test.

### 2. Half/double-time SYNC
- Added octave folding for tempo ratios. Ratios are shifted by powers of two into the supported 0.5–1.5 range.
- The candidate requiring the least logarithmic pitch movement is selected, then the existing pitch-range selection is applied.
- Invalid ratios are rejected.
- Added regression checks for 2:1, 1:2, ordinary tempo matching and invalid input.

### 3. FFmpeg fallback cancellation
- Waiting for the global FFmpeg fallback slot is now cancellable, polling at 10 ms rather than blocking behind another decode.
- The FFmpeg executable version probe now checks cancellation while waiting, rather than making one non-cancellable 10-second wait.
- The decode process itself retains bounded polling, diagnostic draining, cancellation kill/wait and the existing decode timeout.
- The fallback remains serialised because it uses a shared executable verification cache and a temporary-file workflow.

### 4. Background-job shutdown
- Deck controllers expose an explicit cancellation step that invalidates their workers and advances the load generation.
- Library-panel imports/analysis can be cancelled before destruction.
- MainComponent now stops audio and timers, invalidates producers, drains the shared ThreadPool while controllers, panel, Library and AudioFormatManager are still alive, and only then destroys those owners.
- Deck worker code checks cancellation before touching controller state after decode and analysis.
- This also covers waveform/analysis/decode work scheduled on the shared pool; there is no separate waveform pool in this branch.

### 5. Folder/library import
- Folder enumeration and metadata/duration reads now run on the shared background pool.
- Prepared metadata is committed to the Library on the message thread in batches of 48, with visible scan/import progress.
- New prepared-import path avoids repeating reader/tag work during the UI commit.
- Added a path index for efficient lookup; it is maintained by add/update, prepared import, removal and XML load.
- Added a self-test for insert, update, cue preservation, XML reload and index removal.

## Housekeeping
- Removed the unused juce::ChildProcess dummy from deck loading.

## Deliberate boundaries / remaining verification
- The current branch did not contain the cold-page initialMiss test described in the audit notes, so no speculative test-only pause hook was added.
- Existing FFmpeg output handling remains a bounded polling/drain loop; this change does not introduce a separate pipe-reader thread.
- The source changes require CI and Windows runtime verification before promotion. A green CI run does not prove audio output on a user's device or validate every real-world MP3.
- No version bump, release, or merge to main is part of this audit branch.
