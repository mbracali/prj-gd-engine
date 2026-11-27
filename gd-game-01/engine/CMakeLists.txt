cmake_minimum_required(VERSION 3.24)
project(gd01 VERSION 1.1.15 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

if(ANDROID)
  # Android (engine/build_android.sh): SDL3 built from source next to the game
  # as libSDL3.so; the game is libgd01.so, loaded by the Java activity
  # (android/app/src/main/java/io/github/mbracali/gd01/GD01Activity.java).
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  add_subdirectory(${GD01_SDL3_SOURCE} SDL3 EXCLUDE_FROM_ALL)
  add_library(gd01 SHARED)
else()
  find_package(SDL3 REQUIRED CONFIG)
  add_executable(gd01 WIN32 MACOSX_BUNDLE)
endif()

target_sources(gd01 PRIVATE
  src/main.cpp
  src/app.cpp
  src/audio/mixer.cpp
  src/audio/adpcm.cpp
  src/audio/spu.cpp
  src/audio/sound_bank.cpp
  src/audio/synth.cpp
  src/audio/crowd_audio.cpp
  src/data/bitmap.cpp
  src/data/dta.cpp
  src/data/game_data.cpp
  src/data/inflate.cpp
  src/data/iso9660.cpp
  src/data/midi.cpp
  src/data/vgs.cpp
  src/game/chart.cpp
  src/game/foreign_songs.cpp
  src/game/player.cpp
  src/game/rules.cpp
  src/game/song_db.cpp
  src/input/input.cpp
  src/input/midi_in.cpp
  src/render/crowd_renderer.cpp
  src/render/gl.cpp
  src/render/highway.cpp
  src/render/post_fx.cpp
  src/render/hdr_output.cpp
  src/render/vk_upscaler.cpp
  src/render/renderer.cpp
  src/render/core_renderer.cpp
  src/render/core_post_fx.cpp
  src/render/scene_renderer.cpp
  src/render/image_enhance.cpp
  src/render/text_layout.cpp
  src/render/track_renderer.cpp
  src/render/venue_renderer.cpp
  src/game/venue_camera.cpp
  src/game/venue_script.cpp
  src/script/script.cpp
  src/scene/anim.cpp
  src/scene/particles.cpp
  src/video/mpeg2.cpp
  src/video/pss.cpp
  src/ui/panel.cpp
  src/ui/select_panels.cpp
  src/ui/tutorial_panel.cpp
  src/ui/game_panels.cpp
  src/ui/career_objects.cpp
  src/game/guitar_anim.cpp
  src/game/guitar_walk.cpp
  src/game/campaign.cpp
  src/data/json.cpp
  src/ui/ui_resources.cpp
  src/ui/pc_strings.cpp
  src/ui/gamepad_panel.cpp
  src/ui/custom_songs_panel.cpp
  src/ui/ui_system.cpp
  src/platform/gpu_select.cpp
  src/platform/paths.cpp
  src/platform/app_icon.cpp
  src/scene/character.cpp
  src/scene/clip.cpp
  src/scene/scene.cpp
)
target_include_directories(gd01 PRIVATE src)
target_link_libraries(gd01 PRIVATE SDL3::SDL3)

# gd-engine-core (GDCORE-001, ../../gd-engine-core/docs/README.md): the
# shared platform / image / audio / render libraries, static. Linking it does
# not change the game: gd01 runs its own code ("local") unless the player
# picks a core backend in Enhanced > Performance.
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-core ${CMAKE_CURRENT_BINARY_DIR}/gd-engine-core)
target_link_libraries(gd01 PRIVATE gdcore)
# Additive songs wave 2: GH1 hosts GH2, Rocks the 80s (gdcore_gh1enc), GH3
# (gdcore_gh3) and Rock Band 1 (gdcore_rb1). All four reader areas come in
# transitively through `gdcore`, so no extra link is needed for them. GH3 is the
# exception: its AudioStream decodes GH3's FSB3 / XMA1 stems through FFmpeg
# (libavcodec, libavutil), exactly as gd-game-04 wires it. Without this wiring
# gdcore_gh3 lists songs and loads charts but plays silence (gh3's
# xma_stream.cpp guards on GDCORE_GH3_FFMPEG). GH1 has no videos of its own, so
# only the reader is wired. Point GD01_GH3_FFMPEG_DIR at an FFmpeg prefix
# (build_common.sh's build_ffmpeg) or leave it empty to use the system's
# (pkg-config); with neither, GH3 additive songs still load but are silent.
if(TARGET gdcore_gh3)
  set(GD01_GH3_FFMPEG_DIR "" CACHE PATH "FFmpeg install prefix for the GH3 additive-songs audio reader")
  set(gd01_gh3_ffmpeg_dir "${GD01_GH3_FFMPEG_DIR}")
  if(ANDROID AND gd01_gh3_ffmpeg_dir)
    set(gd01_gh3_ffmpeg_dir "${gd01_gh3_ffmpeg_dir}/${ANDROID_ABI}/ffmpeg-prefix")
  endif()
  if(gd01_gh3_ffmpeg_dir)
    target_compile_definitions(gdcore_gh3 PRIVATE GDCORE_GH3_FFMPEG=1)
    target_include_directories(gdcore_gh3 SYSTEM PRIVATE "${gd01_gh3_ffmpeg_dir}/include")
    foreach(lib avcodec avutil)
      find_library(GD01_GH3_FFMPEG_${lib} NAMES ${lib} PATHS "${gd01_gh3_ffmpeg_dir}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
      if(NOT GD01_GH3_FFMPEG_${lib})
        message(FATAL_ERROR "GD01_GH3_FFMPEG_DIR: no ${lib} library in ${gd01_gh3_ffmpeg_dir}/lib")
      endif()
      add_library(gd01_ffmpeg_${lib} SHARED IMPORTED)
      if(WIN32)
        file(GLOB dll "${gd01_gh3_ffmpeg_dir}/bin/${lib}-*.dll")
        set_target_properties(gd01_ffmpeg_${lib} PROPERTIES IMPORTED_IMPLIB "${GD01_GH3_FFMPEG_${lib}}" IMPORTED_LOCATION "${dll}")
        add_custom_command(TARGET gd01 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${dll}" "$<TARGET_FILE_DIR:gd01>")
      else()
        set_target_properties(gd01_ffmpeg_${lib} PROPERTIES IMPORTED_LOCATION "${GD01_GH3_FFMPEG_${lib}}")
        if(NOT APPLE AND NOT ANDROID)
          # The file named by the library's SONAME (libavcodec.so.61), copied next to the program.
          file(GLOB sonames "${gd01_gh3_ffmpeg_dir}/lib/lib${lib}.so.[0-9]*")
          list(FILTER sonames INCLUDE REGEX "\\.so\\.[0-9]+$")
          add_custom_command(TARGET gd01 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${sonames} "$<TARGET_FILE_DIR:gd01>")
        endif()
      endif()
      target_link_libraries(gdcore_gh3 PRIVATE gd01_ffmpeg_${lib})
    endforeach()
    if(NOT APPLE AND NOT ANDROID AND NOT WIN32)
      set_target_properties(gd01 PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
    endif()
    message(STATUS "gd01: GH3 additive-songs audio with FFmpeg (${gd01_gh3_ffmpeg_dir})")
  else()
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
      pkg_check_modules(GD01_GH3_FFMPEG IMPORTED_TARGET libavcodec libavutil)
    endif()
    if(TARGET PkgConfig::GD01_GH3_FFMPEG)
      target_compile_definitions(gdcore_gh3 PRIVATE GDCORE_GH3_FFMPEG=1)
      target_link_libraries(gdcore_gh3 PRIVATE PkgConfig::GD01_GH3_FFMPEG)
      message(STATUS "gd01: GH3 additive-songs audio with system FFmpeg (pkg-config)")
    else()
      message(STATUS "gd01: no FFmpeg for GH3 additive songs: GH3 songs load charts but play silence")
    endif()
  endif()
endif()
# The SPIR-V of the core renderer's shaders (the gd shader dialect's k<Name>Vs /
# k<Name>Fs strings), compiled at build time for the SDL3 GPU and Vulkan
# backends: core_renderer_spirv.h (k<Name>VsSpirv...), on the include path
# (gd-engine-core/docs/render.md section 3.3).
gdcore_spirv_shaders(gd01 OUTPUT core_renderer_spirv.h SOURCES src/render/core_renderer.cpp src/render/core_post_fx.cpp DEFINES GD_HDR=0)
# The post-processing's HDR variants (core_post_fx.cpp with GD_HDR 1), in namespace gd01_hdr.
gdcore_spirv_shaders(gd01 OUTPUT core_post_fx_hdr_spirv.h SOURCES src/render/core_post_fx.cpp NAMESPACE gd01_hdr DEFINES GD_HDR=1)

# AI upscaling (render/vk_upscaler.cpp): Vulkan loaded at run time through
# volk, AMD FidelityFX FSR 3.1 (third_party/fidelityfx) and, on Linux x86-64,
# NVIDIA DLSS (third_party/dlss: the NGX static library and the DLSS model
# library, copied next to the executable).
if(ANDROID)
  # No Vulkan upscalers on Android (FSR 3.1 / DLSS 4 need the desktop GL
  # interop): the stub reports them unavailable.
  get_target_property(GD01_SRC gd01 SOURCES)
  list(REMOVE_ITEM GD01_SRC src/render/vk_upscaler.cpp)
  set_target_properties(gd01 PROPERTIES SOURCES "${GD01_SRC}")
  target_sources(gd01 PRIVATE src/render/vk_upscaler_stub.cpp src/platform/android_data.cpp)
  target_compile_definitions(gd01 PRIVATE GD01_DLSS=0)
  target_link_libraries(gd01 PRIVATE android log)
else()
# Generic MIDI input (src/input/midi_in.cpp): RtMidi, desktop only.
add_subdirectory(third_party/rtmidi)
target_link_libraries(gd01 PRIVATE gd_rtmidi)
add_subdirectory(third_party/fidelityfx)
target_include_directories(gd01 SYSTEM PRIVATE third_party/vulkan third_party/volk third_party/fidelityfx/include)
target_link_libraries(gd01 PRIVATE ffx_fsr3 volk ${CMAKE_DL_LIBS})
set(GD01_DLSS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/dlss)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64" AND EXISTS ${GD01_DLSS_DIR}/lib/Linux_x86_64/libnvsdk_ngx.a)
  target_compile_definitions(gd01 PRIVATE GD01_DLSS=1)
  target_include_directories(gd01 SYSTEM PRIVATE ${GD01_DLSS_DIR}/include)
  target_link_libraries(gd01 PRIVATE ${GD01_DLSS_DIR}/lib/Linux_x86_64/libnvsdk_ngx.a)
  file(GLOB GD01_DLSS_MODEL ${GD01_DLSS_DIR}/lib/Linux_x86_64/libnvidia-ngx-dlss.so.*)
  add_custom_command(TARGET gd01 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${GD01_DLSS_MODEL} $<TARGET_FILE_DIR:gd01>)
elseif(MSVC AND EXISTS ${GD01_DLSS_DIR}/lib/Windows_x86_64/x64/nvsdk_ngx_s.lib)
  # Windows: NVIDIA ships the NGX library for MSVC only (not in the MinGW
  # build); add lib/Windows_x86_64 from the DLSS SDK to third_party/dlss.
  target_compile_definitions(gd01 PRIVATE GD01_DLSS=1)
  target_include_directories(gd01 SYSTEM PRIVATE ${GD01_DLSS_DIR}/include)
  target_link_libraries(gd01 PRIVATE ${GD01_DLSS_DIR}/lib/Windows_x86_64/x64/nvsdk_ngx_s.lib)
  add_custom_command(TARGET gd01 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${GD01_DLSS_DIR}/lib/Windows_x86_64/rel/nvngx_dlss.dll $<TARGET_FILE_DIR:gd01>)
else()
  target_compile_definitions(gd01 PRIVATE GD01_DLSS=0)
endif()
endif()  # NOT ANDROID

target_compile_definitions(gd01 PRIVATE GD01_VERSION="${PROJECT_VERSION}")

# The Steam Deck download (build_linux_steamdeck.sh): the Linux program with
# the handheld settings as its defaults (app.cpp profileValues).
option(GD01_STEAM_DECK "Steam Deck build: handheld default settings" OFF)
if(GD01_STEAM_DECK)
  target_compile_definitions(gd01 PRIVATE GD01_STEAM_DECK=1)
endif()

if(MSVC)
  target_compile_options(gd01 PRIVATE /W4 /permissive-)
else()
  target_compile_options(gd01 PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MINGW)
  # One less set of DLLs to ship next to the executable.
  target_link_options(gd01 PRIVATE -static-libgcc -static-libstdc++ -static $<$<CONFIG:Release>:-s>)
endif()

# The icon (res/, made by tools/make_icons.py from the repo's res/icon_full.jpg):
# the PNG built into the program (window icon, first screen), the .exe's icon
# on Windows, the .app's on macOS. Android's launcher icons are in android/.
set(GD01_ICON_FILES gd01_icon gd01_icon_small)
set(GD01_ICON_SYMBOLS kGd01IconPng kGd01IconSmallPng)
foreach(file symbol IN ZIP_LISTS GD01_ICON_FILES GD01_ICON_SYMBOLS)
  add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp
    COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/res/${file}.png -DOUT=${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp
            -DNAME=${symbol} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/${file}.png ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_file.cmake
    VERBATIM)
  target_sources(gd01 PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/${file}_data.cpp)
endforeach()
if(WIN32)
  enable_language(RC)
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/gd01.rc "1 ICON \"${CMAKE_CURRENT_SOURCE_DIR}/res/gd01.ico\"\n")
  target_sources(gd01 PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/gd01.rc)
  set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/gd01.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/gd01.ico)
endif()
if(APPLE)
  target_sources(gd01 PRIVATE res/gd01.icns)
  set_source_files_properties(res/gd01.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()

set_target_properties(gd01 PROPERTIES
  MACOSX_BUNDLE_ICON_FILE gd01.icns
  MACOSX_BUNDLE_BUNDLE_NAME "GD Engine 01"
  MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.mbracali.gd01"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
