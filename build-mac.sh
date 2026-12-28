#!/bin/bash
# Builds the plugin on this Mac, installs it for Logic, and runs Apple's plug-in check.
# Needs Xcode (or its command line tools), CMake and an internet connection the first time.
set -e
cd "$(dirname "$0")"
command -v cmake >/dev/null || { echo "CMake is missing. Install it, then run this again."; exit 1; }
xcode-select -p >/dev/null 2>&1 || { echo "Xcode or its command line tools are missing."; exit 1; }
BUILD="${TMPDIR:-/tmp}/dino-eq-build"
cmake -S . -B "$BUILD" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD" --config Release --target DinoEQ_AU --parallel
# macOS keeps a list of plug-ins, so ask it to look again.
killall -9 AudioComponentRegistrar 2>/dev/null || true
auval -v aufx Dino Eltn
echo "Done. Quit and reopen Logic, then look under Audio Units > Elijah Tenta > Dino EQ1."
