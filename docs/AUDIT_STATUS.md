# CHOOM MIX DECK — engineering audit status

**Source version:** 0.1.4 (root VERSION file).
**Latest published release:** [v0.1.3 Windows x64](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.3), tagged at `a58661380ba1f1e3c9ac35bca6be677ed76d287a`.
**Current main reliability merge:** [PR #18](https://github.com/hstarbuck/Choom-mix-deck/pull/18), merged as [10eb9b1eb76ccffdb3e09012286e3e688310649c](https://github.com/hstarbuck/Choom-mix-deck/commit/10eb9b1eb76ccffdb3e09012286e3e688310649c).
**Exact-candidate verification:** [CI run #52246922710](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52246922710) — Windows Release and Linux standalone jobs passed on PR head `8fb47e1ccca407293e12983c0702928dd100e74d`.
**Post-merge verification:** [CI run #52248373397](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52248373397) — main-branch confirmation run in progress at the time of this update.
**Release boundary:** v0.1.4 source is merged to main, but the latest published Windows package remains v0.1.3 until the v0.1.4 tag-triggered package and release are published.

## v0.1.4 earned reliability patch merged to main

The v0.1.4 patch adds safe shared analysis for resident and paged tracks; correct Brake-state restoration; separation of tempo-only Sync from beat alignment; multi-selection-aware, confirmed Library context removal; preservation of manual BPM/grid after failed analysis; mono-only master downmix; and regression coverage for these behaviours. It also corrects the README/changelog release boundary and FFmpeg licensing notes, removes a completed one-off archive workflow and stale checksum, and simplifies a redundant FX shortcut expression. The separate 5.1/7.1 surround experiment is not included.

The exact PR candidate passed Windows Release build, application self-tests, real-window UI smoke, MSVC policy/scanner, MP3 fixture suite, staged-package launch/relocation and package finalisation; Linux plain, TSan, ASan/UBSan and MP3 fixture tests passed. See [run #52246922710](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52246922710). CI does not certify physical audio hardware or replace maintainer playback tests.

## Executive summary

CHOOM stores large tracks in bounded paged audio sources rather than requiring a whole-track decoded PCM buffer. A process-wide page manager shares decoder workers across live sources; loading/analysis and waveform indexing are also shared across decks. Waveforms use a fine peak index and multiresolution pyramid.

MP3 recovery checks the reader's declared length against an independent MPEG-frame scan. A materially inconsistent MP3 length is not allowed to proceed as a known-good paged source: the decode path attempts FFmpeg recovery to a temporary WAV and records the recovery backend. Waveform indexing publishes actionable failure diagnostics rather than only a generic unavailable state.

The v0.1.2 workspace foundation is merged to main. Existing Deck A/B, Waveform A/B, Overview A/B, Mixer, Effects and Library/Wall content is hosted in independently movable/resizable/collapsible panels. Title-strip-only movement and optional group movement are implemented; playback continues because content components are not recreated. Geometry and group selection remain session-only; docking, snapping and saved layouts are not implemented.

## Implemented architecture and bounds

| Area | Implementation | Bound / qualification |
|---|---|---|
| Track storage | Resident source for smaller tracks; paged source for large decoded PCM or JUCE int-frame overflow | Avoids whole-track stereo-float PCM residency for large tracks |
| Page size/cache | 16,384 stereo frames per page; 32 slots per source | 4 MiB per source |
| Page scheduling | Process-wide AudioPageManager; two workers; round-robin source service | Up to four source contexts; 16 MiB aggregate decoded-page cache |
| Reader lifetime | One active decoder lane per source; unregister and drain claimed work before destruction | Protects source teardown from active worker use |
| Real-time path | Four-sample reads from published pages; atomics and bounded request enqueue | No decode, file I/O, allocation, mutex wait or worker join in audio callback |
| Waveform | 32-frame base peaks plus 2x coarser levels | Fine extrema retained; overview avoids traversing all fine peaks |
| Background work | Two load/analysis workers, one waveform worker, two page workers | Five application-level workers shared across both decks |
| Admission budget | Process-wide reservations for selected source storage, waveform estimate and declared scratch | 25% physical RAM, clamped to 256–3,000 decimal MB; 1,500 MB fallback; CHOOM_DECODE_BUDGET_MB override. Not a total process-RAM cap. |

The manager uses fixed source quotas; it does not dynamically borrow unused cache slots. Separate sources referencing the same file are not deduplicated. Codec-internal allocations, UI/library state, artwork, OS caches and temporary FFmpeg WAV files are outside the decode-budget accounting.

## MP3 length reconciliation and recovery

The MP3 path independently scans MPEG frame headers and compares the resulting expected frame count with the reader's declared duration. If the reader materially overstates the available audio, the paged reader is rejected before it can be published as a valid source. For MP3, the decoder attempts FFmpeg recovery to a temporary WAV; a successful recovery is returned with the FFmpeg backend recorded and the temporary backing file retained for the lifetime of the loaded track. If recovery fails, decoding fails closed with the mismatch and fallback error recorded.

The synthetic 50-minute MP3 regression deliberately corrupts Xing/Info duration metadata while leaving the encoded audio frames intact, then checks FFmpeg recovery and a full waveform scan. A temporary stereo 44.1 kHz, 32-bit-float WAV for a 50-minute track is approximately 529,200,000 bytes (about 505 MiB), before filesystem overhead. This disk requirement is separate from the in-memory decode budget.

## Reliability audit merged after v0.1.2

PR #5 merged the MP3/reliability audit to main:

- Loop state is cleared on declicked/user-directed jumps outside the active range; internal no-declick operations retain loop state.
- Existing half/double BPM SYNC folding was retained; no duplicate implementation was introduced.
- FFmpeg fallback-slot waiting and version probing now observe cancellation while waiting.
- Shutdown explicitly invalidates deck/library background producers, drains shared decode/import work while owners remain alive, then tears down owners and drains waveform work.
- Large prepared library imports are committed to the message thread in batches of 48 with progress and one final save.
- The cold-page self-test now pauses workers deterministically under an RAII guard rather than depending on a scheduling race.
- Removed an unused ChildProcess placeholder.

See [MP3_COMPAT_AUDIT.md](MP3_COMPAT_AUDIT.md) for implementation detail and verification references.

## Verification evidence

**Pre-merge implementation CI:** [run #285](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50916466493) passed Windows and Linux jobs on implementation head 469033958c54cb72b244d896793ce275604ac0ce. Linux logs recorded standalone policy/scanner 67/0, ThreadSanitizer 67/0, AddressSanitizer/UndefinedBehaviorSanitizer 67/0, and FFmpeg fixtures 11/11.

**Post-merge main CI:** [run #286](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50925190460) was triggered by merge commit dcbbbf8b564724ed9779a11011bf414b96d79f4a. Both Windows and Linux jobs completed successfully. Windows passed the MSVC Release build, canonical version check, FFmpeg validation, application self-test (**164 passed, 0 failed**), UI smoke, standalone policy/scanner tests (**67 checks, 0 failed**), MP3 fixture suite (**11 fixtures, 0 failed**), staged dependency checks, package launch, relocation and ZIP checksum verification. The generated v0.1.2 package ZIP SHA-256 was 12D5645B4244A58244F1C1B5535239F5B53FCA9A62504CDC1AF165338D9B0F33. Linux passed the standalone policy/scanner suite (**67 checks, 0 failed** in plain, TSan and ASan/UBSan builds) and MP3 fixtures (**11 fixtures, 0 failed**). The Windows compiler emitted non-fatal warnings for deprecated JUCE writer APIs, numeric conversions and getenv; they did not fail the build.

**Published v0.1.2 package:** [Windows x64 ZIP](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.2/CHOOM-MIX-DECK-Windows-x64-v0.1.2.zip), 45,684,764 bytes. SHA-256: 80a4f2d7283ead9f8252291c7d39efec3051d5ac412639ef76a9dbc154cf8a09. The ZIP is unsigned. Release-tagged CI run [#259](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50193236064) passed Windows and Linux jobs.

## Remaining limits and further verification

| Priority | Gap | Evidence still required |
|---|---|---|
| Critical | Physical audio hardware behaviour | Extended two-deck playback on representative Windows audio devices; measure callback stability and dropouts |
| High | Scratch and rapid seek under cache pressure | High-velocity, reverse, direction-reversal and arbitrary-seek stress with miss/underrun telemetry |
| High | Codec-wide long-file parity | Long-file seek/sample parity and damaged/VBR tests across WAV, AIFF, FLAC, OGG and MP3 |
| High | Manager saturation/replacement races | Four-source pressure, cancellation, repeated replacement, worker starvation and teardown stress |
| Medium | Fixed quotas/no dynamic borrowing | Measure real workloads before considering a more complex scheduler |
| Medium | Coarse waveform band aggregation | Compare against representative music; band magnitudes use max-child aggregation rather than exact larger-window RMS |
| Medium | Full-file integrity | Paged files are activated after opening-page priming; later pages can still fail on demand |
| Medium | Temporary recovery disk space | Low-disk-space handling and cleanup under cancellation/crash need further validation |
| Medium | Analysis accuracy | Corpus-based BPM/key assessment on real and variable-tempo material |
| Medium | Workspace persistence | Saved layouts, docking, snapping, keyboard layout commands and monitor/DPI-aware restoration are not implemented |

## Acceptance checklist

- [x] v0.1.2 tag points to commit 2d2d05ce3e0776a939a4ba2f19effff9f0af51e6 and its published ZIP.
- [x] v0.1.2 release-tagged Windows workflow [#259](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50193236064) passed application build, self-test, UI smoke, package staging, launch and relocation.
- [x] v0.1.2 release-tagged Linux plain, TSan, ASan/UBSan and MP3 fixture jobs passed.
- [x] Synthetic 50-minute MP3 with deliberately inconsistent Xing/Info duration is covered by the application self-test.
- [x] User manually verified two simultaneous 50+ minute MP3 decks and live replacement by a third long MP3.
- [x] v0.1.2 workspace foundation merged; user manually confirmed title-strip movement, group movement and uninterrupted playback.
- [x] MP3/reliability audit merged to main after pre-merge Windows/Linux CI passed.
- [ ] Physical MIDI controller and jog-wheel acceptance.
- [ ] Codec-wide long-file random-access and damaged-file matrix.
- [ ] Four-source saturation, repeated replacement and low-disk/low-memory stress.
- [ ] Measured audio-device latency/dropout study.
- [ ] Workspace persistence, docking, keyboard and multi-monitor acceptance.

## Branch and release boundary

The v0.1.2 tag and its release package are a fixed preview snapshot. The later reliability audit merged to main after the tag and is not included in that ZIP. CI and the published ZIP are unsigned; no signed installer is published. Do not infer hardware certification, exhaustive codec compatibility or full-file integrity from passing workflows or reported manual spot-checks alone.
