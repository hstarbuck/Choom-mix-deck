# CHOOM Experience Workshop — competing interaction models

**Status:** exploratory prototype only. This branch is not production code.

## Why this workshop exists

The previous Shared Field Study made a visual composition and then spent too much effort adjusting its emphasis. That is the wrong order. Before visual refinement, CHOOM needs a defensible answer to a more fundamental question:

**What is the primary mental model for exploring, understanding and performing with a collection of musical material?**

This workshop puts three different models beside one another, using the same objects, deck state and selection/load actions. They are deliberately different information architectures, not themes.

## The three hypotheses

### 1. Field — spatial exploration
- The collection is a place, not a list.
- Position, proximity and density are the navigation language.
- Hypothesis: spatial overview makes it easier to recognise a collection's overall shape and move between material without repeatedly opening panels.
- Risk: spatial placement can become arbitrary decoration unless positions encode a useful, explainable property.

### 2. Flow — temporal exploration
- The primary object is a continuous passage through time.
- Duration, energy contour and passage boundaries are the navigation language.
- Hypothesis: DJs can reason about where material changes and how passages might align more naturally when time is the primary axis.
- Risk: it can collapse into a conventional waveform timeline; arbitrary synthetic bars must not be mistaken for real analysis.

### 3. Relations — comparative exploration
- The primary object is the relationship between pieces of material.
- Affinity, contrast and shared features are the navigation language.
- Hypothesis: comparison helps identify useful combinations and alternatives faster than browsing isolated tracks.
- Risk: a graph becomes unreadable or implies similarity that the underlying analysis cannot substantiate.

## Shared invariants

- One environment. Collection exploration and deck performance are not separate destinations.
- Deck A and B remain distinct performers with persistent identities.
- Selection, comparison and loading are first-class actions.
- Metadata is supporting context, not the organising principle.
- The same underlying musical object must be addressable from every model.
- A change of model must not silently change the selected object or loaded deck material.

## What is real and what is not

The workshop data is synthetic. Energy, groove, positions, durations and relationships are invented demonstration values. The Relations links are calculated from those invented values only. Flow bars are illustrative shapes, not decoded waveforms. No local files are read, no audio is played, and no CHOOM/JUCE analysis is connected. No semantic sections, breakdowns, drops, vocals or phrase boundaries are detected.

This distinction is intentional: we are testing interaction grammar, not pretending the analysis engine already exists.

## Evaluation protocol

Run each model with the same five tasks:

1. Find a low-energy object without using its name.
2. Compare two high-energy objects.
3. Identify a plausible contrast to the currently loaded Deck A object.
4. Select a candidate and load it to Deck B without losing Deck A's identity.
5. Move between exploration and performance without feeling that you changed applications.

For each task record:
- time to first useful candidate;
- number of selections before confidence;
- whether the user understood why objects were near, far, connected or shaped as they were;
- whether deck ownership and selection were confused;
- whether the user wanted a different representation to finish the task.

## Falsification / kill criteria

- **Kill Field** if positions cannot be explained by useful musical dimensions, or users treat it as a pretty but arbitrary map.
- **Kill Flow** if it adds no useful capability beyond a waveform/timeline and cannot support collection-level comparison.
- **Kill Relations** if links cannot be trusted, become visually dense, or require opaque similarity claims.
- **Do not average the three.** If one model wins for exploration and another for temporal work, investigate a shared environment with genuinely different analytical lenses rather than forcing one metaphor to do everything.

## Next engineering gate

Before any production integration:
1. Replace invented features with explicitly available TrackData features and document their limitations.
2. Define a stable shared musical-object identity and state contract for collection, selection and deck ownership.
3. Specify which data is computed offline, which is cached, and which is read by the UI.
4. Preserve the audio callback invariants: no allocation, locks, blocking, I/O, GPU waits/readbacks or worker joins on the audio thread.
5. Add interaction tests for selection persistence, deck ownership, mode switching, collection filtering and loading.
6. Only then decide whether this is a JUCE-native 2D view, a GPU-backed renderer, or a hybrid.

## Run

On Windows, double-click `RUN-WORKSHOP.cmd`. Alternatively, open `workshop.html` in a current desktop browser. No server, install, network connection, PowerShell or external dependency is required.

## Interaction

- Choose FIELD, FLOW or RELATIONS at the top.
- Click an object to select it; double-click to load Deck A.
- Use the contextual LOAD A / LOAD B actions to choose a deck.
- COLLECTION opens a searchable index of the same objects without leaving the environment.
- Deck transport state is independent. All controls are simulated.
