# CHOOM — Shared Field Study

A visual reset experiment following feedback that the first experience prototype had become a conventional dashboard.

## Run

Open `field-study.html` in a current desktop browser. No install, server, network connection, PowerShell or third-party dependency is required.

## Interaction

- The central field is the shared environment. The collection and both decks are part of the same space.
- Click a musical form to select it and reveal a small contextual action.
- Double-click a form to load it to Deck A.
- Open **Collection** to search the same set of forms without leaving the field.
- Use **LOAD A / LOAD B** in the contextual action to choose a deck.
- Deck A and Deck B have distinct visual identities and independent play/pause/cue controls.
- Blend is a visual interaction study only.
- **Focus** removes the field labels for a quieter view. Escape closes overlays.

Keyboard: `C` opens Collection; `Escape` closes overlays.

## Design intent

This is not a track browser plus a separate Wall mode. It studies one shared musical environment:
- spatial exploration is the primary surface;
- collection access is contextual rather than a permanent sidebar;
- deck identities remain distinct but inhabit the same field;
- track metadata is deliberately not the organising principle;
- visual density and relationships should carry the experience, with controls appearing only when useful.

## Boundaries

This is a standalone UI interaction study with illustrative synthetic objects. It does not read the user's files, decode or play audio, connect to JUCE, or represent actual CHOOM analysis. The objects' positions and forms are design scaffolding, not claims about detected musical structure. It is not a replacement for the existing native app or the WebGPU Wall Field Lab.
