# Changelog

Notable changes to CHOOM MIX DECK are recorded here. This file records published release history and significant mainline changes; current capability and verification boundaries are maintained in [docs/KNOWN_LIMITATIONS.md](docs/KNOWN_LIMITATIONS.md).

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

## v0.1.5 — 5.1 / 7.1 speaker-fill output

**Published regular Windows x64 release on 29 December 2026.**

- Adds Stereo, 5.1 speaker-fill and 7.1 speaker-fill master layouts.
- Negotiates multichannel output configurations up to 16 channels and preserves spare output pairs for separate headphones where supported.
- Routes stereo programme audio to front L/R, reduced centre, low-passed LFE, attenuated back L/R and side L/R feeds.
- Persists the selected layout, reports output readiness, handles inactive/null output slots and falls back to stereo when required channels are unavailable.
- Adds speaker-map, eight-channel output, sparse-channel and mono-fallback regression coverage.
- Published [v0.1.5 release](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.5). The 5.1 output was manually confirmed on the maintainer's Sound Blaster X3 / Logitech 5.1 setup. A separate physical 7.1 setup has not been validated.

This is stereo-to-speaker-fill, not discrete multichannel source playback.

## v0.1.4 — reliability patch

**Published regular Windows x64 release on 28 December 2026.**

- Shares safe analysis between resident and paged tracks.
- Corrects Brake-state restoration.
- Separates tempo-only SYNC from beat alignment.
- Adds multi-selection-aware, confirmed Library context removal without deleting source audio files.
- Preserves manual BPM/grid values after failed analysis and adds mono-only master downmix behaviour.
- Published [v0.1.4 release](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.4).

## v0.1.3 — AutoMix and Library workflow

**Published regular Windows x64 release on 28 December 2026.**

- Promotes crate-driven, two-deck AutoMix with separate OUT/IN transitions; tracks retain their native BPM and AutoMix does not automatically pitch-match tracks.
- Adds Library multi-selection, Select All, Clear and Remove Selected. Removing tracks from CHOOM does not delete source audio files.
- Adds the experimental Native Living Field collection view.
- Published [v0.1.3 release](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.3).

## v0.1.2 — movable workspace foundation

**Published Windows x64 release on 18 December 2026.**

- Adds independently movable, resizable and collapsible Deck A/B, Waveform A/B, Overview A/B, Mixer, Effects and Library/Wall panels.
- Adds Ctrl-click multi-panel selection and group movement.
- Existing content components are hosted rather than recreated during layout changes, preserving playback.
- Workspace geometry is session-only; saved layouts, docking, snapping, keyboard layout commands and monitor/DPI restoration remain unimplemented.

## v0.1.1 — reliability and long-track foundation

**Published Windows x64 release on 16 December 2026.**

- Improves library recovery/save integrity, recording integrity, jog-wheel concurrency and settings persistence.
- Corrects reverb wet/dry behaviour.
- Adds an intentionally inert MIDI sequencer scaffold; a functioning MIDI sequencer is not implemented.

## v0.1.0 — first public preview

**Published Windows x64 release on 13 December 2026.** Introduced the first public CHOOM MIX DECK Windows preview.
