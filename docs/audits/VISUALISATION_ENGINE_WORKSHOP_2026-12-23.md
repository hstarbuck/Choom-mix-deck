# CHOOM Visualisation Engine — full-pass discovery workshop

**Date:** 2026-12-23  
**Repository baseline:** main at 24656e954e79d507575a48666733ecf5bfe8a407  
**Working base:** audit/verified-defects-2026-12-22 at 5c92080fe1b07fa16089b8c33c732244b41affa0  
**Scope:** architecture discovery and a standalone visual experiment only. No production JUCE, audio-engine, mixer or workspace code is changed by this work.

## Executive decision

Proceed with a bounded visualisation-engine discovery programme. Do not yet approve production GPU integration, a Rust migration, or a public renderer-plugin ABI.

The first tangible deliverable is the standalone WebGPU/WGSL wall-field experiment in experiments/wall-visual-lab. It uses deterministic synthetic two-deck data. It tests visual grammar, shared spatial field, independent BPM and grid phase, playhead state, marker legibility, crossfader emphasis, camera controls and full-screen wall presentation. It is not a CHOOM build and does not claim to visualise real audio.

## Repository facts used

The inspected current application has:

- A native JUCE 8.0.9 / C++17 / CMake application.
- Two independent DeckEngine instances owned by the application.
- AudioEngine::processBlock() as the real-time processing boundary.
- Existing atomic transport/status information and a 30 Hz MainComponent UI timer.
- A TrackData waveform feature pyramid built from 32-frame base blocks and coarser levels.
- Per-block minimum/maximum amplitudes and low/mid/high filtered-band accumulations.
- Existing BPM/grid/downbeat/key estimates, cue/loop information, mixer state and peak meters.
- A MixerPanel with channel strips, EQ, master controls/meters and a distinct crossfader region.
- A PanelHost workspace abstraction and nine panel hosts in the current application.

Relevant source locations:

- src/engine/AudioEngine.h and src/engine/AudioEngine.cpp
- src/engine/DeckEngine.h
- src/engine/TrackData.h and src/engine/TrackData.cpp
- src/analysis/BpmAnalyzer.h
- src/ui/WaveformView.h
- src/ui/MixerPanel.h and src/ui/MixerPanel.cpp
- src/ui/PanelHost.h
- src/app/MainComponent.h and src/app/MainComponent.cpp
- CMakeLists.txt

The old experiment/choom-wall branch is 43 commits behind current main; it is not a safe integration base. The current verified-defects audit branch is 13 commits ahead of main and is represented by draft PR #7. This workshop branch is based on that current audit branch, not the stale wall experiment.

## Existing capability versus missing capability

| Capability | Existing evidence | Honest interpretation |
|---|---|---|
| Waveform extrema | Min/max in WavePeak | Measured waveform envelope features |
| Three frequency bands | Low/mid/high one-pole filter accumulations | Coarse precomputed band descriptors, not FFT spectrum |
| BPM and grid | Existing analysis fields | Estimated tempo/grid; confidence and accuracy limits remain relevant |
| Beat/bar positions | BPM and grid offset | Derivable timing, not semantic section detection |
| Cues and loops | Existing deck/track state | User-defined known markers |
| Live levels | Existing channel/master peak meters | Level activity, not a full spectral feed |
| Section labels | No verified section map found in inspected analysis structures | Not currently available as reliable detected sections |
| Vocal/instrumental labels | No verified implementation found | Not available |

The renderer must not re-label coarse band data as an FFT or present derived bar boundaries as detected drops, breakdowns or sections. Any future inferred structure needs a confidence score and a visually distinct treatment.

## Architectural decisions

### A. Keep the audio engine authoritative

The visualisation subsystem must not own playback, decoding, transport, mixing or effects. It consumes a stable view of engine state and track features. Renderer failure, a missed frame, a stalled GPU or a closed external display must not affect audio execution.

### B. Do not add visualisation work to the audio callback in the first pass

Start by sampling existing atomic deck/mixer state from a non-audio thread and publishing a bounded latest-state snapshot to the render thread. The existing UI timer is sufficient to test a first wall display. If later requirements need more granular live signal data, introduce a separate fixed-capacity analysis feed with an explicit audio-thread budget and tests.

The audio callback must not allocate, lock, block, wait for a GPU, perform readbacks, perform file I/O, or join workers. The renderer may drop stale snapshots; it must never back-pressure audio.

### C. Separate static track features from dynamic state

Static feature data (waveform pyramid and future feature tiles) should be uploaded only when the track generation changes or a new level/range is requested. Dynamic state (playhead, tempo, meters, crossfader, cues and loops) is a small per-frame update. Do not upload an entire multiresolution track pyramid every frame.

For large tracks, use the existing pyramid to select an appropriate level of detail and upload only the visible/needed range. Define a GPU memory budget and eviction policy before scaling beyond the prototype.

### D. Separate musical time domains

Deck A and Deck B may have different BPM, grid offsets, track positions, playback speeds, reverse state and loop state. A common spatial environment does not mean a shared musical timeline.

The first prototype uses independent source-relative time axes around each playhead. A later transition-oriented view may use common wall-clock time, but it must explicitly identify that coordinate system. Do not silently align track-relative bars as if they were simultaneous events.

### E. Keep the renderer API internal initially

A built-in renderer interface is justified. A third-party shader/plugin ABI is not. First define renderer lifecycle, capability declarations, data requirements, parameter schema, resource ownership, resize behaviour and failure handling using bundled renderers only.

## GPU backend workshop

Three candidates should remain in the comparison:

1. **JUCE OpenGL baseline:** lowest-risk native integration experiment because JUCE already exposes an OpenGL context. It does not satisfy the WGSL objective directly, but provides a useful native surface/lifecycle and performance baseline.
2. **Dawn:** leading C++-oriented WebGPU/WGSL candidate. Investigate native surface creation, backend selection, build integration, dependency footprint, packaging and device recovery.
3. **wgpu-native:** serious alternative if Rust safety/ecosystem benefits justify the Rust toolchain and C ABI boundary. Confirm supported backend matrix, exact crate/native library versions, MSRV, build reproducibility and ownership/lifecycle behaviour.

Do not choose a backend based on shader language alone. The hard problem is native surface presentation and lifecycle inside a JUCE component/window on Windows and Linux. Offscreen texture sharing between independent graphics systems is not assumed to be portable or cheap.

**Current recommendation:** retain C++17 and the existing JUCE application. Prototype JUCE OpenGL surface behaviour and one WGSL-capable backend in isolation. Dawn is the first candidate to investigate; wgpu-native remains the comparator. No Rust migration is recommended for the audio engine.

## Visual grammar and wall-display intent

The wall visual should be a useful shared musical environment, not a decorative screensaver.

- Preserve Deck A and Deck B identities.
- Use a common spatial field while retaining independent timing.
- Keep time progression legible north-to-south/depth-wise.
- Use blocks/regions for measured activity and explicit user markers.
- Distinguish beat/bar/phrase boundaries from semantic section detection.
- Keep the playhead and current performance state immediately readable.
- Let crossfader position change emphasis, never erase the quieter deck.
- Prefer restrained visual density; visual clutter must be an explicit user choice.
- The default embedded viewport must remain useful; wall/fullscreen is a larger viewport, not a separate data model.
- Camera movement changes viewpoint, not musical meaning.

The experiment offers three render interpretations of one data contract: Structure, Density and Field. They are deliberately limited variants to test the visual grammar, not a promise of three production renderers.

## Experiment scope and known limits

The wall-field lab uses browser WebGPU and WGSL, instanced cube geometry, a depth buffer, a bounded instance buffer and deterministic synthetic data. It has independent deck BPM/grid-phase/play/pause/position state, cue offsets, loop span, beat/phrase grid, activity scaling, visible horizon, crossfader emphasis, camera orbit/pan/zoom, full-screen wall view and a browser self-test mode.

It does not:

- Read CHOOM tracks or connect to an audio device.
- Perform live FFT, transient, vocal or semantic section analysis.
- Validate native JUCE child-surface embedding.
- Validate Dawn or wgpu-native in the CHOOM CMake build.
- Prove GPU device-loss recovery in a native desktop application.
- Change any production CHOOM code.

## Risks and required evidence

| Risk | Severity | Evidence needed |
|---|---|---|
| Native WebGPU surface lifecycle in JUCE | Critical | Embedded native surface prototype on Windows and Linux; resize, hide/show, detach, shutdown and device-loss tests |
| Audio callback interference | Critical | Thread audit and callback timing/alloc instrumentation; no visualisation locks or waits |
| GPU resource lifetime | High | Track replacement, renderer destruction, resize, device loss and application shutdown tests |
| Large-track feature upload | High | Memory/transfer profiling on long tracks; LOD and bounded GPU allocations |
| Incorrect timeline mapping | High | Tests for unequal BPM, offsets, reverse, pitch changes, seek, loop and track replacement |
| Visual clutter / poor wall legibility | High | User testing at ordinary panel size and target wall display, viewing distance and ambient light |
| Linux parity | High | Actual Linux JUCE app build and native display tests; standalone tests alone are insufficient |
| Third-party shader execution | Deferred | Threat model, sandboxing, resource quotas and ABI compatibility before any public extension mechanism |

## Acceptance protocol for the user

1. Open the lab and confirm WEBGPU / WGSL ACTIVE.
2. Use ?selftest and confirm all browser model checks pass.
3. Switch STRUCTURE / DENSITY / FIELD and judge whether each remains useful rather than merely attractive.
4. Set Deck A to 92 BPM and Deck B to 137 BPM. Offset Deck A phase by +0.25 beats. Observe that beat/phrase spacing and phase differ without collapsing deck identities or moving Deck B markers.
5. Pause A while B continues, then reverse the test. Reset each independently.
6. Sweep crossfader fully left and right. Confirm both decks remain represented.
7. Move cue offsets and loop span. Judge whether cues/loops are distinguishable without overwhelming activity blocks.
8. Move the browser to the intended wall/ultrawide display, hide controls and enter fullscreen. Assess readability at normal viewing distance.
9. Rotate, pan and zoom. Confirm camera movement changes perspective but does not change the data relationships.
10. Resize the browser, return from fullscreen and repeat. Note frame stability, GPU errors, heat/fan behaviour and any visual occlusion.

Record browser/version, GPU model/driver, display resolution/scaling, viewing distance, which mode communicates the mix best, what is too noisy, what information is missing, and whether the wall view is legible from across the room.

## Exit criteria for production discovery

Do not begin native integration until:

- The user has reviewed the visual grammar on the actual intended wall display.
- The preferred renderer interpretation and information hierarchy are clear.
- The data contract is reviewed against actual DeckEngine/TrackData semantics.
- A native embedded surface prototype succeeds on Windows and Linux.
- Resource lifecycle and GPU failure behaviour are demonstrated.
- Audio callback invariants are explicitly preserved and tested.
- Build/package cost and dependency licensing are reviewed.

## Validation performed during this workshop

- Node syntax checks passed for app.js and model.js.
- The deterministic model suite passed **12 tests, 0 failures**.
- The HTML asset/disclosure check passed.
- A headless Chromium attempt in the build container could not initialise EGL/Vulkan because the container has no usable display/GPU backend. This is an environment limitation, not a shader pass. WGSL compilation and actual GPU presentation therefore remain to be confirmed on the user's WebGPU-capable Windows browser.
- The native JUCE surface, CHOOM integration, real audio feed, physical wall display and real-world viewing-distance acceptance have not been tested.

## Workshop verdict

The visualisation-engine concept is architecturally credible and worth prototyping. Reuse existing track features rather than creating a parallel analysis engine. Keep the audio engine untouched initially. Treat native surface integration, independent timing semantics and wall-display legibility as the three primary gates. Retain C++17; investigate WGSL-capable backends empirically. The wall-field lab is the first user-testable artefact, not evidence that production integration is complete.