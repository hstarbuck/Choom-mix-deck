# Test checklist

## A. Automated (already run, results in docs/verification/)
- `CHOOM MIX DECK --selftest` - 89 engine/app-logic checks, no audio device needed (exit code 0 = all pass).
- `tests/ui_smoke.py` (Linux/Xvfb) - 21 end-to-end checks with real mouse input against the running app.
- Run both on Windows via the CI workflow, or run `--selftest` locally.

## B. Manual acceptance test (needs real audio + two real tracks) - NOT YET PERFORMED on hardware
Each step must be audible through the actual output. Tick when done; automated coverage noted in brackets.

1. [ ] Load a track into Deck A (drag from library or LOAD A). [pipeline tested]
2. [ ] Load another into Deck B.
3. [ ] Start both decks independently with PLAY. [UI test: B starts while A plays]
4. [ ] Adjust tempo with the pitch faders (range button cycles 6/10/16/50 %). [engine: pitch +8 % = 1.08x]
5. [ ] Beatmatch by ear with the platter ring (bend) and +/- bend buttons, watching both waveforms' beat grids. [bend tested]
6. [ ] Scratch Deck A forwards and backwards on the platter. **Listen for:** audio stops when held, follows hand speed, reverses when dragged backwards, no clicks. [position/speed tested exactly]
7. [ ] Release the platter - playback resumes smoothly. [tested]
8. [ ] Turn HI / MID / LOW; use kill buttons (K). [kill >30 dB tested; boost +6 dB tested]
9. [ ] Bring Deck B in with its channel fader. [-12 dB at 0.5 tested]
10. [ ] Crossfade with the crossfader; try SMOOTH / LINEAR / CUT curves and REV. [levels tested]
11. [ ] Trigger a hot cue (pad). [position exact, tested]
12. [ ] Activate a beat loop (1/2..16), halve/double, IN/OUT manual loop. [tested]
13. [ ] Apply an effect (ECHO, REVERB, FLANGER, ...) and assign it to a deck/master. [all 10 effects change the signal; echo timing tested]
14. [ ] Press REC, play for a minute, press REC again; open the WAV. [24-bit WAV matches output, tested]

Also check by ear: vinyl brake (VINYL toggle + PLAY/pause, or hold BRAKE), reverse (hold REV), cue preview, headphone cue (CUE button + HP knobs, needs 4-output device or split mode), master limiter at +6 dB master.

## C. Hardware checks to do on Windows
- [ ] Settings > AUDIO: select WASAPI device, set buffer 128/256/512, read reported latency, confirm no dropouts at engine load shown in header.
- [ ] Multi-channel device: set headphone mode "Separate output pair" and verify cue/master split.
- [ ] MIDI controller: connect, Settings > MIDI, LEARN play/jog/crossfader; confirm jog ticks-per-revolution; save a profile.
- [ ] Keyboard shortcuts (KEYS button lists them); rebind one in Settings > SHORTCUTS.
- [ ] Load a >10 minute FLAC/MP3/OGG/AIFF/WAV; confirm memory use is reasonable.
- [ ] Analyse real tracks; compare detected BPM/grid with a reference tool; note failures.
