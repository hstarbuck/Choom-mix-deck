# Cross-Language Experiment Log

## RUST-01 — AutoMix primitive differential

**Labels:** AUDIT-RUST, AUDIT-REALTIME, AUDIT-QUALITY  
**Status:** Verified — Windows and Ubuntu passed.  
**Branch:** `audit/cross-language-workshop`

### Question

Can a separate Rust implementation reproduce selected pure AutoMix calculations in CHOOM's production C++ header, with a deterministic differential test that can run on Windows and Linux?

### Baseline inspected

- Source: `src/engine/AutoMixCore.h` on main commit `28da2ff226e79f7e96fcc6fdbd39b7a2bdec9901`.
- The header explicitly describes its primitives as deterministic and free of JUCE objects, audio I/O, allocation and thread ownership.
- It contains the production rules for bar-boundary timing, tempo matching, OUT/IN timing, crate handoff, envelope gains and transition-window recovery.

### Candidate implementation

- Rust 2021, standard library only; no third-party crates.
- C++ reference harness includes the production header directly.
- Python deterministic runner feeds the same test cases to both executables and compares each output field.
- The test corpus includes explicit boundary cases and seeded generated cases across six operation groups.
- The Rust crate has independent unit tests for octave-equivalent tempo, crate exhaustion, equal-power envelopes and late bar-boundary handling.
- A GitHub Actions workflow is defined for Windows 2022 and Ubuntu 24.04.

### Acceptance criteria

1. Both harnesses compile in release mode.
2. Rust unit tests pass.
3. Both processes accept the complete deterministic corpus and return one output row per input.
4. Every result agrees within 1e-10 relative/absolute floating-point tolerance.
5. Windows and Linux runs both pass on the same branch revision.

### Current result

**PASS on both platforms.** GitHub Actions run [#52261343428](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52261343428), head commit `e47642141b43406a0d7aa11a17ad6436545754e9`. Windows 2022 and Ubuntu 24.04 each built the C++ production-header harness and Rust release candidate, passed the Rust unit tests, and compared 1,643 deterministic cases. Both differential runs reported: `PASS: 1643 deterministic differential cases; C++ reference and Rust candidate agree within 1e-10 relative/absolute tolerance.` Both jobs concluded success.

### Interpretation

A pass establishes parity for these pure functions over the tested inputs. It does not establish a performance advantage, live engine integration, audio-thread suitability, whole AutoMix orchestration parity or a reason to replace C++.

### Next steps

- Obtain and inspect Windows and Linux Actions logs.
- Correct any compile, semantic or test failures before treating the experiment as complete.
- Only after parity passes, decide whether a separate optimized benchmark is justified.
- Do not add Rust to the shipped application on the strength of parity alone.

## PY-01 — Musical-analysis candidate assessment

**Labels:** AUDIT-PYTHON, AUDIT-QUALITY  
**Status:** Source-inspected; corpus and executable comparison not yet available.

The current C++ analyzer is substantive and already runs off the audio callback. BPM analysis uses a log-magnitude spectral-flux onset envelope, autocorrelation/comb tempo candidates, fine BPM/phase fitting, time-domain onset refinement and low-frequency downbeat scoring. Key analysis uses downsampled audio, FFT chroma aggregation and rotated major/minor profile correlation. Paged-track analysis reopens the decoded backing file and analyses a bounded 240-second window under the decode budget.

A Python experiment must therefore test a defined alternative or additional capability against this implementation. Reimplementing an analyzer and comparing only against synthetic tones would not establish real-world improvement.

**Decision at this stage:** Python is approved as a research environment, not a production dependency. Before implementation, assemble a labelled and legally redistributable corpus with tempo, beat phase/downbeat and key annotations, plus explicit ambiguous/unknown cases. Keep synthetic fixtures for controlled error tests, but do not treat them as a substitute for real music.

## TS-01 — Interaction/visualisation candidate assessment

**Labels:** AUDIT-TYPESCRIPT, AUDIT-BASELINE  
**Status:** Source-inspected; TypeScript rejected for the current Field because an equivalent native JUCE implementation already exists.

CHOOM is a native JUCE desktop application. Its build disables JUCE web browser and CURL support, and its current UI is native JUCE components. Introducing TypeScript would therefore add a browser/runtime or a separate-process boundary rather than simply changing an existing web frontend.

**Decision at this stage:** Do not create a generic TypeScript demo. First identify a concrete Field or visualisation interaction that is difficult or expensive to express in native JUCE. If such a target is identified, compare a complete native JUCE implementation and a complete TypeScript implementation against the same interaction requirements, then measure input latency, frame time, memory, startup, accessibility and packaging. Until then, TypeScript remains an assessed option, not an implementation target.

## RUST-02 — Paired release microbenchmark

**Labels:** AUDIT-RUST, AUDIT-QUALITY  
**Status:** Screening benchmark passed; per-primitive follow-up required.  
**Workflow:** [#52261953587](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52261953587)  
**Tested commit:** `e1c2f9cdeae59de7412811985617bffa39aaa774`

The C++ and Rust release executables ran seven paired trials of 500,000 iterations of the same six-operation AutoMix primitive workload on each platform. Checksums matched exactly in every trial. The first run was discarded because Rust LTO was enabled while C++ did not use LTO. The corrected run disabled Rust LTO.

- Ubuntu 24.04: C++ median 0.043774 s; Rust median 0.036480 s; paired Rust/C++ median ratio 0.834.
- Windows Server 2022: C++ median 0.164776 s; Rust median 0.093572 s; paired Rust/C++ median ratio 0.567.

This is a hosted-runner screening result, not a production speed claim. The combined benchmark does not identify which primitive accounts for the difference and excludes integration/interop overhead and real-time audio. Raw results and compiler/runtime metadata are retained in [RUST-02.json](results/RUST-02.json); analysis is in [RUST_BENCHMARK_RESULTS.md](RUST_BENCHMARK_RESULTS.md).

**Next:** Split the benchmark by primitive and repeat on controlled local Windows hardware before drawing any implementation conclusion.

## RUST-03 — Per-primitive AutoMix microbenchmark

**Labels:** AUDIT-RUST, AUDIT-QUALITY  
**Status:** Verified hosted-runner screening benchmark.  
**Workflow:** [#52262517169](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52262517169)  
**Tested commit:** `edcfbd8f96e47fffe8f2cf96d0dc33750fe9ea56`

Six primitive groups were measured separately: bar-boundary calculation, tempo matching, OUT/IN timing, crate handoff, fade envelope and transition window. Each ran 5,000,000 iterations per trial, seven paired trials, with alternating order and a checksum equality requirement. Windows and Ubuntu both passed the differential suite and benchmark workflow.

Rust/C++ median runtime ratios (below 1.0 means Rust faster):

| Primitive | Ubuntu 24.04 | Windows Server 2022 |
|---|---:|---:|
| Bar-boundary | 1.301x | 0.857x |
| Tempo match | 0.845x | 0.569x |
| OUT/IN timing | 1.119x | 0.417x |
| Crate handoff | 0.788x | 0.419x |
| Fade envelope | 0.717x | 0.576x |
| Transition window | 0.683x | 0.452x |

The result is platform/compiler dependent: Rust was slower for two primitives on Ubuntu but faster for all six on Windows. This does not justify a language-wide performance claim or production port. See [RUST_PRIMITIVE_BENCHMARK.md](RUST_PRIMITIVE_BENCHMARK.md) and [RUST-03-summary.json](results/RUST-03-summary.json).

Development correction: run #52262478651 caught a stale Rust benchmark CLI dispatch during the per-primitive refactor. The dispatch was corrected in commit `edcfbd8f96e47fffe8f2cf96d0dc33750fe9ea56`; the subsequent cross-platform run #52262517169 passed. The failed intermediate run remains visible as part of the audit trail.

## RUST-04 — AutoMix state machine and startup differential

**Labels:** AUDIT-RUST, AUDIT-REALTIME, AUDIT-QUALITY  
**Status:** Verified on Windows and Ubuntu.  
**Workflow:** [#52263195536](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52263195536)  
**Tested commit:** `628306b0a2a9873937d63fcc409738980f7271d0`

The Rust reference now also implements the production `AutoMixStateMachine`, startup reconciliation and manual-pause classifier. The differential corpus covers all event sequences of length one to three, 1,200 seeded longer sequences, every two-deck loaded/playing/index combination across four crate sizes, all sixteen manual-pause input combinations, and the original timing/tempo/fade corpus.

**Result:** 7,458 cases passed on each platform within the numerical tolerance. State-machine acceptance traces are compared as exact string tokens. Windows and Ubuntu passed C++/Rust builds, Rust unit tests, differential tests and the per-primitive benchmark workflow. See [RUST_STATE_MACHINE_PARITY.md](RUST_STATE_MACHINE_PARITY.md) and [RUST-04.json](results/RUST-04.json).

**Boundary:** This verifies pure AutoMixCore behaviour only. It does not verify MainComponent orchestration, message-thread timers, asynchronous deck loading, real playback, audio callback deadlines, device I/O or interop. No Rust runtime is linked into CHOOM.

## RUST-05 — linked C++ / Rust static-library ABI

**Labels:** AUDIT-RUST, AUDIT-INTEROP, AUDIT-REALTIME, AUDIT-QUALITY  
**Status:** Implemented; awaiting hosted CI.  
**Scope:** Isolated audit executable; no Rust code linked into CHOOM.

A new Rust static library exposes a narrow versioned C ABI for state-machine events, startup deck reconciliation, handoff planning and transition-window evaluation. A C++ executable includes the real production `src/engine/AutoMixCore.h` and links the Rust library. The harness compares outputs and exercises null pointers, invalid event values, fixed-layout structures and ABI version negotiation. It also runs seven paired trials of one million calls for startup and transition-window operations, alternating implementation order and retaining raw timings.

The Rust API uses fixed-width scalar types, caller-owned output structures and no allocation, I/O, locks or callbacks in exported routines. Rust release panics abort rather than unwind across the C ABI. This is an isolated integration experiment, not a CHOOM application dependency.

**Evidence status:** Source and workflow are committed; Windows/Ubuntu CI execution and benchmark results are not yet verified. See [RUST_FFI_BOUNDARY.md](RUST_FFI_BOUNDARY.md).

### RUST-05 correction record

The first linked ABI run on Ubuntu failed the transition-window differential after state, startup and handoff comparisons passed. The failing edge was a non-finite or negative schedule-lead input: the native `autoMixEffectiveScheduleDelay` contract returns zero for invalid inputs, while the first Rust translation incorrectly preserved the valid bar delay. The Rust implementation was corrected to match the production fallback and a focused Rust unit test was added. The subsequent linked ABI run #52265598271 passed on both Windows and Ubuntu. A later benchmark-harness editing error caused run #52265747947 to fail at C++ compile time; the harness was rewritten in full with checksum assertions and compile-time ABI layout checks. The latest run #52265951287 is validating that corrected harness and retaining static-library/executable sizes.

### RUST-05 verified result and decision

**Final verified run:** [#52266230724](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52266230724), tested commit `30042249e9d658287dc8bbd922296fd080d00afd`. Both Windows Server 2022 and Ubuntu 24.04 passed. Each platform passed four Rust unit tests and 29,499 linked differential cases (2,663 state, 3,136 startup, 11,220 handoff and 12,500 transition-window). Every benchmark checksum matched.

Seven paired one-million-call trials with matched no-inline C++ wrappers produced these Rust/C++ median ratios: Ubuntu startup 1.423x and transition-window 1.073x; Windows startup 0.976x and transition-window 0.618x. The linked standalone audit executable measured 5,614,032 B on Ubuntu versus 36,776 B for the C++ reference, and 40,960 B on Windows versus 40,448 B for the C++ reference. Rust static archive sizes were 24,051,944 B (Ubuntu) and 13,239,750 B (Windows). These are audit harness sizes, not actual CHOOM package deltas.

**Decision:** The C ABI is technically viable, but no consistent cross-platform performance advantage was established and production package cost remains unmeasured. Keep C++ as the sole production AutoMix implementation. See [RUST_FFI_BOUNDARY.md](RUST_FFI_BOUNDARY.md), [RUST-05-summary.json](results/RUST-05-summary.json) and [DECISION_LOG.md](DECISION_LOG.md).

### RUST-05 final warning-clean verification

The first `/WX` Windows pass correctly exposed four narrowing conversions in the exhaustive startup test matrix. The harness now converts the 0/1 flags explicitly to the fixed-width ABI byte type. Final [workflow #52266775790](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52266775790), tested commit `3032555e55e94a9c10718d296f9a061bbef51f16`, passed both platforms: MSVC `/W4 /WX` and GCC `-Wall -Wextra -Wpedantic -Werror`, four Rust unit tests and the complete linked FFI differential suite. This is the final warning-clean verification for the phase.


## MI-01A — corpus, rights and evidence plan

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-CORPUS, AUDIT-RIGHTS, AUDIT-QUALITY  
**Status:** Source review and corpus architecture specified; acquisition not yet started.  
**Scope:** Research-only; no audio committed and no production impact.

A source review established that no single public corpus provides all required evidence:

- RWC 2.0 (Zenodo DOI 10.5281/zenodo.17177919) provides real audio and annotations across multiple subsets. The Zenodo record explicitly applies CC BY-NC 4.0. It is suitable only for isolated non-commercial research under its attribution terms, not commercial CHOOM redistribution or product use without separate permission.
- UnmixDB is a DJ-mix-oriented generated-mix dataset based on CC-licensed electronic tracks with ground truth. It is a conditional candidate for mix-to-track alignment and transition-mechanics validation. Exact record-level licence and source-item provenance must be captured before acquisition. Generated transitions are not human musical-preference ground truth.
- SALAMI provides more than 2,200 structural annotations across more than 1,300 tracks, but the underlying audio is not generally shareable. It is annotation-only; no audio acquisition is authorised by the annotation access.
- FMA and MTG-Jamendo are expansion candidates, not blanket-cleared audio sources. Every selected recording needs its own licence and attribution check.
- The Werthen-Brabants DJ mix evaluation artefact is quarantined until its external download's redistribution rights are established.
- Published 1001Tracklists DJ-mix analysis is a methodological reference, not permission to scrape or redistribute mixes.

A three-layer design separates (A) track-analysis ground truth, (B) known-construction transition mechanics, and (C) human preference. Artist/composition-disjoint splits, SHA-256 manifests, explicit unknown-rights exclusion and held-out freeze are required. The rights ledger records exact licence, commercial-use, modification and redistribution permissions for each audio item.

**Decision boundary:** The plan is specified, but the corpus is not acquired, hashed, mapped or validated. MI-01A is not marked complete. See [MI_01A_CORPUS_AND_RIGHTS.md](MI_01A_CORPUS_AND_RIGHTS.md).

## MI-01B — blinded human annotation protocol

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-ANNOTATION, AUDIT-HUMAN-EVAL, AUDIT-QUALITY  
**Status:** Protocol specified; pilot and annotation collection have not started.

The protocol defines directed outgoing/incoming track windows, overlap duration and intended transition shape as the annotation unit. At least two independent annotators rate each item without seeing algorithm identity, candidate rank or model score. A separate adjudication record preserves original disagreement.

Ratings cover rhythmic continuity, phrase/structural fit, low-frequency interaction, vocal interaction, energy trajectory, texture/density and overall musical usefulness. Intent and failure-risk tags preserve context. A pairwise preference task compares two candidates for the same directed pair, with balanced presentation order and tie/neither/cannot-judge outcomes.

The protocol sets pilot, development and held-out minimum targets; artist/composition-disjoint splits; randomized presentation manifests; duplicate trials; pseudonymous annotator metadata; weighted agreement and intra-rater consistency reporting. These are design targets, not completed annotations or results.

**Decision boundary:** No human ratings exist yet and no preference metric is claimed. See [MI_01B_HUMAN_ANNOTATION_PROTOCOL.md](MI_01B_HUMAN_ANNOTATION_PROTOCOL.md).

### MI-01 next execution gate

Before feature extraction: verify the exact UnmixDB Zenodo record and file-level provenance, create a rights-reviewed RWC item manifest, map RWC annotation IDs to exact audio versions, and produce a deterministic local corpus validator. Only then can MI-01C establish a reproducible baseline. Do not upload audio to Git or treat non-commercial RWC material as cleared for commercial product use.


### MI-01A rights correction — UnmixDB record inspection

Direct inspection of the Zenodo record (DOI 10.5281/zenodo.1422385) confirms its declared licence is **CC BY-NC-ND 4.0**, not a generic unrestricted Creative Commons licence. The record describes automatically generated, beat-synchronous mixes with source-track, cue-point, BPM and speed-factor ground truth. This makes it technically valuable for read-only transition reconstruction, but its non-commercial and no-derivatives terms materially constrain use. MI-01A now treats UnmixDB as a conditional local research input only; no adapted audio, repackaged audio or derivative mixes may be redistributed under this plan. This correction is retained explicitly rather than silently relying on the source repository's shorter description.


## MI-01A — local corpus manifest validator

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-CORPUS, AUDIT-RIGHTS, AUDIT-QUALITY  
**Status:** Implemented; final cross-platform validator suite passed.  
**Production impact:** None. Tool is offline and standard-library-only.

Implemented `tools/mi01/validate_corpus.py` and its usage/manifest contract in `tools/mi01/README.md`. The validator checks:

- required corpus/source/file/rights metadata and explicit rights values (unknown rights are rejected);
- SHA-256 of each local audio file and unique asset IDs, paths and content hashes;
- path containment under the declared local audio root;
- positive duration/sample-rate/channel metadata;
- RWC CC BY-NC and UnmixDB CC BY-NC-ND restriction declarations;
- artist and composition disjointness across development, validation and held-out splits;
- exact annotation-to-audio SHA-256 mapping and verified annotation status.

The final eight-test standard-library suite passed on Windows Server 2022 and Ubuntu 24.04 in [workflow #52275685251](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52275685251), tested commit `5533f8869a9a18bd05cf872380d09b93898635d2`. The tests exercise valid manifests, hash mismatch, artist leakage, unknown rights, path traversal, annotation mismatch, no-derivatives restrictions and malformed enum types. The first malformed-type run exposed an unguarded split membership check; the validator was corrected to reject malformed split values without crashing, and the follow-up run passed on both platforms. The failed run remains part of the audit trail.

**Boundary:** Test byte fixtures exercise manifest validation only; they are not audio, music-analysis or transition-quality evidence. A passing manifest validator cannot establish that a licence has been interpreted correctly or that annotations are musically accurate. No RWC or UnmixDB audio has been acquired, hashed or mapped yet.


### MI-01A source-mapping inspection — RWC and UnmixDB

Repository-level inspection sharpened the acquisition plan:

- RWC 2.0 `metadata.csv` uses `RWCID`; the maintainers document that appending `.wav` yields the released audio filename. The metadata includes tempo, artist, genre, manually annotated `audio_start` / `audio_end`, and duration.
- Curated RWC beat files are named by matching track IDs (for example `RWC_P001.csv`). The documented format is semicolon-separated: beat time in seconds plus a downbeat flag. The current tree contains 100 RWC-P beat files. This makes a reproducible RWC-P mapping technically straightforward, subject to checking the actual downloaded WAV version and SHA-256.
- Rights are not interchangeable across RWC components. The RWC 2.0 audio record and curated preprocessed annotation repository declare CC BY-NC 4.0. The separate original AIST annotation archive README says research-only and no redistribution without prior permission. Those archive annotations therefore require their own rights ledger entries and must not be assumed to inherit the newer CC BY-NC grant.
- UnmixDB's official Zenodo record declares CC BY-NC-ND 4.0. Its label files describe track start/stop, fade-in/fade-out intervals, cutpoints, BPM and speed factors; cue files describe cue-in, cue-out and join points. The maintainers' v1.1 good-mix list filters broken mixes and excessive-silence cases. Use it only as a read-only non-commercial technical benchmark after rights review.

This is source inspection, not audio acquisition. No file hashes or audio/annotation identity matches have been generated yet.


## MI-01A — RWC-P local manifest builder

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-CORPUS, AUDIT-RIGHTS, AUDIT-QUALITY  
**Status:** Implemented; 13-test suite passed on Windows and Ubuntu.  
**Production impact:** None. Offline local corpus tooling only.

Implemented `tools/mi01/build_rwc_manifest.py` for the currently verified RWC-P mapping. It reads the official semicolon-delimited RWC metadata, resolves each `RWCID` to exactly one `.wav` file and one matching curated beat CSV, reads WAV header metadata, checks duration against the published metadata, calculates SHA-256, attaches separate CC BY-NC 4.0 audio and curated-annotation rights records, and assigns deterministic artist-disjoint development/validation/held-out splits. It fails closed on missing or ambiguous files, missing artist/ID data, malformed metadata and material duration mismatch.

The builder is deliberately restricted to RWC-P because that subset has a verified one-to-one mapping for all 100 curated beat CSVs. RWC-P is a narrow Popular/J-pop pilot, not a representative multi-genre corpus. RWC-G/J/R are not enabled until their annotation filename mappings are independently verified; RWC-C has split/suffix cases and is not treated as a one-file-per-track mapping.

The CI suite now runs 13 tests on Windows Server 2022 and Ubuntu 24.04. Final MI-01 jobs passed in [workflow #52276229609](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52276229609), tested commit `338f41c77f14da50cceab489c94c9aac2d812566`. The builder tests cover manifest creation, audio hashing, separate rights declarations, stable artist split assignment, missing beat annotation and audio/metadata duration mismatch. The validator tests cover hash mismatch, artist leakage, unknown rights, path traversal, annotation hash mismatch, separate annotation rights, malformed field types and CC BY-NC-ND restrictions.

### MI-01A implementation correction trail

CI first caught a fixture-helper signature mismatch. The next run caught that two synthetic WAV test fixtures had identical byte content, correctly triggering the validator's duplicate-content-hash guard. The fixtures were changed to distinct WAV payloads; the final 13-test suite passed on both platforms. These are test-fixture corrections, not changes to the corpus rules.

**Boundary:** This verifies local manifest construction against controlled test fixtures. No RWC audio archive has been downloaded or processed yet; no 100-track manifest, source hash ledger or evaluation split has been produced. The builder does not decode audio or evaluate music.


### MI-01A annotation-format correction — RWC beat index

Inspection of actual RWC-P beat CSVs (including `RWC_P001.csv` and `RWC_P023.csv`) confirmed columns `t;beat`. The second field is a beat-in-bar index (the inspected examples cycle 1–4, with 1 marking the downbeat), **not a binary downbeat flag**. The corpus documentation and local-tool instructions were corrected before any evaluation code was written. This distinction is important: beat-event matching and downbeat classification are separate metrics.


## MI-01C — current analyzer baseline contract

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-BASELINE, AUDIT-BEAT-GRID, AUDIT-QUALITY  
**Status:** Source-inspected and pre-registered; execution awaits the local RWC-P corpus.

The production baseline was inspected directly in `src/analysis/BpmAnalyzer.cpp`, `BpmAnalyzer.h` and `TrackData.h` on mainline v0.1.4. CHOOM's BPM path already performs spectral-flux onset analysis, autocorrelation/comb tempo candidate search, fine tempo/phase refinement, waveform-onset timing refinement and a low-frequency four-beat downbeat-phase estimate. It caps analysis at 240 seconds. The key path uses chroma/profile correlation, but RWC-P has no key labels; key accuracy is explicitly excluded rather than inferred from chords or genre.

The RWC-P beat CSV contract is `t;beat`: time in seconds plus beat-in-bar index, with 1 marking the downbeat. The evaluation plan now defines octave-aware tempo error, beat-event precision/recall/F1, downbeat F1, circular bar-phase error, coverage, confidence ranking and artist-cluster uncertainty intervals. Predicted beat events must include negative integer grid indices so the three non-downbeat beats preceding the first downbeat are not omitted. The 240-second cap and narrow J-pop subset are explicit coverage limits.

See [MI_01C_BASELINE_EVALUATION.md](MI_01C_BASELINE_EVALUATION.md). No baseline score has been generated and no C++ analyzer behaviour has been changed.


## MI-01D — offline synthetic production-analyzer harness

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-OFFLINE, AUDIT-BEAT-GRID, AUDIT-BASELINE  
**Status:** Implemented; first cross-platform CI execution pending.  
**Production impact:** None.

The RWC archive download was deferred because its 13.4 GB size is unsuitable for the user's internet plan. The next experiment therefore uses deterministic PCM generated locally at test runtime. No music corpus, external audio file or network download is required.

Added `tests/mi01/synthetic`, a JUCE-backed C++ harness that compiles the production `src/analysis/BpmAnalyzer.cpp` and feeds it six known-tempo, 20-bar drum arrangements at 32/44.1/48 kHz. Fixtures include a strong first-beat low-frequency kick, quieter remaining kicks, snare-like accents, offbeat hats, controlled swing and non-zero first-downbeat offsets. The harness emits per-case JSONL with expected/actual BPM, circular downbeat-phase error and confidence-like score. Thresholds are predeclared at <=1 BPM and <=120 ms phase error.

A Windows/Ubuntu CI job builds and runs the harness and retains only compact numeric JSONL artifacts. The signal generator is controlled test material, not a claim about real music. No pass/fail result is recorded until the first workflow run completes.

**Boundary:** This evaluates a defined synthetic signal family only. It cannot establish real-recording accuracy, human mixing preference or transition quality. No CHOOM production source was modified.


## MI-01E — first explainable pairwise evaluator core

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-PAIRWISE, AUDIT-QUALITY  
**Status:** Evaluator and bounded PCM window feature extraction implemented; cross-platform CI verification pending.  
**Production impact:** None.

Added `tools/mi01/pairwise.py` and `tests/mi01/test_pairwise.py`. The evaluator accepts a directed candidate window pair with six separately supplied normalized feature-fit values (mechanical, phrase, low-frequency, vocal, energy and texture), evidence confidence, usable-audio/overlap durations, hard failures and qualitative risks.

The evaluator:
- validates IDs, duration consistency and normalized numeric ranges;
- treats missing feature evidence as unavailable rather than silently converting it to a zero;
- computes a transparent weighted ranking score over available evidence;
- reports feature coverage, each component, confidence, hard failures, risks and explanation text;
- excludes hard failures from ranking;
- abstains when coverage is below 60% or evidence confidence below 0.35;
- supports explicit feature-family ablation and deterministic ranking.

The initial weights and abstention thresholds are provisional research guardrails, not learned or calibrated values. The score is not a probability. The evaluator does not claim human preference improvement.

Added `tools/mi01/window_features.py` and `tests/mi01/test_window_features.py`. The extractor reads only mono/stereo uncompressed integer-PCM WAV windows, validates requested time ranges and caps each raw read at 32 MiB and requires matching outgoing/incoming window durations. It computes per-channel RMS trajectory (avoiding stereo phase cancellation), a group-averaged-decimation 150 Hz low-band energy proxy, zero-crossing rate and crest factor. Combined with supplied BPM and grid metadata, it emits mechanical, phrase, bass-balance, transition-edge energy and texture fit proxies. It does not pitch-match tracks. Vocal fit is deliberately `None`; there is no vocal detector or source separation. The confidence field is duration-derived and explicitly uncalibrated. Eleven extractor tests cover deterministic measurement, normalized outputs, unknown vocal evidence, tempo difference, matched durations, bounds, silence rejection, truncated-file rejection, stereo phase-cancellation resistance, low-band sensitivity, transition-edge energy sensitivity and grid-phase sensitivity.

These are implementation tests, not evidence that the proxies represent musical quality on real recordings. The next gate is validation against diverse rights-cleared audio and blinded DJ judgements; no production integration is authorized.

Eight unit tests cover complete evidence, hard-failure exclusion, missing evidence, abstention, ablation, deterministic ranking and invalid inputs. The tests are intended to run through the existing cross-platform audit workflow; no local Windows prototype or manual user execution is required.

See [MI-01E Pairwise Evaluator](MI_01E_PAIRWISE_EVALUATOR.md). MI-01E remains open until real-audio feature validity and blinded human evaluation provide evidence.

### MI-01E — Local pairwise experiment runner

Added `tools/mi01/run_pairwise_experiment.py` and `tests/mi01/test_pairwise_runner.py`. The runner consumes a strict JSONL candidate-window manifest, reads WAV files only beneath an explicit local audio root, measures feature proxies, applies the current evaluator, ranks eligible candidates and writes explanations/coverage/abstention to JSONL. Feature-family ablations are supported. It rejects path traversal and escaping symlinks, duplicate candidate IDs, unknown fields, invalid schema versions, malformed numbers and oversized records. It performs no network access or production playback integration. Eight runner tests cover local ranking, path containment, schema strictness, duplicate IDs, ablation reporting and matched-baseline mode. Five additional baseline-comparison tests cover stable same-set results, strategy rank disagreement, hard-failure preservation, duplicate IDs and empty input. Musical validity and human preference remain untested.


### MI-01E — matched B1/B2/B3 strategy comparison

Added `tools/mi01/baseline_compare.py` and `tests/mi01/test_baseline_compare.py`. The experiment runner now accepts `--compare-baselines` and evaluates three declared strategies over one identical set of candidate windows: B1 mechanical + grid-phase compatibility; B2 grid-phase + transition-edge energy; B3 the full currently available evaluator. Output reports per-candidate scores, ranks, abstentions and feature coverage under each strategy. It does not subtract scores across strategies because their feature denominators differ. The mode rejects simultaneous `--ablate` use so each comparison remains interpretable. Five strategy tests cover deterministic same-set output, differing rankings, hard-failure preservation, duplicate IDs and empty input; two runner integration tests exercise comparison output and incompatible flag rejection. These controlled fixtures validate implementation only. No real-audio or human-preference conclusion is available, and no production CHOOM code changed.


### MI-01F — blinded human preference evaluation tooling

Added `tools/mi01/human_eval.py` and its tests. The tool accepts a manifest of already-rendered WAV candidates grouped by the same outgoing/context decision, creates exhaustive pairwise ballots with seeded left/right randomization, emits listener-facing ballots separately from the restricted candidate identity key, and hashes/validates each local clip. It rejects duplicate IDs, malformed records, unreadable WAVs, path traversal and symlink escapes. Response validation rejects unknown ballots and duplicate listener/ballot votes while preserving left/right/tie counts. The protocol requires metadata-scrubbed neutral clips, independent listeners, frozen responses before unblinding and held-out evaluation before calibration. It does not render audio, connect to CHOOM, upload files or claim statistical significance. The number of ballots is n(n-1)/2 per comparison group; groups should remain small and meaningful.


MI-01F follow-on: added an unblinding/evaluation command that joins locked listener responses to the restricted ballot key and matched B1/B2/B3 ranking JSONL. It reports per-strategy pairwise agreement, decisive-vote denominator, correct ordering, abstention/unranked votes and ties. Ties are excluded from the decisive denominator; abstentions are reported rather than silently scored as wrong. This remains descriptive sample agreement, not statistical significance or population preference. Additional tests cover preference agreement, ties, unranked candidates and unknown ballots.
