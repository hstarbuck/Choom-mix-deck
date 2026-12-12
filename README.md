# CHOOM MIX DECK

A native dual-deck DJ application in C++17 / JUCE 7.0.12 / CMake: real platter scratching, three-band isolator EQ, DJ filter, ten effects,
beat-grid analysis, cues and loops, library, recording and MIDI mapping. Not a web app, no Electron, no browser.

> **Status in one paragraph.** The engine and UI were verified on **Linux** (GCC 13 + JUCE 7.0.12; headless engine tests + the real application driven by real mouse input under a virtual display).
> The Windows x64 `CHOOM MIX DECK.exe` (cross-compiled with mingw-w64 + JUCE 7.0.12) **has been run on Windows 11 (AMD Ryzen 7, latest Windows build)**.
> As a sensible security measure, **run `"CHOOM MIX DECK.exe" --selftest` first** before using any prebuilt executable. It writes `choom_selftest_report.txt` to the temp folder and does not need audio hardware or network access. See [docs/CHOOM_KNOWN_LIMITATIONS.md](docs/CHOOM_KNOWN_LIMITATIONS.md).

## Project history
CHOOM MIX DECK began as an offline prototype in 2026 and was iterated on privately over roughly the previous 12 months. It was published to GitHub in December 2026, so this repository's commit history reflects publication rather than the full development history.

## What is implemented and how it was verified
| Area | Implemented | Verification |
|---|---|---|
| Platter / jog | Touch-to-stop, position-following scratch (hold = silence, drag = audio at hand speed, backwards = reverse), outer-ring pitch bend, wheel nudge, adjustable sensitivity / response curve / inertia / spin-up / vinyl-brake time, brake & release acceleration | Engine tests (exact position, speed, reverse, brake time); **real mouse drag on the on-screen platter moves audio exactly 1.800 s per turn** |
| Decks | 2 independent decks, play/pause, CUE (set/return/preview), pitch +-6/10/16/50 %, bend, reverse (hold), 8 hot cues (label, colour, delete, persisted), memory cues, loops (1/2-16 beats, manual in/out, halve/double, reloop, quantised) | Engine + end-to-end UI tests |
| Mixer | Trim, 3-band EQ with kill, bipolar DJ filter, channel fader, meters, PFL cue, crossfader (smooth / linear / cut, width, reverse, A/Thru/B assign), master + look-ahead limiter, headphone level & cue/master blend | Level-accuracy tests (flat EQ 0.0 dB, kill >30 dB, crossfader levels, -3 dB centre, limiter ceiling) |
| Effects | HPF, LPF, Echo, Delay, Reverb, Flanger, Phaser, Chorus, Beat repeat, Noise; wet/dry, 2 params, beat-synced timing, 2 units, per-deck / master routing | Every effect changes the signal and stays finite; echo spacing = 0.250 s at 120 BPM 1/2 beat; beat-repeat periodicity |
| Analysis | BPM, beat grid, downbeat, key (Camelot) | Synthetic signals only (8 tempos, grid within ~2 ms). Heuristic on real music - see limitations |
| Waveform | Scrolling frequency-coloured waveform, overview, beat/bar grid, cues, loops, drag-to-scratch, zoom | Visual (screenshots) |
| Library | Import files/folders, search, sort, crates/playlists, recent, artwork (MP3 ID3), drag to deck, analysis cache, cues saved per track | Round-trip test |
| Audio | Device selection, sample rate, buffer, latency readout, master/headphone routing (separate pair or split) | **UI renders; no device I/O tested** |
| Recording | 24-bit WAV, non-blocking writer thread | Output matches recording exactly |
| MIDI | Device list, learn, buttons/knobs/relative jog, profiles | Synthetic MIDI messages only |
| Keyboard | Default shortcuts, rebind UI, in-app list (KEYS button) | Logic tested; physical keys not |
| Formats | WAV, AIFF, FLAC, OGG, MP3 (built-in decoder) | Encode/decode round-trip tests for all five |
| Real-time safety | No allocation / locks / file I/O in the audio callback | `operator new` hook: 0 allocations over 400 blocks of heavy activity |

## Build
See [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md). Short version (Visual Studio 2022):
```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
build\ChoomMixDeck_artefacts\Release\"CHOOM MIX DECK.exe" --selftest
```

## Using it
- Drag a track from the library (or LOAD A/B, double-click, or drop a file) onto a deck.
- **Platter:** press inside = touch (stops audio), drag in circles = scratch, outer chrome ring = pitch bend, mouse wheel = fine nudge. Drag the waveform to scratch too.
- **CUE** (hold to preview), **PLAY**, **SYNC** (tempo match + beat align), **QUANT** (snap cues/loops to grid), **REV**/**BRAKE** (hold), pitch fader + range button.
- Hot-cue pads: click to set/trigger, shift- or right-click clears, double-click renames, ctrl-click cycles colour.
- Click the big BPM readout to tap tempo; GRID sets beat 1 here, `<` `>` nudge the grid 5 ms, `/2` `x2` fix octave errors.
- KEYS button lists all shortcuts; Settings has audio, jog feel, mixer, MIDI learn, shortcut rebinding.

## Layout of this repo
`src/` source - `tests/` self-test + UI test - `docs/` architecture, build, limitations, checklist, **verification evidence** - `packaging/` installer - `.github/workflows/windows.yml` CI. (Extract `ChoomMixDeck-source.zip` in the repo root to create these folders; the links above resolve once it is extracted.)

## Dependencies
JUCE 7.0.12 (GPLv3 / commercial licence - check JUCE's licence terms before distributing a closed-source build). No other third-party code.
