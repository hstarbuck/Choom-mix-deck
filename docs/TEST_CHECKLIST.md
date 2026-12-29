# Test checklist

This checklist separates automated CI evidence, previously reported manual acceptance and tests that remain outstanding. A checked item records evidence already reported; it is not a claim that every future build has been retested.

## A. Historical published release evidence — v0.1.7

- [x] Root `VERSION` is 0.1.7.
- [x] PR #24 crossfader handoff repair merged to main as [7e5b875](https://github.com/hstarbuck/Choom-mix-deck/commit/7e5b875e595772dbc5db9ddf203b331a0589bd00).
- [x] Regression tests invoke the real `AudioEngine::releaseAutoMixToManual` function used by the application.
- [x] Crossfader tests cover normal and reversed A/B assignments, linear crossfader curve, direct crossfader takeover, preserved routing and compensated strip gains.
- [x] Exact PR-head [CI run #629](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52487131292) passed Windows and Linux jobs.
- [x] Release-preparation PR #25 merged to main at [56a5990](https://github.com/hstarbuck/Choom-mix-deck/commit/56a5990a409b684b86c540d0f4c9677503656bbb).
- [x] Tag-triggered release workflow [#633](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52490932472) completed successfully.
- [x] Published regular [v0.1.7 release](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.7), Windows ZIP and checksum sidecar.

### Manual v0.1.7 AutoMix / crossfader acceptance

These are real-device listening checks. Automated CI does not mark them complete.

- [ ] Install the v0.1.7 Windows ZIP, extracting the complete package and keeping its files together.
- [ ] Start AutoMix with ordinary A/B deck assignments and a crate containing several tracks.
- [ ] During an overlap, press TAKE OVER. Confirm the current programme remains audible and the physical crossfader remains effective.
- [ ] Move the physical crossfader from A through centre to B. Confirm the audible mix follows the control and does not jump or go silent.
- [ ] Repeat STOP during an active transition. Confirm both deck assignments remain usable and the physical crossfader controls the manual mix.
- [ ] Repeat with reversed A/B assignments and the reverse switch enabled.
- [ ] Repeat with the linear/constant-gain crossfader curve as well as the default curve.
- [ ] Trigger takeover by moving a channel fader; confirm the changed fader is respected and the resulting manual mix remains audible.
- [ ] Let a crate reach END OF CRATE and confirm manual crossfader control remains available.
- [ ] Restart CHOOM and confirm the saved deck assignments and mixer settings behave as expected.

## B. Published release evidence — v0.1.8 workspace persistence, handoff and drag/drop

- [x] Root `VERSION` is 0.1.8 and the regular [v0.1.8 GitHub release](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.8) is published.
- [x] PR #27 merged to main as [95e6b34](https://github.com/hstarbuck/Choom-mix-deck/commit/95e6b3453873130057b8d3f4d8c38c74f565face).
- [x] All ten workspace panel bounds, collapsed state and expanded height are serialized and restored from versioned application state.
- [x] Field/main switching no longer reapplies the default workspace geometry; window resize clamps free-placed panels into the visible workspace.
- [x] Shared single/multi-track drag payload connects Library selections, Living Field tiles, AutoMix queue rows and deck title strips.
- [x] AutoMix queue insertion/reordering persists the selected crate order; decks accept Library/AutoMix track payloads and external audio-file drops.
- [x] Crossfader handoff preserves the performer's position and uses a per-deck unity reference to prevent a programme-level jump.
- [x] Offline audio regression compares programme RMS immediately before and after AutoMix-to-manual release at a non-endpoint crossfader position.
- [x] Exact PR-head [CI run #52501227074](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52501227074) passed Windows application build, self-tests, real-window UI smoke, scanner, MP3 fixtures, staging, launch, relocation and package checks.
- [x] Mainline [release workflow #52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598) passed Windows and Linux verification and published the release.
- [x] Published Windows ZIP: 45,752,058 bytes; SHA-256 `ca4c2bb1762b8bbbbd4a9212d89f3c43ab3c7e53f211c10f91da940882447cca` (verified against the published GitHub Release asset metadata).
- [ ] Manually verify moving panels, switching Field/main and restarting CHOOM preserves panel geometry.
- [ ] Manually verify Library single/multi-selection drag to both decks and AutoMix.
- [ ] Manually verify Living Field tile drag to deck and AutoMix.
- [ ] Manually verify AutoMix queue insertion/reordering and dragging queue tracks to decks.
- [ ] Manually verify dragging a loaded deck title to AutoMix and to the other deck.
- [ ] Manually verify external audio-file drops onto Library and decks.
- [ ] Listen through AutoMix end-of-crate, STOP and TAKE OVER; confirm the crossfader stays in place, programme level remains continuous and subsequent manual fades work.

**Automation boundary:** Windows `--ui-smoke` creates and paints the real application window; it does not simulate mouse gestures. Payload parsing and audio-level handoff have self-test coverage, but workspace persistence and pointer-driven drag/drop still need manual Windows acceptance.

## C. Automated CI scope

### Windows application job

- Builds the JUCE desktop application with MSVC.
- Verifies the executable reports the canonical VERSION value.
- Runs CHOOM MIX DECK.exe `--selftest`, including paged-source, sparse 50-minute WAV, concurrent-source cold-seek, waveform-pyramid and synthetic MP3/Xing-mismatch recovery cases.
- The long MP3 regression deliberately overstates Xing/Info frame count without changing MPEG audio frames, forces the paged decode path, checks FFmpeg fallback and scans the recovered backing file through the complete waveform.
- Runs CHOOM MIX DECK.exe `--ui-smoke`: launches a real application window, constructs the component tree and paints it. This is a window/UI smoke test, not a mouse-driven end-to-end interaction suite.
- Builds/runs standalone policy/scanner tests and the FFmpeg-generated MP3 fixture suite.
- Stages the Windows package, checks runtime dependencies, launches the staged app, tests relocation and verifies package checksums.

### Linux standalone job

- Does **not** build or launch the JUCE desktop application.
- Builds and runs `tools/decode_tests/decode_policy_tests.cpp` in plain, ThreadSanitizer, and AddressSanitizer/UndefinedBehaviorSanitizer configurations.
- Runs the FFmpeg-generated MP3 fixture suite.

### Current release CI

- [x] v0.1.8 tag-triggered mainline [release workflow #52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598) passed Windows and Linux checks and published the regular release.
- [x] Historical v0.1.7 tag-triggered workflow [#633](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52490932472) completed successfully.
- [x] Crossfader-fix exact PR-head workflow [#629](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52487131292) passed Windows and Linux checks.

**Scope note:** automated self-tests and UI smoke do not prove audible playback, device latency, physical jog-wheel behaviour, speaker wiring or compatibility with a particular MIDI controller. Linux CI does not build or launch the desktop application.

## D. Previously reported manual acceptance

### AutoMix progression

- [x] User-reported AutoMix progression through 31 tracks without dropped tracks.
- [x] User-reported 50-track AutoMix test using a compilation crate; AutoMix was reported working during that test.
- [x] User reported successful progression in the Native Living Field view.

These are user-reported functional tests on the user's Windows setup. They are not a measured performance certification and do not prove the v0.1.7 physical crossfader handoff has been manually retested.

### Surround output

- [x] User confirmed 5.1 surround playback working on a Sound Blaster X3 with Logitech 5.1 speakers.
- [ ] Test a genuine physical 7.1 speaker system. The implemented 7.1 speaker-fill mode has synthetic eight-channel test coverage, but no physical 7.1 test is recorded.

### Library workflow

- [x] Multi-selection, Select All, Clear and Remove Selected implemented.
- [x] Removing tracks from CHOOM's library/crates/recent history does not delete source audio files.
- [x] Right-clicking an already-selected row preserves the selection; selection is keyed by track identity across refresh/sort.

### Long-track / dual-deck spot-check

- [x] User-reported load and playback of two real 50+ minute MP3s simultaneously.
- [x] User-reported replacement of either deck with a third long MP3 through Library → LOAD A / LOAD B while the other deck continued playing.

The user-reported sequence was a functional spot-check. Exact filenames, device/driver/buffer configuration, total playback duration and measured dropout telemetry were not recorded.

## E. Workspace interaction acceptance

The maintainer manually confirmed these behaviours on the workspace foundation:

- [x] Move panels independently using their title strips.
- [x] Confirm panel content does not initiate panel dragging.
- [x] Resize panels independently using the resize grip.
- [x] Select multiple panels with Ctrl-click on title strips and move the group.
- [x] Confirm playback continues while an individual panel or selected group is moved.
- [x] Collapse and restore panels.

Remaining workspace acceptance:

- [ ] Verify layout across multiple monitors and mixed DPI scales.
- [ ] Test keyboard-accessible panel movement, resize and visibility commands when implemented.
- [ ] Test docking, snapping and split layouts when implemented.
- [ ] Verify a future standalone Wall panel without duplicating Library state.

Panel geometry, collapsed state and expanded height now persist across restarts and main/Field switching. Docking, snapping, dedicated visibility controls, keyboard layout commands and monitor/DPI-aware restoration are not implemented.

## F. Long-track and paged-source acceptance still outstanding

- [ ] Repeat long-file tests with WAV, AIFF, FLAC, OGG and MP3, including VBR and damaged/truncated MP3 inputs.
- [ ] Seek near start, middle and end; compare duration and listen across each seek.
- [ ] Scratch rapidly forward, reverse and through repeated direction changes while the other deck continues playing.
- [ ] Perform rapid arbitrary seeks, hot-cue jumps, cue returns and short/long loop wraps on both decks.
- [ ] Replace/unload a track while its waveform index is building; immediately load another and check for stale waveform or incorrect errors.
- [ ] Inspect waveform at fine zoom and overview zoom.
- [ ] Force seek pressure and observe BUFFERING / AUDIO READ ERROR behaviour.
- [ ] Exercise low-memory admission above the 256 MB minimum accepted decode-budget override.
- [ ] Test low-disk-space behaviour during FFmpeg fallback for a very long MP3.
- [ ] Stress repeated source replacement, cancellation, worker starvation and four-source manager pressure.

## G. Mixer, transport and hardware acceptance

Each step must be audible through the actual output.

- [ ] Load tracks to Deck A and Deck B using Library selection and LOAD A / LOAD B.
- [ ] Start both decks independently with PLAY.
- [ ] Adjust tempo with pitch faders (range button cycles 6/10/16/50%).
- [ ] Beatmatch by ear with platter ring (bend) and +/- bend buttons.
- [ ] Scratch forwards/backwards; verify touch-stop, hand-following, reverse motion and release behaviour.
- [ ] Turn HI / MID / LOW and use kill buttons.
- [ ] Bring Deck B in with its channel fader and crossfade using SMOOTH / LINEAR / CUT curves and REV.
- [ ] Trigger hot cues; activate beat loops, halve/double and manual IN/OUT loops.
- [ ] Apply effects and assign them to a deck/master; listen to echo/delay/reverb tails and beat-repeat transitions.
- [ ] Record for a minute, stop recording and open the resulting WAV.
- [ ] Check vinyl brake, reverse, cue preview, headphone cue and master limiter by ear.
- [ ] Test WASAPI device/buffer settings at 128/256/512 and observe latency/dropouts under engine load.
- [ ] Test separate headphone output pair on a multichannel device.
- [ ] Test physical MIDI controller play/jog/crossfader mappings, save a profile and check simultaneous mouse/MIDI jog input.
- [ ] Rebind a keyboard shortcut and verify it.
- [ ] Analyse real tracks and compare BPM/grid with a reference tool.
- [ ] Change mixer, FX and deck settings, close CHOOM normally, reopen it and verify saved state.


## H. Evidence interpretation and maintainer sign-off

Use [MAINTAINER_GUIDE.md](MAINTAINER_GUIDE.md) for definitions of CI evidence, PR-head versus mainline runs, release assets, checksums, tag provenance and manual acceptance. A checked automated item means the named job passed on the stated commit; it does not imply a later commit or physical hardware was tested. A checked manual item records only the reported setup and behaviour. An unchecked item remains outstanding. Release ZIP size and SHA-256 must be taken from published Release asset metadata, then reconciled with the sidecar; do not copy values from an old README, workflow artifact or local build.
