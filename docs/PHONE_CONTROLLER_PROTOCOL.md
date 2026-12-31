# CHOOM Controller protocol (prototype v1)

The Android companion is a control surface only. Audio decoding, mixing, monitoring and output remain inside the desktop CHOOM process.

## Transport

- TCP, port **43821**, over the same trusted local Wi-Fi network.
- UTF-8 JSON messages, one object per line.
- No audio is sent over the connection.
- The desktop generates a six-digit pairing PIN on startup. It is displayed in CHOOM's top bar as `PHONE PIN nnnnnn`.
- One controller connection is served at a time. A disconnect never stops or pauses playback.
- Protocol version is currently `1`.

## Pairing

Phone answers the server challenge with the protocol version and the current six-digit PIN:

```json
{"type":"hello","protocol":1,"pin":"123456"}
```

Desktop replies with `{"type":"paired","protocol":1}` or `{"type":"pair_error"}`.

## Control input

```json
{"type":"control","action":"param:xf.pos","value":0.5}
{"type":"control","action":"deck1.play","value":1}
{"type":"control","action":"deck1.cue","value":1}
{"type":"control","action":"deck1.cue","value":0}
{"type":"control","action":"deck1.jog.touch","value":1}
{"type":"control","action":"deck1.jog.wheel","value":-2.4}
{"type":"control","action":"deck1.jog.touch","value":0}
```

Action identifiers are the same vocabulary already used by CHOOM's MIDI/keyboard control surface. Continuous parameter actions use the parameter's normalised 0..1 value. Jog-wheel values are relative MIDI-style ticks (1200 ticks per revolution); touch is an explicit press/release.

## State feedback

After pairing, the desktop sends a `state` object every 50 ms. `params` contains normalised values for all registered audio parameters. `decks` contains two entries with loaded/playing/touched, source position/duration/sample rate, effective BPM and pitch.

## Safety boundaries

- Socket work runs on a dedicated JUCE thread, never the audio callback. The Android client uses a separate bounded writer queue so touch input does not perform socket writes on the UI thread.
- The network client is allowlisted to deck Play, held Cue, jog touch/wheel, deck Trim/EQ/Channel, crossfader, Master and headphone controls. Other registered actions (recording, loading, settings, FX, AutoMix, etc.) are not exposed.
- Non-realtime actions are marshalled to JUCE's message thread.
- A dropped connection has no effect on playback. The desktop explicitly releases held Cue and platter-touch inputs when the controller disconnects.
- This is an early LAN prototype, not an internet-facing or security-hardened remote-control service. Use only on a trusted private network. The endpoint is intended for a home LAN, not internet exposure; the six-digit PIN is a lightweight pairing gate, not transport encryption.
