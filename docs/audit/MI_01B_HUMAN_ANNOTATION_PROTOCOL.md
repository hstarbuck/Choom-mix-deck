# MI-01B — Human Annotation Protocol

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-ANNOTATION, AUDIT-HUMAN-EVAL, AUDIT-QUALITY  
**Status:** Protocol specification; annotation collection has not started.  
**Branch:** `audit/cross-language-workshop`  
**Production impact:** None.

## Purpose

MI-01B creates the human reference set needed to test whether a proposed transition is musically useful. It is deliberately separate from machine feature extraction. Annotators must judge the music, not validate an algorithm's preferred answer.

A transition judgement is contextual: a vocal collision may be undesirable in one mix and an intentional call-and-response in another. The protocol records the reason and intent rather than collapsing all preferences into one supposedly objective label.

## Unit of annotation

An annotation item is a **directed pair of source windows**:

- outgoing track A, exact source interval [A-start, A-end];
- incoming track B, exact source interval [B-start, B-end];
- proposed overlap duration;
- intended transition shape (e.g. long blend, short cut, bass swap, vocal handoff, breakdown-to-drop);
- optional musical context supplied without algorithm identity.

Direction matters: A-to-B is not interchangeable with B-to-A.

Each item is stored with stable track IDs and hashes, not embedded audio. The audio excerpt is rendered locally from rights-cleared source files.

## Two-stage blinded procedure

### Stage 1 — independent listening

At least two annotators independently assess each candidate. They must not see:

- algorithm name or version;
- candidate rank or model score;
- other annotators' ratings;
- whether the candidate is baseline, full model or deliberately constructed negative;
- expected answer or source dataset label.

Candidate order is randomized per annotator. Loudness is normalized only for audition convenience; the original gain relationship and any normalization are recorded so it cannot hide mix-level problems. Playback controls and excerpt duration are identical across candidates.

### Stage 2 — adjudication

A third experienced reviewer adjudicates only when:
- the two ratings differ by more than the predeclared disagreement tolerance;
- a hard technical issue makes the excerpt invalid;
- annotators identify different transition intents.

Adjudication adds a separate record. It never overwrites original ratings or erases disagreement.

## Rating dimensions

Each dimension uses a 1–5 ordinal scale plus an explicit `cannot_judge` value. Annotators must also record confidence (low / medium / high) and a short evidence note.

| Dimension | 1 | 3 | 5 |
|---|---|---|---|
| Rhythmic continuity | Clearly destabilizing | Noticeable but tolerable disruption | Feels coherent or intentionally controlled |
| Phrase / structural fit | Cuts across important structure | Neutral or mixed | Strong structural handoff |
| Low-frequency interaction | Muddy, competing or weak | Manageable compromise | Clear, intentional bass relationship |
| Vocal interaction | Unwanted lead-vocal collision | Acceptable / context dependent | Clear handoff, complement or intentional dialogue |
| Energy trajectory | Undesired collapse or overload | Neutral / mixed | Convincing build, sustain, release or contrast |
| Texture / density | Harsh collision or empty gap | Acceptable | Complementary or intentionally contrasting |
| Overall musical usefulness | Would avoid this transition | Situational / neither | Would deliberately use this transition |

Overall usefulness is the primary preference outcome. Other dimensions explain the judgement and support error analysis; they are not silently summed into a replacement ground truth.

### Intent labels

Select any that apply:

- `seamless_blend`
- `energy_build`
- `energy_release`
- `vocal_handoff`
- `call_and_response`
- `intentional_contrast`
- `rhythmic_cut`
- `breakdown_to_drop`
- `bass_swap`
- `texture_match`
- `other`

### Failure / risk labels

Select any that apply:

- `beat_phase_conflict`
- `tempo_or_meter_conflict`
- `phrase_boundary_mismatch`
- `fill_or_transient_collision`
- `low_frequency_masking`
- `lead_vocal_collision`
- `energy_mismatch`
- `spectral_density_collision`
- `abrupt_edit_or_drop`
- `insufficient_context`
- `source_audio_issue`
- `none_observed`

## Pairwise preference task

In addition to absolute ratings, annotators compare two candidate transitions for the same directed track pair. The prompt is:

> Which transition would you choose for this musical context, or are they effectively tied?

Allowed outcomes:

- A preferred;
- B preferred;
- tie / no meaningful preference;
- neither is usable;
- cannot judge.

The baseline and candidate identities are concealed. Pairwise trials are balanced so left/right position does not correlate with model identity. Duplicate trials measure intra-annotator consistency.

## Required metadata schema

Every record must contain:

- `annotation_id`, `protocol_version`, `created_at`;
- `annotator_id` as a pseudonymous stable ID;
- `annotator_experience_band` and self-reported relevant genres;
- `track_a_id`, `track_b_id`, and both SHA-256 hashes;
- source windows, overlap duration, audition format and playback gain;
- randomized presentation token and candidate order;
- seven dimension ratings, confidence and evidence note;
- intent labels and risk labels;
- pairwise preference where applicable;
- `cannot_judge` reason when used;
- optional adjudication record linked by ID, never overwriting source records.

Do not collect names, email addresses or unnecessary personal information in the annotation dataset.

## Sampling design

The first pilot must not be used as the held-out evaluation set.

- Pilot: 20–30 directed pairs across at least four broad musical styles, used only to refine instructions and detect broken tooling.
- Development annotation: minimum 100 directed pairs, with both viable and weak/negative examples.
- Held-out evaluation: minimum 100 directed pairs, artist-disjoint from development, with no tuning access before protocol freeze.
- Every pair receives at least two independent ratings.
- Include deliberately contrasting transitions that may be artistically effective; do not label all non-seamless transitions as failures.
- Balance styles, tempo ranges, vocal/instrumental content and transition types where the source pool permits.
- Report actual coverage; do not claim balance when the sample does not support it.

These are minimum design targets, not claims that such annotations already exist.

## Agreement and quality reporting

Report per-dimension and overall:

- weighted Cohen's kappa for two-rater ordinal ratings where applicable;
- Krippendorff's alpha (ordinal) when missing values or more raters require it;
- raw exact agreement and within-one-point agreement;
- pairwise preference agreement;
- intra-annotator duplicate consistency;
- disagreement by genre, transition intent and annotator experience;
- fraction of `cannot_judge` and `neither_is_usable`.

Do not use a single agreement statistic to conceal systematic disagreement. Low agreement is a finding: it may indicate ambiguous musical intent or an under-specified task.

## Dataset split and blinding controls

- Split by artist and composition before annotation assignment.
- No track, alternate edit, remix or artist crosses development and held-out partitions.
- The same directed pair must not appear in multiple partitions.
- Candidate identities are stored in a separate evaluation key unavailable to annotators and feature developers.
- Freeze candidate-generation code, feature configuration, metric definitions and evaluation script hashes before opening held-out results.
- Store randomized seeds and presentation manifests so the trial can be reproduced.

## Ethics, consent and rights

- Annotators must be told the purpose, expected time, playback requirements and how their pseudonymous ratings will be used.
- Only audio cleared for the intended research use may be presented.
- No excerpt is uploaded to the repository or external annotation service by default.
- Participation is voluntary; retain only the minimum data needed for reproducibility.
- If compensation or external recruitment is used, record the applicable consent and payment process outside the public annotation file.

## Exit criteria

MI-01B passes only when the pilot has been completed, protocol revisions are versioned, at least two independent raters have annotated the required development and held-out items, disagreement statistics are reported, the held-out set is frozen, and the blinded trial can be replayed from its presentation manifest.

**A model cannot pass MI-01 by agreeing with one annotator's taste.** The reference set must preserve plural musical judgement and make uncertainty visible.
