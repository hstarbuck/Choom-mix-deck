# Cross-Language Experiment Protocol

## Required record for every experiment

Every experiment must have a unique ID and include:

- **Question:** one falsifiable engineering or musical question.
- **Hypothesis:** expected measurable outcome and why it might occur.
- **Baseline:** exact C++ implementation and commit used for comparison.
- **Candidate:** language, runtime, compiler/interpreter and dependency versions.
- **Scope:** what is included and explicitly excluded.
- **Fixtures:** exact files, generated fixture recipe, hashes, sample rate, channels, duration, codec and labels.
- **Environment:** OS/build image, CPU, RAM, audio device if used, power profile and relevant background load.
- **Procedure:** complete commands or GUI steps, repetitions, warm-up, measurement window and cleanup.
- **Metrics:** units, aggregation method, percentile reporting and acceptance threshold.
- **Results:** raw output retained in the repository; no hand-transcribed summary without source output.
- **Failure analysis:** crashes, timeouts, dropped work, underruns, missed deadlines, resource leaks and invalid outputs.
- **Decision:** adopt, defer, reject or inconclusive, with rationale and owner of follow-up.

A record missing required fields is exploratory notes, not a completed experiment.

## Measurement rules

1. Compare equivalent work on equivalent fixtures and hardware.
2. Record distributions, not only averages. For latency and scheduling, include p50, p95, p99, p99.9 and maximum where sample size permits.
3. Separate cold-start from warmed steady-state measurements.
4. Run enough repetitions to expose variance; report sample count and confidence/uncertainty rather than implying precision unsupported by the data.
5. Record CPU time and wall time separately. Record peak and steady-state memory separately.
6. For real-time audio, measure callback execution against the actual block deadline and capture xruns/dropouts. A background benchmark cannot substitute for a device-backed test.
7. Do not compare optimized release code with an unoptimized debug baseline.
8. Do not change multiple variables in one experiment.
9. Keep failed runs and raw logs. Do not silently discard outliers; explain any exclusion.
10. Benchmark harnesses must be checked for correctness and overhead.

## Audio integrity and real-time gate

Any candidate that can influence playback must demonstrate:

- no blocking operation on the audio callback;
- no dynamic allocation or deallocation on the callback;
- no interpreter/VM/GC work on the callback;
- no synchronous IPC, file I/O, logging or lock wait on the callback;
- bounded command/message size and bounded queue behaviour;
- explicit overflow, timeout, cancellation and stale-result handling;
- deterministic fallback when a service is absent, slow, crashed or returns invalid data;
- unchanged output and transport semantics when the candidate service is disabled.

The callback should consume already-published, validated state through a bounded native interface. Candidate services may propose decisions off-thread; the C++ engine retains authority to validate and apply them at safe boundaries.

## Musical-analysis gate

For BPM, beat phase, downbeat and key:
- use a labelled corpus spanning genres, tempos, meters, live recordings, silence/intros, breakdowns, tempo changes, remixes and poor-quality sources;
- report tempo error, phase error, downbeat accuracy, key accuracy and confidence calibration separately;
- document annotation provenance and ambiguity;
- compare against the current analyzer, not only against synthetic sine waves;
- include adversarial fixtures and known failure cases;
- keep subjective harmonic/energy recommendations separate from objective signal estimates.

For track similarity and transition recommendations:
- define what "similarity" and "good transition" mean before evaluating;
- include negative examples and diverse genres;
- measure ranking quality and diversity, not only top-1 accuracy;
- conduct structured listening with randomized/blinded candidate ordering where feasible;
- never claim a model understands musical intent solely from a numeric score.

## Interoperability gate

For any process, FFI or embedded runtime boundary, measure:
- startup and shutdown cost;
- request/response latency distribution;
- throughput under realistic concurrent load;
- peak/steady memory;
- serialization and copy cost;
- crash containment and restart;
- version negotiation and malformed-message handling;
- cancellation and shutdown while work is in flight;
- Windows packaging, offline operation, antivirus implications and dependency footprint.

A boundary is rejected if its operational complexity exceeds the demonstrated benefit.

## Code completeness gate

An implementation experiment is complete only when:
- all required source files and dependency declarations are present;
- clean checkout build works from documented instructions;
- tests execute against the real implementation;
- at least one end-to-end invocation exercises the actual language boundary, if one is proposed;
- error paths are tested;
- no TODO, stub, fake adapter, canned output or placeholder fixture is used to claim success;
- CI runs the experiment on the supported target platform(s), or the untested platform gap is explicit.

## Evidence classifications

- **Verified:** directly run and supported by retained output on the stated commit/environment.
- **Source-inspected:** established by reading current source/configuration but not executed.
- **External reference:** based on authoritative external documentation, not a CHOOM test.
- **Hypothesis:** plausible but not yet tested.
- **Inconclusive:** test ran but did not resolve the question.
- **Rejected:** acceptance criteria failed or cost/risk outweighed benefit.

Never promote a hypothesis or source-inspected observation to verified without a run.
