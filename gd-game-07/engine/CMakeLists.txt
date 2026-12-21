# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
cmake_minimum_required(VERSION 3.24)
project(gd07 VERSION 0.0.3 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)  # as gd-game-02 (agents/DECISIONS.md D2)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Same shape as gd01's CMakeLists.txt: an Android shared library or a desktop
# executable (Linux, Windows with MinGW-w64, a macOS .app). The builds:
# build_*.sh, package.sh and ../local_build.sh.
if(ANDROID)
  # Android (engine/build_android.sh): SDL3 built from source next to the game
  # as libSDL3.so; the game is libgd07.so, loaded by the Java activity
  # (android/app/src/main/java/io/github/mbracali/gd07/GD07Activity.java).
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  add_subdirectory(${GD07_SDL3_SOURCE} SDL3 EXCLUDE_FROM_ALL)
  add_library(gd07 SHARED)
else()
  find_package(SDL3 REQUIRED CONFIG)
  add_executable(gd07 WIN32 MACOSX_BUNDLE)
endif()

target_sources(gd07 PRIVATE
  src/main.cpp
  src/app.cpp
  src/audio/audio_device.cpp
  src/audio/mixer.cpp
  src/audio/fast_pitch.cpp
  src/audio/guitar_fx.cpp
  src/audio/sfx_dsp.cpp
  src/audio/sfx.cpp
  src/audio/sound_buss.cpp
  src/audio/song_stream.cpp
  src/audio/pitch_detector.cpp
  src/audio/vocal_input.cpp
  src/audio/xma_decoder.cpp
  src/audio/xma_stream.cpp
  src/data/anim.cpp
  src/data/band.cpp
  src/data/cas_composite.cpp
  src/data/disc.cpp
  src/data/font.cpp
  src/data/fsb.cpp
  src/data/inflate.cpp
  src/data/json.cpp
  src/data/jam.cpp
  src/data/matlib.cpp
  src/data/pak.cpp
  src/data/qb.cpp
  src/data/qs.cpp
  src/data/qbkey.cpp
  src/data/random_file.cpp
  src/data/havok.cpp
  src/data/scene.cpp
  src/data/texture.cpp
  src/data/venue.cpp
  src/data/xdvdfs.cpp
  src/devaids/menu_keys.cpp
  src/devaids/screenshot.cpp
  src/input/input.cpp
  src/input/midi_in.cpp
  src/input/input_selftest.cpp
  src/platform/app_icon.cpp
  src/platform/disc_picker.cpp
  src/platform/paths.cpp
  src/render/band.cpp
  src/render/band_anim.cpp
  src/render/band_notes.cpp
  src/render/band_ragdoll.cpp
  src/render/band_view.cpp
  src/render/canvas.cpp
  src/render/core_backend.cpp
  src/render/core_device.cpp
  src/render/crowd.cpp
  src/render/gl_api.cpp
  src/render/gh3_shader.cpp
  src/render/gl_device.cpp
  src/render/gem_materials.cpp
  src/render/hitch.cpp
  src/render/highway2d.cpp
  src/render/vocal_highway.cpp
  src/render/hud2d.cpp
  src/render/hud2p.cpp
  src/render/light_flares.cpp
  src/render/particles.cpp
  src/render/renderer.cpp
  src/render/screen_fx.cpp
  src/render/enhanced_fx.cpp
  src/render/enhanced_lights.cpp
  src/render/image_enhance.cpp
  src/render/stage_peds.cpp
  src/render/shadertest.cpp
  src/render/spirv_compile.cpp
  src/render/texture_cache.cpp
  src/render/texture_codec.cpp
  src/render/venue_camera.cpp
  src/render/mocap_camera.cpp
  src/render/venue_lights.cpp
  src/render/venue_stage.cpp
  src/render/venue_view.cpp
  src/render/xenos_glsl.cpp
  src/game/chart.cpp
  src/game/drum_player.cpp
  src/game/vocal_player.cpp
  src/game/note_track.cpp
  src/game/player.cpp
  src/game/match.cpp
  src/game/touch_strip.cpp
  src/game/save.cpp
  src/game/instrument.cpp
  src/game/shop.cpp
  src/game/career.cpp
  src/game/car.cpp
  src/game/tutorial.cpp
  src/game/song_db.cpp
  src/game/tuning.cpp
  src/script/bytecode.cpp
  src/script/globals.cpp
  src/script/pc_strings.cpp
  src/script/natives_core.cpp
  src/script/atoms.cpp
  src/script/natives_misc.cpp
  src/script/vm.cpp
  src/tests/audittest.cpp
  src/tests/chartest.cpp
  src/tests/drumtest.cpp
  src/tests/exploretest.cpp
  src/tests/format_checks.cpp
  src/tests/scripttest.cpp
  src/tests/selftest.cpp
  src/tests/shoptest.cpp
  src/tests/castest.cpp
  src/tests/instrtest.cpp
  src/tests/jamtest.cpp
  src/tests/tuttest.cpp
  src/tests/careertest.cpp
  src/tests/enhancedtest.cpp
  src/tests/walk.cpp
  src/tests/selftest_play.cpp
  src/tests/sfxtest.cpp
  src/tests/songaudiotest.cpp
  src/tests/venuetest.cpp
  src/ui/song_screen.cpp
  src/ui/song_hooks.cpp
  src/ui/hud_widgets.cpp
  src/ui/song_preview.cpp
  src/ui/fx2d.cpp
  src/ui/front_end.cpp
  src/ui/glitches.cpp
  src/ui/menu_objects.cpp
  src/ui/menu_scene.cpp
  src/ui/ui_movies.cpp
  src/ui/natives_flow.cpp
  src/ui/natives_game.cpp
  src/ui/natives_sound.cpp
  src/ui/ui_system.cpp
  src/ui/ui_states.cpp
  src/ui/natives_gh4.cpp
  src/ui/ui_desc.cpp
  src/ui/cap_logo.cpp
  src/ui/port_draw.cpp
  src/ui/port_enhanced.cpp
  src/ui/port_gamepads.cpp
  src/ui/port_screens.cpp
  src/ui/port_settings.cpp
  src/video/movie_player.cpp
  src/tests/formattest.cpp
)
target_include_directories(gd07 PRIVATE src)
target_link_libraries(gd07 PRIVATE SDL3::SDL3)

# gd-engine-core (GDCORE-010, ../../gd-engine-core/docs/README.md): the shared
# render / audio / platform libraries, static, as gd-game-01 and gd-game-02
# link them. Linking it does not change the game: gd07 runs its own code
# ("local") unless a core backend is chosen (Enhanced > Performance, or the
# development aids GD07_GRAPHICS_BACKEND / GD07_AUDIO_BACKEND). The launcher
# module (GD07_MODULE, below) takes it through gd07's LINK_LIBRARIES, built in
# the launcher's layout (GDCORE_LAUNCHER_MODULE); the core lists the shared
# libraries and licences the packages must carry in <build>/gdcore-runtime.txt
# (gd-engine-launcher/scripts/build.sh ship_core_runtime).
option(GD07_MODULE "Also build gd07 as a Guitar Dream Universal Launcher module" OFF)
set(GDCORE_LAUNCHER_MODULE ${GD07_MODULE})
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-core ${CMAKE_CURRENT_BINARY_DIR}/gd-engine-core)
target_link_libraries(gd07 PRIVATE gdcore)
# The core's sdl3 and vulkan backends take SPIR-V. gd01 compiles its shaders
# at build time (gdcore_spirv_shaders); GH3 draws with the disc's own Xenos
# shaders, translated to GLSL when a material is loaded (src/render/
# xenos_glsl.cpp), so gd07 compiles them when a program is made
# (src/render/spirv_compile.cpp) with glslang, the release gd-engine-core pins
# for its gdcore_shaderc (its GLSL front end and SPIR-V back end only: no
# HLSL, no optimiser), as gd02 does. Without it (GD07_RUNTIME_SPIRV OFF) sdl3
# and vulkan fall back to local.
option(GD07_RUNTIME_SPIRV "Compile gd07's shaders to SPIR-V at run time (the sdl3 / vulkan graphics backends)" ON)
if(GD07_RUNTIME_SPIRV)
  include(${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-core/cmake/gdcore_deps.cmake)  # the pins, in this scope
  gdcore_fetch(GLSLANG gd07_glslang_src)
  set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
  set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
  set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
  set(ENABLE_SPVREMAPPER OFF CACHE BOOL "" FORCE)
  set(ENABLE_PCH OFF CACHE BOOL "" FORCE)
  set(ENABLE_CTEST OFF CACHE BOOL "" FORCE)
  set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
  set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  set(BUILD_EXTERNAL OFF CACHE BOOL "" FORCE)
  add_subdirectory(${gd07_glslang_src} glslang EXCLUDE_FROM_ALL)
  foreach(t glslang MachineIndependent GenericCodeGen OSDependent SPIRV glslang-default-resource-limits)
    if(TARGET ${t})  # upstream code, unchanged: no warnings from it
      target_compile_options(${t} PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)
    endif()
  endforeach()
  target_link_libraries(gd07 PRIVATE glslang::glslang glslang::glslang-default-resource-limits)
  if(TARGET glslang::SPIRV)
    target_link_libraries(gd07 PRIVATE glslang::SPIRV)
  endif()
  target_compile_definitions(gd07 PRIVATE GD07_RUNTIME_SPIRV=1)
  # Its licence, for the packages (the launcher's build.sh).
  configure_file(${gd07_glslang_src}/LICENSE.txt ${CMAKE_BINARY_DIR}/glslang-LICENSE.txt COPYONLY)
else()
  target_compile_definitions(gd07 PRIVATE GD07_RUNTIME_SPIRV=0)
endif()

if(NOT WIN32 AND NOT APPLE)
  target_link_libraries(gd07 PRIVATE m)
endif()

find_package(Threads REQUIRED)
target_link_libraries(gd07 PRIVATE Threads::Threads)

# Generic MIDI input (src/input/midi_in.cpp): RtMidi (third_party/rtmidi), desktop only.
if(NOT ANDROID)
  add_subdirectory(third_party/rtmidi)
  target_link_libraries(gd07 PRIVATE gd_rtmidi)
endif()

target_compile_definitions(gd07 PRIVATE GD07_VERSION="${PROJECT_VERSION}")

# GH3's videos (Bink, the video player comes with M3) and sounds (XMA,
# src/audio/xma_decoder.cpp): FFmpeg's libavformat, libavcodec
# and libavutil as shared libraries, the minimal LGPL build of
# build_common.sh's build_ffmpeg, installed in GD07_FFMPEG_DIR (on Android one
# build per ABI: <dir>/<ABI>/ffmpeg-prefix), or else the system's (pkg-config). The build
# copies the libraries next to the program (Linux: found through RPATH
# $ORIGIN; Windows: the DLLs beside the .exe); build_macos.sh's dylibbundler
# puts them in the .app, and the Android Gradle plugin into the APK. Without
# FFmpeg (GD07_VIDEO OFF) the videos are skipped with a log line and the
# sound effects are silent.
set(GD07_FFMPEG_DIR "" CACHE PATH "FFmpeg install prefix (include/, lib/) for the video player")
if(GD07_FFMPEG_DIR)
  option(GD07_VIDEO "Play GH3's videos and sounds with FFmpeg" ON)
else()
  option(GD07_VIDEO "Play GH3's videos and sounds with FFmpeg" OFF)
endif()
if(GD07_VIDEO)
  set(ffmpeg_dir "${GD07_FFMPEG_DIR}")
  if(ANDROID AND ffmpeg_dir)
    set(ffmpeg_dir "${ffmpeg_dir}/${ANDROID_ABI}/ffmpeg-prefix")
  endif()
  if(ffmpeg_dir)
    target_include_directories(gd07 SYSTEM PRIVATE "${ffmpeg_dir}/include")
    foreach(lib avformat avcodec avutil)
      find_library(GD07_FFMPEG_${lib} NAMES ${lib} PATHS "${ffmpeg_dir}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
      if(NOT GD07_FFMPEG_${lib})
        message(FATAL_ERROR "GD07_FFMPEG_DIR: no ${lib} library in ${ffmpeg_dir}/lib")
      endif()
      add_library(gd07_ffmpeg_${lib} SHARED IMPORTED)
      if(WIN32)
        file(GLOB dll "${ffmpeg_dir}/bin/${lib}-*.dll")
        set_target_properties(gd07_ffmpeg_${lib} PROPERTIES IMPORTED_IMPLIB "${GD07_FFMPEG_${lib}}" IMPORTED_LOCATION "${dll}")
        add_custom_command(TARGET gd07 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${dll}" "$<TARGET_FILE_DIR:gd07>")
      else()
        set_target_properties(gd07_ffmpeg_${lib} PROPERTIES IMPORTED_LOCATION "${GD07_FFMPEG_${lib}}")
        if(NOT APPLE AND NOT ANDROID)
          # The file named by the library's SONAME (libavcodec.so.61), copied next to the program.
          file(GLOB sonames "${ffmpeg_dir}/lib/lib${lib}.so.[0-9]*")
          list(FILTER sonames INCLUDE REGEX "\\.so\\.[0-9]+$")
          add_custom_command(TARGET gd07 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${sonames} "$<TARGET_FILE_DIR:gd07>")
        endif()
      endif()
      target_link_libraries(gd07 PRIVATE gd07_ffmpeg_${lib})
    endforeach()
    if(NOT APPLE AND NOT ANDROID AND NOT WIN32)
      set_target_properties(gd07 PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
    endif()
  else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GD07_FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil)
    target_link_libraries(gd07 PRIVATE PkgConfig::GD07_FFMPEG)
  endif()
  target_compile_definitions(gd07 PRIVATE GD07_VIDEO=1)
  message(STATUS "gd07: videos with FFmpeg (${ffmpeg_dir})")
else()
  target_compile_definitions(gd07 PRIVATE GD07_VIDEO=0)
  message(STATUS "gd07: no FFmpeg (GD07_VIDEO OFF): videos are skipped")
endif()

# The Steam Deck download (build_linux_steamdeck.sh): the Linux program with
# the handheld settings as its defaults (gd01's GD01_STEAM_DECK).
option(GD07_STEAM_DECK "Steam Deck build: handheld default settings" OFF)
if(GD07_STEAM_DECK)
  target_compile_definitions(gd07 PRIVATE GD07_STEAM_DECK=1)
endif()

if(MSVC)
  target_compile_options(gd07 PRIVATE /W4 /permissive-)
else()
  target_compile_options(gd07 PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
  # GCC 12 (the Linux download's Ubuntu 22.04 compiler) warns wrongly about
  # `"text" + std::string` (GCC bug 105329); GCC 13 and later are fine.
  target_compile_options(gd07 PRIVATE -Wno-restrict)
endif()

if(MINGW)
  # One less set of DLLs to ship next to the executable.
  target_link_options(gd07 PRIVATE -static-libgcc -static-libstdc++ -static $<$<CONFIG:Release>:-s>)
endif()

if(ANDROID)
  target_link_libraries(gd07 PRIVATE android log)
endif()

# The icon (res/, made by ../tools/make_icons.py from the repo's res/icon_full.jpg):
# the PNG built into the program (window icon, first screen), the .exe's icon
# on Windows, the .app's on macOS. Android's launcher icons are in android/.
set(GD07_ICON_FILES gd07_icon gd07_icon_small)
set(GD07_ICON_SYMBOLS kGd04IconPng kGd04IconSmallPng)
foreach(file symbol IN ZIP_LISTS GD07_ICON_FILES GD07_ICON_SYMBOLS)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp
    COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/res/${file}.png -DOUT=${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp
            -DNAME=${symbol} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/${file}.png ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
    VERBATIM)
  target_sources(gd07 PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp)
endforeach()
if(WIN32)
  enable_language(RC)
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/gd07.rc "1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/res/gd07.ico\"\n")
  target_sources(gd07 PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/gd07.rc)
  set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/gd07.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/gd07.ico)
endif()
if(APPLE)
  target_sources(gd07 PRIVATE res/gd07.icns)
  set_source_files_properties(res/gd07.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()

set_target_properties(gd07 PROPERTIES
  MACOSX_BUNDLE_ICON_FILE gd07.icns
  MACOSX_BUNDLE_BUNDLE_NAME "GD Engine 07"
  MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.mbracali.gd07"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")

# The launcher module (GD07_MODULE=ON; gd-engine-launcher/README.md): gd07 also
# as a shared library, gd-game-07.so / gd-game-07.dll, that the Guitar Dream
# Universal Launcher loads into its own window. The same sources and settings
# as the program above, plus its entry points (src/platform/module_entry.cpp,
# module_explore.cpp: the launcher's model explorer) and the launcher's SDL
# shims (gd_module_shim.h, force-included). The
# program itself is unchanged. On Android the module is libgd-game-07.so in the
# launcher's APK (gd-engine-launcher/scripts/build.sh android); it uses the
# launcher's libSDL3.so, built from the same SDL3 source.
if(GD07_MODULE)
  set(GD07_HOST_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-launcher/sdk" CACHE PATH
      "The launcher's module SDK (gd_host.h, gd_module_shim.h/.cpp)")
  get_target_property(gd07_srcs gd07 SOURCES)
  list(FILTER gd07_srcs EXCLUDE REGEX "\\.(rc|icns)$")
  add_library(gd07_module SHARED ${gd07_srcs} src/platform/module_entry.cpp src/platform/module_sounds.cpp
              src/platform/module_songs.cpp src/platform/module_explore.cpp
              ${GD07_HOST_SDK}/gd_module_shim.cpp)
  foreach(prop INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS LINK_LIBRARIES LINK_OPTIONS)
    get_target_property(value gd07 ${prop})
    if(value)
      set_property(TARGET gd07_module PROPERTY ${prop} ${value})
    endif()
  endforeach()
  if(GD07_VIDEO AND ffmpeg_dir)
    target_include_directories(gd07_module SYSTEM PRIVATE "${ffmpeg_dir}/include")
  endif()
  target_include_directories(gd07_module PRIVATE ${GD07_HOST_SDK})
  target_compile_definitions(gd07_module PRIVATE GD07_MODULE=1)
  if(MSVC)
    target_compile_options(gd07_module PRIVATE "/FI${GD07_HOST_SDK}/gd_module_shim.h")
  else()
    target_compile_options(gd07_module PRIVATE "SHELL:-include \"${GD07_HOST_SDK}/gd_module_shim.h\"")
  endif()
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # Unique symbols would keep the library loaded after the launcher unloads
    # it, and with it the game's globals of the last run.
    target_compile_options(gd07_module PRIVATE -fno-gnu-unique)
  endif()
  set_target_properties(gd07_module PROPERTIES OUTPUT_NAME gd-game-07 PREFIX ""
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
  if(ANDROID)
    set_target_properties(gd07_module PROPERTIES PREFIX "lib")  # an APK packs lib*.so only
  endif()
  if(NOT WIN32 AND NOT APPLE)
    # FFmpeg next to the module; only the gd_game_* entry points exported.
    set_target_properties(gd07_module PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
    target_link_options(gd07_module PRIVATE -Wl,--exclude-libs,ALL)
  endif()
endif()

