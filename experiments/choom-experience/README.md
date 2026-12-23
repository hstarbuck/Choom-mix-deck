# CHOOM MIX DECK — Experience Prototype

This is a broader, browser-based **interface and workflow prototype** built from the current CHOOM application concepts. It is deliberately separate from the WebGPU Wall Field Lab.

## Run

Open \`index.html\` in a current desktop browser. No install, server, network connection, PowerShell, audio device or third-party dependency is required.

## Included experience surfaces

- Local-library catalogue with search, track selection, metadata inspector and load-to-deck actions.
- Independent Deck A / Deck B transport state, tempo adjustment, cue, sync, hot-cue slots, loop and reverse controls.
- Separate source-time positions and deck identities.
- Shared overview with deck activity, playheads and beat-like grid marks.
- Mixer with channel trim, three-band EQ controls, filter, channel faders, master, headphone level, limiter status and crossfader.
- Two effect units with type, mix, parameter and bypass controls.
- Analysis inspector representing waveform extrema, low/mid/high features, BPM/grid/key and cue/loop concepts.
- Performance, Library and Wall workspace views; fullscreen and chrome hide/show shortcuts.

## Important boundaries

This is a **UI/state simulation**, not a running CHOOM application.

- Demo catalogue metadata and waveform shapes are illustrative.
- No selected audio is decoded or played; file selection only demonstrates a local import entry point.
- Mixer, effects, recording, sync, transport and analysis controls update demonstration state only.
- The prototype does not connect to JUCE, the audio callback, the real library database, MIDI, audio devices or native workspace persistence.
- It does not calculate FFT, transient, vocal, semantic section, drop or breakdown detection.
- The Wall view is a lightweight 2D interface/visual-hierarchy study. The separate Wall Field Lab remains the WebGPU/WGSL rendering experiment.

The intent is to test whether the complete CHOOM feature set can live together as one coherent application experience before native implementation is considered.