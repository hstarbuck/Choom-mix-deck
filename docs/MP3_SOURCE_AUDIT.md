# CHOOM MIX DECK — MP3 compatibility source audit

**Scope and provenance**

This is a source-level review of the available MP3 fallback prototype snapshot (JUCE 7-compatible project, including the experimental FFmpeg fallback), not a review of the unmodified release source archive. It is not a build report. No Windows executable was built, no original failing user MP3 was available, and no integrated-app playback test was run. Do not treat the prototype as verified or merge it into `main`.

## Findings

### F1 — Fallback can silently accept truncated audio (high severity)

In `src/engine/TrackData.cpp:190-196`, FFmpeg is invoked with `-err_detect ignore_err`. At lines 243-253, success is determined by exit code plus existence/size of the output WAV. There is no comparison between input duration/frame count and decoded WAV duration/frame count, nor any surfaced “recovered with missing frames” state.

The synthetic damaged fixture previously exercised in the standalone FFmpeg script produced a WAV about 17 seconds shorter than the nominal 23:54 input while FFmpeg exited successfully. That proves the transcode can salvage a playable partial stream; it does not prove the integrated JUCE fallback can distinguish partial recovery. As written, a truncated WAV can be accepted and loaded as if it were complete.

**Required change:** represent fallback outcome as complete / partial / failed. Compare decoded duration against a defensible independent estimate (ffprobe or parsed frame scan); if incomplete, require explicit user confirmation or fail closed by default. Show recovered duration and loss estimate. Never silently label partial recovery as a normal successful load.

### F2 — MP3 frame-count estimate and chunk read failure are conflated (confirmed design limitation)

`decodeReader` trusts `reader.lengthInSamples` to allocate the full in-memory buffer (`TrackData.cpp:130-145`) and treats any `reader.read` false result as fatal (`146-153`). The outer decode retries with FFmpeg after a JUCE read failure (`308-318`), which is a sensible compatibility fallback, but it does not establish why the original MP3 reader failed.

The user-reported failure offsets are block-aligned because the error reports the start of the 65,536-frame request, not the exact failing frame. The log location therefore cannot be used as an exact corruption location.

**Required change:** instrument requested range, reader length, source file size, reader format, sample rate, channels, and exact per-block result; add a diagnostic-only mode that scans reads without allocating the full decoded track. Keep “reader estimate ended early”, “decoder failed inside declared range”, and “out-of-range EOF” as separate outcomes.

### F3 — Concurrent decode memory pressure remains possible (high risk, not proven root cause)

The application thread pool has two workers (`MainComponent.h:51`). Deck loads call `TrackData::decode` on that pool (`DeckController.cpp:23-27`); library analysis also calls the same whole-file decoder on the same pool (`LibraryPanel.cpp:155-165`). Each decode allocates a stereo float buffer sized to the entire reported track (`TrackData.cpp:130-140`). The 1 GB per-track cap (`TrackData.cpp:121-128`) is not an aggregate process budget.

The FFmpeg fallback lock (`TrackData.cpp:173-175`) serializes fallback transcodes only; it does not serialize ordinary JUCE decode allocations or a library analysis decode against a deck decode. This is a plausible memory-pressure path, but there is no evidence yet that it caused either supplied file failure.

**Required change:** implement a process-wide decode admission controller with an aggregate memory budget and bounded concurrent decodes. Avoid loading a full extra copy for library analysis; use bounded/streamed analysis where practical. Log peak estimated and actual decode memory.

### F4 — Fallback runtime dependency and timeout are explicit operational constraints

The fallback searches for `ffmpeg.exe` beside the application (Windows) or `ffmpeg` beside the executable (non-Windows), then falls back to PATH (`TrackData.cpp:177-200`). It has a hard ten-minute timeout (`219-240`). The dependency is not bundled by this code.

**Required change:** installer/runtime documentation must state this dependency; preflight FFmpeg availability and version; test the packaged Windows path. Make timeout configurable or derive it from file size/expected decode throughput, with cancellation retained.

### F5 — The original reproduction gap remains open

The standalone generated fixtures passed the FFmpeg transcode script, and the synthetic damaged fixture produced a shortened but readable output. Those tests do not reproduce the original JUCE read failure, do not prove that either original file is corrupt, and do not validate the integrated fallback. The originals were not available to this audit.

**Required change:** add deterministic generated fixtures for CBR/VBR, Xing/Info headers, ID3v2 variants, trailing tags, truncated final frames, midstream junk, and valid files whose duration crosses a 65,536-frame boundary. Run each through JUCE reader, FFmpeg probe/transcode, and the integrated loader. Assert exact duration/sample-count policy and distinguish complete vs partial recovery.

## Recommended order

1. Add decoder diagnostics and a non-allocating read probe to establish the actual JUCE failure class.
2. Fix partial-recovery semantics before enabling the fallback for users.
3. Add aggregate decode memory admission and serialize or budget all decode paths, not only FFmpeg.
4. Add fixture matrix and regression tests around exact duration and frame-count behavior.
5. Build with the release Windows toolchain and test both real decks, library analysis, cancellation, and simultaneous loads.
6. Only then decide whether FFmpeg fallback belongs in the release build.

## Evidence boundary

- Confirmed by source inspection: whole-file stereo allocation; per-track rather than aggregate memory cap; two-worker shared pool; fallback-only lock; FFmpeg partial-error-tolerant invocation; no output-duration completeness check.
- Confirmed by prior standalone prototype test record: FFmpeg produced a shortened WAV from the synthetic damaged MP3 while returning success.
- Not established: exact reason the user's original MP3 files fail in JUCE; whether memory pressure caused either failure; whether the integrated prototype compiles or behaves correctly on Windows; whether the user's originals would be recovered fully or partially.
