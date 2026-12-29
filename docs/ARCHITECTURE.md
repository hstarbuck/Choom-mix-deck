# Architecture

```text
src/engine      real-time core (no UI; no heap allocation or blocking locks in the audio callback)
  AudioEngine     mixer: trim -> 3-band EQ -> DJ filter -> 2 FX inserts -> meter -> cue(PFL) tap -> fader x crossfader -> master FX -> gain -> limiter -> outputs; recorder; headphone bus; AutoMix/manual mixer handoff with anchored crossfader reference
  DeckEngine      AudioSource-backed playback + platter model + loops/cues/hot cues/beat grid; one per deck
  AudioSource     resident stereo buffer adapter or bounded PagedAudioSource
  AudioPageManager process-wide page scheduler: two workers, four source contexts, 16 MiB aggregate page-cache ceiling
  TrackData       metadata, decode admission, resident/paged source ownership, waveform peak index
  JogController   hand movement -> platter messages (shared by mouse, waveform drag and MIDI)
  Eq3, Effects, Limiter
src/analysis    BpmAnalyzer (tempo, beat grid, downbeat), KeyAnalyzer
src/library     Library (XML: tracks, analysis cache keyed by size+mtime, cues, crates)
src/midi        MidiMapper (learn, absolute/button/relative, profiles), ActionRegistry; inert MidiSequencer scaffold
src/app         DeckController (load/analyse/persist/sync), ControlSurface (all actions), ShortcutMap, MainComponent (versioned workspace geometry persistence)
src/ui          LookAndFeel, JogWheel, WaveformView/OverviewView, DeckPanel, MixerPanel, FxPanel, LibraryPanel, SettingsPanel
tests           Selftest.cpp (headless engine, paging, waveform, transport and application regression tests); Windows --ui-smoke
```

## Audio storage and waveform

- Smaller tracks use a resident stereo-float buffer through `ResidentAudioSource`.
- Tracks above 256 MB decoded stereo PCM, or beyond JUCE's int-sized frame limit, use `PagedAudioSource`: 16,384-frame pages, 32 slots and 4 MiB per source.
- The process-wide `AudioPageManager` shares two decoder workers fairly across up to four source contexts (two active decks plus in-flight replacements). The aggregate decoded-page cache is capped at 16 MiB. Each source serialises access to its own reader.
- The real-time deck renderer requests four adjacent samples through `AudioSource::tryRead4()`. A miss is non-blocking; the transport holds its requested position rather than silently advancing over unavailable audio.
- Waveform indexing uses 32-frame base peaks and a 2x pyramid to a whole-track level. The UI selects the level appropriate to frames per pixel. Paged tracks are indexed through a separate sequential reader without retaining whole-track PCM. A shared cancellable waveform worker records reader reopen failures, failed frame positions and allocation/index exceptions; the UI displays the published failure reason.
- MP3 length validation compares the reader's declared duration with an independent MPEG-frame scan. A materially overstated duration is rejected before paged-source activation; MP3 recovery attempts FFmpeg decode to a temporary WAV retained for the owning TrackData lifetime. A 50-minute stereo 44.1 kHz float WAV is about 505 MiB on disk, outside the in-memory decode budget. See [the audio-source architecture](AUDIO_SOURCE_ARCHITECTURE.md) for recovery and cleanup details.
- The process-wide decode admission budget reserves selected PCM/page-cache storage, waveform index estimate and declared scratch. It defaults to 25% of reported physical RAM, clamped to 256–3,000 decimal MB (1,500 MB fallback), with `CHOOM_DECODE_BUDGET_MB` as an override. This is not a total process-memory cap; see [the audio-source architecture](AUDIO_SOURCE_ARCHITECTURE.md).

## Threading and resource ownership

- **Audio thread**: `AudioEngine::processBlock`. Reads atomics, drains per-deck command queues, reads resident or already-published pages, and mixes output. It does not decode, perform file I/O, allocate, take a mutex or wait for worker completion. The recorder uses a non-blocking try-lock before handing buffers to `ThreadedWriter`.
- **Message thread**: UI, library and `DeckController`; owns track hand-over. Old tracks remain alive until the audio thread acknowledges replacement.
- **Shared application pool**: two workers for track loading and BPM/key analysis, shared by both decks.
- **Shared waveform pool**: one process-wide worker for cancellable full-track waveform indexing. Both decks share this lane; there is not one waveform thread per deck.
- **Shared page manager**: two process-wide workers for paged audio. Workers round-robin across registered sources; each source has one serial decoder lane. Teardown unregisters a source and waits for claimed work to finish before freeing its reader/cache.
- **Recording**: `ThreadedWriter` handles disk writes away from the audio callback.
- The three application pools therefore provide five bounded workers for loading/analysis, waveform indexing and page decoding. This excludes JUCE/device threads and any internal threads created by codec libraries.

## AutoMix and manual mixer handoff

AutoMix schedules OUT/IN envelopes over the two existing decks. Tracks retain their native BPM; the system does not continuously beatmatch or time-stretch. Manual release is implemented by `AudioEngine::releaseAutoMixToManual`, called by the application and directly exercised by regression tests.

The v0.1.6 implementation transferred gain to strip faders but rewrote deck assignments to THRU, disabling the physical crossfader. v0.1.7 corrected the assignment regression. v0.1.8 keeps the physical crossfader exactly where the performer left it: each deck's current routed gain becomes its unity reference at handoff, preserving programme level at that position while keeping the control live for subsequent fades. Changes to assignment, curve, slope or reverse reset the reference to standard manual routing. Regression coverage exercises the real release function and verifies audio-level continuity through an offline render. See [CHANGELOG.md](../CHANGELOG.md) and [AUDIT_STATUS.md](AUDIT_STATUS.md).

## Workspace layout and track drag/drop

- `MainComponent` serializes all ten `PanelHost` bounds, collapsed state and expanded height into a versioned `Workspace` element in application state. `loadState` validates slot indices and minimum geometry; incomplete or malformed layouts use the default arrangement.
- `resized` applies the default arrangement only when no complete saved layout has been restored. Subsequent resizes clamp saved/free-placed panels into the visible workspace rather than rebuilding their positions. Field mode overlays Living Field without changing panel geometry.
- `TrackDrag.h` defines a shared single/multi-track payload used by Library table selections, Living Field tiles, AutoMix queue rows and deck title strips. Decks accept track payloads and external audio-file drops; AutoMix inserts/reorders payload tracks in the selected crate and saves the resulting order.
- Drag/drop UI interactions are not fully automated by the current UI smoke test. Payload parsing and AutoMix audio handoff are covered by self-tests; actual pointer interactions remain manual acceptance.
- The v0.1.8 release was built and published by mainline [CI run #52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598), which passed Windows and Linux verification.

## Platter model (DeckEngine::render)

- *Motor mode*: speed slews toward `dir*(1+pitch)+bend` - linear spin-up (start time), exponential tail (inertia), linear brake (brake time or 20 ms).
- *Touch mode*: audio position follows accumulated hand displacement (`anchor + offset`) through a critically damped servo (default 70 Hz). The hand target is interpolated between UI events so 60-1000 Hz event rates give continuous playback speed. Holding still => speed 0 => silence (gated, no DC). Release hands current speed to the motor model.
- Jumps (cues, loops) cross-fade 1.3-4 ms from the old position to avoid clicks.
- Interpolation: 4-point Catmull-Rom, bidirectional, sample-rate-ratio aware.

## Test and CI topology

- **Windows application job**: configures and builds the JUCE desktop application with MSVC; runs the headless `--selftest` suite, real-window `--ui-smoke`, standalone policy/scanner and FFmpeg fixture checks, then staged-package launch, dependency, relocation and checksum validation.
- **Linux standalone job**: does not build or launch the JUCE desktop application. It runs decoder/policy tests as plain, ThreadSanitizer, and AddressSanitizer/UndefinedBehaviorSanitizer variants, then the FFmpeg-generated MP3 fixture suite.
- The Windows `--ui-smoke` check is a window/component-tree smoke test. It is not a mouse-driven end-to-end interaction suite and does not exercise physical audio or MIDI hardware.
- The v0.1.8 tag-triggered [release workflow #52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598) completed successfully for [release commit c03421f](https://github.com/hstarbuck/Choom-mix-deck/commit/c03421f65c97db11197e5fb74b56d301e71e38f5), publishing the Windows x64 ZIP and checksum sidecar after Windows and Linux verification. Exact crossfader-fix PR-head [run #629](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52487131292) is historical v0.1.7 evidence. Verification is commit-specific; see [engineering status](AUDIT_STATUS.md) and the [maintainer guide](MAINTAINER_GUIDE.md) for release provenance and evidence definitions.

## Cancellation, import and shutdown lifecycle

- Deck loading/analysis work is invalidated through the deck controller's asynchronous state before its owner is destroyed. Library import/analysis callbacks are invalidated before LibraryPanel teardown.
- The main component detaches workspace hosts and cancels deck/library producers before draining the shared decode/import pool. The library, deck owners and AudioFormatManager remain alive until that pool has drained. Those owners are then destroyed, followed by the waveform worker pool drain.
- FFmpeg fallback-slot acquisition and its bounded version probe observe cancellation while waiting. The process timeout and kill/wait cleanup path remain in place.
- Folder enumeration and metadata preparation run away from the message thread. Prepared records are applied to the library in message-thread batches of 48, with progress reporting and one final save after the final batch.
- These lifecycle guarantees protect component/resource teardown and UI responsiveness. They do not certify physical audio hardware behaviour or prove that every real-world MP3 is complete.
