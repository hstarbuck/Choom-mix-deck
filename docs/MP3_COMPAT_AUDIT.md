# MP3 Compatibility / Reliability Audit

Status: **merged to main**.
Pull request: [#5 — MP3 compatibility and reliability audit hardening](https://github.com/hstarbuck/Choom-mix-deck/pull/5).
Merge commit: [dcbbbf8b564724ed9779a11011bf414b96d79f4a](https://github.com/hstarbuck/Choom-mix-deck/commit/dcbbbf8b564724ed9779a11011bf414b96d79f4a).
Implementation branch: audit/mp3-compat.
Pre-merge verification: [CI run #285](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50916466493) — Windows and Linux jobs passed.

This document records the changes that were merged. It is not a release note for a newly published binary: the repository version is 0.1.2, and the latest published Windows release remains v0.1.1.

## Implemented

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
- Folder scanning and metadata preparation remain off the UI thread.
- The message-thread commit runs in batches of 48 tracks, reports progress, and saves once after the final batch rather than doing one large UI commit.

### Deterministic real-time test
- The cold-page test previously depended on winning a race against the page worker.
- A narrow test seam pauses the process-wide page workers while the test requests a known-cold page and measures allocation/free activity.
- An RAII guard restores the allocation tracker and resumes page workers after the probe.

### Housekeeping
- Removed the unused ChildProcess placeholder from DeckController::loadFile.

## Verification

- Pre-merge CI run [#285](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50916466493), on implementation head 469033958c54cb72b244d896793ce275604ac0ce: Windows and Linux jobs passed.
- Linux logs: standalone policy/scanner 67/0; ThreadSanitizer 67/0; AddressSanitizer/UndefinedBehaviorSanitizer 67/0; FFmpeg fixtures 11/11.
- The merge to main was completed by PR #5 at dcbbbf8b564724ed9779a11011bf414b96d79f4a. The push-triggered post-merge main run [#286](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50925190460) passed both Windows and Linux jobs on merge commit dcbbbf8b564724ed9779a11011bf414b96d79f4a. Windows application self-test: 164 passed, 0 failed; policy/scanner: 67 checks, 0 failed; MP3 fixtures: 11, 0 failed. Linux policy/scanner: 67 checks, 0 failed in plain, TSan and ASan/UBSan builds; MP3 fixtures: 11, 0 failed. The generated Windows v0.1.2 ZIP SHA-256 was 12D5645B4244A58244F1C1B5535239F5B53FCA9A62504CDC1AF165338D9B0F33. This is a CI artifact, not a published GitHub Release.
- CI does not prove physical audio output, exhaustive hardware compatibility, or that every real-world MP3 is intact.

## Scope and boundaries

- No DSP changes were made.
- The audit did not publish a new release or change the project version.
- The changes improve cancellation, shutdown ordering, import responsiveness and test determinism; they do not establish universal audio-device or codec compatibility.
- Windows runtime checks on physical devices, repeated shutdown, real-world MP3s and large folder imports remain useful manual acceptance work.
