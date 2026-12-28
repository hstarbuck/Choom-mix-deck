# CHOOM Cross-Language Audit

**Branch:** `audit/cross-language-workshop`  
**Base:** CHOOM v0.1.4 mainline `28da2ff226e79f7e96fcc6fdbd39b7a2bdec9901`  
**Status:** Active investigation; no production language change approved.

## Start here

0. [MI-01 Transition Intelligence Challenge](MI_01_TRANSITION_INTELLIGENCE_CHALLENGE.md) — next product-led research phase: time-varying musical structure, explainable pairwise transition ranking and blinded human evaluation.

1. [Workshop charter](CROSS_LANGUAGE_WORKSHOP.md) — scope, constraints, workstreams and completion standard.
2. [Experiment protocol](EXPERIMENT_PROTOCOL.md) — evidence requirements, measurement and real-time safety gates.
3. [Language scorecard](LANGUAGE_SCORECARD.md) — current candidate assessment and open hypotheses.
4. [Experiment log](EXPERIMENT_LOG.md) — executed experiments and source-inspection findings.
5. [Decision log](DECISION_LOG.md) — append-only architecture decisions.
6. [Python assessment](PYTHON_RESEARCH_ASSESSMENT.md) — current analyzer baseline and labelled-corpus requirement.
7. [TypeScript assessment](TYPESCRIPT_RESEARCH_ASSESSMENT.md) — native Field assessment and decision not to duplicate it.
8. [Rust benchmark analysis](RUST_BENCHMARK_RESULTS.md) — corrected composite benchmark.
9. [Rust per-primitive analysis](RUST_PRIMITIVE_BENCHMARK.md) — platform-dependent timing results.
10. [Rust state-machine parity](RUST_STATE_MACHINE_PARITY.md) — expanded 7,458-case comparison of AutoMix state and startup logic.
11. [Raw benchmark summaries](results/) — machine-readable measurement summaries.

## Workstream labels

- `AUDIT-BASELINE`
- `AUDIT-RUST`
- `AUDIT-PYTHON`
- `AUDIT-TYPESCRIPT`
- `AUDIT-INTEROP`
- `AUDIT-REALTIME`
- `AUDIT-QUALITY`
- `AUDIT-DECISION`

These are stable audit identifiers in the documents and experiment records.

## Current position

- C++17/JUCE 8 remains the production baseline and owns the real-time audio engine.
- Rust has verified standalone parity for selected AutoMix timing primitives, startup reconciliation and state-machine transitions; 7,458 differential cases passed on Windows and Linux. A real linked C++/Rust static-library ABI passed on Windows and Ubuntu (29,499 cases per platform). Its performance varied by platform and no production adoption is approved. Higher-level application orchestration and live playback remain untested.
- Rust benchmark results are workload-, compiler- and platform-dependent. No production port is authorised.
- Python remains an offline research candidate pending a legally redistributable, labelled musical corpus and a callable C++ baseline.
- TypeScript is rejected for the current Field because CHOOM already has a native JUCE implementation connected to real playback state.
- All source, tests, workflows and findings remain on this audit branch. Nothing here changes `main` or the released v0.1.4 product.
