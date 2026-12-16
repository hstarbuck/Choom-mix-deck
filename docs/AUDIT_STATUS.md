# CHOOM MIX DECK — engineering audit status

**Release:** [v0.1.1 Windows x64 preview](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.1), published as a GitHub pre-release.
**Release tag:** `v0.1.1`.
**Tagged source commit:** [`45a143cb85432b1bfd874285d82eaa094f7b6ea2`](https://github.com/hstarbuck/Choom-mix-deck/commit/45a143cb85432b1bfd874285d82eaa094f7b6ea2).
**Release verification:** [CI run #233](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49709262876) — Windows and Linux jobs passed.
**Published package:** [Windows x64 ZIP](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.1/CHOOM-MIX-DECK-Windows-x64-v0.1.1-233-45a143cb85432b1bfd874285d82eaa094f7b6ea2.zip).
**SHA-256:** `be9c962aa723233f9aa0fc28a28bf3efd79ae0b09a6f2b0e5aa5525868921716`.
**Manual validation:** user completed the long-track dual-deck soak test and the three-file live-replacement test described below.
**Release boundary:** unsigned ZIP preview; physical audio/MIDI hardware acceptance and broader codec/stress coverage remain open.

## Executive summary

CHOOM stores large tracks in bounded paged audio sources rather than requiring a whole-track decoded PCM buffer. A process-wide page manager shares decoder workers across live sources; loading/analysis and waveform indexing are also shared across decks. Waveforms use a fine peak index and multiresolution pyramid.

MP3 recovery checks the reader's declared length against an independent MPEG-frame scan. A materially inconsistent MP3 length is not allowed to proceed as a known-good paged source: the decode path attempts FFmpeg recovery to a temporary WAV and records the recovery backend. Waveform indexing publishes actionable failure diagnostics rather than only a generic unavailable state.

The user tested three separate 50+ minute MP3s in the real Windows application: one loaded and played on Deck A; a second loaded on Deck B while A was playing, then both played; a third was dragged onto either deck while both were playing, replacing that deck's track and remaining playable. Waveforms rendered. The user also confirmed completion of the planned soak test. Exact soak duration, device/driver, sample rate, buffer size and measured dropout telemetry were not recorded. This is useful real-machine evidence for the tested files and setup, not a universal hardware or codec guarantee.

## Implemented architecture and bounds

| Area | Implementation | Bound / qualification |
|---|---|---|
| Track storage | Resident source for smaller tracks; paged source for large decoded PCM or JUCE int-frame overflow | Avoids whole-track stereo-float PCM residency for large tracks |
| Page size/cache | 16,384 stereo frames per page; 32 slots per source | 4 MiB per source |
| Page scheduling | Process-wide `AudioPageManager`; two workers; round-robin source service | Up to four source contexts; 16 MiB aggregate decoded-page cache |
| Reader lifetime | One active decoder lane per source; unregister and drain claimed work before destruction | Protects source teardown from active worker use |
| Real-time path | Four-sample reads from published pages; atomics and bounded request enqueue | No decode, file I/O, allocation, mutex wait or worker join in audio callback |
| Waveform | 32-frame base peaks plus 2x coarser levels | Fine extrema retained; overview avoids traversing all fine peaks |
| Background work | Two load/analysis workers, one waveform worker, two page workers | Five application-level workers shared across both decks |
| Admission budget | Process-wide reservations for selected source storage, waveform estimate and declared scratch | 25% physical RAM, clamped to 256–3,000 decimal MB; 1,500 MB fallback; `CHOOM_DECODE_BUDGET_MB` override. Not a total process-RAM cap. |

The manager uses fixed source quotas; it does not dynamically borrow unused cache slots. Separate sources referencing the same file are not deduplicated. Codec-internal allocations, UI/library state, artwork, OS caches and temporary FFmpeg WAV files are outside the decode-budget accounting.

## MP3 length reconciliation and recovery

The MP3 path independently scans MPEG frame headers and compares the resulting expected frame count with the reader's declared duration. If the reader materially overstates the available audio, the paged reader is rejected before it can be published as a valid source. For MP3, the decoder attempts FFmpeg recovery to a temporary WAV; a successful recovery is returned with the FFmpeg backend recorded and the temporary backing file retained for the lifetime of the loaded track. If recovery fails, decoding fails closed with the mismatch and fallback error recorded.

The synthetic 50-minute MP3 regression deliberately corrupts Xing/Info duration metadata while leaving the encoded audio frames intact, then checks FFmpeg recovery and a full waveform scan. A temporary stereo 44.1 kHz, 32-bit-float WAV for a 50-minute track is approximately 529,200,000 bytes (about 505 MiB), before filesystem overhead. This disk requirement is separate from the in-memory decode budget.

## Verification evidence

**Tagged source:** [`45a143cb85432b1bfd874285d82eaa094f7b6ea2`](https://github.com/hstarbuck/Choom-mix-deck/commit/45a143cb85432b1bfd874285d82eaa094f7b6ea2).

**Release-tagged workflow:** [CI run #233](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49709262876) completed successfully on tag `v0.1.1`.

- **Windows:** MSVC Release application build; canonical version check; FFmpeg executable validation; application self-test; real-window UI smoke; standalone policy/scanner tests; generated-MP3 fixture suite; staged dependency verification; package launch; relocation with spaces/restricted PATH; ZIP finalisation and upload.
- **Linux:** standalone plain, ThreadSanitizer, AddressSanitizer/UndefinedBehaviorSanitizer and generated-MP3 fixture tests.
- **Published package:** [Windows x64 ZIP](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.1/CHOOM-MIX-DECK-Windows-x64-v0.1.1-233-45a143cb85432b1bfd874285d82eaa094f7b6ea2.zip), 45,576,437 bytes. SHA-256: `be9c962aa723233f9aa0fc28a28bf3efd79ae0b09a6f2b0e5aa5525868921716`. The matching checksum is committed in [`CHOOM-MIX-DECK-Windows-x64-v0.1.1-233-45a143cb85432b1bfd874285d82eaa094f7b6ea2.zip.sha256`](../CHOOM-MIX-DECK-Windows-x64-v0.1.1-233-45a143cb85432b1bfd874285d82eaa094f7b6ea2.zip.sha256).
- The Windows ZIP is unsigned. The workflow's UI smoke test is not physical audio playback; CI has no physical audio interface. Linux CI does not build or launch the JUCE desktop application.

### Manual real-application evidence reported by the user

- A 50+ minute MP3 loaded on Deck A; waveform rendered; playback worked.
- A second 50+ minute MP3 loaded on Deck B while Deck A was playing; both decks played simultaneously.
- A third 50+ minute MP3 was dragged onto either deck while both were playing; replacement loaded and could play.
- The user confirmed the planned soak test was completed.

Exact files, audio device, driver, sample rate, buffer size, soak duration and measured dropout telemetry were not recorded. This is successful functional spot-check evidence, not a measured performance certification.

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

## Audit acceptance checklist

- [x] v0.1.1 tag points to the documented source commit.
- [x] Release-tagged Windows workflow passed application build, self-test, UI smoke, package staging, launch and relocation.
- [x] Release-tagged Linux plain, TSan, ASan/UBSan and MP3 fixture jobs passed.
- [x] Synthetic 50-minute MP3 with deliberately inconsistent Xing/Info duration is covered by the application self-test.
- [x] User manually verified two simultaneous 50+ minute MP3 decks and live replacement by a third long MP3.
- [x] User-reported long-track/two-deck soak test completed; exact duration and telemetry were not recorded.
- [ ] Physical MIDI controller and jog-wheel acceptance.
- [ ] Codec-wide long-file random-access and damaged-file matrix.
- [ ] Four-source saturation, repeated replacement and low-disk/low-memory stress.
- [ ] Measured audio-device latency/dropout study.

## Branch and release boundary

The v0.1.1 tag and its release package are a fixed preview snapshot. Later changes on `main` are not included in the ZIP. CI and the published ZIP are unsigned; no signed installer is published. Do not infer hardware certification, exhaustive codec compatibility or full-file integrity from the passing workflow or reported manual spot-check alone.
