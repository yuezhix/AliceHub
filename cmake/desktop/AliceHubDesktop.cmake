# AliceHub desktop front end: a system WebView window that shows web/ and
# talks to the Hub core. Include this after the SDL Hub target (AliceHub) is
# complete: the new target reuses every Hub source except app.c (the SDL UI)
# together with AliceHub's include paths, definitions and libraries.
#
#   include(<repo>/cmake/desktop/AliceHubDesktop.cmake)
#   -> target AliceHubDesktop (output name AliceHub on Windows/macOS; the SDL
#      Hub is then packaged as AliceHub-Classic)

include(FetchContent)
set(ALICEHUB_DESKTOP_DIR "${CMAKE_CURRENT_LIST_DIR}")
get_filename_component(_desk_repo "${ALICEHUB_DESKTOP_DIR}/../.." ABSOLUTE)
set(_desk_hub_dir "${_desk_repo}/cmake/switch/hub")

# webview/webview 0.12.0 (MIT): a single header over WebView2 / WKWebView /
# WebKitGTK. Its own CMake project is not used (SOURCE_SUBDIR points nowhere).
FetchContent_Declare(alicehub_webview
  GIT_REPOSITORY https://github.com/webview/webview.git
  GIT_TAG 3ab4b5d722438fc8a13e6ca830c5e2372d19a01d # 0.12.0
  GIT_SHALLOW FALSE
  SOURCE_SUBDIR "no-cmake")
FetchContent_MakeAvailable(alicehub_webview)
set(ALICEHUB_WEBVIEW_LICENSE_FILE "${alicehub_webview_SOURCE_DIR}/LICENSE" CACHE FILEPATH "" FORCE)

if(WIN32)
  # WebView2 SDK headers (WebView2.h); webview's built-in loader is used, so
  # no WebView2Loader.dll ships. The runtime is part of Windows 10/11.
  FetchContent_Declare(alicehub_webview2_sdk
    URL https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.1150.38/microsoft.web.webview2.1.0.1150.38.nupkg
    URL_HASH SHA256=921c004bd1764b585496b2eb3eec0a59a9a98e698246f1d9a3f1c08d1d84ebd5
    DOWNLOAD_NAME webview2.zip
    SOURCE_SUBDIR "no-cmake")
  FetchContent_MakeAvailable(alicehub_webview2_sdk)
endif()

# The page: web/*.html|css|js are inlined into one HTML document compiled
# into the executable (no files to lose, and the same on every platform).
file(GLOB _desk_web CONFIGURE_DEPENDS "${ALICEHUB_DESKTOP_DIR}/web/*")
set(_desk_web_header "${CMAKE_CURRENT_BINARY_DIR}/desktop_web.h")
add_custom_command(OUTPUT "${_desk_web_header}"
  COMMAND "${Python3_EXECUTABLE}" "${ALICEHUB_DESKTOP_DIR}/embed_web.py"
    "${ALICEHUB_DESKTOP_DIR}/web" "${_desk_web_header}"
  DEPENDS "${ALICEHUB_DESKTOP_DIR}/embed_web.py" ${_desk_web}
  VERBATIM)

get_target_property(_desk_sources AliceHub SOURCES)
set(_desk_core_sources "")
foreach(_src IN LISTS _desk_sources)
  if(_src MATCHES "(^|/)app\\.c$" OR _src MATCHES "\\.(inc|rc|h)$")
    continue()
  endif()
  if(NOT IS_ABSOLUTE "${_src}")
    set(_src "${_desk_hub_dir}/${_src}")
  endif()
  list(APPEND _desk_core_sources "${_src}")
  # Source properties (e.g. modifier.c's MODIFIER_OFFLINE_ONLY) are per directory.
  foreach(_sprop COMPILE_DEFINITIONS COMPILE_OPTIONS)
    get_source_file_property(_sval "${_src}" DIRECTORY "${_desk_hub_dir}" ${_sprop})
    if(_sval)
      set_property(SOURCE "${_src}" APPEND PROPERTY ${_sprop} "${_sval}")
    endif()
  endforeach()
endforeach()

add_executable(AliceHubDesktop
  ${_desk_core_sources}
  "${ALICEHUB_DESKTOP_DIR}/host.cc"
  "${ALICEHUB_DESKTOP_DIR}/shim.c"
  "${ALICEHUB_DESKTOP_DIR}/rpc.c"
  "${ALICEHUB_DESKTOP_DIR}/rpc_library.c"
  "${ALICEHUB_DESKTOP_DIR}/rpc_online.c"
  "${ALICEHUB_DESKTOP_DIR}/rpc_saves.c"
  "${ALICEHUB_DESKTOP_DIR}/rpc_tools.c"
  "${ALICEHUB_DESKTOP_DIR}/rpc_settings.c"
  "${_desk_web_header}")
add_dependencies(AliceHubDesktop AliceHub)

# Imported targets the Hub found in its own directory (PNG::PNG, JPEG::JPEG...)
# are not visible here: find the same packages in this scope.
get_target_property(_desk_libs AliceHub LINK_LIBRARIES)
foreach(_lib IN LISTS _desk_libs)
  if(_lib MATCHES "^([A-Za-z0-9_]+)::" AND NOT TARGET "${_lib}")
    find_package(${CMAKE_MATCH_1} REQUIRED)
  endif()
endforeach()

foreach(_prop INCLUDE_DIRECTORIES COMPILE_DEFINITIONS LINK_LIBRARIES LINK_OPTIONS)
  get_target_property(_val AliceHub ${_prop})
  if(_val)
    # The host has its own entry point: SDL2main's WinMain would want SDL_main.
    list(REMOVE_ITEM _val SDL2::SDL2main)
    set_property(TARGET AliceHubDesktop PROPERTY ${_prop} "${_val}")
  endif()
endforeach()
# Hub warning flags are meant for C. "SHELL:" options (the Windows POSIX shim,
# force-included; it guards its C-only parts) apply to the C++ host too.
get_target_property(_val AliceHub COMPILE_OPTIONS)
if(_val)
  foreach(_opt IN LISTS _val)
    if(_opt MATCHES "^SHELL:")
      target_compile_options(AliceHubDesktop PRIVATE "${_opt}")
    else()
      target_compile_options(AliceHubDesktop PRIVATE "$<$<COMPILE_LANGUAGE:C>:${_opt}>")
    endif()
  endforeach()
endif()
target_include_directories(AliceHubDesktop PRIVATE
  "${_desk_hub_dir}" "${ALICEHUB_DESKTOP_DIR}" "${CMAKE_CURRENT_BINARY_DIR}"
  "${_desk_repo}/xsystem4/include"
  "${alicehub_webview_SOURCE_DIR}/core/include")
get_target_property(_hub_bin AliceHub BINARY_DIR)
target_include_directories(AliceHubDesktop PRIVATE "${_hub_bin}")
target_compile_definitions(AliceHubDesktop PRIVATE ALICEHUB_DESKTOP_APP ALICEHUB_DESKTOP_UI WEBVIEW_STATIC)
set_target_properties(AliceHubDesktop PROPERTIES
  C_STANDARD 11 C_EXTENSIONS ON CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)

if(WIN32)
  target_include_directories(AliceHubDesktop PRIVATE
    "${alicehub_webview2_sdk_SOURCE_DIR}/build/native/include"
    "${alicehub_webview_SOURCE_DIR}/compatibility/mingw/include")
  target_link_libraries(AliceHubDesktop PRIVATE
    advapi32 ole32 oleaut32 shell32 shlwapi user32 version dwmapi uuid comdlg32 gdi32)
  set_target_properties(AliceHubDesktop PROPERTIES WIN32_EXECUTABLE ON)
  if(ALICEHUB_WINDOWS_RC)
    # Icon (resource 1), UTF-8 / DPI-aware manifest and version info.
    target_sources(AliceHubDesktop PRIVATE "${ALICEHUB_WINDOWS_RC}")
  endif()
elseif(APPLE)
  target_sources(AliceHubDesktop PRIVATE "${ALICEHUB_DESKTOP_DIR}/host_mac.mm")
  set_source_files_properties("${ALICEHUB_DESKTOP_DIR}/host_mac.mm" PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  target_link_libraries(AliceHubDesktop PRIVATE "-framework WebKit" "-framework Cocoa" dl)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(ALICEHUB_WEBKITGTK REQUIRED webkit2gtk-4.1 gtk+-3.0)
  # Only the libraries and include paths: GTK's pkg-config also asks for
  # --export-dynamic, which would keep the unused VM half of savedata.c (and
  # its missing symbols) alive through --gc-sections.
  target_include_directories(AliceHubDesktop PRIVATE ${ALICEHUB_WEBKITGTK_INCLUDE_DIRS})
  target_link_directories(AliceHubDesktop PRIVATE ${ALICEHUB_WEBKITGTK_LIBRARY_DIRS})
  target_link_libraries(AliceHubDesktop PRIVATE ${ALICEHUB_WEBKITGTK_LIBRARIES} dl)
endif()
