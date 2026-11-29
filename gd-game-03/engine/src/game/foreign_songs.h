// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Additive songs (GDALL-042, wave 2): playing another game's songs inside Rocks
// the 80s. The launcher shares the discs the player exposed; here Rocks the 80s
// opens each one through gd-engine-core's reader (gd/core/gh1/reader.h for
// Guitar Hero 1, gd/core/gh2/reader.h for Guitar Hero 2, gd/core/gh3/reader.h
// for Guitar Hero III, gd/core/rb1/reader.h for Rock Band 1) and turns its songs
// into Rocks the 80s SongInfo entries, charts and audio. Rocks the 80s's mixer
// only plays VGS (PS-ADPCM), so the foreign audio is transcoded to VGS in
// memory (the gd-game-01 host path); the chart is rebuilt as a native chart and
// the on-stage band animates from the shared MIDI. Nothing is extracted to disk.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "data/bytes.h"
#include "game/chart.h"
#include "game/song_db.h"

namespace gd::core::gh1 {
class Disc;
}
namespace gd::core::gh2 {
class Disc;
}
namespace gd::core::gh3 {
class Disc;
}
namespace gd::core::rb1 {
class Disc;
}

// One foreign disc Rocks the 80s opened for this run, tagged with the source
// game so loadForeignChart / loadForeignVgs / loadForeignMidi switch on the
// kind. Adding a source is one more Kind and one more case; SongInfo::foreignDisc
// indexes this list. (For this wave only gd-game-01 and gd-game-02 are opened;
// the supervisor adds the other new sources at integration.)
struct ForeignEntry {
    enum class Kind { Gh1, Gh2, Gh3, Rb1 };
    Kind kind = Kind::Gh1;
    std::shared_ptr<gd::core::gh1::Disc> gh1;  // set when kind == Gh1
    std::shared_ptr<gd::core::gh2::Disc> gh2;  // set when kind == Gh2
    std::shared_ptr<gd::core::gh3::Disc> gh3;  // set when kind == Gh3
    std::shared_ptr<gd::core::rb1::Disc> rb1;  // set when kind == Rb1
};

struct ForeignLibrary {
    std::vector<ForeignEntry> discs;
};

// Opens each shared disc a reader understands and returns a Rocks the 80s
// SongInfo per song (foreignDisc / foreignSong set; audio.pans/vols/cores filled
// in Rocks the 80s's dB convention). The opened discs stay in `lib`.
std::vector<SongInfo> openForeignSongs(const std::vector<std::pair<std::string, std::string>>& extra, ForeignLibrary& lib);

// Builds a Rocks the 80s Song from a foreign song: the guitar part's gems come
// from the source reader (its own rules); the band / venue animation and tempo
// map come from the shared MIDI parsed by Rocks the 80s's own buildSong.
Song loadForeignChart(const ForeignLibrary& lib, const SongInfo& info);

// Transcodes a foreign song's audio into VGS bytes Rocks the 80s's VgsStream can
// play (decoded, resampled to 44.1 kHz, PS-ADPCM encoded). Empty on failure.
Bytes loadForeignVgs(const ForeignLibrary& lib, const SongInfo& info);

// As loadForeignVgs, but only the [startMs, endMs) window (the song's preview
// section), so a hover preview transcodes a few seconds, not the whole song.
// The returned VGS starts at the window, so loop it from 0.
Bytes loadForeignVgsWindow(const ForeignLibrary& lib, const SongInfo& info, float startMs, float endMs);

// A foreign song's raw performance MIDI (the band / venue animation tracks), so
// the on-stage band animates during a foreign song as for a native one. Empty
// if unavailable.
std::vector<uint8_t> loadForeignMidi(const ForeignLibrary& lib, const SongInfo& info);
