# Test checklist

## A. Automated verification

The CI workflow has separate Windows application and Linux standalone paths; they do not run the same tests.

### Windows application job
- Builds the JUCE desktop application with MSVC.
- Runs `CHOOM MIX DECK.exe --selftest`: headless engine/application-logic regression suite; no audio device is opened. The latest verified run reported **126 passed, 0 failed**.
- Runs `CHOOM MIX DECK.exe --ui-smoke`: launches a real application window, constructs the component tree and paints it. This is a window/UI smoke test, not a mouse-driven end-to-end interaction suite.
- Builds/runs the standalone policy/scanner tests and the FFmpeg-generated MP3 fixture suite.
- Stages the Windows package, checks runtime dependencies, launches the staged app, tests relocation and verifies package checksums.

### Linux standalone job
- Does **not** build or launch the JUCE desktop application; there is no Linux/Xvfb application UI test in this workflow.
- Builds and runs `tools/decode_tests/decode_policy_tests.cpp` in plain, ThreadSanitizer, and AddressSanitizer/UndefinedBehaviorSanitizer configurations.
- Runs the FFmpeg-generated MP3 fixture suite.

Latest recorded evidence: [CI run #92](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49278523658) on [commit `4ed9185`](https://github.com/hstarbuck/Choom-mix-deck/commit/4ed9185dedfdc32077f89a6781ea1c9de12d2892) — Windows application and Linux standalone jobs passed; Windows self-test reported 126 passed, 0 failed.

**Scope note:** automated self-tests and the UI smoke test do not prove audible playback, device latency, physical jog-wheel behaviour or compatibility with a particular MIDI controller. Those remain manual acceptance checks below.

## B. Manual acceptance test (needs real audio + two real tracks)

Each step must be audible through the actual output. Tick when done; automated coverage is noted in brackets.

1. [ ] Load a track into Deck A (drag from library or LOAD A). [pipeline tested]
2. [ ] Load another into Deck B.
3. [ ] Start both decks independently with PLAY. [UI smoke covers window construction only; playback interaction remains a manual check]
4. [ ] Adjust tempo with the pitch faders (range button cycles 6/10/16/50 %). [engine: pitch +8 % = 1.08x]
5. [ ] Beatmatch by ear with the platter ring (bend) and +/- bend buttons, watching both waveforms' beat grids. [bend tested]
6. [ ] Scratch Deck A forwards and backwards on the platter. **Listen for:** audio stops when held, follows hand speed, reverses when dragged backwards, no clicks. [position/speed tested in engine; physical input still requires testing]
7. [ ] Release the platter - playback resumes smoothly. [engine release tested]
8. [ ] Turn HI / MID / LOW; use kill buttons (K). [kill >30 dB tested; boost +6 dB tested]
9. [ ] Bring Deck B in with its channel fader. [-12 dB at 0.5 tested]
10. [ ] Crossfade with the crossfader; try SMOOTH / LINEAR / CUT curves and REV. [levels tested]
11. [ ] Trigger a hot cue (pad). [position exact, tested]
12. [ ] Activate a beat loop (1/2..16), halve/double, IN/OUT manual loop. [tested]
13. [ ] Apply an effect (ECHO, REVERB, FLANGER, ...) and assign it to a deck/master. [signal-path and effect regression tests; verify by ear]
14. [ ] Press REC, play for a minute, press REC again; open the WAV. [24-bit WAV matches output, tested]

Also check by ear: vinyl brake (VINYL toggle + PLAY/pause, or hold BRAKE), reverse (hold REV), cue preview, headphone cue (CUE button + HP knobs, needs 4-output device or split mode), master limiter at +6 dB master.

## C. Hardware checks to do on Windows
- [ ] Settings > AUDIO: select WASAPI device, set buffer 128/256/512, read reported latency, confirm no dropouts at engine load shown in header.
- [ ] Multi-channel device: set headphone mode "Separate output pair" and verify cue/master split.
- [ ] MIDI controller: connect, Settings > MIDI, LEARN play/jog/crossfader; confirm jog ticks-per-revolution; save a profile. Test simultaneous mouse and MIDI jog touch if the controller supports it.
- [ ] Keyboard shortcuts (KEYS button lists them); rebind one in Settings > SHORTCUTS.
- [ ] Load a >10 minute FLAC/MP3/OGG/AIFF/WAV; confirm memory use is reasonable.
- [ ] Analyse real tracks; compare detected BPM/grid with a reference tool; note failures.
- [ ] Change mixer, FX and deck settings, close CHOOM normally, reopen it and verify the saved state is restored.
