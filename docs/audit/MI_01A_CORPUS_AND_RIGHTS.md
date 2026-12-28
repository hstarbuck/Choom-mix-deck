# MI-01A — Corpus, Rights and Evidence Plan

**Labels:** AUDIT-MIX-INTELLIGENCE, AUDIT-CORPUS, AUDIT-RIGHTS, AUDIT-QUALITY  
**Status:** Research-source review complete; corpus acquisition is gated on per-item rights validation.  
**Branch:** `audit/cross-language-workshop`  
**Production impact:** None. No audio is copied into this repository and no production dependency is introduced.

## Decision summary

There is no single public dataset that supplies all of the evidence MI-01 needs. The work therefore uses a **composite evidence design** with separate roles:

1. RWC 2.0 supplies copyright-cleared research audio and useful beat/structure annotation coverage, but its current audio licence is **CC BY-NC 4.0**. It is not approved for commercial redistribution or use in a commercial CHOOM product without separate permission.
2. UnmixDB supplies a DJ-mix-oriented benchmark with generated mixes and known source material/transition ground truth under CC BY-NC-ND 4.0. It is a conditional read-only, non-commercial research input for alignment and cue reconstruction; its licence does not permit distributing adapted mixes. Generated transitions are not a substitute for human DJ preference.
3. Human annotation supplies the missing pairwise musical judgement: whether two passages work together, why, and for whom.
4. FMA and MTG-Jamendo are candidate expansion pools only. Their dataset-level descriptions do not replace checking the actual licence attached to every selected audio item.
5. SALAMI is an annotation source, not an audio source: its annotations are useful, but the underlying recordings are not generally redistributable.

**No dataset is approved as a complete transition-intelligence ground truth.** A track's beat or section labels do not tell us whether a specific incoming/outgoing pair makes a good DJ transition.

## Source assessment

| Source | What it contributes | Rights / access finding | MI-01 disposition |
|---|---|---|---|
| RWC Music Database 2.0, Zenodo DOI 10.5281/zenodo.17177919 | 315 recordings across popular, classical, jazz, genre and royalty-free subsets; WAV audio. The annotation repository documents a direct ID rule: `RWCID` plus `.wav` yields the released audio filename. Its metadata also carries manually annotated music-start/music-end times and duration. Curated annotations include aligned MIDI, beats and chords; the current preprocessed beat tree contains 100 RWC-P files, with filenames such as `RWC_P001.csv`. Beat CSVs are semicolon-separated with beat time in seconds and a beat-in-bar index (the inspected RWC-P examples use 1–4; beat 1 marks the downbeat), not a binary flag. The separate AIST archive contains additional chorus, lyrics, vocal/instrumental activity and MIDI material, but its own README states research-only use and prohibits redistribution without prior permission; those annotations must be rights-reviewed separately and are not covered automatically by the RWC 2.0 audio licence. | Zenodo record states CC BY-NC 4.0. Research-only; attribution required; non-commercial restriction applies. | **Approved for isolated non-commercial research evaluation**, subject to preserving attribution and licence metadata. Never bundle audio in CHOOM or imply commercial clearance. |
| UnmixDB, Zenodo record 1422385 | Automatically generated DJ mixes based on open-licensed electronic tracks, with known mix construction and ground truth: track start/stop, fade-in/fade-out intervals, cutpoints, BPM, speed factors and cue-in/cue-out/join points. The maintainers publish a v1.1 good-mix list excluding broken mixes and excessive-silence cases. | The Zenodo record explicitly applies CC BY-NC-ND 4.0. This is non-commercial and no-derivatives: treat the supplied excerpts/mixes as read-only research inputs, do not publish remixed/adapted audio, and obtain specialist review before distributing derived audio or a repackaged dataset. Item-level source provenance still needs to be retained. | **Conditional, read-only non-commercial research use**: local analysis only after rights review. Use the v1.1 good-mix subset for technical alignment/transition reconstruction, not human preference labels. |
| SALAMI annotations | More than 2,200 structural annotations across more than 1,300 tracks, often with two annotators. | Annotation data are offered for free use; underlying audio is not shareable and must be obtained independently under its own rights. | **Annotation-only reference**. Do not download audio from unofficial mirrors or treat title/artist matches as audio permission. |
| FMA | Large full-length and 30-second music collection; track metadata and per-track licence metadata. | Individual audio files carry artist-selected licences; metadata CC BY 4.0 does not grant blanket audio rights. | **Candidate expansion pool**. Include a track only after checking its exact licence and permitted use. |
| MTG-Jamendo | More than 55,000 full tracks with uploader tags for genre, instrument and mood/theme. | Tracks are described as Creative Commons; exact item licence and attribution obligations still need to be retained. Tags are not structural ground truth. | **Candidate expansion pool** for coverage and mood descriptors, with per-track licence validation. |
| DJ mix evaluation dataset (Werthen-Brabants, 2018) | Ground-truth extraction and transition-analysis research artefact. | Public repository points to an external download but does not establish a clear audio redistribution licence in its README. | **Quarantined pending rights evidence**; do not acquire or redistribute audio yet. |
| 1001Tracklists real-world mix analysis corpus | Published research analyses 1,557 mixes, 13,728 tracks and 20,765 transitions. | Publication describes the research corpus, not a general licence to redistribute source mixes/tracks. | **Methodological reference only**. No scraping or audio acquisition under this phase without explicit rights. |

## Source links and citations

- RWC 2.0 dataset and explicit CC BY-NC 4.0 licence: https://zenodo.org/records/17177919
- RWC 2.0 annotation repository and RWCID-to-audio filename mapping: https://github.com/rwc-music/rwc-annotations
- UnmixDB Zenodo record and CC BY-NC-ND 4.0 terms: https://zenodo.org/records/1422385\n- UnmixDB creation, label/cue file formats and v1.1 good-mix subset description: https://github.com/Ircam-RnD/unmixdb-creation
- SALAMI annotation access and audio caveat: https://ddmal.ca/research/salami/annotation/
- FMA dataset and per-track licensing explanation: https://github.com/mdeff/fma
- MTG-Jamendo dataset: https://github.com/MTG/mtg-jamendo-dataset
- DJ mix evaluation dataset: https://github.com/werthen/dj-mix-evaluation-dataset
- Real-world DJ mix analysis paper/data description: https://zenodo.org/records/4245544

## Corpus architecture

The experiment uses three explicitly separated evidence layers.

### Layer A — track-analysis benchmark

Purpose: test time-varying features against independently annotated real music.

- Initial mapping pilot: RWC 2.0 Popular subset (RWC-P), whose current metadata labels the subset as Popular / J-pop. This is a narrow Japanese-pop pilot, not a genre-diverse evaluation set. Add RWC-G/J/R only after their one-to-one audio/annotation mappings are verified; do not generalize results from RWC-P alone.
- Keep audio outside Git; record dataset version, subset, source identifier, file hash, duration, sample rate, channels, exact licence, attribution and local relative path.
- Use the CC BY-NC 4.0 preprocessed beat/chord annotations where available. The beat CSV contract is semicolon-separated — beat time in seconds and a downbeat flag — and the RWCID-to-filename mapping is documented. Treat the AIST archive as a separately restricted source: its own README says research-only and no redistribution without prior permission. Do not copy those archive files into CHOOM or this repository unless permission is documented.
- Preserve uncertainty and annotation disagreement; never silently convert missing labels into negatives.
- RWC is non-commercial research material. The research manifest must carry a prominent `NONCOMMERCIAL_ONLY` flag and prohibit reuse in a commercial release without a separate rights review.

### Layer B — transition mechanics benchmark

Purpose: validate mix-to-track alignment, cue-point recovery, overlap reconstruction and transition-window mechanics.

- UnmixDB is the first technical candidate because it provides generated electronic-dance mixes with exact source/fade/cue ground truth. Its CC BY-NC-ND 4.0 licence means it is treated as a read-only non-commercial research input; do not publish adapted audio or repackaged mixes. It does not represent broad genre coverage or human DJ preference.
- Treat generated transition settings as known construction labels, not as evidence that the transition sounds good.
- Do not train or tune pairwise musical preference against the generated mix alone.
- Before acquisition, record the Zenodo record's file list, v1.1 good-mix membership, source-track provenance, and any per-item exclusions; preserve the CC BY-NC-ND restriction in every derived manifest.

### Layer C — human preference benchmark

Purpose: evaluate whether the proposed windows are musically useful.

- Build a separately consented, locally held set of real track-pair excerpts.
- Each source recording must have a documented licence or explicit permission that covers the intended research use.
- The repository stores only hashes, metadata, annotations and reproducible local-file instructions unless the exact licence expressly permits redistribution.
- Include successful, weak, near-miss and deliberately contrasting transitions.
- Include rap/hip-hop, electronic, pop, rock, instrumental and acoustically sparse examples; do not let EDM dominate the definition of musical fit.

## Rights ledger requirements

Every audio asset and every separately licensed annotation source must have these fields before it can enter an evaluation run:

- dataset and dataset version;
- stable source identifier and source URL;
- exact file SHA-256;\n- annotation source and its separate licence/restriction record where the annotation terms differ from the audio terms;
- creator/artist and title where supplied;
- licence identifier and canonical licence URL;
- attribution text required by the source;
- commercial-use permission: yes/no/unknown;
- modification/adaptation permission: yes/no/unknown;
- redistribution permission: yes/no/unknown;
- local-only / research-only / redistributable classification;
- acquisition date and reviewer;
- any source-specific restrictions or uncertainty.

Unknown is not equivalent to permission. If rights cannot be established, the item remains excluded.

## Split and leakage policy

- Split by artist first, then track; no artist may appear in more than one of development, validation and held-out evaluation.
- Keep all versions, remasters, edits and alternate mixes of the same composition in one split.
- Keep paired transition examples intact: neither track may leak across development and held-out sets.
- Freeze the held-out manifest by hash before model or threshold tuning.
- Keep a source-specific split report and genre/condition coverage report.
- Do not use a dataset's existing split blindly if it conflicts with the artist/track-pair leakage rules.

## Acquisition gate

No audio download or feature-extraction implementation begins until:

1. exact record and file-level licence terms are captured;
2. each selected item has a complete rights-ledger row;
3. RWC's non-commercial boundary is enforced in the runner and output metadata;
4. audio stays out of Git and release packages;
5. the corpus manifest is reproducible from user-provided local paths or permitted public downloads;
6. annotation identifiers are proven to map to the exact audio version.

## Annotation-specific rights boundary\n\nRWC 2.0 audio is released under CC BY-NC 4.0. The curated “preprocessed” annotation repository also declares CC BY-NC 4.0. The separate original AIST archive contains README notices stating research-only use and no redistribution without prior permission. These are not interchangeable grants. MI-01 must retain separate rights records for audio, curated annotations and AIST archive annotations; absent explicit permission, AIST files remain local research-only inputs and are not redistributed.\n\n## What this evidence cannot establish

- RWC beat/chord/structure annotations do not establish transition quality.
- SALAMI section labels do not establish beat-grid accuracy or DJ suitability.
- UnmixDB generated transitions do not establish human preference or real-world DJ intent; its CC BY-NC-ND 4.0 terms also constrain redistribution and derivative audio.
- FMA/MTG-Jamendo uploader tags do not establish precise phrase boundaries, vocal overlap or bass conflict.
- Published 1001Tracklists analysis does not grant rights to its audio.
- A high metric on any one source does not establish broad genre coverage.

## MI-01A exit criteria

MI-01A is complete only when a versioned manifest has been generated from exact, rights-reviewed items, all hashes and annotation mappings validate, the artist-disjoint split is frozen, and the held-out source is inaccessible to tuning code. This document is a source-selection and rights plan; it is **not** a claim that the audio corpus has already been downloaded or validated.

## Research references

- Defferrard et al., “FMA: A Dataset for Music Analysis,” ISMIR 2017, https://arxiv.org/abs/1612.01840
- Balke et al., “RWC Revisited: Towards a Community-Driven MIR Corpus,” TISMIR 2026, https://doi.org/10.5334/tismir.326
- Kim et al., “A Computational Analysis of Real-World DJ Mixes using Mix-to-Track Subsequence Alignment,” Zenodo 2020, https://zenodo.org/records/4245544
