# CHOOM MIX DECK

CHOOM is a native dual-deck DJ application built with **C++17, JUCE 8.0.9 and CMake**. It is a desktop application with a real-time audio engine, hands-on platters, a performance mixer, effects, a track library, recording, MIDI mapping, AutoMix and an experimental Living Field view.

![CHOOM MIX DECK application screenshot showing the dual-deck interface](screenshot.gif)

## Latest release

**v0.1.8 is the latest published regular Windows x64 release (29 December 2026).** It adds persistent workspace geometry, a level-continuous AutoMix crossfader handoff and track drag-and-drop across the Library, Living Field, AutoMix and decks.

- [Download CHOOM MIX DECK v0.1.8 for Windows x64](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.8/CHOOM-MIX-DECK-Windows-x64-v0.1.8.zip)
- [View the v0.1.8 release and checksum asset](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.8)
- ZIP size: **45,752,058 bytes**
- SHA-256: **ca4c2bb1762b8bbbbd4a9212d89f3c43ab3c7e53f211c10f91da940882447cca**
- Checksum sidecar: [CHOOM-MIX-DECK-Windows-x64-v0.1.8.zip.sha256](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.8/CHOOM-MIX-DECK-Windows-x64-v0.1.8.zip.sha256)
- Release CI: [run #52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598) — Windows and Linux checks passed; release published successfully.
- Release source: [main commit c03421f](https://github.com/hstarbuck/Choom-mix-deck/commit/c03421f65c97db11197e5fb74b56d301e71e38f5).

The ZIP is the supported Windows distribution. It is not a signed installer.

### Install and launch

1. Download the Windows x64 ZIP from the release page.
2. Extract the entire ZIP to a folder you control.
3. Run **CHOOM MIX DECK.exe** from that extracted folder.
4. Keep the executable and all accompanying files together. The bundled FFmpeg executable and third-party notices are required for the MP3 compatibility fallback and licence information.

Do not copy only the EXE out of the package.

## Features

| Area | Capabilities |
|---|---|
| Decks | Two independent decks; play/pause, cue set/return/preview, pitch control, pitch bend, reverse, brake, hot cues, memory cues and track drag/drop |
| Platter | Touch-to-stop, position-following scratch, reverse movement, pitch bend, fine nudge and adjustable response/inertia |
| Loops | Beat-based and manual loops, halve/double, reloop and quantised placement |
| Mixer | Trim, three-band isolator EQ with kill, bipolar DJ filter, channel faders, physical crossfader curves/routing, PFL cue and master limiter |
| Effects | Two effect units; HPF, LPF, echo, delay, reverb, flanger, phaser, chorus, beat repeat and noise |
| Analysis | BPM, beat-grid, downbeat and musical-key estimates |
| AutoMix | Crate-driven two-deck sequencing, separate OUT/IN transition lengths, HOLD, NEXT, TAKE OVER and STOP; drag-to-add/reorder queue; tracks retain their native BPM |
| Waveforms | Scrolling multicolour waveform, overview, beat/bar grid, cue/loop markers, zoom and drag-to-scratch |
| Library | File/folder import, search, sorting, crates/playlists, recent tracks, artwork, analysis cache, per-track cue persistence, multi-selection and drag sources |
| Recording | 24-bit WAV recording using a non-blocking writer |
| MIDI | Device discovery, learn mode, button/knob/relative-jog mappings and profiles |
| Keyboard | Configurable shortcuts and an in-app shortcut reference |
| Workspace | Independently movable, resizable and collapsible panels; multi-panel selection/group movement; panel geometry persists across restarts and Field/main switching |
| Audio output | Stereo, 5.1 and 7.1 speaker-fill layouts; separate headphone output pair where the device exposes spare channels |

## What's new in v0.1.8

**Workspace remembers where you left it.** All ten movable panels now persist their position, collapsed state and expanded height. Switching between the main CHOOM workspace and Living Field no longer rebuilds the default layout, and the layout is restored on the next launch.

**AutoMix hands back control without moving the crossfader.** Each deck's routed gain becomes its unity reference at handoff, preserving programme level at the current slider position. The crossfader remains live for manual fades; changing assignment, curve, slope or reverse restores normal manual routing.

**Tracks move between the Library, Living Field, AutoMix and decks.**
- Drag a single track or multi-selection from the Library table into AutoMix; all selected tracks are added in order.
- Drag a Living Field tile into AutoMix or a deck.
- Drag AutoMix queue rows to reorder the queue, or drag a queue track to a deck.
- Drag a loaded deck's title strip into AutoMix or onto the other deck.
- Drop external audio files onto the Library to import them or onto a deck to load them. A deck loads the first track from a multi-track drag payload.

The full release record and engineering verification are in [CHANGELOG.md](CHANGELOG.md), [docs/AUDIT_STATUS.md](docs/AUDIT_STATUS.md) and [docs/TEST_CHECKLIST.md](docs/TEST_CHECKLIST.md).

## First steps

- Import files or folders into the Library. Select a track and use **LOAD A** or **LOAD B**, or drag a Library row onto a deck. Multi-selection dragged to a deck loads the first selected track; dragged to AutoMix it adds every selected track in order.
- Press **PLAY** to start playback. Press and hold **CUE** to preview from the cue point.
- Touch a platter to stop audio at the contact point; drag around it to scratch. The outer ring controls pitch bend.
- Use hot-cue pads to set and trigger cue points. Shift/right-click clears a pad; double-click renames it.
- Use the BPM readout to tap tempo. GRID sets beat one; nudge controls adjust the beat grid.
- Open **KEYS** for the shortcut reference. Settings contains audio, jog, mixer, MIDI and shortcut configuration.

## AutoMix

AutoMix uses the two existing deck engines; it is not a third player. Create a crate in the Library and choose it in the AutoMix tile. The crate order supplies the sequence. Set OUT and IN bar lengths independently, then start AutoMix. The next track is loaded to the available non-playing deck and the transition begins at the outgoing OUT window; NEXT can request it sooner.

HOLD freezes the automation clock while decks continue playing. Drag Library/Field tracks into the queue to add them, drag queue rows to reorder, and drag a queue row to a deck to load it. Drag a loaded deck's title strip into AutoMix to add its current track. TAKE OVER and STOP return control to the manual mixer without moving the physical crossfader; the current routed gain is normalised at that position so programme level remains continuous. AutoMix follows analysed beat grids and selected bar counts; it does not perform continuous beatmatching, time-stretching, semantic phrase recognition or harmonic compatibility analysis.

## Surround audio

Open **Settings → Audio**, enable the required device outputs, then select **5.1 speaker fill** or **7.1 speaker fill** under Master speaker layout. CHOOM uses outputs in this order: front left/right, centre, LFE, back left/right, side left/right. 5.1 uses the first six; 7.1 uses all eight. A separate headphone pair can use spare outputs beyond the speaker layout.

This is stereo-to-speaker-fill, not discrete 5.1/7.1 source playback. Maintainer testing confirmed surround playback on a Sound Blaster X3 with Logitech 5.1 speakers. A separate physical 7.1 hardware test has not been recorded. See [docs/SURROUND_AUDIO.md](docs/SURROUND_AUDIO.md).

## Build from source

### Requirements

- Windows 10/11 x64
- Visual Studio 2022 with **Desktop development with C++** (MSVC v143)
- CMake 3.22 or later and Git
- JUCE 8.0.9 (fetched automatically by CMake, or supplied locally)

### Windows build

From a Visual Studio Developer PowerShell or a terminal with the MSVC toolchain available:

~~~powershell
git clone https://github.com/hstarbuck/Choom-mix-deck.git
cd Choom-mix-deck
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe"
~~~

Check the embedded version and run the headless application self-test:

~~~powershell
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --version
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --selftest
~~~

See [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md) for build details and the exact platform scope of CI.

### CI scope

Windows CI builds the JUCE desktop application with MSVC, runs the application self-test and UI smoke test, standalone policy/scanner and generated-MP3 fixture tests, then validates staged-package launch, relocation and ZIP integrity. Linux CI runs standalone decoder/policy tests in plain, ThreadSanitizer and AddressSanitizer/UndefinedBehaviorSanitizer configurations plus generated-MP3 fixtures. **Linux CI does not build or launch the JUCE desktop application.** A UI smoke test is not a physical audio-device or full interactive hardware test.

## Important limitations

- **No key-lock/time-stretching:** pitch and tempo are coupled.
- **SYNC is one-shot:** it matches tempo and aligns beat position; it is not continuous phase locking.
- **Analysis is heuristic:** check BPM, beat-grid, downbeat and key estimates against the actual track, especially for live, variable-tempo or rhythmically unusual material.
- **Long tracks use bounded paging:** this avoids retaining whole-track decoded PCM for large files, but later pages are decoded on demand and can still fail. The decode admission budget is not a cap on total process memory.
- **Extreme scratch speeds can alias:** the current interpolation has no dedicated anti-alias filter.
- **Hardware coverage is not exhaustive:** device-specific latency/dropouts and individual MIDI controller mappings need broader testing. ASIO requires the separate Steinberg SDK and is not enabled by default.
- Slip mode, sampler, stems, streaming services and cloud sync are not implemented.
- Docking/split layouts, edge snapping, dedicated visibility controls, keyboard layout commands and monitor/DPI-aware restoration are not implemented. Panel geometry, collapsed state and expanded height do persist across restarts and main/Field switching.

See [docs/KNOWN_LIMITATIONS.md](docs/KNOWN_LIMITATIONS.md) for detailed boundaries and [docs/TEST_CHECKLIST.md](docs/TEST_CHECKLIST.md) for the test record.

## Repository map

- `src/` — application, analysis, library, MIDI and audio-engine source
- `tests/` — application self-tests and UI smoke tests
- `tools/` — build and test support
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — current application architecture
- [docs/AUDIO_SOURCE_ARCHITECTURE.md](docs/AUDIO_SOURCE_ARCHITECTURE.md) — paging, waveform and MP3 recovery
- [docs/AUDIT_STATUS.md](docs/AUDIT_STATUS.md) — current engineering/release status
- [docs/MAINTAINER_GUIDE.md](docs/MAINTAINER_GUIDE.md) — release operations, repository administration, evidence definitions and documentation ownership
- [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md) — Windows build and CI platform scope
- [docs/KNOWN_LIMITATIONS.md](docs/KNOWN_LIMITATIONS.md) — canonical capability and verification boundaries
- [docs/TEST_CHECKLIST.md](docs/TEST_CHECKLIST.md) — automated and manual acceptance checklist
- [docs/SURROUND_AUDIO.md](docs/SURROUND_AUDIO.md) — speaker layout and setup
- [docs/WORKSPACE_SYSTEM_DESIGN.md](docs/WORKSPACE_SYSTEM_DESIGN.md) — workspace design contract and implementation status
- [.github/workflows/](.github/workflows/) — automated Windows and Linux verification

## Licensing

CHOOM MIX DECK project code is licensed under the [MIT License](LICENSE). Third-party components retain their own licences and notices.

The application uses JUCE 8.0.9; review the [JUCE licence](https://juce.com/legal/juce-licence/) before redistribution. The published Windows v0.1.8 package bundles FFmpeg 9.1 as a separate executable. The tested FFmpeg configuration enables GPLv3 and version 3; the FFmpeg licence and third-party notice files are included in the ZIP under `licenses/ffmpeg/` and `THIRD_PARTY_NOTICES.txt`. Review those notices and applicable GPL obligations before redistributing the package. The FFmpeg licence does not change the MIT licence for CHOOM's own project code.
