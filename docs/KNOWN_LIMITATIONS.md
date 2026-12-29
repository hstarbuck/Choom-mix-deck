# Known limitations and verification status

This is the repository's canonical record of implemented behaviour, evidence and remaining limits. The README links here for the concise user-facing summary; release history belongs in [CHANGELOG.md](../CHANGELOG.md).

## Version and release status

- The root VERSION file and current mainline source version are **0.1.4**.
- The latest published Windows release remains [v0.1.3](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.3); v0.1.4 has merged to main but its tag-triggered package/release publication is still pending.
- The v0.1.4 reliability patch is merged by [PR #18](https://github.com/hstarbuck/Choom-mix-deck/pull/18) as [commit 10eb9b1](https://github.com/hstarbuck/Choom-mix-deck/commit/10eb9b1eb76ccffdb3e09012286e3e688310649c).
- Exact-candidate Windows Release and Linux standalone CI passed in [run #52246922710](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52246922710). The post-merge main confirmation is [run #52248373397](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52248373397); consult it for its final state.
- A green CI run does not itself publish a GitHub Release. Published release assets remain immutable; later mainline commits do not replace them.

## v0.1.4 reliability patch

Merged changes: shared resident/paged analysis with a bounded 240-second analysis window; Brake release restores the prior motor state; tempo-only Sync does not request beat alignment; Library right-click removal honours multi-selection and confirmation without deleting source files; failed BPM analysis preserves manual BPM/grid; mono-only master output downmix. Regression coverage was added for each area. A new feature branch is porting 5.1/7.1 speaker-fill routing into the current engine; it is not part of v0.1.4 and is not yet hardware-verified.

Exact candidate CI [#52246922710](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52246922710) passed Windows Release, application self-tests, real-window UI smoke, MSVC policy/scanner, MP3 fixtures, staged launch/relocation, and Linux plain/TSan/ASan+UBSan plus MP3 fixtures. This does not certify physical audio hardware, long-duration playback on every device, or the separate surround experiment.

## Verification scope

| Area | What is verified | Boundary |
|---|---|---|
| Windows application | Windows CI builds the JUCE 8.0.9 application with Visual Studio 2022/MSVC, runs the application self-test and UI smoke test, then validates the staged ZIP and relocation behaviour. | v0.1.1 release-tagged CI run [#233](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49709262876) passed. Post-merge main run [#286](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50925190460) passed both Windows and Linux jobs on merge commit dcbbbf8b564724ed9779a11011bf414b96d79f4a. UI smoke is not physical audio playback. |
| Linux | CI runs standalone decoder/policy tests in plain, ThreadSanitizer and AddressSanitizer/UndefinedBehaviorSanitizer configurations, plus generated-MP3 fixture tests. | Linux CI does not build or launch the JUCE desktop application. |
| Reliability audit | Loop semantics, FFmpeg cancellation, shutdown ordering, batched library commit and deterministic cold-page testing are implemented on main. | Pre-merge run [#285](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50916466493) passed Windows and Linux; post-merge run #286 is tracked separately. |
| Workspace | User manually verified title-strip-only panel movement, group movement and uninterrupted playback during rearrangement. | Saved layouts, docking, snapping, keyboard layout commands and multi-monitor/DPI restoration are not implemented. |
| Manual long-track test | User reported two real 50+ minute MP3s playing simultaneously, then a third long MP3 replacing either deck while both were playing. | Successful functional spot-check on one machine/files; not an extended measured dropout or hardware compatibility study. |
| Audio hardware | Hosted CI has no physical audio interface. | Device-specific WASAPI/DirectSound behaviour, callback timing, latency and dropouts require extended manual testing. |\n| 5.1 / 7.1 output | Development branch adds selectable stereo speaker-fill routing, multichannel output negotiation and synthetic eight-channel routing tests. | Windows speaker-order negotiation and physical Sound Blaster X3 / 5.1 / 7.1 playback have not been validated. This is not in a published build. |
| MIDI | Mapping logic is tested with synthetic MIDI messages. | Individual controller encodings and device behaviour require hardware testing. |
| Installer | An Inno Setup script exists. | No signed or verified installer is published; the Windows distribution is a ZIP. |

## Implemented long-track and resource architecture

- Small tracks use resident stereo float PCM.
- Tracks above 256 MB of decoded stereo PCM, or beyond JUCE's int-sized frame limit, use PagedAudioSource.
- Each paged source has a 32 × 16,384-frame stereo-float cache (4 MiB).
- A process-wide page manager provides two decoder workers, fair round-robin service and up to four source contexts (16 MiB maximum page-cache residency across registered sources).
- The two-worker application load/analysis pool and one-worker waveform index pool are shared across both decks. The total is five application-level workers: two load/analysis, one waveform, two page decode.
- The audio callback uses non-blocking reads; decoder calls and file I/O remain on manager workers.
- The first two pages are primed before activation. Remaining pages are decoded and validated on demand.
- Waveform indexing uses 32-frame base peaks and a 2x pyramid up to a whole-track overview level. Paged indexing streams through a separate reader without retaining whole-track PCM.
- Waveform indexing is cancellable and uses one shared process-wide worker. Reader reopen failures, failed frame positions and allocation/index exceptions are recorded and displayed.
- A process-wide decode-memory admission budget accounts for selected source storage, waveform index estimate, decode scratch and bounded analysis/scanner allocations. It is not a cap on total process RAM; artwork, UI/library state, OS caches, codec-internal allocations and temporary FFmpeg WAV disk usage are outside its accounting.

## MP3 mismatch recovery

- The loader compares the MP3 reader's declared length with an independent MPEG-frame scan.
- A materially overstated reader duration is rejected before the paged source is activated.
- MP3 decode then attempts FFmpeg recovery to a temporary WAV. Successful recovery retains the temporary backing file for the lifetime of the loaded TrackData and reports the FFmpeg backend; failed recovery fails closed with diagnostics.
- The self-test generates a 50-minute MP3, deliberately overstates its Xing/Info frame count, forces paged decode and verifies FFmpeg recovery plus a complete waveform scan.
- A 50-minute stereo 44.1 kHz 32-bit-float WAV requires approximately 529,200,000 bytes (about 505 MiB) for audio data. Very long MP3 fallback can therefore require substantial free disk space. This temporary file is not included in DecodeBudget and is removed when its owning TrackData is destroyed.
- The reliability audit makes waiting for the FFmpeg fallback slot and its version probe cancellable. Cancellation does not remove the bounded process timeout/kill-and-wait behaviour.

## Workspace status

The v0.1.2 workspace foundation is merged to main. Panels include Deck A/B, Waveform A/B, Overview A/B, Mixer, Effects and Library/Wall. Panels can be moved from title strips, resized using a dedicated grip, collapsed/restored and selected as a group using Ctrl-click on title strips. Moving panels does not recreate their content components, so deck playback continues.

The following are not implemented: saved workspace layouts, edge/corner snapping, a dock/split tree, dedicated visibility controls, keyboard layout commands, monitor/DPI-aware restoration and a standalone Wall panel. See [WORKSPACE_SYSTEM_DESIGN.md](WORKSPACE_SYSTEM_DESIGN.md) for the current design contract.

## Reliability and shutdown changes

The post-v0.1.2 audit merged by PR #5 adds:
- Loop state is cleared on declicked/user-directed jumps outside the active range; internal no-declick operations retain loop state.
- Existing half/double-time BPM SYNC folding is retained.
- FFmpeg fallback-slot waiting and version probing observe cancellation.
- Shutdown invalidates deck/library background producers, drains shared decode/import work while owners remain alive, then destroys owners and drains waveform work.
- Prepared folder imports are committed to the message thread in batches of 48, with progress and one final save.
- The cold-page self-test pauses workers deterministically and restores test state with an RAII guard.

See [MP3_COMPAT_AUDIT.md](MP3_COMPAT_AUDIT.md) for details.

## Remaining gaps

| Area | Current boundary |
|---|---|
| Scratch and seeking under contention | Bounded prefetch and hold-on-miss are implemented. Extreme scratch, rapid direction changes, arbitrary seeks and prolonged two-deck worker contention still need stress testing. |
| Codec parity | The long MP3 regression covers a deliberately inconsistent Xing/Info duration. Long-file random seeks across AIFF, FLAC, OGG and MP3 VBR/damaged inputs are not comprehensively verified. |
| Page manager saturation | Two workers and four source contexts are bounded. Queue saturation, worker starvation, repeated source replacement and low-memory recovery need dedicated stress tests. |
| Waveform fidelity | The peak pyramid preserves min/max extrema. Coarse frequency-band magnitudes use max-child aggregation, not exact recomputed RMS. |
| Full-file integrity | Only opening pages are primed before activation. Later pages can fail during playback; paged decode outcomes remain unverified. |
| Temporary disk pressure | Low-disk-space recovery, cleanup during cancellation and crash-recovery behaviour need further tests. |
| BPM / beat-grid / key | Analysis is heuristic and needs corpus-based assessment on real, live and variable-tempo material. |
| Extreme scratch quality | Playback uses 4-point cubic interpolation without a dedicated anti-alias filter; very fast scratches can alias. |
| Hardware | Physical audio devices, latency/dropout performance, MIDI controllers and ASIO are not certified by CI. ASIO requires the separate Steinberg SDK and a compatible driver. |
| Workspace | Persistence, docking, snapping, keyboard layout commands and multi-monitor/DPI restoration remain future work. |

## Not implemented

- Key-lock / master tempo: tempo and pitch are coupled; there is no time-stretching.
- Continuous phase-lock sync: SYNC performs tempo matching and one-shot beat alignment.
- Slip mode, sampler, stems, video, streaming services, cloud sync and track-gain auto-normalisation.
- Quantise affects cue/loop placement and auto-loop snapping; it does not delay hot-cue triggering to the next beat.
- Artwork is read from MP3 ID3v2 only (FLAC/OGG artwork is not parsed). MP3 tags other than ID3v2.3/2.4 are not read.
- Folder watching; library imports are explicit.
- A signed installer.

## Other known behaviour

- The limiter adds approximately 1.5 ms of latency to the master output (recording included).
- Separate cue/master buses need a device with at least four outputs; otherwise use split headphone mode (left = cue, right = master).
- Settings changes made while the settings window is open are applied immediately; there is no cancel operation.
- The application includes configurable keyboard shortcuts, but comprehensive accessibility support has not been formally assessed.
