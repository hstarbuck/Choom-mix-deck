# CHOOM Cross-Language Audit

**Branch:** `audit/cross-language-workshop`  
**Base:** CHOOM v0.1.4 mainline `28da2ff226e79f7e96fcc6fdbd39b7a2bdec9901`  
**Status:** Active investigation; no production language change approved.

## Start here

0. [MI-01 Transition Intelligence Challenge](MI_01_TRANSITION_INTELLIGENCE_CHALLENGE.md) — product-led research phase: time-varying musical structure, explainable pairwise transition ranking and blinded human evaluation.
1. [MI-01A Corpus and Rights Plan](MI_01A_CORPUS_AND_RIGHTS.md) — source assessment, licensing boundaries, dataset roles, leakage controls and acquisition gate.
2. [MI-01B Human Annotation Protocol](MI_01B_HUMAN_ANNOTATION_PROTOCOL.md) — blinded dual-rater procedure, rating dimensions, pairwise preferences and agreement reporting.
3. [MI-01 local corpus validator and RWC-P builder](../../tools/mi01/README.md) — rights-field, SHA-256, annotation mapping, artist-disjoint split checks and local RWC manifest generation.
4. [MI-01C Baseline Evaluation](MI_01C_BASELINE_EVALUATION.md) — pre-registered comparison against CHOOM's current BPM/beat-grid/downbeat analyzer.
5. [MI-01D Offline Synthetic Evaluation](MI_01D_OFFLINE_SYNTHETIC_EVALUATION.md) — local deterministic PCM signal tests against the production BPM analyzer, with no corpus download.
6. [MI-01E Pairwise Evaluator](MI_01E_PAIRWISE_EVALUATOR.md) — explainable directed transition ranking, bounded PCM window measurements, a local JSONL experiment runner, explicit abstention, feature-family ablations and matched B1/B2/B3 comparisons.
7. [MI-01F Blinded Human Evaluation](MI_01F_BLINDED_HUMAN_EVALUATION.md) — randomized pairwise listening ballots, separated identity key, clip integrity checks and vote validation.
8. [Workshop charter](CROSS_LANGUAGE_WORKSHOP.md) — scope, constraints, workstreams and completion standard.
9. [Experiment protocol](EXPERIMENT_PROTOCOL.md) — evidence requirements, measurement and real-time safety gates.
10. [Language scorecard](LANGUAGE_SCORECARD.md) — current candidate assessment and open hypotheses.
11. [Experiment log](EXPERIMENT_LOG.md) — executed experiments and source-inspection findings.
12. [Decision log](DECISION_LOG.md) — append-only architecture decisions.
13. [Python assessment](PYTHON_RESEARCH_ASSESSMENT.md) — current analyzer baseline and labelled-corpus requirement.
14. [TypeScript assessment](TYPESCRIPT_RESEARCH_ASSESSMENT.md) — native Field assessment and decision not to duplicate it.
15. [Rust benchmark analysis](RUST_BENCHMARK_RESULTS.md) — corrected composite benchmark.
16. [Rust per-primitive analysis](RUST_PRIMITIVE_BENCHMARK.md) — platform-dependent timing results.
17. [Rust state-machine parity](RUST_STATE_MACHINE_PARITY.md) — expanded 7,458-case comparison of AutoMix state and startup logic.
18. [Raw benchmark summaries](results/) — machine-readable measurement summaries.

## Workstream labels

- `AUDIT-BASELINE`
- `AUDIT-RUST`
- `AUDIT-PYTHON`
- `AUDIT-TYPESCRIPT`
- `AUDIT-INTEROP`
- `AUDIT-REALTIME`
- `AUDIT-QUALITY`
- `AUDIT-DECISION`
- `AUDIT-MIX-INTELLIGENCE`
- `AUDIT-CORPUS`
- `AUDIT-RIGHTS`
- `AUDIT-ANNOTATION`
- `AUDIT-HUMAN-EVAL`

These are stable audit identifiers in the documents and experiment records.

## Current position

- C++17/JUCE 8 remains the production baseline and owns the real-time audio engine.
- Rust has verified standalone parity for selected AutoMix timing primitives, startup reconciliation and state-machine transitions; 7,458 differential cases passed on Windows and Linux. A real linked C++/Rust static-library ABI passed on Windows and Ubuntu (29,499 cases per platform). Its performance varied by platform and no production adoption is approved. Higher-level application orchestration and live playback remain untested.
- Rust benchmark results are workload-, compiler- and platform-dependent. No production port is authorised.
- Python remains an offline research candidate; MI-01 now defines a composite evidence plan rather than assuming one dataset can supply all ground truth.
- MI-01A source review identifies RWC 2.0 (CC BY-NC 4.0) for isolated non-commercial research, UnmixDB as a conditional transition-mechanics source, SALAMI as annotation-only, and FMA/MTG-Jamendo as per-track rights-checked expansion pools. No audio corpus has yet been acquired or validated.
- MI-01B specifies blinded independent human ratings and pairwise preferences. Annotation collection has not started; no human preference result is claimed.
- MI-01E now has an offline pairwise evaluator plus a bounded integer-PCM WAV window extractor and a matched B1/B2/B3 strategy-comparison mode. MI-01F adds blinded human pairwise ballot generation and response validation for already-rendered clips; no CHOOM render integration or human preference results exist yet. The comparison uses identical candidate windows and reports per-strategy ranks, scores, abstentions and coverage; it does not compare raw scores across different feature denominators. The extractor measures RMS trajectory, low-band energy, zero-crossing and crest-factor proxies, processes stereo channels independently to avoid phase-cancellation artefacts, BPM/grid metadata supplies mechanical and periodic grid-phase fits (not phrase-boundary detection). Vocal evidence remains unavailable, confidence is duration-derived, and all weights/thresholds remain provisional. No real-corpus validity or human-preference result exists yet.
- The MI-01 local corpus validator checks rights declarations, file hashes, path containment, annotation-to-audio hash mappings and artist/composition split leakage. The 13-test corpus-builder and validator suite passed on Windows Server 2022 and Ubuntu 24.04 (workflow #52276229609). The RWC-P builder resolves local audio/beat files, reads WAV headers and hashes audio; neither tool performs musical analysis or makes legal determinations.
- TypeScript is rejected for the current Field because CHOOM already has a native JUCE implementation connected to real playback state.
- All source, tests, workflows and findings remain on this audit branch. Nothing here changes `main` or the released v0.1.4 product.
