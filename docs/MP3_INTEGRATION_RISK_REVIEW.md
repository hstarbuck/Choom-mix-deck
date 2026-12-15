# Historical MP3 integration risk review (phase 4)

> **Archived assessment:** this review describes the integration state at commit `29453f3`. It predates the current paged-source architecture, shared page manager and RAM-aware decode admission. Keep it as historical risk context; use [AUDIT_STATUS.md](AUDIT_STATUS.md), [AUDIO_SOURCE_ARCHITECTURE.md](AUDIO_SOURCE_ARCHITECTURE.md) and [KNOWN_LIMITATIONS.md](KNOWN_LIMITATIONS.md) for the current audit-branch state.


Status of the integration code at 29453f3: **UNCOMPILED until a CI run says otherwise.**  Nothing below is a claim that the
original user MP3 files load; they have not been tested.

## A. Decode budget accounting
- `TrackData::decode` reads the whole MP3 file into memory (`loadFileAsData`, up to 512 MB) to scan it **before** it acquires
  the decoded-audio reservation.  That buffer is not accounted by `DecodeBudget`.  Concurrent decodes can therefore hold
  several such buffers at once.  The budget is **not** a hard process-memory ceiling: it accounts the decoded float audio,
  peak table, chunk buffer and caller scratch, and nothing else (no analysis scratch, no scan buffer, no JUCE reader
  internals, no GUI/artwork memory).
- Typical size: 192 kbps x 24 min = about 35 MB, so the practical exposure is modest, but the 512 MB cap is not.

## B. Cancellation
- `BpmAnalyzer::analyse` accepts a cancellation callback and the library job passes one.
- `KeyAnalyzer::analyse` has no cancellation parameter (declared in `BpmAnalyzer.h`; its implementation was not changed).  A
  superseded or destroyed library job can finish an in-flight key analysis before it notices.  The job checks cancellation
  immediately before and after it, so the wasted work is bounded to one key analysis per job; the result is then discarded.

## C. Scanner confidence
- The scanner counts physically valid Layer III frames.  It is independent of JUCE but is **evidence, not ground truth**.
- A **false-long** expectation (scanner counts frames the decoder cannot or should not decode) can cause a playable file to be
  refused as Partial.  Mitigations: frames must chain (look-ahead validation until locked), MPEG version and sample rate must
  stay consistent, and the scan is used only if its sample rate equals the reader's.
- A **false-short** expectation (scanner under-counts) makes the decoded length look too long, which yields
  `CompleteUnverified`, never a rejection.
- Free-format streams and non-Layer-III streams are not parsed; they produce no usable scan and therefore `CompleteUnverified`.
- Xing/Info/VBRI counts are recorded but never decide completeness.
- Tolerance (4,608 frames + 0.01 %) is a judgement call validated only against synthetic ffmpeg/LAME files.  Real-world files
  with unusual padding, or other encoders, are untested.

## D. Duplicate decode work
- A deck and a library analysis can each hold a full decoded copy of the same track (about 0.5 GB for a 24-minute stereo
  track at 44.1 kHz, float).  Library analysis runs one job at a time (latest wins) and releases its copy before posting
  results, so the worst case is one extra copy beyond the two decks.  The shared budget bounds the sum of reservations;
  it does not remove the duplication.
