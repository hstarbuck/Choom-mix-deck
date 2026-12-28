# AutoMix hands-on test

This is a native two-deck test build. AutoMix uses the existing Deck A / Deck B playback engines and mixer; it does not create a third player.

## Before starting

1. Open CHOOM and make sure the tracks you want are in the Library.
2. Create a crate in the Library and put at least two tracks in it. The crate order is the starting playlist order.
3. If you created the crate after opening CHOOM, restart CHOOM so the AutoMix crate selector refreshes.
4. For the clearest first test, use two tracks with analysed BPM grids and no active loops. Load the first crate track to Deck A and press Play.

## Run a transition

1. Find the **AUTOMIX** tile beside the Library at the bottom of the workspace.
2. Choose your crate. The sequence is shown in the tile. Use UP / DOWN to change the AutoMix order; this does not rewrite the Library crate.
3. Set OUT and IN independently. Start with 8 bars / 8 bars so the first handoff arrives sooner.
4. Press **START AUTOMIX**. CHOOM keeps the current programme playing while it loads the next crate track onto the other deck.
5. When the incoming deck is ready, the tile reports READY. The automatic transition begins when the outgoing track reaches its OUT window. Press **NEXT** to request the transition immediately instead of waiting for that point.
6. Listen through the overlap. OUT and IN have separate phrase lengths and both fades are evaluated in the audio callback, not stepped by the UI timer.

## Control and recovery

- **HOLD** freezes the automation clock; both decks continue playing. Press RESUME to continue the fades.
- **TAKE OVER** releases automation and maps the current fade balance onto the normal crossfader. Moving a mixer/deck/effect parameter or touching either platter also triggers takeover.
- **STOP** releases automation without stopping either deck. Playback continues under the normal mixer.
- AutoMix does not silently wrap at the end of the crate. The current programme continues and the tile reports END OF CRATE.
- If the next file cannot be loaded or has no usable BPM grid, AutoMix faults closed and leaves the outgoing track playing. Fix the file/grid and start again.

## What to report

Please note whether the incoming track starts on the beat, whether the OUT and IN lengths feel independent, whether the fade sounds smooth, and whether HOLD / TAKE OVER / STOP behave as expected. Also report the crate order and the two BPMs used.

This is an experimental test build. It is not yet a claim that every track's musical phrasing, intro/outro suitability, or harmonic compatibility is automatically understood. AutoMix currently follows the analysed beat grid and the selected bar counts; it does not perform semantic phrase or energy analysis.
