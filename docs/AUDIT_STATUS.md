# CHOOM MIX DECK — engineering and release status

**Current source version:** `0.1.8` (root `VERSION` file).  
**Latest published release:** [v0.1.8 Windows x64](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.8), published 29 December 2026 as a regular release.  
**v0.1.8 tag target:** [c03421f65c97db11197e5fb74b56d301e71e38f5](https://github.com/hstarbuck/Choom-mix-deck/commit/c03421f65c97db11197e5fb74b56d301e71e38f5), verified from the Git tag ref. The release API target_commitish metadata reports ae308703; it is not the resolved tag target.  
**Release workflow:** [run #52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598), completed successfully.  
**Windows package:** 45,752,058 bytes; SHA-256 `ca4c2bb1762b8bbbbd4a9212d89f3c43ab3c7e53f211c10f91da940882447cca`.

## Historical release: v0.1.7 AutoMix crossfader handoff

PR #24 ([crossfader handoff repair](https://github.com/hstarbuck/Choom-mix-deck/pull/24)) merged to main as [7e5b875](https://github.com/hstarbuck/Choom-mix-deck/commit/7e5b875e595772dbc5db9ddf203b331a0589bd00). Release-preparation PR #25 merged as commit [56a5990](https://github.com/hstarbuck/Choom-mix-deck/commit/56a5990a409b684b86c540d0f4c9677503656bbb).

The v0.1.6 release handoff set both deck assignments to THRU. This retained programme gain but left the physical crossfader ineffective after AutoMix released control. v0.1.7 corrects the regression:

- AutoMix STOP, TAKE OVER and end-of-crate release preserve the user's A/B deck assignments.
- The handoff restores the physical crossfader position to reproduce the live AutoMix envelope ratio for the selected crossfader curve, including reversed assignments and reverse mode.
- A direct crossfader gesture preserves the user's requested position and compensates strip gain for the actual routing.
- Direct channel-fader gestures and curve/assignment changes preserve the changed control and compensate the remaining manual gain.
- Manual channel-strip smoothers are primed to the resulting routed gain to avoid a handoff jump.
- Tests invoke the same `AudioEngine::releaseAutoMixToManual` function used by the application, rather than reproducing the handoff in a test-only copy.

Exact PR-head [CI run #629](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52487131292) passed Windows and Linux checks. Tag-triggered release workflow [#633](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52490932472) completed successfully and published both the Windows ZIP and checksum sidecar.

Automated tests validate the handoff logic and release package. They do not replace a live physical crossfader test during AutoMix on the user's audio device. Do not claim that manual hardware acceptance has occurred until it is reported.

## Current release: v0.1.8 workspace, AutoMix handoff and drag/drop

PR #27 ([workspace persistence, AutoMix crossfader continuity and track drag/drop](https://github.com/hstarbuck/Choom-mix-deck/pull/27)) merged to main at [95e6b34](https://github.com/hstarbuck/Choom-mix-deck/commit/95e6b3453873130057b8d3f4d8c38c74f565face). Release-preparation PR #28 merged at [c03421f](https://github.com/hstarbuck/Choom-mix-deck/commit/c03421f65c97db11197e5fb74b56d301e71e38f5), and the regular v0.1.8 release was published successfully.

- All ten panel bounds, collapsed state and expanded height are persisted in versioned application state. Switching between main CHOOM and Living Field no longer rebuilds the default panel layout; window resize clamps free-placed panels back into view.
- The physical crossfader no longer moves to an automatically solved endpoint when AutoMix releases control. The current routed gain becomes the unity reference at handoff, preserving programme level at the slider's existing position; the crossfader remains live for manual fades. Routing/curve/slope/reverse changes restore normal manual routing.
- A shared drag payload connects Library table multi-selection, Living Field tiles, AutoMix queue rows and deck title strips. AutoMix queue insertion/reordering persists to the selected crate; decks accept Library/AutoMix payloads and external audio files.
- Exact PR-head [CI run #52501227074](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52501227074) passed Windows application build, self-tests (including audio-level continuity), real-window UI smoke, scanner, MP3 fixtures, staging, launch, relocation and package checks.
- Tag-triggered mainline [release workflow #52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598) passed Windows and Linux verification and published the regular v0.1.8 release.
- Published Windows ZIP: 45,752,058 bytes; SHA-256 `ca4c2bb1762b8bbbbd4a9212d89f3c43ab3c7e53f211c10f91da940882447cca`.
- Automated UI smoke does not simulate mouse-driven drag/drop. Manual pointer interaction and live crossfader/AutoMix listening remain acceptance checks.

## Recent release lineage

| Version | Date | Scope |
|---|---|---|
| [v0.1.8](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.8) | 29 Dec 2026 | Persistent workspace, anchored AutoMix crossfader handoff and track drag/drop |
| [v0.1.7](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.7) | 29 Dec 2026 | AutoMix-to-manual crossfader handoff repair |
| [v0.1.6](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.6) | 29 Dec 2026 | AutoMix continuity and deck loading/paged-audio safety; crossfader regression corrected in v0.1.7 |
| [v0.1.5](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.5) | 29 Dec 2026 | Stereo, 5.1 and 7.1 speaker-fill output |
| [v0.1.4](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.4) | 28 Dec 2026 | Reliability patch: shared resident/paged analysis, Brake restoration, Sync separation and Library removal safeguards |
| [v0.1.3](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.3) | 28 Dec 2026 | AutoMix, Library multi-selection and Native Living Field |
| [v0.1.2](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.2) | 18 Dec 2026 | Movable/resizable workspace foundation |

## Implemented architecture and resource bounds

| Area | Current implementation | Bound / qualification |
|---|---|---|
| Track storage | Resident source for smaller tracks; paged source for large decoded PCM or JUCE int-frame overflow | Large tracks do not require whole-track stereo-float PCM residency |
| Paged audio | 16,384 stereo frames per page; 32 slots per source | 4 MiB per source |
| Page scheduling | Process-wide AudioPageManager; two workers; round-robin service | Up to four source contexts; 16 MiB aggregate decoded-page cache |
| Reader lifetime | One active decoder lane per source; unregister and drain claimed work before destruction | Protects source teardown from active worker use |
| Real-time path | Four-sample reads from published pages; atomics and bounded request enqueue | No decode, file I/O, allocation, mutex wait or worker join in audio callback |
| Waveform | 32-frame base peaks plus 2x coarser levels | Fine extrema retained; coarse band magnitudes use max-child aggregation |
| Background work | Two load/analysis workers, one waveform worker, two page workers | Five application-level workers shared across both decks |
| Admission budget | Reservations for source storage, waveform estimate and declared scratch | 25% physical RAM, clamped to 256–3,000 decimal MB; 1,500 MB fallback; override via `CHOOM_DECODE_BUDGET_MB`; not a total process-RAM cap |

The page manager uses fixed source quotas; it does not dynamically borrow unused slots or deduplicate separate sources that reference the same file. Codec-internal allocations, UI/library state, artwork, OS caches and temporary FFmpeg recovery WAV files are outside the decode-budget accounting.

## MP3 compatibility and recovery

The loader compares the MP3 reader's declared length with an independent MPEG-frame scan. A materially overstated duration is rejected before the paged source is activated. MP3 loading can then use FFmpeg recovery to a temporary WAV; the recovered backing file remains for the lifetime of the owning TrackData and is cleaned up with it. A 50-minute stereo 44.1 kHz 32-bit-float WAV requires approximately 529,200,000 bytes (about 505 MiB) for audio data, excluding filesystem overhead. This disk use is separate from the in-memory decode budget.

The synthetic regression creates a 50-minute MP3 with deliberately inconsistent Xing/Info duration metadata, forces the paged path, verifies FFmpeg recovery and indexes the recovered waveform through the end of the track. This does not establish universal codec parity or prove every real-world file is intact.

## Workspace status

The v0.1.2 workspace foundation remains in the current application. Deck A/B, Waveform A/B, Overview A/B, Mixer, Effects and Library/Wall content can be moved from title strips, resized, collapsed/restored and optionally moved as a selected group. Existing content components are hosted rather than recreated, so playback continues during layout changes.

Workspace geometry, collapsed state and expanded height are persisted across restarts and Field/main switching. Docking/split trees, edge/corner snapping, dedicated visibility controls, keyboard layout commands, monitor/DPI-aware restoration and a standalone Wall panel are not implemented. Wall remains a mode within Library/Wall.

## Audio output status

Stereo, 5.1 speaker-fill and 7.1 speaker-fill master layouts are implemented. The first eight outputs map to front L/R, centre, LFE, back L/R and side L/R. Additional channels can provide a separate headphone pair where the device exposes spare outputs. Missing required leading channels result in stereo fallback.

The maintainer reported successful 5.1 surround playback on a Sound Blaster X3 with Logitech 5.1 speakers. No separate physical 7.1 hardware validation is recorded. Speaker fill expands a stereo programme; it is not discrete 5.1/7.1 source playback. See [SURROUND_AUDIO.md](SURROUND_AUDIO.md).

## CI and verification boundary

The current workflow is [mp3-compat-ci.yml](../.github/workflows/mp3-compat-ci.yml).

- Windows CI builds the JUCE desktop application with MSVC, checks the canonical version and FFmpeg executable, runs the application self-test and UI smoke, runs standalone policy/scanner and generated-MP3 fixture tests, then validates staged-package launch, relocation and ZIP integrity.
- Linux CI runs standalone decoder/policy tests in plain, ThreadSanitizer and AddressSanitizer/UndefinedBehaviorSanitizer configurations plus generated-MP3 fixtures. It does not build or launch the JUCE desktop application.
- UI smoke verifies window/component launch, not full mouse-driven interaction or physical audio/MIDI hardware.
- CI results apply to the exact commit tested. A successful older run is not evidence for a later branch head.

## Remaining verification and product limits

- Physical crossfader/AutoMix handoff listening on the user's audio device remains a manual acceptance check for v0.1.8.
- Audio-device callback stability, latency and dropout behaviour need broader hardware testing.
- Individual MIDI controller mappings and device encodings need physical-device coverage.
- Long-file random-seek parity across WAV, AIFF, FLAC, OGG and MP3, including damaged/VBR inputs, is not comprehensively verified.
- Four-source page-manager saturation, worker starvation, repeated replacement and low-memory/low-disk recovery need dedicated stress testing.
- Paged tracks are activated after opening-page priming; later pages decode on demand and can still fail.
- BPM, beat-grid, downbeat and key estimates are heuristic; verify them against the track.
- Extreme scratch speeds can alias because there is no dedicated anti-alias filter.
- SYNC is one-shot tempo matching and beat alignment, not continuous phase lock.
- Key-lock/time-stretching, slip mode, sampler, stems, streaming services and cloud sync are not implemented.
- A signed installer is not published.

Historical audit evidence is retained in [MP3_COMPAT_AUDIT.md](MP3_COMPAT_AUDIT.md) and the release-by-release [CHANGELOG.md](../CHANGELOG.md). Those records describe their original commit/release scope and should not be read as current release status.


## Maintainer operations and definitions

The release procedure, repository administration snapshot, provenance rules and definitions of source version, tag target, release asset, CI evidence and manual acceptance are maintained in [MAINTAINER_GUIDE.md](MAINTAINER_GUIDE.md). Use it as the operational reference; this page remains the current engineering snapshot.
