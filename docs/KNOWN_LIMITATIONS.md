# Known limitations and verification status

This is the repository's canonical record of implemented behaviour, evidence and remaining limits. The README links here for the concise user-facing summary; release history belongs in [CHANGELOG.md](../CHANGELOG.md).

## Verification scope

| Area | What is verified | Boundary |
|---|---|---|
| Windows application | Windows CI builds the JUCE 8.0.9 application with Visual Studio 2022/MSVC, runs the application self-test and UI smoke test, then validates the staged ZIP and relocation behaviour. | Release-tagged CI run [#233](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49709262876) passed on v0.1.1 commit `45a143cb85432b1bfd874285d82eaa094f7b6ea2`. UI smoke is not physical audio playback. |
| Linux | CI runs standalone decoder/policy tests in plain, ThreadSanitizer and AddressSanitizer/UndefinedBehaviorSanitizer configurations, plus generated-MP3 fixture tests. | Release-tagged CI run [#233](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49709262876) passed. CI does not build or launch the JUCE desktop application on Linux. |
| Manual long-track test | User reported two real 50+ minute MP3s playing simultaneously, then a third long MP3 replacing either deck while both were playing. | Successful functional spot-check on one machine/files; not an extended measured dropout or hardware compatibility study. |
| Audio hardware | Hosted CI has no physical audio interface. | Device-specific WASAPI/DirectSound behaviour, callback timing, latency and dropouts require extended manual testing. |
| MIDI | Mapping logic is tested with synthetic MIDI messages. | Individual controller encodings and device behaviour require hardware testing. |
| Installer | An Inno Setup script exists. | No signed or verified installer is published; the Windows distribution is a ZIP. |

## Implemented long-track and resource architecture

- Small tracks use resident stereo float PCM.
- Tracks above 256 MB of decoded stereo PCM, or beyond JUCE's int-sized frame limit, use `PagedAudioSource`.
- Each paged source has a 32 × 16,384-frame stereo-float cache (4 MiB).
- A process-wide page manager provides two decoder workers, fair round-robin service and up to four source contexts (16 MiB maximum page-cache residency across registered sources).
- The two-worker application load/analysis pool and one-worker waveform index pool are shared across both decks. The total is five application-level workers: two load/analysis, one waveform, two page decode.
- The audio callback uses non-blocking reads; decoder calls and file I/O remain on manager workers.
- The first two pages are primed before activation. Remaining pages are decoded and validated on demand.
- Waveform indexing uses 32-frame base peaks and a 2x pyramid up to a whole-track overview level. Paged indexing streams through a separate reader without retaining whole-track PCM.
- Waveform indexing is cancellable and uses one shared process-wide worker. Reader reopen failures, failed frame positions and allocation/index exceptions are recorded and displayed.
- A process-wide decode-memory admission budget accounts for selected source storage, waveform index estimate, decode scratch and bounded analysis/scanner allocations. It is not a cap on total process RAM; artwork, UI/library state, OS caches, codec-internal allocations and temporary FFmpeg WAV disk usage are outside its accounting.

## MP3 mismatch recovery

- The loader compares the MP3 reader's declared length with an independent MPEG-frame scan.
- A materially overstated reader duration is rejected before the paged source is activated.
- MP3 decode then attempts FFmpeg recovery to a temporary WAV. Successful recovery retains the temporary backing file for the lifetime of the loaded TrackData and reports the FFmpeg backend; failed recovery fails closed with diagnostics.
- The self-test generates a 50-minute MP3, deliberately overstates its Xing/Info frame count, forces paged decode and verifies FFmpeg recovery plus a complete waveform scan.
- A 50-minute stereo 44.1 kHz 32-bit-float WAV requires approximately 529,200,000 bytes (about 505 MiB) for audio data. Very long MP3 fallback can therefore require substantial free disk space. This temporary file is not included in DecodeBudget and is removed when its owning TrackData is destroyed.

## Verification evidence

The v0.1.1 release tag points to [`45a143cb85432b1bfd874285d82eaa094f7b6ea2`](https://github.com/hstarbuck/Choom-mix-deck/commit/45a143cb85432b1bfd874285d82eaa094f7b6ea2). [Release-tagged CI run #233](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/49709262876) passed both Windows and Linux jobs. Windows completed application build, self-test, UI smoke, standalone policy/scanner tests, generated-MP3 fixtures, staging, launch, relocation, package finalisation and artifact upload. Linux plain, TSan, ASan/UBSan and MP3 fixture jobs passed.

The [published Windows v0.1.1 ZIP](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.1/CHOOM-MIX-DECK-Windows-x64-v0.1.1-233-45a143cb85432b1bfd874285d82eaa094f7b6ea2.zip) is 45,576,437 bytes. SHA-256: `be9c962aa723233f9aa0fc28a28bf3efd79ae0b09a6f2b0e5aa5525868921716`. The matching checksum sidecar is [`CHOOM-MIX-DECK-Windows-x64-v0.1.1-233-45a143cb85432b1bfd874285d82eaa094f7b6ea2.zip.sha256`](../CHOOM-MIX-DECK-Windows-x64-v0.1.1-233-45a143cb85432b1bfd874285d82eaa094f7b6ea2.zip.sha256). The ZIP is unsigned and is not a signed installer. CI does not certify physical audio hardware or exhaustive real-world codec compatibility.

## Remaining gaps

| Area | Current boundary |
|---|---|
| Scratch and seeking under contention | Bounded prefetch and hold-on-miss are implemented. Extreme scratch, rapid direction changes, arbitrary seeks and prolonged two-deck worker contention still need stress testing. |
| Codec parity | The new long MP3 regression covers a deliberately inconsistent Xing/Info duration. Long-file random seeks across AIFF, FLAC, OGG and MP3 VBR/damaged inputs are not comprehensively verified. |
| Page manager saturation | Two workers and four source contexts are bounded. Queue saturation, worker starvation, repeated source replacement and low-memory recovery need dedicated stress tests. |
| Waveform fidelity | The peak pyramid preserves min/max extrema. Coarse frequency-band magnitudes use max-child aggregation, not exact recomputed RMS. |
| Full-file integrity | Only opening pages are primed before activation. Later pages can fail during playback; paged decode outcomes remain unverified. |
| Temporary disk pressure | Low-disk-space recovery, cleanup during cancellation and crash-recovery behaviour need further tests. |
| BPM / beat-grid / key | Analysis is heuristic and needs corpus-based assessment on real, live and variable-tempo material. |
| Extreme scratch quality | Playback uses 4-point cubic interpolation without a dedicated anti-alias filter; very fast scratches can alias. |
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
