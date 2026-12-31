# Changelog

Notable changes to CHOOM MIX DECK are recorded here. This file preserves the detailed release history and significant mainline changes; current capability and verification boundaries are maintained in [docs/KNOWN_LIMITATIONS.md](docs/KNOWN_LIMITATIONS.md).

## v0.1.9 — phone controller protocol remediation (engineering candidate)

**Not released.** This branch-only candidate hardens the phone-controller TCP framing path and improves fault isolation before another physical-device test.

- Replaces the server's JUCE character-pointer send path with an explicitly owned UTF-8 byte buffer and a bounded complete-frame write loop.
- Adds a desktop loopback integration regression that exercises the actual server challenge, PIN acceptance, paired response, initial state, fragmented control delivery and held-Cue release on disconnect; a separate transport regression forces one-byte writes across protocol frames.
- Android now reports the exact byte sequence of a malformed complete JSON frame without exposing the pairing PIN.
- Android writes explicitly UTF-8/LF, closes the socket belonging to each connection attempt on every exit path, and reports malformed frame bytes without exposing the PIN.
- If the desktop cannot finish a pairing response frame, it closes that session rather than appending later state data to a potentially truncated frame.
- Outbound frame-write failures now log the exact byte progress and failure reason without logging JSON payloads or the pairing PIN.
- The desktop reconnect regression derives a guaranteed incorrect PIN rather than relying on a fixed test value.
- Windows and Android CI results remain the release gate; emulator launch and Nothing Phone (3a) pairing are not yet verified.

## v0.1.8 — persistent workspace, mixer handoff and track drag-and-drop

**Published regular Windows x64 release on 29 December 2026.** Tag `v0.1.8` points to main commit [c03421f](https://github.com/hstarbuck/Choom-mix-deck/commit/c03421f65c97db11197e5fb74b56d301e71e38f5). The release is not a pre-release.

- Tag-triggered [release workflow run #52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598) completed successfully; Windows and Linux checks passed and the release was published.
- Published [Windows x64 ZIP](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.8/CHOOM-MIX-DECK-Windows-x64-v0.1.8.zip): 45,752,058 bytes; SHA-256 `ca4c2bb1762b8bbbbd4a9212d89f3c43ab3c7e53f211c10f91da940882447cca`.
- Published checksum sidecar: [CHOOM-MIX-DECK-Windows-x64-v0.1.8.zip.sha256](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.8/CHOOM-MIX-DECK-Windows-x64-v0.1.8.zip.sha256).

### Workspace
- Saves the geometry of all ten workspace panels, including collapsed state and expanded height, in versioned application state.
- Restores panel placement across application restarts and preserves the free-placement layout when switching between the main CHOOM workspace and Living Field.
- Window resizing clamps panels into the visible workspace without rebuilding the default layout.

### Mixer and AutoMix
- AutoMix release no longer moves the performer's physical crossfader to an automatically solved endpoint.
- Each deck's current routed gain becomes its unity reference at handoff, preserving programme level at the existing slider position while keeping the crossfader live for subsequent manual fades.
- Manual assignment, curve, slope and reverse changes reset the handoff reference to normal manual routing.
- Adds an offline audio regression verifying programme-level continuity through the actual AutoMix-to-manual handoff.

### Drag and drop
- Library table selections support single- and multi-track dragging; Living Field tiles can be dragged as individual tracks.
- AutoMix accepts Library, Field, deck and queue track payloads, supports queue insertion/reordering, and persists the resulting order to the selected crate.
- Deck title strips act as drag sources; decks accept Library/AutoMix tracks and external audio-file drops.
- Multi-track drops into AutoMix add the selected tracks in order; a deck loads the first track from a multi-track payload.

### Verification
- Implementation PR #27 merged to main at [95e6b34](https://github.com/hstarbuck/Choom-mix-deck/commit/95e6b3453873130057b8d3f4d8c38c74f565face).
- Exact PR-head Windows application, self-test, UI smoke, scanner, MP3 fixture, staging, launch and relocation checks passed in [CI run #52501227074](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52501227074).
- The tag-triggered mainline release run [#52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598) passed Windows application build/self-test/UI smoke, scanner, MP3 fixtures, staged launch, relocation and package verification; Linux plain, ThreadSanitizer, ASan/UBSan and MP3 fixture checks also passed.

## v0.1.7 — AutoMix crossfader handoff repair

**Published regular Windows x64 release on 29 December 2026.** Release tag `v0.1.7` points to main commit [56a5990](https://github.com/hstarbuck/Choom-mix-deck/commit/56a5990a409b684b86c540d0f4c9677503656bbb). The release is not a pre-release.

### Fixed
- AutoMix STOP, TAKE OVER and end-of-crate release preserve the user's A/B deck assignments instead of rewriting them to THRU.
- The handoff restores the physical crossfader position to reproduce the live AutoMix envelope balance for the selected curve, including reversed assignments and reverse mode.
- Direct crossfader takeover preserves the position chosen by the user and compensates channel-strip gain for actual routing.
- Direct channel-fader gestures and mixer curve/assignment changes preserve the user's changed control and compensate the remaining manual gain.
- Manual gain smoothers are primed to the routed handoff gain to avoid a block-level jump.

### Regression coverage
- Tests call the actual `AudioEngine::releaseAutoMixToManual` function used by the application.
- Coverage includes normal and reversed A/B assignments, linear crossfader curve, direct crossfader takeover, preserved routing and compensated strip gains.

### Verification and package
- PR #24 merged as [7e5b875](https://github.com/hstarbuck/Choom-mix-deck/commit/7e5b875e595772dbc5db9ddf203b331a0589bd00).
- Exact PR-head [CI run #629](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52487131292) passed Windows and Linux checks.
- Release-preparation PR #25 merged in [commit 56a5990](https://github.com/hstarbuck/Choom-mix-deck/commit/56a5990a409b684b86c540d0f4c9677503656bbb).
- Tag-triggered [release workflow run #633](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52490932472) completed successfully.
- Published [Windows x64 ZIP](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.7/CHOOM-MIX-DECK-Windows-x64-v0.1.7.zip): 45,745,902 bytes; SHA-256 `85c1a41507cc5ec7c1a12b91eeb00965261e60241c080c739f9162a76011a8e6`.
- Published checksum sidecar: [CHOOM-MIX-DECK-Windows-x64-v0.1.7.zip.sha256](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.7/CHOOM-MIX-DECK-Windows-x64-v0.1.7.zip.sha256).

CI confirms the tagged source built, passed its automated checks and was packaged. It does not replace a live manual crossfader/AutoMix test on the user's audio hardware.

## v0.1.6 — AutoMix continuity and deck safety

**Published regular Windows x64 release on 29 December 2026.** This release added the initial manual gain handoff and deck/paged-audio safety changes. Its handoff also rewrote both deck assignments to THRU, which left the physical crossfader ineffective after AutoMix release. **That regression is corrected in v0.1.7; use v0.1.7 or later for normal physical crossfader control after AutoMix.**

- AutoMix release transferred the live envelope gains into manual channel strips.
- Headphone level, headphone cue/master mix and PFL cue changes no longer triggered AutoMix manual takeover.
- Generation-tagged envelope completion prevented stale audio-thread completion from marking a newer transition complete.
- Manual track loading refused to replace a playing deck; automatic loading selected a non-playing deck or reported when both decks were occupied/loading.
- Repeated requests for an already queued paged-audio cache page no longer woke the decoder scheduler.
- PR #22 merged at [c55c2b0](https://github.com/hstarbuck/Choom-mix-deck/commit/c55c2b069e3417cb5d99f313ff4a440635d494f3). PR #23 release preparation merged in [commit 3105aed](https://github.com/hstarbuck/Choom-mix-deck/commit/3105aed4d2a7c3f03f07a0d1adaa80d1abeca0e9).
- CI [run #622](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52488515930) passed Windows and Linux checks.
- Published [v0.1.6 release](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.6).

# Changelog

## v0.1.5 — 5.1 / 7.1 surround output

**Published regular Windows x64 release (not a pre-release) on 29 December 2026.** This release builds on the v0.1.4 reliability baseline and adds configurable multichannel speaker-fill output.

### Surround audio

- Adds selectable Stereo, 5.1 speaker-fill and 7.1 speaker-fill master layouts.
- Routes the stereo programme to front left/right, centre, filtered LFE, back left/right and side left/right outputs.
- Negotiates multichannel output configurations up to 16 active channels, preserving spare output pairs for separate headphones where supported.
- Persists the selected master layout and exposes active output count and routing readiness in Audio Settings.
- Safely handles null/inactive output slots and falls back to stereo when the required leading channels are not available.
- Keeps the audio callback allocation-free and lock-free for the surround matrix.
- Adds synthetic speaker-map, eight-channel engine-output, sparse-channel fallback and mono fallback regression coverage.

### Verification and scope

- Post-merge mainline [CI run #52447920339](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52447920339) passed Windows Release build, application version check, application self-test, real-window UI smoke, MSVC policy/scanner tests, generated-MP3 fixtures, staged-package launch, relocation and package finalisation/upload.
- The same run passed Linux standalone tests in plain, ThreadSanitizer and AddressSanitizer/UndefinedBehaviorSanitizer configurations, plus generated-MP3 fixtures.
- Published Windows ZIP: [CHOOM-MIX-DECK-Windows-x64-v0.1.5.zip](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.5/CHOOM-MIX-DECK-Windows-x64-v0.1.5.zip), 45,742,303 bytes; SHA-256: `aa7360e086dc32c49f584944e8305fa708548d13ecf2951abb195ac8e9407ea2`.
- GitHub release: [CHOOM MIX DECK v0.1.5](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.5).
- Maintainer manual playback testing has confirmed surround output on the target setup. Physical 7.1 speaker playback is not claimed unless tested on a genuine 7.1 device.
- The implementation is stereo-to-speaker-fill, not discrete multichannel source playback. See [docs/SURROUND_AUDIO.md](docs/SURROUND_AUDIO.md) and [docs/KNOWN_LIMITATIONS.md](docs/KNOWN_LIMITATIONS.md).


## v0.1.4 — earned reliability patch

**Published regular Windows x64 release (not a pre-release) on 28 December 2026.** This reliability patch hardens the first regular CHOOM release without changing the established two-deck playback or AutoMix architecture.

### Reliability fixes

- Uses one shared resident/paged analysis path for deck loading and Library re-analysis. Paged tracks are analysed from their decoded backing file using a bounded 240-second window and decode-budget reservation.
- Adds a forced-paged regression for Library BPM/key analysis.
- Restores the pre-brake motor state on brake release, so releasing Brake on a stopped deck does not start playback.
- Separates tempo-only sync from full tempo-and-beat sync.
- Makes right-click removal respect the current multi-selection, ask for confirmation and preserve source audio files.
- Prevents failed BPM analysis from overwriting a manual or previously valid BPM/grid; independent valid key results can still be stored.
- Adds mono-only master output downmixing.
- Corrects the stale v0.1.3 README download, version, feature and FFmpeg licensing information.
- Removes completed one-off source-archive workflow and stale root-level v0.1.1 checksum file; simplifies a redundant shortcut expression.

### Regression coverage

- Forced-paged 124 BPM file analysis through the shared analysis function.
- Stopped-deck and playing-deck Brake press/release behaviour.
- Tempo-only versus full Sync action semantics.
- Invalid BPM analysis preserving manual BPM and grid.
- Mono-only output integration.

### Verification

- Exact candidate head `8fb47e1ccca407293e12983c0702928dd100e74d` passed [CI run #52246922710](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52246922710): Windows Release build, application self-tests, real-window UI smoke, MSVC policy/scanner, MP3 fixtures, staged-package launch/relocation and package finalisation; Linux plain, TSan, ASan/UBSan and MP3 fixtures also passed.
- Merged to main as [commit 10eb9b1](https://github.com/hstarbuck/Choom-mix-deck/commit/10eb9b1eb76ccffdb3e09012286e3e688310649c). Post-merge main CI run [#52248373397](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52248373397) is the release-candidate confirmation run.
- Published Windows ZIP: [CHOOM-MIX-DECK-Windows-x64-v0.1.4.zip](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.4/CHOOM-MIX-DECK-Windows-x64-v0.1.4.zip), 45,739,875 bytes; SHA-256: `0b1baa58b1a94d6b1b7e59b42a23303fa841799c4112a7cb6d917005c8e7674e`.
- GitHub release: [CHOOM MIX DECK v0.1.4](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.4).

## v0.1.3 — 2026-12-28

**Published regular Windows x64 release (not a pre-release).** This release brings the current AutoMix development line and Library workflow improvements onto the mainline.

### AutoMix

- Adds the two-deck AutoMix performance tile and crate-driven track progression.
- Queues the next track on the available deck and automates the transition between outgoing and incoming tracks.
- Keeps each track at its own BPM; AutoMix does not automatically alter deck pitch to force tempo matching.
- Fits transition timing to short incoming-track runway so short tracks can still be handed off safely.
- Adds regression coverage for AutoMix sequencing, asynchronous deck loading, audio automation and short-track handoff.

### Library

- Adds multi-selection, Select All, Clear and Remove Selected for the visible Library list.
- Preserves selected tracks when right-clicking an already-selected row.
- Preserves selection by track identity across refreshes and sorting.
- Removes selected tracks from CHOOM's library, crate membership and recent history without deleting the source audio files.
- Adds persistence and source-file-preservation regression coverage.

### CHOOM field

- Adds the Native Living Field view as an experimental, more exploratory way to navigate the music collection.

### Verification

- The tag-triggered [CI run #52241987822](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52241987822) passed both Windows and Linux jobs against the exact v0.1.3 tag commit.
- Windows native application self-test: **200 passed, 0 failed**; real-window UI smoke, staged-package launch, relocation, dependency checks and ZIP integrity checks passed. MSVC policy/scanner: **67 checks, 0 failed**; MP3 fixtures: **11, 0 failed**.
- Linux policy/scanner: **67 checks, 0 failed** in plain, ThreadSanitizer and AddressSanitizer/UndefinedBehaviorSanitizer builds; MP3 fixtures: **11, 0 failed**.
- Published Windows ZIP: [CHOOM-MIX-DECK-Windows-x64-v0.1.3.zip](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.3/CHOOM-MIX-DECK-Windows-x64-v0.1.3.zip), 45,660,942 bytes; GitHub asset SHA-256: `a65b16f85add8753e2a8fde41a5d3d0e057b6844e6cdc37baa6ba42a613c8e1a`.
- The Windows package contains FFmpeg 9.1 as a separate executable plus its licence/notice material under `licenses/ffmpeg/` and `THIRD_PARTY_NOTICES.txt`. The bundled FFmpeg build uses GPLv3-enabled configuration; review those notices and applicable GPL obligations before redistributing the package.
- Maintainer playback tests reported stable AutoMix progression through a large crate. This is valuable manual evidence, not a guarantee for every audio device or source file.

Notable changes to CHOOM MIX DECK are recorded here. This file captures published release history and significant changes made after a published release; it is not a substitute for the current [known limitations and verification status](docs/KNOWN_LIMITATIONS.md).

## Post-v0.1.2 mainline reliability audit — 2026-12-21

These changes were merged to main by [PR #5](https://github.com/hstarbuck/Choom-mix-deck/pull/5), merge commit [dcbbbf8](https://github.com/hstarbuck/Choom-mix-deck/commit/dcbbbf8b564724ed9779a11011bf414b96d79f4a). They are source changes, not a separately published release.

### Reliability and responsiveness

- Loop state is cleared on declicked/user-directed jumps outside the active range; internal no-declick operations retain loop state.
- Existing half/double-time BPM SYNC folding was retained; no duplicate implementation was introduced.
- Waiting for the serialised FFmpeg fallback slot is cancellable, polling instead of blocking in a critical-section lock.
- The FFmpeg executable version probe observes cancellation during its bounded wait.
- Shutdown explicitly invalidates deck/library background producers, drains shared decode/import work while owners and the AudioFormatManager remain alive, then destroys those owners and drains waveform work.
- Prepared folder imports are committed to the message thread in batches of 48, report progress and save once after the final batch.
- The cold-page self-test pauses page workers deterministically and restores allocation tracking/resumes workers through an RAII guard.
- Removed an unused ChildProcess placeholder from DeckController::loadFile.

### Verification

- Pre-merge [CI run #285](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50916466493) passed both Windows and Linux jobs on implementation head 469033958c54cb72b244d896793ce275604ac0ce.
- Linux logs recorded policy/scanner 67/0, ThreadSanitizer 67/0, AddressSanitizer/UndefinedBehaviorSanitizer 67/0, and FFmpeg fixtures 11/11.
- The merge-triggered post-merge main run [#286](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50925190460) passed both Windows and Linux jobs. Windows application self-test: 164/0; standalone policy/scanner: 67/0; MP3 fixtures: 11/0. Linux policy/scanner: 67/0 in plain, TSan and ASan/UBSan builds; MP3 fixtures: 11/0. The CI-generated v0.1.2 ZIP SHA-256 was 12D5645B4244A58244F1C1B5535239F5B53FCA9A62504CDC1AF165338D9B0F33. The artifact is not a published release asset.
- No DSP changes, version bump, tag or release asset were part of PR #5.

## v0.1.2 — 2026-12-18

**Published Windows x64 preview release.** This version introduces the first interactive CHOOM workspace system while preserving the existing deck, transport and audio-engine instances during layout changes. The v0.1.2 tag points to commit [2d2d05c](https://github.com/hstarbuck/Choom-mix-deck/commit/2d2d05ce3e0776a939a4ba2f19effff9f0af51e6). Later reliability changes merged to main by PR #5 are not part of this fixed release snapshot.

### Workspace

- Replaced the fixed panel arrangement with independently hosted Deck A, Deck B, Waveform A/B, Overview A/B, Mixer, Effects and Library/Wall panels.
- Panels can be moved independently using their title strips; panel content remains available for normal controls and interaction.
- Added independent resizing with a dedicated resize grip and minimum dimensions.
- Added z-order raising and double-click collapse/restore.
- Added optional multi-panel selection and group movement using Ctrl-click on title strips. Panels remain independent unless the user chooses to move a selected group.
- Workspace hosts borrow the existing content components; MainComponent retains their lifetime ownership. Moving and grouping panels does not recreate the deck or audio components.
- CHOOM-WALL remains a mode inside Library/Wall; it is not yet a separately placeable panel.

### Workspace limitations

- Panel geometry and group selection are session-only; saved workspace layouts are not implemented yet.
- Edge/corner snapping and the full dock/split layout model are not implemented yet.
- Dedicated panel visibility controls, keyboard layout commands and monitor/DPI-aware layout restoration remain future work.
- This is the first working workspace foundation, not the completion of the hybrid workspace roadmap.

### Verification

- The versioned v0.1.2 candidate passed both Windows and Linux CI in [run #258](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50191150766) at commit [4551248](https://github.com/hstarbuck/Choom-mix-deck/commit/455124868bb3025b389485c016f6cfff2491483b). The Windows job built and packaged the application; Linux standalone tests passed.
- Manual Windows testing by the maintainer confirmed that playback continues while panels and selected groups are moved, panel movement is initiated from the title strip rather than the content area, and grouping behaves as intended.
- The v0.1.2 release tag points to [2d2d05c](https://github.com/hstarbuck/Choom-mix-deck/commit/2d2d05ce3e0776a939a4ba2f19effff9f0af51e6). The later reliability audit was merged to main at [dcbbbf8](https://github.com/hstarbuck/Choom-mix-deck/commit/dcbbbf8b564724ed9779a11011bf414b96d79f4a) and is not included in the v0.1.2 ZIP.
- Release-tagged CI run [#259](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50193236064) passed Windows and Linux jobs. The published [v0.1.2 Windows ZIP](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.2/CHOOM-MIX-DECK-Windows-x64-v0.1.2.zip) is 45,684,764 bytes; SHA-256: 80a4f2d7283ead9f8252291c7d39efec3051d5ac412639ef76a9dbc154cf8a09. As with previous previews, CI does not certify physical audio hardware, all device configurations, or every real-world audio file.

## v0.1.1 — 2026-12-16

Windows x64 preview release. This release collects the post-v0.1.0 reliability, long-track audio, waveform and resource-management work described below.

### Library recovery and save integrity

- Malformed library.xml is copied to a timestamped backup before recovery. If that backup cannot be created, saving is blocked so the damaged original is not overwritten.
- XML is written to a temporary sibling file, flushed and checked for stream errors, then replaced using JUCE's platform file-replacement operation.
- If writing or replacement fails, the existing library remains in place and the dirty state is retained so a later save can retry.
- Regression tests cover corrupt XML backup and failed-replacement preservation/retry.

### Recording integrity

- An audio-device restart at a different sample rate stops the active recording rather than continuing to write into a WAV with the wrong rate.
- Elapsed duration remains based on the recording's original sample rate.
- Failed writer-buffer submissions are counted and excluded from the accepted-frame duration.
- The audio thread rechecks recording state after writer-lock contention so normal shutdown is not reported as a dropout.
- Regression tests cover sample-rate changes and a deliberately constrained writer queue.

### Jog-wheel concurrency

- Jog touch state is protected against concurrent mouse, MIDI and automatic-scratch input. These are tracked as independent touch owners, so one source releasing cannot cancel another source's touch.
- Per-deck MIDI jog timing state is synchronised between MIDI callbacks and the UI timer. Automatic touch expiry is refreshed by scratch movement, not unrelated pitch-bend input.
- Regression coverage exercises concurrent touch/scratch activity and independent touch-source ownership. Physical MIDI controller timing and latency still require hardware validation.

### Application settings persistence

- Application state is written through a temporary sibling XML file and replaces the previous state only after a successful write/flush.
- An atomic state revision tracks changes that occur during a save; a successful save only acknowledges the revision it captured, leaving later changes dirty for retry.
- Failed saves remain dirty and are retried by the timer. Shutdown ordering removes the audio callback and saves state before closing the device manager.
- Regression coverage verifies successful XML round-trip and preservation of an existing file when replacement fails.

### Reverb wet/dry mix

- Reverb now renders a wet-only signal and crossfades it against the dry input, matching the wet/dry semantics used by the other effects instead of adding the wet signal on top of the dry signal.
- The mix ramp is applied per sample, preserving smooth automation within an audio block.
- Regression coverage checks dry-only, wet-only, midpoint crossfade and reverb-tail reset behaviour.

### MIDI sequencer boundary

- Added an intentionally inert MidiSequencer scaffold. Starting it returns NotImplemented; it remains stopped and is not connected to the UI or action registry.
- The scaffold documents implementation constraints for audio-thread safety, deterministic note-off/panic handling, transport timing, MIDI output ownership and pattern validation/persistence.
- This is architectural groundwork only; a functioning MIDI sequencer is not implemented.

### Verification

- **Release-tagged CI run [#233](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49709262876)** passed on tag v0.1.1, commit [45a143c](https://github.com/hstarbuck/Choom-mix-deck/commit/45a143cb85432b1bfd874285d82eaa094f7b6ea2). Both windows and linux-standalone jobs completed successfully.
- **Windows verification:** MSVC Release application build, canonical version check, genuine FFmpeg executable validation, application self-test, real-window UI smoke, standalone policy/scanner tests, generated-MP3 fixture suite, dependency verification, staged-package launch, relocation with spaces/restricted PATH, ZIP finalisation and artifact upload all passed.
- **Linux verification:** standalone plain, ThreadSanitizer, AddressSanitizer/UndefinedBehaviorSanitizer and generated-MP3 fixture tests passed. This job does not build or launch the JUCE desktop application on Linux.
- **Published Windows package:** [download the v0.1.1 ZIP](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.1/CHOOM-MIX-DECK-Windows-x64-v0.1.1-233-45a143cb85432b1bfd874285d82eaa094f7b6ea2.zip). Size: 45,576,437 bytes. SHA-256: be9c962aa723233f9aa0fc28a28bf3efd79ae0b09a6f2b0e5aa5525868921716. The v0.1.1 package checksum is recorded in the [v0.1.1 GitHub release assets](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.1).
- The ZIP is an unsigned Windows x64 preview package, not a signed installer. CI validates build, self-test, UI smoke, fixtures, staging, launch and relocation; it does not certify physical audio hardware or prove every real-world MP3 decodes correctly.
- The Linux job is a standalone decoder/policy and fixture test path; it does not build or run the JUCE desktop application.

## v0.1.0 — 2026-12-13

First published Windows x64 preview release.

- Release tag: [v0.1.0](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.0).
- Tagged source commit: [7bd1631](https://github.com/hstarbuck/Choom-mix-deck/commit/7bd163102b69fc384f5348db9206fbf10db771b4).
- Tag-triggered Windows build/package and Linux standalone test run: [CI run #23](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49076086377) — passed.
- Published asset: CHOOM-MIX-DECK-Windows-x64-v0.1.0.zip.
- SHA-256: 4234f3e74eea35047796771ced5358b125fd7e9328033ac92fcec25b8a977c24.
- The Windows ZIP includes the application, its runtime dependencies and a separate FFmpeg 9.1 executable. The bundled FFmpeg build uses --enable-gpl and --enable-version3 and is distributed under GPLv3 terms; notices are included in the package.

The release is an early-development preview, not a claim of exhaustive hardware compatibility or production maturity.
