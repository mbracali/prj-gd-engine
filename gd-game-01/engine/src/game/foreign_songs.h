// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Additive songs (GDALL-042): playing another game's songs inside GH1. The
// launcher shares the discs the player exposed; here GH1 opens each one through
// gd-engine-core's reader and turns its songs into GH1 SongInfo entries, charts
// and audio. Wave 2 makes GH1 a full host: besides Guitar Hero 2
// (gd/core/gh2/reader.h) it also hosts Rocks the 80s (gd/core/gh1enc), Guitar
// Hero 3 (gd/core/gh3) and Rock Band 1 (gd/core/rb1). GH1's mixer only plays VGS
// (PS-ADPCM), so the foreign audio is transcoded to VGS in memory; the chart is
// rebuilt as a GH1 chart. Nothing is extracted to disk.
#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "data/bytes.h"
#include "data/vgs.h"  // PcmSource
#include "game/chart.h"
#include "game/song_db.h"

namespace gd::core::gh2 {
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

// One foreign disc GH1 opened for this run, tagged with the source game so
// loadForeignChart / loadForeignVgs switch on the kind. Adding a source is one
// more Kind and one more case; SongInfo::foreignDisc indexes this list.
struct ForeignEntry {
    enum class Kind { Gh2, Rt80s, Gh3, Rb1 };
    Kind kind = Kind::Gh2;
    std::shared_ptr<gd::core::gh2::Disc> gh2;        // set when kind == Gh2
    std::shared_ptr<gd::core::gh1enc::Disc> gh1enc;  // set when kind == Rt80s
    std::shared_ptr<gd::core::gh3::Disc> gh3;        // set when kind == Gh3
    std::shared_ptr<gd::core::rb1::Disc> rb1;        // set when kind == Rb1
};

// The foreign discs GH1 opened for this run; SongInfo::foreignDisc indexes it.
struct ForeignLibrary {
    std::vector<ForeignEntry> discs;
};

// Opens each shared disc the reader understands and returns a GH1 SongInfo per
// song (foreignDisc/foreignSong set, pans/vols/cores filled in GH1's linear
// convention). The opened discs stay in `lib`.
std::vector<SongInfo> openForeignSongs(const std::vector<std::pair<std::string, std::string>>& extra, ForeignLibrary& lib);

// Builds a GH1 Song from a foreign song's chart (guitar part, every difficulty).
Song loadForeignChart(const ForeignLibrary& lib, const SongInfo& info);

// Opens a foreign song's audio as a streaming PcmSource GH1's mixer plays
// directly (resampled to 44.1 kHz on the audio thread), so load is instant and
// the frame rate stays stable even for long multi-stem songs — instead of
// transcoding the whole song to VGS up front. When the source cannot decode
// audio (e.g. a GH3 song in a build with no FFmpeg), returns a SILENT source of
// `fallbackMs` so the song still loads and plays to completion (silent, not a
// freeze). Null only on a bad disc index.
std::unique_ptr<PcmSource> openForeignAudioSource(const ForeignLibrary& lib, const SongInfo& info, float fallbackMs);

// Transcodes a foreign song's audio into VGS bytes GH1's VgsStream can play
// (decoded, resampled to 44.1 kHz, PS-ADPCM encoded). Empty on failure. Still
// used for the short hover-preview window; full playback streams instead (see
// openForeignAudioSource).
Bytes loadForeignVgs(const ForeignLibrary& lib, const SongInfo& info);

// As loadForeignVgs, but only the [startMs, endMs) window (the song's preview
// section), so a hover preview transcodes a few seconds, not the whole song.
// The returned VGS starts at the window, so loop it from 0. maxMs > 0 caps the
// window's length (a song with no preview window is otherwise the whole song);
// *lengthMs gets the window's length. Safe on a worker thread (the readers'
// disc reads are); `cancel` turning true stops it with an empty result.
Bytes loadForeignVgsWindow(const ForeignLibrary& lib, const SongInfo& info, float startMs, float endMs, float maxMs = 0,
                           float* lengthMs = nullptr, const std::atomic<bool>* cancel = nullptr);
