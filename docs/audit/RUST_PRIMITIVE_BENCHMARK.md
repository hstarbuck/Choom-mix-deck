# RUST-03 — Per-primitive AutoMix benchmark

**Labels:** AUDIT-RUST, AUDIT-QUALITY  
**Status:** Verified hosted-runner screening benchmark.  
**Workflow:** [#52262517169](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52262517169)  
**Tested commit:** `edcfbd8f96e47fffe8f2cf96d0dc33750fe9ea56`

## Method

The composite workload was split into six independent modes: bar-boundary calculation, tempo matching, OUT/IN timing, crate handoff, fade envelope and transition-window evaluation. Each mode ran 5,000,000 iterations per trial, seven paired trials, with 25,000 warm-up iterations per executable. Execution order alternated. The process measured its own loop duration, excluding process startup. Every paired checksum had to match or the job failed.

The corrected release setup retained Rust LTO disabled. Ubuntu used GCC 13.3.0 against rustc 1.101.0/LLVM 23.1.8; Windows used MSVC 19.44.35230.0 against the same Rust toolchain.

## Results

Ratios below are Rust median divided by C++ median. Less than 1.0 means Rust completed this workload faster; greater than 1.0 means slower.

| Primitive | Ubuntu 24.04 | Windows Server 2022 |
|---|---:|---:|
| Bar-boundary calculation | 1.301x — slower | 0.857x — faster |
| Tempo matching | 0.845x — faster | 0.569x — faster |
| OUT/IN timing | 1.119x — slower | 0.417x — faster |
| Crate handoff | 0.788x — faster | 0.419x — faster |
| Fade envelope | 0.717x — faster | 0.576x — faster |
| Transition window | 0.683x — faster | 0.452x — faster |

## Interpretation

This is more useful than the composite result because it shows that the performance relationship varies by primitive and platform. In the Ubuntu runner, the Rust bar-boundary and OUT/IN timing translations were slower than the C++ reference; on Windows, all six Rust translations were faster in this workload. The large platform spread is a warning against making a language-wide claim.

Potential causes include compiler lowering of floating-point remainder, transcendental functions and simple arithmetic, as well as the distinct GCC/MSVC versus LLVM code-generation paths. This experiment does not isolate those causes at the instruction level.

## Engineering decision

- Do not port the AutoMix core to Rust based on these numbers.
- Preserve C++ as production owner.
- If Rust remains interesting, investigate the specific slow/fast primitives and compiler output, then repeat on controlled local Windows hardware.
- A real integration proposal must include boundary overhead, ownership, failure isolation, test burden, and actual AutoMix orchestration—not just function-level timing.

Full medians, ratios, toolchain metadata and checksums are retained in [RUST-03-summary.json](results/RUST-03-summary.json). The complete seven-trial raw measurements are also retained as GitHub Actions artifacts for 30 days in the linked run.

## Independent repeat

The same six-mode benchmark was rerun as part of [workflow #52263195536](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52263195536), alongside the expanded state/startup parity suite. The sign of each result was consistent with the first run on each platform, although the magnitude varied across hosted runner images:

| Primitive | Ubuntu repeat Rust/C++ | Windows repeat Rust/C++ |
|---|---:|---:|
| Bar-boundary | 1.167x — slower | 0.885x — faster |
| Tempo match | 0.753x — faster | 0.636x — faster |
| OUT/IN timing | 1.298x — slower | 0.591x — faster |
| Crate handoff | 0.786x — faster | 0.438x — faster |
| Fade envelope | 0.659x — faster | 0.544x — faster |
| Transition window | 0.831x — faster | 0.491x — faster |

This repeat strengthens the directional observation (two slower primitives on Ubuntu; all six faster on Windows) but also demonstrates that exact ratios vary. The results remain hosted-runner screening evidence only. The raw second-run artifacts are retained in the linked workflow for 30 days; summary ratios are included in [RUST-03-summary.json](results/RUST-03-summary.json).
