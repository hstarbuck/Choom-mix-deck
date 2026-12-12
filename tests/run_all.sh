#!/bin/sh
# Linux verification: build, headless engine self-test, end-to-end UI test under Xvfb.
set -e
cd "$(dirname "$0")/.."
cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux
EXE="build-linux/ChoomMixDeck_artefacts/Release/CHOOM MIX DECK"
"$EXE" --selftest
"$EXE" --make-demo /tmp/choom_demo
python3 tests/ui_smoke.py "$PWD/$EXE" /tmp/choom_demo     # needs: xvfb xdotool imagemagick
