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

// How a song's gameplay ended (PlaySession::onDone).
enum class PlayExit {
    Quit,      // QUIT / Back / a failed song: back to the play setup
    Next,      // CONTINUE after a passed song: a setlist plays its next song
    SongList,  // BACK TO SONG LIST (or the career menu it came from)
    MainMenu,  // MAIN MENU: the whole stack down to the main menu (App::popToRoot)
};

struct PlaySession {
    SongInfo song;
    Part part = Part::Guitar;
    Difficulty difficulty = Difficulty::Expert;
    std::shared_ptr<const Chart> chart;
    std::unique_ptr<SongStems> stems;  // may be null (a silent song)
    int player = 0;                    // the Pads player slot playing
    // The song-complete screen's labels: BACK TO CAREER (else BACK TO SONG
    // LIST) for PlayExit::SongList, and NEXT SONG (else CONTINUE) for
    // PlayExit::Next when a setlist has another song after this one.
    bool fromCareer = false;
    bool hasNext = false;
    // Called once as the gameplay closes, with how it ended (see PlayExit).
    // Optional.
    std::function<void(App&, PlayExit)> onDone;
};

std::unique_ptr<Screen> makeGameplayScreen(App& app, PlaySession session);

}  // namespace gd00
