# Changelog

Notable changes to CHOOM MIX DECK are recorded here. This file captures release history and significant changes made after a published release; it is not a substitute for the current [known limitations and verification status](docs/KNOWN_LIMITATIONS.md).

## Unreleased — changes on `main` after v0.1.0

The following library-save and recording-integrity changes were implemented after the v0.1.0 release.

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

### Verification

- Implementation and regression tests: commit [`c1c14ed`](https://github.com/hstarbuck/Choom-mix-deck/commit/c1c14ed4580a604d1ba43e1ae50f29ebfddb465b).
- Windows application build, self-test (115 passed, 0 failed), UI smoke test, package checks and Linux standalone suite: [CI run #45](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49175108497) — passed.
- Documentation follow-up: commit [`eaa14f0`](https://github.com/hstarbuck/Choom-mix-deck/commit/eaa14f01e35a58ddbdc282ddd90ef0f51aad9729); [CI run #46](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49175716250) — passed.

These changes are on `main`; they are **not included in the published v0.1.0 ZIP**. No later version or release has been published for them.

## v0.1.0 — 2026-12-13

First published Windows x64 preview release.

- Release tag: [`v0.1.0`](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.0).
- Tagged source commit: [`7bd1631`](https://github.com/hstarbuck/Choom-mix-deck/commit/7bd163102b69fc384f5348db9206fbf10db771b4).
- Tag-triggered Windows build/package and Linux standalone test run: [CI run #23](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49076086377) — passed.
- Published asset: `CHOOM-MIX-DECK-Windows-x64-v0.1.0.zip`.
- SHA-256: `4234f3e74eea35047796771ced5358b125fd7e9328033ac92fcec25b8a977c24`.
- The Windows ZIP includes the application, its runtime dependencies and a separate FFmpeg 9.1 executable. The bundled FFmpeg build uses `--enable-gpl` and `--enable-version3` and is distributed under GPLv3 terms; notices are included in the package.

The release is an early-development preview, not a claim of exhaustive hardware compatibility or production maturity.
