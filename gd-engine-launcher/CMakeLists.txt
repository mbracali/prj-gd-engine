# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#
# The Guitar Dream Universal Launcher (gdul): C++17, SDL3, OpenGL 3.3 (OpenGL
# ES 3.0 on Android). Windows, Linux, a macOS .app, Android's libmain.so. The
# game modules are built separately (scripts/build.sh): gd-game-02 by its own
# CMakeLists.txt (GD02_MODULE=ON), gd-game-01 by modules/gd01/.
cmake_minimum_required(VERSION 3.24)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/launcher-info.yaml" gdul_version_line REGEX "^launcher_version:")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" GDUL_VERSION "${gdul_version_line}")
project(gdul VERSION ${GDUL_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(ANDROID)
  # Android (scripts/build.sh android, android/): SDL3 built from source next
  # to the launcher as libSDL3.so; the launcher is libmain.so, loaded by the
  # Java activity (android/app/src/main/java/io/github/mbracali/gdul/GdulActivity.java).
  set(GDUL_SDL3_SOURCE "" CACHE PATH "SDL3 source tree (Android)")
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  add_subdirectory(${GDUL_SDL3_SOURCE} SDL3 EXCLUDE_FROM_ALL)
  add_library(gdul SHARED)
else()
  find_package(SDL3 REQUIRED CONFIG)
  add_executable(gdul WIN32 MACOSX_BUNDLE)
endif()
target_sources(gdul PRIVATE
  src/main.cpp
  src/launcher.cpp
  src/gfx.cpp
  src/game_settings.cpp
  src/catalog.cpp
  src/iso_probe.cpp
  src/module_host.cpp
  src/explorer.cpp
  src/songs.cpp
  src/additive.cpp
  src/action_log.cpp
  src/platform.cpp
  src/play_time.cpp
  src/shortcut.cpp
  src/ui_sounds.cpp
  src/update_ui.cpp
  src/updater.cpp
  src/yaml.cpp
)
target_include_directories(gdul PRIVATE src sdk)
# CHD disc images (GDUL-030): gd-engine-core's reader (libchdr) for the disc
# probe; the game modules read CHDs through their own gd-engine-core.
include(${CMAKE_CURRENT_SOURCE_DIR}/../gd-engine-core/cmake/gdcore_chd.cmake)
target_link_libraries(gdul PRIVATE gdcore_chd)
target_link_libraries(gdul PRIVATE SDL3::SDL3 ${CMAKE_DL_LIBS})
target_compile_definitions(gdul PRIVATE GDUL_VERSION="${PROJECT_VERSION}")
# The Steam Deck download (scripts/build.sh steamdeck): the Linux launcher,
# always treating the machine as a Steam Deck (platform::isSteamDeck).
option(GDUL_STEAM_DECK "Steam Deck build: the games get the handheld profile" OFF)
if(GDUL_STEAM_DECK)
  target_compile_definitions(gdul PRIVATE GDUL_STEAM_DECK=1)
endif()
if(ANDROID)
  set_target_properties(gdul PROPERTIES OUTPUT_NAME main)
  target_link_libraries(gdul PRIVATE android log)
else()
  set_target_properties(gdul PROPERTIES OUTPUT_NAME "Guitar Dream Universal Launcher")
endif()

# stb_image and stb_truetype (third_party/stb), upstream code: its warnings are not ours.
add_library(gdul_stb STATIC src/stb_impl.c)
target_include_directories(gdul_stb SYSTEM PUBLIC third_party/stb)
target_compile_options(gdul_stb PRIVATE $<IF:$<C_COMPILER_ID:MSVC>,/w,-w>)
target_link_libraries(gdul PRIVATE gdul_stb)
if(NOT WIN32)
  target_link_libraries(gdul PRIVATE m)
else()
  target_link_libraries(gdul PRIVATE ole32 shell32)  # IShellLink desktop shortcuts (#141)
endif()

if(MSVC)
  target_compile_options(gdul PRIVATE /W4 /permissive-)
else()
  target_compile_options(gdul PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
endif()
if(MINGW)
  target_link_options(gdul PRIVATE -static-libgcc -static-libstdc++ -static $<$<CONFIG:Release>:-s>)
elseif(APPLE)
  # "Guitar Dream Universal Launcher.app": SDL3 in Contents/Frameworks (put
  # there by scripts/build.sh macos), the game modules in
  # Contents/Resources/gd-engine-games/ (SDL_GetBasePath is Contents/Resources/).
  target_sources(gdul PRIVATE res/gdul.icns)
  set_source_files_properties(res/gdul.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(gdul PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Guitar Dream Universal Launcher"
    MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.mbracali.gdul"
    MACOSX_BUNDLE_ICON_FILE gdul.icns
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "@executable_path/../Frameworks")
elseif(NOT ANDROID)
  # libSDL3.so.0 next to the program.
  set_target_properties(gdul PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
endif()

# Built-in resources (res/): the icon, the backdrop and the fonts.
function(gdul_embed file symbol)
  get_filename_component(name "${file}" NAME_WE)
  set(out ${CMAKE_CURRENT_BINARY_DIR}/embed_${symbol}.cpp)
  add_custom_command(OUTPUT ${out}
    COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/${file} -DOUT=${out} -DNAME=${symbol}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${file} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
    VERBATIM)
  target_sources(gdul PRIVATE ${out})
endfunction()
gdul_embed(res/gdul_icon.png kGdulIconPng)
gdul_embed(res/gdul_backdrop.jpg kGdulBackdropJpg)
gdul_embed(res/the_jam_logo.png kTheJamLogoPng)  # the header's "Access the preview!" button
# The menu sounds: the project's own pack (res/sounds/README.md).
gdul_embed(res/sounds/gd00_sfx_menu_up.wav kSfxMenuUp)
gdul_embed(res/sounds/gd00_sfx_menu_down.wav kSfxMenuDown)
gdul_embed(res/sounds/gd00_sfx_menu_select_1.wav kSfxMenuSelect1)
gdul_embed(res/sounds/gd00_sfx_menu_select_2.wav kSfxMenuSelect2)
gdul_embed(res/sounds/gd00_sfx_menu_game_start.wav kSfxMenuGameStart)
gdul_embed(res/sounds/gd00_sfx_menu_bad_choice.wav kSfxMenuBadChoice)
gdul_embed(res/sounds/gd00_sfx_menu_confirm_1.wav kSfxMenuConfirm1)
gdul_embed(res/sounds/gd00_sfx_menu_important_select.wav kSfxMenuImportantSelect)
gdul_embed(res/sounds/gd00_sfx_menu_load_data.wav kSfxMenuLoadData)
gdul_embed(res/sounds/gd00_sfx_menu_oops.wav kSfxMenuOops)
gdul_embed(res/sounds/gd00_sfx_bug.wav kSfxBug)
gdul_embed(res/fonts/MetalMania-Regular.ttf kFontMetalMania)
gdul_embed(res/fonts/BarlowCondensed-Regular.ttf kFontBarlowRegular)
gdul_embed(res/fonts/BarlowCondensed-SemiBold.ttf kFontBarlowSemiBold)
gdul_embed(res/fonts/MaterialSymbols-subset.ttf kFontMaterialIcons)

if(WIN32)
  enable_language(RC)
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/gdul.rc "1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/res/gdul.ico\"\n")
  target_sources(gdul PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/gdul.rc)
  set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/gdul.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/gdul.ico)
endif()

# The window hand-over test (tests/handover/: a test module and `ctest -R
# gdul_handover`, headless). Development only: never in a package.
option(GDUL_BUILD_TESTS "Build the launcher's tests (the window hand-over test module)" OFF)
if(GDUL_BUILD_TESTS AND NOT ANDROID)
  enable_testing()
  add_subdirectory(tests/handover)
  # The list order: playable games first (tests/order/run_order.cmake, `ctest -R gdul_order`).
  add_test(NAME gdul_order COMMAND ${CMAKE_COMMAND} -DGDUL=$<TARGET_FILE:gdul> -DDIR=${CMAKE_BINARY_DIR}/order-test
           -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/order/run_order.cmake)
  # Updates (#114): version compare, asset pick, warn decision, release JSON, SHA-256, a download writing a file.
  add_test(NAME gdul_update COMMAND $<TARGET_FILE:gdul> --update-selftest)
  # Instant icons (#141): the shortcut name, launch command and generated file.
  add_test(NAME gdul_shortcut COMMAND $<TARGET_FILE:gdul> --shortcut-selftest)
  # Graphics API / resolution per game (W12F-19b, #186): every game's enhanced.json shape.
  add_test(NAME gdul_graphics COMMAND $<TARGET_FILE:gdul> --graphics-selftest)
  # Play time and last played on the game card (W12F-21, #142): config keys, accumulation, card text.
  add_test(NAME gdul_playtime COMMAND $<TARGET_FILE:gdul> --playtime-selftest)
endif()
