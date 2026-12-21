# Building CHOOM MIX DECK

## Windows requirements
- Windows 10/11 x64
- Visual Studio 2022 with Desktop development with C++ (MSVC v143)
- CMake 3.22 or later and Git
- JUCE 8.0.9 (CMake fetches it automatically, or use extern/JUCE)
- Optional: Steinberg ASIO SDK (ASIO; not bundled)

## Build the Windows application

Run from a Visual Studio Developer PowerShell or another shell with the MSVC toolchain configured:

~~~powershell
git clone https://github.com/hstarbuck/Choom-mix-deck.git
cd Choom-mix-deck
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe"
~~~

Check the version embedded in the executable:

~~~powershell
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --version
~~~

Run the application self-test (no audio device required):

~~~powershell
& ".\build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe" --selftest
~~~

The Windows CI pipeline additionally runs a real-window UI smoke test, standalone MSVC decoder/policy tests, generated MP3 fixture tests, staged-package launch and relocation checks, then creates and verifies a ZIP package. See .github/workflows/mp3-compat-ci.yml.

## Linux CI scope — standalone tests only

**The current Linux workflow does not build or launch the JUCE desktop application.** It runs the standalone decoder/policy test program in three configurations (plain, ThreadSanitizer, and AddressSanitizer plus UndefinedBehaviorSanitizer), then runs the generated-MP3 fixture suite. This provides useful coverage of decoder policy/scanning and concurrency-related code, but it is not evidence of a Linux GUI build, audio-device integration, or desktop playback.

The Linux CI runner installs g++, python3, and ffmpeg. The workflow's exact commands are in the linux-standalone job of .github/workflows/mp3-compat-ci.yml.

## Audio backends and hardware

The Windows application uses JUCE's WASAPI and DirectSound backends. ASIO is optional and disabled by default; enabling it requires the separate Steinberg ASIO SDK and a compatible driver. ASIO has not been validated in this project. Real audio-device latency, callback behaviour and dropout performance still need broader hardware testing. MIDI mapping logic is covered by synthetic tests, but specific controllers have not all been tested.

## Versioning

The root VERSION file is the single source of truth and currently contains 0.1.2. CMake reads it into PROJECT_VERSION, which is passed to JUCE as the application version. Windows CI validates the file and, for a pushed v* tag, requires an exact vVERSION match before building. The generated Windows ZIP and its checksum filename include the version; BUILD_INFO.txt records the version and source commit. Do not move or reuse a published version tag, or replace the assets of an existing release. Make a new patch/minor/major release according to the compatibility change.

A repository version is not proof that a matching GitHub Release exists. The latest published Windows release is v0.1.2. The v0.1.2 tag points to commit 2d2d05ce3e0776a939a4ba2f19effff9f0af51e6; the later reliability audit merged to main is not included in that fixed release package.

## Package and release status

The CI workflow creates a Windows x64 ZIP containing the application, FFmpeg fallback executable, third-party notices, build information and checksums. The Actions artifact is temporary (14-day retention in the current workflow); a GitHub Release asset is the durable distribution channel. The CI ZIP is not a signed installer. packaging/ChoomMixDeck.iss is a legacy, incomplete Inno Setup draft: it is not used by CI, is not a verified installer build, and does not stage the bundled FFmpeg executable or its third-party notices. Do not use it to produce or distribute a release installer. The latest published distribution is the verified v0.1.2 ZIP from GitHub Releases.

## Data locations

%APPDATA%\CHOOM\ChoomMixDeck\ stores library, analysis cache, cues, crates, mixer/deck/audio settings, MIDI mappings and shortcut settings. Recordings default to Music\CHOOM Recordings.

## Historical build note

An earlier Windows executable was cross-compiled on Linux with MinGW and JUCE 7.0.12. That binary was not run in the original build environment and is obsolete. It is not the current Windows build. The current application is built by MSVC with JUCE 8.0.9 in Windows CI and has been launched and manually tested on Windows 11. See [Known limitations](KNOWN_LIMITATIONS.md) for the current verification record.
