# CHOOM Workspace System — design contract and implementation status

**Status:** movable workspace, versioned geometry persistence and cross-surface track drag-and-drop implemented on main.
**Foundation milestone:** v0.1.2 source, merged by [PR #4](https://github.com/hstarbuck/Choom-mix-deck/pull/4), merge commit [398f541](https://github.com/hstarbuck/Choom-mix-deck/commit/398f5412423916308f1e62e97b8c777bc07113ae).
**Persistence and drag/drop milestone:** published in [v0.1.8](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.8). Feature implementation merged in [95e6b34](https://github.com/hstarbuck/Choom-mix-deck/commit/95e6b3453873130057b8d3f4d8c38c74f565face); the v0.1.8 tag resolves to [c03421f](https://github.com/hstarbuck/Choom-mix-deck/commit/c03421f65c97db11197e5fb74b56d301e71e38f5).
**Scope:** UI workspace and track interaction; no deck/audio component recreation or DSP changes.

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
- All ten panel bounds, collapsed state and expanded height are written to versioned application state and restored at startup. Switching between the main workspace and Living Field no longer reapplies the default panel layout.
- Restored geometry is clamped into the visible workspace when the application window is smaller than the saved layout.
- Library table selections and Living Field tiles can be dragged to AutoMix or a deck. AutoMix queue rows and loaded deck title strips can also act as track drag sources; queue drops insert/reorder tracks and persist the selected crate order.

The maintainer manually tested that playback continues while panels and selected groups move, that movement starts only from the title strip, and that grouping works.

## 2. Not implemented yet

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
- Versioned persistence validates panel slots and minimum geometry; malformed or incomplete workspace state falls back to the safe default layout.
- Future docking/split persistence must validate duplicate/unknown IDs and malformed parent/child relationships before those structures are written.
- Dragging remains confined to panel chrome; resize remains confined to an explicit affordance.
- Pointer cancellation, focus loss and shutdown during an interaction must be handled safely.
- Layout interaction and persistence must remain on the message thread and must not cause disk writes for every pointer movement.

## 4. Verification and acceptance

The v0.1.2 candidate passed Windows and Linux CI in [run #258](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/50191150766). The maintainer's manual Windows checks verified playback continuity during panel/group movement, title-strip-only dragging and grouping. The v0.1.8 release adds versioned layout serialization and automated payload/audio-handoff regressions; release CI compiles and smoke-tests the UI but does not simulate the full mouse-driven drag/drop workflow. Manual interaction acceptance remains outstanding.

CI compile/smoke evidence is not a substitute for interactive manual testing. Future workspace slices should add deterministic model tests and UI tests for minimum sizes, invalid geometry, persistence migration, multi-monitor/DPI restoration, keyboard accessibility, cancellation and shutdown during gestures.

## 5. Suggested next implementation sequence

1. Add edge/corner snapping and an explicit dock/split tree without making panels inseparable.
2. Add keyboard-accessible layout commands and panel visibility controls.
3. Add monitor/DPI-aware restoration and off-screen recovery.
4. Add automated mouse-driven drag/drop and persistence migration tests; repeat manual Windows testing with playback active.
5. Consider extracting CHOOM-WALL from LibraryPanel only when it can become a genuinely independent content component without duplicating library state.

No release/version change is implied by this roadmap.
