# Track Identity Lab

One track treated as a first-class visual object. Scrub it, move its playhead, drop cues, change scale and watch its internal structure retain its identity.

## Status

Isolated visual experiment. It is not production JUCE UI and does not connect to the audio engine. All displayed track and timing values are explicitly synthetic. Nothing in this branch changes `main`.

## Run it

On Windows, double-click `RUN-LAB.cmd`. It opens the local experiment in your default browser. No install, build, terminal, account or audio device is required.

## What this experiment is testing

- Whether a track can read as a continuous, recognisable object rather than a metadata card or waveform strip.
- Whether navigation, cues and zoom preserve the track's identity.
- Whether musical structure can be visually expressive without turning into dashboard clutter.

## Deliberate limitations

- Synthetic signals only; not connected to real files, waveform pyramids, TrackData, deck state or audio output.
- This is a design probe, not a feature claim or production implementation.
- Browser canvas is used to explore visual grammar quickly. Promotion requires a separate native JUCE integration design and performance review.

## Feedback to capture

Record the moment that feels musically meaningful, the moment that feels decorative, and the one interaction you would keep if everything else had to go.
