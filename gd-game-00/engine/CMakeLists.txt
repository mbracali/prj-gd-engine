# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#
# gd-game-00 "The Jam!": the project's own engine (not a re-implementation).
# Renders through gd-engine-core's render Device (Vulkan by default, SDL3 GPU on
# Apple, OpenGL3 as the fallback). Desktop executable `gd00`; with GD00_MODULE=ON
# also the launcher module gd-game-00.so / .dll (gd-engine-launcher/sdk).
cmake_minimum_required(VERSION 3.24)
project(gd00 VERSION 0.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(MSVC)
  add_compile_options(/utf-8)
endif()

option(GD00_MODULE "Also build the launcher module gd-game-00" OFF)

find_package(SDL3 REQUIRED CONFIG)
add_executable(gd00 WIN32 MACOSX_BUNDLE)

# Sources: every .cpp under src/ (parallel feature work adds files without
# editing this list). module_entry.cpp belongs to the module only.
file(GLOB_RECURSE gd00_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
list(FILTER gd00_sources EXCLUDE REGEX "/platform/module_entry\\.cpp$")
target_sources(gd00 PRIVATE ${gd00_sources})
target_include_directories(gd00 PRIVATE src)
target_include_directories(gd00 SYSTEM PRIVATE third_party/stb)
# The game's version (window title): game-info.yaml's guitar_dream_version.
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/../game-info.yaml gd00_version_line REGEX "^guitar_dream_version:")
string(REGEX REPLACE "^guitar_dream_version:[ ]*\"?([^\" ]*)\"?.*$" "\\1" gd00_version "${gd00_version_line}")
if(NOT gd00_version)
  set(gd00_version "${PROJECT_VERSION}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../game-info.yaml)
target_compile_definitions(gd00 PRIVATE GD00_VERSION="${gd00_version}")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(gd00 PRIVATE -Wall -Wextra)
endif()
target_link_libraries(gd00 PRIVATE SDL3::SDL3)

# gd-engine-core: platform / image / audio / render (+ the rb1 song reader).
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-core ${CMAKE_CURRENT_BINARY_DIR}/gd-engine-core)
target_link_libraries(gd00 PRIVATE gdcore)
gdcore_spirv_shaders(gd00 OUTPUT gd00_spirv.h SOURCES src/render/shaders.cpp)

# Guitar Hero III songs (FSB3 / XMA1 stems) need FFmpeg in gd-engine-core's gh3
# reader, as in gd-game-04: give an FFmpeg install prefix (gd-game-04's
# local_build.sh builds one) to enable them. Without it the jukebox leaves
# GH3's songs out (logged).
set(GD00_FFMPEG_DIR "" CACHE PATH "FFmpeg install prefix (include/, lib/) for Guitar Hero III audio")
if(GD00_FFMPEG_DIR AND TARGET gdcore_gh3)
  target_compile_definitions(gdcore_gh3 PRIVATE GDCORE_GH3_FFMPEG=1)
  target_include_directories(gdcore_gh3 SYSTEM PRIVATE "${GD00_FFMPEG_DIR}/include")
  foreach(lib avcodec avutil)
    find_library(GD00_FFMPEG_${lib} NAMES ${lib} PATHS "${GD00_FFMPEG_DIR}/lib" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
    if(NOT GD00_FFMPEG_${lib})
      message(FATAL_ERROR "GD00_FFMPEG_DIR: no ${lib} library in ${GD00_FFMPEG_DIR}/lib")
    endif()
    target_link_libraries(gdcore_gh3 PRIVATE "${GD00_FFMPEG_${lib}}")
  endforeach()
endif()

# Resources next to the program (res/ at run time; the .app's Resources on macOS).
set(gd00_res ${CMAKE_CURRENT_SOURCE_DIR}/res)
if(APPLE)
  set(gd00_res_dst $<TARGET_BUNDLE_CONTENT_DIR:gd00>/Resources/res)
else()
  set(gd00_res_dst $<TARGET_FILE_DIR:gd00>/res)
endif()
add_custom_command(TARGET gd00 POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${gd00_res} ${gd00_res_dst}
  COMMENT "gd00: copying res/")

# The launcher module (same sources + module_entry.cpp + the SDL shims).
if(GD00_MODULE)
  set(GD00_HOST_SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../gd-engine-launcher/sdk" CACHE PATH "The launcher's module SDK")
  add_library(gd00_module SHARED ${gd00_sources} src/platform/module_entry.cpp ${GD00_HOST_SDK}/gd_module_shim.cpp)
  foreach(prop INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS LINK_LIBRARIES LINK_OPTIONS)
    get_target_property(value gd00 ${prop})
    if(value)
      set_property(TARGET gd00_module PROPERTY ${prop} ${value})
    endif()
  endforeach()
  target_include_directories(gd00_module PRIVATE ${GD00_HOST_SDK} ${CMAKE_BINARY_DIR}/gdcore_shaders/gd00)
  target_include_directories(gd00_module SYSTEM PRIVATE third_party/stb)  # copied above without SYSTEM
  target_compile_definitions(gd00_module PRIVATE GD00_MODULE=1)
  if(MSVC)
    target_compile_options(gd00_module PRIVATE "/FI${GD00_HOST_SDK}/gd_module_shim.h")
  else()
    target_compile_options(gd00_module PRIVATE "SHELL:-include \"${GD00_HOST_SDK}/gd_module_shim.h\"")
  endif()
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(gd00_module PRIVATE -fno-gnu-unique)
  endif()
  add_dependencies(gd00_module gd00)
  set_target_properties(gd00_module PROPERTIES OUTPUT_NAME gd-game-00 PREFIX ""
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
  if(NOT WIN32 AND NOT APPLE)
    set_target_properties(gd00_module PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN")
    target_link_options(gd00_module PRIVATE -Wl,--exclude-libs,ALL)
  endif()
endif()
