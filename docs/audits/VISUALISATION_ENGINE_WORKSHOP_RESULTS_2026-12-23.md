# CHOOM Visualisation Engine workshop — results

**Workshop PR:** https://github.com/hstarbuck/Choom-mix-deck/pull/8  
**Stacked on:** https://github.com/hstarbuck/Choom-mix-deck/pull/7  
**Branch:** audit/visualisation-wall-lab-2026-12-23  
**Final workshop head:** 66f9be25ef62a47097e4827d011147bbdf9408f9

## Scope result

The workshop and wall-field experiment are committed as ten new files relative to the verified-defects audit branch. No production JUCE, audio, transport, mixer, workspace or track-analysis source file was changed by this workshop.

The old experiment/choom-wall branch was confirmed 43 commits behind main and was not used as the base.

## Automated verification

The final pull-request workflow run #6 completed successfully:

https://github.com/hstarbuck/Choom-mix-deck/actions/runs/51212408391

All job steps passed:

- JavaScript syntax checks for app.js, model.js and both test files.
- Deterministic model suite: **12 passed, 0 failed**.
- HTML asset and synthetic-input disclosure validation.
- Flat ZIP artifact packaging and upload.

## Test artifact

Artifact name: choom-wall-field-lab  
Size: 14,158 bytes  
SHA-256: 6da38b79d3928679435e17949717b990e58856b1d04d4ab873f4f49830d0f1a1  
Artifact ID: 17612762120  
Created: 2026-12-23  
Expires: 2027-01-06

The artifact ZIP contains index.html, model.js, app.js, README.md and RUN-WALL-LAB.cmd at its root. It is a single-level ZIP; no nested extraction is required.

Download from the Artifacts section of the successful workflow run above.

## What is not verified

The build container could not initialise headless Chromium's EGL/Vulkan display backend. Therefore the workflow's green result does not claim that the WGSL shader has been compiled by a physical GPU or that a WebGPU surface has been presented successfully.

Still required on the target Windows machine:

- Confirm WEBGPU / WGSL ACTIVE in Chrome or Edge.
- Run the in-browser checks at ?selftest.
- Inspect all three render interpretations.
- Test independent tempo, grid phase, play/pause and reset.
- Test crossfader emphasis and cue/loop legibility.
- Move the browser to the intended wall/ultrawide display and test fullscreen.
- Report actual GPU/driver, resolution/scaling, viewing distance, frame stability and visual feedback.

The lab uses synthetic data only. Native JUCE integration and real CHOOM audio/analysis are deliberately outside this experiment.