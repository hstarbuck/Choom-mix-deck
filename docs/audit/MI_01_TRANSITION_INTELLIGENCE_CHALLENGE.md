# MI-01 — Transition Intelligence Challenge

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-MUSICAL-STRUCTURE, AUDIT-QUALITY, AUDIT-REALTIME  
**Status:** Phase charter; implementation is gated on corpus and evaluation design.  
**Branch:** `audit/cross-language-workshop`  
**Production impact:** None. This phase is an isolated research workstream; CHOOM's C++/JUCE engine remains authoritative.

## Why this phase exists

The previous language experiments answered a narrow engineering question: selected Rust routines can reproduce selected C++ behaviour across a real FFI boundary, but the measured benefit does not justify production adoption. Repeating that pattern with another language would create activity without establishing meaningful product value.

MI-01 changes the question. It asks whether CHOOM can make materially better musical decisions about *where and how two tracks should meet*. Language choice is subordinate to that result.

The target is not another BPM/key detector, a generic recommendation feed, or a black-box "AI DJ". It is a testable model of a track's changing musical structure and the compatibility of two specific passages.

## Product hypothesis

**H-MI-01:** A time-varying musical-structure representation, combined with explicit pairwise transition constraints, can rank useful transition windows more effectively than fixed BPM/key matching and fixed phrase-length rules.

A useful result must explain *why* a window is recommended, identify the risks, and show the relevant evidence on the tracks. A single opaque compatibility score is insufficient.

## The challenge: build a transition map, not a metadata row

For each track, research a time-aligned structure map containing independently measurable signals:

1. **Rhythmic stability:** beat-period drift, beat confidence, phase stability, tempo changes and meter uncertainty.
2. **Phrase structure:** likely phrase boundaries, repeated section lengths, pickup/fill events, and confidence rather than forced four/f eight-bar assumptions.
3. **Energy trajectory:** local loudness and perceived intensity over time, including builds, drops, breakdowns and long quiet intros/outros.
4. **Vocal occupancy:** speech/rap/singing activity and overlap density, with uncertainty. Vocal presence is not automatically a conflict; sustained competing lead vocals may be.
5. **Low-frequency occupancy:** kick/bass activity and competing bass-heavy passages, measured over the candidate overlap rather than averaged across the whole track.
6. **Spectral density and texture:** broad-band occupancy, transient density and major texture changes.
7. **Harmonic relationship:** local tonal evidence and uncertainty. Global key labels must not be treated as ground truth when a track changes key, is modal, percussive or tonally ambiguous.

The pairwise transition evaluator then considers a proposed outgoing window, incoming window, overlap duration and mix shape. It must return component evidence, hard constraints, uncertainty and a ranked set of alternatives.

No single feature is allowed to silently dominate. Each feature must be independently ablatable so the experiment can show whether it contributes real value.

## What counts as a good transition

A transition is not defined as "same BPM + compatible key". Evaluation must separate:

- **Mechanical feasibility:** compatible tempo/phase range, stable beat grid, valid playback rate and enough usable audio on both sides.
- **Structural fit:** phrase alignment, section boundary placement, intro/outro suitability and avoidance of disruptive fills or drops.
- **Spectral/rhythmic fit:** transient collision, low-frequency competition and density changes during the overlap.
- **Vocal fit:** intentional vocal handoff versus unwanted lead-vocal collision.
- **Energy arc:** whether the blend sustains, raises, releases or deliberately contrasts energy.
- **Human judgement:** whether experienced listeners consider the transition musically effective, coherent, surprising in a good way, or intentionally contrasting.

These dimensions must remain visible separately. A weighted total may rank candidates, but it must never conceal a hard failure or pretend subjective judgement is objective ground truth.

## Evaluation corpus: real music, lawful provenance, useful disagreement

The corpus must contain real tracks and real transition examples. Synthetic signals remain useful for unit tests and controlled edge cases, but cannot establish musical usefulness.

### Track-level evidence

Each item needs:
- stable track identifier and cryptographic hash;
- source and licence/provenance record;
- duration, sample rate, channel layout and decode status;
- genre/style descriptors with source and confidence;
- beat/downbeat/tempo annotations where available, including annotator disagreement;
- section and phrase annotations;
- vocal, energy, low-frequency and texture annotations for selected regions;
- explicit notes for live tempo, swing, meter changes, silence, long intros, edits and ambiguous tonal material.

### Transition-level evidence

Each example needs:
- outgoing and incoming track identifiers;
- exact source windows and overlap interval;
- transition technique and approximate blend duration;
- whether the example is a successful, weak, or deliberately contrasting transition;
- independent listener ratings for coherence, energy movement, vocal interaction and overall preference;
- annotator experience and confidence, kept separate from the rating itself;
- negative and near-miss examples, not just celebrated blends.

Where audio cannot legally be redistributed, retain only lawful metadata, annotation, hashes and reproducible local-file instructions. The repository must not quietly absorb copyrighted music. A local corpus manifest may point to user-supplied files without uploading them.

### Annotation quality

Use at least two independent annotators for the evaluation subset. Preserve disagreements; adjudication must not erase them. Randomize candidate ordering for listening tests and blind listeners to algorithm identity. Separate development examples from a held-out evaluation set by track and artist to reduce leakage.

## Baselines that must be beaten

The candidate must be compared against all of these, not just a weak straw man:

- **B0 — Current CHOOM metadata:** existing BPM, beat-grid/downbeat and key estimates.
- **B1 — Rule baseline:** tempo compatibility + phrase-length alignment + available intro/outro duration.
- **B2 — Structure-only:** section/energy/phrase map without pairwise texture or vocal interaction.
- **B3 — Full candidate:** all validated feature families with calibrated uncertainty.

Report ranking quality (including NDCG@k or an equivalent predeclared ranking metric), pairwise preference accuracy, coverage, calibration, and performance by genre/condition. Report false confidence and abstention rate. A system that recommends fewer windows but is honest about uncertainty may be preferable to one that always emits an answer.

## Pre-registered acceptance gates

No thresholds may be tuned after inspecting the held-out results. Before the held-out run, record the exact metric definitions, thresholds and analysis script revision.

1. **Reproducibility:** same input and model/configuration produce the same feature map and ranking within documented numeric tolerance.
2. **Baseline comparison:** B3 improves held-out human-preference ranking over B1 with uncertainty intervals that exclude no improvement; report per-category regressions, not only the aggregate.
3. **Ablation:** removing each feature family reveals whether it adds measurable value. Features with no demonstrated contribution are removed or explicitly retained as unproven.
4. **Calibration:** confidence predicts observed reliability; low-confidence and out-of-distribution cases trigger abstention.
5. **Robustness:** test silence, clipped/poor-quality audio, live tempo drift, half/double-time ambiguity, abrupt edits, long intros, sparse percussion, dense rap vocals, instrumental tracks and tonal ambiguity.
6. **Operational isolation:** analysis runs off the audio callback, is cancellable, bounded in memory, and cannot stall loading or playback. Stale results cannot overwrite newer track state.
7. **Human listening:** randomized/blinded evaluation shows a meaningful preference or utility improvement; numeric metrics alone do not pass this gate.
8. **Product legibility:** every recommendation can be inspected as a time-aligned explanation on the actual track, not a generic dashboard card.

If the candidate fails, document the failure and stop or narrow the hypothesis. Do not keep adding features until the aggregate score happens to rise.

## Implementation architecture under test

- Keep the current C++ analyzer as the reproducible baseline.
- Build an offline evaluation runner first. It may use Python for corpus science and visualization, but Python is a research tool choice, not the objective.
- Keep feature extraction modules independently callable and versioned.
- Store feature maps and evaluation outputs in a documented, machine-readable format with source hashes and configuration versions.
- The candidate may propose transition windows; it may not directly manipulate decks, pitch, crossfader, transport or audio callback state.
- If later connected to CHOOM, the native C++ engine validates every proposed action and retains complete authority over playback.
- Any process/FFI boundary must separately pass startup, cancellation, malformed-result, crash/restart, memory, packaging and latency tests before application integration.

## Work packages and exit evidence

| Work package | Deliverable | Exit condition |
|---|---|---|
| MI-01A — Corpus & rights | Corpus manifest, provenance/licence ledger, annotation schema, split policy | Every item has traceable lawful provenance; held-out split is frozen |
| MI-01B — Human reference set | Independently annotated track sections and transition judgements | Agreement and disagreement are quantified; negative/near-miss cases exist |
| MI-01C — Baseline harness | Reproducible B0/B1 evaluation using current CHOOM outputs | Clean-checkout run reproduces metrics and retained raw outputs |
| MI-01D — Structure map | Time-varying feature extraction with confidence and cancellation | Real audio runs end-to-end; adversarial cases and resource bounds verified |
| MI-01E — Pairwise evaluator | Explainable transition-window ranking and ablations | Held-out comparison passes or rejects H-MI-01 |
| MI-01F — CHOOM expression | Track-centric visualization of sections, energy, vocals and candidate windows | Real feature data drives the view; no mock tracks or placeholder values |
| MI-01G — Integration decision | Architecture, packaging, safety and product-value decision | Explicit adopt/defer/reject decision; no automatic production merge |

## Non-goals

- No language migration for its own sake.
- No LLM-generated DJ narration or opaque "AI score".
- No automatic mixing changes in this phase.
- No claim that BPM/key accuracy alone constitutes musical intelligence.
- No copyrighted audio committed without an explicit compatible licence.
- No synthetic-only benchmark presented as real-world evidence.
- No production changes to main.

## Decision rule

MI-01 succeeds only if it demonstrates a repeatable improvement in human-judged transition usefulness, explains its recommendations, knows when it is uncertain, and remains operationally isolated from playback. If it cannot do all four, CHOOM keeps its current deterministic behaviour and the research result is a documented rejection—not a half-integrated feature.

The central question is deliberately ambitious:

**Can CHOOM see the shape of two tracks across time well enough to suggest a meeting point that a DJ would actually want to hear?**
