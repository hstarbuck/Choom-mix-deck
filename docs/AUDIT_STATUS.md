# CHOOM MIX DECK — engineering audit status

**Current promotion candidate:** long-track paging, shared resource management, waveform indexing and MP3 recovery.
**Release candidate:** v0.1.1 (version metadata and release documentation prepared on `main`).
**Candidate code baseline:** [`2b3b7a61da2d87a4db969788bc7081f405193d1d`](https://github.com/hstarbuck/Choom-mix-deck/commit/2b3b7a61da2d87a4db969788bc7081f405193d1d).
**Baseline verification:** [CI run #231](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49703322050) — Windows and Linux jobs passed before the v0.1.1 version-only/documentation commit.
**Manual validation:** user confirms the long-track dual-deck soak test is complete, in addition to the three-file live-replacement test documented below.
**Release status:** release candidate preparation; the versioned candidate still requires its own CI run, tag and published asset. Windows ZIP is unsigned; physical audio/MIDI hardware acceptance remains a documented boundary.

## Executive summary

CHOOM now stores large tracks in bounded paged audio sources rather than requiring a whole-track decoded PCM buffer. A process-wide page manager shares decoder workers across live sources; loading/analysis and waveform indexing are also shared across decks. Waveforms use a fine peak index and multiresolution pyramid.

MP3 recovery now checks the reader's declared length against an independent MPEG-frame scan. A materially inconsistent MP3 length is not allowed to proceed as a known-good paged source: the decode path attempts FFmpeg recovery to a temporary WAV and reports the recovery backend. Waveform indexing publishes actionable failure diagnostics rather than only a generic unavailable state.

The user has also performed a real application test with three separate 50+ minute MP3s: one loaded and played on Deck A; a second loaded on Deck B while A was playing, then both played; a third was dragged onto either deck while both were playing, replacing that deck's track and remaining playable. The user reported the waveforms loaded and playback continued. This is valuable manual evidence for the tested machine/files. The user has since confirmed that the planned soak test is complete; exact duration, device/driver, sample rate, buffer size and measured dropout telemetry were not captured here, so this does not establish universal hardware compatibility or a general codec guarantee.

## Implemented architecture and bounds

| Area | Implementation | Bound / qualification |
|---|---|---|
| Track storage | Resident source for smaller tracks; paged source for large decoded PCM or JUCE int-frame overflow | Avoids whole-track stereo-float PCM residency for large tracks |
| Page size/cache | 16,384 stereo frames per page; 32 slots per source | 4 MiB per source |
| Page scheduling | Process-wide `AudioPageManager`; two workers; round-robin source service | Up to four source contexts; 16 MiB aggregate decoded-page cache |
| Reader lifetime | One active decoder lane per source; unregister and drain claimed work before destruction | Prevents worker use-after-free during source teardown |
| Real-time path | Four-sample reads from published pages; atomics and bounded request enqueue | No decode, file I/O, allocation, mutex wait or worker join in audio callback |
| Waveform | 32-frame base peaks plus 2x coarser levels | Fine extrema retained; overview avoids traversing all fine peaks |
| Background work | Two load/analysis workers, one waveform worker, two page workers | Five application-level workers shared across both decks |
| Admission budget | Process-wide reservations for selected source storage, waveform estimate and declared scratch | 25% physical RAM, clamped to 256–3,000 decimal MB; 1,500 MB fallback; `CHOOM_DECODE_BUDGET_MB` override. Not a total process-RAM cap. |

The manager uses fixed source quotas; it does not dynamically borrow unused cache slots. The page manager does not deduplicate separate sources that reference the same file. Codec-internal allocations, UI/library state, artwork, OS caches and temporary FFmpeg WAV files are outside the decode-budget accounting.

## MP3 length reconciliation and recovery

The MP3 path independently scans MPEG frame headers and compares the resulting expected frame count with the reader's declared duration. If the reader materially overstates the available audio, the paged reader is rejected before it can be published as a valid source. For MP3, the decoder attempts FFmpeg recovery to a temporary WAV; a successful recovery is returned with the FFmpeg backend recorded and the temporary backing file retained for the lifetime of the loaded track. If recovery fails, decoding fails closed with the mismatch and fallback error recorded.

This policy addresses a failure mode where initial page priming can succeed even though an incorrect Xing/Info frame count causes a later full-track waveform scan to run beyond the actual decodable frames. The 50-minute synthetic MP3 regression deliberately corrupts Xing/Info duration metadata while leaving the encoded audio frames intact, then checks FFmpeg recovery and a full waveform scan.

A temporary stereo 44.1 kHz, 32-bit-float WAV for a 50-minute track is approximately 529,200,000 bytes (about 505 MiB), before filesystem overhead. This disk requirement is separate from the in-memory decode budget. The file must remain available while the recovered track is loaded and should be removed when its owning track data is destroyed.

## Verification evidence

Exact candidate code commit: [`4f4500559133dfc1136ca4fa2db236ff4e98baa8`](https://github.com/hstarbuck/Choom-mix-deck/commit/4f4500559133dfc1136ca4fa2db236ff4e98baa8).

[CI run #224](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49699756148) completed successfully:

- **Windows:** MSVC Release application build; canonical version check; application self-test; real-window UI smoke test; MSVC standalone policy/scanner tests; FFmpeg-generated MP3 fixture suite; staged package dependency checks; package launch; relocation test; ZIP finalisation and upload.
- **Linux:** standalone plain, ThreadSanitizer, AddressSanitizer/UndefinedBehaviorSanitizer tests and FFmpeg-generated MP3 fixture suite.
- **Windows package:** [CI artifact](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49699756148/artifacts/16955082845), 45,576,409 bytes. SHA-256: `0524641fb741a14ab75d49e9ed03fa1efbfeeec68731c225fc19fb3d1da1e7c2`. This is a CI test ZIP, not a signed release.

The application self-test includes a 50-minute MP3 whose Xing/Info frame count is deliberately overstated, verifies FFmpeg recovery, opens the recovered backing file and scans the waveform through the end. CI does not establish audible output through physical audio hardware.

### Manual real-application evidence reported by the user

- 50+ minute MP3 loaded on Deck A; waveform rendered; playback worked.
- Another 50+ minute MP3 loaded on Deck B while Deck A was playing; both decks played.
- A third 50+ minute MP3 was dragged onto either deck while both were playing; replacement loaded and could play.
- The user reported this sequence worked on their actual Windows application and real MP3 files.

This is a successful functional spot-check, not a measured long-duration dropout test. The exact files, audio device, driver, sample rate, buffer size and duration of the simultaneous playback were not captured in this report.

## Remaining limits and release gates

| Priority | Gap | Evidence still required |
|---|---|---|
| Critical | Physical audio hardware behaviour | Extended two-deck playback on representative Windows audio devices; measure/dropout-check callback stability |
| High | Scratch and rapid seek under cache pressure | Repeat high-velocity, reverse, direction-reversal and arbitrary-seek stress with miss/underrun telemetry |
| High | Codec-wide long-file parity | Long-file seek/sample parity and damaged/VBR tests across WAV, AIFF, FLAC, OGG and MP3 |
| High | Manager saturation/replacement races | Four-source pressure, cancellation, repeated replacement, worker starvation and teardown stress |
| Medium | Fixed quotas/no dynamic borrowing | Measure real workloads before considering a more complex scheduler |
| Medium | Coarse waveform band aggregation | Compare against representative music; band magnitudes use max-child aggregation rather than exact larger-window RMS |
| Medium | Full-file integrity | Paged files are activated after opening-page priming; later pages can still fail on demand |
| Medium | Temporary recovery disk space | Low-disk-space handling and cleanup under cancellation/crash need further validation |
| Medium | Analysis accuracy | Corpus-based BPM/key assessment on real and variable-tempo material |

## Audit acceptance checklist

- [x] Candidate code has successful Windows build and full Windows workflow.
- [x] Candidate code has successful Linux plain, TSan, ASan/UBSan and MP3 fixture jobs.
- [x] Synthetic 50-minute MP3 with deliberately inconsistent Xing/Info duration is covered by the application self-test.
- [x] User manually verified two simultaneous 50+ minute MP3 decks and live replacement by a third long MP3.
- [x] User-reported long-track/two-deck soak test completed. Exact duration, audio device/driver, buffer settings and measured dropout telemetry were not recorded; this is manual acceptance evidence, not a hardware compatibility certification.
- [ ] Physical MIDI controller and jog-wheel acceptance.
- [ ] Codec-wide long-file random-access and damaged-file matrix.
- [ ] Four-source saturation, repeated replacement and low-disk/low-memory stress.
- [ ] Final v0.1.1 versioned commit has its own green CI run and matching package metadata.

## Branch and release boundary

This document records the candidate and evidence above. CI artifacts are test packages, not signed releases. Do not infer release readiness from CI or the reported manual spot-check alone. The published v0.1.0 release remains an immutable earlier snapshot; any future distribution requires an explicitly versioned release and its own verification.
