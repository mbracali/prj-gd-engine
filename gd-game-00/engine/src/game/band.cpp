// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The band's rules: per-player Star Power, saving a failed player (see band.h).
#include "game/band.h"

#include <algorithm>

namespace gd00 {

int Band::add(std::unique_ptr<PlayRules> rules) {
    players_.push_back({std::move(rules), {}, -1});
    return int(players_.size()) - 1;
}

void Band::update(double now, const std::vector<PlayInput>& in) {
    if (failed_) return;
    static const PlayInput none;
    for (size_t i = 0; i < players_.size(); ++i) {
        Player& p = players_[i];
        p.rules->update(now, i < in.size() ? in[i] : none);
        std::vector<PlayEvent> ev = p.rules->takeEvents();
        for (const PlayEvent& e : ev) {
            if (e.kind == PlayEvent::Fail && p.outSince < 0) {
                p.outSince = now;
                bandEvents_.push_back({BandEvent::PlayerOut, int(i), -1});
            } else if (e.kind == PlayEvent::SpOn && p.outSince < 0 && saves_ < kMaxSaves) {
                // This player's own Star Power saves the teammate who has been out longest.
                int who = -1;
                for (size_t j = 0; j < players_.size(); ++j)
                    if (j != i && players_[j].outSince >= 0 && (who < 0 || players_[j].outSince < players_[size_t(who)].outSince))
                        who = int(j);
                if (who >= 0) {
                    ++saves_;
                    players_[size_t(who)].rules->revive();
                    players_[size_t(who)].outSince = -1;
                    bandEvents_.push_back({BandEvent::Saved, who, int(i)});
                }
            }
        }
        p.events.insert(p.events.end(), ev.begin(), ev.end());
    }
    // Everyone out, or a player out too long: the band fails.
    bool anyIn = false;
    for (const Player& p : players_) {
        if (p.outSince < 0) anyIn = true;
        else if (now - p.outSince > kSaveWindow) return fail();
    }
    if (!anyIn && !players_.empty()) fail();
}

void Band::fail() {
    failed_ = true;
    bandEvents_.push_back({BandEvent::BandFailed, -1, -1});
}

std::vector<PlayEvent> Band::takeEvents(int i) { return std::move(players_[size_t(i)].events); }

double Band::saveTimeLeft(int i, double now) const {
    const Player& p = players_[size_t(i)];
    return p.outSince < 0 ? 0 : std::max(0.0, kSaveWindow - (now - p.outSince));
}

}  // namespace gd00
