// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// Playing a song (ui/gameplay_screen.cpp): the highway, the rules
// (game/rules.*), the song's stems and clock (audio/song_player.*), the
// pause menu and the results. ui/play_setup.cpp builds the session.
#include <functional>
#include <memory>

#include "game/chart.h"
#include "songs/library.h"

namespace gd00 {

class App;
class Screen;

struct PlaySession {
    SongInfo song;
    Part part = Part::Guitar;
    Difficulty difficulty = Difficulty::Expert;
    std::shared_ptr<const Chart> chart;
    std::unique_ptr<SongStems> stems;  // may be null (a silent song)
    int player = 0;                    // the Pads player slot playing
    // Called once as the gameplay closes: next = true after CONTINUE on a
    // passed song's results (a setlist plays its next song), false on QUIT /
    // Back / a failed song. Optional.
    std::function<void(App&, bool next)> onDone;
};

std::unique_ptr<Screen> makeGameplayScreen(App& app, PlaySession session);

}  // namespace gd00
