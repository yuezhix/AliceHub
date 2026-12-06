# AliceHub for macOS (Apple silicon and Intel, built with Homebrew packages).
#
#   brew install cmake ninja pkg-config sdl2 sdl2_mixer freetype libpng jpeg-turbo \
#     libarchive libffi libsndfile glew cglm webp dylibbundler
#   pip3 install pillow
#   cmake -G Ninja -S cmake/macos -B build-macos \
#     -DCMAKE_PREFIX_PATH="$(brew --prefix libarchive)"
#   PKG_CONFIG_PATH="$(brew --prefix libffi)/lib/pkgconfig" cmake --build build-macos
#   cmake/macos/bundle-dylibs.sh build-macos/AliceHub.app
#
# The engines reuse the Linux desktop code paths (ALICEHUB_LINUX, POSIX); the
# window is the WebView desktop front end (cmake/desktop) as AliceHub, with the
# SDL Hub kept as AliceHub-Classic inside the same bundle.
cmake_minimum_required(VERSION 3.20)

if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS version" FORCE)
endif()

project(AliceHubMac LANGUAGES C CXX OBJCXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(FetchContent)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

add_link_options(-Wl,-dead_strip)

# Flags consumed by hub, xsystem4, xsystem35 and system3: macOS builds the
# Linux desktop flavour (POSIX paths, fork/exec launch) plus the desktop UI
# strings and menus that Windows uses.
set(ALICEHUB_LINUX ON CACHE BOOL "Build AliceHub desktop (POSIX) flavour" FORCE)
set(ALICEHUB_MACOS ON CACHE BOOL "Build AliceHub for macOS" FORCE)
set(XSYSTEM35_SDL_VERSION "2" CACHE STRING "SDL major version (2 or 3)" FORCE)
set(ENABLE_DEBUGGER OFF CACHE BOOL "Disable xsystem35 built-in debugger" FORCE)
set(ENABLE_PORTMIDI OFF CACHE BOOL "xsystem35 uses TinySoundFont on AliceHub" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build fetched third-party dependencies statically" FORCE)
option(ALICEHUB_MACOS_BUILD_SYSTEM3 "Build the System 1-3 engine" ON)
add_compile_definitions(ALICEHUB_MACOS ALICEHUB_DESKTOP_UI)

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
message(STATUS "AliceHub macOS version: ${ALICEHUB_APP_VERSION}")
# CFBundleShortVersionString must be numeric (1.2.3).
string(REGEX MATCH "[0-9]+(\\.[0-9]+)*" ALICEHUB_BUNDLE_VERSION "${ALICEHUB_APP_VERSION}")
if(NOT ALICEHUB_BUNDLE_VERSION)
  set(ALICEHUB_BUNDLE_VERSION "1.0")
endif()

# Homebrew packages (see the header). curl and zlib come with macOS.
find_package(SDL2 REQUIRED)
find_package(Freetype REQUIRED)
find_package(PNG REQUIRED)
find_package(JPEG REQUIRED)
find_package(ZLIB REQUIRED)
find_package(CURL REQUIRED)
find_package(LibArchive REQUIRED)
find_package(Threads REQUIRED)
# Homebrew's SDL2_mixer.pc requires fluidsynth -> readline, which pkg-config
# cannot resolve, leaving xsystem35's pkg_check_modules() without libraries.
# Hand xsystem35 the CMake package instead (it uses sdl_mixer when defined).
find_package(SDL2_mixer CONFIG REQUIRED)
add_library(sdl_mixer INTERFACE)
target_link_libraries(sdl_mixer INTERFACE SDL2_mixer::SDL2_mixer)

# Build AliceHub (SDL Hub) and the bundled AliceSoft engines.
set(ALICEHUB_ENGINE_TARGETS AliceHub xsystem4 xsystem35)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../switch/hub" hub)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../xsystem4" xsystem4)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../xsystem35" xsystem35)
if(ALICEHUB_MACOS_BUILD_SYSTEM3)
  add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../system3" system3)
  list(APPEND ALICEHUB_ENGINE_TARGETS system3)
  FetchContent_GetProperties(system3_source SOURCE_DIR SYSTEM3_SOURCE_DIR)
  if(NOT SYSTEM3_SOURCE_DIR)
    get_directory_property(SYSTEM3_SOURCE_DIR
      DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../system3"
      DEFINITION system3_source_SOURCE_DIR)
  endif()
endif()

# savedata.c (linked into the Hub for PC save export) references the xsystem4
# VM; ld64 reports those symbols even when -dead_strip would drop them.
target_sources(AliceHub PRIVATE "${REPO_ROOT}/cmake/windows/compat/hub_savedata_stubs.c")

# Catalog artwork (shared Switch/Hub packager).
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
  COMMAND "${Python3_EXECUTABLE}" "${ARTWORK_SCRIPT}" "${ANDROID_MAIN_DIR}" "${ARTWORK_OUT_DIR}" "${ARTWORK_OUT_DIR}"
  DEPENDS
    "${ARTWORK_SCRIPT}"
    "${ANDROID_MAIN_DIR}/java/io/github/kichikuou/xsystem4/GameCatalog.kt"
    "${ANDROID_MAIN_DIR}/java/io/github/kichikuou/xsystem4/OnlineInstaller.kt"
    ${_artwork_icons}
    ${_artwork_strings}
  COMMENT "Generating AliceHub catalog artwork for the macOS bundle"
  VERBATIM)
add_custom_target(alicehub_macos_artwork DEPENDS "${ARTWORK_STAMP}")

# Open-source license texts (the set the Hub's support screen lists).
include("${REPO_ROOT}/cmake/Licenses.cmake")
set(STAGED_SUPPORT_DIR "${CMAKE_BINARY_DIR}/staged-support")
file(REMOVE_RECURSE "${STAGED_SUPPORT_DIR}")
alicehub_stage_common_repo_licenses("${REPO_ROOT}" "${STAGED_SUPPORT_DIR}" _macos_common_licenses)
set(_tp "${REPO_ROOT}/licenses/third_party")
foreach(_name SDL SDL2_mixer minimp3 dr_flac cglm freetype libarchive xz zlib bzip2 zstd curl libffi
              libjpeg-turbo libogg libopus libpng libsndfile libvorbis libwebp flac brotli)
  if(EXISTS "${_tp}/${_name}.txt")
    configure_file("${_tp}/${_name}.txt" "${STAGED_SUPPORT_DIR}/${_name}.txt" COPYONLY)
  endif()
endforeach()
if(ALICEHUB_MACOS_BUILD_SYSTEM3)
  set(_sys3_lic_dir "${CMAKE_BINARY_DIR}/system3/licenses")
  foreach(_pair "system3-sdl2.txt;${_sys3_lic_dir}/system3-sdl2" "ymfm.txt;${_sys3_lic_dir}/ymfm"
                "SDL2_ttf.txt;${_sys3_lic_dir}/SDL2_ttf" "dr_mp3.txt;${_sys3_lic_dir}/dr_mp3"
                "stb_vorbis.txt;${_sys3_lic_dir}/stb_vorbis")
    list(GET _pair 0 _dst_name)
    list(GET _pair 1 _src_path)
    if(EXISTS "${_src_path}")
      configure_file("${_src_path}" "${STAGED_SUPPORT_DIR}/${_dst_name}" COPYONLY)
    endif()
  endforeach()
endif()

# Desktop front end (WebView window over the Hub core).
include("${CMAKE_CURRENT_LIST_DIR}/../desktop/AliceHubDesktop.cmake")
configure_file("${ALICEHUB_WEBVIEW_LICENSE_FILE}" "${STAGED_SUPPORT_DIR}/webview.txt" COPYONLY)

# ---------------------------------------------------------------------------
# AliceHub.app
#   Contents/MacOS/AliceHub            desktop front end
#   Contents/MacOS/AliceHub-Classic    SDL Hub
#   Contents/MacOS/xsystem4, xsystem35, system3
#   Contents/Resources/share/alicehub  read-only assets
#   Contents/Frameworks                Homebrew dylibs (bundle-dylibs.sh)
# Games, saves and settings live in ~/Library/Application Support/AliceHub.
# ---------------------------------------------------------------------------
set(APP "${CMAKE_BINARY_DIR}/AliceHub.app")
set(APP_BIN "${APP}/Contents/MacOS")
set(APP_SHARE "${APP}/Contents/Resources/share/alicehub")
set(ICON_SRC "${ANDROID_MAIN_DIR}/res/mipmap-xxxhdpi/ic_launcher.png")
set(ICON_ROUND_SRC "${ANDROID_MAIN_DIR}/res/mipmap-xxxhdpi/ic_launcher_round.png")
set(UNLOCK_ZIP "${ANDROID_MAIN_DIR}/res/raw/full_unlock_saves.zip")
configure_file("${CMAKE_CURRENT_LIST_DIR}/Info.plist.in" "${CMAKE_BINARY_DIR}/Info.plist" @ONLY)

set(_exe_copy_cmds
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:AliceHubDesktop>" "${APP_BIN}/AliceHub"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:AliceHub>" "${APP_BIN}/AliceHub-Classic")
foreach(_exe IN LISTS ALICEHUB_ENGINE_TARGETS)
  if(NOT _exe STREQUAL "AliceHub")
    list(APPEND _exe_copy_cmds
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:${_exe}>" "${APP_BIN}/${_exe}")
  endif()
endforeach()
set(_system3_cmds "")
if(ALICEHUB_MACOS_BUILD_SYSTEM3)
  set(_system3_cmds
    COMMAND ${CMAKE_COMMAND} -E remove_directory "${APP_SHARE}/system3/mda"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${SYSTEM3_SOURCE_DIR}/resources/mda" "${APP_SHARE}/system3/mda"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${APP_SHARE}/system3/fonts"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem35/fonts/MTLc3m.ttf" "${APP_SHARE}/system3/fonts/MTLc3m.ttf")
endif()

add_custom_target(app_bundle ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory
    "${APP_BIN}" "${APP}/Contents/Resources" "${APP_SHARE}/fonts" "${APP_SHARE}/soundfonts"
    "${APP_SHARE}/xsystem4" "${APP_SHARE}/system3"
  ${_exe_copy_cmds}
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_BINARY_DIR}/Info.plist" "${APP}/Contents/Info.plist"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_LIST_DIR}/make_icns.py" "${ICON_SRC}" "${APP}/Contents/Resources/AliceHub.icns"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ICON_ROUND_SRC}" "${APP_SHARE}/alicehub.png"
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${APP_SHARE}/artwork"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${ARTWORK_OUT_DIR}/artwork" "${APP_SHARE}/artwork"
  COMMAND ${CMAKE_COMMAND} -DSRC=${ANDROID_MAIN_DIR}/res/drawable-nodpi -DDST=${APP_SHARE}/artwork-hd
    -P "${CMAKE_CURRENT_LIST_DIR}/../desktop/copy_artwork_hd.cmake"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem4/fonts/VL-Gothic-Regular.ttf" "${APP_SHARE}/fonts/VL-Gothic-Regular.ttf"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem4/fonts/VL-Gothic-Regular.license" "${APP_SHARE}/fonts/VL-Gothic-Regular.license"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem4/fonts/HanaMinA.ttf" "${APP_SHARE}/fonts/HanaMinA.ttf"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem4/fonts/HanaMinA.license" "${APP_SHARE}/fonts/HanaMinA.license"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem35/fonts/MTLc3m.ttf" "${APP_SHARE}/fonts/MTLc3m.ttf"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem35/fonts/mincho.ttf" "${APP_SHARE}/fonts/mincho.ttf"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/xsystem35/soundfonts/TimGM6mb.sf2" "${APP_SHARE}/soundfonts/TimGM6mb.sf2"
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${APP_SHARE}/save-unlock"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${APP_SHARE}/save-unlock"
  COMMAND "${Python3_EXECUTABLE}" -m zipfile -e "${UNLOCK_ZIP}" "${APP_SHARE}/save-unlock"
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${APP_SHARE}/support"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${STAGED_SUPPORT_DIR}" "${APP_SHARE}/support"
  COMMAND ${CMAKE_COMMAND} -E remove_directory "${APP_SHARE}/xsystem4/shaders"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${REPO_ROOT}/xsystem4/shaders" "${APP_SHARE}/xsystem4/shaders"
  ${_system3_cmds}
  DEPENDS
    ${ALICEHUB_ENGINE_TARGETS}
    AliceHubDesktop
    alicehub_macos_artwork
    "${CMAKE_CURRENT_LIST_DIR}/Info.plist.in"
    "${ICON_SRC}"
    "${ICON_ROUND_SRC}"
    "${UNLOCK_ZIP}"
  COMMENT "Staging ${APP}"
  VERBATIM)
