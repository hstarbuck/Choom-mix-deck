# MI-01C — Current Analyzer Baseline Evaluation

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-BASELINE, AUDIT-BEAT-GRID, AUDIT-QUALITY  
**Status:** Evaluation contract specified; execution is gated on a local, rights-reviewed RWC-P corpus.  
**Branch:** `audit/cross-language-workshop`  
**Production impact:** None. This defines offline measurement only.

## Purpose

Before proposing a new musical-structure model, measure what CHOOM already does on real, independently annotated audio. MI-01 must not compare a new model against an artificially weak baseline or quietly redefine what "correct" means.

This work package evaluates the current native C++ analyzer on the RWC-P pilot. It does not evaluate pairwise transition preference, and it does not claim that RWC-P is representative of all genres.

## Exact baseline inspected

Source on v0.1.4 mainline:

- `src/analysis/BpmAnalyzer.h`
- `src/analysis/BpmAnalyzer.cpp`
- `src/engine/TrackData.h`

### Existing BPM / beat-grid path

The current `BpmAnalyzer`:

1. limits analysis to the first 240 seconds;
2. downmixes and decimates audio to approximately 22.05 kHz;
3. computes a log-magnitude spectral-flux onset envelope, including a low-frequency component;
4. detrends the onset envelopes and searches autocorrelation/comb-filter tempo candidates from 60–200 BPM;
5. refines tempo and phase against the onset envelope;
6. refines beat phase against waveform attacks at approximately millisecond resolution;
7. estimates the four-beat downbeat phase using low-frequency energy in a 150 Hz low-pass signal;
8. returns BPM, a grid offset and a confidence-like ratio.

The returned `gridOffsetSec` is the downbeat phase modulo four beat periods, not an arbitrary first transient. This is the field to compare with the RWC beat-in-bar index where value 1 marks the downbeat.

The analyzer's confidence value is a peak-to-mean score ratio. It is **not** a calibrated probability. Do not report it as "90% confident" or use probability calibration metrics until a separate calibration mapping has been fitted on development data.

### Existing key path

The current `KeyAnalyzer` aggregates chroma over up to 120 seconds and correlates against major/minor key profiles. RWC-P's curated beat files do not provide key ground truth. Therefore:

- key accuracy is out of scope for this RWC-P evaluation;
- no key score may be inferred from chord labels or genre tags;
- key evaluation requires a separately licensed, track-matched key-annotation source.

## Reference data contract

For each RWC-P item:

- audio file: exact `RWCID.wav`;
- beat annotation: `01_annotations_preprocessed/beats/RWC-P/RWCID.csv`;
- beat CSV columns: `t` (seconds from the audio file origin) and `beat` (beat-in-bar index; inspected examples cycle 1–4);
- `beat == 1` is the annotated downbeat;
- RWC metadata `audio_start` and `audio_end` define the annotated music region; do not shift beat times to a new origin;
- WAV and annotation hashes must match the manifest's source mapping.

Only annotated beats inside the metadata music interval and the analyzer's first-240-second window are scored. A track whose annotated music region lies outside the analyzer window is reported as uncovered, not silently treated as a failure or success.

## Pre-registered metrics

### Tempo

- Derive reference beat period from the median of adjacent annotated beat-time differences in the scored region.
- Preserve the full interval distribution to expose tempo drift; do not reduce live or unstable tracks to a misleading single BPM.
- Compare using CHOOM's DJ working-range octave convention (fold reference tempo into 75–175 BPM) and also report raw octave-aware error.
- Report median absolute BPM error, median relative error, percentage within 1% and 2%, and half/double-time ambiguity rate.
- RWC metadata `Tempo` is a secondary cross-check only; it is not the primary beat-level ground truth.

### Beat-event tracking

Generate predicted beat events as `gridOffsetSec + n * period` for all integer `n` that place events inside the scored time interval; include negative `n` so beats preceding the first downbeat are not omitted.

- one-to-one event matching; one reference beat cannot be matched more than once;
- primary tolerance: ±70 ms;
- sensitivity reports: ±50 ms and ±100 ms;
- report precision, recall, F1 and coverage;
- report per-track values and aggregate values.

### Downbeat phase

Generate predicted downbeats every four predicted beat periods from `gridOffsetSec`.

- match against reference events with `beat == 1`;
- report downbeat precision, recall and F1 at ±70 ms;
- report circular phase error modulo one four-beat bar;
- report the fraction of tracks whose best downbeat phase is one, two or three beats away from the reference.

### Coverage and confidence

- report invalid analyzer results and tracks that cannot be scored;
- report the confidence-like score distribution separately from accuracy;
- on development data, assess whether higher scores rank more reliable results;
- only after freezing a calibration mapping may held-out calibration metrics be reported;
- no confidence threshold may be selected using held-out outcomes.

## Stratification and uncertainty

Report metrics by:

- tempo band;
- genre sub-label available in RWC-P metadata;
- drum information (sequenced / live / other);
- singer/vocal metadata;
- track duration and silence at the beginning/end where measurable.

Use artist-cluster bootstrap confidence intervals so repeated tracks from one artist do not masquerade as independent evidence. Report the number of artists and tracks in each stratum. Sparse strata are descriptive only.

## Leakage and reproducibility

- The manifest builder's deterministic artist split is the starting point, not the final freeze.
- Validate every WAV/annotation mapping and hash before scoring.
- Keep all tracks by one artist in one split.
- Freeze manifest, analyzer commit, compiler/build configuration, evaluation script hash, tolerances and metric definitions before opening held-out results.
- Retain per-track raw outputs, not only aggregate tables.
- Re-running the same input and binary must reproduce the same result within documented numeric tolerance.

## Known limits of this pilot

- RWC-P is Popular/J-pop, not a genre-balanced sample.
- Beat labels provide beat timing and beat-in-bar index; they do not annotate every phrase boundary, drop, vocal overlap, bass handoff or subjective transition quality.
- The first-240-second analyzer cap limits scoring for longer tracks.
- Global BPM/phase metrics can hide local tempo changes; local interval distributions must be retained.
- The evaluation cannot establish that CHOOM's current beat grid is musically useful for mixing, only how closely it matches this reference annotation set.
- No key ground truth is present in this subset.

## MI-01C exit criteria

MI-01C passes only when the local RWC-P manifest validates, all included items have exact audio/annotation hash mapping and rights records, the held-out artist split is frozen, the production C++ analyzer is invoked without semantic changes, and the complete per-track plus aggregate report is reproducible from a clean checkout.

No baseline result is claimed by this specification. Audio acquisition and execution remain outstanding.
