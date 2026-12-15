# CHOOM MIX DECK — engineering audit status

**Target:** `audit/audio-source-architecture`  
**Purpose:** reviewable engineering branch for long-track storage, paging, waveform indexing and bounded background work.  
**Release status:** not a release candidate; do not merge or distribute this branch as a production build based only on CI.

## Executive summary

The audit branch replaces whole-track decoded PCM residency for large tracks with a bounded paged source. A process-wide manager shares two decoder workers across up to four live source contexts. The scrolling and overview waveforms use a multiresolution peak index generated without retaining the full decoded recording.

The design preserves the existing deck transport and DSP path. It does not rewrite the mixer, effects, limiter, recording, MIDI mapping or user-facing deck controls.

This is an engineering implementation with meaningful software coverage. It is not yet proof of dropout-free long-form DJ playback on physical hardware or every supported codec.

## What is implemented

| Area | Implementation | Resource / behaviour bound |
|---|---|---|
| Track storage | Resident source for smaller files; paged source above 256 MB decoded stereo PCM or JUCE's int frame limit | Large tracks do not allocate one whole-track stereo float buffer |
| Page cache | 16,384 stereo frames per page; 32 slots per source | 4 MiB per source |
| Shared decode scheduling | Process-wide `AudioPageManager`; two workers; round-robin source service | Up to four registered sources; 16 MiB aggregate page-cache ceiling |
| Reader safety | One active decoder lane per source; worker claims source under registry lock; teardown unregisters and waits for active jobs | No worker retains a source pointer past source destruction |
| Real-time path | Four-sample reads from pinned pages; atomics and bounded request enqueue | No decode, file I/O, allocation, mutex, condition-variable wait or worker join in the audio callback |
| Waveform | 32-frame base peaks plus 2x coarser levels through whole-track overview | Fine-level extrema retained; zoomed-out paint uses coarser levels |
| Background work | Shared two-worker application pool for loading/analysis; one shared waveform worker; two shared page workers | Five application-level workers across both decks; initial playback activation does not wait for full waveform or analysis |
| Memory admission | Process-wide decode admission budget reserves selected source storage, waveform estimate and scratch | 25% of physical RAM, clamped to 256–3,000 decimal MB (1,500 MB fallback); configurable with `CHOOM_DECODE_BUDGET_MB`. This is not a total process-RAM cap. |

The general load/analysis pool and the dedicated waveform lane are also shared across both decks; waveform scans are cancellable and serialized through one process-wide worker. The manager intentionally uses fixed source quotas. It is not a dynamic cache that borrows unused slots between decks. Requests are coalesced within a source; separate sources pointing at the same file are not deduplicated.

## Test coverage present in the branch

The application self-test contains the following relevant cases:

- Resident source sample-window and end-of-track padding.
- Forced-paged WAV decode and opening-page priming.
- Cold page misses are non-blocking and do not allocate in the render path.
- Four-sample reads across a page boundary.
- Velocity prefetch and asynchronous cold random seeks.
- Forward and reverse random sample parity.
- Sequential paged playback through the actual deck renderer.
- Scratch hand-following, reverse platter motion, quantised loop wraps, cue return and hot-cue jumps.
- Two-deck simultaneous paged playback.
- Sparse 50-minute PCM WAV activation with a 4 MiB source cache and a 64-bit seek near the end.
- Concurrent cold seeks near the end of two independent 50-minute sources through the shared page manager.
- Peak-pyramid construction and zoom-level selection.

The Linux CI job separately runs standalone decode-policy/scanner tests in plain, ThreadSanitizer and AddressSanitizer/UndefinedBehaviorSanitizer configurations, plus generated-MP3 fixture tests.

The Windows CI workflow builds the JUCE application with MSVC and, on a successful run, executes the application self-test, UI smoke test, packaging/dependency checks and relocation test.

**Always assess the workflow run for the exact branch HEAD.** A green run on an earlier commit does not validate later changes. The [branch Actions history](https://github.com/hstarbuck/Choom-mix-deck/actions?query=branch%3Aaudit%2Faudio-source-architecture) is the live evidence; inspect both Windows and Linux jobs and their logs.

## Latest verified audit-branch CI

<badge> </badge>

**Verified code commit:** [`e4f3a6a`](https://github.com/hstarbuck/Choom-mix-deck/commit/e4f3a6a68befd84ecb1a76e64550f1adc35796fb)  
**Workflow:** [run #205 — Windows and Linux both passed](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49576038198)

- Windows MSVC application build and canonical version check: passed.
- Application self-test: **152 passed, 0 failed**.
- Real-window UI smoke test: passed.
- MSVC standalone policy/scanner tests and FFmpeg-generated MP3 fixture suite: passed.
- Staged package dependency checks, launch, relocation and ZIP checksum verification: passed.
- Linux plain, ThreadSanitizer, AddressSanitizer/UndefinedBehaviorSanitizer and MP3 fixture jobs: passed.

**Windows test package:** [Download from workflow artifact](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49576038198/artifacts/16898187469)  
<text size="sm" color="secondary">Artifact: `CHOOM-MIX-DECK-Windows-x64-v0.1.0-205-e4f3a6a68befd84ecb1a76e64550f1adc35796fb` · 45,569,616 bytes · expires 29 December 2026</text>

**ZIP SHA-256:** `B5B51ACF4EF89FF243F69404D65F6CFF82D0945A29E240B2A701283615809029`

The current branch head is later than this verified code commit, but the intervening commits only update documentation and audit instructions; no application or test source changed after `e4f3a6a`. The package is an unsigned CI test ZIP, not a published release or installer. Physical audio/MIDI hardware testing remains outstanding.

## Known risks and remaining work

| Priority | Risk / gap | Why it matters | Required evidence before release |
|---|---|---|---|
| Critical | Real hardware playback not covered by hosted CI | Software rendering tests cannot establish actual device callback timing or audible dropout behaviour | Extended listening tests on representative Windows audio devices, including both decks and recording |
| High | Aggressive scratch / rapid seek under cache pressure | A bounded prefetch horizon can be outrun; the transport holds on misses but that is not a guarantee of uninterrupted sound | Repeatable high-velocity, reverse, direction-reversal and arbitrary-seek stress tests with miss/underrun telemetry |
| High | Codec-wide paged random access | Decoder seek behaviour differs between WAV, AIFF, FLAC, OGG and MP3/VBR | Long-file seek/sample-parity and damaged-file tests for each supported codec |
| High | Manager saturation and replacement races | The manager has two workers and four source contexts; simultaneous loads, cancellation and destruction must remain safe | Stress test four live sources, repeated replacement, queue pressure, worker starvation and teardown under load |
| Medium | Fixed cache quotas and no dynamic borrowing | One deck cannot use spare cache capacity from another; four contexts are the fixed maximum | Measure real workloads before considering quota borrowing or a more complex scheduler |
| Medium | Waveform coarse band aggregation | Coarse min/max preserves peaks, but band magnitudes use max-child aggregation rather than exact RMS recomputation | Compare waveform appearance against representative music and decide whether exact coarse RMS is worth the storage/CPU cost |
| Medium | Full-file integrity is deferred | A paged track is activated after the first two pages; a later page can still fail during playback | Validate damaged/truncated files and user-visible recovery behaviour across distant pages |
| Medium | Analysis is heuristic | BPM/key estimates are not guaranteed for live or variable-tempo music | Corpus-based accuracy assessment; user can always correct the grid |

## Audit acceptance checklist

- [ ] Exact branch HEAD has a successful Windows build and full Windows workflow.
- [ ] Exact branch HEAD has successful Linux standalone, TSan, ASan/UBSan and MP3 fixture jobs.
- [ ] Self-test report contains no failures, including the sparse 50-minute and two-source contention cases.
- [ ] No audio callback path performs I/O, allocation, blocking or lock acquisition.
- [ ] Manager registration, queue overflow, cancellation and teardown have been reviewed under stress.
- [ ] Long-file random access has been exercised across supported codecs.
- [ ] Physical audio hardware has been used for extended two-deck playback and scratch testing.
- [ ] Documentation and package metadata describe the exact tested commit.
- [ ] Human review approves any merge or release decision.

## Files to review

- [Audio source architecture](AUDIO_SOURCE_ARCHITECTURE.md) — storage, manager, worker and waveform design.
- [Known limitations](KNOWN_LIMITATIONS.md) — canonical implementation and verification boundaries.
- [Windows build and CI scope](BUILD_WINDOWS.md) — toolchain and platform details.
- [Test checklist](TEST_CHECKLIST.md) — manual verification steps.

## Branch boundary

This work is isolated to `audit/audio-source-architecture`. It does not merge to `main`, create a release, or replace the published v0.1.0 package. Keep the audit branch as the proving ground until the acceptance checklist is satisfied.
