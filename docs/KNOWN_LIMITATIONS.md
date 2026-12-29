# Known limitations and verification status

This is the canonical record of current CHOOM behaviour, verification evidence and remaining limits. The latest release and change history are in [CHANGELOG.md](../CHANGELOG.md); the current engineering/release summary is in [AUDIT_STATUS.md](AUDIT_STATUS.md).

## Current version and release

- Root `VERSION` declares **0.1.8**; the latest published regular release is [v0.1.8](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.8), published 29 December 2026.
- Release source: [main commit c03421f](https://github.com/hstarbuck/Choom-mix-deck/commit/c03421f65c97db11197e5fb74b56d301e71e38f5); release workflow [#52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598) passed.
- Windows ZIP: 45,752,063 bytes; SHA-256 `fab9c19980b148eebfd9e2cab107a6f33cbdb29f13d9bcb8bc5149af0d17d649`.
- Latest published regular Windows x64 release: [v0.1.7](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.7), published 29 December 2026.
- Source commit: [56a5990a409b684b86c540d0f4c9677503656bbb](https://github.com/hstarbuck/Choom-mix-deck/commit/56a5990a409b684b86c540d0f4c9677503656bbb).
- Release workflow [#633](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52490932472) completed successfully.
- Windows ZIP: 45,745,902 bytes; SHA-256 `85c1a41507cc5ec7c1a12b91eeb00965261e60241c080c739f9162a76011a8e6`. The package is an unsigned ZIP, not an installer.
- The published v0.1.7 release corrects the A/B-to-THRU routing regression introduced by v0.1.6.
- The published v0.1.8 release preserves the physical crossfader position at AutoMix release and normalises each deck against its current routed gain, so programme level remains continuous at that position. The crossfader remains live for manual fades; changes to assignment, curve, slope or reverse restore standard manual routing.

## AutoMix and mixer handoff

- AutoMix sequences crate tracks across the two existing decks. It follows analysed beat grids and selected OUT/IN bar counts; it does not perform continuous beatmatching or time-stretching.
- Tracks retain their native BPM; AutoMix does not automatically pitch-match them.
- v0.1.7 corrected the deck-assignment regression. The v0.1.8 mainline handoff keeps the performer's physical crossfader at its existing position, using the current routed gain as a unity reference for each deck. This preserves programme level at the handoff point without moving the slider.
- The crossfader remains active after release: moving it toward the opposite side fades the programme deck. Changes to assignment, curve, slope or reverse reset the handoff reference to ordinary manual routing.
- The actual `AudioEngine::releaseAutoMixToManual` function is exercised by regression tests, including an offline audio-level comparison across release. Exact PR-head CI [#52501227074](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52501227074) passed the Windows application self-test and package checks. Mainline release workflow [#52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598) passed Windows and Linux checks and published v0.1.8.
- Automated checks do not replace live physical mixer testing. A real-device test of AutoMix STOP/TAKE OVER, crossfader movement and audible continuity remains manual acceptance work.

## Audio output

- Stereo, 5.1 speaker-fill and 7.1 speaker-fill master layouts are available under **Settings → Audio**.
- Outputs 1–8 map to front left/right, centre, LFE, back left/right and side left/right. 5.1 uses the first six outputs; 7.1 uses all eight.
- The front pair carries the original stereo mix, centre receives a reduced mono sum, LFE receives a low-passed mono feed, and rear/side pairs receive attenuated left/right ambience.
- Additional output channels can provide a separate headphone pair where the device exposes spare channels. Missing required leading channels safely falls back to stereo.
- This is stereo-to-speaker-fill, not discrete 5.1/7.1 source playback.
- Maintainer manual playback confirmed 5.1 output on a Sound Blaster X3 with Logitech 5.1 speakers. A separate physical 7.1 setup has not been validated. CI can test the synthetic channel map but cannot verify physical wiring or channel order.

## Verification scope

| Area | Verified | Boundary |
|---|---|---|
| v0.1.7 release | Tag-triggered Windows/Linux workflow completed; ZIP and checksum sidecar published | Does not replace physical crossfader/AutoMix acceptance |
| Windows application | MSVC Release build, application self-test, real-window UI smoke, standalone policy/scanner, MP3 fixtures, staged launch, relocation and ZIP integrity | UI smoke is not a complete interactive or hardware test |
| Linux | Standalone decoder/policy tests in plain, ThreadSanitizer and AddressSanitizer/UndefinedBehaviorSanitizer builds, plus MP3 fixtures | Linux CI does not build or launch the JUCE desktop application |
| 5.1 / 7.1 | Speaker-map, eight-channel engine-output, sparse/null-channel and mono-fallback synthetic tests | 5.1 hardware playback reported successful; no physical 7.1 validation recorded |
| Long-track playback | Bounded paging, sparse long-WAV tests, synthetic 50-minute MP3 duration-mismatch recovery and waveform indexing | Codec-wide long-file random-access parity and full-file pre-verification are not established |
| Workspace | Title-strip movement, resize, collapse/restore, group movement and versioned panel geometry persistence implemented; playback remains active during rearrangement | Docking, snapping, dedicated visibility controls, keyboard layout commands and monitor/DPI restoration are not implemented |
| MIDI | Mapping logic has synthetic message coverage | Individual controller encodings, hot-plug behaviour and physical jog response need hardware testing |
| Accessibility | Configurable shortcuts and in-app shortcut reference | Screen-reader support, high-contrast presentation, UI scaling and complete keyboard-only operation have not been formally assessed |
| Installer | Windows x64 ZIP distribution is published | No signed or verified installer is published |

## Long-track storage and resource architecture

- Small tracks use resident stereo-float PCM.
- Tracks above 256 MB decoded stereo PCM, or beyond JUCE's int-sized frame range, use PagedAudioSource.
- Each paged source has 32 slots of 16,384 stereo frames (4 MiB).
- A process-wide AudioPageManager provides two decoder workers, fair round-robin service and up to four source contexts (16 MiB aggregate decoded-page cache).
- The two-worker application load/analysis pool and one-worker waveform-index pool are shared across both decks. Together with the two page workers, there are five application-level workers.
- The audio callback uses non-blocking reads. Decode and file I/O remain on worker threads.
- The first two pages are primed before activation; remaining pages decode and validate on demand.
- Waveform indexing uses 32-frame base peaks and a 2x pyramid. Paged indexing streams through a separate reader without retaining whole-track PCM.
- The process-wide decode admission budget accounts for selected source storage, waveform index estimate, decode scratch and declared analysis/scanner allocations. The default is 25% of physical RAM, clamped to 256–3,000 decimal MB (1,500 MB fallback); `CHOOM_DECODE_BUDGET_MB` can override it with a minimum accepted override of 256 MB.
- This admission budget is not a total process-memory limit. It excludes UI/library state, artwork, OS caches, codec-internal allocations and temporary FFmpeg WAV disk usage.

## MP3 mismatch recovery

- The loader compares the MP3 reader's declared length with an independent MPEG-frame scan.
- A materially overstated reader duration is rejected before paged-source activation.
- MP3 loading can recover through FFmpeg to a temporary WAV. The backing WAV remains for the lifetime of the loaded TrackData and is cleaned up with it. If recovery fails, the source fails closed with diagnostics.
- The self-test generates a 50-minute MP3 with deliberately inconsistent Xing/Info frame-count metadata, forces the paged path and verifies FFmpeg recovery plus full waveform indexing.
- A 50-minute stereo 44.1 kHz 32-bit-float WAV requires approximately 529,200,000 bytes (about 505 MiB) for audio data, excluding filesystem overhead. This temporary disk requirement is outside the in-memory decode budget.

## Remaining technical and product limitations

| Area | Current boundary |
|---|---|
| Paged-source misses | Opening pages are primed before activation; later pages decode on demand and may fail during playback. The hold/ghost policy avoids silently skipping unavailable audio but does not prove zero audible interruption under every seek/scratch pattern. |
| Page manager | Two workers and four source contexts are bounded. There is no dynamic quota borrowing or same-file deduplication. Worker starvation, repeated replacement and saturation need further stress tests. |
| Scratch quality | Four-point Catmull-Rom interpolation has no dedicated anti-alias filter; extreme scratch speeds can alias. |
| Codec parity | Long-file random seeks across WAV, AIFF, FLAC, OGG and MP3 VBR/damaged inputs are not comprehensively verified. |
| Analysis | BPM, beat-grid, downbeat and key estimates are heuristic and need broader corpus validation, especially for live/variable-tempo material. |
| SYNC | One-shot tempo matching and beat alignment; no continuous phase locking. |
| Tempo | Pitch and tempo are coupled; key-lock/master-tempo time-stretching is not implemented. |
| Effects | Echo/delay/reverb tail behaviour and beat-repeat transitions still warrant broader listening and stress testing across abrupt effect changes. |
| MIDI | 14-bit CC, soft takeover, MIDI output/LED feedback and broad hot-plug/controller compatibility are not established. |
| Hardware | Device-specific WASAPI/DirectSound callback timing, latency and dropouts need extended testing. ASIO requires the separate Steinberg SDK and is not enabled by default. |
| Workspace | Panel geometry, collapsed state and expanded height persist across restarts and main/Field switching. Docking/split trees, snapping, dedicated visibility controls, keyboard layout commands and monitor/DPI-aware restoration are not implemented. |
| Library | Folder watching is not implemented; imports are explicit. |
| Metadata/artwork | Embedded artwork is read from MP3 ID3v2 only; FLAC/OGG artwork is not parsed. MP3 tags other than ID3v2.3/2.4 are not read. |
| Product scope | Slip mode, sampler, stems, streaming services, cloud sync and a functioning MIDI sequencer are not implemented. |
| Installer | No signed Windows installer is published. |

## Other known behaviour

- The master limiter adds approximately 1.5 ms of latency to the master output, including recording.
- Separate cue/master buses require a device with at least four outputs; otherwise use split headphone mode (left = cue, right = master).
- Settings changes made while the Settings window is open are applied immediately; there is no cancel operation.
- Configurable keyboard shortcuts are available, but comprehensive accessibility support has not been formally assessed.
