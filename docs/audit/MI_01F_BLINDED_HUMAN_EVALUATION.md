# MI-01F — Blinded human preference evaluation

## Purpose

MI-01E can rank candidate transitions, but its scores are uncalibrated and its current feature proxies cannot establish musical preference. MI-01F adds the first operational path for collecting independent human pairwise judgements without exposing candidate IDs or algorithm scores to listeners.

## Input contract

Prepare a JSONL manifest containing exactly these fields per rendered candidate:

- `candidate_id`: stable internal ID.
- `comparison_group`: candidates that are valid alternatives for the same outgoing-track/context decision.
- `audio_path`: path to an already-rendered, metadata-scrubbed WAV clip, relative to the audio root.

Each comparison group must contain at least two candidates. The tool generates every unordered pair once per group. It verifies each WAV is readable, computes SHA-256 hashes, rejects duplicate IDs and prevents paths (including symlinks) from escaping the supplied audio root.

The tool does **not** render audio, alter CHOOM, upload clips, or infer candidate quality.

## Blinding and reproducibility

The generator emits two separate JSONL files:

1. **Listener ballot file:** opaque ballot ID, left/right clip paths and clip hashes. It contains no candidate IDs, strategy labels, feature scores or model explanations.
2. **Restricted identity key:** ballot ID mapped to comparison group and left/right candidate IDs.

A caller-supplied random seed makes left/right orientation and ballot IDs reproducible. Keep the identity key away from listeners and whoever administers the listening session. The clip files themselves must be metadata-scrubbed and named neutrally; the generator cannot guarantee that their audio content or filenames do not reveal provenance.

## Response contract

One JSONL response per listener and ballot:

- `ballot_id`
- `listener_id` (use a pseudonymous study code, not a real name)
- `choice`: `left`, `right` or `tie`

Duplicate listener/ballot submissions and unknown ballot IDs are rejected. Summary output preserves left/right orientation counts and ties; resolve the identity key only after responses are locked. The first implementation does not claim statistical significance, estimate a population preference model, or adjust for listener effects.

## Commands

Create blinded ballots:

```text
python -m tools.mi01.human_eval create --input candidates.jsonl --audio-root rendered-clips --ballots listener-ballots.jsonl --key restricted-key.jsonl --seed 20261229
```

Summarize collected responses:

```text
python -m tools.mi01.human_eval summarize --ballots listener-ballots.jsonl --responses listener-responses.jsonl
```

## Study protocol and limitations

- Render the same transition window duration, loudness target and playback format for every candidate in a comparison group.
- Use the same source track, outgoing context, incoming cue and transition duration for all alternatives in a group. Record these in the restricted study ledger, not the listener ballot.
- Normalize playback loudness using a documented method without changing relative dynamics within the transition.
- Randomize left/right order using the fixed seed; do not tell listeners which algorithm proposed a candidate.
- Ask listeners to judge musical coherence / preference, not technical cleanliness alone. Provide a tie option.
- Use multiple independent listeners per pair. Do not treat repeated votes from one listener as independent listeners.
- Freeze the ballot set and response file before unblinding candidate IDs or algorithm ranks.
- Keep human labels separate from the feature weights and thresholds until the evaluation is complete.

The generator creates exhaustive pairwise comparisons within each group, so the number of ballots grows as n(n-1)/2 per group. Keep candidate sets small and musically meaningful. No audio dataset is bundled or downloaded. This tooling is not yet connected to a CHOOM audio-rendering/export path; rendered clips must be prepared separately.

## Next evaluation gate

After collecting blinded votes, join the locked response summary to the restricted identity key and then to the B1/B2/B3 rank outputs. Report pairwise preference agreement, ties, abstention coverage and listener-level variation separately. Do not tune weights on the same votes used for final evaluation; reserve a held-out listener or comparison set before any calibration.


## Comparing human votes with B1/B2/B3

After votes are locked, use the restricted identity key to compare each decisive listener choice with each strategy's pairwise ordering:

```text
python -m tools.mi01.human_eval evaluate --key restricted-key.jsonl --responses listener-responses.jsonl --rankings baseline-comparison.jsonl
```

The report gives, per strategy, decisive votes, correctly ordered votes, pairwise agreement, and votes for which the strategy abstained. Ties are counted separately and do not enter the decisive denominator. This is descriptive agreement on the collected sample only; it is not a significance test or a population preference estimate. Preserve the identity key and do not tune weights on the same responses used for final evaluation.


## CHOOM render integration boundary

The current ballot tool deliberately accepts already-rendered WAVs and does not claim to produce them. Repository inspection confirms a viable production-engine foundation: `AudioEngine::renderOffline()` drives the same `processBlock()` path without an audio device; `tests/Selftest.cpp` already exercises this path for mixer/crossfader behavior, AutoMix automation and recording. `testRecording()` writes a WAV and checks that decoded samples match the offline engine output. `DeckEngine::loadTrack()`, `setGrid()`, `Cmd::AutoMixPrime` and `AudioEngine::scheduleAutoMixTransition()` provide the relevant deck/transition primitives.

This is not yet a manifest-driven renderer. Before using rendered clips for preference claims, a dedicated headless exporter must be implemented and tested for: correct cue/start positions; identical master, EQ, fader and crossfader settings across candidates; exact fade start/duration; deterministic sample rate and output format; source-file immutability; output hash/manifest integrity; and safe handling of paged tracks (or an explicit fail-closed limitation). The renderer must use the actual engine path, not a parallel Python approximation. No production UI or real-time callback changes are required for this research exporter.


## Production-engine transition render proof

The audit now includes a focused engine-level integration test, registered as `--selftest mi01f-render`. It creates two distinct in-memory stereo source tracks, loads them into the real decks, primes the incoming platter at a cue while its AutoMix envelope is muted, schedules the paired production transition, and records the actual `AudioEngine::renderOffline()` master output to a 24-bit WAV. The test reopens that WAV and checks its duration, audible left/right channels, and completed outgoing/incoming envelope endpoints.

The test runs inside the full CHOOM application self-test executable on Windows Server 2022 and Ubuntu 24.04. It does not open an audio device, download music, or ask the user to run a local prototype. CI retains the concise self-test report for each platform.

**Scope boundary:** this proves that the production engine can render and record a controlled AutoMix transition. It is not yet the manifest-driven candidate exporter. It does not yet validate arbitrary source-file decoding, candidate-window mapping, metadata-neutral output naming, deterministic output hashes, paged-source policy, or full export-manifest integrity. Those remain explicit gates before clips are used in blinded listening.
