// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Additive songs (GDALL-042): playing another game's songs inside GH2. The
// launcher shares the discs the player exposed (Additive Music tool); here GH2
// opens each one through gd-engine-core's readers and turns its songs into GH2
// SongInfo entries, charts and audio sources. Nothing is extracted; everything
// is read in memory from the player's own disc.
//
// Wave 2 makes GH2 a full cross-play host: besides Guitar Hero 1 (gd-game-01,
// gd/core/gh1) it also opens Rocks the 80s (gd-game-03, gd/core/gh1enc),
// Guitar Hero III (gd-game-04, gd/core/gh3) and Rock Band 1 (gd-game-05,
// gd/core/rb1). The readers are distinct types with the same shape, so a
// foreign disc carries a tagged Kind and loadForeignChart / Audio / Midi switch
// on it. Adding a source is one new Kind plus one case in openForeignSongs.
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
namespace gd::core::gh1enc {
class Disc;
}
namespace gd::core::gh3 {
class Disc;
}
namespace gd::core::rb1 {
class Disc;
}

// Which source game a foreign disc is, so loadForeignChart / Audio / Midi can
// switch on the kind (the readers are different types with the same shape).
enum class ForeignKind { Gh1, Rt80s, Gh3, Rb1 };

// The foreign discs GH2 opened for this run; SongInfo::foreignDisc indexes it.
struct ForeignLibrary {
    struct Entry {
        ForeignKind kind = ForeignKind::Gh1;
        std::shared_ptr<gd::core::gh1::Disc> gh1;
        std::shared_ptr<gd::core::gh1enc::Disc> rt80s;
        std::shared_ptr<gd::core::gh3::Disc> gh3;
        std::shared_ptr<gd::core::rb1::Disc> rb1;
    };
    std::vector<Entry> discs;
};

// Opens each shared disc a reader understands and returns a GH2 SongInfo per
// song (foreignDisc / foreignSong set, audio pans/vols/cores filled). The
// opened discs are kept in `lib` for loadForeignChart / loadForeignAudio.
std::vector<SongInfo> openForeignSongs(const std::vector<std::pair<std::string, std::string>>& extra, ForeignLibrary& lib);

// Builds a GH2 Song (its guitar part) from a foreign song's chart.
Song loadForeignChart(const ForeignLibrary& lib, const SongInfo& info);

// A GH2 AudioSource over a foreign song's audio.
std::unique_ptr<AudioSource> loadForeignAudio(const ForeignLibrary& lib, const SongInfo& info);

// A foreign song's raw performance MIDI (the band/venue animation tracks), so
// the on-stage band animates during a foreign song exactly as for a native one.
// Empty if unavailable.
std::vector<uint8_t> loadForeignMidi(const ForeignLibrary& lib, const SongInfo& info);
