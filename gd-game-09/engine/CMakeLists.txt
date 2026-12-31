# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
cmake_minimum_required(VERSION 3.24)
project(gd09 VERSION 0.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Same shape as gd01's CMakeLists.txt: an Android shared library or a desktop
# executable (Linux, Windows with MinGW-w64, a macOS .app). The builds:
# build_*.sh, package.sh and ../local_build.sh.
if(ANDROID)
  # Android (engine/build_android.sh): SDL3 built from source next to the game
  # as libSDL3.so; the game is libgd09.so, loaded by the Java activity
  # (android/app/src/main/java/io/github/mbracali/gd09/GD09Activity.java).
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  add_subdirectory(${GD09_SDL3_SOURCE} SDL3 EXCLUDE_FROM_ALL)
  add_library(gd09 SHARED)
else()
  find_package(SDL3 REQUIRED CONFIG)
  add_executable(gd09 WIN32 MACOSX_BUNDLE)
endif()

target_sources(gd09 PRIVATE
  src/main.cpp
  src/app.cpp
  src/audio/audio_device.cpp
  src/audio/crowd_audio.cpp
  src/audio/mixer.cpp
  src/audio/sfx_dsp.cpp
  src/audio/sfx_player.cpp
  src/audio/synth.cpp
  src/audio/vorbis_stream.cpp
  src/audio/pitch_detector.cpp
  src/audio/xaudio_reverb.cpp
  src/audio/xma_decoder.cpp
  src/char/char_objects.cpp
  src/char/facefx.cpp
  src/char/midi_parser.cpp
  src/char/rb_midi_parser.cpp
  src/char/char_driver.cpp
  src/char/clip.cpp
  src/char/deform.cpp
  src/char/skeleton.cpp
  src/char/rig.cpp
  src/char/character.cpp
  src/char/char_walk.cpp
  src/data/crypt.cpp
  src/data/dta.cpp
  src/data/game_data.cpp
  src/data/json.cpp
  src/data/midi.cpp
  src/data/mogg.cpp
  src/data/aes128.cpp
  src/devaids/menu_keys.cpp
  src/devaids/screenshot.cpp
  src/game/camera_director.cpp
  src/game/band.cpp
  src/game/rb_band.cpp
  src/ui/rb_meta.cpp
  src/ui/rb2_main_panel.cpp
  src/ui/rb2_song_select.cpp
  src/ui/beatles_story.cpp
  src/ui/rb_char_preview.cpp
  src/game/rb_bonus.cpp
  src/audio/vocal_input.cpp
  src/render/vocal_track_view.cpp
  src/game/band_performer.cpp
  src/game/chart.cpp
  src/game/drum_player.cpp
  src/game/vocal_player.cpp
  src/game/crowd.cpp
  src/game/player.cpp
  src/game/light_presets.cpp
  src/game/rules.cpp
  src/game/song_db.cpp
  src/game/foreign_songs.cpp
  src/game/song_setup.cpp
  src/game/venue.cpp
  src/game/p9_director.cpp
  src/game/p9_band.cpp
  src/game/world.cpp
  src/game/world_driver.cpp
  src/input/input.cpp
  src/input/input_selftest.cpp
  src/input/midi_in.cpp
  src/platform/app_icon.cpp
  src/platform/disc_picker.cpp
  src/platform/paths.cpp
  src/render/band_view.cpp
  src/render/char_skin.cpp
  src/render/canvas.cpp
  src/render/core_backend.cpp
  src/render/core_device.cpp
  src/render/char_view.cpp
  src/render/crowd_view.cpp
  src/render/highway.cpp
  src/render/image_enhance.cpp
  src/render/hud_view.cpp
  src/render/material.cpp
  src/render/particles.cpp
  src/render/enhanced_fx.cpp
  src/render/enhanced_lights.cpp
  src/render/post_fx.cpp
  src/render/renderer.cpp
  src/render/scene_gpu.cpp
  src/render/scene_view.cpp
  src/render/shadertest.cpp
  src/render/spirv_compile.cpp
  src/render/spotlight_view.cpp
  src/render/standard_shader.cpp
  src/render/texture_codec.cpp
  src/render/text_layout.cpp
  src/render/track_view.cpp
  src/render/rb_track_view.cpp
  src/render/anim_rate.cpp
  src/render/draw_order.cpp
  src/render/rb_hud_view.cpp
  src/render/ui_view.cpp
  src/render/ui_cloth.cpp
  src/render/venue_view.cpp
  src/scene/anim.cpp
  src/scene/bitmap.cpp
  src/scene/inflate.cpp
  src/scene/milo.cpp
  src/scene/objects.cpp
  src/scene/scenetest.cpp
  src/scene/synth_objects.cpp
  src/script/script.cpp
  src/script/script_builtins.cpp
  src/script/tasks.cpp
  src/scene/ui_objects.cpp
  src/scene/ui_styles.cpp
  src/scene/pc_strings.cpp
  src/scene/world_objects.cpp
  src/tests/scripttest.cpp
  src/ui/career.cpp
  src/ui/campaign.cpp
  src/ui/store.cpp
  src/ui/char_select.cpp
  src/ui/multi_select.cpp
  src/ui/gamepad_panel.cpp
  src/ui/port_draw.cpp
  src/ui/enhanced_panel.cpp
  src/ui/custom_songs_panel.cpp
  src/ui/natives_game.cpp
  src/ui/natives_meta.cpp
  src/ui/rb_natives.cpp
  src/ui/rb_multifocus.cpp
  src/ui/panels.cpp
  src/ui/port_screens.cpp
  src/ui/screen_text.cpp
  src/ui/script_classes.cpp
  src/ui/ui_manager.cpp
  src/tests/selftest.cpp
  src/tests/sfxtest.cpp
  src/tests/videotest.cpp
  src/tests/facefxtest.cpp
  src/tests/uitest.cpp
  src/tests/walktest.cpp
  src/tests/walktest_career.cpp
  src/tests/venuetest.cpp
  src/tests/director_golden.cpp
  src/tests/venuetest_crowd.cpp
  src/tests/venuetest_camera.cpp
  src/tests/chartest.cpp
  src/tests/chartest_band.cpp
  src/tests/chartest_crowd.cpp
  src/tests/miditest.cpp
  src/video/wmv_player.cpp
)
target_include_directories(gd09 PRIVATE src)
target_link_libraries(gd09 PRIVATE SDL3::SDL3)

# gd-engine-core (GDCORE-008, ../../gd-engine-core/docs/README.md): the shared
# render / audio / platform libraries, static, as gd-game-01 links them.
# Linking it does not change the game: gd09 runs its own code ("local")
# unless a core backend is chosen (Enhanced > Performance, or the development
# aids GD09_GRAPHICS_BACKEND / GD09_AUDIO_BACKEND). The launcher module
# (GD09_MODULE, below) takes it through gd09's LINK_LIBRARIES, built in the
# launcher's layout (GDCORE_LAUNCHER_MODULE); the core lists the shared
# libraries and licences the packages must carry in <build>/gdcore-runtime.txt
# (gd-engine-launcher/scripts/build.sh ship_core_runtime).
option(GD09_MODULE "Also build gd09 as a Guitar Dream Universal Launcher module" OFF)
set(GDCORE_LAUNCHER_MODULE ${GD09_MODULE})
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-core ${CMAKE_CURRENT_BINARY_DIR}/gd-engine-core)
target_link_libraries(gd09 PRIVATE gdcore)
# The core's sdl3 and vulkan backends take SPIR-V. gd01 compiles its shaders
# at build time (gdcore_spirv_shaders); GH2 builds its standard shader per
# material key, millions of permutations known only once a disc is loaded,
# so gd09 compiles them when a program is made (src/render/spirv_compile.cpp)
# with glslang, the release gd-engine-core pins for its gdcore_shaderc (its
# GLSL front end and SPIR-V back end only: no HLSL, no optimiser). Without
# it (GD09_RUNTIME_SPIRV OFF) sdl3 and vulkan fall back to local.
option(GD09_RUNTIME_SPIRV "Compile gd09's shaders to SPIR-V at run time (the sdl3 / vulkan graphics backends)" ON)
if(GD09_RUNTIME_SPIRV)
  include(${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-core/cmake/gdcore_deps.cmake)  # the pins, in this scope
  gdcore_fetch(GLSLANG gd09_glslang_src)
  set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
  set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
  set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
  set(ENABLE_SPVREMAPPER OFF CACHE BOOL "" FORCE)
  set(ENABLE_PCH OFF CACHE BOOL "" FORCE)
  set(ENABLE_CTEST OFF CACHE BOOL "" FORCE)
  set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
  set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  set(BUILD_EXTERNAL OFF CACHE BOOL "" FORCE)
  add_subdirectory(${gd09_glslang_src} glslang EXCLUDE_FROM_ALL)
  foreach(t glslang MachineIndependent GenericCodeGen OSDependent SPIRV glslang-default-resource-limits)
    if(TARGET ${t})  # upstream code, unchanged: no warnings from it
      target_compile_options(${t} PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)
    endif()
  endforeach()
  target_link_libraries(gd09 PRIVATE glslang::glslang glslang::glslang-default-resource-limits)
  if(TARGET glslang::SPIRV)
    target_link_libraries(gd09 PRIVATE glslang::SPIRV)
  endif()
  target_compile_definitions(gd09 PRIVATE GD09_RUNTIME_SPIRV=1)
  # Its licence, for the packages (build_common.sh, the launcher's build.sh).
  configure_file(${gd09_glslang_src}/LICENSE.txt ${CMAKE_BINARY_DIR}/glslang-LICENSE.txt COPYONLY)
else()
  target_compile_definitions(gd09 PRIVATE GD09_RUNTIME_SPIRV=0)
endif()

# stb_vorbis (third_party/stb_vorbis, pinned; see third_party/README.md):
# the Ogg Vorbis decoder for the .mogg song audio. Built as C, with its own
# warnings silenced (it is upstream code, kept unmodified).
add_library(stb_vorbis STATIC third_party/stb_vorbis/stb_vorbis.c)
target_compile_definitions(stb_vorbis PUBLIC STB_VORBIS_NO_STDIO)
target_include_directories(stb_vorbis SYSTEM PUBLIC third_party/stb_vorbis)
if(MSVC)
  target_compile_options(stb_vorbis PRIVATE /w)
else()
  target_compile_options(stb_vorbis PRIVATE -w)
endif()
set_target_properties(stb_vorbis PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(gd09 PRIVATE stb_vorbis)
# Generic MIDI input (src/input/midi_in.cpp): RtMidi (third_party/rtmidi), desktop only.
if(NOT ANDROID)
  add_subdirectory(third_party/rtmidi)
  target_link_libraries(gd09 PRIVATE gd_rtmidi)
endif()
if(NOT WIN32 AND NOT APPLE)
  target_link_libraries(gd09 PRIVATE m)
endif()

find_package(Threads REQUIRED)
target_link_libraries(gd09 PRIVATE Threads::Threads)

target_compile_definitions(gd09 PRIVATE GD09_VERSION="${PROJECT_VERSION}")

# Rock Band's videos (Bink, src/video/wmv_player.cpp) and sound effects (XMA,
# src/audio/xma_decoder.cpp): FFmpeg's libavformat, libavcodec
# and libavutil as shared libraries, the minimal LGPL build of
# build_common.sh's build_ffmpeg, installed in GD09_FFMPEG_DIR (on Android one
# build per ABI: <dir>/<ABI>/ffmpeg-prefix), or else the system's (pkg-config). The build
# copies the libraries next to the program (Linux: found through RPATH
# $ORIGIN; Windows: the DLLs beside the .exe); build_macos.sh's dylibbundler
# puts them in the .app, and the Android Gradle plugin into the APK. Without
# FFmpeg (GD09_VIDEO OFF) the videos are skipped with a log line and the
# sound effects are silent.
set(GD09_FFMPEG_DIR "" CACHE PATH "FFmpeg install prefix (include/, lib/) for the video player")
if(GD09_FFMPEG_DIR)
  option(GD09_VIDEO "Play GH2's videos and sound effects with FFmpeg" ON)
else()
  option(GD09_VIDEO "Play GH2's videos and sound effects with FFmpeg" OFF)
endif()
if(GD09_VIDEO)
  set(ffmpeg_dir "${GD09_FFMPEG_DIR}")
  if(ANDROID AND ffmpeg_dir)
    set(ffmpeg_dir "${ffmpeg_dir}/${ANDROID_ABI}/ffmpeg-prefix")
  endif()
  if(ffmpeg_dir)
    target_include_directories(gd09 SYSTEM PRIVATE "${ffmpeg_dir}/include")
    foreach(lib avformat avcodec avutil)
      # gd09's FFmpeg carries the build suffix "_gd09" (build_common.sh), so
      # its Bink build never clashes with another module's FFmpeg in the
      # launcher's APK, whose modules share one library folder.
      find_library(GD09_FFMPEG_${lib} NAMES ${lib}_gd09 ${lib} PATHS "${ffmpeg_dir}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
      if(NOT GD09_FFMPEG_${lib})
        message(FATAL_ERROR "GD09_FFMPEG_DIR: no ${lib} library in ${ffmpeg_dir}/lib")
      endif()
      add_library(gd09_ffmpeg_${lib} SHARED IMPORTED)
      if(WIN32)
        file(GLOB dll "${ffmpeg_dir}/bin/${lib}_gd09-*.dll" "${ffmpeg_dir}/bin/${lib}-*.dll")
        list(GET dll 0 dll)
        set_target_properties(gd09_ffmpeg_${lib} PROPERTIES IMPORTED_IMPLIB "${GD09_FFMPEG_${lib}}" IMPORTED_LOCATION "${dll}")
        add_custom_command(TARGET gd09 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${dll}" "$<TARGET_FILE_DIR:gd09>")
      else()
        set_target_properties(gd09_ffmpeg_${lib} PROPERTIES IMPORTED_LOCATION "${GD09_FFMPEG_${lib}}")
        if(NOT APPLE AND NOT ANDROID)
          # The file named by the library's SONAME (libavcodec.so.61), copied next to the program.
          file(GLOB sonames "${ffmpeg_dir}/lib/lib${lib}_gd09.so.[0-9]*" "${ffmpeg_dir}/lib/lib${lib}.so.[0-9]*")
          list(FILTER sonames INCLUDE REGEX "\\.so\\.[0-9]+$")
          add_custom_command(TARGET gd09 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${sonames} "$<TARGET_FILE_DIR:gd09>")
        endif()
      endif()
      target_link_libraries(gd09 PRIVATE gd09_ffmpeg_${lib})
    endforeach()
    if(NOT APPLE AND NOT ANDROID AND NOT WIN32)
      set_target_properties(gd09 PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
    endif()
  else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GD09_FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil)
    target_link_libraries(gd09 PRIVATE PkgConfig::GD09_FFMPEG)
  endif()
  target_compile_definitions(gd09 PRIVATE GD09_VIDEO=1)
  # The GH3 song reader in gd-engine-core (gdcore_gh3, additive-songs wave 2):
  # Rock Band hosts GH3 songs (gd/core/gh3) and its AudioStream decodes GH3's
  # FSB3 / XMA1 stems through the same FFmpeg Rock Band's videos use. The core
  # stays self-contained (no gd-game-09 headers); only the build wires FFmpeg
  # into it. Without this the reader lists GH3 songs and loads charts but plays
  # silence. gh3's xma_stream.cpp guards on GDCORE_GH3_FFMPEG. Mirrors gd04.
  if(TARGET gdcore_gh3)
    target_compile_definitions(gdcore_gh3 PRIVATE GDCORE_GH3_FFMPEG=1)
    if(ffmpeg_dir)
      target_include_directories(gdcore_gh3 SYSTEM PRIVATE "${ffmpeg_dir}/include")
      target_link_libraries(gdcore_gh3 PRIVATE gd09_ffmpeg_avcodec gd09_ffmpeg_avutil)
    else()
      target_link_libraries(gdcore_gh3 PRIVATE PkgConfig::GD09_FFMPEG)
    endif()
  endif()
  message(STATUS "gd09: videos with FFmpeg (${ffmpeg_dir})")
else()
  target_compile_definitions(gd09 PRIVATE GD09_VIDEO=0)
  message(STATUS "gd09: no FFmpeg (GD09_VIDEO OFF): videos are skipped")
endif()

# The Steam Deck download (build_linux_steamdeck.sh): the Linux program with
# the handheld settings as its defaults (gd01's GD01_STEAM_DECK).
option(GD09_STEAM_DECK "Steam Deck build: handheld default settings" OFF)
if(GD09_STEAM_DECK)
  target_compile_definitions(gd09 PRIVATE GD09_STEAM_DECK=1)
endif()

if(MSVC)
  target_compile_options(gd09 PRIVATE /W4 /permissive-)
else()
  target_compile_options(gd09 PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
  # GCC 12 (the Linux download's Ubuntu 22.04 compiler) warns wrongly about
  # `"text" + std::string` (GCC bug 105329); GCC 13 and later are fine.
  target_compile_options(gd09 PRIVATE -Wno-restrict)
endif()

if(MINGW)
  # One less set of DLLs to ship next to the executable.
  target_link_options(gd09 PRIVATE -static-libgcc -static-libstdc++ -static $<$<CONFIG:Release>:-s>)
endif()

if(ANDROID)
  target_link_libraries(gd09 PRIVATE android log)
endif()

# The icon (res/, made by ../tools/make_icons.py from the repo's res/icon_full.jpg):
# the PNG built into the program (window icon, first screen), the .exe's icon
# on Windows, the .app's on macOS. Android's launcher icons are in android/.
set(GD09_ICON_FILES gd09_icon gd09_icon_small)
set(GD09_ICON_SYMBOLS kGd09IconPng kGd09IconSmallPng)
foreach(file symbol IN ZIP_LISTS GD09_ICON_FILES GD09_ICON_SYMBOLS)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp
    COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/res/${file}.png -DOUT=${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp
            -DNAME=${symbol} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/${file}.png ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
    VERBATIM)
  target_sources(gd09 PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp)
endforeach()
# The walk test's STUB whitelist (tests/ui_stubs.txt), built in.
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/ui_stubs_data.cpp
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/tests/ui_stubs.txt -DOUT=${CMAKE_CURRENT_BINARY_DIR}/ui_stubs_data.cpp
          -DNAME=kUiStubsTxt -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/ui_stubs.txt ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
  VERBATIM)
target_sources(gd09 PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/ui_stubs_data.cpp)
if(WIN32)
  enable_language(RC)
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/gd09.rc "1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/res/gd09.ico\"\n")
  target_sources(gd09 PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/gd09.rc)
  set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/gd09.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/gd09.ico)
endif()
if(APPLE)
  target_sources(gd09 PRIVATE res/gd09.icns)
  set_source_files_properties(res/gd09.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()

set_target_properties(gd09 PROPERTIES
  MACOSX_BUNDLE_ICON_FILE gd09.icns
  MACOSX_BUNDLE_BUNDLE_NAME "GD Engine 09"
  MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.mbracali.gd09"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")

# The launcher module (GD09_MODULE=ON; gd-engine-launcher/README.md): gd09 also
# as a shared library, gd-game-09.so / gd-game-09.dll, that the Guitar Dream
# Universal Launcher loads into its own window. The same sources and settings
# as the program above, plus its entry points (src/platform/module_entry.cpp,
# module_explore.cpp: the launcher's model explorer) and the launcher's SDL
# shims (gd_module_shim.h, force-included). The
# program itself is unchanged. On Android the module is libgd-game-09.so in the
# launcher's APK (gd-engine-launcher/scripts/build.sh android); it uses the
# launcher's libSDL3.so, built from the same SDL3 source.
if(GD09_MODULE)
  set(GD09_HOST_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-launcher/sdk" CACHE PATH
      "The launcher's module SDK (gd_host.h, gd_module_shim.h/.cpp)")
  get_target_property(gd09_srcs gd09 SOURCES)
  list(FILTER gd09_srcs EXCLUDE REGEX "\\.(rc|icns)$")
  add_library(gd09_module SHARED ${gd09_srcs} src/platform/module_entry.cpp src/platform/module_explore.cpp
              src/platform/module_songs.cpp
              ${GD09_HOST_SDK}/gd_module_shim.cpp)
  foreach(prop INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS LINK_LIBRARIES LINK_OPTIONS)
    get_target_property(value gd09 ${prop})
    if(value)
      set_property(TARGET gd09_module PROPERTY ${prop} ${value})
    endif()
  endforeach()
  if(GD09_VIDEO AND ffmpeg_dir)
    target_include_directories(gd09_module SYSTEM PRIVATE "${ffmpeg_dir}/include")
  endif()
  target_include_directories(gd09_module PRIVATE ${GD09_HOST_SDK})
  target_compile_definitions(gd09_module PRIVATE GD09_MODULE=1)
  if(MSVC)
    target_compile_options(gd09_module PRIVATE "/FI${GD09_HOST_SDK}/gd_module_shim.h")
  else()
    target_compile_options(gd09_module PRIVATE "SHELL:-include \"${GD09_HOST_SDK}/gd_module_shim.h\"")
  endif()
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # Unique symbols would keep the library loaded after the launcher unloads
    # it, and with it the game's globals of the last run.
    target_compile_options(gd09_module PRIVATE -fno-gnu-unique)
  endif()
  set_target_properties(gd09_module PROPERTIES OUTPUT_NAME gd-game-09 PREFIX ""
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
  if(ANDROID)
    set_target_properties(gd09_module PROPERTIES PREFIX "lib")  # an APK packs lib*.so only
  endif()
  if(NOT WIN32 AND NOT APPLE)
    # FFmpeg next to the module; only gd_game_run exported (not stb_vorbis's).
    set_target_properties(gd09_module PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
    target_link_options(gd09_module PRIVATE -Wl,--exclude-libs,ALL)
  endif()
endif()
