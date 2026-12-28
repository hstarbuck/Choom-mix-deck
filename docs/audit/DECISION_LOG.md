# Cross-Language Workshop Decision Log

Decisions are append-only. Superseded decisions remain visible with a link to the replacement.

## DEC-000 — Preserve the native baseline

**Status:** Accepted  
**Date:** 2026-12-28  
**Decision:** Keep C++17/JUCE 8 as the sole production application and real-time audio foundation during the exploration. Do not rewrite or move playback, device I/O, recording, deck transport, effects, crossfader or AutoMix execution into another runtime as part of this audit.

**Evidence:** The current architecture has explicit audio-thread, message-thread and bounded worker ownership. The callback is designed to avoid blocking locks, file I/O, allocation and worker waits. The project has a Windows application build, native self-tests, UI smoke checks and Linux sanitizer/fixture CI.

**Consequences:** Alternative languages must first operate as isolated research/reference tools or bounded off-thread services. Any proposed production boundary requires its own decision record and integration tests.

## DEC-001 — Establish a multi-language investigation, not a rewrite

**Status:** Accepted  
**Date:** 2026-12-28  
**Decision:** Evaluate Rust, Python and TypeScript against concrete CHOOM problems. Include explicit rejection as a successful outcome.

**Rationale:** Each language may offer a distinct benefit, but every additional runtime creates build, packaging, debugging, security, failure and maintenance costs. No production benefit has yet been demonstrated.

**Consequences:** Candidate scores remain blank until measured. No candidate receives a production role based on intuition alone.

## DEC-002 — Use an audit namespace branch

**Status:** Accepted  
**Date:** 2026-12-28  
**Decision:** Store the workshop on `audit/cross-language-workshop`, based on the verified v0.1.4 main commit.

**Rationale:** The repository already contains branches under `audit/*`; Git ref naming prevents creating a branch literally named `audit` while that namespace is in use. The nested branch preserves the audit namespace and avoids altering existing audit work.

**Base:** `28da2ff226e79f7e96fcc6fdbd39b7a2bdec9901`

## DEC-003 — Rust parity for selected pure AutoMix primitives

**Status:** Accepted finding; no production adoption implied  
**Date:** 2026-12-28  
**Evidence:** [Cross-language Actions run #52261343428](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52261343428), exact tested head `e47642141b43406a0d7aa11a17ad6436545754e9). Windows 2022 and Ubuntu 24.04 passed release builds, Rust unit tests and 1,643 differential cases each. The Rust candidate matched the C++ production-header reference within 1e-10 relative/absolute tolerance.

**Decision:** Accept that Rust can reproduce the selected pure timing, tempo-match, transition timing, handoff, envelope and transition-window primitives. Do not infer a performance advantage, whole-system equivalence, or production suitability. The implementation remains an isolated audit harness.

**Next evidence required:** A separately designed optimized benchmark on identical hardware/build settings, plus broader state-machine/orchestration tests if there is a concrete reason to pursue Rust further.

## DEC-004 — Rust screening benchmark shows a workload-specific timing difference

**Status:** Accepted observation; no production adoption  
**Date:** 2026-12-28  
**Evidence:** Corrected Release-mode run [#52261953587](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52261953587). Seven paired trials of 500,000 iterations per implementation on each OS; all checksums matched. Rust LTO was disabled after the first run was rejected for asymmetric optimization settings.

**Observed medians:** Ubuntu: C++ 0.043774 s, Rust 0.036480 s (Rust/C++ 0.834x). Windows: C++ 0.164776 s, Rust 0.093572 s (Rust/C++ 0.567x).

**Decision:** Record this as a workload-specific screening result only. The combined microbenchmark does not isolate the source of the difference and excludes integration costs, real-time audio deadlines, FFI/IPC, packaging and failure handling. It is not evidence that Rust is generally faster or should replace C++.

**Next evidence required:** Per-primitive timing breakdown and a controlled local Windows repeat. Production integration remains blocked pending a concrete benefit and a separate architecture decision.

## DEC-005 — Rust performance is primitive- and platform-dependent

**Status:** Accepted observation; no production adoption  
**Date:** 2026-12-28  
**Evidence:** Per-primitive Release-mode run [#52262517169](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52262517169), with seven paired trials of five million iterations per primitive and exact checksum agreement.

**Finding:** On Ubuntu, Rust was slower for bar-boundary calculation (1.301x) and OUT/IN timing (1.119x), but faster for tempo matching (0.845x), handoff (0.788x), fade envelope (0.717x) and transition window (0.683x). On Windows, Rust was faster for all six measured primitives, with ratios from 0.857x to 0.417x. The compiler paths differ (GCC/MSVC versus LLVM), so this is not a language-wide result.

**Decision:** No blanket port and no production adoption. Keep C++ as the baseline. The next useful evidence is controlled local Windows repetition and profiling to explain the primitive-level differences. Integration overhead remains unmeasured.

## DEC-006 — Do not add TypeScript to the existing Field

**Status:** Accepted for the current architecture  
**Date:** 2026-12-28  
**Evidence:** Main contains `src/ui/LivingFieldView.h/.cpp`, a native JUCE component driven by real deck snapshots and immutable track peak pyramids. It renders actual track identity, spectral band marks, live position, beat phase, cues and crossfader relation. `docs/experiments/NATIVE_LIVING_FIELD_TEST_2026-12-27.md` records the hands-on acceptance session and failure conditions.

**Decision:** Do not build a TypeScript version of the current Field or add a browser runtime. The native implementation already owns this capability and no specific unmet interaction requirement has been identified.

**Reopen only if:** A concrete future Field interaction cannot be delivered economically in JUCE and a full native-versus-TypeScript comparison can be run against the same acceptance criteria.

## DEC-007 — Rust reproduces selected AutoMix state and startup rules

**Status:** Accepted parity finding; no production adoption  
**Date:** 2026-12-28  
**Evidence:** [Workflow #52263195536](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52263195536), tested commit `628306b0a2a9873937d63fcc409738980f7271d0`. Windows and Ubuntu each passed 7,458 deterministic differential cases, including state-machine event traces, startup reconciliation, manual-pause classification and the previously tested pure timing primitives.

**Decision:** Accept behavioural parity for the covered pure AutoMixCore functions and state/startup rules. This reduces uncertainty about Rust as an isolated reference implementation, but does not establish full AutoMix controller parity, async deck-loading behaviour, live playback safety or an integration benefit.

**Next evidence required:** Only pursue broader Rust orchestration if a concrete CHOOM engineering problem justifies it. Such work must test message-thread scheduling and asynchronous deck loading against the real application controller, with live playback and audio-thread safety separately verified.

## DEC-008 — Rust static C ABI is technically viable, but not approved for production

**Status:** Accepted experiment finding; production integration rejected for now  
**Date:** 2026-12-28  
**Evidence:** [Workflow #52266230724](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52266230724), tested commit `30042249e9d658287dc8bbd922296fd080d00afd`. Windows and Ubuntu each passed four Rust unit tests and 29,499 linked C++/Rust differential cases. Benchmark checksums matched across seven paired one-million-call trials.

**Finding:** The narrow versioned C ABI works on both tested platforms. Performance is compiler/platform dependent: Rust was slower for both operations on Ubuntu (1.423x startup, 1.073x transition-window) but near parity/faster on Windows (0.976x startup, 0.618x transition-window). The small standalone linked audit executable grew from 36,776 B to 5,614,032 B on Ubuntu, while Windows grew from 40,448 B to 40,960 B. These are audit-harness sizes, not the incremental CHOOM package footprint.

**Decision:** Keep C++17/JUCE as the sole production owner of AutoMix. Do not link Rust into CHOOM for these pure timing/ownership functions: there is no consistent cross-platform performance win, and the operational/packaging complexity is not justified by the demonstrated benefit.

**Reopen only if:** A concrete off-thread workload has enough computational weight to justify Rust, and a real application-linked prototype proves a measurable benefit after packaging, lifecycle, crash-containment and device-backed audio validation.

## Pending decisions

- Whether Rust adds measurable value beyond C++ for pure AutoMix planning and verification.
- Whether Python improves musical analysis or recommendation quality enough to justify a runtime.
- Whether TypeScript solves a concrete CHOOM interaction problem better than native JUCE.
- Whether any interop boundary is justified and, if so, whether FFI or a separate process is safer.
- Whether any experiment merits a production implementation proposal.
