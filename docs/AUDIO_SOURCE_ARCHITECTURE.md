# Audio source architecture (audit branch)

## Playback model

```text
TrackData
  ├── metadata / cues / analysis
  ├── waveform peak index (published when ready)
  └── AudioSource
        ├── ResidentAudioSource  — small files, existing stereo float buffer
        └── PagedAudioSource     — large files, bounded decoded-page cache
```

AudioSource::tryRead4() is the real-time sample-access seam. The deck still owns transport, interpolation, scratching, reverse, loops, cues and declick transitions. It asks the source for the same four adjacent samples used by the existing Catmull-Rom interpolator.

## Paged source

- A page contains 16,384 stereo float frames.
- Each paged source has 32 slots: 4 MiB of decoded PCM.
- A single worker owns the AudioFormatReader and fills pages.
- The audio callback uses a bounded SPSC request ring and atomics to pin published pages. A writer bit and reader pin count prevent a worker from replacing a page while the callback copies from it.
- A miss is nonblocking. The deck holds its requested transport position; during a cold seek it continues the old audio window where available, then uses the existing short crossfade when the destination becomes readable.
- The first two pages are decoded before the track is activated. This keeps the initial play action from starting on a cold page.
- Decoder failures are remembered per slot so a corrupt page does not create an unbounded request/retry storm.

No decoder call, file I/O, allocation, mutex, condition-variable wait or worker join occurs in tryRead4(). Worker shutdown is owned by the source lifetime and occurs outside the audio callback.

## Memory accounting

The decode budget reserves the selected source storage, waveform index, decode chunk and caller-declared scratch before allocation. Resident tracks reserve their complete stereo PCM buffer. Paged tracks reserve their fixed 4 MiB cache instead. The independent MP3 scanner reserves its compressed-file copy temporarily. Paged BPM/key analysis obtains a separate reservation for its bounded analysis window and releases it when complete.

## Independent consumers

Paged tracks are activated after the opening pages are primed. Waveform peaks are built by a separate sequential reader in a background job; the UI does not read the peak vector until an atomic ready flag publishes it. BPM/key analysis uses a separate reader and a bounded first-four-minute window, also in the background. Neither operation requires the deck to retain whole-track PCM.

## Current limitations / next engineering step

1. Each paged source currently owns one worker and one 4 MiB cache. A shared process-wide AudioPageManager with two-deck quotas, priority scheduling, cross-source request coalescing and explicit cancellation/generation handling remains the next architectural step.
2. Prefetch prioritises the current page and follows platter velocity with a bounded horizon of up to eight pages. It is not yet loop-boundary-aware, and very fast scratch or rapid arbitrary seeks can still outrun the cache. The hold/ghost policy prevents the transport from silently skipping unavailable audio, but does not guarantee zero audible interruption under every gesture.
3. Full-track integrity is not established before activation. The initial window is verified; later pages are verified as they are requested. Paged loads are intentionally reported as unverified.
4. MP3, FLAC, OGG, AIFF and WAV need long-file random-seek parity tests, including VBR MP3 and damaged files. The current self-test exercises a forced-paged WAV fixture; codec-wide parity is not yet claimed.
5. Simultaneous paged playback on both decks has a self-test. Simultaneous loading/playing, cache pressure, worker starvation, low-memory recovery, cancellation/replacement races and physical audio/MIDI hardware still require dedicated stress validation.

The branch is an engineering test target. Do not infer production readiness from compilation or a passing self-test alone.