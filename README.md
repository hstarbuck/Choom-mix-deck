# CHOOM MIX DECK

A native, dual-deck DJ application built with **C++17, JUCE 8.0.9 and CMake**. CHOOM MIX DECK is a real desktop application—not a browser mock-up or Electron wrapper—with a native audio engine, hands-on platter control, mixer, effects, track library, recording and MIDI mapping.

![CHOOM MIX DECK application screenshot showing the dual-deck interface](screenshot.gif)

## Versioning

The canonical project version is stored in [`VERSION`](VERSION) and currently reads `0.1.0`. CMake uses that value for the native application's version metadata, and Windows CI embeds it in package names/build information and rejects a `v*` release tag that does not exactly match it. The project is in the `0.y.z` development phase; `1.0.0` will mark the first stable public compatibility commitment. See [Semantic Versioning](https://semver.org/) for the versioning rules. Released version contents are immutable: fixes and improvements receive new version numbers rather than replacing an existing release.

## Current status

**Status: v0.1.0 published; Windows application CI passing; Linux standalone test suite passing.**

The first packaged Windows preview, **[CHOOM MIX DECK v0.1.0](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.0)**, is published on GitHub Releases.

The current `main` branch has a successful Windows application build/test/package run and a separate successful Linux standalone test run. The Linux job does **not** build or launch the JUCE desktop application. The Windows CI pipeline includes:

- **Windows x64:** MSVC / Visual Studio 2022 build, application self-test, real-window UI smoke test, MP3 compatibility tests, packaged-app launch, dependency checks and relocation test.
- **Linux:** standalone decoder/policy tests and generated-MP3 fixture tests, including AddressSanitizer/UndefinedBehaviorSanitizer and ThreadSanitizer coverage. This is not a Linux application build or GUI/audio-device test.
- **Package:** a Windows ZIP containing the application and its runtime files, including the FFmpeg executable used for MP3 compatibility fallback. It is not a signed installer.

[View the CI workflow and its latest runs](https://github.com/hstarbuck/Choom-mix-deck/actions/workflows/mp3-compat-ci.yml) · [Browse the source](https://github.com/hstarbuck/Choom-mix-deck/tree/main)

### A note on the Git history

This is my first project where I've had to keep a full application moving in Git, so I'm still getting my head around the workflow. The simple version I'm working with is: a **commit** is a saved checkpoint, **`main`** is where the latest working code lives, and a **release tag** such as `v0.1.0` marks a fixed snapshot that people can download. That means `main` can contain fixes that aren't in the latest published release. I'm learning as I go, and trying to keep that distinction clear.

### Hands-on testing

The current Windows build has also been run manually by the project maintainer. Testing has included loading both original long-form MP3 files that exposed the compatibility problem, playing one through to the end, and exercising playback, scratching, effects, brake/release behaviour and WAV recording.

That is meaningful end-to-end evidence, but it is not a claim that every audio interface, MIDI controller, Windows configuration or track in every format has been tested.

## Post-v0.1.0 fixes on `main`

The library-save and recording-integrity fixes below are on `main`, after the published v0.1.0 release. The code and regression tests were built and checked together on commit [`c1c14ed`](https://github.com/hstarbuck/Choom-mix-deck/commit/c1c14ed4580a604d1ba43e1ae50f29ebfddb465b). [CI run #45](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49175108497) completed successfully: the Windows application build and package checks passed, the headless self-test reported **115 passed, 0 failed**, and the Windows UI smoke test and Linux standalone suite passed.

- **Library recovery:** malformed `library.xml` is copied to a timestamped backup before recovery. If that backup cannot be created, saving is blocked so the damaged original is not overwritten.
- **Safer library saves:** XML is written to a temporary sibling file, flushed and checked for stream errors, then replaced using JUCE's platform file-replacement operation. If writing or replacement fails, the existing library remains in place and the dirty state is retained so a later save can retry.
- **Recording sample-rate changes:** an audio-device restart at a different sample rate stops the active recording rather than continuing to write into a WAV with the wrong rate. Elapsed duration remains based on the recording's original sample rate.
- **Recording dropouts:** failed writer-buffer submissions are counted and excluded from the accepted-frame duration. The audio thread rechecks recording state after writer-lock contention so normal shutdown is not reported as a dropout. Regression tests force a constrained writer queue and verify the dropout accounting.

These are **`main`-branch improvements, not contents of the published v0.1.0 ZIP**. No version bump or new release was made for this work; v0.1.0 remains unchanged.

## Features

| Area | Capabilities |
|---|---|
| Decks | Two independent decks; play/pause, cue set/return/preview, pitch control, pitch bend, reverse, brake, hot cues and memory cues |
| Platter | Touch-to-stop, position-following scratch, reverse movement, pitch bend, fine nudge and adjustable response/inertia |
| Loops | Beat-based and manual loops, halve/double, reloop and quantised placement |
| Mixer | Trim, three-band isolator EQ with kill, bipolar DJ filter, channel faders, crossfader modes/routing, PFL cue and master limiter |
| Effects | HPF, LPF, echo, delay, reverb, flanger, phaser, chorus, beat repeat and noise; two effect units with routing and beat-synced timing |
| Analysis | BPM, beat grid, downbeat and musical-key estimates |
| Waveforms | Scrolling multicolour waveform, overview, beat/bar grid, cue/loop markers, zoom and drag-to-scratch |
| Library | File/folder import, search, sorting, crates/playlists, recent tracks, artwork, analysis cache and per-track cue persistence |
| Recording | 24-bit WAV recording using a non-blocking writer |
| MIDI | Device discovery, learn mode, button/knob/relative-jog mappings and profiles |
| Keyboard | Shortcuts, shortcut rebinding and an in-app shortcut reference |

## Audio formats and MP3 compatibility

The application uses JUCE's audio readers for supported formats, including **WAV, AIFF, FLAC, OGG and MP3**. MP3 loading has an additional compatibility path:

1. The application first attempts its normal JUCE decode path.
2. If that path cannot decode the MP3 successfully, it can invoke **FFmpeg as a separate process** to decode the source to a temporary WAV.
3. The temporary file is passed back through the normal track-loading path and cleaned up afterwards.

The Windows release package places a genuine `ffmpeg.exe` beside the application so the fallback is available without relying on a system-wide FFmpeg installation. If you are running a self-built copy and need the fallback, install FFmpeg or place a compatible FFmpeg executable beside CHOOM MIX DECK.

A deck marked `[FFMPEG]` used the compatibility fallback. Check the reported duration and listen through the track when validating a recovered file: successful fallback playback is not proof that every frame in the original source was intact. If fallback decoding fails, the application writes diagnostic information under the user's application-data directory in `CHOOM MIX DECK/Logs`.

## Download the Windows build

1. Open the **[CHOOM MIX DECK Releases page](https://github.com/hstarbuck/Choom-mix-deck/releases)**.
2. Select the release and download its **Windows x64 ZIP** asset.
3. (Recommended) Verify the download's SHA-256 digest against the digest shown for that exact asset on the GitHub release page. In PowerShell, run:

   ```powershell
   Get-FileHash .\CHOOM-MIX-DECK-Windows-x64-v0.1.0.zip -Algorithm SHA256
   ```

4. Extract the complete folder.
5. Run `CHOOM MIX DECK.exe`.

Keep the executable and its accompanying files together—particularly `ffmpeg.exe` and the bundled third-party notices. The current distribution is a ZIP package, not a signed installer.

## Build from source

### Requirements

- Windows 10/11 x64
- Visual Studio 2022 with **Desktop development with C++** (MSVC v143)
- CMake 3.22 or later
- Git
- JUCE 8.0.9 (fetched automatically by CMake, or supplied locally)

### Windows build

From a Visual Studio Developer PowerShell or a terminal with the MSVC toolchain available:

```powershell
git clone https://github.com/hstarbuck/Choom-mix-deck.git
cd Choom-mix-deck

cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel

& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe"
```

Check the version embedded in the executable:

```powershell
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --version
```

Run the application self-test with:

```powershell
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --selftest
```

The self-test does not require an audio device. See [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md) for additional build options and platform notes.

### Linux test coverage

Linux CI currently compiles and runs the standalone decoder/policy and MP3 fixture tests under plain, ThreadSanitizer, and AddressSanitizer/UndefinedBehaviorSanitizer builds. It does **not** compile or launch the JUCE desktop application on Linux. See [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md) for the exact scope.

## First steps in the app

- Load a track by dragging it from the library to a deck, using LOAD A/B, or dropping a file onto a deck.
- Press **PLAY** to start playback. Press and hold **CUE** to preview from the cue point.
- Touch the platter to stop the audio at the contact point; drag around it to scratch. The outer ring controls pitch bend.
- Use the hot-cue pads to set and trigger cue points. Shift/right-click clears a pad; double-click renames it.
- Use the BPM readout to tap tempo. GRID sets the beat-one position; the nudge controls adjust the beat grid.
- Open **KEYS** for the shortcut list. Settings contains audio, jog, mixer, MIDI and shortcut configuration.

## Accessibility

The application includes configurable keyboard shortcuts and an in-app shortcut reference. Comprehensive accessibility support has **not yet been formally assessed**. Screen-reader compatibility, high-contrast presentation, UI scaling and complete keyboard-only operation have not been verified; please do not assume these are supported.

## Important limitations

- **No key-lock/time-stretching:** pitch and tempo are coupled, as on a traditional turntable.
- **Tracks are decoded into memory:** this is not streaming playback; very large decoded tracks can be refused by the memory limit.
- **SYNC is one-shot:** it matches tempo and aligns the beat position; it is not continuous phase locking.
- **Analysis is heuristic:** BPM, beat-grid, downbeat and key estimates have been validated on synthetic material. Always check analysis against the actual track, especially for live, variable-tempo or rhythmically unusual music.
- **Extreme scratch speeds can alias:** the current interpolation does not include a dedicated anti-alias filter.
- **Hardware coverage is not exhaustive:** audio-device behaviour, latency/dropouts and individual MIDI controller mappings still need broader testing. ASIO requires the separate Steinberg SDK and is not enabled by default.
- Slip mode, sampler, stems, streaming services and cloud sync are not implemented.

## Repository map

- `src/` — application and audio-engine source
- `tests/` — application self-tests and UI tests
- `tools/` — build and test support
- `docs/ARCHITECTURE.md` — application architecture
- `docs/BUILD_WINDOWS.md` — Windows build instructions and CI platform scope
- `docs/KNOWN_LIMITATIONS.md` — canonical verification status and known limitations
- `docs/TEST_CHECKLIST.md` — manual test checklist
- `docs/MP3_COMPATIBILITY_REMEDIATION.md` — MP3 recovery policy, decode-memory work and test status
- `docs/MP3_INTEGRATION_RISK_REVIEW.md` — integration risks and remaining verification boundaries
- `docs/MP3_SOURCE_AUDIT.md` — source audit of the experimental fallback prototype; historical findings, not a description of the current release implementation
- `.github/workflows/` — automated Windows and Linux verification

## Dependencies and licensing

**CHOOM MIX DECK project code is licensed under the [MIT License](LICENSE).** This project licence applies to the project's own code; third-party components retain their separate licences and notices.

The application uses **JUCE 8.0.9**. Review the [JUCE licence](https://juce.com/legal/juce-licence/) before redistributing builds, particularly for closed-source distribution.

The Windows v0.1.0 release bundles FFmpeg 9.1 as a separate executable. The tested build configuration includes `--enable-gpl` and `--enable-version3`, so this bundled FFmpeg build is distributed under GPLv3 terms. Its third-party licence and notice files are included under `licenses/ffmpeg/` and summarised in `THIRD_PARTY_NOTICES.txt` inside the ZIP. Review those materials and the applicable GPL obligations before redistributing the package. This does not change the MIT licence for CHOOM MIX DECK's own project code.
