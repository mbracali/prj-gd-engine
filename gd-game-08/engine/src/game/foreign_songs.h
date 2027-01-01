// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Additive songs (GDALL-042, docs/guidelines/additive-wave2-contract.md):
// playing another installed game's songs inside Rock Band 1. The launcher
// shares the discs the player exposed (Additive Music tool); here Rock Band
// opens each one through gd-engine-core's reader for its game (gd/core/gh1 for
// Guitar Hero 1, gd/core/gh2 for Guitar Hero 2, gd/core/gh1enc for Guitar Hero
// Encore: Rocks the 80s, gd/core/gh3 for Guitar Hero III) and turns its songs
// into Rock Band SongInfo entries, charts (guitar part), audio sources and
// performance MIDI. Nothing is extracted; everything is read in memory from the
// player's own disc. Dispatch is on the source game's id, so adding a source is
// one more case; `ForeignDisc` tags each opened disc with its source kind so
// loadForeignChart / Audio / Midi switch on it.
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "game/chart.h"
#include "game/song_db.h"

class AudioSource;

namespace gd::core::gh1 {
class Disc;
}
namespace gd::core::gh2 {
class Disc;
}
namespace gd::core::gh1enc {
class Disc;
}
namespace gd::core::gh3 {
class Disc;
}

// Which game a shared disc came from.
enum class ForeignKind { Gh1, Gh2, Rt80s, Gh3 };

// One foreign disc Rock Band opened for this run; SongInfo::foreignDisc indexes
// the library. Only the reader for `kind` is set.
struct ForeignDisc {
    ForeignKind kind = ForeignKind::Gh1;
    std::shared_ptr<gd::core::gh1::Disc> gh1;
    std::shared_ptr<gd::core::gh2::Disc> gh2;
    std::shared_ptr<gd::core::gh1enc::Disc> rt80s;  // Guitar Hero Encore: Rocks the 80s
    std::shared_ptr<gd::core::gh3::Disc> gh3;
};

struct ForeignLibrary {
    std::vector<ForeignDisc> discs;
};

// Opens each shared disc a reader understands (wave 2: gd-game-01 = GH1,
// gd-game-02 = GH2, gd-game-03 = Rocks the 80s, gd-game-04 = GH3) and returns a
// Rock Band SongInfo per song (foreignDisc /
// foreignSong set; audio pans/vols/cores filled, vols in Rock Band's dB). The
// opened discs are kept in `lib` for loadForeignChart / Audio / Midi.
std::vector<SongInfo> openForeignSongs(const std::vector<std::pair<std::string, std::string>>& extra, ForeignLibrary& lib);

// Builds a Rock Band Song (its guitar part) from a foreign song's chart.
Song loadForeignChart(const ForeignLibrary& lib, const SongInfo& info);

// A Rock Band AudioSource over a foreign song's audio.
std::unique_ptr<AudioSource> loadForeignAudio(const ForeignLibrary& lib, const SongInfo& info);

// A foreign song's raw performance MIDI (the band/venue animation tracks), so
// the on-stage band animates during a foreign song exactly as for a native
// one. Empty if unavailable.
std::vector<uint8_t> loadForeignMidi(const ForeignLibrary& lib, const SongInfo& info);
