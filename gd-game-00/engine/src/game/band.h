// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The band on stage: every player's own rules (game/rules.*), and the rules
// that are the band's (Rock Band style):
//
//   - Star Power / Overdrive belongs to each player: their own meter, their
//     own activation, their own multiplier.
//   - A player who fails drops out; while they are out, another player who
//     activates their own Star Power / Overdrive saves them (back in with
//     some rock meter). The band has kMaxSaves saves per song.
//   - The band fails when everyone is out, or when a player stays out longer
//     than kSaveWindow seconds (nobody saved them). Alone on stage, failing
//     is failing the song, as before.
//
// Pure logic, no SDL.
#include <memory>
#include <vector>

#include "game/rules.h"

namespace gd00 {

struct BandEvent {
    enum Kind : uint8_t { PlayerOut, Saved, BandFailed } kind = PlayerOut;
    int player = -1;  // the player who went out / was saved
    int by = -1;      // Saved: the player whose Star Power saved them
};

class Band {
public:
    static constexpr int kMaxSaves = 2;
    static constexpr double kSaveWindow = 15.0;

    // Adds a player's rules; returns the player's index in the band.
    int add(std::unique_ptr<PlayRules> rules);
    int size() const { return int(players_.size()); }
    PlayRules& player(int i) { return *players_[size_t(i)].rules; }
    const PlayRules& player(int i) const { return *players_[size_t(i)].rules; }

    // Advances every player to `songTime`; `in` holds one input per player
    // (missing ones are empty). The players' own events wait in events(i).
    void update(double songTime, const std::vector<PlayInput>& in);
    // Player i's events since the last call (PlayRules::takeEvents, through the band).
    std::vector<PlayEvent> takeEvents(int i);
    std::vector<BandEvent> takeBandEvents() { return std::move(bandEvents_); }

    bool failed() const { return failed_; }
    bool out(int i) const { return players_[size_t(i)].outSince >= 0; }
    // Seconds left to save player i (0 when they are in).
    double saveTimeLeft(int i, double songTime) const;
    int savesLeft() const { return kMaxSaves - saves_; }

private:
    struct Player {
        std::unique_ptr<PlayRules> rules;
        std::vector<PlayEvent> events;
        double outSince = -1;
    };
    void fail();

    std::vector<Player> players_;
    std::vector<BandEvent> bandEvents_;
    int saves_ = 0;
    bool failed_ = false;
};

}  // namespace gd00
