# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#
# gdcore_rb1: reading Rock Band 1 (gd-game-05, Xbox 360) songs from another
# game, for the additive-songs mod (gd/core/rb1/reader.h), the Rock Band sibling
# of gdcore_gh2. The readers (Xbox 360 ARK archive, songs/gen/songs.dtb,
# Harmonix MIDI, .mogg Ogg Vorbis via stb_vorbis — AES-128-CTR decrypted in
# memory) are promoted here from gd-game-05's source, kept in namespace
# gd::core::rb1 so a host's own identically named types do not clash.
gdcore_area_library(rb1
  src/reader.cpp
  src/data/game_data.cpp
  src/data/crypt.cpp
  src/data/aes128.cpp
  src/data/mogg.cpp
  src/data/dta.cpp
  src/data/xbox_bitmap.cpp
  src/data/midi.cpp
  src/game/song_db.cpp
  src/game/chart.cpp
  src/audio/vorbis_stream.cpp
  src/third_party/stb_vorbis/stb_vorbis.c)
target_include_directories(gdcore_rb1 PRIVATE src src/third_party/stb_vorbis)
# Third-party stb_vorbis: silence its warnings (not our code).
set_source_files_properties(src/third_party/stb_vorbis/stb_vorbis.c PROPERTIES COMPILE_OPTIONS "-w")
# The chart reader uses std::popcount (C++20); the public header stays C++17.
target_compile_features(gdcore_rb1 PRIVATE cxx_std_20)
# stb_vorbis: no file IO (the mogg is decoded from memory).
target_compile_definitions(gdcore_rb1 PRIVATE STB_VORBIS_NO_STDIO)
target_link_libraries(gdcore_rb1 PUBLIC gdcore_platform)
