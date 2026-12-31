// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Modified by YOUR NAME on 2026-11-08: new file, the online co-op's simulation.
#include "net/coop_sim.h"

#include <algorithm>

// One input of `slot` on its player, at its own time. The simulation's time only
// moves forward: a late input is applied now and counted.
void CoopSim::apply(int slot, const online::Input& in) {
    Player& pl = slot == 0 ? p0_ : p1_;
    float te = in.t;
    if (te < clock_) te = clock_, ++late_;
    pl.update(te);
    clock_ = te;
    using K = online::Input::Kind;
    switch (in.kind) {
    case K::FretDown: pl.fretDown(std::clamp(int(in.value), 0, 4), te); break;
    case K::FretUp: pl.fretUp(std::clamp(int(in.value), 0, 4), te); break;
    case K::Strum: pl.strum(te); break;
    case K::StarPower: pl.starPowerEngage(in.value > 0.5f, te); break;
    case K::WhammyKey: pl.setWhammy(in.value > 0.5f); break;
    case K::WhammyValue: pl.setWhammyValue(std::clamp(in.value, 0.0f, 1.0f), te); break;
    }
}

void CoopSim::advance(float tMs) {
    while (grid_ + kStepMs <= tMs && grid_ < endMs_ && !band_.failed()) {
        grid_ += kStepMs;
        for (;;) {
            const bool haveLocal = !localQ_.empty() && localQ_.front().t <= grid_;
            const bool haveRemote = !remoteQ_.empty() && remoteQ_.front().t <= grid_;
            if (!haveLocal && !haveRemote) break;
            bool takeLocal = haveLocal;
            if (haveLocal && haveRemote) {
                const float a = localQ_.front().t, b = remoteQ_.front().t;
                takeLocal = a < b || (a == b && local_ == 0);
            }
            if (takeLocal) {
                apply(local_, localQ_.front());
                localQ_.pop_front();
            } else {
                apply(1 - local_, remoteQ_.front());
                remoteQ_.pop_front();
            }
        }
        p0_.update(grid_);
        p1_.update(grid_);
        clock_ = std::max(clock_, grid_);
    }
}
