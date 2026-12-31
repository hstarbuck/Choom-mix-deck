# CHOOM Controller protocol (prototype v1)

The Android companion is a control surface only. Audio decoding, mixing, monitoring and output remain inside the desktop CHOOM process.

## Transport

- TCP, port **43821**, over the same trusted local Wi-Fi network.
- UTF-8 JSON messages, one object per line, terminated by exactly one LF byte (0x0A). TCP packet boundaries have no protocol meaning; either side must accept a frame split across any number of reads/writes.
- A sender must finish the entire frame before beginning the next frame. The desktop writer retains an owned UTF-8 byte buffer and continues after short writes until the frame is complete or the bounded send deadline expires. If a pairing response cannot be completed, the desktop closes that session rather than risking stream desynchronisation by sending another frame.
- No audio is sent over the connection.
- The desktop generates a six-digit pairing PIN on startup. It is displayed in CHOOM's top bar as `PHONE PIN nnnnnn`.
- One controller connection is served at a time. A disconnect never stops or pauses playback. The Android client closes its socket on every connection exit path so the desktop can accept the next attempt.
- Protocol version is currently `1`.

## Pairing

Every accepted TCP connection begins with the desktop challenge, sent as one complete LF-terminated frame:

```json
{"type":"pair_required","protocol":1}
```

The phone answers the server challenge with the protocol version and the current six-digit PIN:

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

## Diagnostics and verification

- The desktop logs the outbound pairing frame type and exact UTF-8 byte count, without logging the PIN.
- If Android receives a newline-terminated but invalid JSON frame, it reports the frame byte count, character count, first 16 bytes in hexadecimal and a short printable preview. It does not log the PIN.
- Desktop self-tests exercise challenge, paired-response and state frames through a loopback TCP connection while forcing one-byte writes. Android unit tests exercise the same frame sequence over fragmented loopback TCP writes and verify clean EOF handling.

## Safety boundaries

- Socket work runs on a dedicated JUCE thread, never the audio callback. The Android client uses a separate bounded writer queue so touch input does not perform socket writes on the UI thread.
- The network client is allowlisted to deck Play, held Cue, jog touch/wheel, deck Trim/EQ/Channel, crossfader, Master and headphone controls. Other registered actions (recording, loading, settings, FX, AutoMix, etc.) are not exposed.
- Non-realtime actions are marshalled to JUCE's message thread.
- A dropped connection has no effect on playback. The desktop explicitly releases held Cue and platter-touch inputs when the controller disconnects.
- This is an early LAN prototype, not an internet-facing or security-hardened remote-control service. Use only on a trusted private network. The endpoint is intended for a home LAN, not internet exposure; the six-digit PIN is a lightweight pairing gate, not transport encryption.
