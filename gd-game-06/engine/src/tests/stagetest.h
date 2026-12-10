// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <string>

// --stagetest <disc>: gate 7's five moments per venue (stage.md 4.3). Each
// venue's song plays with the bot (expert, one player, the 360's -66 ms
// gem / input offset) at 60 and at 240 fps; at each moment the stage
// tape's keys (stage.md 4.1: rng_a, cam, light with the 4 sample lights,
// band with each member's clip and bones) are written to
// <GD06_STAGETEST_OUT, default ./stagetest>/<venue>_<song>_bot_<fps>.jsonl.
// The 60 and 240 fps lines must agree; when the lab's stage tape
// (~/.local/share/gd-engine/tapes/gd06/stage/<venue>_<song>_bot_1.jsonl)
// exists, its line at each moment is compared too. GD06_STAGETEST_VENUE=<zone>
// runs one venue.
int runStageTest(const std::string& discPath);
