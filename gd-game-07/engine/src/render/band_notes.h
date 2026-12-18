// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "game/chart.h"

class Globals;

// gh4 note-driven band animation (docs/spec/gd07_band_note_anims.md, card 30).
namespace bandnotes {

// One drummer arm-clip decision: from `t` (song ms) the clip plays on the
// drummer's body, looping (a stance loop, a cycling special) or once (a
// special, a transition, the stick-hits).
struct DrumStep {
    double t = 0;
    uint32_t clip = 0;    // clip key
    uint32_t stance = 0;  // the stance the drummer is in after this step
    bool loop = false;
    float blend = 0.3f;   // s, the cross-fade in
    float speed = 1.0f;   // clip rate (the tempo factor)
    // The stance loop of this step's stance and its rate (legacy only).
    uint32_t loopClip = 0;
    float loopSpeed = 1.0f;
    enum Kind : uint8_t { Stance, Special, Trans, Stick } kind = Stance;
    // Card 257: a stance loop starts at the fraction 1 - k / (2 n) of its
    // clip, k = `hitSlots` (the window's non-kick hits at rising times up to
    // its first chord; 0: from the start), n the clip's own marker count
    // (Animator, which has the clip) [spec].
    int hitSlots = 0;
    // Card 257: ms from the stance's note to the next later drum note (the
    // k' divisor when a one-shot ends under 600 ms before it; 0: none) [spec].
    double noteGapMs = 0;
};

// GD07_DRUM_SYNC_LEGACY=1: card 30's timing (every clip at phase 0 on its
// window's first fretbar; no crash lead).
bool drumSyncLegacy();

// The drummer's clips over the song: <song>_drums_notes 73..83 counted over
// 2 fretbars (1 when 2 give no match) against drum_anim_special /
// stance / trans_patterns; stance loops from l_drum_loops_standard_anims_set
// by tempo; Stance_G (the NoTempo loop) before the first note and after a
// one-shot when the next decision is 600 ms or more away [spec].
// `random(n)` picks 0..n-1.
std::vector<DrumStep> planDrummer(const Globals& g, const Chart& chart, double startMs, const std::function<uint32_t(uint32_t)>& random);

// The note -> counts index (73 kick .. 83 stick-hit), -1 outside.
inline int drumCountIndex(int note) { return note >= 73 && note <= 83 ? note - 73 : -1; }

}  // namespace bandnotes
