# Language Evaluation Scorecard

**Status:** Rust parity verified on Windows/Linux; screening microbenchmark indicates lower median time on the tested runners; no production integration approved.

Scores are deliberately blank until experiments are executed. A language is not ranked by popularity or familiarity.

## Candidate assessment matrix

| Dimension | C++ / JUCE baseline | Rust | Python | TypeScript |
|---|---|---|---|---|
| Real-time callback suitability | Existing owner; source-inspected constraints | Not presumed; must prove bounded native integration | Not suitable for callback execution | Not suitable for callback execution |
| Offline musical analysis | Current BPM/key analyzers | Candidate for deterministic native analysis | Primary research candidate | Not a current priority |
| Background orchestration | Existing bounded worker pools | Candidate where safety or deterministic scheduling is demonstrated | Candidate for non-critical analysis services | Candidate only for UI-side work |
| Native UI fit | Existing JUCE UI | No demonstrated advantage | No demonstrated advantage | Requires a justified browser/runtime layer |
| Packaging complexity | Existing release path | Additional toolchain/runtime integration to measure | Interpreter and package/dependency strategy to measure | Browser runtime/bundling strategy to measure |
| Failure isolation | In-process native code | FFI/process boundary design required | Process boundary preferred for containment | Separate renderer/process may add complexity |
| Development/research velocity | Existing codebase | To measure | Likely useful for research; measure actual workflow | To measure against native JUCE prototypes |
| Production decision | Baseline | Open | Open | Open |

## Candidate hypotheses

### Rust — AUDIT-RUST

**H-RUST-01:** A Rust implementation of selected pure AutoMix timing, tempo, handoff and envelope primitives can reproduce the C++ reference behaviour.

Acceptance:
- identical outputs for a shared corpus of valid and invalid state transitions;
- property-based and boundary tests for sequence ownership, handoff timing, invalid BPM/phase, late scheduler wakeups, and crate exhaustion;
- differential test against C++ reference across generated cases;
- no change to live engine until a separate integration proposal passes review.

Failure/rejection:
- semantic drift, additional complexity without measurable quality benefit, or inability to keep one source of truth.

### Python — AUDIT-PYTHON

**H-PY-01:** Python-based offline analysis can identify musical relationships or estimate beat/key information that improves on current CHOOM analysis on a labelled corpus.

Acceptance:
- documented corpus and annotations;
- benchmark against current C++ BPM/key implementation;
- objective metrics and confidence calibration;
- reproducible environment and dependency lock;
- no effect on playback when analysis is unavailable.

Failure/rejection:
- no meaningful accuracy/utility improvement, unacceptable runtime/packaging burden, or recommendations not supported by listening evaluation.

### TypeScript — AUDIT-TYPESCRIPT

**H-TS-01:** A TypeScript-based interaction/visualisation layer can enable a materially better CHOOM interaction than an equivalent native JUCE prototype, with acceptable runtime and packaging cost.

Acceptance:
- a specific user interaction problem identified from CHOOM, not a generic web demo;
- equivalent native prototype or baseline for comparison;
- measurable input latency, frame time, memory, startup, accessibility and offline packaging;
- no duplicated business logic or unsafe control path into the audio engine.

Failure/rejection:
- native UI can achieve the same outcome with lower complexity, browser runtime harms responsiveness, or integration weakens application cohesion.

## Decision rubric

For each candidate, assess 1–5 with written evidence:

1. Musical/product value.
2. Correctness and reliability.
3. Real-time safety / isolation.
4. Performance on representative workload.
5. Developer and maintenance cost.
6. Windows packaging and offline operation.
7. Testability and observability.
8. Long-term dependency and supply-chain risk.

Do not average away a critical failure. A score of 1 in real-time safety or reliability blocks production adoption regardless of total score.

## Current status

| ID | State | Evidence | Next action |
|---|---|---|---|
| H-RUST-01 | **Verified pure-core parity** | Actions run #52263195536: Windows and Ubuntu pass; 7,458 cases per platform cover timing primitives, state machine, startup reconciliation and pause classification | Higher-level controller/orchestration, asynchronous deck loading and live playback remain untested |
| H-PY-01 | Hypothesis | Current C++ BPM/key analyzers source-inspected; no labelled music corpus yet | Define corpus and executable baseline comparison before implementing a candidate |
| H-TS-01 | **Rejected for current Field** | Existing native LivingFieldView already implements the live track/spectral/cue/crossfader visual experience | Reopen only for a concrete unmet interaction requirement that JUCE cannot economically satisfy |

Rust has passed isolated parity and screening benchmark experiments. Neither result passes the production integration gate. No alternative language is approved for production.

### RUST-02 screening benchmark

| Platform | C++ median | Rust median | Rust/C++ ratio |
|---|---:|---:|---:|
| Ubuntu 24.04 | 0.043774 s | 0.036480 s | 0.834x |
| Windows Server 2022 | 0.164776 s | 0.093572 s | 0.567x |

Corrected run #52261953587 used Release builds with Rust LTO disabled and identical workload checksums. Hosted-runner microbenchmark only; per-primitive profiling and controlled local Windows repetition remain required.

### RUST-03 per-primitive screening

| Primitive | Ubuntu Rust/C++ | Windows Rust/C++ |
|---|---:|---:|
| Bar-boundary | 1.301x | 0.857x |
| Tempo match | 0.845x | 0.569x |
| OUT/IN timing | 1.119x | 0.417x |
| Crate handoff | 0.788x | 0.419x |
| Fade envelope | 0.717x | 0.576x |
| Transition window | 0.683x | 0.452x |

This shows platform/toolchain-dependent results, not a general Rust advantage. Keep C++ as the production baseline; next investigate the per-primitive differences and repeat on controlled local Windows hardware.

### RUST-04 expanded pure-core parity

7,458 deterministic cases passed on both Windows and Ubuntu, including exhaustive short state-event sequences, seeded longer sequences, all two-deck startup combinations and all manual-pause input combinations. Exact state acceptance traces were checked. This is still pure-core parity, not full application integration.

### RUST-05 — linked static-library ABI

| Hypothesis | Status | Evidence | Open question |
|---|---|---|---|
| A narrow Rust C ABI can preserve selected AutoMixCore behaviour when called from C++ | **Verified; no production adoption** | Workflow #52266230724: both platforms passed four Rust unit tests and 29,499 linked differential cases; seven paired benchmark trials with checksum agreement | Performance varies by platform/compiler; no consistent benefit. Production integration remains unjustified. |

No production adoption decision is made before CI results and benchmark review.

### RUST-05 verified linked ABI result

The C ABI passes on Windows Server 2022 and Ubuntu 24.04. Seven paired one-million-call trials per operation showed Rust/C++ median ratios of 1.423x (startup) and 1.073x (transition window) on Ubuntu, versus 0.976x and 0.618x on Windows. The linked audit harness was 5.61 MB on Ubuntu versus 36.8 KB for the C++ reference; Windows was 40.96 KB versus 40.45 KB. These are audit harness sizes, not CHOOM application package deltas. The platform split and packaging uncertainty mean C++ remains the production baseline.
