# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#
# gdcore_gh3: reading Guitar Hero III: Legends of Rock (gd-game-04, Xbox 360,
# Neversoft engine) songs from another game, for the additive-songs mod
# (gd/core/gh3/reader.h), mirror of gdcore_gh2. The GH3 readers (XDVDFS +
# compressed PAK, the QB song list, the compiled .mid.qb chart, FSB3 / XMA1
# audio via FFmpeg) are promoted here from gd-game-04's source, kept in the
# nested namespace gd::core::gh3::g3 so a host's own identically named types
# (and this reader's public Disc) do not clash.
gdcore_area_library(gh3
  src/reader.cpp
  src/data/disc.cpp
  src/data/xdvdfs.cpp
  src/data/random_file.cpp
  src/data/inflate.cpp
  src/data/pak.cpp
  src/data/qb.cpp
  src/data/qbkey.cpp
  src/data/fsb.cpp
  src/script/globals.cpp
  src/script/pc_strings.cpp
  src/game/song_db.cpp
  src/game/chart.cpp
  src/game/note_track.cpp
  src/game/tuning.cpp
  src/audio/xma_stream.cpp
  src/audio/song_stream.cpp)
target_include_directories(gdcore_gh3 PRIVATE src)
# The chart / note reader uses std::popcount (C++20); the public header stays C++17.
target_compile_features(gdcore_gh3 PRIVATE cxx_std_20)
# RandomFile and CHD image support (random_file.cpp reads .chd images).
target_link_libraries(gdcore_gh3 PUBLIC gdcore_platform)
# FFmpeg (the XMA decoder) is wired in by the host game's build when it has it
# (gd-game-04 passes GDCORE_GH3_FFMPEG + the libav headers/libraries to this
# target). Without it the audio stream reports an error and plays silence; the
# core still builds and the song list and charts still work.
