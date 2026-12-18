// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The launcher's menu sounds: the project's own sound pack (the owner's, the
// same as The Jam!'s, gd-game-00/engine/res/audio_effects), built into the
// launcher (res/sounds). No game disc is needed (owner 12-16: they replaced
// the Guitar Hero menu sounds taken from the player's disc). Kept in memory
// and played on SDL's default audio device. The device is released while a
// game runs (the game opens its own).
#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <vector>

// What each sound is for (gd00_sfx_* file in res/sounds):
//   Up / Down    a move up (or right) / down (or left)  menu_up / menu_down
//   Select       open, choose                            menu_select_1
//   Back         back, cancel, close                     menu_select_2
//   Play         a game starts                           menu_game_start
//   Error        refused (not playable, no disc...)      menu_bad_choice
//   Confirm      a dialog's yes / OK                     menu_confirm_1
//   Important    The Jam!, a big choice                  menu_important_select
//   LoadData     a disc or a disc folder taken           menu_load_data
//   Oops         nothing there (the end of a list)       menu_oops
//   Bug          something went wrong (a game failed)    bug
enum class UiSound { Up, Down, Select, Back, Play, Error, Confirm, Important, LoadData, Oops, Bug, Count };

class UiSounds {
public:
    UiSounds() = default;
    ~UiSounds() { close(); }
    UiSounds(const UiSounds&) = delete;
    UiSounds& operator=(const UiSounds&) = delete;

    // Loads the built-in sound pack (idempotent). Returns how many sounds.
    int load();
    void clear();
    int count() const;
    // Opens / releases the audio device (nothing to do while none are known).
    bool open();
    void close();
    void play(UiSound s);
    // Logs each sound played (SDL_Log), for scripted runs.
    void setLogging(bool on) { logging_ = on; }

private:
    struct Clip {
        std::vector<float> pcm;
        int rate = 48000;
    };
    std::array<std::vector<Clip>, size_t(UiSound::Count)> clips_;
    SDL_AudioDeviceID device_ = 0;
    std::array<SDL_AudioStream*, 4> streams_{};
    size_t next_ = 0;
    bool audioInit_ = false, logging_ = false;
};
