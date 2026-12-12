# Known limitations and unverified items

Read this before trusting the project.

## Verification status
| Item | Status |
|---|---|
| **Windows executable** | `CHOOM MIX DECK.exe` (PE32+ x64, ~15 MB, only system DLL imports) was cross-compiled on Linux with mingw-w64 against **JUCE 7.0.12**. It **has been run on Windows 11 (AMD Ryzen 7, latest Windows build)**. The verification checks were run on Linux with JUCE 7.0.12. As a sensible security measure, run `"CHOOM MIX DECK.exe" --selftest` first (it writes `choom_selftest_report.txt` to the temp folder, or the path in env `CHOOM_SELFTEST_REPORT`; a GUI-subsystem exe has no console) and check it reports 0 failed. An MSVC build is also supported by the CMake project and the CI workflow. |
| **Real audio hardware** | Audio was verified offline (engine rendered to buffers and analysed) and through the full UI on a silent clock. Behaviour across WASAPI/DirectSound devices, real callback timing, latency and dropouts is not covered by the automated checks. |
| **ASIO** | Not built, not tested. `-DCHOOM_ENABLE_ASIO=ON` is wired up but needs the Steinberg ASIO SDK (not bundled/redistributable) and a driver. Do not assume ASIO works. |
| **MIDI hardware** | Mapping logic (note/CC/relative jog/learn/profile save-load) is tested with synthetic MIDI messages; behaviour with a specific controller's encoding is untested. |
| **Keyboard on a real desktop** | Shortcut dispatch is unit-tested; Xvfb without a window manager gave the window no key focus, so physical key events were not exercised end-to-end in the Linux environment. |
| **Installer** | The Inno Setup script and CI packaging are written but unbuilt. |

## Not implemented
- **Key-lock / master tempo.** Tempo and pitch are coupled (like a turntable). No time-stretching.
- **Streaming playback.** Tracks are decoded fully into RAM as 32-bit float stereo; tracks over ~1 GB decoded (~45 min at 44.1 kHz) are refused with an error.
- **Continuous phase-lock sync.** SYNC = tempo match + one-shot beat alignment.
- Slip mode, sampler, stems, video, streaming services, cloud sync, track-gain auto-normalisation.
- Quantise affects cue/loop *placement* (and auto-loop snapping); it does not delay hot-cue *triggering* to the next beat.
- Artwork is read from MP3 ID3v2 only (FLAC/OGG artwork not parsed). MP3 tags other than ID3v2.3/2.4 are not read.

## Partial / heuristic
- **BPM / beat grid / downbeat / key analysis** is an original algorithm validated **only on synthetic signals** (8 tempos incl. fractional, offsets recovered to ~2 ms; two synthetic chord progressions for key). Real music has swing, tempo drift, sparse kicks, etc.: expect misses, especially half/double-time ambiguity (results are folded into 75-175 BPM), tracks without a kick, live-played material and variable tempo. Always check the grid; use GRID/nudge/x2 / 2 / TAP tools.
- **Scratch quality** at extreme speeds: playback uses 4-point cubic interpolation without an anti-alias filter, so very fast scratches (>~3x) alias. Click-free jumps use a short cross-fade.
- The limiter adds ~1.5 ms of latency to the master output (recording included).
- Library has no folder watching; imports are explicit (+FILES / +FOLDER / drag-drop).
- Separate cue/master buses need a >=4-output device; otherwise use "split" headphone mode (L = cue, R = master).
- Settings changes made while the settings window is open are applied immediately; there is no "cancel".
