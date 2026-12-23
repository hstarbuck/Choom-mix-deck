# CHOOM Visualisation Engine workshop — results addendum

**Workshop PR:** https://github.com/hstarbuck/Choom-mix-deck/pull/8  
**Stacked on:** https://github.com/hstarbuck/Choom-mix-deck/pull/7  
**Branch:** audit/visualisation-wall-lab-2026-12-23  
**Workshop head:** ea3c6affbda8deffc410b3ca2a1d995ec4fae98b

## Scope result

The workshop and wall-field experiment are committed as nine new files relative to the verified-defects audit branch. No production JUCE, audio, transport, mixer, workspace or track-analysis source file was changed by this workshop.

The old experiment/choom-wall branch was confirmed 43 commits behind main and was not used as the base.

## Automated verification

GitHub Actions run #2 completed successfully:

https://github.com/hstarbuck/Choom-mix-deck/actions/runs/51212180025

All job steps passed:

- JavaScript syntax checks.
- Deterministic model tests.
- HTML asset and disclosure validation.
- ZIP packaging.
- Artifact upload.

The local deterministic model suite reported **12 passed, 0 failed**. The HTML asset/disclosure check passed.

## Test artifact

Artifact name: choom-wall-field-lab  
Size: 14,068 bytes  
SHA-256: b4d668add677b0b68c7a071000494a236c621ea616e46b19fa20b1dffa1edd08  
Created: 2026-12-23  
Expires: 2027-01-06

Download it from the Artifacts section of the successful workflow run linked above.

## What is not verified

The build container could not initialise headless Chromium's EGL/Vulkan display backend. Therefore the workflow's green result does not claim that the WGSL shader has been compiled by a physical GPU or that a WebGPU surface has been presented successfully.

Still required on the target Windows machine:

- Confirm WEBGPU / WGSL ACTIVE in Chrome or Edge.
- Run the in-browser checks at ?selftest.
- Inspect all three render interpretations.
- Test independent tempo, phase, play/pause and reset.
- Test crossfader emphasis and cue/loop legibility.
- Move the browser to the intended wall/ultrawide display and test fullscreen.
- Report actual GPU/driver, resolution/scaling, viewing distance, frame stability and visual feedback.

The lab uses synthetic data only. Native JUCE integration and real CHOOM audio/analysis are deliberately outside this experiment.