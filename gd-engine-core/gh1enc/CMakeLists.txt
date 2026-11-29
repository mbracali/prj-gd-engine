# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#
# gdcore_gh1enc: reading Guitar Hero Encore: Rocks the 80s (gd-game-03, PS2)
# songs from another game, for the additive-songs mod (gd/core/gh1enc/reader.h),
# mirror of gdcore_gh1 / gdcore_gh2. The Rocks the 80s readers (ISO 9660 + ARK
# archive, songs.dtb, Harmonix MIDI, VGS / PS-ADPCM audio) are promoted here
# from gd-game-03's source, kept in namespace gd::core::gh1enc so a host's own
# identically named types do not clash.
gdcore_area_library(gh1enc
  src/reader.cpp
  src/data/random_file.cpp
  src/data/iso9660.cpp
  src/data/game_data.cpp
  src/data/crypt.cpp
  src/data/dta.cpp
  src/data/midi.cpp
  src/game/song_db.cpp
  src/game/chart.cpp
  src/audio/vgs_stream.cpp)
target_include_directories(gdcore_gh1enc PRIVATE src)
# The chart reader uses std::popcount (C++20). Only the sources need it; the
# public header (reader.h) stays C++17-clean, so consumers keep their standard.
target_compile_features(gdcore_gh1enc PRIVATE cxx_std_20)
# RandomAccessFile and CHD image support (random_file.cpp reads .chd images).
target_link_libraries(gdcore_gh1enc PUBLIC gdcore_platform)
