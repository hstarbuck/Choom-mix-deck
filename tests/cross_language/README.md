# Cross-language AutoMix differential experiment

**Experiment:** RUST-01  
**Status:** Verified on Windows and Ubuntu; latest expanded coverage is running in Actions.  
**Purpose:** Compare a Rust standard-library implementation of selected pure AutoMix primitives against the actual C++ production header. This is a reference/verification experiment only; it does not link Rust into CHOOM or alter the application.

## Covered production logic

- AutoMix state-machine event transitions, hold/resume, takeover, stop, fail and reset;
- startup reconciliation for two loaded/playing decks, including programme order and adjacent preloaded tracks;
- manual-pause classification from loaded/playing/ended/observed state;
- next-or-just-crossed-bar calculation;
- octave-aware tempo matching and pitch-range selection;
- independent OUT/IN transition timing;
- crate handoff planning, including end-of-sequence behaviour;
- equal-power envelope progress and gains;
- transition-window evaluation and late-window recovery.

The C++ harness includes `src/engine/AutoMixCore.h` directly. The Rust candidate independently implements the same public behaviour. The Python runner feeds identical deterministic cases to both executables and compares every output field with a strict floating-point tolerance.

## Reproduction

Requirements: C++17 compiler, CMake 3.22+, Rust stable toolchain, Python 3.

From the repository root:

1. Configure and build the reference harness with CMake using `tests/cross_language/cpp` as the source directory.
2. Build the Rust candidate in `tests/cross_language/rust` in release mode.
3. Run `tests/cross_language/compare.py`, passing the full paths to the C++ and Rust executables.

The CI workflow performs these steps on Windows and Ubuntu. Rust unit tests run before the differential comparison.

## Case generation

The runner uses a fixed random seed and includes explicit boundary cases plus generated cases:
- exhaustive deck loaded/playing/index combinations for startup reconciliation;
- all state-machine event sequences through length three plus 1,200 seeded longer sequences;
- all 16 stopped-deck manual-pause input combinations;
- beat positions around bar boundaries, negative positions and large positions;
- BPM values at and beyond supported limits;
- 600 tempo-matching pairs;
- 300 independent OUT/IN timing cases;
- deck ownership, invalid indices and crate-end cases;
- envelope progress and invalid durations;
- 500 transition-window cases.

The runner checks process exit status, output row count and each returned field. State acceptance traces are compared as exact string tokens, not numeric approximations. A missing row, malformed output, process failure or numerical mismatch fails CI.

## Interpretation limits

A passing differential comparison establishes parity for the covered pure primitives and generated input domain. It does not establish that Rust is faster, safer in the live application, more maintainable, or suitable for the audio callback. It does not test JUCE integration, live scheduling, physical audio output, or full AutoMix orchestration.

No production integration is proposed by this experiment. A future performance experiment must compare optimized release builds on the same hardware and report distributions, not infer speed from language reputation.

## RUST-05 — Linked C++ / Rust ABI experiment

The isolated `interop` directory builds a Rust static library and links it into a C++ executable that includes the real production `AutoMixCore.h`. It tests ABI versioning, fixed-layout structures, state transitions, startup reconciliation, handoff planning, transition-window decisions, null pointers and invalid events. It also measures paired C++ versus Rust ABI calls. This is a real linked FFI boundary; it remains outside the CHOOM application. See [RUST_FFI_BOUNDARY.md](../../docs/audit/RUST_FFI_BOUNDARY.md). CI execution is pending.
