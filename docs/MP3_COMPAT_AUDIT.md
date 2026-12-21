# MP3 Compatibility / Reliability Audit

Branch: audit/mp3-compat

Current mainline baseline: 2d2d05ce3e0776a939a4ba2f19effff9f0af51e6.

This audit branch is based on current mainline, with its earlier branch history preserved as a second parent.

## Implemented in this audit pass

### Loop exit semantics
- Mainline already exited a loop on external seeks and cue jumps. The audit tightens that condition to declicked/user-directed jumps only.
- Internal no-declick operations used by loop editing and nudging retain loop state.
- Existing self-tests cover external seek and hot-cue destinations outside the active loop.

### Tempo SYNC
- Half/double-time folding was already present on current mainline, including half/double and ordinary-ratio regression checks.
- It is retained unchanged; no duplicate implementation was introduced.

### FFmpeg fallback cancellation
- Waiting for the serialised FFmpeg fallback slot is now cancellable, polling every 10 ms instead of blocking in a critical-section lock.
- The FFmpeg executable version probe now checks cancellation during its bounded 10-second wait.
- The existing dedicated diagnostic pipe-reader thread, bounded diagnostics, process timeout, kill/wait path and WAV re-entry are preserved.

### Background-job shutdown
- DeckController exposes an idempotent cancellation step that invalidates async state under its callback mutex and cancels waveform work for the active track.
- LibraryPanel can invalidate import/analysis work before destruction.
- MainComponent detaches panel hosts, cancels producers, drains the shared decode/import pool while owners and AudioFormatManager remain alive, then destroys those owners and drains the waveform pool.

### Large library imports
- Mainline already scans folders and prepares metadata off the UI thread.
- The message-thread commit now runs in batches of 48 tracks, reports progress, and saves once after the final batch rather than doing one large UI commit.

### Deterministic real-time test
- The cold-page test previously depended on winning a race against the page worker.
- A narrow test seam pauses the process-wide page workers while the test requests a known-cold page and measures allocation/free activity.
- An RAII guard restores the allocation tracker and resumes page workers after the probe.

## Housekeeping
- Removed the unused ChildProcess placeholder from DeckController::loadFile.

## Verification boundaries
- No DSP changes, version bump, release, or merge to main are part of this audit branch.
- CI must pass on this current-main-based tree before promotion.
- Windows runtime checks are still required for playback, FFmpeg cancellation, large folder imports, and repeated shutdown.
- A green CI run does not prove physical audio output or compatibility with every real-world MP3.
