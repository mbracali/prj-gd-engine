// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <vector>

#include "input/input.h"

// W12F-16 (#145): the song's fret and strum events, each applied at the
// judge's 60 Hz step its own timestamp falls in. The original polls the
// controller once per game frame and judges at that frame's time (as
// GH3's 0x82100FC0 from 0x8211FA28), so a press lands on the first frame
// at or after it. The
// port's judge catches up several 60 Hz steps per drawn frame (SongScreen::
// tick); applying a frame's events all at its first step moved them by up
// to a drawn frame, so at 30-40 fps a chord's second fret pressed 20-30 ms
// after the strum fell past strum_before_forming (34 ms) [I].
class InputSteps {
public:
    void push(const InputEvent& e) { q_.push_back(e); }
    void clear() { q_.clear(); }
    size_t size() const { return q_.size(); }

    // The wall clock (SDL_GetTicksNS) of the judge's step at song time
    // `stepMs`, the song clock reading `nowMs` at `tickNs` and running at
    // `speed` song ms per wall ms (practice's slow-down).
    static uint64_t stepWallNs(uint64_t tickNs, double nowMs, double stepMs, float speed) {
        const double back = (nowMs - stepMs) / double(speed > 0 ? speed : 1.0f) * 1e6;
        return back <= 0 ? tickNs : back >= double(tickNs) ? 0 : tickNs - uint64_t(back);
    }

    // Applies (in arrival order) every queued event at or before `untilNs`;
    // the later ones wait for their step.
    template <class F>
    void drain(uint64_t untilNs, F&& apply) {
        size_t keep = 0;
        for (size_t i = 0; i < q_.size(); ++i) {
            if (q_[i].timestampNs <= untilNs) apply(q_[i]);
            else q_[keep++] = q_[i];
        }
        q_.resize(keep);
    }

private:
    std::vector<InputEvent> q_;
};
