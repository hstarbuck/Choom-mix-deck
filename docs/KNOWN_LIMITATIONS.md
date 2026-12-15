# Known limitations and verification status

This is the repository's canonical record of implemented behaviour, evidence and remaining limits. The README links here for the concise user-facing summary; release history belongs in [CHANGELOG.md](../CHANGELOG.md).

## Verification scope

| Area | What is verified | Boundary |
|---|---|---|
| Windows application | Windows CI builds the JUCE 8.0.9 application with Visual Studio 2022/MSVC, runs the application self-test and UI smoke test, then validates the staged ZIP and relocation behaviour when the workflow reaches those steps. | A successful CI run is required for the exact commit being assessed. Hosted UI smoke tests are not physical audio playback. |
| Linux | CI runs standalone decoder/policy tests in plain, ThreadSanitizer and AddressSanitizer/UndefinedBehaviorSanitizer configurations, plus generated-MP3 fixture tests. | CI does not build or launch the JUCE desktop application on Linux. |
| Audio hardware | No physical audio interface is attached to hosted CI. | Device-specific WASAPI/DirectSound behaviour, callback timing, latency and dropouts require manual hardware testing. |
| MIDI | Mapping logic is tested with synthetic MIDI messages. | Individual controller encodings and device behaviour require hardware testing. |
| Installer | An Inno Setup script exists. | No signed or verified installer is published; the Windows distribution is a ZIP. |

## Implemented on the audit branch

### Long-track storage and playback

- Small tracks use resident stereo float PCM.
- Tracks above 256 MB of decoded stereo PCM, or beyond JUCE's int-sized frame limit, use `PagedAudioSource`.
- Each paged source has a 32 × 16,384-frame stereo-float cache (4 MiB).
- A process-wide page manager provides two decoder workers, fair round-robin service and up to four source contexts (16 MiB maximum page-cache residency across registered sources). The two-worker application load/analysis pool and one-worker waveform index pool are also shared across both decks.
- The audio callback uses non-blocking reads; decoder calls and file I/O remain on manager workers.
- The first two pages are primed before activation. Remaining pages are decoded and validated on demand.
- Waveform indexing uses one shared process-wide worker; paged BPM/key analysis uses the shared application worker pool. Both run independently of initial track activation.
- A process-wide decode-memory admission budget accounts for selected source storage, waveform index estimate, decode scratch and bounded analysis/scanner allocations. It is not a cap on total process RAM; artwork, UI/library state, OS caches and internal codec allocations are outside its accounting.

### Multiresolution waveform

- The finest waveform index uses 32-frame blocks.
- A 2x pyramid is built up to a whole-track overview level.
- Scrolling waveform paint selects a level based on frames per pixel; overview paint uses a coarser level appropriate to the whole track.
- Peak indexing for paged tracks streams through a separate reader and does not retain whole-track PCM.

These are implementation statements, not claims of completed hardware validation. The exact audit-branch CI result and commit must be checked before describing the current tree as passing.

## Not yet verified / partially implemented

| Area | Current boundary |
|---|---|
| Scratch and seeking under contention | The source has bounded prefetch and a hold-on-miss policy. Extreme scratch, rapid direction changes, arbitrary seeks and two-deck worker contention still need prolonged stress testing. |
| Codec parity | The audit self-test exercises a sparse long WAV and forced-paged WAV behaviour. Long-file random seeks across AIFF, FLAC, OGG and MP3 (including VBR/damaged inputs) are not yet comprehensively verified. |
| Page manager saturation | The manager is bounded to two workers and four source contexts. Queue saturation, worker starvation, repeated source replacement and low-memory recovery need dedicated stress tests. |
| Waveform fidelity | The peak pyramid preserves min/max extrema. Coarse frequency-band magnitudes use max-child aggregation, not exact recomputed RMS. Visual comparison against a representative music corpus remains outstanding. |
| Full-file integrity | Only opening pages are primed before activation. Later pages can fail during playback; paged decode outcomes are therefore marked unverified. |
| BPM / beat-grid / key | Analysis has been validated on synthetic signals, not a representative corpus of real music. Swing, tempo drift, sparse kicks, live material and half/double-time ambiguity can produce misses. |
| Extreme scratch quality | Playback uses 4-point cubic interpolation without a dedicated anti-alias filter, so very fast scratches can alias. |
| Hardware | Physical audio devices, latency/dropout performance, MIDI controllers and ASIO are not certified by CI. ASIO requires the separate Steinberg SDK and a compatible driver. |

## Not implemented

- Key-lock / master tempo: tempo and pitch are coupled; there is no time-stretching.
- Continuous phase-lock sync: SYNC performs tempo matching and one-shot beat alignment.
- Slip mode, sampler, stems, video, streaming services, cloud sync and track-gain auto-normalisation.
- Quantise affects cue/loop placement and auto-loop snapping; it does not delay hot-cue triggering to the next beat.
- Artwork is read from MP3 ID3v2 only (FLAC/OGG artwork is not parsed). MP3 tags other than ID3v2.3/2.4 are not read.
- Folder watching; library imports are explicit.
- A signed installer.

## Other known behaviour

- The limiter adds approximately 1.5 ms of latency to the master output (recording included).
- Separate cue/master buses need a device with at least four outputs; otherwise use split headphone mode (left = cue, right = master).
- Settings changes made while the settings window is open are applied immediately; there is no cancel operation.
- The application includes configurable keyboard shortcuts, but comprehensive accessibility support has not been formally assessed.

## Historical note

A previous executable was cross-compiled on Linux with MinGW against JUCE 7.0.12 and was not run in its original build environment. That binary is obsolete and is not the current application. Do not use its old verification status to describe the current MSVC/JUCE 8 Windows build.
