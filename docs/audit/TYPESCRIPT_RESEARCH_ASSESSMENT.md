# TypeScript Interaction and Visualisation Assessment

**Labels:** AUDIT-TYPESCRIPT, AUDIT-BASELINE  
**State:** Source-inspected; no TypeScript runtime or prototype has been implemented.

## Current application facts

- CHOOM is a native JUCE 8 desktop application.
- The CMake target links JUCE GUI components and disables `JUCE_WEB_BROWSER` and `JUCE_USE_CURL`.
- The current UI is composed of native JUCE components, including the Field/Wall and workspace panels.
- Audio control and playback state are owned by the native application.

## Architectural implication

TypeScript is not a drop-in replacement for a current web frontend. A production use would require one of:
- an embedded browser/WebView runtime;
- a separately hosted local UI process communicating with CHOOM;
- a generated/static visual asset pipeline with no live runtime dependency.

Each option adds interface, lifecycle, packaging, accessibility, security and diagnostic costs. A separate process also needs a bounded, versioned protocol and must never become a synchronous control dependency for the audio callback.

## What would justify a test

A specific interaction requirement must first be identified in the Field or another CHOOM surface. The experiment should then implement the same interaction as a complete native JUCE baseline and as a complete TypeScript candidate. Compare:
- input-to-visible-response latency;
- frame-time distribution under realistic visual load;
- memory and startup cost;
- accessibility and keyboard/controller interaction;
- offline operation and Windows packaging;
- state synchronisation and crash/restart behaviour;
- visual/interaction quality against the same acceptance criteria.

## Current decision

Do not add a browser runtime or a generic TypeScript showcase. The existing native UI is the lower-complexity baseline. TypeScript remains a candidate only if a concrete interaction proves that a second UI technology creates value that outweighs the added runtime and integration burden.
