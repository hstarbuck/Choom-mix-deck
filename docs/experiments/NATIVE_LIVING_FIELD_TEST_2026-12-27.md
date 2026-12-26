# CHOOM Native Living Field — Experimental Test

Branch: `experiment/native-living-field-2026-12-27`

This experiment is deliberately inside the native JUCE application. It reads the same immutable track peak pyramid, deck playback position, beat phase, cue positions and crossfader value that CHOOM already owns. It does not generate pretend tracks or play audio itself.

## What is being tested

- Whether the actual track can become the dominant visual object rather than another waveform widget.
- Whether low, mid and high band descriptors give each track a recognisable visual signature.
- Whether playback position and beat phase make the field feel alive without inventing musical events.
- Whether cues remain visible as part of the track's identity.
- Whether two simultaneous tracks remain individually legible while the crossfader relationship is visible.

## Hands-on acceptance session

1. Open CHOOM and load a real track into Deck A.
2. Load a contrasting track into Deck B. Choose tracks with noticeably different energy or spectral character if possible.
3. Start Deck A. Use the new FIELD control in the top bar to enter the full-window view.
4. Confirm that the displayed track name, artist, waveform shape and spectral marks belong to the track actually loaded in Deck A.
5. Let it play through a quiet passage and a dense passage. The track's actual shape should remain stable while the live position and beat aperture move.
6. Set several hot cues on Deck A, return to the field, and confirm their positions are visible.
7. Start Deck B. Move the real crossfader from A through the centre to B. Confirm the relationship marker follows the control and both track identities remain visible.
8. Stop and restart either deck. Confirm the live position responds without the view freezing or jumping to an unrelated position.
9. Use RETURN or Escape to leave the field. Confirm the normal CHOOM workspace and its panels return unchanged.

## Fail conditions

- The displayed title or waveform belongs to the wrong deck.
- The field freezes during normal playback or becomes unresponsive during track changes.
- Cues are plotted at incorrect positions.
- Entering or leaving the view changes playback, crossfader, cue, or deck state.
- Any visual work is moved onto the audio callback or introduces locks, allocation, decoding, or file I/O there.
- The two tracks become visually indistinguishable.

## Known limits

The current engine exposes waveform peaks with coarse low/mid/high descriptors, BPM/grid timing, playback position and cues. It does not expose reliable semantic section labels. This experiment therefore does not claim to identify breakdowns, drops, or builds. Those need a separate analysis system and must be validated against real tracks.

This branch is a visual experiment, not a production-ready merge. A native build and Windows runtime test are required before acceptance.
