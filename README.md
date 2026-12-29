# CHOOM MIX DECK

A native, dual-deck DJ application built with **C++17, JUCE 8.0.9 and CMake**. CHOOM MIX DECK is a real desktop application—not a browser mock-up or Electron wrapper—with a native audio engine, hands-on platter control, mixer, effects, track library, recording and MIDI mapping.

![CHOOM MIX DECK application screenshot showing the dual-deck interface](screenshot.gif)

## Features

| Area | Capabilities |
|---|---|
| Decks | Two independent decks; play/pause, cue set/return/preview, pitch control, pitch bend, reverse, brake, hot cues and memory cues |
| Platter | Touch-to-stop, position-following scratch, reverse movement, pitch bend, fine nudge and adjustable response/inertia |
| Loops | Beat-based and manual loops, halve/double, reloop and quantised placement |
| Mixer | Trim, three-band isolator EQ with kill, bipolar DJ filter, channel faders, crossfader modes/routing, PFL cue and master limiter |
| Effects | HPF, LPF, echo, delay, reverb, flanger, phaser, chorus, beat repeat and noise; two effect units with routing and beat-synced timing |
| Analysis | BPM, beat grid, downbeat and musical-key estimates |
| AutoMix | Crate-driven two-deck sequencing with automated OUT / IN transitions, gain-preserving manual takeover and STOP with physical crossfader control preserved, headphone-monitor changes that leave automation running, and protection against replacing a playing deck; tracks retain their native BPM |
| Waveforms | Scrolling multicolour waveform, overview, beat/bar grid, cue/loop markers, zoom and drag-to-scratch |
| Library | File/folder import, search, sorting, crates/playlists, recent tracks, artwork, analysis cache, per-track cue persistence, multi-selection, Select All / Clear / Remove Selected |
| Recording | 24-bit WAV recording using a non-blocking writer |
| MIDI | Device discovery, learn mode, button/knob/relative-jog mappings and profiles |
| Keyboard | Shortcuts, shortcut rebinding and an in-app shortcut reference |
| Workspace | Independently movable, resizable and collapsible panels; optional multi-panel selection and group movement |
| Audio output | Stereo, 5.1 and 7.1 speaker-fill routing; separate headphone output pair where the device exposes spare channels |

## Download the Windows build

The latest published Windows x64 release is **v0.1.5** (29 December 2026). Download the [v0.1.5 Windows x64 ZIP](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.5/CHOOM-MIX-DECK-Windows-x64-v0.1.5.zip) from the [v0.1.5 release page](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.5). This is a regular GitHub release, not a pre-release. The ZIP is 45,742,303 bytes; SHA-256: `aa7360e086dc32c49f584944e8305fa708548d13ecf2951abb195ac8e9407ea2`.

1. Download the **Windows x64 ZIP**.
2. Extract the complete folder.
3. Run **CHOOM MIX DECK.exe** from the extracted folder.
4. Keep the executable and its accompanying files together, particularly ffmpeg.exe and the bundled third-party notices.

The published distribution is a ZIP package, not a signed installer. Previous releases remain available from the [GitHub Releases page](https://github.com/hstarbuck/Choom-mix-deck/releases).

## Project and source status

The canonical project version is **0.1.5** (see VERSION). v0.1.5 is published and merged to main at [commit 0df3a4a](https://github.com/hstarbuck/Choom-mix-deck/commit/0df3a4ab7c7dca1d782df333ec92df14fd0739eb). The post-merge [CI run #607](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52447920339) passed Windows Release, application self-test, UI smoke, MSVC policy/scanner, MP3 fixtures, staged-package launch and relocation, package verification, and Linux standalone tests. The same workflow published the Windows ZIP and checksum on the [v0.1.5 release page](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.5).

See [CHANGELOG.md](CHANGELOG.md) for release history, [docs/KNOWN_LIMITATIONS.md](docs/KNOWN_LIMITATIONS.md) for verification boundaries, and [docs/SURROUND_AUDIO.md](docs/SURROUND_AUDIO.md) for speaker layout and setup guidance.

[View the CI workflow and its latest runs](https://github.com/hstarbuck/Choom-mix-deck/actions/workflows/mp3-compat-ci.yml) · [Browse the source](https://github.com/hstarbuck/Choom-mix-deck/tree/main)

## Versioning

The canonical project version is stored in VERSION and currently reads **0.1.5**. CMake uses that value for the native application's version metadata, and Windows CI embeds it in package names/build information and rejects a v* release tag that does not exactly match it. The project is in the 0.y.z development phase; 1.0.0 will mark the first stable public compatibility commitment. See [Semantic Versioning](https://semver.org/) for the versioning rules. Released version contents are immutable: fixes and improvements receive new version numbers rather than replacing an existing release.

## Audio formats and MP3 compatibility

The application uses JUCE's audio readers for supported formats, including **WAV, AIFF, FLAC, OGG and MP3**. MP3 loading has an additional compatibility path:

1. The application first attempts its normal JUCE decode path and independently checks MP3 frame length against the reader's declared duration.
2. If decoding fails, or the reader reports a materially inconsistent duration, the application can invoke **FFmpeg as a separate process** to recover the source to a temporary WAV.
3. The recovered WAV is used as the track's backing audio and retained for the lifetime of that loaded track; it is cleaned up when the owning track data is destroyed.

The published Windows package places a genuine ffmpeg.exe beside the application so the fallback is available without relying on a system-wide FFmpeg installation. If you are running a self-built copy and need the fallback, install FFmpeg or place a compatible FFmpeg executable beside CHOOM MIX DECK.

A deck marked [FFMPEG] used the compatibility fallback. Very long tracks can require substantial temporary disk space: a 50-minute, stereo, 44.1 kHz, 32-bit-float WAV is approximately 529,200,000 bytes (about 505 MiB), excluding filesystem overhead. This disk usage is separate from the in-memory decode budget. Check the reported duration and listen through the track when validating a recovered file: successful fallback playback is not proof that every frame in the original source was intact. If fallback decoding fails, the application writes diagnostic information under the user's application-data directory in CHOOM MIX DECK/Logs.

## Build from source

### Requirements

- Windows 10/11 x64
- Visual Studio 2022 with **Desktop development with C++** (MSVC v143)
- CMake 3.22 or later
- Git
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

Check the version embedded in the executable:

~~~powershell
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --version
~~~

Run the application self-test with:

~~~powershell
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --selftest
~~~

The self-test does not require an audio device. See [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md) for additional build options and platform notes.

### Linux test coverage

Linux CI currently compiles and runs the standalone decoder/policy and MP3 fixture tests under plain, ThreadSanitizer, and AddressSanitizer/UndefinedBehaviorSanitizer builds. It does **not** compile or launch the JUCE desktop application on Linux. See [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md) for the exact scope.

## Surround audio setup

Open **Settings → Audio**. Choose your audio device, enable the required output channels in its device selector, then set **Master speaker layout** to **5.1 speaker fill** or **7.1 speaker fill**. The live status line reports whether the required leading output channels are active or whether CHOOM has fallen back to stereo.

CHOOM maps the first eight outputs in this order: front left/right, centre, LFE, back left/right, then side left/right. 5.1 uses the first six outputs; 7.1 uses all eight. The front pair carries the original stereo mix, centre receives a reduced mono sum, LFE receives a low-passed mono feed, and rear/side pairs receive attenuated left/right ambience. This expands a stereo programme into the speaker layout; it is **not discrete 5.1/7.1 source playback**.

For separate headphones while using surround, choose a headphone output pair outside the first eight channels (for example, outputs 9/10) and ensure the device exposes and enables those channels. Full setup notes and channel-order guidance are in [docs/SURROUND_AUDIO.md](docs/SURROUND_AUDIO.md).

## First steps in the app

- Import audio files or folders into the Library, select a track, then use LOAD A or LOAD B to load it onto the chosen deck. Track-file drag-and-drop onto decks is not currently supported.
- Press **PLAY** to start playback. Press and hold **CUE** to preview from the cue point.
- Touch the platter to stop the audio at the contact point; drag around it to scratch. The outer ring controls pitch bend.
- Use the hot-cue pads to set and trigger cue points. Shift/right-click clears a pad; double-click renames it.
- Use the BPM readout to tap tempo. GRID sets the beat-one position; the nudge controls adjust the beat grid.
- Open **KEYS** for the shortcut list. Settings contains audio, jog, mixer, MIDI and shortcut configuration. The Audio tab also contains the 5.1 / 7.1 speaker layout controls.

## Workspace

The workspace provides independently movable Deck A/B, Waveform A/B, Overview A/B, Mixer, Effects and Library/Wall panels. Move a panel from its title strip, resize it using its resize grip, or collapse/restore it from the panel chrome. Ctrl-click title strips to select multiple panels for group movement; selected panels remain independently operable. Playback continues while panels are rearranged because the workspace hosts existing content components rather than recreating the decks.

Workspace geometry and group selection are currently session-only. Saved layouts, docking/split layouts, edge snapping, dedicated visibility controls, keyboard layout commands and monitor/DPI-aware restoration are not implemented. CHOOM-WALL remains a mode within Library/Wall, not a separate workspace panel.

## Accessibility

The application includes configurable keyboard shortcuts and an in-app shortcut reference. Comprehensive accessibility support has **not yet been formally assessed**. Screen-reader compatibility, high-contrast presentation, UI scaling and complete keyboard-only operation have not been verified; please do not assume these are supported.

## Important limitations

- **No key-lock/time-stretching:** pitch and tempo are coupled, as on a traditional turntable.
- **Long-track playback uses bounded paging:** small tracks remain resident; tracks above 256 MB decoded PCM or JUCE's int-frame range use a 32-page, 16,384-frame stereo-float cache (4 MiB per paged source). A process-wide page manager shares two decoder workers fairly across up to four source contexts (16 MiB aggregate page-cache ceiling). Both decks also share one waveform-index worker and a two-worker load/analysis pool. Waveforms use a 32-frame fine index plus a 2x peak pyramid. A process-wide decode budget defaults to 25% of physical RAM (clamped to 256–3,000 decimal MB; 1,500 MB fallback) and accounts for source storage, the waveform index, decode scratch and analysis windows. The budget is not a total process-RAM cap and does not include temporary FFmpeg WAV disk usage.
- **SYNC is one-shot:** it matches tempo and aligns the beat position; it is not continuous phase locking.
- **Analysis is heuristic:** BPM, beat-grid, downbeat and key estimates have been validated on synthetic material. Always check analysis against the actual track, especially for live, variable-tempo or rhythmically unusual music.
- **Extreme scratch speeds can alias:** the current interpolation does not include a dedicated anti-alias filter.
- **Hardware coverage is not exhaustive:** audio-device behaviour, latency/dropouts and individual MIDI controller mappings still need broader testing. ASIO requires the separate Steinberg SDK and is not enabled by default.
- Slip mode, sampler, stems, streaming services and cloud sync are not implemented.

## Repository map

- src/ — application and audio-engine source
- tests/ — application self-tests and UI tests
- tools/ — build and test support
- docs/ARCHITECTURE.md — application architecture
- docs/AUDIT_STATUS.md — engineering audit, verification evidence and remaining acceptance gaps
- docs/BUILD_WINDOWS.md — Windows build instructions and CI platform scope
- docs/KNOWN_LIMITATIONS.md — canonical verification status and known limitations
- docs/TEST_CHECKLIST.md — automated and manual test checklist
- docs/WORKSPACE_SYSTEM_DESIGN.md — workspace design contract and implementation status
- docs/MP3_COMPAT_AUDIT.md — merged MP3/reliability audit implementation and evidence
- docs/MP3_COMPATIBILITY_REMEDIATION.md, docs/MP3_INTEGRATION_RISK_REVIEW.md, docs/MP3_SOURCE_AUDIT.md — historical, explicitly scoped MP3 investigations
- .github/workflows/ — automated Windows and Linux verification

## Dependencies and licensing

**CHOOM MIX DECK project code is licensed under the [MIT License](LICENSE).** This project licence applies to the project's own code; third-party components retain their separate licences and notices.

The application uses **JUCE 8.0.9**. Review the [JUCE licence](https://juce.com/legal/juce-licence/) before redistributing builds, particularly for closed-source distribution.

The published Windows v0.1.5 release bundles FFmpeg 9.1 as a separate executable. The tested build configuration includes --enable-gpl and --enable-version3, so this bundled FFmpeg build is distributed under GPLv3 terms. Its third-party licence and notice files are included under licenses/ffmpeg/ and summarised in THIRD_PARTY_NOTICES.txt inside the ZIP. Review those materials and the applicable GPL obligations before redistributing the package. This does not change the MIT licence for CHOOM MIX DECK's own project code.
