# Changelog

Notable changes to CHOOM MIX DECK are recorded here. This file captures release history and significant changes made after a published release; it is not a substitute for the current [known limitations and verification status](docs/KNOWN_LIMITATIONS.md).

## v0.1.1 — 2026-12-16

Windows x64 preview release. This release collects the post-v0.1.0 reliability, long-track audio, waveform and resource-management work described below.

### Library recovery and save integrity

- Malformed `library.xml` is copied to a timestamped backup before recovery. If that backup cannot be created, saving is blocked so the damaged original is not overwritten.
- XML is written to a temporary sibling file, flushed and checked for stream errors, then replaced using JUCE's platform file-replacement operation.
- If writing or replacement fails, the existing library remains in place and the dirty state is retained so a later save can retry.
- Regression tests cover corrupt XML backup and failed-replacement preservation/retry.

### Recording integrity

- An audio-device restart at a different sample rate stops the active recording rather than continuing to write into a WAV with the wrong rate.
- Elapsed duration remains based on the recording's original sample rate.
- Failed writer-buffer submissions are counted and excluded from the accepted-frame duration.
- The audio thread rechecks recording state after writer-lock contention so normal shutdown is not reported as a dropout.
- Regression tests cover sample-rate changes and a deliberately constrained writer queue.

### Jog-wheel concurrency

- Jog touch state is protected against concurrent mouse, MIDI and automatic-scratch input. These are tracked as independent touch owners, so one source releasing cannot cancel another source's touch.
- Per-deck MIDI jog timing state is synchronised between MIDI callbacks and the UI timer. Automatic touch expiry is refreshed by scratch movement, not unrelated pitch-bend input.
- Regression coverage exercises concurrent touch/scratch activity and independent touch-source ownership. Physical MIDI controller timing and latency still require hardware validation.

### Application settings persistence

- Application state is written through a temporary sibling XML file and replaces the previous state only after a successful write/flush.
- An atomic state revision tracks changes that occur during a save; a successful save only acknowledges the revision it captured, leaving later changes dirty for retry.
- Failed saves remain dirty and are retried by the timer. Shutdown ordering removes the audio callback and saves state before closing the device manager.
- Regression coverage verifies successful XML round-trip and preservation of an existing file when replacement fails.

### Reverb wet/dry mix

- Reverb now renders a wet-only signal and crossfades it against the dry input, matching the wet/dry semantics used by the other effects instead of adding the wet signal on top of the dry signal.
- The mix ramp is applied per sample, preserving smooth automation within an audio block.
- Regression coverage checks dry-only, wet-only, midpoint crossfade and reverb-tail reset behaviour.

### MIDI sequencer boundary

- Added an intentionally inert `MidiSequencer` scaffold. Starting it returns `NotImplemented`; it remains stopped and is not connected to the UI or action registry.
- The scaffold documents implementation constraints for audio-thread safety, deterministic note-off/panic handling, transport timing, MIDI output ownership and pattern validation/persistence.
- This is architectural groundwork only; a functioning MIDI sequencer is not implemented.

### Verification

- The pre-release `main` verification run [#231](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49703322050) passed both Windows and Linux jobs. The release-versioned candidate must also pass the tag-triggered verification workflow before publication.
- [CI run #92](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49278523658) passed for the earlier v0.1.0 post-release baseline: Windows JUCE application build, 126 self-tests (126 passed, 0 failed), real-window/component-tree UI smoke, standalone policy/scanner and FFmpeg fixture checks, staged-package launch/relocation/checksum validation, and Linux standalone plain/ThreadSanitizer/ASan+UBSan plus FFmpeg fixture checks.
- The Linux job is a standalone decoder/policy and fixture test path; it does not build or run the JUCE desktop application.
- The changes in this section are included in the v0.1.1 source candidate. The v0.1.1 tag-triggered build and public release asset must be verified separately; the Windows ZIP is an unsigned preview package, not a signed installer.

## v0.1.0 — 2026-12-13

First published Windows x64 preview release.

- Release tag: [`v0.1.0`](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.0).
- Tagged source commit: [`7bd1631`](https://github.com/hstarbuck/Choom-mix-deck/commit/7bd163102b69fc384f5348db9206fbf10db771b4).
- Tag-triggered Windows build/package and Linux standalone test run: [CI run #23](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49076086377) — passed.
- Published asset: `CHOOM-MIX-DECK-Windows-x64-v0.1.0.zip`.
- SHA-256: `4234f3e74eea35047796771ced5358b125fd7e9328033ac92fcec25b8a977c24`.
- The Windows ZIP includes the application, its runtime dependencies and a separate FFmpeg 9.1 executable. The bundled FFmpeg build uses `--enable-gpl` and `--enable-version3` and is distributed under GPLv3 terms; notices are included in the package.

The release is an early-development preview, not a claim of exhaustive hardware compatibility or production maturity.
