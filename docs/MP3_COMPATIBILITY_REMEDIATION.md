# Historical MP3 compatibility remediation — slice 1 (policy + memory admission)

> **Archived branch note:** this document records an earlier `audit/mp3-compat` slice and its baseline at commit `3f57b83`. It is not a description of the current `main` branch or `audit/audio-source-architecture`. Use [AUDIT_STATUS.md](AUDIT_STATUS.md) and [KNOWN_LIMITATIONS.md](KNOWN_LIMITATIONS.md) for current implementation and verification status.


This earlier experimental slice is not the later completed audit merged by PR #5. Its implementation notes are historical and must not be used as a description of current main or the published v0.1.2 release package.

## Baseline (read from branch source at commit 3f57b83)
- `TrackData::decode` (src/engine/TrackData.cpp): `createReaderFor`, rejects `lengthInSamples <= 0`, rejects `lengthInSamples*8 > kMaxBytes (1e9)`, allocates a full 2-channel float buffer, reads 65,536-frame chunks, and on any `reader->read()==false` returns `"Read error at <pos>"`. No diagnostics beyond that string.
- **There is no FFmpeg fallback in this branch.** The "existing prototype" described in docs/MP3_SOURCE_AUDIT.md (`-err_detect ignore_err`, 10-minute timeout, fallback lock) is not in `src/engine/TrackData.cpp`. Audit findings F1 and F4 therefore describe code that is not on this branch. Findings F2/F3 do match it.
- Whole-track decode call sites: `DeckController::loadFile` (pool job, cancellable via loadSerial) and `LibraryPanel::analyseRow` (pool job, **not cancellable**, decodes a second full copy). Both use the shared `AudioFormatManager`.
- Historical finding at the time of this audit: CMakeLists.txt pinned **JUCE 8.0.9**, while older documentation still described the obsolete JUCE 7.0.12 MinGW build. The current README and Windows build guide identify JUCE 8.0.9 / MSVC as the supported path; the old MinGW executable is explicitly marked obsolete. This finding is closed for current documentation.

## Confirmed by arithmetic (not by running the app)
- File B: 63,242,240 = 965 x 65,536 and = 1434.064 s at 44.1 kHz. A 23:54 file is about 1434-1435 s, so the failing request is the **final chunk** of the file. This points to tail/end-of-stream handling or a length estimate that exceeds decodable frames. Hypothesis, not proven.
- File A: 44,433,408 = 678 x 65,536 = 925.696 s, about 15:26 of 23:08. This is **mid-stream**, a different failure class from B. Hypothesis: frame-sync loss or damaged data. Not proven.
- Decoded size of B is 63.2M frames x 8 bytes = about 506 MB, under the 1 GB cap. Memory alone is unlikely to explain a `read()==false`.

## Added in this slice
| File | Purpose |
|---|---|
| src/engine/RecoveryAssess.h | Complete / Partial / Failed classification against an independently obtained expected frame count. |
| src/engine/DecodeBudget.h | Process-wide aggregate memory admission: RAII reservation, cancellation while waiting, timeout, TooLargeForBudget. |
| tools/decode_tests/decode_policy_tests.cpp | Standalone tests for both headers (no JUCE). |

Both headers are standard C++17 only and are **not yet wired into** `TrackData`, `DeckController` or `LibraryPanel`. Wiring touches JUCE code that could not be compiled in the authoring environment and is left for the next slice.

### Recovery policy
Tolerance = 4608 frames (4 MP3 frames: encoder delay + decoder delay ~1105, padding < 1152, rounding) + 0.01 % of expected (about 0.14 s on a 23-minute track). Beyond that, shorter output is **Partial** (with recovered and missing seconds). No expected length => never Complete. Output materially longer than expected => Failed (inconsistent source). The 0.01 % term is a judgement call; tighten or loosen with real files.

### Memory budget
Default 1.5 GB aggregate (about 2.9 average 23-minute stereo tracks). This number is an assumption, not a measurement. It should become a setting.

## Test results
| Test | Expected | Actual | Result |
|---|---|---|---|
| decode_policy_tests (34 checks), g++ 15.2.0 -O1 -Wall -Wextra | 0 failed | 0 failed | Pass |
| Same, ThreadSanitizer | 0 failed, no races | 0 failed, no race reports | Pass |
| Same, AddressSanitizer + UBSan | 0 failed, no reports | 0 failed, no reports | Pass |
| Windows (MinGW-w64 + JUCE 7.0.12) build of the app | n/a | Not run | Not run |
| Existing app self-test | n/a | Not run | Not run |
| Integrated TrackData / deck / library tests | n/a | Not written | Not run |
| JUCE MP3 reader, FFmpeg, fixture matrix | n/a | Not run | Not run |

Environment: Linux, g++ 15.2.0, standard library only. No JUCE, no FFmpeg.

Run: `cd tools/decode_tests && g++ -std=c++17 -O1 -pthread -I../../src/engine decode_policy_tests.cpp -o t && ./t`
(`tools/` is deliberately outside `tests/` because CMake globs `tests/*.cpp` into the app.)

## Known remaining risks
- The cause of both original failures is unconfirmed. A diagnostic read probe is still needed.
- `analyseRow` is not cancellable and decodes a full second copy.
- A waiting large request can be starved by small ones (no FIFO ordering).
- Library analysis memory is not yet streamed.
- No expected-length source exists yet. ffprobe or a frame-header scan must supply it; a Xing header alone may be absent or wrong.

## Windows verification required
Build with the project toolchain, run `--selftest`, then load both files on both decks.

## Is a fallback safe to ship?
No fallback exists on this branch, so there is nothing to ship. Do not enable one until it is wired to `assessRecovery`, fails closed on Partial, and is tested on Windows.

## Next slice
1. Add `DecodeDiagnostics` and a non-allocating read probe.
2. Call `DecodeBudget` from `TrackData::decode` and `analyseRow`.
3. Add a `DecodeReport` out-parameter to `decode`. Default to fail-closed on Partial.
4. Add the fixture matrix and the integrated tests.
