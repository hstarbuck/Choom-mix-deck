# MI-01D — Offline Synthetic Analyzer Evaluation

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-OFFLINE, AUDIT-BEAT-GRID, AUDIT-BASELINE  
**Status:** Controlled baseline passed on Windows and Ubuntu; adversarial Windows prototype added and awaiting its own CI verification.  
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

## Verified baseline result

Workflow run [#52296039448](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52296039448), commit
`1f0eec1e0a3a37766e429d12e9dbad7ef3aea6fb`, completed successfully on Windows Server 2022
and Ubuntu 24.04. Both platforms produced the same six outcomes:

| Expected BPM | Actual BPM | Downbeat phase error |
|---:|---:|---:|
| 85 | 85 | 2.34 ms |
| 100 | 100 | 2.49 ms |
| 120 | 120 | 2.35 ms |
| 137 | 137 | 2.60 ms |
| 160 | 160 | 2.48 ms |
| 174 | 174 | 2.23 ms |

All six controlled baseline cases passed on each platform. This is a narrow synthetic baseline, not a claim of real-music accuracy.

## Runnable Windows prototype

The audit branch now includes a Windows console prototype that compiles the production
`BpmAnalyzer.cpp` and executes the six baseline cases plus five diagnostic adversarial cases:

- a stronger low-frequency bass accent on beat two;
- missing kick accents on each true downbeat;
- syncopated offbeat bass hits;
- two seconds of silence before the first downbeat;
- gradual tempo drift from 118 to 122 BPM.

The adversarial cases are deliberately diagnostic rather than CI-gating. Their individual
measurements are printed even when they fail the 1 BPM / 120 ms criteria. The six controlled
baseline cases continue to determine the process exit code. This prevents an unresolved
adversarial weakness from being hidden while still allowing a user to run and inspect the
prototype.

Windows usage: download the `CHOOM-MI01-Windows-Analyzer-Prototype` workflow artifact,
extract it, and double-click `Run-CHOOM-Analyzer-Prototype.bat`. It generates all signals
in memory; it does not open, modify, or upload music files and requires no large corpus
download. The included README explains every output field.

## First adversarial findings

The first adversarial execution was completed on Ubuntu 24.04 and Windows Server 2022
using the same production analyzer and generated signals. Both platforms returned
matching outcomes:

| Diagnostic case | Measured BPM error | Downbeat phase error | Result |
|---|---:|---:|---|
| Strong bass on beat two | 0.000 BPM | 502 ms | Fail |
| Missing downbeat kick | 0.000 BPM | 598 ms | Fail |
| Syncopated offbeat bass | 0.000 BPM | 945 ms | Fail |
| Two seconds of leading silence | 0.000 BPM | 2.6 ms | Pass |
| Drift from 118 to 122 BPM | 0.211 BPM | 174 ms | Fail |

This is a deliberately adversarial synthetic set. It exposes that the current
low-frequency four-beat selector can be pulled away from the true downbeat when
the strongest bass energy is not on beat one, and that gradual tempo drift can
leave a single global grid phase outside the current tolerance. The silence
padding case remains stable.

The prototype prints each case independently. Its exit code is controlled only by
the six baseline fixtures; adversarial failures remain visible as diagnostic
results rather than being suppressed or converted into a false CI failure.
The summary also reports the true number of adversarial failures.

## Remaining evidence gate

1. Verify the adversarial prototype builds and runs on Windows and Ubuntu.
2. Inspect every adversarial result, not merely the baseline exit code.
3. Add further cases only where they isolate a defined property, including mono/stereo
   equivalence and ambiguous downbeat evidence.
4. Keep real-audio validation separate. Prefer a small, user-approved sample with
   documented rights over any multi-gigabyte download.
