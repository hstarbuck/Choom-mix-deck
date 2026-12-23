# CHOOM Wall Field Lab

A standalone, GPU-rendered visual workshop for the CHOOM shared musical environment and the separate wall-display concept.

**This is a real WebGPU renderer using WGSL.** It is not a screenshot, video loop, Canvas2D imitation or CHOOM application build. It uses deterministic synthetic two-deck signal data so the visual grammar, independent timing, spatial layout and wall-display behaviour can be tested without connecting to audio hardware.

## Run it on Windows without PowerShell

1. Download the choom-wall-field-lab ZIP artifact from the Wall Field Lab GitHub Actions run, or download all three files in this folder (index.html, model.js, app.js). Keep the files together.
2. Extract the ZIP.
3. Double-click RUN-WALL-LAB.cmd. It starts a loopback-only Python web server and opens the lab in your browser. Python 3 must be installed and available as py or python.
4. Use current Chrome or Edge with hardware acceleration enabled. The status in the top-right must read WEBGPU / WGSL ACTIVE. If the adapter or shader fails, the lab reports the error rather than silently pretending to use the GPU.
5. Move the browser to the wall/ultrawide display first, then press WALL VIEW or F for fullscreen. Press H to show/hide controls, R to reset the camera, and Space to toggle both transports.
6. Drag to orbit; hold Shift while dragging to pan; use the mouse wheel to zoom.

The local server binds only to 127.0.0.1; it is not exposed to the network. Close its command window to stop it.

## What to explore

- STRUCTURE: broad deck lanes, activity blocks, bar/phrase boundaries, cue and loop landmarks.
- DENSITY: compact blocks emphasise activity distribution.
- FIELD: a more expressive, gently displaced field using the same underlying synthetic data.
- Change Deck A and B BPM and grid phase independently. Pause or reset either transport independently.
- Move the crossfader. The non-dominant deck must remain visible; this is emphasis, not source muting.
- Move cue offsets and loop span. Check whether these landmarks remain legible without taking over the scene.
- Change activity scale and visible horizon. Test on the ordinary desktop and on the intended wall/ultrawide display.

## Built-in tests

- Browser checks: append ?selftest to the URL, for example http://127.0.0.1:8765/index.html?selftest. The left panel becomes a report of the runtime model checks; the browser console also receives the report.
- Automated model tests: run node --test tests/visualisation-lab.test.cjs from the repository root. No npm install or third-party package is required.
- CI validates JavaScript syntax, model tests and package contents, then publishes a ZIP artifact.

## Important limits

- No audio is captured, decoded or analysed. Both decks are synthetic deterministic test signals.
- The BPM, activity, beat/phrase grid, cues and loops are generated test inputs. They do not claim to detect musical sections, drops, vocals or breakdowns.
- This lab is not integrated into JUCE and does not test native child-window embedding, CHOOM's audio callback, device-loss recovery in the desktop application, or real track feature upload.
- The WebGPU device and surface are browser-owned. This experiment tests WGSL rendering and wall-scale visual behaviour, not the final JUCE/Dawn/wgpu integration choice.
- The prototype targets a modern WebGPU-capable browser. It intentionally reports unsupported adapters instead of silently falling back to a different renderer.

## Interaction and privacy

The lab makes no network requests, uses no analytics, does not access audio devices and does not persist settings. All controls operate locally in the page. The only server needed is the local loopback server started by the command file.