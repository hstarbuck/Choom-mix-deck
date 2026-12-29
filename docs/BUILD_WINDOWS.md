# Building CHOOM MIX DECK

This document describes the current Windows source build and the actual CI/release distribution path. The supported end-user distribution is the published Windows x64 ZIP; the repository does not publish a signed installer.

## Windows requirements

- Windows 10/11 x64
- Visual Studio 2022 with **Desktop development with C++** (MSVC v143)
- CMake 3.22 or later and Git
- JUCE 8.0.9 (CMake fetches it automatically, or use a local `extern/JUCE` checkout)
- Optional: Steinberg ASIO SDK (ASIO is not bundled and is disabled by default)

## Build the Windows application

Run from a Visual Studio Developer PowerShell or another terminal with the MSVC toolchain configured:

~~~powershell
git clone https://github.com/hstarbuck/Choom-mix-deck.git
cd Choom-mix-deck
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe"
~~~

Check the embedded version and run the headless application self-test (no audio device required):

~~~powershell
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --version
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --selftest
~~~

The generated executable is a development build. It is not the same as the verified release ZIP, which also includes the runtime dependencies, FFmpeg fallback executable, licence notices and build information.

## Current release

The current source version and latest published regular release are both 0.1.8: [CHOOM MIX DECK v0.1.8](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.8), published 29 December 2026.

- Asset: [CHOOM-MIX-DECK-Windows-x64-v0.1.8.zip](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.8/CHOOM-MIX-DECK-Windows-x64-v0.1.8.zip)
- Size: 45,752,058 bytes
- SHA-256: `ca4c2bb1762b8bbbbd4a9212d89f3c43ab3c7e53f211c10f91da940882447cca`
- Checksum sidecar: [download .sha256](https://github.com/hstarbuck/Choom-mix-deck/releases/download/v0.1.8/CHOOM-MIX-DECK-Windows-x64-v0.1.8.zip.sha256)
- Release workflow: [run #52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598), completed successfully.
- Tag target: [c03421f](https://github.com/hstarbuck/Choom-mix-deck/commit/c03421f65c97db11197e5fb74b56d301e71e38f5).

The release is a ZIP package, not a signed installer. Extract the complete ZIP and run `CHOOM MIX DECK.exe` from the extracted folder. Keep the bundled files together.

## CI verification scope

The Windows job:

- Configures and builds the JUCE desktop application using MSVC.
- Checks the canonical version and validates the bundled FFmpeg executable.
- Runs the application self-test and real-window UI smoke test.
- Runs standalone MSVC decoder/policy tests and generated MP3 fixture tests.
- Stages the package, checks dependencies, launches it, tests relocation and verifies the ZIP/checksum before release publication.

The Linux job does **not** build or launch the JUCE desktop application. It runs standalone decoder/policy tests in plain, ThreadSanitizer and AddressSanitizer/UndefinedBehaviorSanitizer configurations, followed by generated-MP3 fixture tests.

A UI smoke test checks that the application window/component tree can launch; it is not a mouse-driven end-to-end test and does not verify physical audio, speaker wiring, MIDI devices or long-duration playback. CI evidence applies to the exact commit tested.

## Audio backends and hardware

The Windows application uses JUCE's WASAPI and DirectSound backends. ASIO is optional and disabled by default; enabling it requires the separate Steinberg ASIO SDK and a compatible driver. ASIO has not been validated in this project. Real audio-device latency, callback behaviour and dropout performance require broader hardware testing. MIDI mapping logic has synthetic coverage, but individual controller encodings and device behaviour have not all been tested.

## Versioning and release integrity

See [MAINTAINER_GUIDE.md](MAINTAINER_GUIDE.md) for the release checklist, metadata definitions, provenance rules and repository administration snapshot.

The root `VERSION` file is the canonical source and currently contains `0.1.8`. CMake passes it into the native application's version metadata. The v0.1.8 release workflow validated the matching version, built and tested the application, and published the versioned ZIP. The generated ZIP and checksum filenames include the version; `BUILD_INFO.txt` records the version and source commit.

Published tags and release assets are fixed snapshots. Do not move a published tag or replace an existing release asset. A correction requires a new version and release. A repository version number alone is not proof of publication; confirm the matching GitHub Release and uploaded assets.

## Package contents and licensing

The release ZIP contains the application, required runtime files, FFmpeg fallback executable, third-party notices and build information. The Actions workflow artifact is temporary; the GitHub Release asset is the durable distribution channel.

The bundled FFmpeg 9.1 build uses GPLv3-enabled configuration. Its licence and notices are included under `licenses/ffmpeg/` and `THIRD_PARTY_NOTICES.txt` in the package. CHOOM's own project code remains under the MIT licence; third-party components retain their separate terms.

`packaging/ChoomMixDeck.iss` is a legacy Inno Setup draft. It is not used by CI, is not a verified installer and does not stage all release dependencies/notices. Do not use it to create or distribute an installer.

## Data locations

`%APPDATA%\CHOOM\ChoomMixDeck\` stores the library, analysis cache, cues, crates, mixer/deck/audio settings, MIDI mappings and shortcut settings. Recordings default to `Music\CHOOM Recordings`.

## Historical build note

An earlier Windows executable was cross-compiled on Linux with MinGW and JUCE 7.0.12. That binary was not run in its original build environment and is obsolete. The current Windows application is built by MSVC with JUCE 8.0.9 in Windows CI and has been launched and manually tested on Windows 11.
