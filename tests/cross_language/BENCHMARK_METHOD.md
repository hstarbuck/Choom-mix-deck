# RUST-02 — Matched release microbenchmark method

**Labels:** AUDIT-RUST, AUDIT-QUALITY  
**Status:** Corrected cross-platform screening run passed; per-primitive follow-up required.

## Workload

The C++ and Rust executables perform the same deterministic 500,000-iteration loop. Each iteration evaluates the same six production-primitive groups used by RUST-01: bar scheduling, tempo match, OUT/IN timing, crate handoff, equal-power envelope and transition-window planning. Both implementations accumulate the same numeric checksum. A checksum mismatch fails the benchmark before timing is interpreted.

Each platform warms both executables, then runs seven paired trials with alternating execution order. The executable measures its own steady-state loop using a monotonic clock; process startup is excluded. The Python driver records every raw time and checksum, the per-trial Rust/C++ ratio, medians and platform metadata. The JSON report is uploaded as a GitHub Actions artifact.

## Optimization parity correction

The first run (#52261710123) passed workload checksum validation but is **not accepted as comparative performance evidence** because Rust had link-time optimization enabled while the C++ Release target did not. The corrected run (#52261953587) disabled Rust LTO. Both OS jobs passed; raw results and toolchain metadata are retained in `docs/audit/results/RUST-02.json`. The observed Rust/C++ median ratios were 0.834 on Ubuntu and 0.567 on Windows. These are screening results only; see `docs/audit/RUST_BENCHMARK_RESULTS.md`.

## Interpretation limits

- Windows and Ubuntu runner timings are separate measurements; never compare absolute times across different runner types.
- Hosted runners are virtualized and can be affected by scheduling and host load.
- The loop is a pure-computation microbenchmark, not an audio callback or full AutoMix playback benchmark.
- A result is specific to this workload and toolchain. It cannot establish that Rust is generally faster than C++.
- No performance-based production decision is allowed from a single hosted-runner sample. If a material difference appears, repeat on a controlled local machine and test the actual candidate integration cost.

## Next required experiment

Split the composite loop into per-primitive measurements. A combined result cannot identify the source of the timing difference. Do not use these results to justify production integration until the per-primitive results and a controlled local Windows repeat have been reviewed.
