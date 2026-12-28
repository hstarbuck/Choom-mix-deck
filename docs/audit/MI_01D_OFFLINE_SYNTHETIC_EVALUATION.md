# MI-01D — Offline Synthetic Analyzer Evaluation

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-OFFLINE, AUDIT-BEAT-GRID, AUDIT-BASELINE  
**Status:** First controlled evaluation harness implemented; results pending cross-platform CI.  
**Production impact:** None. The harness compiles the production `src/analysis/BpmAnalyzer.cpp` directly and does not modify CHOOM runtime behaviour.

## Why this phase does not need a corpus download

The RWC acquisition is deferred because the 13.4 GB source archive is not a reasonable prerequisite for this user's available internet plan. MI-01 can still make progress on questions that do not require recordings from a commercial music catalogue.

This harness synthesizes deterministic PCM signals locally at test runtime. No audio assets are downloaded, checked into Git or uploaded as artifacts. CI retains only compact JSONL numeric results.

## Signal construction

Each fixture is a 20-bar four-beat drum arrangement with:

- known tempo and absolute first-downbeat time;
- a stronger low-frequency kick on beat one of each bar;
- lower-amplitude kicks on beats two through four;
- snare-like upper-mid accents on beats two and four;
- offbeat high-frequency hats with controlled swing;
- deterministic transient shaping and fixed sample rates.

The cases cover 85, 100, 120, 137, 160 and 174 BPM at 32, 44.1 and 48 kHz. Each case uses a different non-zero first-downbeat offset. This specifically probes octave folding, tempo estimation, sample-rate handling, phase recovery and four-beat downbeat selection.

## Pass criteria

For every case:

- analyzer result must be valid;
- tempo absolute error must be at most 1.0 BPM;
- downbeat phase error must be at most 120 ms, measured circularly modulo the four-beat bar.

The output records expected and actual BPM, BPM error, expected and actual grid offset, circular downbeat error and the analyzer's confidence-like score. The confidence value is reported as a ranking score, never as a probability.

## What this establishes — and what it does not

A pass demonstrates that the current analyzer handles this explicit family of controlled, generated drum signals across the tested tempos and sample rates. It is useful for regression detection and for identifying known failure modes without any user data download.

It does **not** establish performance on real recordings, genre diversity, live drummers, tempo drift, expressive timing, vocals, harmonic content, noisy masters or DJ transition quality. The generated fixtures are designed test signals, not a substitute for an independently labelled music corpus.

The harness invokes the production analyzer implementation directly. It does not reimplement BPM detection in Python, and it does not change production code. CI is configured for Windows Server 2022 and Ubuntu 24.04; the first run's exact outcomes must be recorded before any claim of success.

## Next decision gate

1. Make the synthetic harness build and pass on both CI platforms.
2. Inspect per-case errors rather than merely accepting the aggregate exit code.
3. Add adversarial signal families only where they test a clearly defined property (e.g. missing kick, syncopated accents, tempo drift, silence padding, mono/stereo equivalence).
4. Keep real-audio validation as a separate future gate. Prefer a small, user-approved sample with documented rights over any multi-gigabyte download.
