# Test checklist

## A. Automated verification

The CI workflow has separate Windows application and Linux standalone paths; they do not run the same tests.

### Windows application job

- Builds the JUCE desktop application with MSVC.
- Verifies the executable reports the canonical VERSION value.
- Runs CHOOM MIX DECK.exe --selftest, including paged-source, sparse 50-minute WAV, concurrent-source cold-seek, waveform-pyramid and 50-minute synthetic MP3/Xing-mismatch recovery cases.
- The long MP3 regression deliberately overstates Xing/Info frame count without changing MPEG audio frames, forces the paged decode path, checks FFmpeg fallback and scans the recovered backing file through the complete waveform.
- Runs CHOOM MIX DECK.exe --ui-smoke: launches a real application window, constructs the component tree and paints it. This is a window/UI smoke test, not a mouse-driven end-to-end interaction suite.
- Builds/runs standalone policy/scanner tests and the FFmpeg-generated MP3 fixture suite.
- Stages the Windows package, checks runtime dependencies, launches the staged app, tests relocation and verifies package checksums.

### Linux standalone job

- Does **not** build or launch the JUCE desktop application; this workflow has no Linux desktop-application UI test.
- Builds and runs tools/decode_tests/decode_policy_tests.cpp in plain, ThreadSanitizer, and AddressSanitizer/UndefinedBehaviorSanitizer configurations.
- Runs the FFmpeg-generated MP3 fixture suite.

### Current evidence

- **Pre-merge audit CI:** [run #285](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50916466493) passed Windows and Linux jobs on audit implementation head 469033958c54cb72b244d896793ce275604ac0ce.
- **Post-merge main CI:** [run #286](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50925190460) was triggered by merge commit dcbbbf8b564724ed9779a11011bf414b96d79f4a; both Windows and Linux jobs passed. Windows reported application self-test 164/0, standalone policy/scanner 67/0 and MP3 fixtures 11/0. Linux reported policy/scanner 67/0 in plain, TSan and ASan/UBSan configurations, plus MP3 fixtures 11/0. The Windows build had non-fatal deprecation/conversion/security warnings.
- Linux logs from run #285 recorded standalone policy/scanner 67/0, ThreadSanitizer 67/0, AddressSanitizer/UndefinedBehaviorSanitizer 67/0, and FFmpeg fixtures 11/11.
- v0.1.2 release-tagged CI: [run #259](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50193236064), Windows and Linux jobs passed.
- Earlier v0.1.2 workspace candidate CI: [run #258](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50191150766).
- Earlier v0.1.1 release-tagged CI: [run #233](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49709262876), Windows and Linux jobs passed.

**Scope note:** automated self-tests and the UI smoke test do not prove audible playback, device latency, physical jog-wheel behaviour or compatibility with a particular MIDI controller. Linux CI does not build or launch the desktop application.

## B. Workspace interaction acceptance

The maintainer manually confirmed the following on the v0.1.2 workspace build:

- [x] Move panels independently using their title strips.
- [x] Confirm blank/content areas do not initiate panel dragging.
- [x] Resize panels independently using the resize grip.
- [x] Select multiple panels with Ctrl-click on title strips and move the group.
- [x] Confirm playback continues while an individual panel or selected group is moved.
- [x] Collapse and restore panels.

Remaining workspace acceptance:

- [ ] Verify layout behaviour after repeated window resizing and minimum-size changes.
- [ ] Verify workspace behaviour across multiple monitors and mixed DPI scales.
- [ ] Test keyboard-accessible panel movement, resize and visibility commands when implemented.
- [ ] Test persisted layouts, docking and snapping when implemented.
- [ ] Verify a future standalone Wall panel without duplicating Library state.

Workspace geometry and group selection are currently session-only. Docking, snapping, saved layouts, dedicated visibility controls, keyboard layout commands and monitor/DPI-aware restoration are not implemented.

## C. Manual long-track / dual-deck acceptance

### User-reported successful real-application spot-check

- [x] Load a 50+ minute MP3 into Deck A; waveform rendered and playback worked.
- [x] While Deck A played, load a second 50+ minute MP3 into Deck B.
- [x] Play both long MP3s simultaneously.
- [x] While both decks played, load a third 50+ minute MP3 into Deck A using the supported Library / LOAD A workflow; replacement loaded and could play.
- [x] Repeat replacement into Deck B using the supported Library / LOAD B workflow while both decks were playing; replacement loaded and could play.

Track-file drag-and-drop onto a deck is not implemented. Do not use drag-and-drop as a supported loading path or count it as an acceptance test. The workspace panel movement and waveform platter/scratch gestures described elsewhere are separate interactions.

This sequence was reported as successful by the user on the actual Windows application with real MP3 files. It is a functional spot-check; it does not record exact filenames, device/driver/buffer configuration, total playback duration or measured dropout telemetry.

### Repeat / extended soak test

- [x] Maintainer confirmed the planned two-deck long-track soak test was completed. Exact duration, device/driver/buffer configuration and measured dropout telemetry were not recorded; treat this as reported functional evidence, not a measured performance certification.
- [ ] Replace Deck A repeatedly while Deck B continues playing; then reverse the roles.
- [ ] Repeat replacement several times with different 50+ minute MP3s; verify waveform belongs to the current track after each replacement.
- [ ] Stop and unload both decks, then load fresh tracks; check temporary recovery WAVs and other resources are retired.
- [ ] Seek near start, middle and end on both decks; verify duration and audible continuity.
- [ ] Test rapid forward/reverse scratch, direction changes, hot cues and loop wraps while the other deck continues.
- [ ] Test a low-disk-space condition before relying on FFmpeg recovery for very long files.

## D. Reliability audit regression coverage

The post-v0.1.2 audit merged by PR #5 added or hardened these checks:

- [x] External seek/hot-cue loop exit semantics remain covered.
- [x] Half/double and ordinary-ratio SYNC regression checks remain covered; existing implementation retained.
- [x] FFmpeg fallback-slot waiting observes cancellation.
- [x] FFmpeg version-probe wait observes cancellation.
- [x] Background producer cancellation and shutdown drain ordering are explicit.
- [x] Prepared library imports are committed in bounded batches of 48, with progress and one final save.
- [x] Cold-page allocation test pauses page workers deterministically and restores state through an RAII guard.
- [x] Pre-merge Windows and Linux CI passed in run #285.
- [ ] Physical-device playback and repeated shutdown stress remain manual acceptance work.

## E. Broader paged-source acceptance

These checks validate real decoder, filesystem, audio-device and controller behaviour that hosted CI cannot prove.

1. [ ] Repeat long-file tests with WAV, AIFF, FLAC, OGG and MP3, including VBR and damaged/truncated MP3 inputs.
2. [ ] Seek near start, middle and end; compare duration and listen across each seek.
3. [ ] Scratch rapidly forward, reverse and through repeated direction changes while the other deck continues playing.
4. [ ] Perform rapid arbitrary seeks, hot-cue jumps, cue returns and short/long loop wraps on both decks. Listen for dropouts, stale audio, clicks or transport stalls.
5. [ ] Replace/unload a track while its waveform index is building. Load another immediately; confirm no stale waveform, deadlock or incorrect track error appears.
6. [ ] Inspect waveform at fine zoom and overview zoom. Confirm transients remain legible and zoom changes detail smoothly.
7. [ ] Observe BUFFERING / AUDIO READ ERROR under forced seek pressure. Confirm the deck holds position on a miss and reports a damaged page rather than skipping silently.
8. [ ] On a low-memory machine, reduce CHOOM_DECODE_BUDGET_MB to a controlled value above 256 MB; confirm admission waits/fails clearly rather than exhausting memory.
9. [ ] Leave both decks playing and recording while switching tracks, then stop/unload. Confirm audio remains stable and background work is cancelled/retired cleanly.

## F. Manual mixer / transport test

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

## G. Hardware checks on Windows

- [ ] Settings > AUDIO: select WASAPI device, set buffer 128/256/512, read reported latency, confirm no dropouts under engine load.
- [ ] Multi-channel device: set headphone mode "Separate output pair" and verify cue/master split.
- [ ] MIDI controller: connect, Settings > MIDI, LEARN play/jog/crossfader; confirm jog ticks-per-revolution; save a profile. Test simultaneous mouse and MIDI jog touch if supported.
- [ ] Keyboard shortcuts; rebind one in Settings > SHORTCUTS.
- [ ] Analyse real tracks; compare detected BPM/grid with a reference tool.
- [ ] Change mixer, FX and deck settings, close CHOOM normally, reopen it and verify saved state is restored.
