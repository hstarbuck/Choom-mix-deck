# CHOOM Cross-Language Workshop

**Status:** Active investigation  
**Branch:** `audit/cross-language-workshop`  
**Baseline:** `main` at `28da2ff226e79f7e96fcc6fdbd39b7a2bdec9901` (CHOOM v0.1.4)  
**Product changes:** None authorised by this charter. All work remains isolated on this audit branch.

## Purpose

Determine, with reproducible evidence, whether languages or runtimes beyond the current C++17/JUCE 8 application can materially improve CHOOM's musical capabilities, reliability, development velocity, or expressive interface without compromising playback integrity or CHOOM's identity.

This is not a rewrite proposal and does not presume that a multi-language architecture is inherently better. The current native implementation is the control. A language earns a role only by solving a demonstrated problem better than the baseline after integration cost is counted.

## Labels and workstreams

| Label | Workstream | Question |
|---|---|---|
| `AUDIT-BASELINE` | Architecture and constraints | What is actually implemented, and which seams are safe to extend? |
| `AUDIT-RUST` | Rust systems experiments | Can Rust improve bounded, deterministic non-callback services or pure scheduling logic? |
| `AUDIT-PYTHON` | Python analysis experiments | Can Python produce demonstrably better musical analysis or useful creative recommendations? |
| `AUDIT-TYPESCRIPT` | TypeScript interaction experiments | Is there a meaningful interaction/visualisation capability that the native UI cannot economically deliver? |
| `AUDIT-INTEROP` | Process and FFI boundaries | What are the measurable costs and failure modes of language boundaries? |
| `AUDIT-REALTIME` | Real-time audio safety | Can any proposal preserve the callback's no-blocking/no-allocation constraints? |
| `AUDIT-QUALITY` | Verification and reproducibility | Can results be independently reproduced and falsified? |
| `AUDIT-DECISION` | Architecture decisions | Adopt, defer, or reject each candidate with evidence. |

These labels are audit-document identifiers, not GitHub issue labels. They are deliberately stable so findings can be traced across documents and commits.

## Non-negotiable constraints

1. The current C++/JUCE playback engine remains the reference implementation and product baseline.
2. No experiment may introduce a runtime dependency into the audio callback.
3. The audio callback must remain free of blocking locks, file/network I/O, heap allocation, interpreter execution, garbage collection, process IPC waits, and unbounded work.
4. Deck transport, platter behaviour, scratching, pitch, loops, cues, effects, crossfader, recording, output routing and AutoMix behaviour must not regress.
5. Cross-language messages must be bounded, versioned, validated, observable and safe under timeout, cancellation, restart and malformed input.
6. No language is adopted because of reputation, novelty, benchmark cherry-picking or a toy demonstration.
7. A green compile is not evidence of musical usefulness. A passing unit test is not proof of live playback integrity.
8. Every result must identify commit, OS, compiler/runtime version, hardware where relevant, fixture set, commands, raw output and known limitations.
9. No incomplete or illustrative code is to be presented as an implementation. Experimental code must build and execute end-to-end or be clearly marked as a non-code research finding.
10. No changes to `main`, release version, installer, or public release are in scope.

## Current candidates (hypotheses, not decisions)

### Rust

Investigate pure deterministic scheduling/analysis components and bounded background services. Rust is not proposed for the real-time callback by default. Candidate work includes a standalone reference implementation of AutoMix schedule planning, property-based state-machine checks, and a bounded worker service only if an actual C++ seam and measurable benefit are identified.

### Python

Investigate offline and asynchronous musical intelligence: beat/grid evaluation, key and tonal relationship analysis, track similarity, energy/texture descriptors, and candidate transitions. Python may be useful as a research instrument even if it is never shipped. A production role requires a packaging, startup, resource, timeout and failure-isolation case.

### TypeScript

Investigate only where a real CHOOM interaction problem justifies it. The existing app is a native JUCE desktop application, not a web application. A browser/WebView runtime must not be introduced merely to make a visual prototype. First determine whether a native JUCE prototype can answer the same question at lower complexity. If a browser runtime is eventually tested, measure memory, startup, input latency, accessibility, packaging and offline operation.

### C++ / JUCE

Remains the baseline and likely owner of device I/O, real-time playback, deck control, mixer, recording, and native application lifecycle unless evidence demonstrates a compelling alternative.

## Investigation phases

1. **Baseline reconstruction:** inspect current architecture, ownership, threading, build, tests, CI, dependencies and public APIs. Identify actual extension seams from source, not assumptions.
2. **Question selection:** define bounded hypotheses with success/failure criteria before implementing experiments.
3. **Reference experiments:** build complete, executable, isolated comparisons against the C++ baseline using deterministic fixtures.
4. **Interop evaluation:** measure startup, steady-state CPU, memory, latency distribution, throughput, failure recovery and packaging burden.
5. **Musical evaluation:** use labelled real-world fixtures and blinded/structured listening where subjective quality is involved. Separate objective metrics from listener judgement.
6. **Decision records:** record adopt/defer/reject decisions with evidence, risks, and the exact scope of any implementation candidate.
7. **Implementation gate:** only after an explicit decision, implement a complete vertical slice with tests, integration, docs and release-quality verification. Do not merge to main without a separate user-approved audit/review.

## Completion standard

The exploration is complete only when:
- all three candidate languages have been assessed against actual CHOOM seams, including a documented reason to reject a language where appropriate;
- baseline measurements and fixture definitions are checked in;
- each implemented experiment has a reproducible build/run path and raw results;
- real-time and failure-isolation constraints are tested, not merely asserted;
- integration and packaging costs are quantified;
- every hypothesis has a recorded outcome;
- the final recommendation distinguishes research tooling from production runtime;
- no known result is represented as tested when it was not run.

## Initial source-grounded facts

The current architecture document describes a real-time C++ engine whose audio callback avoids decoding, file I/O, allocation, mutex acquisition and worker waits. Track loading/analysis, waveform indexing and page decoding already use separate bounded worker pools. The audio source seam is `AudioSource::tryRead4()`; the deck retains transport, interpolation, scratching, reverse, loops, cues and declick transitions. These are important boundaries for any experiment.

The project uses C++17, CMake and JUCE 8.0.9. Existing CI builds the Windows application and runs native self-tests, a real-window UI smoke test, standalone sanitizer variants on Linux, generated MP3 fixtures and staged-package checks. Hosted CI does not certify physical audio hardware or long-duration live playback.

See:
- [Architecture](../ARCHITECTURE.md)
- [Audio source architecture](../AUDIO_SOURCE_ARCHITECTURE.md)
- [Engineering audit status](../AUDIT_STATUS.md)
- [Current CI workflow](../../.github/workflows/mp3-compat-ci.yml)

## Current disposition

**No alternative language is approved for production integration.** The immediate work is evidence gathering and controlled experiments. Preserve CHOOM's existing behaviour first; only then decide whether any language boundary is worth owning.
