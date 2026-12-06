#!/usr/bin/env bash
# Copy every MSYS2-provided DLL the AliceHub executables need next to them,
# so the package runs on a plain Windows install.
# Usage (MSYS2 UCRT64 shell, needs ntldd): bundle-dlls.sh <package-dir>
set -euo pipefail

PKG="${1:?usage: bundle-dlls.sh <package-dir>}"
PREFIX="${MSYSTEM_PREFIX:?run from an MSYS2 UCRT64/MINGW64 shell}"
PREFIX_BIN="$(cygpath -u "$PREFIX")/bin"

# ntldd -R prints "name.dll => C:\msys64\ucrt64\bin\name.dll (0x...)" for every
# transitive import; system DLLs resolve to C:\Windows and are skipped.
list_deps() {
  ntldd -R "$@" 2>/dev/null | awk '$2 == "=>" && $3 != "not" {print $3}' | while read -r dep; do
    cygpath -u "$dep"
  done | sort -u
}

shopt -s nullglob
for pass in 1 2 3 4; do
  copied=0
  while read -r dep; do
    case "$dep" in
      "$PREFIX_BIN"/*)
        name="$(basename "$dep")"
        if [ ! -f "$PKG/$name" ]; then
          cp "$dep" "$PKG/$name"
          echo "  + $name"
          copied=1
        fi
        ;;
    esac
  done < <(list_deps "$PKG"/*.exe "$PKG"/*.dll)
  [ "$copied" = 0 ] && break
done

# MSYS2's SDL2 is sdl2-compat, which loads SDL3.dll at run time (not an import).
if [ -f "$PKG/SDL2.dll" ] && [ -f "$PREFIX_BIN/SDL3.dll" ] && [ ! -f "$PKG/SDL3.dll" ]; then
  cp "$PREFIX_BIN/SDL3.dll" "$PKG/SDL3.dll"
  echo "  + SDL3.dll (sdl2-compat backend)"
fi
if [ -f "$PREFIX_BIN/SDL3.dll" ] && [ ! -f "$PKG/SDL3.dll" ] && grep -aq "sdl2-compat" "$PKG"/xsystem35.exe 2>/dev/null; then
  cp "$PREFIX_BIN/SDL3.dll" "$PKG/SDL3.dll"
  echo "  + SDL3.dll (statically linked sdl2-compat)"
fi

# Fail if a direct import of a packaged file cannot be found. (Recursing into
# System32 lists optional OS-internal DLLs that are legitimately absent.)
if ntldd "$PKG"/*.exe "$PKG"/*.dll 2>/dev/null | grep -i "not found" | grep -viE "^[[:space:]]*(api|ext)-ms-"; then
  echo "error: unresolved DLL imports (see above)" >&2
  exit 1
fi
echo "Bundled DLLs:"
ls -1 "$PKG"/*.dll
