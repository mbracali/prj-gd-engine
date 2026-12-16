// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Chart names (the chart builders live in game/chart_build.cpp).
#include "game/chart.h"

namespace gd00 {

const char* partName(Part p) {
    switch (p) {
        case Part::Guitar: return "GUITAR";
        case Part::Bass: return "BASS";
        case Part::Drums: return "DRUMS";
        default: return "?";
    }
}

const char* difficultyName(Difficulty d) {
    switch (d) {
        case Difficulty::Easy: return "EASY";
        case Difficulty::Medium: return "MEDIUM";
        case Difficulty::Hard: return "HARD";
        case Difficulty::Expert: return "EXPERT";
        default: return "?";
    }
}

}  // namespace gd00
