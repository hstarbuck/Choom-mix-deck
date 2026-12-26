# CHOOM shared field contract — 2026-12-27

**Status:** production design constraint; renderer implementation remains experimental.  
**Production baseline:** JUCE 8 / C++17, two authoritative DeckEngine instances, existing Library / Wall and nine PanelHost workspace.

## Core statement

CHOOM is not nine independent panels placed over a decorative background. The panels are instruments and views participating in one shared musical environment.

The connective space is not wallpaper. Every visible element in that space must support at least one of:

- orientation and spatial organisation;
- musical understanding grounded in real source or deck data;
- a meaningful interaction or transfer of ownership;
- a visible relationship between two CHOOM objects;
- recovery and navigation when panels are moved, hidden or collapsed.

If an element does none of these, it does not belong in the production field.

## CHOOM invariants

1. **The two decks remain performers, not cards.** Deck A and Deck B retain persistent identities, independent transport, source-relative time, tempo/grid, cues and loops.
2. **Wall and Library remain one collection environment.** They are representations of the same musical objects, not disconnected destinations or separate databases.
3. **The existing engine remains authoritative.** The visual field consumes state; it does not own decoding, playback, transport, mixing or effects.
4. **Direct manipulation remains central.** A track can be selected, loaded or transferred through explicit interactions. A visual relationship must never silently change deck ownership.
5. **Real data before visual claims.** No synthetic waveform, invented energy contour, guessed section label or fabricated similarity score may appear in production as if it were measured.
6. **Metadata supports the music.** File information remains available, including FILEPATH, but metadata density must not overwhelm the Wall's visual identity.
7. **Quiet is allowed.** The environment need not animate constantly. A still state should remain legible and purposeful.

## The connective field has functional layers

### 1. Spatial continuity

Panels occupy one coherent workspace. Their position, depth and grouping should communicate relationships. Moving a tile changes its spatial relationship, not the underlying deck or track state.

The current workspace repair preserves the user's tile arrangement through main-window resizing and keeps collapsed panels collapsed. It does not yet implement docking, spatial links or a renderer-backed shared field.

### 2. Musical continuity

The field can connect a track's static structure to a deck's live performance state:

- source waveform envelope and precomputed low/mid/high band descriptors;
- estimated BPM and grid offset;
- derived beat, bar and phrase positions;
- user-defined cues and loops;
- deck playhead, speed, reverse, loop, playing and ended state;
- channel/master level and crossfader emphasis.

The existing `TrackData` peak pyramid is the source of truth for waveform detail. Its low/mid/high values are coarse band descriptors, not an FFT spectrum. BPM/grid-derived phrase boundaries are timing geometry, not detected breakdowns, drops or semantic sections.

### 3. Interaction continuity

The field should make meaningful actions visible:

- track dragged from Library / Wall to a deck or AutoMix queue;
- track sequence reordered;
- group selected and moved;
- tile hidden/collapsed and restored;
- a transition candidate linked to its source and destination;
- a deck or track relationship highlighted without obscuring the other deck.

The existing List-to-Deck drag payload already carries a source path. AutoMix should consume the same stable musical-object identity rather than inventing a second track identity system. Wall drag initiation still needs a deliberate implementation and acceptance test.

### 4. State continuity

A visual change must be traceable to its source:
- static track features change when the loaded track generation changes;
- playhead and transport state change with the deck;
- mixer emphasis changes with mixer controls;
- cues and loops change only through their actual state;
- camera or layout movement changes presentation, never musical timing.

The default embedded viewport must remain useful. Fullscreen or an ultrawide wall is a larger viewport on the same data model, not a different mode with invented state.

## Data and threading contract

### Static track features

Read the existing waveform pyramid and analysis metadata. Upload or prepare static feature data when a track generation changes or a different range/level is requested. Do not resend an entire long-track pyramid every frame.

### Dynamic performance state

Sample the existing atomic deck and mixer state from the non-audio UI/render side. The application already has a 30 Hz UI timer suitable for a first bounded snapshot. Each deck has its own source-relative time domain; different BPM and grid offsets must not be falsely aligned as if they share one timeline.

### Audio-thread boundary

The audio callback must not allocate, lock, block, perform I/O, wait for a GPU, read back GPU data or join workers. A renderer may drop an outdated visual snapshot. It must never back-pressure playback.

### Renderer boundary

The WebGPU/WGSL experiment is a discovery path, not a production dependency. Before native integration, prove native surface lifecycle on Windows and Linux, resizing, hide/show, detach, shutdown, device loss, resource lifetime and graceful fallback. Keep the first renderer interface internal; do not introduce a public shader/plugin ABI yet.

## What to preserve from the experiments

The experiment branches are useful because they test distinct interaction grammars:

- **Field:** spatial exploration of the collection.
- **Flow:** time and passage as the organising axis.
- **Relations:** comparison and meaningful links between musical objects.
- **WebGPU/WGSL wall field:** volumetric blocks, independent deck phase, playhead, cue/loop geometry, crossfader emphasis and camera movement.

Do not merge their synthetic values into production. Promote a visual grammar only after it is driven by actual CHOOM features and survives real-library tasks. Do not average Field, Flow and Relations into one cluttered view; retain the best lens for each task inside one coherent environment.

## AutoMix as a participant in the environment

AutoMix is a dedicated workspace panel, not a buried menu and not a second playback engine.

Its sequence owns order and transition decisions; the existing two decks remain authoritative for playback. It must support:

- Original album order;
- user's drag-and-drop order;
- harmonic flow;
- energy progression;
- intelligent AutoMix;
- manual reorder, remove and transition override;
- explicit next/playing/queued/completed state;
- analysis gaps and uncertain transitions;
- manual takeover without unloading tracks or destroying playback state.

The first implementation gate is a deterministic, testable sequence planner and transition planner using real library metadata. The next gate is a two-deck coordinator that schedules existing deck operations without moving work into the audio callback. Beat-aware crossfades must be tested against actual tracks with unequal BPM, offsets and different phrase structures.

## Promotion gates

A production shared field or AutoMix change is not ready merely because a browser prototype looks convincing.

Before promotion:
1. Use a real album and real Library records, not placeholder data.
2. Preserve source identity through search, sort, drag/drop, queue reorder and deck load.
3. Verify that every displayed feature is supported by an existing measured or user-defined value.
4. Test unequal deck BPM, grid offsets, seek, reverse, loop, track replacement and independent play/pause.
5. Demonstrate that the field explains its visual relationships without requiring a legend-heavy dashboard.
6. Verify that no renderer failure affects audio.
7. Run the native Windows interaction pass and the supported CI tests.
8. Test at normal panel size and on the intended ultrawide display before deciding whether the spatial field is useful at distance.

## Current honest state

- Production remains the native JUCE application.
- The existing Wall is still the Library's collection visualiser; it is not yet the new shared 3D field.
- The browser WebGPU/WGSL lab uses deterministic synthetic state and is not connected to real files, TrackData or audio.
- The current audit work adds filepath visibility, stable path-based Library actions and workspace resize/collapse preservation.
- The full-album acceptance protocol is in `CHOOM_FULL_ALBUM_ACCEPTANCE_2026-12-27.md`.
- AutoMix and the production shared field are not implemented by this change set.
