#!/usr/bin/env bash
# Copy the Homebrew dylibs the AliceHub executables need into
# AliceHub.app/Contents/Frameworks, point the executables at them, and sign
# the bundle ad hoc (required on Apple silicon after editing load commands).
# Usage: bundle-dylibs.sh <AliceHub.app>   (needs: brew install dylibbundler)
set -euo pipefail

APP="${1:?usage: bundle-dylibs.sh <AliceHub.app>}"
BIN="$APP/Contents/MacOS"
FW="$APP/Contents/Frameworks"
mkdir -p "$FW"

args=()
for exe in "$BIN"/*; do
  [ -f "$exe" ] && args+=(-x "$exe")
done
# -b bundle, -cd create the folder, -of overwrite, -p the install name prefix
# relative to each executable.
dylibbundler -b -cd -of -ns "${args[@]}" -d "$FW" -p "@executable_path/../Frameworks/"

# Nothing may still point into Homebrew.
leaks=0
for f in "$BIN"/* "$FW"/*.dylib; do
  if otool -L "$f" | tail -n +2 | grep -E "/(opt/homebrew|usr/local)/" ; then
    echo "error: $f still links a Homebrew path" >&2
    leaks=1
  fi
done
[ "$leaks" = 0 ]

codesign --force --deep --sign - "$APP"
codesign --verify --deep --strict "$APP"
echo "Bundled $(ls "$FW" | wc -l | tr -d ' ') dylibs into $FW"
