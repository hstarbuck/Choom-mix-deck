# RUST-02 — Paired AutoMix primitive microbenchmark results

**Labels:** AUDIT-RUST, AUDIT-QUALITY  
**Status:** Passed as a screening microbenchmark; not production evidence.  
**Workflow:** [#52261953587](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52261953587)  
**Tested commit:** `e1c2f9cdeae59de7412811985617bffa39aaa774`

## Result

Both platforms completed seven paired Release-mode trials of 500,000 identical composite AutoMix primitive iterations. The C++ and Rust checksums matched exactly on every trial.

| Platform | C++ median | Rust median | Rust/C++ median ratio |
|---|---:|---:|---:|
| Ubuntu 24.04 | 0.043774 s | 0.036480 s | 0.834x |
| Windows Server 2022 | 0.164776 s | 0.093572 s | 0.567x |

Within this particular hosted-runner workload, the Rust candidate had a lower median execution time on both platforms. Do not compare absolute times between Windows and Ubuntu: they used different runner CPU environments.

## Optimization parity

The first benchmark run was explicitly discarded because Rust had LTO enabled while the C++ Release build did not. The corrected run disabled Rust LTO. The tested configurations were:
- Ubuntu C++: GCC 13.3.0; Rust: rustc 1.101.0 / LLVM 23.1.8.
- Windows C++: MSVC 19.44.35230.0; Rust: rustc 1.101.0 / LLVM 23.1.8.
- Both used CMake 3.31.6 and Release builds. Rust release uses one codegen unit.

## What this does and does not show

It shows that the selected Rust translation is capable of matching the C++ outputs and, in this composite microbenchmark, ran faster on the tested hosted runners.

It does **not** show that Rust is generally faster than C++, that a Rust runtime should be shipped with CHOOM, or that moving any code across an FFI/process boundary would improve AutoMix. The test excludes the costs and risks of integration, communication, lifecycle, packaging and failure handling. It also does not measure audio callback deadlines or live playback.

## Next experiment

Split the composite benchmark into per-primitive measurements. Determine whether the difference is concentrated in tempo matching, bar calculation, or another operation. Then repeat on a controlled local Windows machine if the result remains material. Only after that should an implementation boundary be considered.

Raw platform metadata, compiler versions and all seven trial values are retained in [RUST-02.json](results/RUST-02.json).
