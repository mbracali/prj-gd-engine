// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Additive songs (wave 2): playing another installed game's songs inside
// Guitar Hero III. The launcher shares the discs the player exposed (Additive
// Music tool); here GH3 opens each one through gd-engine-core's readers
// (gd/core/gh1/reader.h for Guitar Hero 1, gd/core/gh2/reader.h for Guitar
// Hero 2, gd/core/gh1enc/reader.h for Rocks the 80s, gd/core/rb1/reader.h for
// Rock Band 1) and turns its songs into GH3 SongInfo entries, charts and audio
// sources. Nothing is extracted; everything is read in memory from the
// player's own disc. Modeled on gd-game-02's foreign_songs (its mixer, like
// GH3's, takes any AudioSource and wraps the reader's stream directly).
//
// The dispatch is one case per source game id, so adding a source is a single
// new case in openForeignSongs plus a new ForeignKind.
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
namespace gd::core::rb1 {
class Disc;
}

// Which source game a foreign disc is, so loadForeignChart / Audio / Midi can
// switch on the kind (the readers are different types with the same shape).
// Gh1 = Guitar Hero (gd01), Gh2 = Guitar Hero II (gd02), Rt80s = Guitar Hero
// Encore: Rocks the 80s (gd03), Rb1 = Rock Band (gd05).
enum class ForeignKind { Gh1, Gh2, Rt80s, Rb1 };

// The foreign discs GH3 opened for this run; SongInfo::foreignDisc indexes it.
struct ForeignLibrary {
    struct Entry {
        ForeignKind kind = ForeignKind::Gh1;
        std::shared_ptr<gd::core::gh1::Disc> gh1;
        std::shared_ptr<gd::core::gh2::Disc> gh2;
        std::shared_ptr<gd::core::gh1enc::Disc> rt80s;
        std::shared_ptr<gd::core::rb1::Disc> rb1;
    };
    std::vector<Entry> discs;
};

// The process-wide foreign library (one game at a time, like soundBusses()).
// App populates it in loadData; SongScreen reads it when a song is foreign().
ForeignLibrary& foreignLibrary();

// Opens each shared disc the readers understand and returns a GH3 SongInfo per
// song (foreignDisc / foreignSong set, foreign audio layout filled). The opened
// discs are kept in `lib` for loadForeignChart / loadForeignAudio / Midi.
// Opens gd-game-01 (gh1), gd-game-02 (gh2), gd-game-03 (Rocks the 80s) and
// gd-game-05 (Rock Band 1).
std::vector<SongInfo> openForeignSongs(const std::vector<std::pair<std::string, std::string>>& extra, ForeignLibrary& lib);

// Builds a GH3 Chart (the guitar part, every difficulty) from a foreign song.
Chart loadForeignChart(const ForeignLibrary& lib, const SongInfo& info);

// A GH3 AudioSource over a foreign song's audio (wraps the reader's stream).
std::unique_ptr<AudioSource> loadForeignAudio(const ForeignLibrary& lib, const SongInfo& info);

// A foreign song's raw performance MIDI, if the source has one (gh1/gh2 do).
// GH3's band animation is driven by the compiled .mid.qb performance arrays,
// not a standard MIDI, so GH3 does not animate the band from these bytes; the
// function is provided for parity and future use. Empty when unavailable.
std::vector<uint8_t> loadForeignMidi(const ForeignLibrary& lib, const SongInfo& info);
