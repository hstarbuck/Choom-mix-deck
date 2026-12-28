# MI-01E — Explainable Pairwise Transition Evaluator

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-PAIRWISE, AUDIT-QUALITY  
**Status:** First offline evaluator core and bounded PCM window extractor implemented; real-audio validity and human validation remain gated.  
**Branch:** `audit/cross-language-workshop`  
**Production impact:** None. No production CHOOM code or playback path is changed.

## Purpose

MI-01E evaluates a directed outgoing/incoming transition window pair using independently supplied feature evidence. It is not a BPM/key recommender and does not claim that a numerical score is musical truth.

The first implementation establishes the evaluator contract before feature extractors or a human-labelled dataset are connected. It makes missing evidence explicit, preserves hard failures, exposes component contributions and supports feature-family ablation.

## Input contract

Each candidate carries:

- stable candidate, outgoing-track and incoming-track identifiers;
- overlap duration and available usable audio duration;
- six normalized feature-fit values in [0, 1]: mechanical feasibility, phrase fit, low-frequency interaction, vocal interaction, energy trajectory and texture/density;
- an overall evidence-confidence value in [0, 1];
- explicit hard failures and qualitative risk notes.

A feature value of `None` means unavailable. It is not silently converted to zero. This prevents an unsupported measurement from masquerading as a poor musical fit.

The current module validates IDs, duration consistency and numeric ranges. The evaluator remains separate from extraction. `tools/mi01/window_features.py` now reads bounded 4–60 second mono/stereo integer-PCM WAV windows (maximum 32 MiB per window), measures RMS trajectory, group-averaged decimation with per-channel processing (avoiding left/right phase-cancellation), followed by a 150 Hz low-band proxy, zero-crossing rate and crest factor, and combines these with supplied BPM/grid metadata. It produces mechanical, grid-phase, bass-balance, energy-edge and texture fit proxies. The phrase-related value is only periodic beat-grid phase compatibility; it is not phrase-boundary detection or proof of musical phrasing. The energy comparison uses the outgoing window tail against the incoming window head. No pitch matching is applied. Vocal fit remains `None` because there is no vocal detector or source-separation model. The extractor's confidence value is a conservative duration-derived heuristic, not a calibrated probability or signal-quality estimate.

## Ranking and explanation

The initial research weights are declared in `tools/mi01/pairwise.py`:

| Feature family | Initial weight |
|---|---:|
| Mechanical feasibility | 0.25 |
| Phrase / structural fit | 0.20 |
| Low-frequency interaction | 0.15 |
| Vocal interaction | 0.15 |
| Energy trajectory | 0.15 |
| Texture / density | 0.10 |

These are transparent starting weights, not fitted or validated parameters. The evaluator renormalizes over available feature families and reports coverage. A candidate is excluded from ranking when it has a hard failure, less than 60% feature-weight coverage, or evidence confidence below 0.35. These are provisional engineering guardrails, not calibrated thresholds.

The evaluator returns each component value, coverage, confidence, hard failures, risks and plain-language explanation entries. Hard failures cannot be offset by a high weighted score.

The score is **uncalibrated**. It must not be shown as a probability, percentage chance of success, or objective quality rating.

## Baselines and ablations

The module supports explicit feature-family ablation. This enables later comparisons between:

- B1 rule baseline: mechanical + phrase evidence;
- B2 structure-focused baseline: phrase + energy evidence;
- B3 full candidate: all available evidence families;
- per-family ablations: remove one family at a time and measure the change.

The offline runner executes the current feature extractor and evaluator over a local JSONL candidate-window manifest, emits ranked/explained JSONL, and supports feature-family ablations. A matched comparison mode now evaluates B1 (mechanical + grid-phase), B2 (grid-phase + energy trajectory) and B3 (full currently available evaluator) over exactly the same candidate set and emits per-strategy scores, ranks, abstentions, coverage and score deltas versus B1. It enforces root-contained audio paths, strict schema fields, unique candidate IDs and bounded input records. Human-reference labels are not yet available.

## Tests

The evaluator unit tests cover:

- complete evidence and explanation output;
- hard-failure exclusion;
- missing evidence and coverage accounting;
- low-coverage and low-confidence abstention;
- deterministic ablation behaviour;
- stable ranking with excluded candidates retained;
- malformed values and invalid durations.

Eleven extractor tests cover deterministic PCM measurements, bounded normalized outputs, explicit unknown vocal evidence, tempo-difference behaviour, matched window durations, window bounds, silence rejection, truncated-file rejection, stereo phase-cancellation resistance, low-band sensitivity, transition-edge energy sensitivity and supplied grid-phase sensitivity. Eight runner tests cover deterministic local ranking, path containment, strict schema versioning, unknown-field rejection, duplicate IDs, ablation reporting, matched B1/B2/B3 output and rejection of incompatible ablation/comparison flags. Five baseline-comparison tests cover stable same-set results, strategy rank disagreement, hard-failure preservation, duplicate IDs and empty input. These tests establish implementation invariants only. They do not establish feature validity on commercial music, human preference, ranking improvement or musical usefulness.

## Evidence still required

1. Validate the current heuristic extractors against diverse, rights-cleared audio; improve or remove weak proxies. Add a real vocal-activity measurement only if its error characteristics can be independently tested.
2. Establish track/window feature-map fixtures from lawful sources.
3. Implement B1 and B2 using the same candidate windows and data splits as B3.
4. Collect blinded, independent human judgements under MI-01B.
5. Freeze weights and thresholds on development data; do not tune against held-out outcomes.
6. Report pairwise accuracy, ranking metrics, artist-cluster uncertainty, abstention, calibration and per-condition regressions.
7. Reject or narrow H-MI-01 if held-out human preference does not improve.

## Exit status

MI-01E is **not passed**. The evaluator is connected to measured PCM window descriptors, but the resulting feature fits are heuristic and have no real-corpus or human-judgement validation. Vocal overlap remains unmeasured. No production integration is authorized.


## Matched baseline comparison

Run all three strategies over the same candidate manifest and audio windows:

```text
python -m tools.mi01.run_pairwise_experiment --input path/to/candidates.jsonl --audio-root path/to/local-audio --output path/to/baseline-comparison.jsonl --compare-baselines
```

- **B1:** mechanical feasibility + supplied grid-phase compatibility.
- **B2:** supplied grid-phase compatibility + outgoing-tail/incoming-head energy trajectory.
- **B3:** full currently available pairwise evaluator (including low-frequency and texture proxies; vocal evidence remains unavailable).

The output contains each candidate's score, rank, abstention and coverage under all three strategies, with no cross-strategy score subtraction, because each strategy has a different feature denominator. Candidate windows are extracted once and reused; the comparison does not change the candidate set between strategies. Hard failures and abstention rules remain active. `--compare-baselines` cannot be combined with `--ablate`; run separate ablation experiments when needed.

This is a controlled implementation comparison, not a quality result. The scores are not calibrated and no human preference labels exist. Synthetic WAV fixtures validate deterministic mechanics only; they do not establish which strategy produces better mixes.
