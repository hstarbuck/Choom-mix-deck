# CHOOM full-album acceptance run — 2026-12-27

**Target branch:** `audit/verified-defects-2026-12-22`  
**Baseline:** `main` at `24656e954e79d507575a48666733ecf5bfe8a407`  
**Purpose:** exercise the native application with a real album and real audio hardware. This is not a browser prototype, generated fixture, or simulated playback test.

## What this run is intended to prove

1. Library track identity remains correct when the visible order changes.
2. FILEPATH is useful in the actual catalogue: visible, searchable and sortable.
3. Right-click actions work in both Wall and List, and operate on the track that was clicked.
4. Crate actions retain the intended track and crate identity.
5. A custom tile arrangement survives main-window resizing.
6. Collapsed panels remain collapsed through window resizing and restore to a useful height.
7. Playback continues while panels are moved, resized, grouped and collapsed.
8. A complete real album can be imported and worked with without losing source files or confusing track identity.

This run does **not** claim AutoMix exists yet. It is the real-library and workspace acceptance gate that should be cleared before the next major playback-coordinator change.

## 1. Build and automated checks — Windows Command Prompt

Use a copy of the repository and keep the current main branch untouched.

```cmd
git fetch origin
git switch audit/verified-defects-2026-12-22
git pull --ff-only
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

Run the complete self-test:

```cmd
"build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --selftest
```

Run the focused Library regression:

```cmd
"build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --selftest librarypanel
```

Run the collapsed-panel resize regression:

```cmd
"build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --selftest panelresize
```

Run the native window construction/paint smoke check:

```cmd
"build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --ui-smoke
```

The self-tests use small deterministic fixtures only for repeatability. They do not replace the real-album pass below.

## 2. Real album setup

Choose one complete album that is already in your collection, preferably 10–16 tracks with a mix of longer and shorter tracks. Use a copied album folder for this run so the destructive Remove from library action cannot affect your only copy.

Keep the original filenames and folder structure. Do not rename tracks to make the test easier. Note the number of audio files in the copied album folder before importing.

1. Start CHOOM and open the existing Library / Wall panel.
2. Import the copied album folder using `+ FOLDER`.
3. Wait until scanning and batched import finish.
4. Confirm the number of imported tracks matches the number of supported audio files in the folder.
5. Switch between Wall and List. Confirm both representations address the same collection and selection.
6. In List, expose the FILEPATH column and inspect several entries. Confirm they point to the actual copied album files, not generated or temporary paths.
7. Sort by FILEPATH in both directions. Search for a filename fragment and confirm the correct track remains visible.

**Pass condition:** every imported album track is represented once, FILEPATH identifies its real source file, and changing sort/search does not change which file a track action targets.

## 3. Right-click behaviour — Wall and List

Perform the following on at least three different tracks, including one near the beginning and one near the end of the album.

### In Wall

1. Right-click a track card.
2. Load that track to Deck A.
3. Right-click a different card and load it to Deck B.
4. Add a third track to a new crate.
5. Add another track to that same crate.
6. Open the crate and remove one selected track from that crate.
7. Right-click a track and choose Analyse BPM / key. Wait for the result to finish, then confirm the Library updates.
8. On the copied album only, remove one test track from the Library and confirm its source file still exists on disk.

### In List

Repeat the same operations from table rows. In particular, confirm the context menu opens on the row under the pointer, not the previously selected row.

### Crate identity

1. Create two crates with different names.
2. Add distinct album tracks to each.
3. Open a crate's context menu and delete that crate.
4. Confirm the other crate and its membership remain intact.

**Pass condition:** right-click opens the expected menu in both representations; every action affects the clicked track and intended crate; no wrong-track load, wrong-crate mutation, crash or lost source file occurs.

If right-click fails to open a menu at all, record whether it happened in Wall, List or both, and whether the row/card was selected immediately before the click. That distinguishes event delivery from action-dispatch defects.

## 4. Workspace resize and collapse

Arrange the panels into a deliberately non-default layout. Do not leave them in the initial grid.

1. Move Deck A, Mixer and Library / Wall to different positions.
2. Resize at least two panels using their resize grips.
3. Ctrl-click title strips to select a group, then move the group. Confirm unselected panels stay put.
4. Collapse Deck B and Effects.
5. Resize the main CHOOM window from each available corner, including a substantial shrink and a subsequent enlargement.
6. Confirm both collapsed panels remain header-height and do not become large empty/grey rectangles.
7. Restore each collapsed panel. Confirm it returns to a usable height rather than a zero-height or stale layout.
8. Confirm the custom positions remain recognisable after each window resize.

**Pass condition:** window resizing transforms the current workspace arrangement rather than rebuilding the original nine-panel grid; collapsed state and restore height remain coherent.

## 5. Playback while rearranging the workspace

Use two real tracks from the imported album.

1. Load one track to Deck A and another to Deck B.
2. Start playback on both.
3. Move and resize the Deck, Waveform, Overview, Mixer, Effects and Library / Wall panels while audio is running.
4. Collapse and restore one non-playing panel, then one panel containing a playing deck.
5. Move a selected group while both decks continue.
6. Use the crossfader and at least one EQ control during the rearrangement.

**Pass condition:** neither deck reloads, stops, seeks, changes tempo unexpectedly or loses its loaded track because a panel moved, resized, collapsed or the main window changed size. Note any audible interruption separately from visual repaint delay.

## 6. What to report

Record the actual result, not an impression that everything is fine:

- Windows version and display resolution/scaling.
- Audio device and sample rate.
- Album track count before import and after import.
- Whether FILEPATH was readable at the normal panel width.
- Wall right-click result.
- List right-click result.
- Whether each crate operation targeted the expected item.
- Whether any panel reopened as a grey/empty rectangle.
- Whether custom positions survived each window resize.
- Whether either deck audibly interrupted during workspace operations.
- Any exact action sequence that failed.

A short screen recording of a failure is more useful than a screenshot taken after the state has changed.

## 7. Boundaries and honest status

- The new automated Library test checks path-based load dispatch after a title reorder and FILEPATH sort. It does not synthesize a native mouse right-click or prove Windows event delivery; the real Wall/List checks above are required.
- The new panel test checks collapse, workspace-resize handling and restoration at the PanelHost level. The real main-window resize pass above is still required.
- The standalone WebGPU/WGSL Wall Field Lab remains a synthetic-data experiment. It is not connected to the JUCE Library, TrackData or live audio. Do not use its synthetic geometry as evidence that the production shared visual environment is implemented.
- The workspace geometry remains session-only in this branch; saving/restoring custom layouts across application restarts is not claimed here.
- AutoMix is not part of this build. The album run establishes trustworthy source identity, real collection handling and workspace stability before a real two-deck AutoMix coordinator is introduced.
