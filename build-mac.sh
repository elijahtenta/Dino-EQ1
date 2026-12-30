#!/bin/bash
# Builds the plugin on this Mac, installs it for Logic, and runs Apple's plug-in check.
# Needs Xcode (or its command line tools), CMake and an internet connection the first time.
set -e
cd "$(dirname "$0")"
command -v cmake >/dev/null || { echo "CMake is missing. Install it, then run this again."; exit 1; }
xcode-select -p >/dev/null 2>&1 || { echo "Xcode or its command line tools are missing."; exit 1; }
# A folder of its own for each version, so no setting from an older build is carried over.
VERSION="$(sed -n 's/^project(DinoEQ VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
BUILD="${TMPDIR:-/tmp}/dino-eq-build-$VERSION"
cmake -S . -B "$BUILD" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD" --config Release --target DinoEQ_AU --parallel

PLUGINS="$HOME/Library/Audio/Plug-Ins/Components"
[ -d "$PLUGINS/DINO.component" ] || { echo "The build finished, but DINO.component isn't in $PLUGINS."; exit 1; }

# Version 0.1.0 was called Dino EQ1. It uses the same codes, so only one of the two can be installed.
OLD="$PLUGINS/Dino EQ1.component"
if [ -d "$OLD" ] && [ "$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$OLD/Contents/Info.plist")" = "com.elijahtenta.dinoeq" ]; then
  KEPT="$BUILD/Dino EQ1.component.$(date +%Y%m%d-%H%M%S)"
  mv "$OLD" "$KEPT"
  echo "Took out the old Dino EQ1. It's in $KEPT until the Mac clears its temporary files."
fi

# macOS keeps a list of plug-ins, so ask it to look again.
killall -9 AudioComponentRegistrar 2>/dev/null || true
auval -v aufx Dino Eltn
echo "Done. Quit and reopen Logic, then look under Audio Units > Lighthouse Soundz > DINO."
