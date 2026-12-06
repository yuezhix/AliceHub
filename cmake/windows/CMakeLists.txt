cmake_minimum_required(VERSION 3.18)

if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

# AliceHub for Windows (x86_64, MinGW-w64 / MSYS2 UCRT64).
#
# The Windows desktop port reuses the Linux desktop code paths (ALICEHUB_LINUX
# selects the "SDL2 desktop" flavour of the Hub and of the three engines) and
# adds ALICEHUB_WINDOWS / _WIN32 specific pieces where POSIX is not available
# (platform_windows.c, process launching, UTF-8 manifest, desktop OpenGL).
project(AliceHubWindows LANGUAGES C CXX)

if(NOT WIN32)
  message(FATAL_ERROR "cmake/windows must be configured for a Windows target "
    "(MSYS2 UCRT64/MINGW64 shell, or a MinGW-w64 cross toolchain file)")
endif()

enable_language(RC)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(FetchContent)
# Prefer the MSYS2 Python (which has Pillow) over a Windows-registered Python.
set(Python3_FIND_REGISTRY NEVER)
set(Python3_FIND_STRATEGY LOCATION)
if(DEFINED ENV{MSYSTEM_PREFIX} AND NOT Python3_EXECUTABLE)
  file(TO_CMAKE_PATH "$ENV{MSYSTEM_PREFIX}" _msys_prefix)
  if(EXISTS "${_msys_prefix}/bin/python3.exe")
    set(Python3_EXECUTABLE "${_msys_prefix}/bin/python3.exe" CACHE FILEPATH "Python 3 interpreter")
  elseif(EXISTS "${_msys_prefix}/bin/python.exe")
    set(Python3_EXECUTABLE "${_msys_prefix}/bin/python.exe" CACHE FILEPATH "Python 3 interpreter")
  endif()
endif()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
message(STATUS "Python 3 interpreter: ${Python3_EXECUTABLE}")

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

option(ALICEHUB_WINDOWS_BUILD_SYSTEM3 "Build the bundled system3-sdl2 engine" ON)
option(ALICEHUB_WINDOWS_STATIC_RUNTIME "Link libgcc/libstdc++ statically" ON)

add_compile_options(-ffunction-sections -fdata-sections)
add_link_options(-Wl,--gc-sections $<$<CONFIG:Release,MinSizeRel>:-s>)
if(ALICEHUB_WINDOWS_STATIC_RUNTIME)
  add_link_options(-static-libgcc -static-libstdc++)
endif()
# Windows 10+ APIs; UTF-8 code page is enabled per executable via the manifest.
add_compile_definitions(
  ALICEHUB_WINDOWS
  ALICEHUB_DESKTOP_UI
  _WIN32_WINNT=0x0A00
  WINVER=0x0A00
  __USE_MINGW_ANSI_STDIO=1)

# Flag consumed by hub, xsystem4, xsystem35, and system3 subprojects: selects the
# SDL2 desktop flavour shared with the Linux AppImage build.
set(ALICEHUB_LINUX ON CACHE BOOL "Build AliceHub desktop (Linux/Windows) flavour" FORCE)
set(ALICEHUB_WINDOWS ON CACHE BOOL "Build AliceHub and bundled engines for Windows" FORCE)
set(XSYSTEM35_SDL_VERSION "2" CACHE STRING "SDL major version (2 or 3)" FORCE)
set(ENABLE_DEBUGGER OFF CACHE BOOL "Disable xsystem35 built-in debugger" FORCE)
set(ENABLE_PORTMIDI OFF CACHE BOOL "xsystem35 uses TinySoundFont on AliceHub" FORCE)
set(CGLM_SHARED OFF CACHE BOOL "Build cglm as a static library" FORCE)
set(CGLM_STATIC ON CACHE BOOL "Build cglm as a static library" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build fetched third-party dependencies statically" FORCE)
# xsystem35 links its dependencies statically on Windows (-static); make every
# find_package(ZLIB) agree so libz.a and libz.dll.a are never mixed.
set(ZLIB_USE_STATIC_LIBS ON)

set(ALICEHUB_APP_VERSION "" CACHE STRING "AliceHub application version string")
if(NOT ALICEHUB_APP_VERSION)
  execute_process(
    COMMAND git describe --tags --always
    WORKING_DIRECTORY "${REPO_ROOT}"
    RESULT_VARIABLE _alicehub_git_rc
    OUTPUT_VARIABLE _alicehub_git_ver
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
  if(_alicehub_git_rc EQUAL 0 AND _alicehub_git_ver)
    set(ALICEHUB_APP_VERSION "${_alicehub_git_ver}" CACHE STRING "AliceHub application version string" FORCE)
  else()
    set(ALICEHUB_APP_VERSION "dev" CACHE STRING "AliceHub application version string" FORCE)
  endif()
endif()
message(STATUS "AliceHub Windows version: ${ALICEHUB_APP_VERSION}")

# Application manifest (UTF-8 active code page, long paths, per-monitor DPI,
# common controls v6) and icon, linked into every executable.
set(ALICEHUB_WINDOWS_ICON "${CMAKE_BINARY_DIR}/alicehub.ico")
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/make_ico.py"
    "${REPO_ROOT}/project/app/src/main/res/mipmap-xxxhdpi/ic_launcher.png" "${ALICEHUB_WINDOWS_ICON}"
  RESULT_VARIABLE _ico_rc)
if(NOT _ico_rc EQUAL 0)
  message(FATAL_ERROR "Failed to generate alicehub.ico (Python 3 with Pillow is required)")
endif()
configure_file("${CMAKE_CURRENT_LIST_DIR}/alicehub.manifest" "${CMAKE_BINARY_DIR}/alicehub.manifest" COPYONLY)
configure_file("${CMAKE_CURRENT_LIST_DIR}/alicehub.rc.in" "${CMAKE_BINARY_DIR}/alicehub.rc" @ONLY)
set(ALICEHUB_WINDOWS_RC "${CMAKE_BINARY_DIR}/alicehub.rc" CACHE INTERNAL "")

# ---------------------------------------------------------------------------
# Minimal static third-party dependencies (same set as the Linux AppImage):
#   - libarchive (zip/7z/rar/rar5 with zlib + lzma + bz2 + zstd)
#   - SDL2_mixer (wav + minimp3 + stb_vorbis + dr_flac)
#   - HTTP/HTTPS-only libcurl using Windows Schannel (system certificate store)
# ---------------------------------------------------------------------------

# 1. libarchive
set(ENABLE_LIBXML2 OFF CACHE BOOL "" FORCE)
set(ENABLE_OPENSSL OFF CACHE BOOL "" FORCE)
set(ENABLE_EXPAT OFF CACHE BOOL "" FORCE)
set(ENABLE_CNG OFF CACHE BOOL "" FORCE)
set(ENABLE_NETTLE OFF CACHE BOOL "" FORCE)
set(ENABLE_MBEDTLS OFF CACHE BOOL "" FORCE)
set(ENABLE_LIBB2 OFF CACHE BOOL "" FORCE)
set(ENABLE_BZip2 ON CACHE BOOL "" FORCE)
set(ENABLE_LZ4 OFF CACHE BOOL "" FORCE)
set(ENABLE_LZO OFF CACHE BOOL "" FORCE)
set(ENABLE_ZSTD ON CACHE BOOL "" FORCE)
set(ENABLE_PCREPOSIX OFF CACHE BOOL "" FORCE)
set(ENABLE_PCRE2POSIX OFF CACHE BOOL "" FORCE)
set(ENABLE_CAT OFF CACHE BOOL "" FORCE)
set(ENABLE_CPIO OFF CACHE BOOL "" FORCE)
set(ENABLE_TAR OFF CACHE BOOL "" FORCE)
set(ENABLE_UNZIP OFF CACHE BOOL "" FORCE)
set(ENABLE_TEST OFF CACHE BOOL "" FORCE)
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(ENABLE_ACL OFF CACHE BOOL "" FORCE)
set(ENABLE_XATTR OFF CACHE BOOL "" FORCE)
set(ENABLE_ICONV OFF CACHE BOOL "" FORCE)
set(ENABLE_ZLIB ON CACHE BOOL "" FORCE)
set(ENABLE_LZMA ON CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  alicehub_libarchive
  URL https://github.com/libarchive/libarchive/releases/download/v3.8.11/libarchive-3.8.11.tar.xz
  URL_HASH SHA256=a3dc0872b1b39da34dc18ef1b944f0f11ffd37425d70ae04be679279f1cf43d2
)
FetchContent_MakeAvailable(alicehub_libarchive)
set(ALICEHUB_LIBARCHIVE_LICENSE_FILE "${alicehub_libarchive_SOURCE_DIR}/COPYING" CACHE FILEPATH "" FORCE)
add_library(alicehub_libarchive_iface INTERFACE)
target_link_libraries(alicehub_libarchive_iface INTERFACE archive_static)
target_include_directories(alicehub_libarchive_iface INTERFACE "${alicehub_libarchive_SOURCE_DIR}/libarchive")
target_compile_definitions(alicehub_libarchive_iface INTERFACE LIBARCHIVE_STATIC)
add_library(LibArchive::LibArchive ALIAS alicehub_libarchive_iface)

# 2. SDL2 (shared SDL2.dll) and a minimal static SDL2_mixer
find_package(SDL2 REQUIRED)
if(NOT TARGET SDL2::SDL2 AND TARGET SDL2::SDL2-shared)
  add_library(SDL2::SDL2 ALIAS SDL2::SDL2-shared)
endif()
set(SDL2MIXER_VENDORED OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_DEPS_SHARED OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_SAMPLES OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_FLAC ON CACHE BOOL "" FORCE)
set(SDL2MIXER_FLAC_DRFLAC ON CACHE BOOL "" FORCE)
set(SDL2MIXER_FLAC_LIBFLAC OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_GME OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_MOD OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_MIDI OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_OPUS OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_WAVPACK OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_MP3 ON CACHE BOOL "" FORCE)
set(SDL2MIXER_MP3_MINIMP3 ON CACHE BOOL "" FORCE)
set(SDL2MIXER_MP3_MPG123 OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_VORBIS "STB" CACHE STRING "" FORCE)
FetchContent_Declare(
  alicehub_sdl2_mixer
  URL https://github.com/libsdl-org/SDL_mixer/releases/download/release-2.8.1/SDL2_mixer-2.8.1.tar.gz
  URL_HASH SHA1=b38a337de10b04c51053ca0d17b57c31f5dcdd96
)
FetchContent_MakeAvailable(alicehub_sdl2_mixer)
set(ALICEHUB_SDL2_MIXER_LICENSE_FILE "${alicehub_sdl2_mixer_SOURCE_DIR}/LICENSE.txt" CACHE FILEPATH "" FORCE)
set(ALICEHUB_MINIMP3_LICENSE_FILE "${alicehub_sdl2_mixer_SOURCE_DIR}/src/codecs/minimp3/LICENSE" CACHE FILEPATH "" FORCE)
set(ALICEHUB_DR_FLAC_LICENSE_FILE "${alicehub_sdl2_mixer_SOURCE_DIR}/src/codecs/dr_libs/LICENSE" CACHE FILEPATH "" FORCE)
get_target_property(_sdl2_mixer_iface_libs SDL2_mixer INTERFACE_LINK_LIBRARIES)
if(_sdl2_mixer_iface_libs)
  string(REPLACE "SDL2::SDL2-static" "SDL2::SDL2" _sdl2_mixer_iface_libs "${_sdl2_mixer_iface_libs}")
  set_target_properties(SDL2_mixer PROPERTIES INTERFACE_LINK_LIBRARIES "${_sdl2_mixer_iface_libs}")
endif()
add_library(sdl_mixer INTERFACE)
target_link_libraries(sdl_mixer INTERFACE SDL2_mixer::SDL2_mixer-static)
target_include_directories(sdl_mixer INTERFACE "${alicehub_sdl2_mixer_SOURCE_DIR}/include")
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/pkgconfig")
file(WRITE "${CMAKE_BINARY_DIR}/pkgconfig/SDL2_mixer.pc"
  "Name: SDL2_mixer\n"
  "Description: Minimal static SDL2_mixer for AliceHub Windows\n"
  "Version: 2.8.1\n"
  "Cflags: -I${alicehub_sdl2_mixer_SOURCE_DIR}/include\n")
if(DEFINED ENV{PKG_CONFIG_PATH} AND NOT "$ENV{PKG_CONFIG_PATH}" STREQUAL "")
  if(CMAKE_HOST_WIN32)
    set(ENV{PKG_CONFIG_PATH} "${CMAKE_BINARY_DIR}/pkgconfig;$ENV{PKG_CONFIG_PATH}")
  else()
    set(ENV{PKG_CONFIG_PATH} "${CMAKE_BINARY_DIR}/pkgconfig:$ENV{PKG_CONFIG_PATH}")
  endif()
else()
  set(ENV{PKG_CONFIG_PATH} "${CMAKE_BINARY_DIR}/pkgconfig")
endif()

# 3. HTTPS-only static libcurl with Schannel (uses the Windows certificate store)
set(BUILD_CURL_EXE OFF CACHE BOOL "" FORCE)
set(BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)
set(BUILD_LIBCURL_DOCS OFF CACHE BOOL "" FORCE)
set(BUILD_MISC_DOCS OFF CACHE BOOL "" FORCE)
set(ENABLE_CURL_MANUAL OFF CACHE BOOL "" FORCE)
set(CURL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
set(CURL_ENABLE_EXPORT_TARGET OFF CACHE BOOL "" FORCE)
set(CURL_DISABLE_WEBSOCKETS ON CACHE BOOL "" FORCE)
set(CURL_DISABLE_NTLM ON CACHE BOOL "" FORCE)
set(CURL_USE_PKGCONFIG OFF CACHE BOOL "" FORCE)
set(HTTP_ONLY ON CACHE BOOL "" FORCE)
set(CURL_USE_SCHANNEL ON CACHE BOOL "" FORCE)
set(CURL_USE_MBEDTLS OFF CACHE BOOL "" FORCE)
set(CURL_USE_OPENSSL OFF CACHE BOOL "" FORCE)
set(CURL_USE_GNUTLS OFF CACHE BOOL "" FORCE)
set(CURL_USE_WOLFSSL OFF CACHE BOOL "" FORCE)
set(USE_LIBIDN2 OFF CACHE BOOL "" FORCE)
set(USE_WIN32_IDN OFF CACHE BOOL "" FORCE)
set(CURL_USE_LIBPSL OFF CACHE BOOL "" FORCE)
set(USE_NGHTTP2 OFF CACHE BOOL "" FORCE)
set(CURL_BROTLI OFF CACHE BOOL "" FORCE)
set(CURL_ZSTD OFF CACHE BOOL "" FORCE)
set(CURL_USE_GSSAPI OFF CACHE BOOL "" FORCE)
set(CURL_USE_LIBSSH OFF CACHE BOOL "" FORCE)
set(CURL_USE_LIBSSH2 OFF CACHE BOOL "" FORCE)
set(ENABLE_ARES OFF CACHE BOOL "" FORCE)
set(ENABLE_UNICODE OFF CACHE BOOL "" FORCE)
set(CURL_DISABLE_LDAP ON CACHE BOOL "" FORCE)
set(CURL_DISABLE_LDAPS ON CACHE BOOL "" FORCE)
set(CURL_ZLIB ON CACHE BOOL "" FORCE)
FetchContent_Declare(
  alicehub_curl
  URL https://github.com/curl/curl/releases/download/curl-8_13_0/curl-8.13.0.tar.xz
  URL_HASH SHA256=4a093979a3c2d02de2fbc00549a32771007f2e78032c6faa5ecd2f7a9e152025
)
FetchContent_MakeAvailable(alicehub_curl)
set(ALICEHUB_CURL_LICENSE_FILE "${alicehub_curl_SOURCE_DIR}/COPYING" CACHE FILEPATH "" FORCE)

# 4. A minimal static FreeType for the Hub, xsystem4 and system3. MSYS2's
#    libfreetype-6.dll pulls in harfbuzz, glib, pcre2, graphite2, brotli, iconv,
#    intl and libstdc++ (about ten DLLs that every process start has to load);
#    the engines only need plain TrueType/OpenType rendering.
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_ENABLE_ERROR_STRINGS OFF CACHE BOOL "" FORCE)
set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
FetchContent_Declare(
  alicehub_freetype
  URL https://downloads.sourceforge.net/project/freetype/freetype2/2.14.3/freetype-2.14.3.tar.gz
      https://download.savannah.gnu.org/releases/freetype/freetype-2.14.3.tar.gz
  URL_HASH SHA256=e61b31ab26358b946e767ed7eb7f4bb2e507da1cfefeb7a8861ace7fd5c899a1
)
FetchContent_MakeAvailable(alicehub_freetype)
add_library(Freetype::Freetype ALIAS freetype)

# Build AliceHub launcher and the bundled AliceSoft engines.
set(ALICEHUB_ENGINE_TARGETS AliceHub xsystem4 xsystem35)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../switch/hub" hub)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../xsystem4" xsystem4)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../xsystem35" xsystem35)
if(ALICEHUB_WINDOWS_BUILD_SYSTEM3)
  add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../system3" system3)
  list(APPEND ALICEHUB_ENGINE_TARGETS system3)
endif()

foreach(_exe IN LISTS ALICEHUB_ENGINE_TARGETS)
  # main() is renamed to SDL_main by SDL.h; SDL2main provides WinMain and
  # passes UTF-8 converted arguments.
  if(TARGET SDL2::SDL2main)
    target_link_libraries(${_exe} PRIVATE SDL2::SDL2main SDL2::SDL2)
  endif()
  # xsystem35 ships its own resources (UTF-8 manifest, icon, menu, fonts).
  if(_exe STREQUAL "xsystem35")
    continue()
  endif()
  target_sources(${_exe} PRIVATE "${ALICEHUB_WINDOWS_RC}")
  set_source_files_properties("${ALICEHUB_WINDOWS_RC}" PROPERTIES
    OBJECT_DEPENDS "${CMAKE_BINARY_DIR}/alicehub.manifest;${ALICEHUB_WINDOWS_ICON}")
endforeach()
# The Hub is a GUI application (no console window). Engines keep their console
# subsystem off as well; logs go to the Hub-provided error file.
set_target_properties(${ALICEHUB_ENGINE_TARGETS} PROPERTIES WIN32_EXECUTABLE ON)

if(ALICEHUB_WINDOWS_BUILD_SYSTEM3)
  FetchContent_GetProperties(system3_source SOURCE_DIR SYSTEM3_SOURCE_DIR)
  if(NOT SYSTEM3_SOURCE_DIR)
    get_directory_property(SYSTEM3_SOURCE_DIR
      DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../system3"
      DEFINITION system3_source_SOURCE_DIR)
  endif()
  if(NOT SYSTEM3_SOURCE_DIR OR NOT EXISTS "${SYSTEM3_SOURCE_DIR}/resources")
    message(FATAL_ERROR "Could not locate system3_source resources directory (got '${SYSTEM3_SOURCE_DIR}')")
  endif()
endif()

# Generate catalog artwork using the shared Switch/Hub artwork packager.
set(ANDROID_MAIN_DIR "${REPO_ROOT}/project/app/src/main")
set(ARTWORK_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/../switch/generate_artwork.py")
set(ARTWORK_OUT_DIR "${CMAKE_BINARY_DIR}/generated-artwork")
set(ARTWORK_STAMP "${ARTWORK_OUT_DIR}/artwork_index.inc")

file(GLOB _artwork_icons CONFIGURE_DEPENDS
  "${ANDROID_MAIN_DIR}/res/drawable-nodpi/ic_game_*.webp"
  "${ANDROID_MAIN_DIR}/res/drawable-nodpi/ic_game_*.png")
file(GLOB _artwork_strings CONFIGURE_DEPENDS "${ANDROID_MAIN_DIR}/res/values*/strings.xml")

add_custom_command(
  OUTPUT "${ARTWORK_STAMP}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${ARTWORK_OUT_DIR}"
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${ARTWORK_OUT_DIR}/artwork"
  COMMAND "${Python3_EXECUTABLE}" "${ARTWORK_SCRIPT}"
    "${ANDROID_MAIN_DIR}"
    "${ARTWORK_OUT_DIR}"
    "${ARTWORK_OUT_DIR}"
  DEPENDS
    "${ARTWORK_SCRIPT}"
    "${ANDROID_MAIN_DIR}/java/io/github/kichikuou/xsystem4/GameCatalog.kt"
    "${ANDROID_MAIN_DIR}/java/io/github/kichikuou/xsystem4/OnlineInstaller.kt"
    ${_artwork_icons}
    ${_artwork_strings}
  COMMENT "Generating AliceHub catalog artwork for the Windows package"
  VERBATIM)
add_custom_target(alicehub_windows_artwork DEPENDS "${ARTWORK_STAMP}")

# Open-source license texts (same set the Hub's support screen lists).
include("${REPO_ROOT}/cmake/Licenses.cmake")
set(STAGED_SUPPORT_DIR "${CMAKE_BINARY_DIR}/staged-support")
file(REMOVE_RECURSE "${STAGED_SUPPORT_DIR}")
alicehub_stage_common_repo_licenses("${REPO_ROOT}" "${STAGED_SUPPORT_DIR}" _windows_common_licenses)

FetchContent_GetProperties(cglm SOURCE_DIR CGLM_SOURCE_DIR)
if(NOT CGLM_SOURCE_DIR)
  get_directory_property(CGLM_SOURCE_DIR
    DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../../xsystem4"
    DEFINITION cglm_SOURCE_DIR)
endif()

set(_tp "${REPO_ROOT}/licenses/third_party")
if(ALICEHUB_WINDOWS_BUILD_SYSTEM3)
  set(_sys3_lic_dir "${CMAKE_BINARY_DIR}/system3/licenses")
  foreach(_pair
      "system3-sdl2.txt;${_sys3_lic_dir}/system3-sdl2"
      "ymfm.txt;${_sys3_lic_dir}/ymfm"
      "SDL2_ttf.txt;${_sys3_lic_dir}/SDL2_ttf"
      "dr_mp3.txt;${_sys3_lic_dir}/dr_mp3"
      "stb_vorbis.txt;${_sys3_lic_dir}/stb_vorbis")
    list(GET _pair 0 _dst_name)
    list(GET _pair 1 _src_path)
    if(NOT EXISTS "${_src_path}")
      message(FATAL_ERROR "Missing fetched license file for Windows package: '${_src_path}'")
    endif()
    configure_file("${_src_path}" "${STAGED_SUPPORT_DIR}/${_dst_name}" COPYONLY)
  endforeach()
endif()

# MSYS2 installs package licenses under <prefix>/share/licenses/<package>.
get_filename_component(_mingw_prefix "${CMAKE_C_COMPILER}" DIRECTORY)
get_filename_component(_mingw_prefix "${_mingw_prefix}" DIRECTORY)
set(_ml "${_mingw_prefix}/share/licenses")
foreach(_spec
    "SDL.txt|${_tp}/SDL.txt|${_ml}/SDL2/LICENSE*"
    "SDL2_mixer.txt|${_tp}/SDL2_mixer.txt|${ALICEHUB_SDL2_MIXER_LICENSE_FILE}"
    "minimp3.txt|${_tp}/minimp3.txt|${ALICEHUB_MINIMP3_LICENSE_FILE}"
    "dr_flac.txt|${_tp}/dr_flac.txt|${ALICEHUB_DR_FLAC_LICENSE_FILE}"
    "cglm.txt|${_tp}/cglm.txt|${CGLM_SOURCE_DIR}/LICENSE|${_ml}/cglm/LICENSE*"
    "freetype.txt|${_tp}/freetype.txt|${_ml}/freetype/LICENSE*"
    "libarchive.txt|${_tp}/libarchive.txt|${ALICEHUB_LIBARCHIVE_LICENSE_FILE}"
    "xz.txt|${_tp}/xz.txt|${_ml}/xz/COPYING*"
    "zlib.txt|${_tp}/zlib.txt|${_ml}/zlib/LICENSE*"
    "bzip2.txt|${_tp}/bzip2.txt|${_ml}/bzip2/LICENSE*"
    "zstd.txt|${_tp}/zstd.txt|${_ml}/zstd/LICENSE*"
    "curl.txt|${_tp}/curl.txt|${ALICEHUB_CURL_LICENSE_FILE}"
    "libffi.txt|${_tp}/libffi.txt|${_ml}/libffi/LICENSE*"
    "libjpeg-turbo.txt|${_tp}/libjpeg-turbo.txt|${_ml}/libjpeg-turbo/LICENSE*"
    "libogg.txt|${_tp}/libogg.txt|${_ml}/libogg/COPYING*"
    "libopus.txt|${_tp}/libopus.txt|${_ml}/opus/COPYING*"
    "libpng.txt|${_tp}/libpng.txt|${_ml}/libpng/LICENSE*"
    "libsndfile.txt|${_tp}/libsndfile.txt|${_ml}/libsndfile/COPYING*"
    "libvorbis.txt|${_tp}/libvorbis.txt|${_ml}/libvorbis/COPYING*"
    "libwebp.txt|${_tp}/libwebp.txt|${_ml}/libwebp/COPYING*"
    "flac.txt|${_tp}/flac.txt|${_ml}/flac/COPYING*"
    "brotli.txt|${_tp}/brotli.txt|${_ml}/brotli/LICENSE*")
  string(REPLACE "|" ";" _parts "${_spec}")
  list(GET _parts 0 _dst_name)
  list(GET _parts 1 _fallback)
  list(SUBLIST _parts 2 -1 _candidates)
  alicehub_resolve_license(_resolved "${_fallback}" ${_candidates})
  configure_file("${_resolved}" "${STAGED_SUPPORT_DIR}/${_dst_name}" COPYONLY)
endforeach()
foreach(_spec
    "glew.txt|${_ml}/glew/LICENSE*"
    "mingw-w64.txt|${_ml}/mingw-w64-crt/COPYING*|${_ml}/crt/COPYING*"
    "winpthreads.txt|${_ml}/winpthreads/COPYING*|${_ml}/mingw-w64-libraries/COPYING*")
  string(REPLACE "|" ";" _parts "${_spec}")
  list(GET _parts 0 _dst_name)
  list(SUBLIST _parts 1 -1 _candidates)
  foreach(_cand IN LISTS _candidates)
    file(GLOB _hits "${_cand}")
    if(_hits)
      list(GET _hits 0 _hit)
      configure_file("${_hit}" "${STAGED_SUPPORT_DIR}/${_dst_name}" COPYONLY)
      break()
    endif()
  endforeach()
endforeach()

# Stage the portable Windows package layout:
#   AliceHub/AliceHub.exe (desktop UI), AliceHub-Classic.exe (SDL UI),
#   xsystem4.exe, xsystem35.exe, system3.exe, *.dll
#   AliceHub/share/alicehub/...      read-only assets
#   AliceHub/AliceHub-data/          portable data folder (games, saves, settings)
set(PKGDIR "${CMAKE_BINARY_DIR}/AliceHub")
set(PKG_SHARE "${PKGDIR}/share/alicehub")
set(ICON_ROUND_SRC "${ANDROID_MAIN_DIR}/res/mipmap-xxxhdpi/ic_launcher_round.png")
set(UNLOCK_ZIP "${ANDROID_MAIN_DIR}/res/raw/full_unlock_saves.zip")

set(_exe_copy_cmds "")
foreach(_exe IN LISTS ALICEHUB_ENGINE_TARGETS)
  # AliceHub.exe is the WebView desktop front end (cmake/desktop, included at
  # the end of this file); the SDL Hub stays available as AliceHub-Classic.exe.
  set(_pkg_name "${_exe}")
  if(_exe STREQUAL "AliceHub")
    set(_pkg_name "AliceHub-Classic")
  endif()
  list(APPEND _exe_copy_cmds
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:${_exe}>" "${PKGDIR}/${_pkg_name}.exe")
endforeach()
list(APPEND _exe_copy_cmds
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:AliceHubDesktop>" "${PKGDIR}/AliceHub.exe")
set(_system3_cmds "")
if(ALICEHUB_WINDOWS_BUILD_SYSTEM3)
  set(_system3_cmds
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${PKG_SHARE}/system3/mda"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${SYSTEM3_SOURCE_DIR}/resources/mda" "${PKG_SHARE}/system3/mda"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PKG_SHARE}/system3/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem35/fonts/MTLc3m.ttf" "${PKG_SHARE}/system3/fonts/MTLc3m.ttf")
endif()

add_custom_target(package_dir ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory
    "${PKGDIR}"
    "${PKGDIR}/AliceHub-data"
    "${PKG_SHARE}/artwork"
    "${PKG_SHARE}/fonts"
    "${PKG_SHARE}/soundfonts"
    "${PKG_SHARE}/save-unlock"
    "${PKG_SHARE}/support"
    "${PKG_SHARE}/xsystem4/shaders"
    "${PKG_SHARE}/system3"

  ${_exe_copy_cmds}

  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_LIST_DIR}/README-Windows.txt" "${PKGDIR}/README.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_LIST_DIR}/README-Windows.txt" "${PKGDIR}/AliceHub-data/README.txt"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ICON_ROUND_SRC}" "${PKG_SHARE}/alicehub.png"
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${PKG_SHARE}/artwork"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${ARTWORK_OUT_DIR}/artwork" "${PKG_SHARE}/artwork"
  COMMAND ${CMAKE_COMMAND} -DSRC=${ANDROID_MAIN_DIR}/res/drawable-nodpi -DDST=${PKG_SHARE}/artwork-hd
    -P "${CMAKE_CURRENT_LIST_DIR}/../desktop/copy_artwork_hd.cmake"

  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem4/fonts/VL-Gothic-Regular.ttf" "${PKG_SHARE}/fonts/VL-Gothic-Regular.ttf"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem4/fonts/VL-Gothic-Regular.license" "${PKG_SHARE}/fonts/VL-Gothic-Regular.license"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem4/fonts/HanaMinA.ttf" "${PKG_SHARE}/fonts/HanaMinA.ttf"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem4/fonts/HanaMinA.license" "${PKG_SHARE}/fonts/HanaMinA.license"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem35/fonts/MTLc3m.ttf" "${PKG_SHARE}/fonts/MTLc3m.ttf"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem35/fonts/mincho.ttf" "${PKG_SHARE}/fonts/mincho.ttf"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem35/soundfonts/TimGM6mb.sf2" "${PKG_SHARE}/soundfonts/TimGM6mb.sf2"

  COMMAND ${CMAKE_COMMAND} -E remove_directory "${PKG_SHARE}/save-unlock"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${PKG_SHARE}/save-unlock"
  COMMAND "${Python3_EXECUTABLE}" -m zipfile -e "${UNLOCK_ZIP}" "${PKG_SHARE}/save-unlock"

  COMMAND ${CMAKE_COMMAND} -E remove_directory "${PKG_SHARE}/support"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${STAGED_SUPPORT_DIR}" "${PKG_SHARE}/support"

  COMMAND ${CMAKE_COMMAND} -E remove_directory "${PKG_SHARE}/xsystem4/shaders"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${REPO_ROOT}/xsystem4/shaders" "${PKG_SHARE}/xsystem4/shaders"
  ${_system3_cmds}

  DEPENDS
    ${ALICEHUB_ENGINE_TARGETS}
    AliceHubDesktop
    alicehub_windows_artwork
    "${CMAKE_CURRENT_LIST_DIR}/README-Windows.txt"
    "${ICON_ROUND_SRC}"
    "${UNLOCK_ZIP}"
  COMMENT "Staging AliceHub Windows package at ${PKGDIR}"
  VERBATIM)

# ---------------------------------------------------------------------------
# POSIX compatibility layer, force-included into AliceHub's own sources.
# ---------------------------------------------------------------------------
set(ALICEHUB_WIN_COMPAT_DIR "${CMAKE_CURRENT_LIST_DIR}/compat")
add_library(alicehub_win_compat STATIC "${ALICEHUB_WIN_COMPAT_DIR}/win_compat.c")
target_include_directories(alicehub_win_compat PUBLIC "${ALICEHUB_WIN_COMPAT_DIR}/include")
target_link_libraries(alicehub_win_compat PUBLIC shell32)
set(_alicehub_compat_targets AliceHub AliceHub_save_codec xsystem4 sys4 xsystem35 src_lib modules)
if(ALICEHUB_WINDOWS_BUILD_SYSTEM3)
  list(APPEND _alicehub_compat_targets system3)
endif()
# See hub_savedata_stubs.c: PE/COFF cannot drop savedata.c's VM references.
target_sources(AliceHub PRIVATE "${ALICEHUB_WIN_COMPAT_DIR}/hub_savedata_stubs.c")
set_source_files_properties("${ALICEHUB_WIN_COMPAT_DIR}/hub_savedata_stubs.c" PROPERTIES
  COMPILE_OPTIONS "-fno-lto")
foreach(_t IN LISTS _alicehub_compat_targets)
  if(NOT TARGET ${_t})
    continue()
  endif()
  target_include_directories(${_t} BEFORE PRIVATE "${ALICEHUB_WIN_COMPAT_DIR}/include")
  target_compile_options(${_t} PRIVATE
    "SHELL:-include \"${ALICEHUB_WIN_COMPAT_DIR}/win_compat.h\"")
  target_compile_definitions(${_t} PRIVATE _FILE_OFFSET_BITS=64)
  target_link_libraries(${_t} PRIVATE alicehub_win_compat)
endforeach()

# ---------------------------------------------------------------------------
# Desktop front end (WebView2 window over the Hub core). Included last: it
# copies AliceHub's sources, flags and libraries, the POSIX shim above included.
# ---------------------------------------------------------------------------
include("${CMAKE_CURRENT_LIST_DIR}/../desktop/AliceHubDesktop.cmake")
configure_file("${ALICEHUB_WEBVIEW_LICENSE_FILE}" "${STAGED_SUPPORT_DIR}/webview.txt" COPYONLY)
