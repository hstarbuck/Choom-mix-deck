# Audio source architecture (audit branch)

## Scope

This document describes the implementation on `audit/audio-source-architecture`. It is not a claim that the branch is a production release. The desktop application remains a two-deck DJ engine; this work changes how track samples are stored, fetched and indexed without replacing transport, interpolation, scratching, loops, cues, mixer or effects.

## Playback model

```text
TrackData
  ├── metadata / cues / analysis
  ├── waveform peak index
  │     ├── fine base level (32 source frames per peak)
  │     └── 2x coarser levels, built to one peak
  └── AudioSource
        ├── ResidentAudioSource  — smaller tracks, stereo float buffer
        └── PagedAudioSource     — large tracks, bounded decoded-page cache
```

`AudioSource::tryRead4()` is the real-time sample-access seam. The deck continues to own transport position, interpolation, scratching, reverse, loops, cues and declick transitions. It requests the same four adjacent samples used by the existing Catmull-Rom interpolator. Source misses are explicit and non-blocking.

## Paged source and shared resource manager

- A page contains 16,384 stereo float frames (128 KiB).
- Each source owns 32 slots (4 MiB). A source's cache quota is fixed; it cannot consume another deck's slots.
- A process-wide `AudioPageManager` owns two decoder worker threads and fairly services up to four registered source contexts. Four contexts cover the two active decks plus in-flight replacement loads. The resulting hard ceiling for decoded page caches is 16 MiB.
- Workers service source contexts in round-robin order. A source's current interpolation page is enqueued before its boundary and velocity-prefetch requests, so its local FIFO favours immediate playback demand. A source-level queued-key table coalesces duplicate requests for the same cache slot.
- Each source's `AudioFormatReader` is accessed by at most one manager worker at a time. Different sources may decode concurrently.
- A worker claims a source under the manager registry lock and increments its active-job count before releasing the lock. Source teardown unregisters it and waits for claimed work to finish; a queued raw source pointer cannot outlive the source.
- The audio callback only pins published pages, copies four samples, updates atomics and enqueues misses. It does not decode, perform file I/O, allocate, take a mutex, wait on a condition variable or join a worker.
- A miss holds the requested transport position. During a cold seek the deck can continue the previous audio window where available, then uses the existing short crossfade when the destination becomes readable.
- The first two pages are decoded before activation. Decoder failures are remembered per slot to prevent an unbounded retry storm.

The manager is deliberately small and deterministic: two workers, four source contexts and fixed per-source quotas. It is not a general-purpose dynamically resizing cache, and it does not coalesce reads across separate sources that happen to reference the same file.

## Waveform index

- The finest level stores min/max amplitude and three frequency-band magnitudes for each 32-frame source block.
- Coarser levels combine pairs of child peaks, doubling the source-frame span at each level until one peak covers the track.
- The UI chooses a level from source frames per screen pixel. Fine zoom uses the base index; wider views use progressively coarser levels, avoiding a scan through millions of fine peaks for every paint.
- Coarse min/max values preserve extrema. Band magnitudes use the maximum of child magnitudes, a conservative visual aggregation rather than a mathematically exact recomputation of RMS across the larger interval.
- Resident and paged tracks build the same index. Paged indexing uses a separate sequential reader on a background worker; the UI reads the vectors only after the release/acquire ready flag publishes the completed index.

The base stride is 32 frames (about 0.73 ms at 44.1 kHz). The pyramid uses less than one additional base-level vector of storage. Decode admission reserves twice the base-index estimate, plus the decode chunk and source storage, before allocation.

## Memory accounting

The process-wide `DecodeBudget` reserves resident PCM or the paged cache, the waveform index estimate, decode scratch and caller-declared scratch before allocation. Loaded tracks retain their reservation until the `TrackData` is destroyed. The default budget is 25% of reported physical RAM, clamped to 256–3,000 decimal MB (1,500 MB fallback if RAM size is unavailable). It can be overridden with `CHOOM_DECODE_BUDGET_MB` (minimum accepted override: 256 MB).

The page manager's decoded-page ceiling (16 MiB) is separate from the broader decode budget. Paged BPM/key analysis reserves its bounded analysis window separately and releases it when complete. The independent MP3 scanner temporarily reserves its compressed-file copy. This is an admission budget for allocations the application explicitly accounts for, not an operating-system process-memory limit; it does not include JUCE/UI state, artwork images, library metadata, OS caches or allocations internal to codec libraries.

## Remaining limits and verification boundaries

1. The manager uses fixed quotas and round-robin worker scheduling. It has no dynamic quota borrowing, explicit priority classes, cross-source same-file coalescing, or loop-boundary-aware prefetch.
2. Each source has one serial decoder lane. Two workers permit two independent files to decode concurrently; a third and fourth source wait fairly. Heavy decoder latency can still delay another source.
3. The prefetch horizon is bounded (up to eight pages). Extreme scratch movement or repeated arbitrary seeks can outrun it. The hold/ghost policy avoids silently skipping unavailable audio but is not proof of zero audible interruption for every gesture.
4. A paged track is activated after the opening pages are primed. Remaining pages are decoded and checked on demand; the full file is not pre-decoded or integrity-verified before activation. Paged loads remain reported as unverified.
5. The application self-test includes a sparse 50-minute WAV, distant 64-bit seeks, simultaneous deck playback and concurrent cold seeks on two 50-minute sources. These are deterministic software tests, not a substitute for long real-world playback with physical audio hardware.
6. Codec-wide long-file random-seek parity (WAV, AIFF, FLAC, OGG and MP3, including VBR and damaged inputs), worker-starvation stress, replacement/cancellation races, and low-memory recovery still require dedicated validation.
7. Real audio-interface callback timing, dropout performance, MIDI controllers and physical scratch hardware cannot be certified by hosted CI.

Do not infer production readiness from a successful compile or self-test alone.
