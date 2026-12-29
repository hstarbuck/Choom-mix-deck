# AutoMix hands-on test

**Document status:** This guide began as a 27 December 2026 experimental test procedure. AutoMix subsequently shipped in v0.1.3 and received continuity/deck-safety changes in v0.1.6. The physical crossfader handoff regression from v0.1.6 is corrected in the published [v0.1.7 release](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.7). This guide now describes the released two-deck feature and the current handoff acceptance checks.

AutoMix uses the existing Deck A / Deck B playback engines and mixer; it does not create a third player.

## Before starting

1. Open CHOOM and make sure the tracks you want are in the Library.
2. Create a crate in the Library and put at least two tracks in it. The crate order is the starting playlist order.
3. For the clearest first test, use tracks with analysed BPM grids and no active loops. Load the first crate track to Deck A and press Play.
4. Use the published v0.1.7 build or later when checking the corrected crossfader handoff. v0.1.6 has a known crossfader-release regression.

## Run a transition

1. Open the **AUTOMIX** tile in the workspace.
2. Choose your crate. The sequence is shown in the tile. Use UP / DOWN to change the AutoMix order; this does not rewrite the Library crate.
3. Set OUT and IN independently. An 8-bar / 8-bar transition is a useful initial test.
4. Press **START AUTOMIX**. CHOOM keeps the current programme playing while it loads the next crate track onto the other deck.
5. When the incoming deck is ready, the tile reports READY. The automatic transition begins when the outgoing track reaches its OUT window. Press **NEXT** to request the transition immediately instead of waiting for that point.
6. Listen through the overlap. OUT and IN have separate phrase lengths and both fades are evaluated in the audio callback, not stepped by the UI timer.

## Control and recovery

- **HOLD** freezes the automation clock; both decks continue playing. Press RESUME to continue the fades.
- **TAKE OVER** releases automation and returns the mix to the manual mixer. In v0.1.7 the physical crossfader remains functional after release.
- **STOP** releases automation without stopping either deck. Playback continues under the normal mixer.
- AutoMix does not silently wrap at the end of the crate. The current programme continues and the tile reports END OF CRATE.
- If the next file cannot be loaded or has no usable BPM grid, AutoMix faults closed and leaves the outgoing track playing. Fix the file/grid and start again.
- Tracks retain their native BPM. AutoMix does not automatically pitch-match tracks or continuously beatmatch/time-stretch them.

## v0.1.7 physical crossfader acceptance

Run these checks through the actual audio device; automated tests cannot establish audible hardware behaviour.

1. Start AutoMix with normal A/B assignments and at least three tracks in the crate.
2. During an overlap, press TAKE OVER. Confirm the programme remains audible.
3. Move the physical crossfader from A through centre to B. Confirm the output follows the control without silence or a sudden level jump.
4. Repeat by pressing STOP during an active transition.
5. Repeat with reversed A/B assignments and the reverse switch enabled.
6. Repeat with the linear/constant-gain crossfader curve.
7. Trigger takeover by moving a channel fader; confirm that fader remains under direct control.
8. Let the crate reach END OF CRATE and confirm normal crossfader operation.
9. Restart CHOOM and confirm saved mixer assignments/settings remain usable.

## What to report

Record the CHOOM version, crate size, assignment direction, crossfader curve, whether TAKE OVER or STOP was used, and whether the programme remained audible while moving the physical crossfader. Report any level jump, dead crossfader, unexpected THRU assignment or silent deck.

AutoMix follows analysed beat grids and selected bar counts. It does not claim to understand musical sections, intro/outro suitability, energy progression or harmonic compatibility automatically.
