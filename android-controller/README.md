# CHOOM Controller (Android prototype)

A landscape, two-deck touch controller for the desktop CHOOM audio engine. The phone sends control input over local Wi-Fi; it does not stream or play audio.

## Build

Open this `android-controller` directory in Android Studio (Hedgehog or newer), allow Gradle sync, then build/install the `app` debug variant. Requires Android SDK 35 and JDK 17.

## Connect

1. Run the CHOOM desktop build containing the phone-controller server.
2. Put laptop and phone on the same trusted Wi-Fi network.
3. In CHOOM's top bar, note the six-digit `PHONE PIN`.
4. Find the laptop's local IPv4 address and enter it with the PIN in the app.
5. Tap CONNECT.

The initial prototype uses manual IP entry. Automatic local discovery and a polished pairing flow are later refinements.

## Controls

- Jog wheel: touch-and-turn scratching; lift to release the platter.
- PLAY: toggle deck transport.
- CUE: hold to preview, release to return.
- TRIM, HIGH, MID, LOW and CHANNEL: per-deck controls.
- MASTER, HEADPHONES, CUE/MASTER and CROSSFADER: central mixer.

Playback remains on the laptop if the phone disconnects.
