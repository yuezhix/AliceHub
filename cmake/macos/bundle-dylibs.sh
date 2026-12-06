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

# Homebrew's sdl2 is sdl2-compat, which dlopen()s SDL3 at run time, so
# dylibbundler cannot see it. sdl2-compat looks for @loader_path/libSDL3.dylib
# first: put SDL3 next to libSDL2 in Frameworks and bundle its own deps.
if strings "$FW"/libSDL2*.dylib 2>/dev/null | grep -q "libSDL3.dylib"; then
  sdl3="$(brew --prefix sdl3)/lib/libSDL3.0.dylib"
  install -m 0755 "$sdl3" "$FW/libSDL3.dylib"
  install_name_tool -id "@executable_path/../Frameworks/libSDL3.dylib" "$FW/libSDL3.dylib"
  dylibbundler -b -of -ns -x "$FW/libSDL3.dylib" -d "$FW" -p "@executable_path/../Frameworks/"
fi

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
