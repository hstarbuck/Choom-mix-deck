#!/bin/sh
# Cross-compile the Windows x64 executable from Linux (Ubuntu 24.04) with mingw-w64.
#   apt install g++-mingw-w64-x86-64-posix cmake ninja-build libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev libasound2-dev git
# (the Linux dev packages are needed only because JUCE builds a small native helper tool, "juceaide", during configuration)
# JUCE 7.0.12 is used for this toolchain: JUCE 8 refuses MinGW and requires Direct2D 1.3 headers that MinGW does not have.
set -e
cd "$(dirname "$0")/.."
[ -d extern/JUCE7 ] || git clone --depth 1 --branch 7.0.12 https://github.com/juce-framework/JUCE.git extern/JUCE7
sed -i 's/<Dbghelp.h>/<dbghelp.h>/' extern/JUCE7/modules/juce_core/juce_core.cpp      # the only JUCE source change: header-name case for a case-sensitive filesystem
cmake -S . -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake -DJUCE_DIR="$PWD/extern/JUCE7" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O2 -g0"
cmake --build build-win
echo "Built: build-win/ChoomMixDeck_artefacts/Release/CHOOM MIX DECK.exe"
