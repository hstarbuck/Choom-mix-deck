# Test checklist

## A. Automated verification

The CI workflow has separate Windows application and Linux standalone paths; they do not run the same tests.

### Windows application job

- Builds the JUCE desktop application with MSVC.
- Runs `CHOOM MIX DECK.exe --selftest`, including paged-source, sparse 50-minute WAV, concurrent-source cold-seek, waveform-pyramid and 50-minute synthetic MP3/Xing-mismatch recovery cases.
- The long MP3 regression deliberately overstates Xing/Info frame count without changing MPEG audio frames, forces the paged decode path, checks FFmpeg fallback and scans the recovered backing file through the complete waveform.
- Runs `CHOOM MIX DECK.exe --ui-smoke`: launches a real application window, constructs the component tree and paints it. This is a window/UI smoke test, not a mouse-driven end-to-end interaction suite.
- Builds/runs standalone policy/scanner tests and the FFmpeg-generated MP3 fixture suite.
- Stages the Windows package, checks runtime dependencies, launches the staged app, tests relocation and verifies package checksums.

### Linux standalone job

- Does **not** build or launch the JUCE desktop application; this workflow has no Linux desktop-application UI test.
- Builds and runs `tools/decode_tests/decode_policy_tests.cpp` in plain, ThreadSanitizer, and AddressSanitizer/UndefinedBehaviorSanitizer configurations.
- Runs the FFmpeg-generated MP3 fixture suite.

### Current evidence

- Candidate commit: [`4f4500559133dfc1136ca4fa2db236ff4e98baa8`](https://github.com/hstarbuck/Choom-mix-deck/commit/4f4500559133dfc1136ca4fa2db236ff4e98baa8).
- [CI run #224](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49699756148): Windows and Linux jobs both passed.
- Windows CI test package: [artifact 16955082845](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49699756148/artifacts/16955082845), unsigned test ZIP.
- Package SHA-256: `0524641fb741a14ab75d49e9ed03fa1efbfeeec68731c225fc19fb3d1da1e7c2`.

**Scope note:** automated self-tests and the UI smoke test do not prove audible playback, device latency, physical jog-wheel behaviour or compatibility with a particular MIDI controller.

## B. Manual long-track / dual-deck acceptance

### User-reported successful real-application spot-check

- [x] Load a 50+ minute MP3 into Deck A; waveform rendered and playback worked.
- [x] While Deck A played, load a second 50+ minute MP3 into Deck B.
- [x] Play both long MP3s simultaneously.
- [x] While both decks played, drag a third 50+ minute MP3 onto Deck A; replacement loaded and could play.
- [x] Repeat replacement onto Deck B while both decks were playing; replacement loaded and could play.

This sequence was reported as successful by the user on the actual Windows application with real MP3 files. It is a functional spot-check; it does not record exact filenames, device/driver/buffer configuration, total playback duration or measured dropout telemetry.

### Repeat / extended soak test

- [ ] Keep both decks playing long tracks for at least 20–30 minutes; listen for glitches/dropouts and monitor memory/disk growth.
- [ ] Replace Deck A repeatedly while Deck B continues playing; then reverse the roles.
- [ ] Repeat replacement several times with different 50+ minute MP3s; verify waveform belongs to the current track after each replacement.
- [ ] Stop and unload both decks, then load fresh tracks; check temporary recovery WAVs and other resources are retired.
- [ ] Seek near start, middle and end on both decks; verify duration and audible continuity.
- [ ] Test rapid forward/reverse scratch, direction changes, hot cues and loop wraps while the other deck continues.
- [ ] Test a low-disk-space condition before relying on FFmpeg recovery for very long files.

## C. Broader paged-source acceptance

These checks validate real decoder, filesystem, audio-device and controller behaviour that hosted CI cannot prove.

1. [ ] Repeat long-file tests with WAV, AIFF, FLAC, OGG and MP3, including VBR and damaged/truncated MP3 inputs.
2. [ ] Seek near start, middle and end; compare duration and listen across each seek.
3. [ ] Scratch rapidly forward, reverse and through repeated direction changes while the other deck continues playing.
4. [ ] Perform rapid arbitrary seeks, hot-cue jumps, cue returns and short/long loop wraps on both decks. Listen for dropouts, stale audio, clicks or transport stalls.
5. [ ] Replace/unload a track while its waveform index is building. Load another immediately; confirm no stale waveform, deadlock or incorrect track error appears.
6. [ ] Inspect waveform at fine zoom and overview zoom. Confirm transients remain legible and zoom changes detail smoothly.
7. [ ] Observe BUFFERING / AUDIO READ ERROR under forced seek pressure. Confirm the deck holds position on a miss and reports a damaged page rather than skipping silently.
8. [ ] On a low-memory machine, reduce `CHOOM_DECODE_BUDGET_MB` to a controlled value above 256 MB; confirm admission waits/fails clearly rather than exhausting memory.
9. [ ] Leave both decks playing and recording while switching tracks, then stop/unload. Confirm audio remains stable and background work is cancelled/retired cleanly.

## D. Manual mixer / transport test

Each step must be audible through the actual output. Automated coverage is noted in brackets.

1. [ ] Load a track into Deck A and another into Deck B.
2. [ ] Start both decks independently with PLAY.
3. [ ] Adjust tempo with pitch faders (range button cycles 6/10/16/50 %).
4. [ ] Beatmatch by ear with platter ring (bend) and +/- bend buttons.
5. [ ] Scratch forwards/backwards on the platter. Listen for correct touch-stop, hand-following, reverse motion and absence of clicks.
6. [ ] Release the platter; verify playback resumes smoothly.
7. [ ] Turn HI / MID / LOW; use kill buttons.
8. [ ] Bring Deck B in with its channel fader and crossfade using SMOOTH / LINEAR / CUT curves and REV.
9. [ ] Trigger hot cues; activate beat loops, halve/double and manual IN/OUT loops.
10. [ ] Apply effects (ECHO, REVERB, FLANGER, etc.) and assign them to a deck/master.
11. [ ] Record for a minute, stop recording and open the resulting WAV.

Also check vinyl brake, reverse, cue preview, headphone cue, and master limiter by ear.

## E. Hardware checks on Windows

- [ ] Settings > AUDIO: select WASAPI device, set buffer 128/256/512, read reported latency, confirm no dropouts under engine load.
- [ ] Multi-channel device: set headphone mode "Separate output pair" and verify cue/master split.
- [ ] MIDI controller: connect, Settings > MIDI, LEARN play/jog/crossfader; confirm jog ticks-per-revolution; save a profile. Test simultaneous mouse and MIDI jog touch if supported.
- [ ] Keyboard shortcuts; rebind one in Settings > SHORTCUTS.
- [ ] Analyse real tracks; compare detected BPM/grid with a reference tool.
- [ ] Change mixer, FX and deck settings, close CHOOM normally, reopen it and verify saved state is restored.
