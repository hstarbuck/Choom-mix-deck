# MI-01 local corpus validator

The validator checks the evidence manifest and local audio files without uploading or decoding audio. It is intentionally strict: unknown rights, unverified annotation mappings, file-hash mismatches, path traversal and artist/composition leakage fail validation.

## Run

From the repository root:

```text
python tools/mi01/validate_corpus.py --manifest path/to/corpus-manifest.json --audio-root path/to/local-audio --json-report path/to/validation-report.json
```

Exit code is 0 only when the manifest is valid; invalid manifests return 2. The report contains per-corpus counts, errors and licence warnings. The validator does not decide whether a licence interpretation is legally correct: a human rights review must populate the manifest accurately before the validator can enforce it.

## Manifest contract

Root fields:

- `schema_version`: integer `1`.
- `corpus_id`, `corpus_version`: stable identifiers.
- `purpose`: `noncommercial_research` for this isolated MI-01 workstream.
- `assets`: non-empty array of asset records.

Each asset:

- `asset_id`: unique stable identifier.
- `source`: `dataset`, `dataset_version`, `source_id`, `source_url`.
- `file`: root-relative `path`, exact lowercase SHA-256, positive `duration_seconds`, positive integer `sample_rate_hz`, positive integer `channels`.
- `rights`: `license_id`, `license_url`, exact `attribution`, explicit `commercial_use`, `modification`, `redistribution` values (`yes` or `no`; `unknown` is rejected), and `classification` (`redistributable`, `research_only` or `local_only`).
- `artist_id`, `composition_id`: stable grouping keys used to prevent leakage across splits.
- `split`: `development`, `validation` or `held_out`.
- `annotations`: array of records with `scheme`, `version`, `source_id`, `audio_sha256`, `mapping_status` and a separate nested `rights` object. Annotation rights are validated independently from audio rights because the RWC audio, curated annotations and original AIST archive do not all share the same terms. Evaluation requires `mapping_status=verified` and an annotation hash identical to the audio hash.

The validator has explicit guardrails for RWC's CC BY-NC 4.0 and UnmixDB's CC BY-NC-ND 4.0 declarations on both audio and annotation records. A no-derivatives warning is emitted for UnmixDB-style material; the validator does not grant permission to publish transformed or derived outputs.

## Important boundaries

- Test fixture byte strings exercise manifest logic only; they are not audio-analysis results.
- A passing validator proves manifest integrity and policy-field completeness, not that the source licence has been interpreted correctly, that annotations are musically accurate, or that the audio itself has been analysed.
- Audio remains local and outside Git.
- The manifest is not frozen or accepted as an evaluation corpus until all exact source IDs, licences, file hashes, annotation mappings and artist-disjoint splits are independently reviewed.


## Build an RWC-P local manifest

The RWC-P builder maps the documented `RWCID` values to exact WAV names and matching curated beat files, reads WAV headers, checks duration against the RWC metadata, hashes each audio file, and assigns deterministic artist-disjoint splits.

```text
python tools/mi01/build_rwc_manifest.py --metadata-csv path/to/rwc-annotations/metadata.csv --audio-root path/to/RWC-audio --beats-root path/to/rwc-annotations/01_annotations_preprocessed/beats --subset RWC-P --output path/to/rwc-p-manifest.json
```

The audio root may contain nested folders; each RWC WAV filename must resolve uniquely. The beat root must contain the `RWC-P` directory. The RWC-P beat CSVs are semicolon-separated with columns `t` (seconds) and `beat` (beat-in-bar index; inspected examples use 1–4, with 1 marking the downbeat), not a binary downbeat flag. The builder currently enables **RWC-P only** because that subset has a verified one-to-one mapping between its 100 audio IDs and curated beat CSVs. Other subsets are intentionally blocked until split/suffix mappings are separately verified.

The builder labels both audio and curated beat annotations as CC BY-NC 4.0 research-only inputs. It does not include the original AIST archive annotations, whose README carries separate research-only/no-redistribution restrictions. The generated manifest is still a local candidate: run the validator and independently review every source/licence mapping before freezing any evaluation split.

The builder and validator use only Python's standard library. WAV files are read for header metadata and hashing; this step does not perform beat tracking, musical analysis or transition evaluation.

## Run an offline pairwise transition experiment

The MI-01E runner reads a local JSONL candidate manifest, opens the referenced WAV windows under an explicit audio root, measures pairwise feature proxies, ranks candidates and writes an explained JSONL report. It does not upload audio, contact a service, or touch CHOOM playback.

```text
python -m tools.mi01.run_pairwise_experiment --input path/to/candidates.jsonl --audio-root path/to/local-audio --output path/to/ranked-results.jsonl
```

Optional feature-family ablations can be repeated, for example:

```text
python -m tools.mi01.run_pairwise_experiment --input path/to/candidates.jsonl --audio-root path/to/local-audio --output path/to/no-bass-results.jsonl --ablate low_frequency
```

Each non-empty input line is one JSON object with schema_version 1, unique candidate and track IDs, positive overlap_seconds, usable_audio_seconds, and outgoing / incoming window objects. Each window has a root-relative WAV path, start_seconds, duration_seconds (4–60 seconds), bpm, grid_offset_seconds, and optional phrase_bars (default 8). Optional hard_failures and risks are arrays of non-empty strings. Unknown fields, duplicate candidate IDs, path traversal, paths resolving outside the audio root, invalid numeric values and malformed records fail closed.

Output rows contain rank (null for excluded/abstained candidates), uncalibrated score, feature coverage, confidence, per-family components, risks, hard failures and explanation. The runner preserves explicit abstention. It does not interpret scores as probabilities or make a recommendation about what a DJ should play.

The runner's tests use generated local PCM fixtures and verify deterministic ranking, path containment, strict schema handling, duplicate-ID rejection and recorded ablations. They do not validate musical preference. Only use audio whose rights permit the intended research and keep it outside Git.


### Compare transition baselines on the same candidate set

Use the same manifest and local audio windows for B1, B2 and B3:

```text
python -m tools.mi01.run_pairwise_experiment --input path/to/candidates.jsonl --audio-root path/to/local-audio --output path/to/baseline-comparison.jsonl --compare-baselines
```

B1 uses mechanical + grid-phase fit; B2 uses grid-phase + transition-edge energy; B3 uses the full available pairwise evaluator. The output reports scores, ranks, abstentions and coverage per strategy for each identical candidate. Scores are compared as rankings within each strategy, not subtracted across strategies because their feature denominators differ. Scores remain uncalibrated research rankings, not probabilities or validated musical quality. This mode cannot be combined with `--ablate`.


### Blinded human preference study

Create seeded, left/right-randomized ballots from already-rendered WAV clips:

```text
python -m tools.mi01.human_eval create --input candidates.jsonl --audio-root rendered-clips --ballots listener-ballots.jsonl --key restricted-key.jsonl --seed 20261229
```

Summarize locked listener responses:

```text
python -m tools.mi01.human_eval summarize --ballots listener-ballots.jsonl --responses listener-responses.jsonl
```

After responses are frozen, compare them against matched strategy rankings:

```text
python -m tools.mi01.human_eval evaluate --key restricted-key.jsonl --responses listener-responses.jsonl --rankings baseline-comparison.jsonl
```

The ballot file omits candidate IDs and strategy scores; keep the identity key restricted until responses are locked. The evaluator reports descriptive pairwise agreement, ties and abstained rankings, not statistical significance. This tooling requires pre-rendered, metadata-scrubbed WAV clips and does not invoke CHOOM or download audio.
