# RUST-05 — C++ / Rust static-library ABI boundary

**Labels:** AUDIT-RUST, AUDIT-INTEROP, AUDIT-REALTIME, AUDIT-QUALITY  
**Status:** Implemented; awaiting Windows and Ubuntu CI execution.  
**Scope:** Isolated audit executable only. No Rust code is linked into the CHOOM application.

## Question

Can a narrow Rust static library be called from C++ through a stable C ABI while preserving the selected AutoMixCore behaviours, and what does the call boundary cost relative to direct C++ calls?

## Hypothesis

A scalar/pointer-only C ABI with fixed-layout structures can preserve selected pure AutoMix decisions. The call boundary is expected to be small for infrequent message-thread decisions, but may be unjustified for repeated per-sample work. The experiment measures rather than assumes this.

## Implementation

The Rust crate exports:
- ABI version negotiation;
- AutoMix state initialization and event application;
- startup deck reconciliation;
- crate handoff planning;
- transition-window evaluation.

The C++ harness includes the real `src/engine/AutoMixCore.h` and calls the compiled Rust static library. This is an actual linked cross-language call, not two executables that merely happen to agree.

The ABI uses fixed-width integers, `f64`, `repr(C)` structures and caller-owned output memory. The Rust side checks null pointers and event ranges before dereferencing or mutating state. Release builds use `panic = "abort"`; no unwinding crosses the ABI. The exported routines use no heap allocation, file I/O, locks, callbacks or audio-thread ownership.

## Differential checks

The C++ integration executable compares:
- all state event sequences through length three and 1,200 deterministic longer sequences;
- exhaustive startup deck loaded/playing/index combinations across four crate sizes;
- handoff plans across deck, sequence-index and crate-size boundaries;
- transition-window calculations across finite, invalid, boundary and non-finite inputs;
- ABI version, null pointer and invalid event handling.

The Rust unit tests check fixed structure sizes and invalid-input non-mutation. The C++ harness fails on any mismatch.

## Boundary benchmark

Seven paired trials measure one million calls per side for startup reconciliation and transition-window evaluation. The order alternates each trial. Each measurement uses a volatile checksum to prevent dead-code elimination. Both implementations execute in the same C++ process and on the same hosted runner. The C++ reference is wrapped in a no-inline function with the same scalar arguments and caller-owned result structure as the exported Rust function; this prevents the optimizer from inlining away the C++ call while measuring the Rust ABI call. Checksums must match on every trial. The workflow also records the Rust static-library archive, C++ reference executable and linked FFI audit executable sizes. Raw timings are retained as a CI artifact.

The benchmark is a screening measure, not a production performance claim. Hosted-runner noise, compiler differences, and the benchmark's narrow call shapes must be considered. The ABI calls include scalar argument passing and caller-owned result structures, but do not model IPC, serialization, dynamic loading, or an audio callback.

## Acceptance and limits

A pass establishes ABI-level behavioural parity for the covered functions on the stated Windows and Ubuntu toolchains. It does not establish:
- complete AutoMix controller parity;
- safe invocation from the real-time audio callback;
- JUCE application integration or packaging readiness;
- useful end-to-end speedup;
- acceptable static binary footprint for a production Windows release.

No production integration is authorised by this experiment. A production proposal would still need a demonstrated product problem, clean-checkout packaging, dependency/licence review, lifecycle and crash-containment analysis, and real device-backed audio testing.

## Verified results

**Workflow:** [#52266230724](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52266230724)  
**Tested commit:** `30042249e9d658287dc8bbd922296fd080d00afd`  
**Result:** Windows Server 2022 and Ubuntu 24.04 passed.

Each platform passed four Rust unit tests and 29,499 C++-to-Rust differential cases:
- 2,663 state-machine event sequences;
- 3,136 startup-reconciliation combinations;
- 11,220 handoff-plan combinations;
- 12,500 transition-window cases.

Every benchmark trial produced matching C++ and Rust checksums. The benchmark used seven paired trials of one million calls per implementation per operation. The C++ reference was wrapped in a no-inline function with the same ABI-shaped inputs and output structure.

| Platform | Operation | C++ median | Rust FFI median | Rust/C++ |
|---|---|---:|---:|---:|
| Ubuntu 24.04 | Startup plan | 4.358 ms | 6.202 ms | 1.423x |
| Ubuntu 24.04 | Transition window | 21.173 ms | 22.724 ms | 1.073x |
| Windows Server 2022 | Startup plan | 8.743 ms | 8.533 ms | 0.976x |
| Windows Server 2022 | Transition window | 50.346 ms | 31.112 ms | 0.618x |

The timings cover one million calls. Rust was slower on both measured operations in Ubuntu, while on Windows it was effectively tied for startup planning and faster for transition-window evaluation. The strong platform/compiler split prevents a general claim that Rust is faster. These are hosted-runner measurements, not local CHOOM hardware results.

### Footprint observations

| Platform | C++ reference executable | Rust static archive | Linked FFI audit executable |
|---|---:|---:|---:|
| Ubuntu 24.04 | 36,776 B | 24,051,944 B | 5,614,032 B |
| Windows Server 2022 | 40,448 B | 13,239,750 B | 40,960 B |

These are sizes of the small standalone audit harness, not a measurement of the incremental size of the actual CHOOM application. The platform difference in linked executable size is itself a reason to measure the real application before any packaging decision.

Machine-readable medians, ratios, sizes and case counts are retained in [RUST-05-summary.json](results/RUST-05-summary.json). Raw per-platform benchmark output remains available as artifacts from workflow #52266230724.

### Final strict-warning verification

The completed experiment was re-run after making the Windows FFI harness warning-fatal. [Workflow #52266775790](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52266775790), tested commit `3032555e55e94a9c10718d296f9a061bbef51f16`, passed on both platforms with MSVC `/W4 /WX` and GCC `-Wall -Wextra -Wpedantic -Werror`. The Rust unit tests and linked FFI suite passed again. The benchmark values above are from the completed seven-trial run #52266230724; the final run verifies the warning-clean source and test suite.
