# Known limitations and verification status

This is the repository's single canonical record of what has and has not been verified. The README links here for a concise overview; release history and post-release implementation details belong in [CHANGELOG.md](../CHANGELOG.md).

## Verified

| Area | Evidence and boundary |
|---|---|
| **Current Windows application** | Built by Windows CI using Visual Studio 2022/MSVC and JUCE 8.0.9. CI runs the application self-test, a real-window UI smoke test, staged-package launch checks and relocation checks. The maintainer has also launched and manually exercised this current Windows build on Windows 11, including loading both original long-form MP3 test tracks, playing one through to the end, scratching, effects, brake/release behaviour and WAV recording. This does not certify every Windows configuration or audio device. |
| **MP3 compatibility** | Windows CI runs generated-MP3 fixture tests and verifies the bundled genuine FFmpeg executable, its runtime dependencies and relocated fallback decode. The maintainer manually confirmed that the two original problem MP3s load in the current app and that one plays through to the end. These tests do not guarantee recovery of every damaged or unusual MP3. |
| **Linux** | CI runs standalone decoder/policy tests in plain, ThreadSanitizer, and AddressSanitizer/UndefinedBehaviorSanitizer configurations, plus generated-MP3 fixture tests. **CI does not build or launch the JUCE desktop application on Linux.** No Linux GUI, audio-device or desktop playback claim is made. |
| **Application self-test** | Runs without an audio device. The Windows CI job requires a zero exit code and a report without `[FAIL]` entries. |
| **Library recovery and saving** | Verified on commit [`c1c14ed`](https://github.com/hstarbuck/Choom-mix-deck/commit/c1c14ed4580a604d1ba43e1ae50f29ebfddb465b) in [Windows/Linux CI run #45](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49175108497). Malformed `library.xml` is preserved in a timestamped backup; if that backup cannot be made, saving is blocked. Saves write to a temporary sibling, flush and check the stream status, then replace the destination. A failed replacement leaves the original file intact and the library dirty for retry. Regression tests cover corrupt XML backup and failed-replacement preservation/retry. |
| **Recording integrity safeguards** | Verified on commit [`c1c14ed`](https://github.com/hstarbuck/Choom-mix-deck/commit/c1c14ed4580a604d1ba43e1ae50f29ebfddb465b) in [CI run #45](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49175108497). A device sample-rate change stops the recording; elapsed time uses the WAV's original sample rate. Failed writer-buffer submissions are counted and excluded from recorded duration, while stop-time lock contention is not treated as a dropout. Regression tests cover rate changes and a deliberately constrained writer queue. |

## Not yet verified / limited hardware coverage

| Item | Status |
|---|---|
| **Real audio hardware** | Windows CI performs UI and packaged-app smoke tests, not physical audio playback. Device-specific WASAPI/DirectSound behaviour, real callback timing, latency and dropout performance need broader testing. |
| **ASIO** | Not built or tested. `-DCHOOM_ENABLE_ASIO=ON` requires the separate Steinberg ASIO SDK and a compatible driver. Do not assume ASIO works. |
| **MIDI hardware** | Mapping logic (note/CC/relative jog/learn/profile save-load) is tested with synthetic MIDI messages; individual controller encodings and device behaviour need testing. |
| **Physical keyboard interaction** | Shortcut dispatch is unit-tested. Linux Xvfb testing did not exercise physical key events end-to-end. |
| **Installer** | The Inno Setup script exists, but a signed or verified installer has not been published. The current CI distribution is a ZIP package. |

## Not implemented
- **Key-lock / master tempo:** tempo and pitch are coupled; there is no time-stretching.
- **Streaming playback:** tracks are decoded fully into RAM as 32-bit float stereo; very large decoded tracks can be refused by the memory limit.
- **Continuous phase-lock sync:** SYNC performs tempo matching and one-shot beat alignment.
- Slip mode, sampler, stems, video, streaming services, cloud sync and track-gain auto-normalisation.
- Quantise affects cue/loop placement (and auto-loop snapping); it does not delay hot-cue triggering to the next beat.
- Artwork is read from MP3 ID3v2 only (FLAC/OGG artwork is not parsed). MP3 tags other than ID3v2.3/2.4 are not read.

## Partial / heuristic
- **BPM / beat-grid / downbeat / key analysis** has been validated on synthetic signals, not a representative corpus of real music. Expect misses with swing, tempo drift, sparse kicks, live-played material and variable tempo; half/double-time ambiguity remains. Always check the grid.
- **Scratch quality at extreme speeds:** playback uses 4-point cubic interpolation without a dedicated anti-alias filter, so very fast scratches can alias. Click-free jumps use a short cross-fade.
- The limiter adds approximately 1.5 ms of latency to the master output (recording included).
- The library has no folder watching; imports are explicit.
- Separate cue/master buses need a device with at least four outputs; otherwise use split headphone mode (left = cue, right = master).
- Settings changes made while the settings window is open are applied immediately; there is no cancel operation.

## Historical note

A previous executable was cross-compiled on Linux with MinGW against JUCE 7.0.12 and was not run in its original build environment. That binary is obsolete and is not the current application. Do not use its old verification status to describe the current MSVC/JUCE 8 Windows build.
