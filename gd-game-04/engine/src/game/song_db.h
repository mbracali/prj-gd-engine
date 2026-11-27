// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

class Globals;

// GH3's song list: scripts\guitar\songlist.qb's gh3_songlist (the order)
// and gh3_songlist_props (one struct per song) [C data].
struct SongInfo {
    uint32_t checksum = 0;   // the song's key (props "checksum")
    std::string name;        // file stem: songs\<name>.mid.qb, MUSIC/<name>.fsb.xen
    std::string title, artist, year, countoff;
    bool originalArtist = false;  // "by" vs "as made famous by"
    bool rhythmTrack = false;     // the second part is rhythm guitar (else bass) [I: props "rhythm_track"]
    int gemOffset = 0, inputOffset = 0;  // per-song offsets (ms) [I: units]
    float bandVolume = 0, guitarVolume = 0;  // "band_playback_volume", "guitar_playback_volume" (dB?) [I]
    uint32_t singer = 0;     // $male / $female / $none ...
    bool keyboard = false;
    float hammerOnMeasureScale = 0;  // the song's own (0: default_hammer_on_measure_scale) [C script call_startup_scripts]
    bool useCoopNotetracks = false;  // flag use_coop_notetracks [C script setup_gemarrays]

    // Additive songs (wave 2): a song from another installed game's disc,
    // played inside GH3. foreignDisc >= 0 indexes App's ForeignLibrary;
    // foreignSong is the song's index on that disc; foreignLabel is its
    // section header in the Custom Songs overlay (e.g. "Guitar Hero").
    // The foreign audio's channel layout comes from the foreign reader, not a
    // GH3 FSB: pans (-1..1), vols (dB when foreignVolsDb, else linear) and
    // cores (1 = the player's guitar channel, muted on a miss), one per channel.
    int foreignDisc = -1;
    int foreignSong = -1;
    // The source game's canonical id ordinal (1 GH1, 2 GH2, 3 Rocks the 80s,
    // 5 Rock Band) so the Custom Songs overlay can list the source folders in
    // the games' launch order instead of disc-scan order (wave-2 fixes rule 1).
    int foreignOrder = 99;
    std::string foreignLabel;
    std::vector<float> foreignPans, foreignVols;
    std::vector<int> foreignCores;
    bool foreignVolsDb = true;  // gh2 vols are dB, gh1 vols are linear
    bool foreign() const { return foreignDisc >= 0; }
};

class SongDb {
public:
    // Reads the list from the loaded globals; returns false if missing.
    bool load(const Globals& g);
    const std::vector<SongInfo>& songs() const { return songs_; }
    const SongInfo* find(const std::string& name) const;
    // Appends additive (foreign) songs after the native ones (wave 2).
    void addForeign(std::vector<SongInfo> foreign) {
        for (SongInfo& s : foreign) songs_.push_back(std::move(s));
    }

private:
    std::vector<SongInfo> songs_;
};
