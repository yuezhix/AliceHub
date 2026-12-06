#!/usr/bin/env bash
# Build the AliceHub Windows x64 portable package.
#
# Run from an MSYS2 UCRT64 shell (https://www.msys2.org/) at the repository root:
#
#   cmake/windows/build-windows.sh --install-deps      # first time: install toolchain + libraries
#   cmake/windows/build-windows.sh [build-dir] [zip-name]
#
# Output: <build-dir>/AliceHub/ (portable folder) and <zip-name>
# (default: build-windows, AliceHub-windows-x64.zip).
set -euo pipefail

if [ "${1:-}" = "--install-deps" ]; then
  shift
  pacman -S --needed --noconfirm \
    git zip bison flex \
    "${MINGW_PACKAGE_PREFIX}-cc" "${MINGW_PACKAGE_PREFIX}-cmake" "${MINGW_PACKAGE_PREFIX}-ninja" \
    "${MINGW_PACKAGE_PREFIX}-pkgconf" "${MINGW_PACKAGE_PREFIX}-python" "${MINGW_PACKAGE_PREFIX}-python-pillow" \
    "${MINGW_PACKAGE_PREFIX}-SDL2" "${MINGW_PACKAGE_PREFIX}-freetype" "${MINGW_PACKAGE_PREFIX}-libpng" \
    "${MINGW_PACKAGE_PREFIX}-libjpeg-turbo" "${MINGW_PACKAGE_PREFIX}-libwebp" "${MINGW_PACKAGE_PREFIX}-zlib" \
    "${MINGW_PACKAGE_PREFIX}-bzip2" "${MINGW_PACKAGE_PREFIX}-xz" "${MINGW_PACKAGE_PREFIX}-zstd" \
    "${MINGW_PACKAGE_PREFIX}-libffi" "${MINGW_PACKAGE_PREFIX}-libsndfile" "${MINGW_PACKAGE_PREFIX}-glew" \
    "${MINGW_PACKAGE_PREFIX}-cglm" "${MINGW_PACKAGE_PREFIX}-ntldd"
  [ $# -eq 0 ] && exit 0
fi

if [ -z "${MSYSTEM_PREFIX:-}" ]; then
  echo "error: run this script from an MSYS2 UCRT64 (or MINGW64) shell" >&2
  exit 1
fi

BUILD_DIR="${1:-build-windows}"
ZIP_NAME="${2:-AliceHub-windows-x64.zip}"
REPO_ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$REPO_ROOT"

cmake -G Ninja -S cmake/windows -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release ${ALICEHUB_CMAKE_ARGS:-}
cmake --build "$BUILD_DIR" --parallel

"$REPO_ROOT/cmake/windows/bundle-dlls.sh" "$BUILD_DIR/AliceHub"

rm -f "$ZIP_NAME"
(cd "$BUILD_DIR" && zip -qr9 "$REPO_ROOT/$ZIP_NAME" AliceHub)
echo "Packaged $ZIP_NAME"
