# CHOOM Workspace System — design contract and implementation status

**Status:** first workspace foundation implemented and merged to main.
**Implementation milestone:** v0.1.2 source, merged by [PR #4](https://github.com/hstarbuck/Choom-mix-deck/pull/4), merge commit [398f541](https://github.com/hstarbuck/Choom-mix-deck/commit/398f5412423916308f1e62e97b8c777bc07113ae).
**Scope:** UI workspace only; no audio-engine or DSP changes.

This document began as the experimental design contract for the workspace. The initial implementation is now on main. The sections below distinguish delivered behaviour from the remaining roadmap; planned docking/persistence features must not be read as implemented.

## 1. Delivered workspace behaviour

The workspace hosts the existing content components as independent panels:

- Deck A and Deck B
- Waveform A and Waveform B
- Overview A and Overview B
- Mixer
- Effects
- Library/Wall

Implemented interactions:

- Independent panel movement initiated from the title strip. Panel content remains interactive and does not act as a drag surface.
- Independent resizing using a dedicated resize grip and minimum dimensions.
- Z-order raising and double-click collapse/restore.
- Ctrl-click title-strip selection and group movement. Panels remain independently operable when not selected as a group.
- Existing content components are hosted rather than recreated during layout changes, preserving deck/audio component state while panels move.
- MainComponent retains lifetime ownership of content; workspace hosts are presentation/interaction wrappers.

The maintainer manually tested that playback continues while panels and selected groups move, that movement starts only from the title strip, and that grouping works.

## 2. Not implemented yet

- Saved/persisted workspace layouts. Geometry and group selection are session-only.
- Edge/corner snapping and docking/split layout trees.
- Dedicated panel visibility controls.
- Keyboard commands for moving, resizing, hiding or restoring panels.
- Monitor topology and DPI-aware restoration.
- A separately placeable CHOOM-WALL panel. Wall remains a mode inside Library/Wall.

The implementation is a working free-placement foundation, not completion of the full hybrid workspace roadmap.

## 3. Architectural contract

The original design principles remain relevant to future work:

- Workspace layout is UI-only and must not be accessed from the audio callback.
- Panel identity must be stable and independent of titles, array positions and current placement.
- MainComponent owns the existing deck, waveform, mixer, effects and library content. Hosts must not outlive borrowed content.
- Moving, resizing, collapsing or restoring a panel must not recreate its content component or reset playback state.
- Layout validation must reject invalid geometry, duplicate/unknown IDs and malformed docking relationships before persistence is introduced.
- Future persistence must be versioned, validated and recover safely to a default layout when old or corrupt data is encountered.
- Dragging remains confined to panel chrome; resize remains confined to an explicit affordance.
- Pointer cancellation, focus loss and shutdown during an interaction must be handled safely.
- Layout interaction and persistence must remain on the message thread and must not cause disk writes for every pointer movement.

## 4. Verification and acceptance

The v0.1.2 candidate passed Windows and Linux CI in [run #258](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50191150766). The Windows job built and packaged the application; Linux standalone tests passed. The maintainer's manual Windows checks verified playback continuity during panel/group movement, title-strip-only dragging and grouping.

CI compile/smoke evidence is not a substitute for interactive manual testing. Future workspace slices should add deterministic model tests and UI tests for minimum sizes, invalid geometry, persistence migration, multi-monitor/DPI restoration, keyboard accessibility, cancellation and shutdown during gestures.

## 5. Suggested next implementation sequence

1. Add a pure, validated workspace model with stable panel IDs and deterministic serialization tests.
2. Add versioned persistence with safe migration/default recovery.
3. Add edge/corner snapping and an explicit dock/split tree without making panels inseparable.
4. Add keyboard-accessible layout commands and panel visibility controls.
5. Add monitor/DPI-aware restoration and off-screen recovery.
6. Add automated interaction coverage and repeat manual Windows testing with playback active.
7. Consider extracting CHOOM-WALL from LibraryPanel only when it can become a genuinely independent content component without duplicating library state.

No release/version change is implied by this roadmap.
