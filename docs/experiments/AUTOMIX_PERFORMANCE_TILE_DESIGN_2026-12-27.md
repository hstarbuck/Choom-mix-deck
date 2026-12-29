# AutoMix Performance Tile — design and engineering contract

> **Document status:** This is the original 27 December 2026 product/engineering design contract. AutoMix subsequently shipped in v0.1.3 and received further implementation work in v0.1.6 and v0.1.7. Treat this file as design rationale, not as a claim that every proposed control or behaviour below is implemented. Current released behaviour is documented in [the AutoMix hands-on guide](AUTOMIX_HANDS_ON_TEST_2026-12-27.md), [the changelog](../../CHANGELOG.md) and [known limitations](../KNOWN_LIMITATIONS.md).


Date: 2026-12-27  
Base: `experiment/native-living-field-2026-12-27`

## Product intent

AutoMix is a two-deck DJ operator, not a playlist player and not a third playback engine.

It takes temporary, explicit ownership of Deck A and Deck B transport and transition controls so a playlist can be performed as a continuous set. The existing two DeckEngine instances remain the only playback authority. The mixer remains the only audio summing/crossfade authority.

The tile must make the next transition legible before it happens and make the current transition feel performed: the outgoing track is deliberately taken out, the incoming track is deliberately brought in, and the two tracks coexist for a musically meaningful interval.

## Tile concept

One resizable workspace tile, visually divided into three connected zones:

1. **Set / sequence** — chosen playlist or crate, ordered tracks, drag reorder, current / next / later states, missing or unanalyzed track warnings.
2. **Transition instrument** — two opposing track lanes, outgoing and incoming phrase markers, overlap region, separate OUT and IN envelopes, beat/bar ruler, current transition progress, and a compact shared crossfader position.
3. **Performance controls** — ARM / START, HOLD, TAKE OVER, NEXT, STOP; transition recipe; independent OUT and IN definitions; sync and safety status.

The tile must be useful at narrow and wide sizes. It should not become a generic table of metadata. Track identity stays visible in the sequence and in both transition lanes.

## Playlist source

- Use an existing Library crate as the first playlist source. A crate's stored path order is the set order.
- Do not silently substitute the whole library, Recent, or a different crate.
- Missing files are shown and skipped only after explicit user confirmation; default behaviour is fail closed.
- Reordering inside AutoMix changes the active set order, not the underlying crate unless the user explicitly chooses to save the order back.
- Duplicate paths are valid playlist entries only if the user explicitly adds them.

## Transport ownership and safety

AutoMix has explicit states:

- **Off** — no ownership; manual deck operation is unchanged.
- **Armed** — playlist and transition recipe validated; no transport changes yet.
- **Priming** — next track is loading into the inactive deck; outgoing deck continues uninterrupted.
- **Ready** — incoming track loaded, load settled, timing and grid checked.
- **Mixing** — both decks are active under the current transition plan.
- **Handoff** — outgoing deck is faded out and incoming deck is now the programme deck.
- **Held** — automation is frozen at its current values; playback continues.
- **Manual takeover** — AutoMix relinquishes all automated writes immediately and does not fight the user.
- **Stopped / Fault** — safe terminal states with clear reason and a deliberate restart path.

Rules:
- Never replace the currently audible track before the next track is decoded, activated and ready.
- Never start a transition when the incoming deck is not loaded, settled, and capable of playback.
- If the next file fails to load, keep the current track playing. Report the fault; do not fade the current track into silence.
- Manual pause, seek, platter touch, crossfader movement, channel-fader movement, or deck load while AutoMix owns the decks must trigger a visible takeover/hold policy. Default is **manual takeover**; do not overwrite a deliberate human action on the next timer tick.
- Provide a physical-feeling HOLD and TAKE OVER control. TAKE OVER must be immediate and must leave current audio levels and positions untouched.
- STOP means a controlled stop of AutoMix automation, not an abrupt global audio stop.
- On app shutdown, AutoMix must not persist an active ownership state that unexpectedly resumes on next launch.

## Transition recipe: OUT and IN are independent

Do not reduce this to one generic crossfade-duration slider.

Expose two independently defined phrase windows:

- **OUT (outgoing fade)** — where the outgoing track begins its exit, expressed in bars before its end or at a saved OUT marker. The envelope reaches silence at the selected exit point.
- **IN (incoming fade)** — where the incoming track begins its entrance, expressed in bars from its start or at a saved IN marker. The envelope reaches programme level at the selected arrival point.

The distance between these definitions determines the overlap. The UI must show the overlap explicitly and reject impossible or unsafe timing rather than silently clamping it.

Initial presets:
- **Blend** — OUT 16 bars from end; IN from start over 16 bars.
- **Long glide** — OUT 32 bars; IN from start over 32 bars.
- **Quick exchange** — OUT 8 bars; IN from start over 8 bars.
- **Cut / drop** — short IN with a deliberate OUT handoff, still beat/phrase aligned.

These are starting recipes, not hard-coded behaviour. Users can edit OUT and IN independently, choose bar counts, and save a named recipe. Timing uses the track's own BPM/grid and phrase length; if grid confidence is insufficient, show that status and require confirmation or manual markers.

For each transition:
- Start incoming deck at the defined IN point.
- Align tempo to the outgoing programme within a bounded, configurable pitch range. Do not force a tempo match when either grid is invalid.
- Align beat phase before the overlap; do not issue repeated SyncBeat jumps during the mix.
- Start both envelopes on a phrase boundary.
- Apply separate, smooth, click-free OUT and IN envelopes. Do not rely solely on crossfader position as the envelope.
- Keep the crossfader movement coordinated with the envelopes, but do not let it fight an external/manual crossfader move after takeover.
- Make the low-frequency handoff intentional: avoid uncontrolled bass stacking. The first implementation may use a deterministic low-band exchange around the transition midpoint only if the existing mixer path can do this without unsafe audio-thread changes. Otherwise leave EQ neutral and expose this as a later phase; do not fake an EQ automation claim.

## Timing and sequencing

- AutoMix schedules decisions on the message/UI thread using atomic deck status snapshots; it never performs file I/O, allocation, locking, or UI work in the audio callback.
- Audio-rate envelope application, if required for smooth gain, belongs in a bounded, allocation-free mixer automation path with explicit ownership and tests. Do not write UI timer values directly into a control that causes zippering.
- Prime the next track while the current track is playing. The current track remains programme until the incoming track is confirmed ready.
- Advance the playlist index only after a completed handoff, not when a load is requested.
- Do not infer semantic intros, drops, builds, or outros from the current coarse analysis data. Use duration, BPM/grid, explicit cues/markers, and known track boundaries only.

## Manual control and ownership boundaries

AutoMix owns only the two deck transports and the parameters required for its current transition. It must not own recording, master gain, headphone routing, effects, library management, or unrelated workspace layout.

Manual takeover releases ownership of:
- both deck transports,
- both channel faders,
- crossfader,
- pitch/sync adjustments.

No delayed callback or timer tick may reassert ownership after takeover. Re-arm is an explicit user action.

## Test-first acceptance contract

Add deterministic tests before wiring the tile:

1. State machine cannot leave Off without explicit Arm/Start.
2. Arming validates playlist existence, path availability and at least two usable entries.
3. A failed next-track load leaves the current programme deck playing and its gain unchanged.
4. Incoming deck is never started before load activation is settled.
5. OUT and IN definitions remain independent; overlap is calculated from their separate phrase positions.
6. Phrase scheduling is correct for different BPMs and non-zero grid offsets.
7. Tempo sync respects configured pitch bounds and refuses invalid grids.
8. Beat alignment is requested once per transition, not continuously.
9. Both envelopes are monotonic, bounded [0,1], continuous at transition start/end, and complete at their specified OUT/IN boundaries.
10. Hold freezes automation without stopping either deck.
11. Manual takeover prevents every subsequent automated parameter write.
12. Playlist index advances only after successful handoff.
13. End-of-list behaviour is explicit (stop, loop set, or wait); never silently wrap.
14. Audio callback automation performs no allocation, lock, I/O, or blocking operation.
15. Existing manual deck, crossfader, recording and self-tests remain unchanged when AutoMix is Off.

## First implementation boundary

Build the AutoMix controller/state machine and test seams first. Then add the tile as a client of that controller. Do not put transition logic inside the tile's paint code or button callbacks. Do not add a third deck or a second audio engine.

The first user-testable slice must include:
- select an existing crate,
- inspect and reorder its sequence,
- select independent OUT and IN bar definitions,
- arm and start,
- observe the incoming deck prime before the overlap,
- hear one complete phrase-aligned transition,
- see the next track become programme,
- hold, take over manually, and stop safely.

A visual tile without working two-deck ownership and a real transition is not an AutoMix implementation.
