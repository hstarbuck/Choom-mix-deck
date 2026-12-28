# Python Research Assessment

**Labels:** AUDIT-PYTHON, AUDIT-QUALITY  
**State:** Source-inspected; no Python analysis candidate has been implemented or benchmarked.

## Existing CHOOM baseline

The current implementation is in `src/analysis/BpmAnalyzer.cpp` and exposed through `src/analysis/BpmAnalyzer.h`.

### BPM and beat grid

The current BPM path:
- derives a log-magnitude spectral-flux onset envelope;
- uses autocorrelation and a tempo comb with a 60–200 BPM search;
- ranks local tempo candidates and evaluates octave-related half/double-time interpretations;
- refines tempo and phase against the onset envelope;
- refines phase against waveform attacks at approximately millisecond resolution;
- estimates downbeat phase from low-frequency energy across a four-beat cycle;
- supports cancellation checks during the expensive candidate search.

### Key

The current key path:
- caps analysis at 120 seconds;
- downsamples toward 11,025 Hz;
- uses a 4,096-point FFT with 50% overlap;
- accumulates chroma from 55–1,800 Hz;
- correlates the chroma vector against rotated major and minor key profiles;
- returns unknown when the best correlation does not exceed 0.2.

### Paged tracks

The shared track-analysis path reopens the exact decoded backing file and reads a bounded 240-second analysis window under the application's decode budget. This means a Python proposal must respect the existing memory budget and cancellation semantics.

## What Python could legitimately add

- independent algorithm research and comparison;
- corpus preparation and annotation tools;
- offline feature extraction for musical similarity/texture;
- structured evaluation and visual inspection of algorithm errors;
- model experiments that never execute in the audio callback.

Python should not be introduced into the callback or become a synchronous dependency of playback.

## Required corpus before an accuracy claim

The repository currently has codec and playback fixtures, but those do not constitute a labelled musical-analysis corpus. The next research step needs legally redistributable audio with:
- known tempo and beat positions;
- downbeat labels or explicit uncertainty;
- key labels and ambiguous/mixed-key examples;
- genre and recording-condition coverage;
- intros, breakdowns, silence, live recordings and tempo changes;
- provenance, licence and cryptographic hashes.

Synthetic audio can test controlled cases, but it cannot stand in for a real-music evaluation.

## Gate

No Python analyzer should be implemented as a CHOOM production service until a corpus and baseline evaluation exist. First compare offline research candidates with the current C++ implementation. A candidate must show a meaningful, repeatable improvement or a new musical capability before packaging and inter-process costs are considered.
