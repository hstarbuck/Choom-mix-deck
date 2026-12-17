# CHOOM Workspace System — Engineering Contract

Status: experimental design and implementation contract
Target branch: experiment/workspace-system
Base: experiment/choom-wall
Scope: independently configurable workspace panels; no audio-engine changes.

## 1. Product contract

Every major working surface is an independent panel. The initial panel inventory is:

- Deck A and Deck B (independent)
- Deck A waveform and overview (independent)
- Deck B waveform and overview (independent)
- Mixer
- Effects
- CHOOM-WALL / Library

No panel is permanently parented to another panel for layout purposes. A DJ may place a waveform beside, above, below, or far away from its deck. The default layout may place related surfaces near one another, but that is a starting arrangement, not a constraint.

The workspace is hybrid:
- Free placement for independent panels.
- Edge and corner snapping, with visible drop previews.
- Docking/splitting for people who want orderly regions.
- Independent resize, collapse, restore, show/hide, and z-order.
- Saved layouts, with named presets as a later extension.

A panel's identity and content lifetime must not depend on its current position, parent, or visibility.

## 2. Existing-state findings

MainComponent::resized() currently hard-codes the complete arrangement: waveform/overview rows, deck panels around a centred mixer, then library and effects. The panel instances are already independently constructed and owned by MainComponent, which is a useful starting point.

The current panel set is:
- DeckPanel x2
- WaveformView x2
- OverviewView x2
- MixerPanel
- FxPanel
- LibraryPanel

The Wall is implemented inside LibraryPanel; it remains the library panel's content mode, not a separate independent panel. The first workspace implementation must preserve its existing Wall/List toggle and library behaviour. Extracting Wall as a separately dockable surface is a deliberate follow-up, not something to fake by duplicating the library component.

The current state.xml already persists application/audio/deck settings atomically. Workspace state belongs in this persistence path, but must be independently versioned and validated.

## 3. Architectural boundaries

### 3.1 Workspace model is UI-only

Create a UI workspace subsystem with:
- Stable PanelId values (string identifiers, never array positions).
- A PanelDescriptor registry: title, minimum size, default rectangle, capability flags.
- A PanelPlacement value: visibility, collapsed state, floating rectangle, z-order, and docking membership.
- A WorkspaceLayout value object that can be validated, normalized, serialized, and restored without owning JUCE components.
- A panel host/chrome component that owns interaction (drag, resize, collapse, restore, focus) while the existing panel content remains the same object.

The model must not depend on AudioEngine, DeckController, file I/O, or worker pools. It must never be accessed from the audio callback.

### 3.2 Independent content ownership

MainComponent remains the lifetime owner of the existing content components and audio/deck controllers. Workspace hosts borrow the content components and provide their visual parent/viewport. Teardown order must ensure hosts detach/die before borrowed content is destroyed, or the host must use JUCE-safe component pointers. No raw pointer may outlive its content component.

Do not recreate deck, waveform, mixer, effects, or library content when a panel is moved, resized, collapsed, docked, or restored. This preserves playback state, waveform work, selection, and control connections.

### 3.3 Hybrid geometry and docking

Use two complementary placement forms:
- Floating panels: pixel geometry in the workspace coordinate space.
- Docked panels: membership in an explicit split/dock tree with ratios and edge relationships.

Snapping is a placement affordance, not a hidden permanent group. A panel can be undocked and moved independently at any time. Docking must not imply that two panels become a single indivisible unit.

The layout engine must:
- Enforce each panel's minimum size.
- Keep a usable title/drag target and resize affordance visible.
- Clamp restored panels into the current workspace after window-size or monitor changes.
- Handle negative monitor coordinates and DPI-scaled displays.
- Avoid zero/negative rectangles, invalid ratios, duplicate panel IDs, cycles, and references to unknown panels.
- Keep the active panel above peers without changing content ownership.

Collapsed panels retain their last expanded geometry and restore to it. Hidden and collapsed are distinct states.

## 4. Persistence and compatibility

Add a versioned Workspace section to the existing state document.

Requirements:
- Stable IDs, not titles or translated labels.
- Strict bounds and enum validation on load.
- Unknown panel IDs ignored safely; missing known IDs receive defaults.
- Invalid/corrupt workspace data falls back to the known-good default layout without blocking audio or application startup.
- Writes use the existing atomic XML write path.
- Layout changes mark application state dirty; persistence remains on the message thread and follows the existing save retry behaviour.
- Existing state files without a Workspace section migrate to the default layout.
- Window geometry changes must not silently overwrite a user's normalized layout with off-screen coordinates.

Do not persist transient drag previews, hover state, active resize gestures, or unsaved intermediate pointer positions.

## 5. Interaction contract

- A dedicated panel title strip is the drag target; panel content remains interactive.
- Dragging shows a live outline/ghost and docking/snap preview. Commit placement on release; cancel restores the original placement.
- Resize uses an explicit grip/edge affordance and respects minimum sizes.
- Collapse/restore is available from panel chrome and via a panel menu.
- Bring-to-front occurs on intentional panel interaction.
- Keyboard focus and shortcuts continue to reach existing controls.
- Provide keyboard-accessible move/resize/collapse/restore commands; mouse must not be the only route.
- Pointer capture loss, Escape, deactivation, and component destruction during a gesture must cancel safely.
- High-frequency pointer movement updates layout on the message thread only and must not trigger disk writes per event.

## 6. Default layout

The default layout should preserve the current information hierarchy and fit the existing 1500 x 940 initial window, but is only a starting arrangement. Related panels may start adjacent:
- Deck A and Deck B controls in the central working region.
- Their waveform and overview surfaces in independent regions immediately above/below.
- Mixer and effects close to the decks.
- Library/Wall with enough width and height to make artwork cards useful.

The default must remain usable at the existing minimum window size (1100 x 720). If a layout cannot fit, panels may overlap only where the user explicitly chose floating overlap; otherwise the dock tree must reflow or permit scrolling.

## 7. Verification gates

### Model tests (deterministic, no GUI)
- Default layout contains every registered panel exactly once.
- Unknown and duplicate IDs are rejected or safely ignored according to load policy.
- Minimum-size clamping.
- Workspace-bound clamping after window resize.
- Off-screen recovery after monitor topology changes.
- Dock tree ratio validation, cycle detection, and missing-node recovery.
- Collapse/restore geometry preservation.
- XML round-trip and malformed/old-version fallback.
- Stable deterministic serialization.

### JUCE/UI tests
- Construct and paint every panel host at minimum and default window sizes.
- Drag each panel independently; verify only the intended panel moves.
- Resize each panel independently; verify minimum sizes.
- Snap to each edge/corner and dock/undock.
- Collapse/restore without reconstructing panel content.
- Confirm deck playback, scratching, waveform updates, library imports, Wall focus/feedback, effects and mixer controls remain functional after repeated reparent/layout operations.
- Verify focus, keyboard shortcuts, drag-and-drop track loading, and file drops still work.
- Exercise rapid drag, Escape cancellation, focus loss, resize during restore, and shutdown during/after interaction.
- Test multiple DPI scales and monitors, including negative-origin displays.

### Release discipline
This is an experimental UI architecture change. No version bump, release, or merge to main is implied. A green compile/smoke test is necessary but not sufficient; manual Windows interaction testing is required before considering the workspace usable.

## 8. Implementation sequence

1. Add pure workspace model, validation, serialization and deterministic tests.
2. Add panel host/chrome with independent drag, resize, collapse/restore and focus handling.
3. Reparent the existing panel instances into hosts without changing their ownership or content logic.
4. Replace hard-coded MainComponent::resized() placement with workspace layout application.
5. Add hybrid docking tree, snapping previews, undock/re-dock and persistence migration.
6. Add interaction automation and Windows test instructions; validate with real mouse/keyboard use.
7. Only after this foundation is stable, consider extracting CHOOM-WALL from LibraryPanel into its own independently placeable content panel.

## 9. Explicit non-goals for the first workspace slice

- No changes to audio DSP, transport, deck controller, decoding, recording, or MIDI semantics.
- No automatic rearrangement based on genre, BPM, or usage context.
- No requirement that panels move as groups. The default is independent movement.
- No claim that the Wall is already a standalone panel.
- No release/version changes.
