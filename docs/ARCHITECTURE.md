# Architecture

```
src/engine      real-time core (no UI; no heap allocation or blocking locks in the audio callback; recorder uses a non-blocking try-lock)
  AudioEngine     mixer: trim -> 3-band EQ -> DJ filter -> 2 FX inserts -> meter -> cue(PFL) tap -> fader x crossfader -> master FX -> gain -> limiter -> outputs; recorder; headphone bus
  DeckEngine      decoded-buffer playback + platter model + loops/cues/hot cues/beat grid; one per deck
  JogController   hand movement -> platter messages (shared by mouse, waveform drag and MIDI)
  Eq3, Effects, Limiter, TrackData (decode, ID3, peaks)
src/analysis    BpmAnalyzer (tempo, beat grid, downbeat), KeyAnalyzer
src/library     Library (XML: tracks, analysis cache keyed by size+mtime, cues, crates)
src/midi        MidiMapper (learn, absolute/button/relative, profiles), ActionRegistry; inert MidiSequencer scaffold
src/app         DeckController (load/analyse/persist/sync), ControlSurface (all actions), ShortcutMap, MainComponent
src/ui          LookAndFeel, JogWheel, WaveformView/OverviewView, DeckPanel, MixerPanel, FxPanel, LibraryPanel, SettingsPanel
tests           Selftest.cpp (126 checks in the latest verified Windows run, headless); Windows --ui-smoke (real-window/component-tree smoke test)
```

## Threading
- **Audio thread**: `AudioEngine::processBlock`. Reads atomics (`Param`, deck settings, hand position), drains a per-deck `CommandQueue` (multi-producer spin-locked on the producer side only; consumer is wait-free), swaps loaded tracks via an atomic pointer. Verified: zero heap allocations over 400 blocks under scratch/FX/loop/crossfader load (`operator new` hook in the self-test). The recording path uses a non-blocking try-lock before handing buffers to `ThreadedWriter`; it does not wait for the writer lock on the audio thread.
- **Message thread**: UI, library, `DeckController`, track hand-over (old tracks are kept alive until the audio thread has released them).
- **Worker threads**: decoding + analysis (`juce::ThreadPool`); recording writes (`ThreadedWriter`).
- **MIDI thread**: realtime-flagged actions run directly on atomics/commands; others are marshalled to the message thread. Jog touch ownership and per-deck MIDI jog timing state are synchronised separately from the audio callback.

## Platter model (DeckEngine::render)
- *Motor mode*: speed slews toward `dir*(1+pitch)+bend` - linear spin-up (start time), exponential tail (inertia), linear brake (brake time or 20 ms).
- *Touch mode*: audio position follows the accumulated hand displacement (`anchor + offset`) through a critically damped servo (default 70 Hz). The hand target is linearly interpolated between UI events so 60-1000 Hz event rates give continuous playback speed. Holding still => speed 0 => silence (gated, no DC). Release hands the current speed to the motor model.
- Jumps (cues, loops) cross-fade 1.3-4 ms from the old position to avoid clicks.
- Interpolation: 4-point Catmull-Rom, bidirectional, sample-rate-ratio aware.

## Test and CI topology

The automated test paths are intentionally different on Windows and Linux:

- **Windows application job**: configures and builds the JUCE desktop application with MSVC; runs the application's headless `--selftest` suite (126 checks passed in the latest verified run); launches `--ui-smoke` to construct a real window and paint the component tree; then runs the standalone policy/scanner and FFmpeg fixture checks and validates the staged package.
- **Linux standalone job**: does not build or launch the JUCE desktop application. It builds and runs `tools/decode_tests/decode_policy_tests.cpp` as plain, ThreadSanitizer, and AddressSanitizer/UndefinedBehaviorSanitizer variants, then runs the FFmpeg-generated MP3 fixture suite.
- The Windows `--ui-smoke` check is a window/component-tree smoke test. It is not the former Linux/Xvfb mouse-driven end-to-end suite and does not exercise physical audio or MIDI hardware.

Latest evidence: [Windows and Linux CI run #92](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49278523658) passed on commit [`4ed9185`](https://github.com/hstarbuck/Choom-mix-deck/commit/4ed9185dedfdc32077f89a6781ea1c9de12d2892).
