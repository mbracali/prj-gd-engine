// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Modified by YOUR NAME on 2026-11-08: new file, the online co-op's simulation.
#pragma once

#include <deque>

#include "game/band_performer.h"
#include "game/player.h"
#include "net/online.h"

// Online co-op's simulation (docs/online.md). The band (score, streak, multiplier,
// rock meter) and the shared Star Power depend on the ORDER of both players' events,
// so both machines must run the same steps whatever their frame rates: song time on
// a fixed grid (kStepMs), and in each step first the inputs up to it (the two queues
// merged by time, the host's first on a tie), then both players. The same inputs
// give the same band. The caller advances it to the song clock minus an agreed delay,
// so that every input has arrived. It stops when the band fails and a moment after the
// song's end, at fixed grid steps, so the final score does not depend on when the
// caller stopped.
// Added by the online face-off mod; not part of the original project.
class CoopSim {
public:
    static constexpr float kStepMs = 4.0f;

    // `p0` is the host's player, `p1` the guest's; `localSlot` is this machine's.
    CoopSim(Player& p0, Player& p1, BandPerformer& band, float songEndMs, int localSlot)
        : p0_(p0), p1_(p1), band_(band), endMs_(songEndMs + 100.0f), local_(localSlot) {}

    void pushLocal(const online::Input& in) { localQ_.push_back(in); }
    void pushRemote(const online::Input& in) { remoteQ_.push_back(in); }

    // Simulates up to song time `tMs` (the grid steps not past it).
    void advance(float tMs);

    int lateInputs() const { return late_; }  // inputs that came after their moment was simulated
    float gridMs() const { return grid_; }
    // The simulation has reached the song's last moment (or the band failed): its result is final.
    bool finished() const { return grid_ + kStepMs > endMs_ || band_.failed(); }

private:
    void apply(int slot, const online::Input& in);

    Player& p0_;
    Player& p1_;
    BandPerformer& band_;
    float endMs_;
    int local_;
    std::deque<online::Input> localQ_, remoteQ_;
    float grid_ = -5000.0f, clock_ = -5000.0f;
    int late_ = 0;
};
