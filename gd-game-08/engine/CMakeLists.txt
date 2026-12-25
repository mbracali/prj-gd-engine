# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
cmake_minimum_required(VERSION 3.24)
project(gd08 VERSION 0.0.1 LANGUAGES C CXX)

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
  # as libSDL3.so; the game is libgd08.so, loaded by the Java activity
  # (android/app/src/main/java/io/github/mbracali/gd08/GD08Activity.java).
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  add_subdirectory(${GD08_SDL3_SOURCE} SDL3 EXCLUDE_FROM_ALL)
  add_library(gd08 SHARED)
else()
  find_package(SDL3 REQUIRED CONFIG)
  add_executable(gd08 WIN32 MACOSX_BUNDLE)
endif()

target_sources(gd08 PRIVATE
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
target_include_directories(gd08 PRIVATE src)
target_link_libraries(gd08 PRIVATE SDL3::SDL3)

# gd-engine-core (GDCORE-008, ../../gd-engine-core/docs/README.md): the shared
# render / audio / platform libraries, static, as gd-game-01 links them.
# Linking it does not change the game: gd08 runs its own code ("local")
# unless a core backend is chosen (Enhanced > Performance, or the development
# aids GD08_GRAPHICS_BACKEND / GD08_AUDIO_BACKEND). The launcher module
# (GD08_MODULE, below) takes it through gd08's LINK_LIBRARIES, built in the
# launcher's layout (GDCORE_LAUNCHER_MODULE); the core lists the shared
# libraries and licences the packages must carry in <build>/gdcore-runtime.txt
# (gd-engine-launcher/scripts/build.sh ship_core_runtime).
option(GD08_MODULE "Also build gd08 as a Guitar Dream Universal Launcher module" OFF)
set(GDCORE_LAUNCHER_MODULE ${GD08_MODULE})
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-core ${CMAKE_CURRENT_BINARY_DIR}/gd-engine-core)
target_link_libraries(gd08 PRIVATE gdcore)
# The core's sdl3 and vulkan backends take SPIR-V. gd01 compiles its shaders
# at build time (gdcore_spirv_shaders); GH2 builds its standard shader per
# material key, millions of permutations known only once a disc is loaded,
# so gd08 compiles them when a program is made (src/render/spirv_compile.cpp)
# with glslang, the release gd-engine-core pins for its gdcore_shaderc (its
# GLSL front end and SPIR-V back end only: no HLSL, no optimiser). Without
# it (GD08_RUNTIME_SPIRV OFF) sdl3 and vulkan fall back to local.
option(GD08_RUNTIME_SPIRV "Compile gd08's shaders to SPIR-V at run time (the sdl3 / vulkan graphics backends)" ON)
if(GD08_RUNTIME_SPIRV)
  include(${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-core/cmake/gdcore_deps.cmake)  # the pins, in this scope
  gdcore_fetch(GLSLANG gd08_glslang_src)
  set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
  set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
  set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
  set(ENABLE_SPVREMAPPER OFF CACHE BOOL "" FORCE)
  set(ENABLE_PCH OFF CACHE BOOL "" FORCE)
  set(ENABLE_CTEST OFF CACHE BOOL "" FORCE)
  set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
  set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  set(BUILD_EXTERNAL OFF CACHE BOOL "" FORCE)
  add_subdirectory(${gd08_glslang_src} glslang EXCLUDE_FROM_ALL)
  foreach(t glslang MachineIndependent GenericCodeGen OSDependent SPIRV glslang-default-resource-limits)
    if(TARGET ${t})  # upstream code, unchanged: no warnings from it
      target_compile_options(${t} PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)
    endif()
  endforeach()
  target_link_libraries(gd08 PRIVATE glslang::glslang glslang::glslang-default-resource-limits)
  if(TARGET glslang::SPIRV)
    target_link_libraries(gd08 PRIVATE glslang::SPIRV)
  endif()
  target_compile_definitions(gd08 PRIVATE GD08_RUNTIME_SPIRV=1)
  # Its licence, for the packages (build_common.sh, the launcher's build.sh).
  configure_file(${gd08_glslang_src}/LICENSE.txt ${CMAKE_BINARY_DIR}/glslang-LICENSE.txt COPYONLY)
else()
  target_compile_definitions(gd08 PRIVATE GD08_RUNTIME_SPIRV=0)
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
target_link_libraries(gd08 PRIVATE stb_vorbis)
# Generic MIDI input (src/input/midi_in.cpp): RtMidi (third_party/rtmidi), desktop only.
if(NOT ANDROID)
  add_subdirectory(third_party/rtmidi)
  target_link_libraries(gd08 PRIVATE gd_rtmidi)
endif()
if(NOT WIN32 AND NOT APPLE)
  target_link_libraries(gd08 PRIVATE m)
endif()

find_package(Threads REQUIRED)
target_link_libraries(gd08 PRIVATE Threads::Threads)

target_compile_definitions(gd08 PRIVATE GD08_VERSION="${PROJECT_VERSION}")

# Rock Band's videos (Bink, src/video/wmv_player.cpp) and sound effects (XMA,
# src/audio/xma_decoder.cpp): FFmpeg's libavformat, libavcodec
# and libavutil as shared libraries, the minimal LGPL build of
# build_common.sh's build_ffmpeg, installed in GD08_FFMPEG_DIR (on Android one
# build per ABI: <dir>/<ABI>/ffmpeg-prefix), or else the system's (pkg-config). The build
# copies the libraries next to the program (Linux: found through RPATH
# $ORIGIN; Windows: the DLLs beside the .exe); build_macos.sh's dylibbundler
# puts them in the .app, and the Android Gradle plugin into the APK. Without
# FFmpeg (GD08_VIDEO OFF) the videos are skipped with a log line and the
# sound effects are silent.
set(GD08_FFMPEG_DIR "" CACHE PATH "FFmpeg install prefix (include/, lib/) for the video player")
if(GD08_FFMPEG_DIR)
  option(GD08_VIDEO "Play GH2's videos and sound effects with FFmpeg" ON)
else()
  option(GD08_VIDEO "Play GH2's videos and sound effects with FFmpeg" OFF)
endif()
if(GD08_VIDEO)
  set(ffmpeg_dir "${GD08_FFMPEG_DIR}")
  if(ANDROID AND ffmpeg_dir)
    set(ffmpeg_dir "${ffmpeg_dir}/${ANDROID_ABI}/ffmpeg-prefix")
  endif()
  if(ffmpeg_dir)
    target_include_directories(gd08 SYSTEM PRIVATE "${ffmpeg_dir}/include")
    foreach(lib avformat avcodec avutil)
      # gd08's FFmpeg carries the build suffix "_gd08" (build_common.sh), so
      # its Bink build never clashes with another module's FFmpeg in the
      # launcher's APK, whose modules share one library folder.
      find_library(GD08_FFMPEG_${lib} NAMES ${lib}_gd08 ${lib} PATHS "${ffmpeg_dir}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
      if(NOT GD08_FFMPEG_${lib})
        message(FATAL_ERROR "GD08_FFMPEG_DIR: no ${lib} library in ${ffmpeg_dir}/lib")
      endif()
      add_library(gd08_ffmpeg_${lib} SHARED IMPORTED)
      if(WIN32)
        file(GLOB dll "${ffmpeg_dir}/bin/${lib}_gd08-*.dll" "${ffmpeg_dir}/bin/${lib}-*.dll")
        list(GET dll 0 dll)
        set_target_properties(gd08_ffmpeg_${lib} PROPERTIES IMPORTED_IMPLIB "${GD08_FFMPEG_${lib}}" IMPORTED_LOCATION "${dll}")
        add_custom_command(TARGET gd08 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${dll}" "$<TARGET_FILE_DIR:gd08>")
      else()
        set_target_properties(gd08_ffmpeg_${lib} PROPERTIES IMPORTED_LOCATION "${GD08_FFMPEG_${lib}}")
        if(NOT APPLE AND NOT ANDROID)
          # The file named by the library's SONAME (libavcodec.so.61), copied next to the program.
          file(GLOB sonames "${ffmpeg_dir}/lib/lib${lib}_gd08.so.[0-9]*" "${ffmpeg_dir}/lib/lib${lib}.so.[0-9]*")
          list(FILTER sonames INCLUDE REGEX "\\.so\\.[0-9]+$")
          add_custom_command(TARGET gd08 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${sonames} "$<TARGET_FILE_DIR:gd08>")
        endif()
      endif()
      target_link_libraries(gd08 PRIVATE gd08_ffmpeg_${lib})
    endforeach()
    if(NOT APPLE AND NOT ANDROID AND NOT WIN32)
      set_target_properties(gd08 PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
    endif()
  else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GD08_FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil)
    target_link_libraries(gd08 PRIVATE PkgConfig::GD08_FFMPEG)
  endif()
  target_compile_definitions(gd08 PRIVATE GD08_VIDEO=1)
  # The GH3 song reader in gd-engine-core (gdcore_gh3, additive-songs wave 2):
  # Rock Band hosts GH3 songs (gd/core/gh3) and its AudioStream decodes GH3's
  # FSB3 / XMA1 stems through the same FFmpeg Rock Band's videos use. The core
  # stays self-contained (no gd-game-08 headers); only the build wires FFmpeg
  # into it. Without this the reader lists GH3 songs and loads charts but plays
  # silence. gh3's xma_stream.cpp guards on GDCORE_GH3_FFMPEG. Mirrors gd04.
  if(TARGET gdcore_gh3)
    target_compile_definitions(gdcore_gh3 PRIVATE GDCORE_GH3_FFMPEG=1)
    if(ffmpeg_dir)
      target_include_directories(gdcore_gh3 SYSTEM PRIVATE "${ffmpeg_dir}/include")
      target_link_libraries(gdcore_gh3 PRIVATE gd08_ffmpeg_avcodec gd08_ffmpeg_avutil)
    else()
      target_link_libraries(gdcore_gh3 PRIVATE PkgConfig::GD08_FFMPEG)
    endif()
  endif()
  message(STATUS "gd08: videos with FFmpeg (${ffmpeg_dir})")
else()
  target_compile_definitions(gd08 PRIVATE GD08_VIDEO=0)
  message(STATUS "gd08: no FFmpeg (GD08_VIDEO OFF): videos are skipped")
endif()

# The Steam Deck download (build_linux_steamdeck.sh): the Linux program with
# the handheld settings as its defaults (gd01's GD01_STEAM_DECK).
option(GD08_STEAM_DECK "Steam Deck build: handheld default settings" OFF)
if(GD08_STEAM_DECK)
  target_compile_definitions(gd08 PRIVATE GD08_STEAM_DECK=1)
endif()

if(MSVC)
  target_compile_options(gd08 PRIVATE /W4 /permissive-)
else()
  target_compile_options(gd08 PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 13)
  # GCC 12 (the Linux download's Ubuntu 22.04 compiler) warns wrongly about
  # `"text" + std::string` (GCC bug 105329); GCC 13 and later are fine.
  target_compile_options(gd08 PRIVATE -Wno-restrict)
endif()

if(MINGW)
  # One less set of DLLs to ship next to the executable.
  target_link_options(gd08 PRIVATE -static-libgcc -static-libstdc++ -static $<$<CONFIG:Release>:-s>)
endif()

if(ANDROID)
  target_link_libraries(gd08 PRIVATE android log)
endif()

# The icon (res/, made by ../tools/make_icons.py from the repo's res/icon_full.jpg):
# the PNG built into the program (window icon, first screen), the .exe's icon
# on Windows, the .app's on macOS. Android's launcher icons are in android/.
set(GD08_ICON_FILES gd08_icon gd08_icon_small)
set(GD08_ICON_SYMBOLS kGd08IconPng kGd08IconSmallPng)
foreach(file symbol IN ZIP_LISTS GD08_ICON_FILES GD08_ICON_SYMBOLS)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp
    COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/res/${file}.png -DOUT=${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp
            -DNAME=${symbol} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/${file}.png ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
    VERBATIM)
  target_sources(gd08 PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp)
endforeach()
# The walk test's STUB whitelist (tests/ui_stubs.txt), built in.
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/ui_stubs_data.cpp
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/tests/ui_stubs.txt -DOUT=${CMAKE_CURRENT_BINARY_DIR}/ui_stubs_data.cpp
          -DNAME=kUiStubsTxt -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/ui_stubs.txt ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
  VERBATIM)
target_sources(gd08 PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/ui_stubs_data.cpp)
if(WIN32)
  enable_language(RC)
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/gd08.rc "1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/res/gd08.ico\"\n")
  target_sources(gd08 PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/gd08.rc)
  set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/gd08.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/gd08.ico)
endif()
if(APPLE)
  target_sources(gd08 PRIVATE res/gd08.icns)
  set_source_files_properties(res/gd08.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()

set_target_properties(gd08 PROPERTIES
  MACOSX_BUNDLE_ICON_FILE gd08.icns
  MACOSX_BUNDLE_BUNDLE_NAME "GD Engine 08"
  MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.mbracali.gd08"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")

# The launcher module (GD08_MODULE=ON; gd-engine-launcher/README.md): gd08 also
# as a shared library, gd-game-08.so / gd-game-08.dll, that the Guitar Dream
# Universal Launcher loads into its own window. The same sources and settings
# as the program above, plus its entry points (src/platform/module_entry.cpp,
# module_explore.cpp: the launcher's model explorer) and the launcher's SDL
# shims (gd_module_shim.h, force-included). The
# program itself is unchanged. On Android the module is libgd-game-08.so in the
# launcher's APK (gd-engine-launcher/scripts/build.sh android); it uses the
# launcher's libSDL3.so, built from the same SDL3 source.
if(GD08_MODULE)
  set(GD08_HOST_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-launcher/sdk" CACHE PATH
      "The launcher's module SDK (gd_host.h, gd_module_shim.h/.cpp)")
  get_target_property(gd08_srcs gd08 SOURCES)
  list(FILTER gd08_srcs EXCLUDE REGEX "\\.(rc|icns)$")
  add_library(gd08_module SHARED ${gd08_srcs} src/platform/module_entry.cpp src/platform/module_explore.cpp
              src/platform/module_songs.cpp
              ${GD08_HOST_SDK}/gd_module_shim.cpp)
  foreach(prop INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS LINK_LIBRARIES LINK_OPTIONS)
    get_target_property(value gd08 ${prop})
    if(value)
      set_property(TARGET gd08_module PROPERTY ${prop} ${value})
    endif()
  endforeach()
  if(GD08_VIDEO AND ffmpeg_dir)
    target_include_directories(gd08_module SYSTEM PRIVATE "${ffmpeg_dir}/include")
  endif()
  target_include_directories(gd08_module PRIVATE ${GD08_HOST_SDK})
  target_compile_definitions(gd08_module PRIVATE GD08_MODULE=1)
  if(MSVC)
    target_compile_options(gd08_module PRIVATE "/FI${GD08_HOST_SDK}/gd_module_shim.h")
  else()
    target_compile_options(gd08_module PRIVATE "SHELL:-include \"${GD08_HOST_SDK}/gd_module_shim.h\"")
  endif()
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # Unique symbols would keep the library loaded after the launcher unloads
    # it, and with it the game's globals of the last run.
    target_compile_options(gd08_module PRIVATE -fno-gnu-unique)
  endif()
  set_target_properties(gd08_module PROPERTIES OUTPUT_NAME gd-game-08 PREFIX ""
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
  if(ANDROID)
    set_target_properties(gd08_module PROPERTIES PREFIX "lib")  # an APK packs lib*.so only
  endif()
  if(NOT WIN32 AND NOT APPLE)
    # FFmpeg next to the module; only gd_game_run exported (not stb_vorbis's).
    set_target_properties(gd08_module PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
    target_link_options(gd08_module PRIVATE -Wl,--exclude-libs,ALL)
  endif()
endif()
