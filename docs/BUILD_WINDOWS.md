# Building on Windows

## Requirements
- Windows 10/11 x64
- Visual Studio 2022 (Desktop development with C++) - MSVC v143
- CMake >= 3.22 (bundled with VS 2022), Git
- JUCE 8.0.9 (fetched automatically by CMake, or clone to `extern/JUCE`)
- Optional: Inno Setup 6 (installer), Steinberg ASIO SDK (ASIO)

## Build
```bat
git clone --depth 1 --branch 8.0.9 https://github.com/juce-framework/JUCE.git extern\JUCE   :: optional; CMake fetches it otherwise
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
build\ChoomMixDeck_artefacts\Release\CHOOM MIX DECK.exe
```
Run the engine self-test (no audio device needed): `"CHOOM MIX DECK.exe" --selftest` (exit code 0 = pass).
Write two demo tracks: `"CHOOM MIX DECK.exe" --make-demo C:\temp\demo`.

## Audio backends
Default: WASAPI (shared/exclusive) and DirectSound via JUCE. For ASIO:
```bat
cmake -S . -B build -DCHOOM_ENABLE_ASIO=ON -DASIO_SDK_DIR=C:\SDKs\ASIOSDK2.3
```
ASIO is untested in this project - verify with your own driver.

## Package
- Zip: copy `CHOOM MIX DECK.exe` + README + docs.
- Installer: `ISCC packaging\ChoomMixDeck.iss /DExeDir="build\ChoomMixDeck_artefacts\Release"`
- CI: `.github/workflows/windows.yml` does build + self-test + zip + installer.

## Data locations
`%APPDATA%\CHOOM\ChoomMixDeck\` : `library.xml` (tracks, analysis cache, cues, crates), `state.xml` (mixer/deck/audio settings), `midi_default.json`, `shortcuts.json`. Recordings default to `Music\CHOOM Recordings`.

## Linux (used for the verification in this repo)
`apt install build-essential cmake ninja-build libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev` then `tests/run_all.sh`.

## Cross-compiling the .exe from Linux (how the shipped executable was built)
`tools/build_windows_mingw.sh` (mingw-w64 + JUCE 7.0.12). Differences from the MSVC build: JUCE 7 instead of JUCE 8 (JUCE 8 needs Direct2D 1.3 headers MinGW lacks and rejects MinGW); GDI rendering; static MinGW runtime so no extra DLLs. The shipped exe was **not executed** (see KNOWN_LIMITATIONS.md).
Verify on Windows: `"CHOOM MIX DECK.exe" --selftest` then read `%TEMP%\choom_selftest_report.txt`.
