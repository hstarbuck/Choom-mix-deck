# Surround audio setup

CHOOM can route its stereo master programme to stereo, 5.1 or 7.1 speaker layouts.

## Choose a layout

1. Open **Settings → Audio**.
2. Select the audio device you want CHOOM to use.
3. In the device selector, enable the required output channels.
4. Under **Master speaker layout**, choose:
   - **Stereo (2.0)** for a normal stereo pair.
   - **5.1 speaker fill (6 outputs)** for a six-channel speaker system.
   - **7.1 speaker fill (8 outputs)** for an eight-channel speaker system.
5. Read the live status line. It reports the active output count and whether the required leading channels are enabled. If they are not, CHOOM safely uses stereo until the required channels are available.

## Channel order

CHOOM uses the first output channels in this order:

| Output | Speaker |
|---:|---|
| 1 | Front left |
| 2 | Front right |
| 3 | Centre |
| 4 | LFE / subwoofer |
| 5 | Back left |
| 6 | Back right |
| 7 | Side left |
| 8 | Side right |

The 5.1 layout uses outputs 1–6. The 7.1 layout uses outputs 1–8. Confirm the channel order exposed by the Windows audio device and its driver; names and wiring can differ between interfaces and speaker setups.

## What speaker fill means

The front left/right pair carries the original stereo mix. The centre channel receives a reduced mono sum, the LFE channel receives a low-passed mono feed, and the rear/side pairs receive attenuated left/right ambience.

This is **stereo-to-speaker-fill**, not discrete 5.1 or 7.1 source playback. It does not recover separate surround stems from a stereo file.

## Separate headphones

A separate headphone pair must use outputs outside the surround layout. For example, with 7.1 on outputs 1–8, choose outputs 9/10 for headphones if the device exposes those channels. Enable the spare pair in the device selector, then select **Separate output pair** under Headphone mode and choose the matching pair.

The split-stereo headphone option is for stereo master layouts; it is not a substitute for a spare physical output pair alongside 5.1/7.1.

## Hardware and verification boundary

The implementation includes safe stereo fallback when required channels are unavailable and synthetic tests for the speaker map, eight-channel engine output, sparse/null output slots and mono fallback. Windows CI also builds and packages the application and runs its self-test and UI smoke test.

Those automated checks cannot prove a physical speaker is connected to the intended output. Maintainer testing has confirmed surround playback on the target setup; a separate physical 7.1 setup is required before claiming genuine 7.1 speaker playback. Audio interfaces, driver channel ordering and speaker wiring may differ.
