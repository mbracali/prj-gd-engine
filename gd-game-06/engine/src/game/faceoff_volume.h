// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "game/chart.h"

// p2_faceoff's guitar volume walk (gameplay-notes-r2.md P-07 follow-up,
// Round 7): each player's own sections (<song>_faceoffp1 / p2), checked at
// song time + check_time_early x 1000 + the input offset. faceoffv_note_on
// is 1 inside a section. On the frame a section of player A starts: A's
// volume back to 100 if A's last_faceoff_note is 100 (then 0); the other
// player B, not in a section, is muted (its volume saved in its
// last_faceoff_note first). On the frame A's section ends while B is in
// one: A's volume saved, A muted. A's end with B outside: no change. Both
// start at volume 100, last_faceoff_note 100 (faceoff_volumes_init).
class FaceOffVolume {
public:
    FaceOffVolume() = default;
    FaceOffVolume(std::vector<ChartPhrase> p1, std::vector<ChartPhrase> p2, double offsetMs)
        : sections_{std::move(p1), std::move(p2)}, offsetMs_(offsetMs) {}

    // One frame at song time `nowMs`; true when a volume was written (the
    // caller applies them, UpdateGuitarVolume).
    bool step(double nowMs) {
        const double t = nowMs + offsetMs_;
        bool changed = false;
        for (int a = 0; a < 2; ++a) {
            const int b = 1 - a;
            const auto& s = sections_[size_t(a)];
            for (;;) {
                size_t& k = next_[size_t(a)];
                if (k >= s.size()) break;
                const double start = s[k].time, end = double(s[k].time) + s[k].length;
                if (!inside_[size_t(a)] && t >= start) {
                    inside_[size_t(a)] = true;
                    if (last_[size_t(a)] == 100) last_[size_t(a)] = 0, volume_[size_t(a)] = 100;
                    if (!inside_[size_t(b)]) last_[size_t(b)] = volume_[size_t(b)], volume_[size_t(b)] = 0;
                    changed = true;
                    continue;
                }
                if (inside_[size_t(a)] && t >= end) {
                    inside_[size_t(a)] = false;
                    ++k;
                    if (inside_[size_t(b)]) {
                        last_[size_t(a)] = volume_[size_t(a)], volume_[size_t(a)] = 0;
                        changed = true;
                    }
                    continue;
                }
                break;
            }
        }
        return changed;
    }
    float volume(int p) const { return volume_[size_t(p & 1)]; }
    float lastNote(int p) const { return last_[size_t(p & 1)]; }
    bool inside(int p) const { return inside_[size_t(p & 1)]; }

private:
    std::array<std::vector<ChartPhrase>, 2> sections_;
    double offsetMs_ = 0;
    std::array<size_t, 2> next_{0, 0};
    std::array<bool, 2> inside_{false, false};
    std::array<float, 2> volume_{100, 100}, last_{100, 100};
};
