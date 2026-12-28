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
