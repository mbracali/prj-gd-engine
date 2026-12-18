// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The Jam!'s sound effects: the owner's pack in res/audio_effects (owner
// 12-16), loaded at start and played on SDL's default audio device (SDL mixes
// a few at once, over the jukebox). Every call is cheap and safe from the UI
// thread; without audio it does nothing.
#include <string>

namespace gd00 {

// What each sound is for (res/audio_effects/gd00_sfx_<file>.wav).
enum class Sfx {
    Up,               // menu_up: a move up (or left)
    Down,             // menu_down: a move down (or right)
    Select,           // menu_select_1: open a submenu, choose, toggle
    Back,             // menu_select_2: back, close, cancel
    Confirm,          // menu_confirm_1: APPLY, a choice that is saved
    Confirm2,         // menu_confirm_2: a default restored, a mode chosen
    Important,        // menu_important_select: a big screen opens (Enhanced)
    BadChoice,        // menu_bad_choice: refused (not there yet, the end of a setting)
    Oops,             // menu_oops: a warning (unapplied changes), the end of a list
    LoadData,         // menu_load_data: data arrived (the song library)
    GameStart,        // menu_game_start: a song / mode starts
    Win,              // menu_win: a song passed (gameplay, later)
    Fail,             // menu_fail: a song failed (gameplay, later)
    Count1,           // count_1: the count-in's ticks (gameplay, later)
    Count2,           // count_2: the count-in's last tick (gameplay, later)
    Bug,              // bug: something went wrong
    Count
};

void sfxStart(const std::string& resDir);  // loads the pack, opens the device
void sfxStop();
void sfx(Sfx s);
void sfxSetVolume(float v);  // 0..1 (default 0.7), times the MASTER volume (audio/master_volume.h)

}  // namespace gd00
