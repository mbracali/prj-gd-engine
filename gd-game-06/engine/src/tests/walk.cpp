// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/walk.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <functional>
#include <set>
#include <sstream>

#include "audio/audio_device.h"
#include "data/band.h"
#include "data/json.h"
#include "data/qbkey.h"
#include "render/canvas.h"
#include "game/save.h"
#include "script/bytecode.h"
#include "script/vm.h"
#include "ui/front_end.h"
#include "ui/port_screens.h"
#include "gd/core/render/screen_fit.h"

namespace {

// A point in menu units (1280 x 720) to the window-normalised place a finger
// lands (SDL finger events): through the window's picture (Screen Fit), as
// App's windowToMenu maps it back. The window is not always 1280 x 720 (a
// fresh save's borderless window takes the display's size).
void menuToFinger(float mx, float my, float& nx, float& ny) {
    int ww = 1280, wh = 720, count = 0;
    if (SDL_Window** wins = SDL_GetWindows(&count)) {
        if (count > 0) SDL_GetWindowSize(wins[0], &ww, &wh);
        SDL_free(wins);
    }
    const gd::core::render::FitRectF r = gd::core::render::fitRectF(float(ww), float(wh), 1280.0f, 720.0f);
    nx = (r.x + mx / 1280.0f * r.w) / float(std::max(ww, 1));
    ny = (r.y + my / 720.0f * r.h) / float(std::max(wh, 1));
}

// The flow state player 1 is in (ui_flow_manager_state[0]).
std::string flowState(FrontEnd& fe) {
    const qb::Value* a = fe.vm().global(qbkey::key("ui_flow_manager_state"));
    if (!a || a->type != qb::Type::Array || !a->arr || a->arr->values.empty()) return "";
    return qbkey::name(a->arr->values[0].key);
}

}  // namespace

Walk::Walk(const std::string& name) : name_(name) {
    const Action C = Action::Confirm, D = Action::Down, B = Action::Back;
    // Boot -> press any button -> save -> main menu -> Quickplay ->
    // difficulty -> setlist -> song -> results [C: flow_path.md].
    std::vector<Step> boot = {
        {"bootup_press_any_button_fs", {C}, 30000},
        // Screen 6, after a save is made or a load fails (boot.md 3 rows 5, 6):
        // it waits for START or A on the primary controller.
        {"bootup_using_guitar_controller_fs", {C}, 60000, true},
        {"main_menu_fs", {}, 60000},
    };
    if (name == "quickplay" || name == "lose") {
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {D, C}, 10000});  // CAREER, QUICKPLAY (Aerosmith drops CO-OP CAREER: menu_main.qb create_main_menu)
        // The keyboard's Enter selects in the menus (the owner's rule: Enter is Start).
        steps_.push_back({"quickplay_select_difficulty_fs", {"key:Return"}, 20000});
        {
            // GD06_WALK_SETLIST_DOWN=<n>: the n-th song below the first (development aid).
            std::vector<Op> pick = {"clear:topscores"};
            for (int i = 0, n = SDL_getenv("GD06_WALK_SETLIST_DOWN") ? std::atoi(SDL_getenv("GD06_WALK_SETLIST_DOWN")) : 0; i < n; ++i) pick.push_back(D);
            pick.push_back(C);
            steps_.push_back({"quickplay_setlist_fs", pick, 20000});
        }
        // Into the song (after the 8 s intro camera and the highway rise), save
        // the highway frame (GD06_WALK_SHOTS/highway.bmp, then highway2.bmp).
        steps_.push_back({"song", {Op("shot:highway", 14000), Op("shot:highway2", 4000)}, 30000});
        steps_.push_back({"song_over", {}, 600000});
        if (name == "lose") {
            // A few steps on the fail menu, over the paused song (screenshots).
            steps_.push_back({"quickplay_fail_song_fs", {Op("cap:ui_16_fail_song", 1500), "log:tree:fail_completion_stacker", "wait", "wait", "wait"}, 30000});
        } else {
            // CONTINUE -> Top Rockers: the autoplayed score beats the scores
            // (cleared: the walk's song is cut short), so GH3 asks for
            // the name (menu_top_rockers_init_band_name_creation, score_name1
            // focused); the keyboard's Enter is Start there: ACCEPT
            // (menu_tr_confirm_band_name -> continue -> autosave -> setlist)
            // instead of NEXT (pad_choose: the next letter, the screen stays) [C scripts].
            steps_.push_back({"quickplay_win_song_fs", {C}, 30000});
            // The autosave's overwrite shows its SAVING... popup: no black
            // frame from here to the setlist (GD06-093).
            steps_.push_back({"quickplay_toprockers_fs", {"check:focus:score_name1", "probe:black", "key:Return"}, 30000});
            // The original (Xenia, GD06-210): SAVING... 3.0 s, then SUCCESSFUL
            // (Overwrite successful.) 1 s, then the setlist: 4 s from Start.
            steps_.push_back({"quickplay_autosave_fs",
                              {Op("cap:autosave_saving", 1500), Op("check:drawntext:SAVING", 0), Op("cap:autosave_success", 2000),
                               Op("check:drawntext:SUCCESSFUL", 0)},
                              30000});
            steps_.push_back({"quickplay_setlist_fs", {Op("check:no_black", 1000)}, 30000});
        }
    } else if (name == "song_error") {
        // A song that cannot start (audit F1: no XMA decoder): the error
        // screen, not GH3's FAIL SONG; any button goes back to the setlist.
        SDL_setenv_unsafe("GD06_SONG_ERROR", "built without FFmpeg (GD06_VIDEO OFF): no XMA decoder", 1);
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {D, C}, 10000});
        steps_.push_back({"quickplay_select_difficulty_fs", {"key:Return"}, 20000});
        steps_.push_back({"quickplay_setlist_fs", {C}, 20000});
        steps_.push_back({"quickplay_play_song_fs", {Op("check:song_error", 10000), Op("shot:song_error", 500), C}, 30000});
        steps_.push_back({"quickplay_setlist_fs", {Op("check:no_song_error", 1000)}, 30000});
    } else if (name == "results_art") {
        // A quick play song as GD06_WALK_CHARACTER ("<name>[,<outfit>,<style>]",
        // default JoeP, one of this disc's Secret_Characters with its own
        // JoeP_1 pak; GH3's Morello is not on this disc), set while it plays;
        // the results art must be that character's (check:mag_photo).
        const char* who = SDL_getenv("GD06_WALK_CHARACTER");
        const std::string setChar = std::string("set:character:") + (who && *who ? who : "JoeP");
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {D, C}, 10000});  // QUICKPLAY: create_main_menu's order CAREER, QUICKPLAY, MULTIPLAYER, TRAINING, ONLINE, OPTIONS
        steps_.push_back({"quickplay_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"quickplay_setlist_fs", {C}, 20000});
        steps_.push_back({"song", {setChar.c_str()}, 30000});
        steps_.push_back({"song_over", {}, 600000});
        steps_.push_back({"quickplay_win_song_fs", {"check:mag_photo"}, 30000});
    } else if (name == "band_name") {
        // W12F-04 (#170): Start at boot from device 0 makes it
        // $primary_controller, the band name's only device on the 360
        // (create_enter_band_name_menu: ebn_marker exclusive_device). The
        // name is then entered from device 1 (the keyboard beside a guitar)
        // and typed: one player's other hand must work it, and the letters
        // typed land in the name [C scripts menu_enter_band_name.qb].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"check:global:primary_controller=0", C}, 10000});  // CAREER
        steps_.push_back({"career_choose_band_fs", {C}, 20000, true});
        steps_.push_back({"career_enter_band_name_fs",
                          {"check:global:new_band_index=0", Op::p2(C), "check:global:new_band_index=1",  // device 1's green: 'A' kept
                           "key:R", "key:O", "key:C", "key:K", "key:Space", "key:Z", "check:global:new_band_index=7",
                           "check:text:band_name_text==AROCK Z", Op::p2(Action::Start)},                    // device 1's Start: ACCEPT
                          20000});
        steps_.push_back({"career_select_difficulty_fs", {Op::p2(C)}, 20000});
        steps_.push_back({"career_select_character_fs", {Op::p2(C)}, 20000, true});  // first play (primary_controller only)
        steps_.push_back({"career_character_hub_fs", {"check:global:game_mode=p1_career"}, 20000});
    } else if (name == "career_chars") {
        // Issues #202 / #203 (development aid): the career's character select
        // with several characters highlighted (cap:cs_<n>), the pick, its
        // hub, then the first song and its newspaper photo (cap:newspaper).
        // GD06_WALK_CS_DOWN=<n>: the pick n entries down (default 0).
        const int down = SDL_getenv("GD06_WALK_CS_DOWN") ? std::atoi(SDL_getenv("GD06_WALK_CS_DOWN")) : 0;
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});
        steps_.push_back({"career_choose_band_fs", {C}, 20000, true});
        steps_.push_back({"career_enter_band_name_fs", {C, C, C, "key:Return"}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});
        // GD06_WALK_CS_FRAMES=<n> (#211 / #215): the pick only (no cs_0..3), then n
        // frames of it every GD06_WALK_CS_STEP ms (default 100) from its highlight: cs_f<k>.
        const int frames = SDL_getenv("GD06_WALK_CS_FRAMES") ? std::atoi(SDL_getenv("GD06_WALK_CS_FRAMES")) : 0;
        const int stepMs = SDL_getenv("GD06_WALK_CS_STEP") ? std::atoi(SDL_getenv("GD06_WALK_CS_STEP")) : 100;
        std::vector<Op> cs;
        if (frames > 0) {
            cs.push_back(Op("wait", 4000));
            for (int i = 0; i < down; ++i) cs.push_back(Op(D, 600));
            for (int k = 0; k < frames; ++k) cs.push_back(Op("cap:cs_f" + std::to_string(k), stepMs));
        } else {
            cs = {Op("cap:cs_0", 4000), Op(D, 500), Op("cap:cs_1", 3000), Op(D, 500), Op("cap:cs_2", 3000), Op(D, 500), Op("cap:cs_3", 3000)};
            for (int i = 0; i < 4; ++i) cs.push_back(Op(Action::Up, 300));
            for (int i = 0; i < down; ++i) cs.push_back(Op(D, 600));
        }
        cs.push_back(Op("cap:cs_pick", 3000));
        cs.push_back(C);
        steps_.push_back({"career_select_character_fs", cs, 40000, true});
        steps_.push_back({"career_character_hub_fs", {Op("cap:hub", 3000), C}, 20000});
        steps_.push_back({"career_select_venue_fs", {C}, 20000});
        // GD06_WALK_CHARACTER=<name>[,<outfit>,<style>]: that character plays
        // the song (the store's locked ones: DMC, JoeP, BradW, TomH).
        static std::string setChar;
        if (const char* who = SDL_getenv("GD06_WALK_CHARACTER"); who && *who) {
            setChar = std::string("set:character:") + who;
            steps_.push_back({"career_setlist_fs", {setChar.c_str(), C}, 20000});
        } else {
            steps_.push_back({"career_setlist_fs", {C}, 20000});
        }
        steps_.push_back({"song", {Op("cap:song_highway", 14000)}, 30000});
        steps_.push_back({"song_over", {}, 600000});
        steps_.push_back({"career_newspaper_fs", {Op("cap:newspaper", 3000), "check:mag_photo"}, 30000});
    } else if (name == "quickplay_paper") {
        // Issues #203 / #204 (development aid): a quick play song (its
        // character random, quickplay_start_song), the highway
        // (cap:song_highway) and the newspaper photo (cap:newspaper).
        // GD06_WALK_SETLIST_DOWN=<n>: the n-th song below the first.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {D, C}, 10000});
        steps_.push_back({"quickplay_select_difficulty_fs", {C}, 20000});
        std::vector<Op> pick;
        for (int i = 0, n = SDL_getenv("GD06_WALK_SETLIST_DOWN") ? std::atoi(SDL_getenv("GD06_WALK_SETLIST_DOWN")) : 0; i < n; ++i) pick.push_back(D);
        pick.push_back(C);
        steps_.push_back({"quickplay_setlist_fs", pick, 20000});
        steps_.push_back({"song", {Op("cap:song_highway", 14000)}, 30000});
        steps_.push_back({"song_over", {}, 600000});
        steps_.push_back({"quickplay_win_song_fs", {Op("cap:newspaper", 3000), "check:mag_photo"}, 30000});
    } else if (name == "career") {
        // Career: band -> difficulty -> character hub -> venue -> setlist ->
        // the first song -> won -> newspaper -> autosave -> setlist [C: the
        // flow states GH3's own scripts walk, GD06_FLOWLOG].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});  // CAREER
        steps_.push_back({"career_choose_band_fs", {C}, 20000, true});  // not on the first play
        // The name: three letters (NEXT) then ACCEPT (Start) [C script menu_ebn
        // handlers], by the keyboard's Enter (Start on a text entry).
        steps_.push_back({"career_enter_band_name_fs", {C, C, C, "key:Return"}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"career_select_character_fs", {C}, 20000, true});  // first play
        // The career's first venue select plays singleplayer_01 and marks the band
        // (create_select_venue_menu; `$ game_mode_names . $ game_mode`, owner 1.5).
        steps_.push_back({"career_character_hub_fs", {"check:tag:band1_info_p1_career.first_venue_movie_played=0", "check:global:game_mode=p1_career", C}, 20000});
        steps_.push_back({"career_select_venue_fs", {"check:tag:band1_info_p1_career.first_venue_movie_played=1", C}, 20000});
        steps_.push_back({"career_setlist_fs", {C}, 20000});
        steps_.push_back({"song", {}, 30000});
        steps_.push_back({"song_over", {}, 600000});
        steps_.push_back({"career_newspaper_fs", {"check:mag_photo", C}, 30000});
        steps_.push_back({"career_cash_reward_fs", {C}, 30000, true});  // the song's cash (Progression_AwardCash)
        steps_.push_back({"career_unlock_1_fs", {C}, 30000, true});
        // The autosave as the original shows it (Xenia, GD06-210): SAVING... 3 s, SUCCESSFUL 1 s.
        steps_.push_back({"career_autosave_fs",
                          {Op("cap:career_autosave_saving", 1500), Op("check:drawntext:SAVING", 0), Op("cap:career_autosave_success", 2000),
                           Op("check:drawntext:SUCCESSFUL", 0)},
                          30000});
        steps_.push_back({"career_setlist_fs", {}, 30000});
    } else if (name == "career_encore" || name == "career_tier") {
        // GD06-006 (M5): Aerosmith's tier flow differs from GH3. A new band on
        // Medium plays tier 1 (GH3_Career_Songs tier1 =
        // [dreampolice, alltheyoungdudes, makeit, unclesalty, DrawTheLine],
        // level z_Nipmuc, defaultunlocked = 2). Only the two opening-act songs
        // are unlocked at first: Dream Police (Cheap Trick) and All the Young
        // Dudes (Mott the Hoople). Winning both completes the intro
        // (Progression_CheckIntroSongsComplete needs 2 songs > 2 stars) ->
        // Progression_TierAerosmithUnlock (current_transition = PREAEROSMITH,
        // unlocks Aerosmith's set) -> GuitarEvent_SongWon_Spawned plays the
        // PREAEROSMITH transition -> preaerosmith_win_song ->
        // career_aerosmith_confirmation_fs -> start_aerosmith_encore plays
        // Aerosmith's song (makeit, GetAerosmithEncoreSong tier1 -> index 2).
        // That is the third win (GH3_Career_NumSongToProgress medium = 3) ->
        // Progression_TierSongsComplete -> Progression_TierEncoreUnlock
        // (current_transition = preencore) -> career_encore_confirmation_fs ->
        // start_encore plays the encore (DrawTheLine, GetEncoreSong tier1 ->
        // the last tier song) -> Progression_TierEncoreComplete,
        // Progression_TierComplete (careertier1.complete, the AO_short_2
        // completion movie, tier 2 / z_MaxsKC unlocked) [C scripts
        // guitar_progression.qb / career_menu_flow.qb; the state names FLOWLOG].
        // A walk's song is won after 20 s (App: walkEndMs_), too short a
        // score for the > 2 stars progression needs: the walk turns on the
        // test aid App::songResult reads (GD06_WALK_FULLSTARS: a won walk song
        // reports base_score x 2.8 + 1, what the disc's own
        // setlist_debug_completesong writes), unless the caller set it.
        SDL_setenv_unsafe("GD06_WALK_FULLSTARS", "1", 0);
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});  // CAREER
        steps_.push_back({"career_choose_band_fs", {C}, 20000, true});
        steps_.push_back({"career_enter_band_name_fs", {C, C, C, Action::Start}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {D, C}, 20000});  // MEDIUM (num_songs_to_progress = 3)
        steps_.push_back({"career_select_character_fs", {C}, 20000, true});
        steps_.push_back({"career_character_hub_fs", {"check:global:current_difficulty=medium", C}, 20000});
        steps_.push_back({"career_select_venue_fs", {C}, 20000});
        // --- Opening act 1: Dream Police (Cheap Trick). The tier set list /
        //     tier screen is captured here (the opening-act songs are the only
        //     ones unlocked). GD06_WALK_FULLSTARS gives each win 5 stars so the
        //     tier progresses. ---
        steps_.push_back({"career_setlist_fs", {Op("shot:career_tier_setlist"), Op("setlist:dreampolice"), C}, 30000});
        steps_.push_back({"song", {}, 30000});
        steps_.push_back({"song_over", {}, 600000});
        steps_.push_back({"career_newspaper_fs", {"check:tag:career_song1_tier1.stars=5", C}, 30000});
        steps_.push_back({"career_cash_reward_fs", {C}, 30000, true});
        steps_.push_back({"career_unlock_1_fs", {C}, 30000, true});
        // --- Opening act 2: All the Young Dudes (Mott the Hoople) -> the intro
        //     is complete (CheckIntroSongsComplete, 2 songs > 2 stars) ->
        //     Progression_TierAerosmithUnlock -> Aerosmith takes the stage. ---
        steps_.push_back({"career_setlist_fs", {Op("setlist:alltheyoungdudes"), C}, 30000});
        steps_.push_back({"song", {}, 30000});
        steps_.push_back({"song_over", {}, 600000});
        // start_aerosmith_encore plays Aerosmith's song (makeit) straight from
        // the confirmation (no newspaper between), so the next step is the song.
        // The PLAY button only accepts input once the crowd shout has run
        // (g_encore_ready = 1, ~6 s), as the encore confirmation does.
        steps_.push_back({"career_aerosmith_confirmation_fs", {Op("shot:career_aerosmith"), Op("check:global:g_encore_ready=1", 8000), C}, 60000});
        steps_.push_back({"song", {}, 60000});
        steps_.push_back({"song_over", {}, 600000});
        // Aerosmith's song is the third win: Progression_TierSongsComplete ->
        // Progression_TierEncoreUnlock (preencore) -> the encore offer. (If the
        // tier instead needs a fourth song, the newspaper/setlist below carries
        // it; these steps are optional so the walk follows the real flow.)
        steps_.push_back({"career_newspaper_fs", {C}, 60000, true});
        steps_.push_back({"career_cash_reward_fs", {C}, 30000, true});
        steps_.push_back({"career_unlock_1_fs", {C}, 30000, true});
        steps_.push_back({"career_setlist_fs", {Op("setlist:unclesalty"), C}, 30000, true});
        steps_.push_back({"song", {}, 60000, true});
        steps_.push_back({"song_over", {}, 600000, true});
        // The tier's songs are complete: the encore offer (start_encore plays
        // the encore song straight away, so the next step is the song).
        steps_.push_back({"career_encore_confirmation_fs", {Op("shot:career_encore"), "check:tag:careertier1.complete=0", Op("check:global:g_encore_ready=1", 8000), C}, 90000});
        steps_.push_back({"song", {}, 60000});
        steps_.push_back({"song_over", {}, 600000});
        // The tier complete: the encore newspaper (careertier1.complete), the
        // AO_short_2 completion movie (played only with GD06_WALK_MOVIES), then
        // on to tier 2 (Progression_TierComplete / UnlockTier -> z_MaxsKC).
        steps_.push_back({"career_newspaper_fs", {"check:tag:careertier1.complete=1", C}, 90000});
        steps_.push_back({"career_cash_reward_fs", {C}, 60000, true});
        steps_.push_back({"career_unlock_1_fs", {C}, 60000, true});
        // Tier 2's venue select: progression reached the next tier.
        steps_.push_back({"career_select_venue_fs", {Op("shot:career_tier2"), "check:tag:careertier1.complete=1"}, 60000});
    } else if (name == "career_cutscenes") {
        // #213: the career's Aerosmith and encore transitions from a forced
        // career state (GD06_CAREER_FORCE, default aerosmith: the tier's first
        // opening act already won). GD06_WALK_PICK (default the tier 1 second
        // opening act) is the song won first: PREAEROSMITH, the AEROSMITH!
        // screen, aerosmith_entrance (songs[2]), then on Medium that third win
        // unlocks the encore: preencore, the ENCORE! screen, ENCORE. With
        // GD06_CAREER_FORCE=aerosmith:2 and GD06_WALK_PICK=alldayandallofthenight
        // the same at z_MaxsKC (tier 2).
        SDL_setenv_unsafe("GD06_WALK_FULLSTARS", "1", 0);
        SDL_setenv_unsafe("GD06_CAREER_FORCE", "aerosmith", 0);
        const std::string pick = SDL_getenv("GD06_WALK_PICK") ? SDL_getenv("GD06_WALK_PICK") : "alltheyoungdudes";
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});
        steps_.push_back({"career_choose_band_fs", {C}, 20000, true});
        steps_.push_back({"career_enter_band_name_fs", {C, C, C, Action::Start}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {D, C}, 20000});  // MEDIUM
        steps_.push_back({"career_select_character_fs", {C}, 20000, true});
        steps_.push_back({"career_character_hub_fs", {C}, 20000});
        steps_.push_back({"career_select_venue_fs", {Op("shot:cut_venue_select", 1500), C}, 20000});
        steps_.push_back({"career_setlist_fs", {Op("setlist:" + pick), C}, 30000});
        steps_.push_back({"song", {}, 60000});
        steps_.push_back({"song_over", {}, 600000});
        steps_.push_back({"career_aerosmith_confirmation_fs", {Op("check:global:g_encore_ready=1", 8000), Op("shot:cut_aerosmith"), C}, 60000, true});
        steps_.push_back({"song", {}, 60000, true});
        steps_.push_back({"song_over", {}, 600000, true});
        // Medium's encore needs the tier's four songs: the newspaper, then
        // the fourth (GD06_WALK_PICK2, default unclesalty) -> preencore.
        const std::string pick2 = SDL_getenv("GD06_WALK_PICK2") ? SDL_getenv("GD06_WALK_PICK2") : "unclesalty";
        steps_.push_back({"career_newspaper_fs", {C}, 60000, true});
        steps_.push_back({"career_cash_reward_fs", {C}, 30000, true});
        steps_.push_back({"career_unlock_1_fs", {C}, 30000, true});
        steps_.push_back({"career_setlist_fs", {Op("setlist:" + pick2), C}, 60000, true});
        steps_.push_back({"song", {}, 60000, true});
        steps_.push_back({"song_over", {}, 600000, true});
        steps_.push_back({"career_encore_confirmation_fs", {Op("check:global:g_encore_ready=1", 8000), Op("shot:cut_encore"), C}, 90000});
        steps_.push_back({"song", {}, 60000});
        steps_.push_back({"song_over", {}, 600000});
        steps_.push_back({"career_newspaper_fs", {C}, 90000});
    } else if (name == "career_quickplay") {
        // A career song in the venue picked (career_select_venue_fs), then
        // back to the main menu and a quick play song: each song loads its own
        // venue. Quick play has no venue select: setlist_choose_song's
        // `change { current_level = <g_last_venue_selected> }` changes nothing
        // (no such parameter), then quickplay_start_song picks a random
        // unlocked venue, guitarist and guitar (get_valid_venue_index) [C scripts].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});
        steps_.push_back({"career_choose_band_fs", {C}, 20000, true});
        steps_.push_back({"career_enter_band_name_fs", {C, C, C, Action::Start}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"career_select_character_fs", {C}, 20000, true});
        steps_.push_back({"career_character_hub_fs", {C}, 20000});
        steps_.push_back({"career_select_venue_fs", {C}, 20000});
        steps_.push_back({"career_setlist_fs", {C}, 20000});
        steps_.push_back({"song", {}, 30000});
        steps_.push_back({"song_over", {}, 600000});
        steps_.push_back({"career_newspaper_fs", {C}, 30000});
        steps_.push_back({"career_cash_reward_fs", {C}, 30000, true});
        steps_.push_back({"career_unlock_1_fs", {C}, 30000, true});
        steps_.push_back({"career_setlist_fs", {B}, 30000});
        steps_.push_back({"career_select_venue_fs", {B}, 20000, true});
        steps_.push_back({"career_character_hub_fs", {B}, 20000, true});
        steps_.push_back({"career_select_character_fs", {B}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {B}, 20000, true});
        steps_.push_back({"career_choose_band_fs", {B}, 20000, true});
        steps_.push_back({"main_menu_fs", {D, C}, 20000});  // QUICKPLAY: create_main_menu's order CAREER, QUICKPLAY, MULTIPLAYER, TRAINING, ONLINE, OPTIONS
        steps_.push_back({"quickplay_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"quickplay_setlist_fs", {C}, 20000});
        steps_.push_back({"song", {}, 30000});
    } else if (name == "dev_debug") {
        // GD06-041: Enhanced > Developer Debug Menu on -> the pause menu
        // offers GH3's DEBUG MENU (enable_button_cheats) -> its debug menu.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"set:enhanced:dev_debug_menu=on", D, C}, 10000});  // QUICKPLAY: create_main_menu's order CAREER, QUICKPLAY, MULTIPLAYER, TRAINING, ONLINE, OPTIONS
        steps_.push_back({"quickplay_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"quickplay_setlist_fs", {C}, 20000});
        steps_.push_back({"song", {Action::Start}, 30000});
        steps_.push_back({"quickplay_pause_fs", {"check:text:pause_debug_menu!=", D, D, D, D, D, C}, 20000});
        steps_.push_back({"debug_menu_fs", {"check:text:debug_vmenu!=never"}, 20000});
    } else if (name == "pad_unplugged") {
        // GD06-042: a pad as player 1, the keyboard given player 2; the pad
        // unplugged mid-song: GH3's controller_disconnect_fs ("YOU ARE ROCKING
        // OUT A BIT TOO HARD"); plugged back, RESUME and the song plays on.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"xpad_attach", Op("keyboard_p2", 600), D, C}, 10000});  // QUICKPLAY: create_main_menu's order CAREER, QUICKPLAY, MULTIPLAYER, TRAINING, ONLINE, OPTIONS
        steps_.push_back({"quickplay_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"quickplay_setlist_fs", {C}, 20000});
        steps_.push_back({"song", {Op("pad_detach", 10000)}, 30000});  // past the intro (playing_song = 1)
        steps_.push_back({"controller_disconnect_fs", {Op("xpad_attach", 1000), Op(C, 1500)}, 20000});
        steps_.push_back({"song_over", {}, 600000});
    } else if (name == "pause" || name == "pausequit") {
        // Start in the song -> GH3's pause menu (quickplay_pause_fs) -> RESUME
        // and the song plays on; pausequit: QUIT -> its warning -> YES -> the menus.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {D, C}, 10000});  // QUICKPLAY: create_main_menu's order CAREER, QUICKPLAY, MULTIPLAYER, TRAINING, ONLINE, OPTIONS
        steps_.push_back({"quickplay_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"quickplay_setlist_fs", {C}, 20000});
        // The keyboard: Esc pauses, Enter picks RESUME (pausequit: Start, the pad's).
        steps_.push_back({"song", {name == "pause" ? Op("key:Escape") : Op(Action::Start)}, 30000});
        if (name == "pause") {
            steps_.push_back({"quickplay_pause_fs", {Op("key:Return")}, 20000});
            steps_.push_back({"song_over", {}, 600000});
            steps_.push_back({"quickplay_win_song_fs", {}, 30000});
        } else {
            // The help bar's pills take the mouse over the song too: UP/DOWN's
            // lower half (down) and SELECT pick QUIT.
            steps_.push_back({"quickplay_pause_fs", {D, D, D, "click:helplow:UP/DOWN", "click:help:SELECT"}, 20000});
            steps_.push_back({"quickplay_quit_warning_fs", {D, C}, 20000});         // QUIT (not CANCEL)
            // NEW SONG: kill_gem_scroller. The menu comes 3 s after the state
            // (the quit's spawned_func waits first) [C script].
            // create_song_ended_menu: NEW SONG, MAIN MENU (no RETRY on this disc) [C script].
            steps_.push_back({"quickplay_song_ended_fs", {Op("wait", 4000), "select:NEW SONG", C}, 20000});
            steps_.push_back({"quickplay_setlist_fs", {}, 30000});
        }
    } else if (name == "lefty") {
        // W12F-34: Lefty Flip on for player 1 (user_options lefty_flip_p1, as
        // Options > Game Settings sets it) with a virtual Xbox 360 pad as
        // player 1. In the song the pad's A is the GREEN fret
        // (lefty_joypad_guitar: A RT RB LB LT), not the orange one
        // (joypad_guitar: LT LB RB RT A) [C: beatmatch_controller.dta]; in the
        // menus and the pause menu the flip is off.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"xpad_attach", Op("keyboard_p2", 600), "set:tag:user_options.lefty_flip_p1=1", "check:lefty:0", D, C}, 10000});  // QUICKPLAY (item 1 in Aerosmith)
        steps_.push_back({"quickplay_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"quickplay_setlist_fs", {C}, 20000});
        steps_.push_back({"song", {Op("check:lefty:1", 3000), "lefty_press", Op("lefty_release", 300), Op("check:lefty_frets", 300), Action::Start}, 30000});
        steps_.push_back({"quickplay_pause_fs", {"check:lefty:0", C}, 20000});  // RESUME
        steps_.push_back({"song_over", {}, 600000});
        steps_.push_back({"quickplay_win_song_fs", {}, 30000});
    } else if (name == "screen_fit") {
        // W12F-20 (#150): a 20:9 phone's window (2400 x 1080). Screen Fit
        // "fit": the 16:9 picture between black side bars, a touch on the
        // bar's inner edge at menu x 0; "stretch": the picture is the whole
        // window, its sides drawn, the window's corners at the menu's corners.
        steps_ = boot;
        steps_.push_back({"main_menu_fs",
                          {"set:enhanced:screen_mode=windowed", "window:2400x1080", "set:enhanced:screen_fit=fit",
                           Op("check:screen_fit=fit", 1000), "set:enhanced:screen_fit=stretch", Op("check:screen_fit=stretch", 1000),
                           "set:enhanced:screen_fit=fit", Op("check:screen_fit=fit", 1000)},
                          10000});
    } else if (name == "skip_intro") {
        // W12F-15 (#169): Enhanced > Skip Intro on from the start (the app
        // sets it for this walk): the boot's logo and intro movies are kept
        // from playing (PlayMovie), the rest of the boot goes on; the main
        // menu's own movie is not one of them.
        steps_ = boot;
        steps_.insert(steps_.begin(), {"bootup_press_any_button_fs", {"check:skipped_movies=atvi,ro_logo,ns_logo,intro"}, 30000});
        steps_.push_back({"main_menu_fs", {Op("check:skipped_movies=atvi,ro_logo,ns_logo,intro", 3000)}, 10000});
    } else if (name == "attract") {
        // Idle on "press any button": after 110 s the attract mode plays a
        // song by itself; a button ends it [C scripts attract_mode_spawner,
        // check_for_attract_mode_input].
        steps_ = {{"bootup_press_any_button_fs", {}, 30000},
                  {"bootup_attract_mode_fs", {}, 150000},
                  {"song", {Op(C, 8000)}, 60000},
                  {"bootup_press_any_button_fs", {}, 60000}};
    } else if (name == "vault") {
        // The Vault: career band 1 -> character hub -> THE STORE -> guitars ->
        // back -> back to the hub [C: career_character_hub_fs, store_fs].
        // First The Glitches' Vault (all bought for their band, GD06-026),
        // saved while their career is popped, then left: band 1's Vault
        // and the save must not have their purchases (GD06-096).
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});
        steps_.push_back({"career_choose_band_fs", {D, D, D, D, C}, 20000});
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"career_character_hub_fs", {D, D, D, D, C}, 20000});  // VISIT STORE
        steps_.push_back({"store_fs", {C}, 20000});
        steps_.push_back({"store_guitars_fs",
                          {"check:tag:Instrument_focus01.unlocked=1", "save:write", "check:save:Instrument_focus01.unlocked=0",
                           "check:save:Guitarist_Judy_Outfit2_Style2.unlocked=0", B},
                          20000});
        steps_.push_back({"store_fs", {B}, 20000});
        steps_.push_back({"career_character_hub_fs", {B}, 20000});
        steps_.push_back({"career_select_character_fs", {B}, 20000});
        steps_.push_back({"career_select_difficulty_fs", {B}, 20000});
        steps_.push_back({"career_choose_band_fs", {Action::Up, Action::Up, Action::Up, Action::Up, C}, 20000});
        steps_.push_back({"career_enter_band_name_fs", {C, C, C, Action::Start}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"career_select_character_fs", {C}, 20000, true});
        steps_.push_back({"career_character_hub_fs", {D, D, D, D, C}, 20000});  // VISIT STORE
        steps_.push_back({"store_fs", {C}, 20000});
        // The first category; band 1's Vault is the save's own (not The Glitches', GD06-026).
        steps_.push_back({"store_guitars_fs",
                          {"check:tag:Instrument_focus01.unlocked=0", "check:tag:Guitarist_Judy_Outfit2_Style2.unlocked=0", "save:write",
                           "check:save:Instrument_focus01.unlocked=0", B},
                          20000});
        steps_.push_back({"store_fs", {B}, 20000});
        steps_.push_back({"career_character_hub_fs", {}, 20000});
    } else if (name == "cheats") {
        // Options -> CHEATS -> enter cheat (the 6th item, after this disc's
        // five cheats) -> Performance Mode's chords, strummed (this disc's
        // guitar_hero_cheats unlock_pattern 69632 69632 4097 4112 69632 69632
        // 4097 4112: GR GR RO RB GR GR RO RB; not GH3's) -> Start [C data].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"click:menu:main_menu_options_text"}, 10000});
        steps_.push_back({"options_select_option_fs", {D, D, D, D, D, D, D, D, C}, 20000});  // CHEATS
        steps_.push_back({"options_cheats_fs", {"select:enter cheat", C}, 20000});
        std::vector<Op> chords;
        for (const char* f : {"11000", "11000", "1001", "1010", "11000", "11000", "1001", "1010"}) {
            chords.push_back(Op(("frets:" + std::string(f)).c_str()));
            chords.push_back(D);  // strum
            chords.push_back(Op("frets:0"));
        }
        chords.push_back(Op("key:Return"));  // FINISH ENTERING CHEAT: the keyboard's Enter is Start on the entry
        steps_.push_back({"options_enter_new_cheat_fs", chords, 20000});
        steps_.push_back({"options_cheats_fs", {"check:text:Cheat_PerformanceMode_Text!=locked"}, 20000});
    } else if (name == "touchcheat") {
        // GD06-117 (#85): Enter Cheat by touch. Touch on; fingers tap OPTIONS
        // and ENTER CHEAT; Performance Mode's chords on the training
        // guitar's fret buttons (two fingers landing together hold the chord
        // and strum it, as Down), lifted after each; the on-screen START
        // button finishes -> the cheat is unlocked (no longer "locked").
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"set:enhanced:touch=on", "tap:menu:main_menu_options_text"}, 10000});
        steps_.push_back({"options_select_option_fs", {D, D, D, D, D, D, D, D, C}, 20000});  // CHEATS (options_change_index: no menu to tap)
        steps_.push_back({"options_cheats_fs", {"check:text:Cheat_PerformanceMode_Text==locked", "tap:menu:Cheat_EnterCheat_Text"}, 20000});
        std::vector<Op> chords{Op("wait", 1200)};  // the guitar's zoom-in and cheats_watch_buttons' 0.75 s
        // This disc's Performance Mode code (cheats walk) [C data guitar_hero_cheats].
        for (uint32_t pat : {0x11000u, 0x11000u, 0x1001u, 0x1010u, 0x11000u, 0x11000u, 0x1001u, 0x1010u}) {
            std::string downs, ups;
            int id = 10;
            for (int k = 0; k < 5; ++k)
                if (pat & (0x10000u >> (4 * k))) {
                    downs += (downs.empty() ? "" : ";") + std::to_string(id) + ":" + std::to_string(506 + 67 * k) + ",543";
                    ups += (ups.empty() ? "" : ";") + std::to_string(id++);
                }
            char hex[16];
            std::snprintf(hex, sizeof hex, "%x", pat);
            chords.push_back(Op("finger:down:" + downs, 250));
            chords.push_back(Op(std::string("check:held=") + hex, 250));
            chords.push_back(Op("finger:up:" + ups, 0));
            chords.push_back(Op("check:held=0", 150));
        }
        chords.push_back(Op("finger:down:30:1246,472", 300));  // the on-screen START (Input::touchButtons)
        chords.push_back(Op("finger:up:30", 100));
        steps_.push_back({"options_enter_new_cheat_fs", chords, 20000});
        steps_.push_back({"options_cheats_fs", {"check:text:Cheat_PerformanceMode_Text!=locked"}, 20000});
    } else if (name == "glitches") {
        // The Glitches: band slot 5, everything unlocked (ui/glitches.h): its
        // name and cash, then chosen, its career's last tier complete.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"check:tag:band5_info_p1_career.cash=1000000", C}, 10000});
        steps_.push_back({"career_choose_band_fs", {D, D, D, D, C}, 20000});
        steps_.push_back({"career_select_difficulty_fs", {Action::Down, Action::Down, Action::Down, C}, 20000});
        // The Vault all bought for this band only (GD06-026). Aerosmith's
        // career has 6 tiers (GH3_Career_Songs num_tiers = 6, tier6 "6. Rock 'N
        // Roll Legends", level z_hof; GH3 had 8 and z_hell) [C data].
        steps_.push_back({"career_character_hub_fs",
                          {"check:tag:careertier6.complete=1", "check:tag:career_song1_tier6.stars=5", "check:tag:Instrument_focus01.unlocked=1", C},
                          20000});
        // Its venues are unlocked too: the list moves (owner report 1.4). The
        // career's atoms (GD06-116) leave current_level on the last tier's
        // venue (Progression_UnlockTier 6: z_hof, the 6th poster: one level a
        // tier), so the list starts there.
        steps_.push_back({"career_select_venue_fs", {"check:tag:venue_z_hof.unlocked=1", "check:focus:venue_5", "key:Down", "wait", "check:focus:venue_4", B}, 20000});
        steps_.push_back({"career_character_hub_fs", {}, 20000});

    } else if (name == "setlist_tabs") {
        // GD06-090: quick play's set list tabs: blue THE VAULT (pad_option ->
        // tab_bonus, the bonus songs), yellow SETLIST (pad_option2 ->
        // tab_setlist). This disc has no DOWNLOADS tab: setlist_event_handlers
        // has only those two (GH3's orange DOWNLOADS step is gone) [C data
        // setlist_event_handlers, scripts change_tab, setlist_show_helperbar].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {D, C}, 10000});  // QUICKPLAY: create_main_menu's order CAREER, QUICKPLAY, MULTIPLAYER, TRAINING, ONLINE, OPTIONS
        steps_.push_back({"quickplay_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"quickplay_setlist_fs",
                          {"wait", "check:global:current_tab=tab_setlist", Action::Fret3, "wait", "wait", "check:global:current_tab=tab_bonus",
                           "check:text:sl_text_1!=", "log:focus", Action::Down, "log:focus", Action::Fret2, "wait", "wait",
                           "check:global:current_tab=tab_setlist",
                           // A bonus song bought (its save tag unlocked): listed and played.
                           "set:tag:walkthisway.unlocked=1", Action::Fret3, "wait", "wait", C},
                          20000});
        steps_.push_back({"song", {"check:global:current_tab=tab_bonus", "check:global:current_song=walkthisway"}, 30000});

    } else if (name == "cutcontent") {
        // GD06-110: Enable Cut Content removed from Enhanced Options: a saved
        // "on" is dropped on load, a set to on refused, the row is gone; The
        // Glitches (every character unlocked) -> CHANGE CHARACTER -> down
        // past the last character: this disc's 12 guitarists on one page
        // (the GD06-094 paging stays, unreachable). 12 = Musician_Profiles'
        // Type Guitarist entries get_valid_character_index keeps: Axel, Casey,
        // Izzy, Judy, Johnny, Lars, Midori, Xavier, DMC, JoeP, BradW, TomH
        // (the four JoeP song variants are character_select_ignore,
        // BoneMan_Axel debug_only, no profile is marked aerosmith) [C data
        // Musician_Profiles, scripts cs_get_total_guitarists]. GH3 had 13.
        steps_ = boot;
        steps_.push_back({"main_menu_fs",
                          {"check:cut_content_ignored", "set:enhanced:cut_content=on", "check:enhanced:cut_content=off", "check:backends_saved",
                           "click:menu:main_menu_options_text"},
                          10000});
        steps_.push_back({"options_select_option_fs", {"click:item"}, 20000});
        steps_.push_back({"port_enhanced", {"hover:row:no_fail", "check:norow:cut_content", "rclick"}, 10000});
        steps_.push_back({"options_select_option_fs", {B}, 20000});
        steps_.push_back({"main_menu_fs", {"wait", C}, 20000});
        steps_.push_back({"career_choose_band_fs", {D, D, D, D, C}, 20000});
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"career_character_hub_fs", {D, C}, 20000});  // CHANGE CHARACTER
        std::vector<Op> cs{Op("wait"), Op("wait")};
        for (int i = 0; i < 20; ++i) cs.push_back(Op(D, 300));
        cs.push_back(Op("log:cs"));
        cs.push_back(Op("check:global:g_cs_jumped_p1=0"));
        cs.push_back(Op("check:global:cs_total_guitarists_p1=12"));
        // Quick play's random guitarist keeps to the same 12 (GD06-091).
        cs.push_back(Op("check:qp_guitarists=12"));
        steps_.push_back({"career_select_character_fs", cs, 20000});

    } else if (name == "boss") {
        // GD06-006 (M5): Aerosmith's only boss is Joe Perry (bossjoe), tier 6
        // (GH3_Career_Songs tier6 songs index 2, $boss, Boss_Joe_Props, level
        // z_hof). The Glitches (every tier complete) start their venue select
        // on the last unlocked tier's venue (Progression_UnlockTier 6 ->
        // z_hof), so the first venue is tier 6's. Reach the boss: the setlist's
        // bossjoe -> GH3's battle help ("JOE PERRY CHALLENGES YOU!") -> BATTLE
        // -> the boss battle starts. The walk ends while the battle plays (the
        // gate is reaching the boss; GD06_END_AT caps it if a full play is
        // wanted) [C data GH3_Career_Songs, scripts start_gem_scroller].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});
        steps_.push_back({"career_choose_band_fs", {D, D, D, D, C}, 20000});  // The Glitches (slot 5)
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});  // EASY
        steps_.push_back({"career_character_hub_fs", {C}, 20000});  // PLAY SHOW
        steps_.push_back({"career_select_venue_fs", {C}, 20000});  // z_hof (tier 6)
        steps_.push_back({"career_setlist_fs", {Op("shot:boss_setlist"), "setlist:bossjoe", C}, 20000});
        // career_battle_help_fs is "JOE PERRY WANTS TO BATTLE!" (Boss_Joe_Props,
        // the battle-gems helper). The shot captures it; C presses BATTLE
        // (start_song -> the boss battle). The first time in
        // (gbh_first_time_in = 1) wait_and_show_ready focuses the text after
        // 4 s and shows the BATTLE / DECLINE pills at 9.8 s: an earlier press
        // does nothing, so C waits for the pills [C scripts
        // create_battle_helper_menu, wait_and_show_ready]. The battle starting
        // ends the walk (it plays to a KO).
        steps_.push_back({"career_battle_help_fs", {Op("shot:boss_help", 2000), Op(C, 8500)}, 20000});  // JOE PERRY WANTS TO BATTLE!: BATTLE
        steps_.push_back({"song", {}, 60000});
    } else if (name == "boss_keys") {
        // GD06-120: the disc's one boss battle, Joe Perry (bossjoe, tier 6:
        // GH3_Career_Songs tier6 songs index 2, $boss; GH3's Slash is not on
        // this disc) played on the keys as a player plays it (App::walkKeyBot:
        // the notes on the fret keys, Require Strum off; a card fired as it
        // comes; the Whammy key worked under a Whammy attack): the player gets
        // power-ups from the battle phrases, Joe's attacks end and the frets
        // play again after them. The Glitches' venue select starts on tier 6's z_hof.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"xpad_attach", "keyboard_p1", "keyboard_nostrum", C}, 10000});
        steps_.push_back({"career_choose_band_fs", {D, D, D, D, C}, 20000});
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"career_character_hub_fs", {C}, 20000});
        steps_.push_back({"career_select_venue_fs", {C}, 20000});
        steps_.push_back({"career_setlist_fs", {"setlist:bossjoe", C}, 20000});
        steps_.push_back({"career_battle_help_fs", {Op(C, 10500)}, 20000});  // BATTLE once its pills show (boss walk)
        steps_.push_back({"song", {}, 60000});
        steps_.push_back({"song_over", {"check:battlekeys"}, 900000});
    // boss_devil (GH3's Lou, bossdevil, and its start_devil_finish restart)
    // is gone: this disc has no such boss. GH3_Career_Songs has one boss song,
    // bossjoe (tier 6), there is no bossdevil song pak, and Boss_Devil_Props /
    // start_devil_finish are unused leftovers [C data].
    } else if (name == "boss_helper") {
        // The boss after the song that unlocks it (GD06-038): a new band on
        // Easy; Dream Police (tier 1, unlocked from the start) played and,
        // during it, the disc's own Progression_TierBossUnlock tier = 6 (what
        // Progression_SongWon runs when a win completes tier 6, the one tier
        // with a $boss: Progression_GetBossSong -> bossjoe, its tag and
        // unlock, current_transition = preboss); the song won: GuitarEvent_SongWon_Spawned's preboss ->
        // preboss_win_song -> start_boss (show_boss_helper_screen = 1) -> the
        // boss song set up, its helper (should_play_boss_intro) ->
        // battle_mode_helper -> BATTLE -> the battle [C scripts].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});
        steps_.push_back({"career_choose_band_fs", {C}, 20000, true});
        steps_.push_back({"career_enter_band_name_fs", {C, C, C, Action::Start}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"career_select_character_fs", {C}, 20000, true});
        steps_.push_back({"career_character_hub_fs", {C}, 20000});
        steps_.push_back({"career_select_venue_fs", {C}, 20000});
        steps_.push_back({"career_setlist_fs", {"setlist:dreampolice", C}, 30000});
        steps_.push_back({"song", {Op("script:Progression_TierBossUnlock tier=6", 3000)}, 30000});
        steps_.push_back({"song_over", {}, 900000});
        steps_.push_back({"career_autosave_boss_confirmation_fs", {}, 60000, true});
        steps_.push_back({"career_battle_help_boss_confirmation_fs", {Op(C, 10500)}, 60000});  // the boss's help: BATTLE once its pills show (boss walk)
        steps_.push_back({"song", {}, 60000});
        steps_.push_back({"song_over", {}, 900000});
        steps_.push_back({"career_newspaper_fs", {}, 60000});
    } else if (name == "back") {
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {D, C}, 10000});  // QUICKPLAY: create_main_menu's order CAREER, QUICKPLAY, MULTIPLAYER, TRAINING, ONLINE, OPTIONS
        steps_.push_back({"quickplay_select_difficulty_fs", {B}, 20000});
        steps_.push_back({"main_menu_fs", {}, 20000});
    } else if (name == "hyperspeed") {
        // W12F-38: main menu -> OPTIONS -> ENHANCED: GH3's own Hyperspeed
        // (Hyperspeed Level) runs toggle_hyperspeed: off, 1 .. 5, off
        // [C scripts create_cheats_menu, toggle_hyperspeed].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"click:menu:main_menu_options_text"}, 10000});
        steps_.push_back({"options_select_option_fs", {"click:item"}, 20000});
        steps_.push_back({"port_enhanced",
                          {"check:global:Cheat_Hyperspeed=-1", "click:row:cheat_hyperspeed_level", "check:global:Cheat_Hyperspeed=1",
                           "click:row:cheat_hyperspeed_level", "check:global:Cheat_Hyperspeed=2", "click:row:cheat_hyperspeed_level",
                           "click:row:cheat_hyperspeed_level", "click:row:cheat_hyperspeed_level", "check:global:Cheat_Hyperspeed=5",
                           "click:row:cheat_hyperspeed_level", "check:global:Cheat_Hyperspeed=0", "check:tag:user_options.unlock_Cheat_Hyperspeed=1",
                           "rclick"},
                          10000});
        steps_.push_back({"options_select_option_fs", {B}, 20000});
        steps_.push_back({"main_menu_fs", {}, 20000});
    } else if (name == "av_offsets") {
        // W12F-37: main menu -> OPTIONS -> ENHANCED: the Audio / Video Offset
        // rows set by hand: Right / Left 1 ms, Select 10 ms steps (and back),
        // the arrows clicked (row- / row+), the range's ends (-300 .. 500)
        // kept, Reset Calibration back to 0.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"click:menu:main_menu_options_text"}, 10000});
        steps_.push_back({"options_select_option_fs", {"click:item"}, 20000});
        steps_.push_back({"port_enhanced",
                          {"check:enhanced:audio_offset=0", "check:enhanced:video_offset=0",
                           "hover:row:audio_offset", Action::Right, Action::Right, "check:enhanced:audio_offset=2", Action::Left,
                           "check:enhanced:audio_offset=1", C, Action::Right, "check:enhanced:audio_offset=11", "shot:enhanced_offsets", "click:row:audio_offset-",
                           "check:enhanced:audio_offset=1", "click:row:audio_offset", "click:row:video_offset+", "check:enhanced:video_offset=1",
                           "click:row:video_offset-", "click:row:video_offset-", "check:enhanced:video_offset=-1", "set:enhanced:audio_offset=499",
                           "click:row:audio_offset+", "click:row:audio_offset+", "check:enhanced:audio_offset=500", "set:enhanced:video_offset=-299",
                           "hover:row:video_offset", Action::Left, Action::Left, "check:enhanced:video_offset=-300", "click:row:calibrate_reset",
                           "check:enhanced:audio_offset=0", "check:enhanced:video_offset=0",
                           "rclick"},
                          10000});
        steps_.push_back({"options_select_option_fs", {B}, 20000});
        steps_.push_back({"main_menu_fs", {}, 20000});
    } else if (name == "enhanced_backends") {
        // GDCORE-010 (universal-menus.md "Backends"): main menu -> OPTIONS ->
        // ENHANCED -> Audio Backend miniaudio: Restart Now / Later opens, Back
        // is Later (the value kept, the screen stays) -> OpenAL -> the
        // pop-up's Restart Now clicked: the game starts again in this
        // process, back on Enhanced Options (enhanced_backends_restarted).
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"click:menu:main_menu_options_text"}, 10000});
        steps_.push_back({"options_select_option_fs", {"click:item"}, 20000});
        steps_.push_back({"port_enhanced",
                          {"check:audio_now=local", "click:row:audio_backend", "click:option:1", "check:asking=1", B, "check:asking=0",
                           "check:enhanced:audio_backend=miniaudio", "click:row:graphics_backend", "click:option:2", "check:asking=0",  // Vulkan: the one running
                           "click:row:audio_backend", "click:option:2", "check:asking=1", "click:ask:0"},
                          10000});
    } else if (name == "enhanced_backends_restarted") {
        // After Restart Now: straight back on Enhanced Options (no boot
        // screens), on OpenAL, with the walk's settings; Back leads to GH3's
        // options and the main menu as always.
        steps_.push_back({"port_enhanced", {"check:enhanced:audio_backend=openal", "check:audio_now=openal", "check:asking=0", B}, 90000});
        steps_.push_back({"options_select_option_fs", {B}, 20000});
        steps_.push_back({"main_menu_fs", {}, 20000});
    } else if (name == "enhanced") {
        // Gate 9 (docs/spec/universal.md): main menu -> OPTIONS -> ENHANCED on
        // a fresh save. The fleet defaults (spec-enhanced-menu.md "Default
        // settings per OS", Linux): FPS counter on, full screen no border,
        // 1080p, sharp UI, bloom none, 60 FPS; every added effect, cheat and
        // the intro skip off (the original). A check box clicked turns on and
        // off again; Back leads to GH3's options and the main menu.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"click:menu:main_menu_options_text"}, 10000});
        steps_.push_back({"options_select_option_fs", {"click:item"}, 20000});
        steps_.push_back({"port_enhanced",
                          {"check:enhanced:fps_counter=on", "check:enhanced:screen_mode=borderless", "check:enhanced:internal_res=1080",
                           "check:enhanced:sharp_ui=on", "check:enhanced:bloom=none", "check:enhanced:max_fps=60", "check:enhanced:touch=off",
                           "check:enhanced:skip_intro=off", "check:enhanced:no_fail=off", "check:enhanced:autoplay=off",
                           "check:enhanced:hopo_mode=original", "check:enhanced:easy_chords=off", "check:enhanced:cut_content=off",
                           "check:enhanced:cheat_multiplier=off", "check:enhanced:cheat_full_sp=off", "check:enhanced:timing_offset=0",
                           "check:enhanced:no_shaky_cam=off", "click:row:no_shaky_cam", "check:enhanced:no_shaky_cam=on",
                           "click:row:no_shaky_cam", "check:enhanced:no_shaky_cam=off", B},
                          10000});
        steps_.push_back({"options_select_option_fs", {B}, 20000});
        steps_.push_back({"main_menu_fs", {}, 20000});
    } else if (name == "mouse") {
        // The mouse alone: hover OPTIONS on the main menu (focused), click it
        // -> Options -> click the help bar's ENHANCED -> In-Game Max FPS's
        // dropdown clicked open, 120 clicked -> right click -> Options -> the
        // help bar's BACK clicked -> main (docs/guidelines/universal_launcher.md).
        steps_ = boot;
        // ONLINE is greyed and skipped (GH3's demo_mode_disable, GD06-101):
        // Up from CAREER wraps to OPTIONS, the pad's Down and the keyboard's
        // back to CAREER, and the mouse over ONLINE focuses nothing.
        steps_.push_back({"main_menu_fs",
                          {Action::Up, "check:selected:main_menu_options_text", "key:Down", "check:selected:main_menu_career_text", Action::Up, D,
                           "check:selected:main_menu_career_text", "hover:menu:main_menu_leaderboards_text", "check:selected:main_menu_career_text",
                           "hover:menu:main_menu_options_text", "check:selected:main_menu_options_text", "click:menu:main_menu_options_text"},
                          10000});
        steps_.push_back({"options_select_option_fs", {"click:item"}, 20000});
        steps_.push_back({"port_enhanced",
                          {"hover:row:max_fps", "click:row:max_fps", "click:option:1", "check:enhanced:max_fps=120",
                           // Audio Backend (GDCORE-010): local, the one running, chosen again asks nothing.
                           "click:row:audio_backend", "click:option:0", "check:asking=0", "check:enhanced:audio_backend=local",
                           // Export User Files, a setting changed, Load User Settings brings it back (the dialogs answered with the save folder).
                           // Accessibility > Easy Chords (GDALL-039): off on a fresh save; on, exported, and loaded back.
                           "check:enhanced:easy_chords=off", "click:row:easy_chords", "check:enhanced:easy_chords=on", "shot:enhanced_accessibility",
                           "dialog:savedir", "click:row:export", "set:enhanced:max_fps=60", "set:enhanced:easy_chords=off", "click:row:load_settings",
                           "check:enhanced:max_fps=120", "check:enhanced:easy_chords=on", "click:row:load_progress", "set:enhanced:audio_offset=40", "set:enhanced:video_offset=-20", "click:row:calibrate_reset", "check:enhanced:audio_offset=0", "check:enhanced:video_offset=0",
                           "click:row:cheat_air_guitar", "check:global:Cheat_AirGuitar=1", "click:row:cheat_air_guitar", "check:global:Cheat_AirGuitar=2",
                           // W12F-38: Hyperspeed is GH3's level cheat (toggle_hyperspeed): off, 1 .. 5, off.
                           "click:row:cheat_hyperspeed_level", "check:global:Cheat_Hyperspeed=1", "click:row:cheat_hyperspeed_level", "check:global:Cheat_Hyperspeed=2",
                           "click:row:cheat_hyperspeed_level", "click:row:cheat_hyperspeed_level", "click:row:cheat_hyperspeed_level", "check:global:Cheat_Hyperspeed=5",
                           "click:row:cheat_hyperspeed_level", "check:global:Cheat_Hyperspeed=0", "check:tag:user_options.unlock_Cheat_Hyperspeed=1",
                           // GD06-117 (#85): a cheat switched on here is listed in Options > Cheats (its user_options tag);
                           // Unlocked All Songs unlocks once, as its code does (a bonus song, locked on a fresh save).
                           "check:tag:user_options.unlock_Cheat_AirGuitar=1", "check:tag:walkthisway.unlocked=0",
                           "click:row:cheat_unlocked_all_songs", "check:tag:walkthisway.unlocked=1",
                           "rclick"},
                          10000});
        steps_.push_back({"options_select_option_fs", {"click:help:BACK"}, 10000});
        steps_.push_back({"main_menu_fs", {}, 20000});
    } else if (name == "mouseall") {
        // Then (gate 6: every option and legend clickable, the pause menus
        // too) every flow state --uitest starts, not a hand-picked list:
        // each focused menu's items and each help-bar pill drawn must have a
        // hit box that the mouse focuses (mouseStateCheck).
        mouseEnum_ = true;
        // GD06-111: the help bar's pills on every screen the walk reaches take
        // the mouse over all they draw (check:pills), and clicked (at their
        // backing's left end: click:helpend) do what their buttons do; the
        // port's screens' three pills too (click:porthelp).
        const Op W("wait"), P("check:pills");
        steps_ = boot;
        steps_.push_back({"main_menu_fs",
                          {W, W, P, "click:helpend:UP/DOWN", "check:selected:main_menu_options_text", "click:helplow:UP/DOWN",
                           "check:selected:main_menu_career_text", "click:helpend:GAMEPADS"},
                          10000});
        steps_.push_back({"port_gamepads", {Op("click:porthelp:2low", 700), "click:porthelp:2top", "click:porthelp:1"}, 10000});
        steps_.push_back({"main_menu_fs", {W, "click:menu:main_menu_options_text"}, 10000});
        steps_.push_back({"options_select_option_fs", {W, W, P, "click:helpend:ENHANCED"}, 20000});
        steps_.push_back({"port_enhanced", {Op("click:porthelp:2low", 700), "click:porthelp:2top", "click:porthelp:1"}, 10000});
        const std::pair<int, const char*> screens[] = {{0, "options_audio_settings_fs"},       {1, "options_calibrate_lag_fs"},
                                                       {2, "options_controller_settings_fs"}, {4, "options_data_settings_fs"},
                                                       {5, "options_bonus_videos_fs"},        {7, "options_top_rockers_select_mode_fs"},
                                                       {8, "options_cheats_fs"}};
        for (const auto& [downs, state] : screens) {
            std::vector<Op> go{W};
            for (int k = 0; k < downs; ++k) go.push_back(D);
            go.push_back(C);
            steps_.push_back({"options_select_option_fs", go, 20000});
            steps_.push_back({state, {W, W, W, P, "click:helpend:BACK"}, 20000});
        }
        steps_.push_back({"options_select_option_fs", {W, W, "click:helpend:BACK"}, 20000});
        steps_.push_back({"main_menu_fs", {W, D, C}, 20000});  // QUICKPLAY (create_main_menu: CAREER, QUICKPLAY, MULTIPLAYER, ...)
        steps_.push_back({"quickplay_select_difficulty_fs", {W, W, P, "click:helpend:SELECT"}, 20000});
        // The set list's four pills (setlist_show_helperbar: UP/DOWN, SELECT,
        // BACK, blue THE VAULT -> the bonus tab; no DOWNLOADS tab on this
        // disc: setlist_event_handlers has pad_option2 / pad_option only)
        // each take their own clicks [C scripts menu_setlist.qb].
        steps_.push_back({"quickplay_setlist_fs",
                          {W, W, W, P, "click:helpend:THE VAULT", W, W, "check:global:current_tab=tab_bonus", P, "click:helpend:BACK"},
                          20000});
        steps_.push_back({"quickplay_select_difficulty_fs", {W, "click:helpend:BACK"}, 20000});
        steps_.push_back({"main_menu_fs", {W, C}, 20000});  // CAREER
        steps_.push_back({"career_choose_band_fs", {W, W, P, C}, 20000, true});
        steps_.push_back({"career_enter_band_name_fs", {W, W, P, C, C, C, W, "click:helpend:ACCEPT"}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {W, W, P, "click:helpend:SELECT"}, 20000});
        steps_.push_back({"career_select_character_fs", {W, W, W, P, C}, 20000, true});
        steps_.push_back({"career_character_hub_fs", {W, W, P, D, D, D, D, C}, 20000});  // VISIT STORE
        steps_.push_back({"store_fs", {W, W, W, P, "click:helpend:BACK"}, 20000});
        steps_.push_back({"career_character_hub_fs", {W, C}, 20000});  // PLAY SHOW
        steps_.push_back({"career_select_venue_fs", {W, W, P, "click:helpend:SELECT"}, 20000});
        steps_.push_back({"career_setlist_fs", {W, W, W, P, C}, 20000});
        steps_.push_back({"song", {Op(Action::Start, 3000)}, 30000});
        // The pause menu (no BACK pill: Start resumes) -> OPTIONS and back -> QUIT -> its warning: QUIT.
        steps_.push_back({"career_pause_fs", {W, W, P, "select:OPTIONS", "click:helpend:SELECT"}, 20000});
        steps_.push_back({"career_pause_options_fs", {W, W, P, "click:helpend:BACK"}, 20000});
        steps_.push_back({"career_pause_fs", {W, W, "select:QUIT", "click:helpend:SELECT"}, 20000});
        // The popups' items (no help bar) take hover and click: QUIT (not
        // CANCEL), then NEW SONG (pausequit's keys, by the mouse).
        steps_.push_back({"career_quit_warning_fs", {W, W, "hover:menuitem:1", "check:menusel:1", "click:menuitem:1"}, 20000});
        // create_song_ended_menu: NEW SONG (0), MAIN MENU (1) [C script].
        steps_.push_back({"career_song_ended_fs", {Op("wait", 4000), "hover:menuitem:1", "check:menusel:1", "hover:menuitem:0", "check:menusel:0", "click:menuitem:0"}, 20000});
        steps_.push_back({"career_setlist_fs", {}, 40000});
    } else if (name == "venues") {
        // Career venue select: down moves the focus to the next venue (owner
        // report: stuck on the first) [C script create_select_venue_menu].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});
        steps_.push_back({"career_choose_band_fs", {C}, 20000, true});
        steps_.push_back({"career_enter_band_name_fs", {C, C, C, Action::Start}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"career_select_character_fs", {C}, 20000, true});
        steps_.push_back({"career_character_hub_fs", {"unlock:all", C}, 20000});  // the venues unlocked (as progress does)
        // A new career starts on tier 1's venue: Progression_Init, the first
        // atom, sets current_level (tier 1's z_Nipmuc) (GD06-116; before,
        // the global's default).
        steps_.push_back({"career_select_venue_fs", {"check:focus:venue_0", Action::Up, "wait", "check:focus:venue_1", Action::Up, "wait", "check:focus:venue_2", D, "wait",
                                                     "check:focus:venue_1", "key:Down", "wait", "check:focus:venue_0", "key:Up", "wait",
                                                     "check:focus:venue_1", B}, 20000});
        steps_.push_back({"career_character_hub_fs", {}, 20000});
    } else if (name == "hub") {
        // The character hub's CHANGE OUTFIT and CHANGE GUITAR screens
        // (GD06-043) [C data
        // career_character_hub_fs].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});
        steps_.push_back({"career_choose_band_fs", {C}, 20000, true});
        steps_.push_back({"career_enter_band_name_fs", {C, C, C, Action::Start}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"career_select_character_fs", {C}, 20000, true});
        steps_.push_back({"career_character_hub_fs", {D, D, C}, 20000});  // PLAY SHOW, CHANGE CHARACTER, CHANGE OUTFIT
        steps_.push_back({"career_select_outfit_fs", {B}, 20000});
        steps_.push_back({"career_character_hub_fs", {D, D, D, C}, 20000});  // CHANGE GUITAR
        steps_.push_back({"career_select_guitar_fs", {C}, 20000});  // the guitar chosen: back to the hub
        steps_.push_back({"career_character_hub_fs", {}, 20000});
    } else if (name == "store") {
        // The Vault's pages no other walk opens (GD06-043): finishes, songs,
        // characters, outfits, styles, videos -- each opened and backed out
        // of [C data store_fs].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});
        steps_.push_back({"career_choose_band_fs", {C}, 20000, true});
        steps_.push_back({"career_enter_band_name_fs", {C, C, C, Action::Start}, 20000, true});
        steps_.push_back({"career_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"career_select_character_fs", {C}, 20000, true});
        steps_.push_back({"career_character_hub_fs", {D, D, D, D, C}, 20000});  // VISIT STORE
        const std::pair<int, const char*> pages[] = {{1, "store_finishes_fs"}, {2, "store_songs_fs"},   {3, "store_characters_fs"},
                                                     {4, "store_outfits_fs"},  {5, "store_styles_fs"}, {6, "store_videos_fs"}};
        for (const auto& [downs, state] : pages) {
            std::vector<Op> go(size_t(downs), D);
            go.push_back(C);
            steps_.push_back({"store_fs", go, 20000});
            if (downs == 0) steps_.push_back({state, {C, Op(Action::Up, 300), Op(Action::Up, 300), B, B}, 20000});
            // The characters' names stay centred on the frame (x 900) from one to the next (GD06-099).
            else if (downs == 3) steps_.push_back({state, {"wait", "check:centrex:character_name_text=900", D, "wait", "wait", "wait", "check:centrex:character_name_text=900", B}, 20000});
            else steps_.push_back({state, {B}, 20000});
        }
        steps_.push_back({"store_fs", {}, 20000});
    } else if (name == "tutorial") {
        // Training -> TUTORIAL -> the first lesson (run_training_script) ->
        // Start: the lesson's pause (create_training_pause_handler's pad_start,
        // show_training_pause_screen: CONTINUE, RESTART, QUIT) -> QUIT -> its
        // warning (CANCEL, QUIT; tutorial_quit_warning waits 0.7 s first) ->
        // QUIT: quit_tutorial, the lesson list [C scripts guitar_training_funcs.qb].
        // The tutorials need a guitar on player 1 (IsGuitarController): a
        // virtual Xbox 360 guitar, the keyboard moved to player 2.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"guitar_attach", Op("keyboard_p2", 600), Op("click:menu:main_menu_training_text", 500)}, 10000});
        steps_.push_back({"practice_select_mode_fs", {Op("check:global:training_mode=tutorials", 1500), C}, 20000});  // TUTORIAL
        steps_.push_back({"practice_tutorial_select_fs", {C}, 20000});  // the first lesson
        steps_.push_back({"practice_play_tutorial_fs",
                          {Op("wait", 3000), Op(Action::Start), Op(D, 800), Op(D, 300), Op(C, 300), Op(D, 1500), Op(C, 300)},
                          20000});
        steps_.push_back({"practice_tutorial_select_fs", {}, 20000});
    } else if (name == "practice") {
        // Training -> PRACTICE -> the first song -> difficulty -> VERSE 1 as
        // the start and the end section -> Slowest -> the section played ->
        // its results; then CHANGE SPEED to Slower, Slow and Full Speed, the
        // section played at each. Each result checks the first gem against
        // the clocks at that speed (check:sync, GD06-100) (GD06-043) [C data
        // practice_*_fs, scripts practice_update, menu_choose_practice_speed_set_speed].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"click:menu:main_menu_training_text"}, 10000});
        // No guitar (the keyboard only): PRACTICE focused and the footnote
        // "*CONNECT A GUITAR HERO GUITAR CONTROLLER TO ACCESS TUTORIALS"
        // (create_select_practice_mode_menu; refcaps ui_30).
        steps_.push_back({"practice_select_mode_fs", {Op("check:global:training_mode=practice", 1500), "check:drawntext:*CONNECT A GUITAR", C}, 20000});
        steps_.push_back({"practice_setlist_fs", {C}, 20000});
        steps_.push_back({"practice_select_part_fs", {C}, 20000, true});
        steps_.push_back({"practice_select_difficulty_fs", {C}, 20000});
        // The section menu plays the song from the highlighted section (the
        // preview follows the highlight) and stops on leaving: Back to the
        // difficulty and in again (the highlight comes back on VERSE 1) (GD06-105).
        const Action U = Action::Up;
        steps_.push_back({"practice_select_song_section_fs",
                          {D, D, D, D, Op("check:preview:on", 3000), U, Op("check:preview:on", 3000), B}, 20000});
        steps_.push_back({"practice_select_difficulty_fs", {Op("check:preview:off", 1500), C}, 20000});
        steps_.push_back({"practice_select_song_section_fs", {Op("check:preview:on", 3000), C, Op(C, 800)}, 20000});  // VERSE 1 .. VERSE 1
        // Slowest, Slower, Slow, Full Speed: current_speedfactor 0.5, 2 / 3, 0.8, 1.
        const std::pair<int, const char*> speeds[] = {{3, "check:sync:0.5"}, {2, "check:sync:0.6666667"}, {1, "check:sync:0.8"}, {0, "check:sync:1"}};
        for (size_t k = 0; k < 4; ++k) {
            std::vector<Op> pick(size_t(speeds[k].first), D);
            // The section menu stays under the speed menu, its preview playing [C scripts create_choose_practice_speed_menu].
            if (k == 0) pick.insert(pick.begin(), Op("check:preview:on"));
            pick.push_back(C);
            steps_.push_back({"practice_select_speed_fs", pick, 20000});
            steps_.push_back({"song", k == 0 ? std::vector<Op>{Op("check:preview:off")} : std::vector<Op>{}, 30000});
            steps_.push_back({"song_over", {}, 600000});
            // The section's results: CONTINUE / RESTART / CHANGE SPEED / CHANGE SECTION / QUIT.
            std::vector<Op> next{Op(speeds[k].second, 1000)};
            if (k < 3) next.push_back(D), next.push_back(D), next.push_back(C);
            steps_.push_back({"practice_newspaper_fs", next, 60000});
        }
    } else if (name == "options") {
        // Options' screens no other walk opens (GD06-043): AUDIO SETTINGS,
        // CALIBRATE LAG, CONTROLLER SETTINGS, DATA SETTINGS, BONUS VIDEOS,
        // TOP ROCKERS (its mode menu first: options_select_option_fs
        // select_top_rockers -> options_top_rockers_select_mode_fs), each
        // opened and backed out of (the menu comes back
        // with the top item focused) [C data options_select_option_fs].
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"click:menu:main_menu_options_text"}, 10000});
        const std::pair<int, const char*> screens[] = {{0, "options_audio_settings_fs"},   {1, "options_calibrate_lag_fs"},
                                                       {2, "options_controller_settings_fs"}, {4, "options_data_settings_fs"},
                                                       {5, "options_bonus_videos_fs"},        {7, "options_top_rockers_select_mode_fs"}};
        for (const auto& [downs, state] : screens) {
            std::vector<Op> go(size_t(downs), D);
            go.push_back(C);
            steps_.push_back({"options_select_option_fs", go, 20000});
            if (downs == 0) steps_.push_back({state, {C, Op(Action::Up, 300), Op(Action::Up, 300), B, B}, 20000});
            else steps_.push_back({state, {B}, 20000});
        }
        steps_.push_back({"options_select_option_fs", {}, 20000});
    } else if (name == "touch") {
        // Enhanced > Enable Touch Controls on; a finger taps OPTIONS on the
        // main menu (SDL finger events, as a touch screen sends them) ->
        // Options -> back -> main.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"set:enhanced:touch=on", "tap:menu:main_menu_options_text"}, 10000});
        steps_.push_back({"options_select_option_fs", {B}, 20000});
        steps_.push_back({"main_menu_fs", {}, 20000});
    } else if (name == "gamepads") {
        // The universal Gamepad menu (universal_mechanisms.md 1.2.1): the
        // keyboard's yellow fret (3) on the main menu opens it; Player 1's
        // Customize inputs (the 4th field); Whammy (13 rows down the mapping)
        // key 1 rebound to E; Save (4 rows down: Gyro, Require Strum, Reset,
        // Save) writes controllers.json; back -> main; then the help bar's
        // GAMEPADS clicked opens it again.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"key:3"}, 10000});
        std::vector<Op> ops{D, D, D, C};
        for (int k = 0; k < 13; ++k) ops.push_back(D);
        ops.push_back(C), ops.push_back(Op("key:E"));
        for (int k = 0; k < 4; ++k) ops.push_back(D);
        ops.push_back(C), ops.push_back(Op("check:whammy_is_e")), ops.push_back(B);
        steps_.push_back({"port_gamepads", ops, 10000});
        steps_.push_back({"main_menu_fs", {"click:item"}, 10000});
        steps_.push_back({"port_gamepads", {}, 10000});
    } else if (name == "keyboard") {
        // #70 (GD06-115): a quick play song on the keyboard alone, with
        // Require Strum off and a virtual Xbox pad plugged in (its sticks:
        // an analog whammy at rest). The frets alone hit the notes and the
        // Whammy key bends a held sustain (App::walkKeyBot plays it).
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"xpad_attach", "keyboard_p1", "keyboard_nostrum", D, C}, 10000});  // QUICKPLAY: create_main_menu's order CAREER, QUICKPLAY, MULTIPLAYER, TRAINING, ONLINE, OPTIONS
        steps_.push_back({"quickplay_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"quickplay_setlist_fs", {C}, 20000});
        steps_.push_back({"song", {}, 30000});
        steps_.push_back({"song_over", {"check:keyplay"}, 600000});
    } else if (name == "stickyaxis") {
        // An adapter whose D-pad is an axis resting off centre (a virtual
        // pad, 0079:0006:dpadaxis=-32768) plugged in at the main menu: no
        // left / right press in 2 s; moved, one right press.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"adapter_attach", Walk::Op("check:no_sideways", 2000), "adapter_move", "check:one_right"}, 10000});
    } else if (name == "coop" || name == "coop_quickplay_mp") {
        // GD06-006 (M5): Aerosmith dropped CO-OP CAREER; co-op is now a
        // quickplay mode reached through MULTIPLAYER -> CO-OP. Offline
        // (is_network_game = 0) the mode menu shows FACE-OFF, PRO FACE-OFF,
        // BATTLE and CO-OP (menu_mp_select_mode.qb: the fourth item sets
        // mode = p2_quickplay; the online-only p2_coop item is hidden). CO-OP ->
        // mp_select_mode_menu_select_mode (game_mode = p2_quickplay ->
        // select_coop) -> setup_coop_quickplay -> the shared character-select
        // split flow, then coop_quickplay_menu_flow.qb (difficulty -> venue ->
        // set list -> choose part -> the song). This proves it is selectable and
        // routes into the co-op quickplay flow [C scripts].
        twoPlayers_ = true;
        const Op P2D = Op::p2(D), P2C = Op::p2(C);
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {D, D, C}, 10000});  // MULTIPLAYER
        // The controller screen (menu_select_controller): P1's icon moves to
        // the P1 side by itself; P2 presses Down to join the P2 side; both press
        // green (p1_ready / p2_ready) -> continue -> mp_select_mode_fs.
        steps_.push_back({"mp_select_controller_fs",
                          {Op("shot:mp_controller", 1500), Op::p2(D, 500), Op::p2(C, 800), Op(C, 800)}, 20000});
        // FACE-OFF (0), PRO FACE-OFF (1), BATTLE (2), CO-OP (3, the offline item).
        steps_.push_back({"mp_select_mode_fs", {Op("shot:coop_mode_menu", 1200), D, D, D, C}, 20000});
        steps_.push_back({"mp_faceoff_character_select_fs",
                          {"check:global:game_mode=p2_quickplay", Op("shot:coop_quickplay"), C, P2C}, 20000});
        steps_.push_back({"mp_faceoff_character_hub_fs", {C, P2C}, 20000, true});
        // The co-op quickplay flow (coop_quickplay_menu_flow.qb): difficulty ->
        // venue -> set list -> choose part -> song. Reaching its difficulty
        // screen proves co-op quickplay is selectable and routed in.
        steps_.push_back({"coop_quickplay_select_difficulty_fs", {Op("shot:coop_quickplay_diff")}, 20000});
        if (name == "coop") {
            // Gate 8: on to the song and back (modes.md 5: co-op difficulty ->
            // venue -> setlist -> choose part -> song; results -> top rockers
            // -> autosave -> setlist).
            steps_.back().keys.push_back(C), steps_.back().keys.push_back(P2C);
            steps_.push_back({"coop_quickplay_venue_fs", {C}, 20000});
            steps_.push_back({"coop_quickplay_setlist_fs", {C}, 20000});
            steps_.push_back({"coop_quickplay_choose_part", {C, P2C}, 20000, true});
            steps_.push_back({"song", {"check:global:game_mode=p2_quickplay"}, 30000});
            steps_.push_back({"song_over", {}, 600000});
            steps_.push_back({"coop_quickplay_win_song_fs", {C}, 30000});
            steps_.push_back({"coop_quickplay_toprockers_fs", {"key:Return"}, 30000, true});
            steps_.push_back({"coop_quickplay_setlist_fs", {}, 30000});
        }
    } else if (name == "faceoff" || name == "proface" || name == "battle") {
        // MULTIPLAYER -> controllers (as co-op) -> the mode [C script
        // create_mp_select_mode_menu: FACE-OFF, PRO FACE-OFF, BATTLE; CO-OP
        // only online] -> each player's character and hub -> venue ->
        // setlist -> difficulty (pro face-off: one shared) -> the song ->
        // the results. MULTIPLAYER is main-menu item 2 (Aerosmith drops CO-OP
        // CAREER, so {D, D, C}, not GH3's {D, D, D, C}).
        twoPlayers_ = true;
        const Op P2D = Op::p2(D), P2C = Op::p2(C);
        const int modeIdx = name == "faceoff" ? 0 : name == "proface" ? 1 : 2;
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {D, D, C}, 10000});  // MULTIPLAYER
        // The controller screen (menu_select_controller): P1's icon moves to
        // the P1 side by itself; P2 presses Down to join the P2 side; both press
        // green (p1_ready / p2_ready) -> continue -> mp_select_mode_fs.
        steps_.push_back({"mp_select_controller_fs",
                          {Op("shot:mp_controller", 1500), Op::p2(D, 500), Op::p2(C, 800), Op(C, 800)}, 20000});
        std::vector<Op> mode;
        for (int i = 0; i < modeIdx; ++i) mode.push_back(D);
        mode.push_back(C);
        steps_.push_back({"mp_select_mode_fs", mode, 20000});
        // Each player scrolls the characters before picking (player 1 down
        // three and up one: Izzy; player 2 down one: Casey): the results art
        // shows a player's character (check:mag_photo), and GD06_FRAMELOG
        // times the scrolls.
        steps_.push_back({"mp_faceoff_character_select_fs", {Op(D, 300), Op(D, 300), Op(D, 300), Op(Action::Up, 300), Op::p2(D, 300), Op(C, 300), P2C}, 20000});
        steps_.push_back({"mp_faceoff_character_hub_fs", {C, P2C}, 20000});
        steps_.push_back({"mp_faceoff_select_venue_fs", {C}, 20000});
        steps_.push_back({"mp_faceoff_setlist_fs", {C}, 20000});
        if (name == "battle") {
            // BATTLE: the two-player battle help (the battle-gems / power-ups
            // rules); its BATTLE button arms after wait_and_show_ready (9.8 s
            // the first time). Then the song: two bots that never miss reach
            // the walk's song end (60 s) with no KO, so sudden death restarts
            // it (notes Round 16; player 2's bot keeps its Death Drains, App),
            // player 1's Death Drains end it, then the results (gate 8).
            steps_.push_back({"mp_faceoff_battle_help_fs", {Op("shot:battle_help", 2000), Op(C, 8500)}, 20000});
            steps_.push_back({"mp_faceoff_select_difficulty_fs", {C, P2C}, 20000, true});
            steps_.push_back({"song", {"check:global:game_mode=p2_battle"}, 30000});
            steps_.push_back({"song_over", {}, 900000});
            steps_.push_back({"song", {Op("check:global:battle_sudden_death=1", 1500)}, 60000});
            steps_.push_back({"song_over", {}, 900000});
            steps_.push_back({"mp_faceoff_newspaper_fs", {"check:global:battle_sudden_death=0"}, 120000});
        } else {
            steps_.push_back({"mp_faceoff_select_difficulty_fs", {C, P2C}, 20000});  // pro face-off shares one list; both ready starts the song
            steps_.push_back({"song", {}, 30000});
            steps_.push_back({"song_over", {}, 900000});
            steps_.push_back({"mp_faceoff_newspaper_fs", {"check:mag_photo"}, 120000});
        }
    } else if (name == "career_gate" || name == "career_gate_reopen") {
        // Gate 8's career (modes.md 3): a new band on Easy plays tier 1's two
        // intro songs (dreampolice, alltheyoungdudes) whole with autoplay
        // (GD06_END_AT=-1: no forced end), each 3 stars or more (autoplay: 5,
        // checked exactly, as the cash: 300 a song); each pays its
        // cash (Progression_AwardCash, Cash_System_rules easy: 0->3 75, 0->4
        // 175, 0->5 300) on the cash screen; the second completes the intro:
        // Progression_TierAerosmithUnlock unlocks the tier's songs and the
        // confirmation offers the Aerosmith song (BRING ON AEROSMITH / LEAVE).
        // LEAVE -> results -> autosave -> setlist (no cash screen), and the game ends.
        // career_gate_reopen (the same save folder, GD06_WALK_KEEP_SAVE=1):
        // the band is listed, and on Easy the stars, the unlocks and the cash
        // are still there [modes.md 3 "What progress is there means"].
        SDL_setenv_unsafe("GD06_END_AT", "-1", 0);
        // Without the port's The Glitches band (ui/glitches.h, slot 5 named
        // in every save), so a new save has no named band, as on the disc.
        SDL_setenv_unsafe("GD06_NO_GLITCHES", "1", 0);
        const bool reopen = name == "career_gate_reopen";
        if (reopen) SDL_setenv_unsafe("GD06_WALK_KEEP_SAVE", "1", 0);
        const std::vector<Op> kept = {"check:tag:career_song1_tier1.stars=5", "check:tag:career_song2_tier1.stars=5",
                                      "check:tag:careertier1.aerosmith_unlocked=1", "check:tag:career_song3_tier1.unlocked=1",
                                      "check:tag:career_song4_tier1.unlocked=1", "check:tag:career_song5_tier1.unlocked=0",
                                      "check:tag:band1_info_p1_career.cash=600"};
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {C}, 10000});  // CAREER
        if (reopen) {
            steps_.push_back({"career_choose_band_fs", {Op("log:drawn", 1500), C}, 20000});  // the band named last time
            steps_.push_back({"career_select_difficulty_fs", {C}, 20000});                   // EASY
            std::vector<Op> hub = {"check:global:current_difficulty=easy"};
            hub.insert(hub.end(), kept.begin(), kept.end());
            hub.push_back(C);
            steps_.push_back({"career_character_hub_fs", hub, 20000});  // not the first play: no character select
            steps_.push_back({"career_select_venue_fs", {C}, 20000});
            steps_.push_back({"career_setlist_fs", {Op("log:drawn", 2000)}, 30000});
        } else {
            // A fresh save has no band: the default name '' (String) equals the
            // empty WString, so Career opens the name entry straight away, with
            // no band choice first (modes.md 3 Start; notes round 27, Q1).
            steps_.push_back({"career_enter_band_name_fs", {C, C, C, "key:Return"}, 20000});
            steps_.push_back({"career_select_difficulty_fs", {C}, 20000});                    // EASY
            steps_.push_back({"career_select_character_fs", {C}, 20000});                     // the band's first play
            steps_.push_back({"career_character_hub_fs",
                              {"check:global:current_difficulty=easy", "check:tag:career_song1_tier1.unlocked=1", "check:tag:career_song2_tier1.unlocked=1",
                               "check:tag:career_song3_tier1.unlocked=0", "check:tag:band1_info_p1_career.cash=0", C},
                              20000});
            steps_.push_back({"career_select_venue_fs", {C}, 20000});
            steps_.push_back({"career_setlist_fs", {Op("setlist:dreampolice"), C}, 30000});
            steps_.push_back({"song", {}, 30000});
            steps_.push_back({"song_over", {}, 900000});
            steps_.push_back({"career_newspaper_fs", {"check:tag:career_song1_tier1.stars=5", C}, 60000});
            steps_.push_back({"career_cash_reward_fs", {"check:tag:band1_info_p1_career.cash=300", "log:drawn", C}, 30000});
            steps_.push_back({"career_unlock_1_fs", {C}, 30000, true});
            steps_.push_back({"career_setlist_fs", {"check:tag:career_song3_tier1.unlocked=0", Op("setlist:alltheyoungdudes"), C}, 60000});
            steps_.push_back({"song", {}, 30000});
            steps_.push_back({"song_over", {}, 900000});
            // The Aerosmith step: its menu takes input once the crowd shout has run (g_encore_ready).
            std::vector<Op> conf = {Op("check:global:g_encore_ready=1", 8000), "check:drawntext:BRING ON AEROSMITH", "check:drawntext:LEAVE"};
            conf.insert(conf.end(), kept.begin(), kept.end() - 1);
            conf.push_back(D), conf.push_back(C);  // LEAVE: quit -> kill_gem_scroller -> the results
            steps_.push_back({"career_aerosmith_confirmation_fs", conf, 60000});
            steps_.push_back({"career_newspaper_fs", {C}, 60000});
            // After LEAVE no cash screen: the confirmation screen already showed
            // and used up the new cash, so career_find_newspaper_successor goes
            // to autosave / the setlist (the 300 is paid: the tag reads 600;
            // notes round 27, modes.md 3 "After a song"). A cash screen here
            // would stall the walk before the setlist.
            steps_.push_back({"career_unlock_1_fs", {C}, 30000, true});
            std::vector<Op> end = {Op("wait", 2000)};
            end.insert(end.end(), kept.begin(), kept.end());
            steps_.push_back({"career_setlist_fs", end, 60000});
        }
    } else if (name == "online") {
        // Gate 8's online (modes.md 7): the main menu's Xbox LIVE item is
        // drawn but the port greys it and nothing focuses it (GD06-101: no
        // Xbox LIVE; GH3's demo_mode_disable look). The sign-in splash
        // itself (online_signin_fs, started as --uitest does) shows its
        // popup (not signed in: SIGN IN / CANCEL), and CANCEL goes back to
        // the main menu; the online menu is never reached.
        steps_ = boot;
        steps_.push_back({"main_menu_fs",
                          {Op("log:drawn", 1500), Action::Up, "check:selected:main_menu_options_text", D, "check:selected:main_menu_career_text",
                           "hover:menu:main_menu_leaderboards_text", "check:selected:main_menu_career_text",
                           // the main menu's own destroy first, as leaving it would
                           "script:shut_down_flow_manager", Op("flow:online_signin_fs", 500)},
                          10000});
        steps_.push_back({"online_signin_fs", {Op("log:drawn", 3000), "log:focus", D, C}, 20000});
        steps_.push_back({"main_menu_fs", {Op("check:selected:main_menu_career_text", 1500)}, 20000});
    } else if (name == "battle_sd") {
        // Battle's sudden death (notes Round 16): two bots that never miss
        // play a p2_battle to the walk's song end (60 s) with no fail, so
        // GuitarEvent_SongWon (no battle_win) saves each player's cards and
        // health, sets battle_sudden_death and shows "Sudden Death!" and its
        // helper text over the song; then select_retry and restart_song
        // sudden_death = 1: the fast intro (song clock from -3.0 s), each
        // meter from its saved health, the saved hands.
        // Each bot misses every 7th of its notes (as hud_coop), so the two
        // meters end apart and below full: the saved health is checked on
        // real values.
        SDL_setenv_unsafe("GD06_AUTOPLAY_MISS", "3", 0);
        SDL_setenv_unsafe("GD06_AUTOPLAY_MISS_P2", "5", 0);  // player 2's bot misses at another rate: a p1/p2 swap shows
        twoPlayers_ = true;
        const Op P2C = Op::p2(C);
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {D, D, C}, 10000});  // MULTIPLAYER
        steps_.push_back({"mp_select_controller_fs", {Op::p2(D, 1500), Op::p2(C, 800), Op(C, 800)}, 20000});
        steps_.push_back({"mp_select_mode_fs", {D, D, C}, 20000});  // BATTLE
        steps_.push_back({"mp_faceoff_character_select_fs", {C, P2C}, 20000});
        steps_.push_back({"mp_faceoff_character_hub_fs", {C, P2C}, 20000, true});
        steps_.push_back({"mp_faceoff_select_venue_fs", {C}, 20000});
        steps_.push_back({"mp_faceoff_setlist_fs", {C}, 20000});
        steps_.push_back({"mp_faceoff_battle_help_fs", {Op(C, 10500)}, 20000});
        steps_.push_back({"mp_faceoff_select_difficulty_fs", {C, P2C}, 20000, true});
        steps_.push_back({"song", {Op("check:global:battle_sudden_death=0", 5000), Op("watch:sudden_death", 40000)}, 60000});
        steps_.push_back({"song_over", {Op("check:global:battle_sudden_death=1", 1000), Op("check:sudden_death_shown", 4500)}, 120000});
        steps_.push_back({"song", {Op("check:sudden_death_start", 1500)}, 30000});
    } else if (name == "hud_1p" || name == "hud_coop" || name == "hud_faceoff" || name == "hud_battle") {
        // Gate 6: the HUD complete for one and two players. Into a song of the
        // mode, 16 s in (past the intro camera and the highway's rise), every
        // HUD element the disc's scripts make for it is checked present and
        // drawn (check:hud). setup_hud picks the element set by game_mode
        // [C scripts setup_hud, create_2d_hud_elements]:
        // career_hud_2d_elements (one player), coop_career_hud_2d_elements
        // (p2_coop / p2_quickplay), faceoff_hud_2d_elements (p2_faceoff,
        // p2_pro_faceoff), battle_hud_2d_elements (p2_battle, boss_battle).
        // No four-player HUD: this disc has player1_status and player2_status
        // only (no player3/4_status anywhere in its scripts or data), its
        // game modes are p1_*, p2_*, training, practice and tutorial, and
        // setup_hud lays out at most two players (num_players = 2: x 0.4 +
        // (player - 1) x 640) [C data, scripts].
        const Op P2C = Op::p2(C);
        steps_ = boot;
        if (name == "hud_1p") {
            steps_.push_back({"main_menu_fs", {D, C}, 10000});  // QUICKPLAY
            steps_.push_back({"quickplay_select_difficulty_fs", {C}, 20000});
            steps_.push_back({"quickplay_setlist_fs", {C}, 20000});
        } else {
            twoPlayers_ = true;
            steps_.push_back({"main_menu_fs", {D, D, C}, 10000});  // MULTIPLAYER
            steps_.push_back({"mp_select_controller_fs", {Op::p2(D, 1500), Op::p2(C, 800), Op(C, 800)}, 20000});
            const int modeIdx = name == "hud_faceoff" ? 0 : name == "hud_battle" ? 2 : 3;  // FACE-OFF, PRO FACE-OFF, BATTLE, CO-OP
            std::vector<Op> mode;
            for (int i = 0; i < modeIdx; ++i) mode.push_back(D);
            mode.push_back(C);
            steps_.push_back({"mp_select_mode_fs", mode, 20000});
            steps_.push_back({"mp_faceoff_character_select_fs", {C, P2C}, 20000});
            steps_.push_back({"mp_faceoff_character_hub_fs", {C, P2C}, 20000, true});
            if (name == "hud_coop") {
                // The co-op lights (a run of both players' streaks) need odd
                // run sums and sums past 10: the bots hit on the same frames
                // (sums 0, 2, 4, 5, 7, 9 only), so each bot misses every 7th of
                // its own notes (the two parts' notes differ, so the misses
                // fall apart) and the song plays 45 s, the check at 40 s.
                SDL_setenv_unsafe("GD06_AUTOPLAY_MISS", "7", 1);
                SDL_setenv_unsafe("GD06_END_AT", "45000", 1);
                // coop_quickplay_menu_flow.qb: difficulty -> venue -> set list -> choose part -> the song.
                steps_.push_back({"coop_quickplay_select_difficulty_fs", {C, P2C}, 20000});
                steps_.push_back({"coop_quickplay_venue_fs", {C}, 20000});
                steps_.push_back({"coop_quickplay_setlist_fs", {C}, 20000});
                steps_.push_back({"coop_quickplay_choose_part", {C, P2C}, 20000, true});
            } else {
                steps_.push_back({"mp_faceoff_select_venue_fs", {C}, 20000});
                steps_.push_back({"mp_faceoff_setlist_fs", {C}, 20000});
                // BATTLE: its help arms BATTLE after wait_and_show_ready (9.8 s the first time; see boss).
                if (name == "hud_battle") steps_.push_back({"mp_faceoff_battle_help_fs", {Op(C, 10500)}, 20000});
                steps_.push_back({"mp_faceoff_select_difficulty_fs", {C, P2C}, 20000, name == "hud_battle"});
            }
        }
        steps_.push_back({"song", {Op("check:hud", name == "hud_coop" ? 40000 : 16000)}, 60000});
    } else if (name == "screens") {
        // docs/spec/screens.md comparison (development aid): each screen's
        // drawn elements (log:drawn) once it has settled.
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {Op("log:drawn", 3000), D, C}, 10000});  // QUICKPLAY
        steps_.push_back({"quickplay_select_difficulty_fs", {Op("log:drawn", 3000), C}, 20000});
        steps_.push_back({"quickplay_setlist_fs", {Op("log:drawn", 3000), B}, 20000});
        steps_.push_back({"quickplay_select_difficulty_fs", {B}, 20000});
        steps_.push_back({"main_menu_fs", {Op("click:menu:main_menu_options_text", 1500)}, 20000});
        steps_.push_back({"options_select_option_fs", {Op("log:drawn", 3000), D, D, D, C}, 20000});  // MANAGE BAND
        steps_.push_back({"options_choose_band_fs", {C}, 20000});  // the band slot
        steps_.push_back({"options_enter_band_name_fs", {C, C, C, Action::Start}, 20000, true});
        steps_.push_back({"options_choose_band_fs", {C}, 20000, true});  // the band just named
        steps_.push_back({"options_manage_band_fs", {Op("log:drawn", 3000), "log:focus"}, 20000});
    } else if (name == "capshots") {
        // The reference captures' front-end screens (refcaps/gd06/ui/MANIFEST.tsv):
        // each flow state started on its own (as --uitest), 3 s on its drawn
        // elements logged and a frame saved under the capture's name, for the
        // numeric comparison with the original (development aid).
        steps_ = boot;
        capStates_ = {{"main_menu_fs", "ui_02_main_menu"},
                      {"quickplay_select_difficulty_fs", "ui_04_select_difficulty"},
                      {"quickplay_setlist_fs", "ui_05_setlist"},
                      {"options_select_option_fs", "ui_17_options"},
                      {"options_audio_settings_fs", "ui_18_options_audio"},
                      {"options_calibrate_lag_fs", "ui_19_calibrate_lag"},
                      {"options_controller_settings_fs", "ui_22_controller_settings"},
                      {"options_choose_band_fs", "ui_23_choose_band"},
                      {"options_data_settings_fs", "ui_24_data_settings"},
                      {"options_bonus_videos_fs", "ui_25_bonus_videos"},
                      {"options_choose_band_for_store_fs", "ui_26_choose_band_for_store"},
                      {"options_cheats_fs", "ui_28_cheats"},
                      {"options_enter_new_cheat_fs", "ui_29_enter_cheat"},
                      {"practice_select_mode_fs", "ui_30_training_select_mode"},
                      {"practice_setlist_fs", "ui_31_practice_setlist"},
                      {"practice_select_part_fs", "ui_32_practice_part"},
                      {"practice_select_difficulty_fs", "ui_33_practice_difficulty"},
                      {"mp_select_controller_fs", "ui_36_mp_select_controller"},
                      {"online_signin_warning_fs", "ui_38_online_signin_warning"},
                      {"career_enter_band_name_fs", "ui_39_enter_band_name"},
                      {"career_no_band_fs", "ui_40_no_band_name"},
                      {"career_select_difficulty_fs", "ui_41_career_difficulty"},
                      {"career_select_character_fs", "ui_42_career_select_character"},
                      {"career_character_hub_fs", "ui_43_career_hub"},
                      {"career_select_outfit_fs", "ui_44_career_select_outfit"},
                      {"career_select_guitar_fs", "ui_45_career_select_guitar"},
                      {"store_fs", "ui_46_store"},
                      {"store_songs_fs", "ui_47_store_songs"},
                      // last: its screen outlives shut_down_flow_manager here
                      {"options_top_rockers_select_mode_fs", "ui_27_top_rockers_select_mode"}};
    } else if (name == "capnav_song") {
        // The reference captures reached through a song (cap:, as capshots):
        // the set list's Vault tab, the pause menu, its options and audio,
        // then the results newspaper and the detailed stats (development aid).
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {D, C}, 10000});  // QUICKPLAY
        steps_.push_back({"quickplay_select_difficulty_fs", {D, C}, 20000});  // MEDIUM
        steps_.push_back({"quickplay_setlist_fs", {Op("wait", 1500), Action::Fret3, Op("cap:ui_07_setlist_vault", 2000), Action::Fret2, Op(C, 2000)}, 20000});
        // The intro's song title about 6 s in, the HUD's first notes at 11 s.
        steps_.push_back({"song", {Op("cap:ui_08_song_intro_title", 6000), Op("cap:ui_09_hud_1p", 5000), Op("key:Escape", 1000)}, 30000});
        steps_.push_back({"quickplay_pause_fs", {Op("cap:ui_10_pause", 1500), "select:OPTIONS", C}, 20000});
        steps_.push_back({"quickplay_pause_options_fs", {Op("cap:ui_11_pause_options", 1500), "log:focus", C}, 20000});
        steps_.push_back({"quickplay_audio_settings_fs", {Op("cap:ui_12_audio_settings", 1500), B}, 20000, true});
        steps_.push_back({"quickplay_pause_options_fs", {B}, 20000, true});
        steps_.push_back({"quickplay_pause_fs", {"select:RESUME", C}, 20000});
        steps_.push_back({"song_over", {}, 600000});
        steps_.push_back({"quickplay_win_song_fs", {Op("cap:ui_50_results_newspaper", 3000), D, D, C}, 30000});
        steps_.push_back({"quickplay_detailed_stats_fs", {Op("cap:ui_51_detailed_stats", 2000)}, 20000});
    } else if (name == "capnav") {
        // The reference captures reached through the menus (cap:, as
        // capshots): options -> CHEATS (enter cheat, NO FAIL's warning),
        // TOP ROCKERS and back (nothing of it left), the
        // controller screen and its READY, training's sections and speed
        // (development aid).
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"click:menu:main_menu_options_text"}, 10000});
        steps_.push_back({"options_select_option_fs", {D, D, D, D, D, D, D, C}, 20000});  // TOP ROCKERS
        steps_.push_back({"options_top_rockers_select_mode_fs", {Op("cap:ui_27_top_rockers_select_mode", 2000), B}, 20000});
        steps_.push_back({"options_select_option_fs", {Op("cap:options_after_top_rockers", 2000), "set:tag:user_options.unlock_Cheat_NoFail=1", D, D, D, D, D, D, D, D, C}, 20000});  // CHEATS
        steps_.push_back({"options_cheats_fs", {Op("cap:ui_28_cheats", 1500), "log:focus", C,
                                                Op("cap:ui_48_cheats_warning", 1500), "log:tree:cheats_warning_container", "check:global:cheat_nofail=1", "select:enter cheat", C}, 20000});
        steps_.push_back({"options_enter_new_cheat_fs", {Op("cap:ui_29_enter_cheat", 2000), Op("key:Return")}, 20000});
        steps_.push_back({"options_cheats_fs", {B}, 20000});
        steps_.push_back({"options_select_option_fs", {B}, 20000});
        steps_.push_back({"main_menu_fs", {"click:menu:main_menu_multiplayer_text"}, 20000});
        steps_.push_back({"mp_select_controller_fs", {Op("cap:ui_36_mp_select_controller", 1500), Op(C, 500), Op("cap:ui_37_mp_select_controller_ready", 1500), B, Op(B, 800)}, 20000});
        steps_.push_back({"main_menu_fs", {"click:menu:main_menu_training_text"}, 20000});
        steps_.push_back({"practice_select_mode_fs", {Op("cap:ui_30_training_select_mode", 1500), C}, 20000});  // PRACTICE (no guitar: focused)
        steps_.push_back({"practice_setlist_fs", {C}, 20000});
        steps_.push_back({"practice_select_part_fs", {C}, 20000, true});
        steps_.push_back({"practice_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"practice_select_song_section_fs", {Op("cap:ui_34_practice_section", 2000), D, C, Op(C, 800)}, 20000});
        steps_.push_back({"practice_select_speed_fs", {Op("cap:ui_35_practice_speed", 1500), B}, 20000});
    } else if (name == "morphs") {
        // The reference videos' morphs, traced every frame (trace:): the main
        // menu's Up from QUICKPLAY to CAREER (ui_03: main_menu_highlight /
        // unhighlight, wiggle_hilite) and the set list's Down from song 1 to
        // song 2 (ui_06: setlist_scroll, set_song_icon's clipart fade)
        // (development aid).
        const Action U = Action::Up;
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {Op(D, 1500), Op("trace:main_menu_career_HL,main_menu_quickplay_HL,main_menu_career_text,main_menu_quickplay_text:1000", 2000), Op(U, 0),
                                           Op(D, 1500), C}, 10000});  // QUICKPLAY
        steps_.push_back({"quickplay_select_difficulty_fs", {C}, 20000});
        steps_.push_back({"quickplay_setlist_fs", {Op("trace:sl_clipart,scrolling_setlist,sl_highlight:1200", 3000), Op(D, 0), Op("cap:setlist_after_down", 1500)}, 20000});
    } else if (name == "capnav_boot") {
        // The boot's press any button, then the memory card sequence's
        // popup (load successful when a save exists: run it twice on one
        // data folder) (cap:, development aid).
        steps_ = boot;
        steps_[0].keys.insert(steps_[0].keys.begin(), Op("cap:ui_00_press_any_button", 2000));
        steps_.insert(steps_.begin() + 1, {"bootup_do_memcard_sequence_fs", {Op("cap:ui_01_load_successful", 1200)}, 30000, true});
        steps_.push_back({"main_menu_fs", {Op("cap:ui_02_main_menu", 3000)}, 20000});
    } else if (name == "capnav_band") {
        // Career's "You must enter a Band Name to proceed!": Start on the
        // band name before a letter is entered, an alert popup over
        // career_enter_band_name_fs (cap:, development aid).
        steps_ = boot;
        steps_.push_back({"main_menu_fs", {"click:menu:main_menu_career_text"}, 20000});
        steps_.push_back({"career_choose_band_fs", {C}, 20000, true});
        steps_.push_back({"career_enter_band_name_fs", {Op("key:Return", 1500), Op("cap:ui_40_no_band_name", 1500)}, 20000});
    } else if (name == "escquit") {
        // Back three times in a row on the main menu quits (to the launcher);
        // another button between them starts the count again (owner 1.9).
        steps_ = boot;
        expectQuit_ = true;
        steps_.push_back({"main_menu_fs", {B, "wait", B, "wait", D, "wait", B, "wait", B, "wait", B}, 10000});
    } else if (name == "boot_movies" || name == "boot_movies_skip") {
        // The boot with its movies (boot.md 3 row 1, 3.1; ~114 s played to
        // their ends): bootup_sequence_fs, then press any button. The movies
        // are logged ("movie <name>: start / first picture / ended") with the
        // frames without a movie between them. boot_movies_skip: Back does
        // not skip; START, A, green each skip one; the fourth plays on.
        steps_ = boot;
        if (name == "boot_movies") {
            steps_.insert(steps_.begin(), {"bootup_sequence_fs", {Op("check:movie=atvi", 1500)}, 30000});
            steps_[1].timeoutMs = 150000;
            steps_[1].keys.insert(steps_[1].keys.begin(), Op("check:movies_started=atvi,ro_logo,ns_logo,intro", 0));
        } else {
            steps_.insert(steps_.begin(), {"bootup_sequence_fs",
                                           {Op("check:movie=atvi", 1500), Op(B, 500), Op("check:movie=atvi", 500), Op(Action::Start, 500),
                                            Op("check:movie=ro_logo", 1000), Op(C, 500), Op("check:movie=ns_logo", 1000), Op(Action::Fret0, 500),
                                            Op("check:movie=intro", 1000), Op(Action::Start, 500)},
                                           30000});
            steps_[1].timeoutMs = 30000;
            steps_[1].keys.insert(steps_[1].keys.begin(), Op("check:movies_started=atvi,ro_logo,ns_logo,intro", 0));
        }
        steps_[2].optional = false;  // a fresh save: screen 6 shows
    } else if (name == "nativetest") {
        // --nativetest: the natives of boot.md 4.7 called once the boot's
        // flow has started, each answer printed (Walk::nativeTest).
        steps_ = {{"bootup_press_any_button_fs", {"nativetest"}, 30000}};
    } else if (name == "boot") {
        steps_ = boot;
        steps_[1].optional = false;  // a fresh save: screen 6 (bootup_using_guitar_controller_fs) shows
        // No black frame from the press-start screen's first picture to the
        // main menu (GD06-089: a render target made mid-frame, the backdrop's,
        // had the frame presented black).
        steps_[0].keys.insert(steps_[0].keys.begin(), Op("probe:black"));
        // Save the main menu once its 3D backdrop (beyondbeautiful at the default
        // venue, M4) has loaded and posed: GD06_WALK_SHOTS/menu.bmp.
        steps_.back().keys = {Op("check:no_black", 1000), Op("shot:menu", 6000)};
    } else if (name == "uitest") {
        steps_ = boot;
        uitest_ = true;
    } else if (name == "fuzz") {
        // Random buttons over every menu from the main menu on (Walk::fuzzStep).
        steps_ = boot;
        fuzz_ = true;
        if (const char* sd = SDL_getenv("GD06_WALK_SEED"); sd && *sd) seed_ = uint32_t(std::strtoul(sd, nullptr, 10));
        rng_.seed(seed_);
    }
}

// Every element drawn in the last frame (screen bounds in the 1280 x 720
// space, its data rgba and alpha, z, font, texture, text), optionally only
// ids starting with a prefix: for comparing a screen with
// docs/spec/screens.md / screens-elements.md and the captures (development aid).
static void logDrawn(FrontEnd& fe, const std::string& prefix) {
    std::vector<const ui::Element*> stack{&fe.ui().root()};
    while (!stack.empty()) {
        const ui::Element* e = stack.back();
        stack.pop_back();
        for (const auto& c : e->children) stack.push_back(c.get());
        if (e->drawnIn != fe.ui().drawCount() || !e->drawnIn) continue;
        const std::string id = qbkey::name(e->id);
        if (!prefix.empty() && id.rfind(prefix, 0) != 0) continue;
        std::printf("  drawn: %s %s rect (%.1f, %.1f)-(%.1f, %.1f) size %.1f x %.1f rgba %d,%d,%d,%d alpha %.2f z %.2f font %s tex %s \"%s\"\n",
                    qbkey::name(e->type).c_str(), id.c_str(), double(e->bx0), double(e->by0), double(e->bx1), double(e->by1),
                    double(e->bx1 - e->bx0), double(e->by1 - e->by0), e->rgba[0], e->rgba[1], e->rgba[2], e->rgba[3], double(e->alpha),
                    double(e->listZ), e->font ? qbkey::name(e->font).c_str() : "-", e->texture ? qbkey::name(e->texture).c_str() : "-",
                    e->text.substr(0, 40).c_str());
    }
}

void Walk::uiStep(FrontEnd& fe, double now) {
    if (states_.empty() && stateIdx_ == 0 && !capStates_.empty()) {
        // capshots: the captured screens' flow states only, in the captures' order.
        for (const auto& [st, shot] : capStates_) states_.push_back(qbkey::key(st.c_str()));
    }
    if (states_.empty() && stateIdx_ == 0) {
        // Every global struct ending in _fs with a Create script [C data].
        for (const auto& name : fe.vm().globals().names()) {
            const std::string n = qbkey::name(name);
            if (n.size() < 4 || n.compare(n.size() - 3, 3, "_fs") != 0) continue;
            const qb::Value* v = fe.vm().globals().find(name);
            if (!v || !v->st || !v->st->find(qbkey::key("Create"))) continue;
            states_.push_back(name);
        }
        std::sort(states_.begin(), states_.end(), [](uint32_t a, uint32_t b) { return qbkey::name(a) < qbkey::name(b); });
    }
    if (stateAt_ >= 0 && now - stateAt_ < (mouseEnum_ || !capStates_.empty() ? 3000 : 500)) return;
    if (stateAt_ >= 0 && mouseEnum_) mouseStateCheck(fe, qbkey::name(states_[stateIdx_ - 1]));
    if (stateAt_ >= 0 && !capStates_.empty() && !capShot_) {
        // capshots: this state's drawn elements, and the next frame saved
        // as <GD06_WALK_SHOTS>/<capture name>.bmp; the next state a frame on.
        const std::string& shot = capStates_[stateIdx_ - 1].second;
        std::printf("capshots: %s (%s)\n", shot.c_str(), capStates_[stateIdx_ - 1].first.c_str());
        logDrawn(fe, std::string());
        if (const char* dir = SDL_getenv("GD06_WALK_SHOTS")) Canvas::shotPath = std::string(dir) + "/" + shot + ".bmp";
        capShot_ = true, capDownAt_ = -1;
        return;
    }
    if (capShot_ && capDownAt_ < 0) {
        // Then the state's own destroy (shut_down_flow_manager), 0.5 s
        // before the next, so screens do not pile up.
        fe.vm().spawn(qbkey::key("shut_down_flow_manager"), qb::Struct{});
        capDownAt_ = now;
        return;
    }
    if (capShot_ && now - capDownAt_ < 500) return;
    capShot_ = false;
    if (stateAt_ >= 0) {
        const size_t made = size_t(fe.ui().stats().created) - created0_;
        if (made == 0) ++empty_, emptyStates_.push_back(qbkey::name(states_[stateIdx_ - 1]));
    }
    if (stateIdx_ >= states_.size()) {
        // Then the screen no flow state builds: the song won's "You Rock!"
        // (create_exploding_text, ui_exploding_text.qb: 9 letters and 100
        // sparks, all PhysicsElements). do_text_slam's morphs take 3.6 s, then
        // the white flash and the explosion; 2 s on, every letter and spark
        // must be moving (applyforce, apply_gravity) [C scripts].
        if (physPhase_ == 0 && (mouseEnum_ || !capStates_.empty())) physPhase_ = 2;
        if (physPhase_ == 0) {
            fe.vm().spawn(qbkey::key("create_exploding_text"), qb::Struct{});
            physPhase_ = 1, physAt_ = now;
            return;
        }
        if (physPhase_ == 1 && now - physAt_ < 5600) return;
        if (physPhase_ == 1) {
            int bodies = 0, moving = 0, falling = 0;
            for (const char* fmt : {"you_rock_physics_%d", "particle_%d"})
                for (int i = 0; i < 100; ++i) {
                    char id[40];
                    std::snprintf(id, sizeof id, fmt, i);
                    const ui::Element* e = fe.ui().find(qbkey::key(id));
                    if (!e) continue;
                    ++bodies;
                    moving += e->phys.on && (e->phys.vx != 0 || e->phys.vy != 0);
                    falling += e->phys.on && e->phys.vy > 0;
                }
            char buf[160];
            std::snprintf(buf, sizeof buf, "%d bodies (want 109), %d moving, %d falling", bodies, moving, falling);
            physResult_ = buf;
            if (bodies != 109 || moving != bodies) failure_ = "the exploding You Rock!: " + physResult_;
            fe.vm().spawn(qbkey::key("destroy_all_exploding_text"), qb::Struct{});
            physPhase_ = 2;
        }
        step_ = steps_.size();  // done
        return;
    }
    const uint32_t st = states_[stateIdx_++];
    created0_ = size_t(fe.ui().stats().created);
    qb::Struct p;
    qs::Vm::set(p, qbkey::key("flow_state"), qs::Vm::makeKey(st));
    fe.vm().spawn(qbkey::key("start_flow_manager"), p);
    stateAt_ = now;
}

void Walk::mouseStateCheck(FrontEnd& fe, const std::string& state) {
    // The screen this state built, 3 s on (its menus' entry morphs done): each focused menu's focusable
    // items drawn on screen - the mouse at its hit box's middle must focus
    // that item (menuAt, as App::menuMouse's hover / click) - and each
    // help-bar pill drawn - the mouse there must find that pill (helperAt,
    // a click does its button). Items not drawn (scrolled away, alpha 0)
    // are counted apart.
    ui::UiSystem& ui = fe.ui();
    ++mouseStates_;
    bool any = false;
    std::vector<ui::Element*> menus;
    // This state's menus only (made since it started): uitest starts the
    // states back to back, and a screen whose create script still waits
    // when the next state starts can outlive its destroy.
    for (ui::Element* m : ui.focusedElements())
        if (ui::UiSystem::isMenuElement(*m) && !m->hidden && m->made > created0_) menus.push_back(m);
    for (ui::Element* m : menus) {
        const uint32_t menuId = m->id;
        for (size_t i = 0; i < m->children.size(); ++i) {
            ui::Element* mm = ui.find(menuId);
            if (!mm || i >= mm->children.size()) break;
            const ui::Element& ch = *mm->children[i];
            if (ch.notFocusable || ch.hidden) continue;
            ++mouseItems_, any = true;
            float x0, y0, x1, y1;
            if (!ui.itemBounds(*mm, i, x0, y0, x1, y1) || x1 < 0 || y1 < 0 || x0 > 1280 || y0 > 720) {
                ++mouseItemsOff_;
                continue;
            }
            const float x = (x0 + x1) * 0.5f, y = (y0 + y1) * 0.5f;
            bool isList = false;
            const bool hit = ui.menuAt(x, y, true, &isList);
            mm = ui.find(menuId);
            if (hit && mm && mm->selected == int(i)) ++mouseItemsOk_;
            else
                mouseFails_.push_back(state + ": item " + std::to_string(i) + " (" + qbkey::name(ch.id) + ") at " + std::to_string(int(x)) + "," +
                                      std::to_string(int(y)) + (hit ? " focuses item " + std::to_string(mm ? mm->selected : -1) : " is not hit"));
        }
    }
    for (const ui::UiSystem::HelpPillHit& p : ui.helperPills()) {
        ++mousePills_, any = true;
        std::string button;
        const std::string got = ui.helperAt((p.x0 + p.x1) * 0.5f, (p.y0 + p.y1) * 0.5f, &button);
        if (got == p.text && button == p.button) ++mousePillsOk_;
        else mouseFails_.push_back(state + ": pill " + p.text + " (" + p.button + ") finds \"" + got + "\" (" + button + ")");
    }
    mouseStatesWith_ += any;
}

namespace {
constexpr double kFuzzMs = 60000;       // the random part
constexpr double kFuzzStuckMs = 30000;  // one flow state, no song, while pressing: a softlock
constexpr double kFuzzHomeMs = 90000;   // menu time to get home afterwards
}  // namespace

std::vector<Walk::Press> Walk::fuzzStep(FrontEnd& fe, bool songPlaying, double now, const std::string& port) {
    std::vector<Press> out;
    const std::string st = port.empty() ? flowState(fe) : port;
    if (fuzzStart_ < 0) fuzzStart_ = fuzzStateAt_ = fuzzLast_ = now, fuzzState_ = st, fuzzNext_ = now + 500;
    const double dt = now - fuzzLast_;
    fuzzLast_ = now;
    if (songPlaying && !fuzzWasSong_) ++fuzzSongs_;
    fuzzWasSong_ = songPlaying;
    // The song itself (its play_song flow state), not a menu over it paused
    // (the pause menu and its options, a calibration): those are menus here.
    // A tutorial lesson plays out as a song does: run_training_script's steps
    // run on a clock and wait on their voice lines (the first lesson's first,
    // en_tutorial_4a_01_god, is 43.6 s), so its flow state holds for minutes.
    const bool inLesson = st == "practice_play_tutorial_fs";
    const bool inSong = (songPlaying && st.size() >= 12 && st.compare(st.size() - 12, 12, "play_song_fs") == 0) || inLesson;
    if (st != fuzzState_ || inSong) {
        if (st != fuzzState_) ++fuzzVisited_[st], fuzzSame_ = 0;
        fuzzState_ = st, fuzzStateAt_ = now;
    }
    auto fail = [&](const std::string& why) {
        failed_ = true, failure_ = why;
        SDL_Log("walk: FAILED: %s", why.c_str());
    };
    // A softlock: presses go on, nothing moves (no other flow state, no song).
    if (now - fuzzStateAt_ > kFuzzStuckMs) {
        fail("fuzz (seed " + std::to_string(seed_) + "): softlock on " + st + " (" + std::to_string(int(kFuzzStuckMs / 1000)) +
             " s of presses, no other state)");
        return out;
    }
    if (!fuzzHome_ && now - fuzzStart_ >= kFuzzMs) {
        fuzzHome_ = true, fuzzSame_ = 0;
        SDL_Log("walk: fuzz: %d presses in %.0f s, going home from %s", fuzzPresses_, kFuzzMs / 1000, st.c_str());
    }
    if (fuzzHome_) {
        if (!inSong) fuzzHomeMs_ += dt;  // a song plays out (a walk's song is won after 20 s)
        if (st == "main_menu_fs") {
            std::string seen;
            for (const auto& [n, k] : fuzzVisited_) seen += " " + n;
            std::printf("fuzz: seed %u: %d presses, %d songs, %zu screens:%s\n", seed_, fuzzPresses_, fuzzSongs_, fuzzVisited_.size(), seen.c_str());
            std::printf("fuzz: back on the main menu after %.1f s of menu time (songs not counted)\n", fuzzHomeMs_ / 1000);
            step_ = steps_.size();  // done
            return out;
        }
        if (fuzzHomeMs_ > kFuzzHomeMs) {
            fail("fuzz (seed " + std::to_string(seed_) + "): not back on the main menu " + std::to_string(int(kFuzzHomeMs / 1000)) +
                 " s after the random part (on " + st + ")");
            return out;
        }
        if (now < fuzzNext_) return out;
        fuzzNext_ = now + 450;
        // A menu item reading QUIT (the pause menu, its warning, a section's
        // results) is the way out of a song: focused, then chosen.
        const ui::Element* menu = nullptr;
        for (const ui::Element* e : fe.ui().focusedElements())
            if (!e->children.empty() && e->selected >= 0) menu = e;
        int quit = -1;
        if (menu)
            for (size_t i = 0; i < menu->children.size() && quit < 0; ++i) {
                std::vector<const ui::Element*> stack{menu->children[i].get()};
                while (!stack.empty() && quit < 0) {
                    const ui::Element* e = stack.back();
                    stack.pop_back();
                    if (e->text == "QUIT") quit = int(i);
                    for (const auto& c : e->children) stack.push_back(c.get());
                }
            }
        // A lesson's way out: Start (its pause: CONTINUE, RESTART, QUIT,
        // tutorial_pause_current_item), QUIT, then the warning's QUIT
        // (tutorial_verify_quit_current_item 2) [C scripts guitar_training_funcs.qb].
        if (inLesson) {
            auto item = [&](const char* g) {
                const qb::Value* v = fe.vm().global(qbkey::key(g));
                return v ? int(v->number()) : 0;
            };
            Action a = Action::Start;
            if (fe.ui().find(qbkey::key("tutorial_quit_warning_quit")))
                a = item("tutorial_verify_quit_current_item") == 2 ? Action::Confirm : Action::Down;
            else if (fe.ui().find(qbkey::key("lesson_quit_text")))
                a = item("tutorial_pause_current_item") == 3 ? Action::Confirm : Action::Down;
            fuzzNext_ = now + (a == Action::Confirm ? 1500 : 450);  // the warning comes 0.7 s after QUIT
            out.push_back(Press{a, 0});
            ++fuzzPresses_;
            return out;
        }
        if (!songPlaying) fuzzNoQuit_ = false;
        const bool pauseMenu = songPlaying && st.size() >= 8 && st.compare(st.size() - 8, 8, "pause_fs") == 0;
        Action a;
        if (quit >= 0) a = quit == menu->selected ? Action::Confirm : quit > menu->selected ? Action::Down : Action::Up;
        // A pause menu with no QUIT (the end credits' Train Kept a Rollin':
        // create_pause_menu hides QUIT and RESTART when end_credits = 1):
        // RESUME (its first item), and the song plays out.
        else if (pauseMenu && menu) a = Action::Confirm, fuzzNoQuit_ = true;
        else if (inSong && fuzzNoQuit_) return out;
        else if (inSong) a = Action::Start;  // the pause menu
        else a = fuzzSame_ >= 2 ? Action::Confirm : Action::Back;  // Confirm where Back twice left the screen as it was
        fuzzSame_ = a == Action::Back ? fuzzSame_ + 1 : 0;
        if (inSong && quit < 0) fuzzNext_ = now + 1500;  // the pause menu's build
        out.push_back(Press{a, 0});
        ++fuzzPresses_;
        return out;
    }
    if (now < fuzzNext_) return out;
    fuzzNext_ = now + 120 + double(rng_() % 200);
    // Weighted: moves, choices, backs, Start, the frets (tabs, options).
    static const std::pair<Action, int> kPick[] = {{Action::Up, 14},    {Action::Down, 16},   {Action::Left, 6},  {Action::Right, 6},
                                                   {Action::Confirm, 24}, {Action::Back, 18},  {Action::Start, 4}, {Action::Fret1, 3},
                                                   {Action::Fret2, 3},  {Action::Fret3, 3},   {Action::Fret4, 3}};
    int total = 0;
    for (const auto& k : kPick) total += k.second;
    int r = int(rng_() % uint32_t(total));
    Action a = Action::Confirm;
    for (const auto& k : kPick) {
        if (r < k.second) {
            a = k.first;
            break;
        }
        r -= k.second;
    }
    // Kept to the game's own menus: no Back on the main menu (three quit the
    // game), not the port's screens' keys there and on the options (yellow:
    // GAMEPADS, blue: ENHANCED); an open port screen is closed.
    if (!port.empty()) a = Action::Back;
    else if (st == "main_menu_fs" && (a == Action::Back || a == Action::Fret2)) a = Action::Down;
    else if (st == "options_select_option_fs" && a == Action::Fret3) a = Action::Down;
    out.push_back(Press{a, 0});
    ++fuzzPresses_;
    return out;
}

std::vector<Walk::Press> Walk::update(FrontEnd& fe, bool songPlaying, double now, WalkHost* host, const std::string& port) {
    std::vector<Press> out;
    // trace:: each traced element's drawn state every frame until the end (morph timing).
    if (traceUntil_ >= 0) {
        if (traceAt_ < 0) traceAt_ = now;
        for (uint32_t id : traceIds_)
            if (const ui::Element* e = fe.ui().find(id))
                std::printf("  trace: %.1f ms %s pos (%.2f, %.2f) scale (%.4f, %.4f) alpha %.4f rgba %d,%d,%d,%d rect (%.1f, %.1f)-(%.1f, %.1f)\n", now - traceAt_,
                            qbkey::name(id).c_str(), double(e->x), double(e->y), double(e->sx), double(e->sy), double(e->alpha), e->rgba[0], e->rgba[1],
                            e->rgba[2], e->rgba[3], double(e->bx0), double(e->by0), double(e->bx1), double(e->by1));
        if (now - traceAt_ >= traceUntil_) traceUntil_ = -1;
    }
    // The song clock's first value in each song (GetSongTimeMs at its start: -lead-in).
    if (songPlaying && !prevPlaying_) songFirstClock_ = fe.songClockMs;
    else if (songPlaying) songFirstClock_ = std::min(songFirstClock_, fe.songClockMs);
    prevPlaying_ = songPlaying;
    if (sdWatch_) {
        // GuitarEvent_SongWon_Spawned's sudden death: "Sudden Death!" as
        // create_exploding_text's letters under you_rock_physics, and
        // Sudden_Death_Helper_Text's two lines [C scripts].
        if (const ui::Element* yr = fe.ui().find(qbkey::key("you_rock_physics"))) {
            std::string t;
            std::vector<const ui::Element*> stack{yr};
            while (!stack.empty()) {
                const ui::Element* e = stack.back();
                stack.pop_back();
                // A letter is three TextElements in its physics element (face,
                // gold and black outlines; split_text_into_physics_array_elements):
                // the first drawn one read.
                bool read = false;
                for (const auto& c : e->children)
                    if (!read && !c->text.empty() && c->drawnIn && c->drawnIn == fe.ui().drawCount()) t += c->text, read = true;
                for (auto it = e->children.rbegin(); it != e->children.rend(); ++it)
                    if ((*it)->text.empty()) stack.push_back(it->get());
            }
            if (t.size() > sdText_.size()) sdText_ = t;
        }
        for (int i = 0; i < 2; ++i)
            if (const ui::Element* e = fe.ui().find(qbkey::key(i ? "sudden_death_helper2" : "sudden_death_helper")))
                if (e->drawnIn && e->drawnIn == fe.ui().drawCount() && !e->text.empty()) sdHelper_[i] = true;
        if (!sdSound_) {
            qs::ScriptRun r;
            qs::Frame f;
            f.locals = std::make_shared<qb::Struct>();
            r.frames.push_back(std::move(f));
            qb::Struct p;
            qb::Value ev;
            ev.type = qb::Type::Key, ev.key = qbkey::key("GH_SFX_BattleMode_Sudden_Death");
            qs::Vm::set(p, qbkey::key("event"), ev);
            sdSound_ = fe.vm().condition(r, qbkey::key("IsSoundEventPlaying"), p);
        }
    }
    if ((uitest_ || mouseEnum_ || !capStates_.empty()) && step_ >= steps_.size() - 1 && reachedAt_ >= 0 && key_ >= steps_.back().keys.size()) {
        if (!done()) uiStep(fe, now);
        return out;
    }
    if (fuzz_ && step_ >= steps_.size() - 1 && reachedAt_ >= 0) {
        if (!done() && !failed_) return fuzzStep(fe, songPlaying, now, port);
        return out;
    }
    if (done() || failed_) return out;
    // A song under a loading screen (GD06-040's regression): 5 s into a song
    // the loading screen's tip and picture are gone [C script start_gem_scroller].
    if (!songPlaying && fe.ui().find(qbkey::key("loading_tip_text"))) loadingSeen_ = true;
    if (songPlaying && songSeenAt_ < 0) {
        songSeenAt_ = now;
        if (!loadingSeen_ && !fe.attractMode()) ++songsWithoutLoading_;
        loadingSeen_ = false;
    }
    if (!songPlaying) songSeenAt_ = -1;
    if (songSeenAt_ >= 0 && now - songSeenAt_ > 5000 && !loadingChecked_) {
        loadingChecked_ = true;
        if (fe.ui().loadingScreenUp() || fe.ui().find(qbkey::key("loading_tip_text"))) {
            failed_ = true, failure_ = "the loading screen is still up 5 s into the song";
            std::printf("walk: FAILED: %s\n", failure_.c_str());
            return out;
        }
    }
    const Step& s = steps_[step_];
    if (reachedAt_ < 0) {
        bool reached;
        if (s.state == "song") reached = songPlaying;
        else if (s.state == "song_over") reached = !songPlaying && songsEnded > 0;
        else reached = (port.empty() ? flowState(fe) : port) == s.state;
        // An optional step is skipped when a later step's state comes first
        // (looking past the optional steps that follow it).
        size_t later = step_ + 1;
        if (!reached && s.optional) {
            const std::string cur = flowState(fe);
            while (later < steps_.size() && steps_[later].state != cur && steps_[later].optional) ++later;
        }
        if (!reached && s.optional && later < steps_.size() && flowState(fe) == steps_[later].state) {
            log_.push_back("(" + s.state + " skipped)");
            ++step_;
            stepStart_ = now;
            return out;
        }
        if (reached) {
            reachedAt_ = now;
            lastKey_ = now;
            key_ = 0;
            log_.push_back(s.state);
            SDL_Log("walk: reached %s at %.0f ms", s.state.c_str(), now);
        } else if (now - stepStart_ > s.timeoutMs) {
            failed_ = true;
            failure_ = "waited " + std::to_string(int(s.timeoutMs)) + " ms for " + s.state + " (flow state: " + flowState(fe) + ")";
            SDL_Log("walk: FAILED: %s", failure_.c_str());
            return out;
        }
        return out;
    }
    // Reached: its buttons one by one (a screen gets 1 s to build first).
    if (key_ < s.keys.size()) {
        const Op& op = s.keys[key_];
        if (now - lastKey_ >= (key_ == 0 ? std::max(1000.0, op.delayMs) : op.delayMs)) {
            ++key_;
            lastKey_ = now;
            if (op.act.rfind("global:", 0) == 0) {
                // "global:<name>=<int>": a script global set (GH3's own debug
                // switches, e.g. enable_button_cheats for setlist_debug_completesong).
                const std::string kv = op.act.substr(7);
                const size_t eq = kv.find('=');
                fe.vm().setGlobal(qbkey::key(kv.substr(0, eq).c_str()), qs::Vm::makeInt(std::atoi(kv.substr(eq + 1).c_str())));
            } else if (op.act.rfind("script:", 0) == 0) {
                // "script:<name> [<param>=<int>]": one of GH3's scripts run now.
                std::string rest = op.act.substr(7), name = rest;
                qb::Struct params;
                if (const size_t sp = rest.find(' '); sp != std::string::npos) {
                    name = rest.substr(0, sp);
                    const std::string kv = rest.substr(sp + 1);
                    const size_t eq = kv.find('=');
                    qs::Vm::set(params, qbkey::key(kv.substr(0, eq).c_str()), qs::Vm::makeInt(std::atoi(kv.substr(eq + 1).c_str())));
                }
                fe.vm().run(qbkey::key(name.c_str()), params);
            } else if (op.act.rfind("setlist:", 0) == 0) {
                // Down (or Up) until the setlist's cursor (setlist_selection_tier /
                // _song, set by the items' focus handlers) is on the song.
                const qb::Value* sl = fe.vm().global(qbkey::key("g_gh3_setlist"));
                if (sl && !sl->st) sl = fe.vm().globals().find(sl->key);  // it names the tier global (GH3_Career_Songs)
                const int tier = int(qs::Vm::number(fe.vm().global(qbkey::key("setlist_selection_tier")), 1));
                const int song = int(qs::Vm::number(fe.vm().global(qbkey::key("setlist_selection_song")), 0));
                uint32_t at = 0;
                if (sl && sl->st)
                    if (const qb::Value* t = fe.vm().globals().field(*sl->st, qbkey::key(("tier" + std::to_string(tier)).c_str())); t && t->st)
                        if (const qb::Value* songs = fe.vm().globals().field(*t->st, qbkey::key("songs")); songs && songs->arr &&
                            song >= 0 && size_t(song) < songs->arr->values.size())
                            at = songs->arr->values[size_t(song)].key;
                // Up when the song is above the cursor (a career whose atoms put
                // the setlist on a later tier, GD06-116), else Down.
                const uint32_t want = qbkey::key(op.act.substr(8).c_str());
                bool above = false;
                if (sl && sl->st)
                    for (int t = 1; t <= tier && !above; ++t)
                        if (const qb::Value* tv = fe.vm().globals().field(*sl->st, qbkey::key(("tier" + std::to_string(t)).c_str())); tv && tv->st)
                            if (const qb::Value* songs = fe.vm().globals().field(*tv->st, qbkey::key("songs")); songs && songs->arr)
                                for (size_t k = 0; k < songs->arr->values.size() && (t < tier || int(k) < song); ++k)
                                    if (songs->arr->values[k].key == want) above = true;
                if (at != want) {
                    if (++seek_ > 80) {
                        failed_ = true, failure_ = "the setlist has no " + op.act.substr(8);
                        SDL_Log("walk: FAILED: %s", failure_.c_str());
                        return out;
                    }
                    if (SDL_getenv("GD06_WALKLOG")) SDL_Log("walk: setlist at tier %d song %d (%s)", tier, song, qbkey::name(at).c_str());
                    --key_;  // again next time
                    out.push_back(Press{above ? Action::Up : Action::Down, op.player});
                } else {
                    SDL_Log("walk: setlist on %s (tier %d, song %d)", op.act.substr(8).c_str(), tier, song);
                }
            } else if (op.act.rfind("select:", 0) == 0) {
                // Down (or Up) until the focused menu's selected item reads <TEXT>
                // (menus whose items differ by mode: the pause menu's).
                const std::string want = op.act.substr(7);
                const ui::Element* menu = nullptr;
                for (const ui::Element* e : fe.ui().focusedElements())
                    if (!e->children.empty() && e->selected >= 0) menu = e;
                int at = -1;
                std::string items;
                for (size_t i = 0; menu && i < menu->children.size() && at < 0; ++i) {
                    std::vector<const ui::Element*> stack{menu->children[i].get()};
                    while (!stack.empty()) {
                        const ui::Element* e = stack.back();
                        stack.pop_back();
                        if (!e->text.empty()) items += (items.empty() ? "" : ", ") + e->text;
                        if (e->text == want) at = int(i);
                        for (const auto& c : e->children) stack.push_back(c.get());
                    }
                }
                if (at < 0) {
                    failed_ = true, failure_ = "the menu has no " + want + " (items: " + items + ")";
                    SDL_Log("walk: FAILED: %s", failure_.c_str());
                    return out;
                }
                if (at != menu->selected) {
                    if (++seek_ > 40) {
                        failed_ = true, failure_ = "cannot reach " + want;
                        SDL_Log("walk: FAILED: %s", failure_.c_str());
                        return out;
                    }
                    --key_;  // again next time
                    out.push_back(Press{at > menu->selected ? Action::Down : Action::Up, op.player});
                } else {
                    seek_ = 0;
                    SDL_Log("walk: %s selected (item %d)", want.c_str(), at);
                }
            } else if (op.act.empty()) {
                out.push_back(Press{op.a, op.player});
            } else if (!host || !act(op.act, fe, *host)) {
                if (failure_.empty()) failure_ = op.act + ": no host";
                failed_ = true;
                SDL_Log("walk: FAILED: %s", failure_.c_str());
            }
        }
        return out;
    }
    if (now - lastKey_ >= 300.0) {
        ++step_;
        reachedAt_ = -1;
        stepStart_ = now;
    }
    return out;
}

// The port's walks' acts (mouse, gamepads, stickyaxis).
bool Walk::act(const std::string& what, FrontEnd& fe, WalkHost& host) {
    auto fail = [&](const std::string& why) {
        failure_ = why;
        return false;
    };
    auto rest = [&](const char* prefix) { return what.substr(std::strlen(prefix)); };
    auto starts = [&](const char* prefix) { return what.rfind(prefix, 0) == 0; };
    // The mouse on something: "<verb>:menu:<element>" (GH3's element, at its
    // drawn bounds), "<verb>:help:<TEXT>" (GH3's help bar), "<verb>:item"
    // (the port's help bar item), "<verb>:row:<key>" / "<verb>:option:<k>"
    // (Enhanced Options).
    if (starts("hover:") || starts("click:")) {
        const int button = starts("click:") ? 1 : 0;
        const std::string target = what.substr(6);
        float x = 0, y = 0;
        bool found = false;
        if (target.rfind("menu:", 0) == 0) {
            float x0, y0, x1, y1;
            found = fe.ui().drawnBounds(qbkey::key(target.substr(5).c_str()), x0, y0, x1, y1);
            x = (x0 + x1) * 0.5f, y = (y0 + y1) * 0.5f;
        } else if (target.rfind("help:", 0) == 0 || target.rfind("helplow:", 0) == 0) {
            // A help bar pill's text; helplow: its bottom edge (the strum bar's down half).
            const bool low = target[4] == 'l';
            if (const ui::Element* box = fe.ui().find(qbkey::key("user_control_container")))
                for (const auto& c : box->children)
                    if (c->text == target.substr(low ? 8 : 5) && c->drawnIn == fe.ui().drawCount())
                        x = (c->bx0 + c->bx1) * 0.5f, y = low ? c->by1 + 4 : (c->by0 + c->by1) * 0.5f, found = true;
        } else if (target.rfind("menuitem:", 0) == 0) {
            // The focused menu's item N (popups' items have no names), at its drawn bounds.
            const ui::Element* menu = nullptr;
            for (const ui::Element* e : fe.ui().focusedElements())
                if (!e->children.empty() && e->selected >= 0) menu = e;
            const size_t n = size_t(std::atoi(target.c_str() + 9));
            float x0, y0, x1, y1;
            if (menu && n < menu->children.size() && fe.ui().drawnBounds(menu->children[n]->id, x0, y0, x1, y1))
                x = (x0 + x1) * 0.5f, y = (y0 + y1) * 0.5f, found = true;
        } else if (target.rfind("helpend:", 0) == 0) {
            // A help bar pill's backing: 3 units in from its left end (GD06-111).
            for (const auto& p : fe.ui().helperPills())
                if (p.text == target.substr(8)) x = p.x0 + 3, y = (p.y0 + p.y1) * 0.5f - 1, found = true;
        } else if (target.rfind("porthelp:", 0) == 0 && host.walkPorts() && host.walkPorts()->isOpen()) {
            // The port's help bar: porthelp:<k>[low] (0 SELECT, 1 BACK, 2 UP/DOWN), at its left end (low: the bottom half).
            float x0, y0, x1, y1;
            host.walkPorts()->helpRect(std::atoi(target.c_str() + 9), x0, y0, x1, y1);
            const bool low = target.find("low") != std::string::npos;
            x = x0 + 3, y = low ? y1 - 2 : (target.back() == 'p' ? y0 + 2 : (y0 + y1) * 0.5f), found = true;
        } else if (target == "item" && host.walkPorts()) {
            float x0, y0, x1, y1;
            found = host.walkPorts()->itemRect(flowState(fe), x0, y0, x1, y1);
            x = (x0 + x1) * 0.5f, y = (y0 + y1) * 0.5f;
        } else if (target.rfind("row:", 0) == 0 && host.walkPorts()) {
            found = enhancedRowCenter(*host.walkPorts()->screen(PortScreens::Id::Enhanced), target.substr(4), x, y);
        } else if (target.rfind("ask:", 0) == 0 && host.walkPorts()) {  // the Restart Now / Later pop-up's button (0 / 1)
            found = enhancedAskCenter(*host.walkPorts()->screen(PortScreens::Id::Enhanced), std::atoi(target.c_str() + 4), x, y);
        } else if (target.rfind("option:", 0) == 0 && host.walkPorts()) {
            found = enhancedOptionCenter(*host.walkPorts()->screen(PortScreens::Id::Enhanced), std::atoi(target.c_str() + 7), x, y);
        }
        if (!found) return fail("the mouse: " + target + " is not on the screen");
        SDL_Log("walk: %s at %.0f, %.0f", what.c_str(), x, y);
        host.walkMouse(x, y, 0);
        if (button) host.walkMouse(x, y, 1);
        return true;
    }
    if (starts("tap:menu:")) {  // a finger down and up on an element (window-normalised, the walk's 1280 x 720 window)
        float x0, y0, x1, y1;
        if (!fe.ui().drawnBounds(qbkey::key(what.substr(9).c_str()), x0, y0, x1, y1)) return fail("the finger: " + what + " is not on the screen");
        float nx = 0, ny = 0;
        menuToFinger((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, nx, ny);
        for (SDL_EventType t : {SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_UP}) {
            SDL_Event e{};
            e.type = t;
            e.tfinger.touchID = 1, e.tfinger.fingerID = 7;
            e.tfinger.x = nx, e.tfinger.y = ny, e.tfinger.pressure = t == SDL_EVENT_FINGER_DOWN ? 1.0f : 0.0f;
            SDL_PushEvent(&e);
        }
        return true;
    }
    if (starts("finger:")) {
        // finger:down:<id>:<x>,<y>[;<id>:<x>,<y>...] / finger:up:<id>[;<id>...]:
        // fingers (SDL finger events, menu units of the walk's 1280 x 720
        // window) land or lift, all in this frame (one timestamp: a chord).
        const std::string r = rest("finger:");
        const bool down = r.rfind("down:", 0) == 0;
        if (!down && r.rfind("up:", 0) != 0) return fail("finger: " + r);
        std::string list = r.substr(down ? 5 : 3);
        const uint64_t ts = SDL_GetTicksNS();
        while (!list.empty()) {
            const size_t semi = list.find(';');
            const std::string a = list.substr(0, semi);
            list = semi == std::string::npos ? "" : list.substr(semi + 1);
            SDL_Event e{};
            e.type = down ? SDL_EVENT_FINGER_DOWN : SDL_EVENT_FINGER_UP;
            e.tfinger.touchID = 1, e.tfinger.fingerID = SDL_FingerID(std::stoul(a));
            e.tfinger.timestamp = ts;
            e.tfinger.pressure = down ? 1.0f : 0.0f;
            if (down) {
                float x = 0, y = 0;
                if (a.find(':') == std::string::npos || std::sscanf(a.c_str() + a.find(':') + 1, "%f,%f", &x, &y) != 2) return fail("finger: " + r);
                fingers_[e.tfinger.fingerID] = {x, y};
            }
            const auto at = fingers_[e.tfinger.fingerID];
            menuToFinger(at.first, at.second, e.tfinger.x, e.tfinger.y);
            SDL_PushEvent(&e);
        }
        return true;
    }
    if (starts("check:held=")) {  // check:held=<hex>: the frets the menus hold now (GetHeldPattern)
        const uint32_t want = uint32_t(std::stoul(rest("check:held="), nullptr, 16));
        std::printf("  held pattern: %x (want %x)\n", fe.heldPattern, want);
        return fe.heldPattern == want ? true : fail("held pattern " + std::to_string(fe.heldPattern));
    }
    if (what == "rclick") return host.walkMouse(640, 360, 3), true;
    if (what == "probe:black") return Canvas::countBlack = true, Canvas::countBlackLit = false, Canvas::blackFrames = 0, true;
    if (what == "check:song_error" || what == "check:no_song_error") {  // the song error screen up (waiting for a button) / gone
        const int st = host.walkSongError();
        std::printf("  song error stage: %d\n", st);
        return st == (what == "check:song_error" ? 1 : 0) ? true : fail("song error stage " + std::to_string(st));
    }
    if (what == "check:no_black") {  // no all-black frame presented since probe:black (after its first lit one)
        Canvas::countBlack = false;
        std::printf("  black frames: %d\n", Canvas::blackFrames);
        return Canvas::blackFrames == 0 ? true : fail(std::to_string(Canvas::blackFrames) + " black frames presented");
    }
    if (what == "check:pills") {
        // GD06-111: every help bar pill takes the mouse over all it draws
        // (glyph, text, backing), each has a button the click acts as, and
        // every element the bar draws is part of a pill.
        const auto pills = fe.ui().helperPills();
        if (pills.empty()) return fail("no help bar pills drawn");
        std::string bad;
        for (const auto& p : pills) {
            std::printf("  pill %-24s %-8s (%.0f,%.0f)-(%.0f,%.0f)\n", p.text.c_str(), p.button.c_str(), double(p.x0), double(p.y0), double(p.x1), double(p.y1));
            if (p.button.empty() && p.text != "BACK") bad += " " + p.text + ": no button;";
            const float xs[] = {p.x0 + 1, (p.x0 + p.x1) * 0.5f, p.x1 - 1}, ys[] = {p.y0 + 1, (p.y0 + p.y1) * 0.5f, p.y1 - 1};
            auto shared = [&](float px, float py) {  // also on another pill (the set list's touch): the nearest takes it
                for (const auto& o : pills)
                    if (&o != &p && px >= o.x0 && px <= o.x1 && py >= o.y0 && py <= o.y1) return true;
                return false;
            };
            for (float px : xs)
                for (float py : ys)
                    if (const std::string h = fe.ui().helperAt(px, py); h != p.text && !shared(px, py)) {
                        bad += " " + p.text + " at " + std::to_string(int(px)) + "," + std::to_string(int(py)) + " is " + (h.empty() ? "nothing" : h) + ";";
                        goto nextPill;
                    }
        nextPill:;
        }
        if (const ui::Element* box = fe.ui().find(qbkey::key("user_control_container")))
            for (const auto& c : box->children) {
                if (c->drawnIn != fe.ui().drawCount() || c->bx1 - c->bx0 < 1) continue;
                const float cx = (c->bx0 + c->bx1) * 0.5f, cy = (c->by0 + c->by1) * 0.5f;
                if (fe.ui().helperAt(cx, cy).empty())
                    bad += " " + qbkey::name(c->type) + " " + (c->text.empty() ? qbkey::name(c->texture) : c->text) + " at " + std::to_string(int(cx)) + "," +
                           std::to_string(int(cy)) + " takes no click;";
            }
        return bad.empty() ? true : fail("help bar:" + bad);
    }
    if (starts("check:movie=")) {  // check:movie=<name>: the movie playing in texture slot 0 ("" none)
        const std::string got = fe.ui().movieInSlot0();
        std::printf("  movie in slot 0: '%s' (want '%s')\n", got.c_str(), rest("check:movie=").c_str());
        return got == rest("check:movie=") ? true : fail("movie in slot 0 is '" + got + "'");
    }
    if (starts("check:movies_started=")) {  // check:movies_started=<a,b,...>: PlayMovie's movies started, in order
        std::string got;
        for (const std::string& m : fe.ui().startedMovies) got += (got.empty() ? "" : ",") + m;
        std::printf("  movies started: %s (want %s)\n", got.c_str(), rest("check:movies_started=").c_str());
        return got == rest("check:movies_started=") ? true : fail("movies started '" + got + "'");
    }
    if (what == "nativetest") return nativeTest(fe) ? true : fail("a native's answer differs from boot.md 4.7");
    if (starts("check:skipped_movies=")) {  // check:skipped_movies=<a,b,...>: the movies Skip Intro kept from playing, in order
        std::string got;
        for (const std::string& m : fe.ui().skippedMovies) got += (got.empty() ? "" : ",") + m;
        std::printf("  skipped movies: %s (want %s)\n", got.c_str(), rest("check:skipped_movies=").c_str());
        return got == rest("check:skipped_movies=") ? true : fail("Skip Intro skipped the movies '" + got + "'");
    }
    if (starts("check:text:")) {  // check:text:<element id>!=<text>: the element's text is not that
        const std::string kv = rest("check:text:");
        // check:text:<element id>==<text>: the element's text is that
        const size_t eqs = kv.find("==");
        const size_t ne = eqs != std::string::npos ? eqs : kv.find("!=");
        const ui::Element* e = fe.ui().find(qbkey::key(kv.substr(0, ne).c_str()));
        const std::string got = e ? e->text : "(no element)";
        std::printf("  text: %s = \"%s\"\n", kv.substr(0, ne).c_str(), got.c_str());
        return e && ((got == kv.substr(ne + 2)) == (eqs != std::string::npos)) ? true : fail("text " + kv + ": " + got);
    }
    if (starts("frets:")) {  // frets:<hex pattern>: hold these frets (GetHeldPattern) until the next frets:
        fe.heldPattern = uint32_t(std::stoul(rest("frets:"), nullptr, 16));
        return true;
    }
    if (starts("key:")) {
        const SDL_Keycode k = SDL_GetKeyFromName(rest("key:").c_str());
        if (k == SDLK_UNKNOWN) return fail("no key " + rest("key:"));
        host.walkKey(int(k));
        return true;
    }
    if (starts("set:character:")) {  // set:character:<name>[,<outfit>,<style>]: player 1's character (player1_status)
        std::string v = rest("set:character:");
        int o = 1, sy = 1;
        if (size_t c = v.find(','); c != std::string::npos) {
            std::sscanf(v.c_str() + c + 1, "%d,%d", &o, &sy);
            v.resize(c);
        }
        qb::Value* st = fe.vm().globals().ensure(qbkey::key("player1_status"));
        if (!st->st) return fail("no player1_status");
        auto copy = std::make_shared<qb::Struct>(*st->st);
        qs::Vm::set(*copy, qbkey::key("character_id"), qs::Vm::makeKey(qbkey::key(v.c_str())));
        qs::Vm::set(*copy, qbkey::key("outfit"), qs::Vm::makeInt(o));
        qs::Vm::set(*copy, qbkey::key("style"), qs::Vm::makeInt(sy));
        st->st = copy;
        std::printf("  character: %s outfit %d style %d\n", v.c_str(), o, sy);
        return true;
    }
    if (what == "check:mag_photo") {
        // The results art (create_newspaper_menu's Mag_Photo) comes from the
        // body pak of a player's character, outfit and style (its asset
        // context), not whichever body pak loaded first [C script].
        qs::Vm& vm = fe.vm();
        auto keyOf = [](const qb::Value* v) -> uint32_t {
            if (!v) return 0;
            return v->type == qb::Type::String || v->type == qb::Type::WString ? qbkey::key(v->str.c_str()) : v->key;
        };
        std::vector<uint32_t> want;
        for (const char* ps : {"player1_status", "player2_status"}) {
            const qb::Value* st = vm.global(qbkey::key(ps));
            if (!st || !st->st) continue;
            const uint32_t id = keyOf(qs::Vm::param(*st->st, qbkey::key("character_id")));
            const int o = int(qs::Vm::number(qs::Vm::param(*st->st, qbkey::key("outfit")), 1));
            const int sy = int(qs::Vm::number(qs::Vm::param(*st->st, qbkey::key("style")), 1));
            const qb::Value* profs = vm.global(qbkey::key("musician_profiles"));
            if (!profs || !profs->arr) continue;
            for (const qb::Value& pr : profs->arr->values) {
                const qb::Value* n = pr.st ? pr.st->find(qbkey::key("name")) : nullptr;
                if (!n || keyOf(n) != id) continue;
                char body[160];
                std::snprintf(body, sizeof body, "Guitarist_%s_Outfit%d_Style%d", n->str.c_str(), o, sy);
                if (const qb::Struct* b = band::bodyDesc(vm.globals(), qbkey::key(body))) {
                    // No asset_context (Morello_1, the BoneMen): the pak's name.
                    uint32_t ctx = keyOf(b->find(qbkey::key("asset_context")));
                    if (const qb::Value* pk = b->find(qbkey::key("pak")); !ctx && pk) {
                        std::string stem = pk->str.substr(pk->str.find_last_of("\\/") + 1);
                        if (stem.size() > 4) stem.resize(stem.size() - 4);  // ".pak"
                        ctx = qbkey::key(stem.c_str());
                    }
                    want.push_back(ctx);
                }
                std::printf("  mag_photo: %s wants %s (%s)\n", ps, body, want.empty() ? "-" : qbkey::name(want.back()).c_str());
            }
        }
        // One player: create_newspaper_menu pushes guitarist_asset_context,
        // the song band's Guitarist's body (a band forcing its guitarist:
        // Joe Perry), set at the song's start (issue #203) [C scripts].
        if (const qb::Value* gc = vm.global(qbkey::key("guitarist_asset_context")); gc && gc->key) {
            want.push_back(gc->key);
            std::printf("  mag_photo: the song's guitarist wants %s\n", qbkey::name(gc->key).c_str());
        }
        int n = 0, ok = 0;
        std::vector<const ui::Element*> stack{&fe.ui().root()};
        while (!stack.empty()) {
            const ui::Element* e = stack.back();
            stack.pop_back();
            for (const auto& c : e->children) stack.push_back(c.get());
            if (e->texture != qbkey::key("Mag_Photo")) continue;
            ++n;
            const bool good = e->texContext && std::find(want.begin(), want.end(), e->texContext) != want.end();
            ok += good;
            std::printf("  mag_photo: a sprite from %s%s\n", e->texContext ? qbkey::name(e->texContext).c_str() : "the global cache", good ? "" : " (wrong)");
        }
        return n && ok == n ? true : fail("the results art is not the player's character (" + std::to_string(ok) + " / " + std::to_string(n) + ")");
    }
    if (starts("check:selected:")) {
        // The focused menu's selected item stands for that element (its focus handler names it).
        const uint32_t want = qbkey::key(rest("check:selected:").c_str());
        std::vector<const ui::Element*> stack{&fe.ui().root()};
        std::string seen;
        while (!stack.empty()) {
            const ui::Element* e = stack.back();
            stack.pop_back();
            for (const auto& c : e->children) stack.push_back(c.get());
            if (!e->focused || e->selected < 0 || size_t(e->selected) >= e->children.size()) continue;
            const ui::Element& sel = *e->children[size_t(e->selected)];
            seen += (seen.empty() ? "" : ", ") + qbkey::name(e->id) + "[" + std::to_string(e->selected) + "]=" + qbkey::name(sel.id);
            if (sel.id == want) return true;
            // The item's own text child (CreateScreenElement parent = <item> id = <item>_text).
            for (const auto& c : sel.children)
                if (c->id == want) return true;
            for (const ui::Element::Handler& h : sel.handlers)
                if (const qb::Value* v = qs::Vm::param(h.params, qbkey::key("id")); v && v->key == want) {
                    std::printf("  mouse: the hover focused %s\n", rest("check:selected:").c_str());
                    return true;
                }
        }
        return fail("hovering did not focus " + rest("check:selected:") + " (selected: " + (seen.empty() ? "none" : seen) + ")");
    }
    if (starts("check:tag:")) {
        // check:tag:<tag>.<field>=<int>: a live global tag's field (absent: 0, as check:save);
        // <tag>.<field>>=<int>: at least that.
        const std::string kv = rest("check:tag:");
        const size_t dot = kv.find('.'), eq = kv.find('=');
        const bool atLeast = eq > 0 && kv[eq - 1] == '>';
        const std::string tag = kv.substr(0, dot), field = kv.substr(dot + 1, eq - dot - 1 - (atLeast ? 1 : 0));
        const int want = std::atoi(kv.c_str() + eq + 1);
        auto it = fe.vm().globalTags.find(qbkey::key(tag.c_str()));
        const qb::Value* v = it == fe.vm().globalTags.end() ? nullptr : qs::Vm::param(it->second, qbkey::key(field.c_str()));
        const int got = v ? int(v->type == qb::Type::Float ? v->f[0] : float(v->i)) : 0;
        std::printf("  tags: %s.%s = %d%s\n", tag.c_str(), field.c_str(), got, v ? "" : " (absent)");
        return (atLeast ? got >= want : got == want) ? true : fail("tag " + kv + " is " + std::to_string(got));
    }
    if (starts("set:tag:")) {  // set:tag:<tag>.<field>=<int>: a save tag's field set (a test's shortcut)
        const std::string kv = rest("set:tag:");
        const size_t dot = kv.find('.'), eq = kv.find('=');
        qs::Vm::set(fe.vm().globalTags[qbkey::key(kv.substr(0, dot).c_str())], qbkey::key(kv.substr(dot + 1, eq - dot - 1).c_str()),
                    qs::Vm::makeInt(std::atoi(kv.c_str() + eq + 1)));
        return true;
    }
    if (starts("check:pos:")) {  // check:pos:<id>=<x>,<y>: the element's pos (parent space, +-2)
        const std::string kv = rest("check:pos:");
        const size_t eq = kv.find('='), comma = kv.find(',');
        const ui::Element* e = fe.ui().find(qbkey::key(kv.substr(0, eq).c_str()));
        if (!e) return fail(kv.substr(0, eq) + " does not exist");
        const float x = float(std::atof(kv.c_str() + eq + 1)), y = float(std::atof(kv.c_str() + comma + 1));
        std::printf("  pos: %s = %.1f, %.1f\n", kv.substr(0, eq).c_str(), double(e->x), double(e->y));
        return std::fabs(e->x - x) <= 2.0f && std::fabs(e->y - y) <= 2.0f
                   ? true
                   : fail(kv.substr(0, eq) + " is at " + std::to_string(int(e->x)) + ", " + std::to_string(int(e->y)));
    }
    if (starts("check:centrex:")) {  // check:centrex:<id>=<x>: the element's drawn centre is at x (1280-wide, +-12 px)
        const std::string kv = rest("check:centrex:");
        const size_t eq = kv.find('=');
        float x0, y0, x1, y1;
        if (!fe.ui().drawnBounds(qbkey::key(kv.substr(0, eq).c_str()), x0, y0, x1, y1)) return fail(kv.substr(0, eq) + " is not drawn");
        const float cx = (x0 + x1) * 0.5f, want = float(std::atof(kv.c_str() + eq + 1));
        std::printf("  centre: %s x = %.1f\n", kv.substr(0, eq).c_str(), double(cx));
        return std::fabs(cx - want) <= 12.0f ? true : fail(kv.substr(0, eq) + " is centred at x " + std::to_string(int(cx)));
    }
    if (what == "save:write") {  // the save written now, as GH3's SaveToMemoryCard writes it
        qs::ScriptRun run;
        qb::Struct params;
        return fe.vm().callNative(qbkey::key("SaveToMemoryCard"), run, params) ? true : fail("SaveToMemoryCard failed");
    }
    if (starts("check:save:")) {
        // check:save:<tag>.<field>=<int>: a tag's field in save.json (absent field: 0).
        const std::string kv = rest("check:save:");
        const size_t dot = kv.find('.'), eq = kv.find('=');
        const std::string tag = kv.substr(0, dot), field = kv.substr(dot + 1, eq - dot - 1);
        save::Tags tags;
        save::Sections sections;
        std::string err;
        if (!save::read(tags, sections, err)) return fail("save: " + err);
        auto it = tags.find(qbkey::key(tag.c_str()));
        const qb::Value* v = it == tags.end() ? nullptr : qs::Vm::param(it->second, qbkey::key(field.c_str()));
        const int got = v ? int(v->type == qb::Type::Float ? v->f[0] : float(v->i)) : 0;
        std::printf("  save: %s.%s = %d\n", tag.c_str(), field.c_str(), got);
        return got == std::atoi(kv.c_str() + eq + 1) ? true : fail("saved tag " + kv + " is " + std::to_string(got));
    }
    if (starts("window:")) {  // window:<w>x<h>: the window made that size (points, windowed)
        int w = 0, h = 0;
        if (std::sscanf(rest("window:").c_str(), "%dx%d", &w, &h) != 2) return fail("bad " + what);
        host.walkWindowSize(w, h);
        return true;
    }
    if (starts("check:screen_fit=")) {  // check:screen_fit=<fit|stretch>: the picture, the pointer mapping and the frame (W12F-20)
        const std::string bad = host.walkScreenFit(rest("check:screen_fit="));
        return bad.empty() ? true : fail("screen fit " + rest("check:screen_fit=") + ": " + bad);
    }
    if (starts("set:enhanced:")) {  // set:enhanced:<key>=<value>: an Enhanced option set
        const std::string kv = rest("set:enhanced:");
        const size_t eq = kv.find('=');
        host.walkSetEnhanced(kv.substr(0, eq), kv.substr(eq + 1));
        return true;
    }
    if (what == "wait") return true;  // one step (300 ms) of nothing
    if (what == "unlock:all") {  // every save tag with an `unlocked` field set to 1 (the venues as a finished career has them)
        int n = 0;
        for (auto& [k, st] : fe.vm().globalTags)
            if (qs::Vm::param(st, qbkey::key("unlocked"))) qs::Vm::set(st, qbkey::key("unlocked"), qs::Vm::makeInt(1)), ++n;
        std::printf("  unlocked: %d tags\n", n);
        return true;
    }
    if (what == "clear:topscores") {  // every song's Top Rockers scores 0 (the walk's short song then makes the list)
        int n = 0;
        for (auto& [k, st] : fe.vm().globalTags)
            for (const char* f : {"score1", "score2", "score3", "score4", "score5"})
                if (qs::Vm::param(st, qbkey::key(f))) qs::Vm::set(st, qbkey::key(f), qs::Vm::makeInt(0)), ++n;
        std::printf("  top scores cleared: %d\n", n);
        return true;
    }
    if (starts("check:focus:")) {  // check:focus:<id>: that element is the one focused (no other item focused)
        const uint32_t want = qbkey::key(rest("check:focus:").c_str());
        int items = 0;
        bool has = false;
        std::string seen;
        for (const ui::Element* e : fe.ui().focusedElements())
            if (e->id != qbkey::key("root_window")) ++items, has = has || e->id == want, seen += " " + qbkey::name(e->id);
        std::printf("  focus: %s %s (%d focused:%s)\n", rest("check:focus:").c_str(), has ? "yes" : "no", items, seen.c_str());
        return has && items == 1 ? true : fail("focus is not on " + rest("check:focus:") + " alone");
    }
    if (starts("check:norow:")) {  // an Enhanced Options row that must not exist (the screen open)
        float x = 0, y = 0;
        if (!host.walkPorts()) return fail("no port screens");
        return !enhancedRowCenter(*host.walkPorts()->screen(PortScreens::Id::Enhanced), rest("check:norow:"), x, y)
                   ? true
                   : fail("Enhanced has a " + rest("check:norow:") + " row");
    }
    if (what == "check:cut_content_ignored") {  // an enhanced.json with cut_content on loads as off (GD06-110)
        const std::string dir = (std::filesystem::temp_directory_path() / "gd06_walk_cutcontent").string() + "/";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        std::ofstream(dir + "enhanced.json") << R"({"version": 2, "settings": {"cut_content": "on", "no_fail": "on"}})";
        EnhancedStore st;
        st.load(dir);
        const std::string cut = st.get("cut_content"), noFail = st.get("no_fail");
        std::filesystem::remove_all(dir, ec);
        std::printf("  a saved cut_content on loads as %s (no_fail %s)\n", cut.c_str(), noFail.c_str());
        return cut == "off" && noFail == "on" ? true : fail("a saved cut_content on loads as " + cut);
    }
    if (what == "check:backends_saved") {  // saved Graphics / Audio Backends load as saved, an unknown one is dropped (GDCORE-010)
        const std::string dir = (std::filesystem::temp_directory_path() / "gd06_walk_backends").string() + "/";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        std::ofstream(dir + "enhanced.json")
            << R"({"version": 2, "settings": {"graphics_backend": "vulkan", "audio_backend": "openal", "no_fail": "on"}})";
        EnhancedStore st;
        st.load(dir);
        const std::string g = st.get("graphics_backend"), a = st.get("audio_backend"), noFail = st.get("no_fail");
        st.set("audio_backend", "glide");  // refused: not a backend
        const std::string a2 = st.get("audio_backend");
        std::filesystem::remove_all(dir, ec);
        std::printf("  saved backends vulkan / openal load as %s / %s (no_fail %s); glide set: %s\n", g.c_str(), a.c_str(), noFail.c_str(), a2.c_str());
        return g == "vulkan" && a == "openal" && noFail == "on" && a2 == "openal" ? true
                                                                                  : fail("saved backends vulkan / openal load as " + g + " / " + a);
    }
    if (starts("check:asking=")) {  // the Restart Now / Later pop-up open (1) or not (0)
        if (!host.walkPorts()) return fail("no port screens");
        const bool open = enhancedAsking(*host.walkPorts()->screen(PortScreens::Id::Enhanced));
        std::printf("  Restart Now / Later: %s (audio_backend %s, graphics_backend %s)\n", open ? "open" : "closed",
                    host.walkEnhanced("audio_backend").c_str(), host.walkEnhanced("graphics_backend").c_str());
        return open == (rest("check:asking=") == "1") ? true : fail(std::string("the Restart Now / Later pop-up is ") + (open ? "open" : "closed"));
    }
    if (starts("check:audio_now=")) {  // the audio backend playing now (audio/audio_device.h)
        std::string b = audiodev::backend();
        if (b.empty()) b = "local";
        std::printf("  audio backend now: %s\n", b.c_str());
        return b == rest("check:audio_now=") ? true : fail("the audio backend is " + b);
    }
    if (starts("check:qp_guitarists=")) {  // quick play's random guitarist count (cs_get_total_guitarists from quickplay_start_song)
        qs::ScriptRun r;
        qs::Frame f;
        f.code = fe.vm().code(qbkey::key("quickplay_start_song"));
        f.locals = std::make_shared<qb::Struct>();
        r.frames.push_back(std::move(f));
        qb::Struct none;
        fe.vm().condition(r, qbkey::key("cs_get_total_guitarists"), none);
        const qb::Value* n = qs::Vm::param(*r.frames.back().locals, qbkey::key("num_guitarists"));
        const int got = n ? int(n->number()) : -1;
        std::printf("  quick play guitarists: %d\n", got);
        return got == std::atoi(rest("check:qp_guitarists=").c_str()) ? true : fail("quick play deals from " + std::to_string(got) + " guitarists");
    }
    if (starts("cap:")) {  // cap:<capture name>: as capshots: the drawn elements logged and the next frame saved under that name
        std::printf("capshots: %s (%s)\n", rest("cap:").c_str(), flowState(fe).c_str());
        logDrawn(fe, std::string());
        if (const char* dir = SDL_getenv("GD06_WALK_SHOTS")) Canvas::shotPath = std::string(dir) + "/" + rest("cap:") + ".bmp";
        return true;
    }
    if (starts("trace:")) {  // trace:<id>[,<id>...]:<ms>: those elements' state logged every frame from now for <ms> (morph timing)
        const std::string r = rest("trace:");
        const size_t c = r.rfind(':');
        traceIds_.clear();
        for (size_t a = 0; a < c;) {
            size_t b = r.find(',', a);
            if (b == std::string::npos || b > c) b = c;
            traceIds_.push_back(qbkey::key(r.substr(a, b - a).c_str()));
            a = b + 1;
        }
        traceUntil_ = std::atof(r.c_str() + c + 1), traceAt_ = -1;
        return true;
    }
    if (starts("flow:")) {  // flow:<state>: the flow manager started in that state (as --uitest)
        qb::Struct p;
        qs::Vm::set(p, qbkey::key("flow_state"), qs::Vm::makeKey(qbkey::key(rest("flow:").c_str())));
        fe.vm().spawn(qbkey::key("start_flow_manager"), p);
        return true;
    }
    if (what == "watch:sudden_death") {  // battle_sd: start recording the song end's sudden death (update)
        sdWatch_ = true, sdText_.clear(), sdHelper_[0] = sdHelper_[1] = false, sdSound_ = false;
        fe.ui().slotMovieEvents.clear();
        return true;
    }
    if (what == "check:sudden_death_shown") {
        // GuitarEvent_SongWon_Spawned with battle_sudden_death = 1: its sound
        // (GH_SFX_BattleMode_Sudden_Death), "Sudden Death!", the helper text,
        // the Fret_Flames movie preloaded in slot 1 (and started by
        // wait_and_play_you_rock_movie) [C scripts; notes Round 16].
        sdWatch_ = false;
        std::string letters;
        for (char c : sdText_)
            if (c != ' ') letters += c;
        std::string movies;
        bool preloaded = false;
        for (const std::string& m : fe.ui().slotMovieEvents) movies += (movies.empty() ? "" : ", ") + m, preloaded |= m == "preload Fret_Flames";
        std::printf("  sudden death: text \"%s\", helper %d %d, sound %s, slot movies: %s\n", sdText_.c_str(), int(sdHelper_[0]), int(sdHelper_[1]),
                    sdSound_ ? "playing" : "not seen playing", movies.empty() ? "none" : movies.c_str());
        if (letters != "SuddenDeath!") return fail("the song end drew \"" + sdText_ + "\", not \"Sudden Death!\"");
        if (!sdHelper_[0] || !sdHelper_[1]) return fail("the sudden death helper text was not drawn");
        if (!preloaded) return fail("Fret_Flames was not preloaded");
        return true;
    }
    if (what == "check:sudden_death_start") {
        // The restart (restart_song sudden_death = 1): battle_sudden_death
        // still 1, the fast intro (the song clock from -3.0 s), each meter
        // from its saved health, and each hand saved as it was at the song's
        // end (save_num_powerups = the cards held) [notes Round 16].
        const FrontEnd::SongRequest& rq = fe.songRequest;
        const FrontEnd::SongResult& end = fe.lastSongResult;
        const qb::Value* sd = fe.vm().global(qbkey::key("battle_sudden_death"));
        std::printf("  sudden death start: battle_sudden_death %g, request %d, transition %s, first song clock %.1f ms\n", sd ? double(sd->number()) : -1.0,
                    int(rq.suddenDeath), qbkey::name(rq.transition).c_str(), songFirstClock_);
        std::string bad;
        if (!sd || sd->number() != 1) bad += " battle_sudden_death is not 1;";
        if (!rq.suddenDeath) bad += " the song request is not sudden death;";
        if (std::fabs(songFirstClock_ + 3000.0) > 100.0) bad += " the song clock started at " + std::to_string(songFirstClock_) + " ms, not -3000;";
        for (int p = 0; p < 2; ++p) {
            const qb::Value* ps = fe.vm().global(qbkey::key(p ? "player2_status" : "player1_status"));
            const qb::Value* sh = ps && ps->st ? qs::Vm::param(*ps->st, qbkey::key("save_health")) : nullptr;
            const qb::Value* sn = ps && ps->st ? qs::Vm::param(*ps->st, qbkey::key("save_num_powerups")) : nullptr;
            const float endHealth = p ? end.p2.health : end.health;
            const int endCards = int(end.cards[size_t(p)].size());
            std::printf("  p%d: health at the end %.4f, save_health %.4f, the request's %.4f; cards at the end %d, save_num_powerups %d\n", p + 1,
                        double(endHealth), sh ? double(sh->number()) : -1.0, double(rq.saveHealth[p]), endCards, sn ? int(sn->number()) : -1);
            if (!sh || std::fabs(sh->number() - endHealth) > 1e-4f || std::fabs(rq.saveHealth[p] - endHealth) > 1e-4f)
                bad += " p" + std::to_string(p + 1) + "'s saved health differs;";
            if (!sn || int(sn->number()) != endCards) bad += " p" + std::to_string(p + 1) + "'s save_num_powerups differs;";
        }
        return bad.empty() ? true : fail("sudden death start:" + bad);
    }
    if (starts("check:drawntext:")) {  // check:drawntext:<prefix>: an element drawn in the last frame has text starting so
        const std::string want = rest("check:drawntext:");
        std::vector<const ui::Element*> stack{&fe.ui().root()};
        while (!stack.empty()) {
            const ui::Element* e = stack.back();
            stack.pop_back();
            for (const auto& c : e->children) stack.push_back(c.get());
            if (e->drawnIn && e->drawnIn == fe.ui().drawCount() && e->text.rfind(want, 0) == 0) return true;
        }
        return fail("no drawn text starts with \"" + want + "\"");
    }
    if (starts("log:tree:")) {  // log:tree:<id>: that element and everything under it, drawn or not (development aid)
        std::vector<std::pair<const ui::Element*, int>> stack;
        if (const ui::Element* e = fe.ui().find(qbkey::key(rest("log:tree:").c_str()))) stack.push_back({e, 0});
        while (!stack.empty()) {
            auto [e, d] = stack.back();
            stack.pop_back();
            std::printf("  tree: %*s%s %s hidden %d alpha %.2f rgba a %d rect (%.1f, %.1f)-(%.1f, %.1f) drawn %d \"%s\"\n", d * 2, "",
                        qbkey::name(e->type).c_str(), qbkey::name(e->id).c_str(), int(e->hidden), double(e->alpha), e->rgba[3],
                        double(e->bx0), double(e->by0), double(e->bx1), double(e->by1), int(e->drawnIn == fe.ui().drawCount()), e->text.substr(0, 30).c_str());
            for (auto it = e->children.rbegin(); it != e->children.rend(); ++it) stack.push_back({it->get(), d + 1});
        }
        return true;
    }
    if (what == "log:drawn" || starts("log:drawn:")) {
        logDrawn(fe, starts("log:drawn:") ? rest("log:drawn:") : std::string());
        return true;
    }
    if (what == "log:cs") {  // character select's page, icon and name (player 1)
        auto num = [&](const char* g) {
            const qb::Value* v = fe.vm().global(qbkey::key(g));
            return v ? double(v->number()) : -1.0;
        };
        const ui::Element* t = fe.ui().find(qbkey::key("cs_name_text_p1"));
        std::printf("  cs: jumped %g icon %g total %g name \"%s\"\n", num("g_cs_jumped_p1"), num("g_character_select_icon_index_p1"),
                    num("cs_total_guitarists_p1"), t ? t->text.c_str() : "(none)");
        return true;
    }
    if (starts("check:menusel:")) {  // check:menusel:<n>: the focused menu's item n is selected (menuitem:)
        int sel = -1;
        for (const ui::Element* e : fe.ui().focusedElements())
            if (!e->children.empty() && e->selected >= 0) sel = e->selected;
        return sel == std::atoi(rest("check:menusel:").c_str()) ? true : fail("the focused menu's item is " + std::to_string(sel) + ", not " + rest("check:menusel:"));
    }
    if (what == "log:focus") {  // the focused menu item's id and text (development aid)
        for (const ui::Element* e : fe.ui().focusedElements())
            std::printf("  focus: %s \"%s\"\n", qbkey::name(e->id).c_str(), e->text.c_str());
        return true;
    }
    if (starts("set:global:")) {  // set:global:<name>=<number>: a GH3 global set (a test's shortcut)
        const std::string kv = rest("set:global:");
        const size_t eq = kv.find('=');
        fe.vm().setGlobal(qbkey::key(kv.substr(0, eq).c_str()), qs::Vm::makeInt(std::atoi(kv.c_str() + eq + 1)));
        return true;
    }
    if (starts("check:sync:")) {
        // check:sync:<speed>: the last song ran at that speed and its first gem
        // reached the strike line in step with the clocks: the frame it did is
        // under two frames (x the speed) past the note, and the song clock
        // there is within 25 ms of the audio's own clock and 40 ms of the
        // wall clock since the first frame x the speed (GD06-100).
        const FrontEnd::SongSync& s = fe.songSync;
        const float want = float(std::atof(rest("check:sync:").c_str()));
        std::printf("  sync: speed %.3f, first gem %.0f ms: %.1f ms past it, wall clock x speed %+.1f ms, audio %+.1f ms\n", double(s.speed),
                    s.noteMs, s.lateMs, s.clockErrMs, s.audioErrMs);
        if (!s.measured) return fail("sync: no first gem measured");
        if (std::fabs(s.speed - want) > 0.01f) return fail("sync: speed " + std::to_string(s.speed));
        // The song timer follows the frames, not the wall clock (gameplay-guitar.md 1:
        // no resynchronisation), so the wall clock is shown only; the audio follows the timer.
        if (s.lateMs < 0 || s.lateMs > 40.0 * s.speed || std::fabs(s.audioErrMs) > 25) return fail("sync: out of step");
        return true;
    }
    if (starts("check:preview:")) {
        // check:preview:on: practice's section preview plays the song from the
        // highlighted section's marker (target_practice_songpreview_starttime)
        // at full speed, its stream past that time by no more than it has had
        // to play; check:preview:off: no preview plays, and none was left
        // playing as a song started (GD06-105).
        const FrontEnd::SongPreview& pv = fe.songPreview;
        const double target = qs::Vm::number(fe.vm().global(qbkey::key("target_practice_songpreview_starttime")), -1);
        const double pos = pv.positionMs ? pv.positionMs() : -1;
        std::printf("  preview: %s%s %s from %.0f ms (target %.0f), now %.0f ms, speed %.2f, %d starts%s\n", pv.active ? "active" : "off",
                    pv.playing ? " playing" : "", pv.prefix.c_str(), pv.startMs, target, pos, double(pv.speed), pv.starts,
                    pv.leaked ? ", LEAKED into a song" : "");
        if (pv.leaked) return fail("preview: still playing as a song started");
        if (rest("check:preview:") == "off") return pv.active ? fail("preview: still playing") : true;
        if (!pv.active || !pv.playing) return fail("preview: not playing");
        if (std::fabs(pv.startMs - target) > 1.0 || target <= 0) return fail("preview: not from the highlighted section's marker");
        if (std::fabs(pv.speed - 1.0f) > 0.001f) return fail("preview: not at full speed");
        if (pos < pv.startMs || pos > pv.startMs + 15000.0) return fail("preview: the stream is not where it started");
        return true;
    }
    if (starts("check:global:")) {  // check:global:<name>=<number>: a GH3 global's value
        const std::string kv = rest("check:global:");
        const size_t eq = kv.find('=');
        const qb::Value* v = fe.vm().global(qbkey::key(kv.substr(0, eq).c_str()));
        // A key value (game_mode = p1_career) compares by name, a number by value.
        if (v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr)) {
            std::printf("  global: %s = %s\n", kv.substr(0, eq).c_str(), qbkey::name(v->key).c_str());
            return v->key == qbkey::key(kv.substr(eq + 1).c_str()) ? true : fail("global " + kv);
        }
        const float got = v ? v->number() : -1;
        std::printf("  global: %s = %g\n", kv.substr(0, eq).c_str(), double(got));
        return got == std::atof(kv.c_str() + eq + 1) ? true : fail("global " + kv);
    }
    if (starts("shot:")) {  // shot:<name>: the next frame saved as <GD06_WALK_SHOTS>/<name>.bmp
        if (const char* dir = SDL_getenv("GD06_WALK_SHOTS")) Canvas::shotPath = std::string(dir) + "/" + rest("shot:") + ".bmp";
        return true;
    }
    if (what == "dialog:savedir") {  // GD06_DIALOG: the user-file dialogs answered with the walk's save folder
        SDL_setenv_unsafe("GD06_DIALOG", host.walkSaveDir().c_str(), 1);
        return true;
    }
    if (starts("check:enhanced:")) {
        const std::string kv = rest("check:enhanced:");
        const size_t eq = kv.find('=');
        const std::string v = host.walkEnhanced(kv.substr(0, eq));
        std::printf("  mouse: %s is %s\n", kv.substr(0, eq).c_str(), v.c_str());
        return v == kv.substr(eq + 1) ? true : fail("Enhanced " + kv.substr(0, eq) + " is " + v);
    }
    if (what == "check:whammy_is_e") {
        bool bound = false;
        for (const Input::Source& src : host.walkInput().bindings("keyboard")[size_t(Input::Control::Whammy)])
            bound = bound || (src.kind == Input::Source::Kind::Key && src.index == int(SDLK_E));
        std::ifstream f(host.walkSaveDir() + "controllers.json");
        std::stringstream ss;
        ss << f.rdbuf();
        bool saved = false;
        try {
            const Json root = Json::parse(ss.str());
            for (const Json& j : root["devices"]["keyboard"]["bindings"]["whammy"].a)
                saved = saved || (j["kind"].str() == "key" && int(j["index"].num()) == int(SDLK_E));
        } catch (const std::exception&) {
        }
        std::printf("  gamepads: Whammy %s, controllers.json %s\n", bound ? "on E" : "not on E", saved ? "has it" : "does not");
        return bound && saved ? true : fail("the rebinding of the keyboard's Whammy to E did not take or was not saved");
    }
    if (what == "guitar_attach") {  // a virtual Xbox 360 guitar (RedOctane 1430:4748; player 1 when plugged in first)
        adapter_ = unsigned(Input::attachVirtualPad("1430:4748:guitar"));
        return adapter_ ? true : fail("no virtual guitar");
    }
    if (what == "xpad_attach") {  // a virtual Xbox 360 pad (player 1 when plugged in first)
        adapter_ = unsigned(Input::attachVirtualPad("045e:028e"));
        return adapter_ ? true : fail("no virtual pad");
    }
    if (what == "pad_detach") {
        SDL_DetachVirtualJoystick(SDL_JoystickID(adapter_));
        return true;
    }
    if (what == "keyboard_p1") {  // the keyboard kept on player 1 with a pad plugged in
        host.walkInput().setPlayer("keyboard", 0);
        return true;
    }
    if (what == "keyboard_nostrum") {  // the Gamepads screen's Require Strum: Off for the keyboard
        host.walkInput().setRequireStrum("keyboard", false);
        return true;
    }
    if (what == "check:hud") {
        // The disc's HUD for this song: the element set setup_hud picks by
        // game_mode, each element_id once per player (create_once: player 1
        // alone), and hud_screen_elements' ids per player [C scripts setup_hud,
        // create_2d_hud_elements].
        const qs::Vm& vm = fe.vm();
        auto keyOfV = [](const qb::Value* v) { return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0u; };
        const uint32_t mode = keyOfV(vm.global(qbkey::key("game_mode")));
        const bool boss = qs::Vm::number(vm.global(qbkey::key("boss_battle")), 0) != 0;
        const char* set = "career_hud_2d_elements";
        if (mode == qbkey::key("p2_coop") || mode == qbkey::key("p2_quickplay")) set = "coop_career_hud_2d_elements";
        else if (mode == qbkey::key("p2_faceoff") || mode == qbkey::key("p2_pro_faceoff")) set = "faceoff_hud_2d_elements";
        else if (mode == qbkey::key("p2_battle") || boss) set = "battle_hud_2d_elements";
        const int players = int(qs::Vm::number(vm.global(qbkey::key("current_num_players")), 1));
        auto extend = [](uint32_t c, const std::string& suffix) {
            for (char ch : suffix) c = qbkey::detail::kTable[(c ^ uint8_t(qbkey::detail::lower(ch))) & 0xFF] ^ (c >> 8);
            return c;
        };
        std::vector<uint32_t> want;
        const qb::Value* hs = vm.global(qbkey::key(set));
        const qb::Value* els = hs && hs->st ? hs->st->find(qbkey::key("elements")) : nullptr;
        const qb::Value* scr = vm.global(qbkey::key("hud_screen_elements"));
        for (int pl = 1; pl <= players; ++pl) {
            const std::string pt = "p" + std::to_string(pl);
            if (els && els->arr)
                for (const qb::Value& e : els->arr->values) {
                    if (!e.st) continue;
                    const uint32_t id = keyOfV(e.st->find(qbkey::key("element_id")));
                    if (!id || (pl > 1 && (qs::Vm::flag(*e.st, qbkey::key("create_once")) || e.st->find(qbkey::key("create_once"))))) continue;
                    want.push_back(extend(id, pt));
                }
            if (scr && scr->arr)
                for (const qb::Value& e : scr->arr->values)
                    if (e.st)
                        if (const uint32_t id = keyOfV(e.st->find(qbkey::key("id")))) want.push_back(extend(id, pt));
        }
        bool probed = false;
        const std::vector<WalkHost::HudElement> seen = host.walkHudElements(probed);
        std::printf("  hud: %s, %d player(s), %s: %zu elements expected\n", qbkey::name(mode).c_str(), players, set, want.size());
        if (!probed) return fail("check:hud: no HUD probe in this build (WalkHost::walkHudElements; " + std::to_string(want.size()) + " elements expected from " + set + ")");
        int missing = 0, undrawn = 0, invisible = 0;
        std::string list;
        for (uint32_t id : want) {
            const auto it = std::find_if(seen.begin(), seen.end(), [&](const WalkHost::HudElement& h) { return h.id == id; });
            if (it == seen.end()) ++missing, list += " " + qbkey::name(id) + " (missing)";
            else if (!it->drawn && it->invisible) ++invisible;
            else if (!it->drawn) ++undrawn, list += " " + qbkey::name(id) + " (never drawn)";
        }
        std::printf("  hud: %zu expected, %d missing, %d never drawn (%d kept invisible by their own alpha / hide)%s\n", want.size(), missing,
                    undrawn, invisible, list.c_str());
        return missing + undrawn == 0 ? true : fail("the HUD is incomplete: " + std::to_string(missing) + " missing, " + std::to_string(undrawn) + " never drawn");
    }
    if (what == "check:keyplay") {
        std::printf("  keyboard: %d notes pressed, %d hit; sustains held %d frames (%d with the Whammy key), whammy %.2f with it, %.2f without\n",
                    keyNotes, keyHits, keyHoldFrames, keyWhammyFrames, double(keyWhammy), double(keyRest));
        if (keyNotes < 10) return fail("the keyboard pressed only " + std::to_string(keyNotes) + " notes");
        if (keyHits * 10 < keyNotes * 9) return fail("the fret keys alone (Require Strum off) hit " + std::to_string(keyHits) + " of " +
                                                     std::to_string(keyNotes) + " notes");
        if (keyHoldFrames == 0) return fail("no sustain was held");
        if (keyWhammyFrames < 10 || keyWhammy < 0.99f || keyRest > 0.01f) return fail("the Whammy key does not move the whammy on a held sustain");
        return true;
    }
    if (what == "check:battlekeys") {
        const int notesAfter = keyNotes - keyNotesAtRecover, hitsAfter = keyHits - keyHitsAtRecover;
        std::printf("  battle on the keys: %d notes pressed, %d hit; power-ups got %d, fired %d; attacks received %d; frets dead %d frames, "
                    "%d recoveries, dead at the end %s; since the last recovery %d of %d notes hit; Whammy attack %d frames, its bar drawn %llu\n",
                    keyNotes, keyHits, keyCards, keyFired, keyReceived, keyDeadFrames, keyRecoveries, keyDeadNow ? "yes" : "no", hitsAfter,
                    notesAfter, keyWhammyAttackFrames, keyWhammyBars);
        if (keyCards < 1) return fail("the player got no power-up from the battle phrases");
        if (keyFired < 1) return fail("the player fired no power-up");
        if (keyReceived < 1) return fail("the boss fired no attack at the player");
        if (keyDeadFrames > 0 && keyRecoveries < 1) return fail("an attack's dead frets never came back");
        if (keyWhammyAttackFrames > 0 && keyWhammyBars == 0) return fail("a Whammy attack without its whammy bar prompt");
        if (notesAfter < 10 || hitsAfter * 10 < notesAfter * 8)
            return fail("after the attacks the frets hit " + std::to_string(hitsAfter) + " of " + std::to_string(notesAfter) + " notes");
        return true;
    }
    if (what == "keyboard_p2") {  // the keyboard given player 2 (the Gamepads screen's Bind to)
        host.walkInput().setPlayer("keyboard", 1);
        return true;
    }
    if (what == "adapter_attach") {
        adapter_ = unsigned(Input::attachVirtualPad("0079:0006:dpadaxis=-32768"));
        sideBase_ = presses_[size_t(Action::Left)] + presses_[size_t(Action::Right)];
        rightBase_ = presses_[size_t(Action::Right)];
        return adapter_ ? true : fail("no virtual adapter");
    }
    if (what == "check:no_sideways") {
        const int n = presses_[size_t(Action::Left)] + presses_[size_t(Action::Right)] - sideBase_;
        std::printf("  stickyaxis: %d left / right presses at rest\n", n);
        return n == 0 ? true : fail("the resting adapter pressed left / right by itself");
    }
    if (what == "adapter_move") {
        if (SDL_Joystick* j = SDL_GetJoystickFromID(SDL_JoystickID(adapter_))) SDL_SetJoystickVirtualAxis(j, 6, 0);
        return true;
    }
    if (what == "check:one_right") {
        const int r = presses_[size_t(Action::Right)] - rightBase_;
        std::printf("  stickyaxis: %d right press(es) once moved\n", r);
        if (SDL_Joystick* j = SDL_GetJoystickFromID(SDL_JoystickID(adapter_))) SDL_SetJoystickVirtualAxis(j, 6, -32768);
        return r == 1 ? true : fail("the moved adapter did not press right once");
    }
    if (starts("check:lefty:")) {  // check:lefty:<0|1>: player 1's input lefty flip now (W12F-34)
        const bool want = rest("check:lefty:") == "1", got = host.walkInput().lefty(0);
        std::printf("  lefty: player 1's input flip %s (want %s)\n", got ? "on" : "off", want ? "on" : "off");
        return got == want ? true : fail(std::string("player 1's input lefty flip is ") + (got ? "on" : "off"));
    }
    if (what == "lefty_press" || what == "lefty_release") {  // the virtual pad's A (SDL_GAMEPAD_BUTTON_SOUTH)
        if (what == "lefty_press") greenBase_ = presses_[size_t(Action::Fret0)], orangeBase_ = presses_[size_t(Action::Fret4)];
        SDL_Joystick* j = SDL_GetJoystickFromID(SDL_JoystickID(adapter_));
        if (!j) return fail("no virtual pad to press");
        SDL_SetJoystickVirtualButton(j, SDL_GAMEPAD_BUTTON_SOUTH, what == "lefty_press");
        return true;
    }
    if (what == "check:lefty_frets") {  // the lefty pad's A pressed a green fret, no orange one
        const int green = presses_[size_t(Action::Fret0)] - greenBase_, orange = presses_[size_t(Action::Fret4)] - orangeBase_;
        std::printf("  lefty: the pad's A pressed green %d, orange %d\n", green, orange);
        return green >= 1 && orange == 0 ? true : fail("under Lefty Flip the pad's A is not the green fret (lefty_joypad_guitar)");
    }
    return fail("unknown act " + what);
}

namespace {

std::string valueText(const qb::Value& v) {
    switch (v.type) {
    case qb::Type::Int: return std::to_string(v.i);
    case qb::Type::Float: {
        char b[32];
        std::snprintf(b, sizeof b, "%g", double(v.f[0]));
        return b;
    }
    case qb::Type::Key:
    case qb::Type::KeyPtr: return qbkey::name(v.key);
    case qb::Type::String:
    case qb::Type::WString: return "'" + v.str + "'";
    case qb::Type::Array: return "[" + std::to_string(v.arr ? v.arr->values.size() : 0) + " items]";
    case qb::Type::Struct: return "{struct}";
    default: return qb::typeName(v.type);
    }
}

}  // namespace

bool Walk::nativeTest(FrontEnd& fe) {
    qs::Vm& vm = fe.vm();
    using qs::Vm;
    auto K = [](const char* n) { return qbkey::key(n); };
    int differs = 0, calls = 0;
    // One call: `name params`, in a run with a frame of its own (the
    // script's parameters the native adds to). `want`: the spec's rule on
    // the answer / result, checked by `ok` ("" = boot.md gives none).
    struct Res {
        bool answer = false, registered = false;
        qb::Struct out;
    };
    auto call = [&](const char* name, qb::Struct params = {}) {
        Res r;
        qs::ScriptRun run;
        run.name = K("nativetest");
        qs::Frame f;
        f.locals = std::make_shared<qb::Struct>();
        run.frames.push_back(f);
        r.registered = vm.hasNative(K(name));
        if (r.registered) r.answer = vm.callNative(K(name), run, params);
        r.out = *run.frames.back().locals;
        ++calls;
        return r;
    };
    auto show = [&](const char* name, const Res& r, const std::string& want, bool ok) {
        std::string res;
        for (const qb::Item& it : r.out.items) res += " " + qbkey::name(it.name) + "=" + valueText(it.value);
        const char* verdict = want.empty() ? "no rule" : ok ? "ok" : "DIFFERS";
        if (!want.empty() && !ok) ++differs;
        std::printf("native %-36s %s; answer %s;%s%s  [spec: %s] %s\n", name, r.registered ? "registered" : "NOT REGISTERED", r.answer ? "true" : "false",
                    res.empty() ? "" : " result", res.c_str(), want.empty() ? "-" : want.c_str(), verdict);
    };
    auto field = [](const Res& r, const char* n) { return Vm::param(r.out, qbkey::key(n)); };
    auto keyIs = [&](const Res& r, const char* n, const char* v) {
        const qb::Value* x = field(r, n);
        return x && (x->type == qb::Type::Key || x->type == qb::Type::KeyPtr) && x->key == K(v);
    };
    auto isInt = [&](const Res& r, const char* n) {
        const qb::Value* x = field(r, n);
        return x && x->type == qb::Type::Int;
    };
    auto str = [](const char* s) { return Vm::makeString(s); };
    auto with = [](std::initializer_list<std::pair<const char*, qb::Value>> kv) {
        qb::Struct p;
        for (const auto& [k, v] : kv) {
            if (k[0] == '_') p.items.push_back({0, v});  // an unnamed item
            else Vm::set(p, qbkey::key(k), v);
        }
        return p;
    };
    auto flagKey = [&](const char* n) { return Vm::makeKey(K(n)); };
    std::printf("nativetest: boot.md 4.7's natives, called from flow state %s\n", fe.flowState().c_str());
    Res r;
    r = call("IsPS3"), show("IsPS3", r, "false", !r.answer);
    r = call("IsXenon"), show("IsXenon", r, "true", r.answer);
    r = call("GetPlatform"), show("GetPlatform", r, "platform = Xenon", keyIs(r, "platform", "Xenon"));
    r = call("GetTerritory"), show("GetTerritory", r, "", true);
    r = call("CD"), show("CD", r, "true (retail disc)", r.answer);
    r = call("NotCD"), show("NotCD", r, "false (retail disc)", !r.answer);
    for (const char* l : {"English", "French", "German", "Italian", "Spanish"}) r = call(l), show(l, r, "", true);
    r = call("DisplayLoadingScreen", with({{"_", str("boot_legal")}, {"spin_texture", str("load_wheel")}, {"spin_x", Vm::makeInt(400)},
                                          {"spin_y", Vm::makeInt(500)}, {"_", flagKey("localized")}}));
    const bool shown = fe.ui().loadingScreenUp();
    show("DisplayLoadingScreen", r, "the image shown", shown);
    r = call("HideLoadingScreen"), show("HideLoadingScreen", r, "the image hidden", !fe.ui().loadingScreenUp());
    r = call("GetTrueStartTime"), show("GetTrueStartTime", r, "starttime (ms)", isInt(r, "starttime"));
    {
        const qb::Value st = field(r, "starttime") ? *field(r, "starttime") : Vm::makeInt(0);
        SDL_Delay(50);
        r = call("GetTrueElapsedTime", with({{"starttime", st}}));
        const qb::Value* e = field(r, "elapsedtime");
        show("GetTrueElapsedTime (50 ms later)", r, "elapsedtime >= 50 ms", e && e->type == qb::Type::Int && e->i >= 50);
    }
    for (const char* n : {"MemInitHeap", "MemPushContext", "MemPopContext", "PushMemProfile", "PopMemProfile", "GotExtraMemory", "InitCOIM",
                          "MemCardSystemInitialize", "InitAnimCompressTable", "InitAnimSystem", "InitLightManager", "LightShow_Init",
                          "LightShow_SetProcessors", "AllocateDataBuffer", "EngineConfig", "InitAtoms", "SetProgressionMaxDifficulty",
                          "SetScenePermanent", "CreatePakManMap", "AddEditableList", "SetFontProperties", "SetFontNonProportionalNumbers",
                          "EnableRemoveSoundEntry", "SoundBussLock", "SoundBussUnlock", "SetShadowRenderingFlags", "SetShadowMapParams",
                          "SetShadowProjectionTexture", "SetScreen", "ReAcquireControllers", "CheckForSignin", "RefreshSigninStatus",
                          "RefreshXUserSigninInfo", "ClearXUserSigninInfo", "NetSessionFunc", "StartGameProfileSettingsRead",
                          "GameProfileSettingsFinished", "UnPauseGame", "ToggleMetrics", "LaunchViewer", "StartKeyboardHandler", "Printf",
                          "ScriptAssert", "EnableUserMusic"})
        r = call(n), show(n, r, "", true);
    r = call("LoadPak", with({{"_", str("pak/cutscene_infos/cutscene_infos.pak")}})), show("LoadPak cutscene_infos", r, "", true);
    r = call("ParseNodeArray", with({{"zone_name", flagKey("global")}, {"array_name", flagKey("global_nodearray")}, {"_", flagKey("queue")}}));
    show("ParseNodeArray", r, "", true);
    r = call("IsFmodEnabled"), show("IsFmodEnabled", r, "true (sound on)", r.answer);
    r = call("LoadFSB", with({{"filename", str("streams/streamall")}, {"numstreams", Vm::makeInt(4)}, {"_", flagKey("nowait")}}));
    show("LoadFSB", r, "result fsb_index", field(r, "fsb_index") != nullptr);
    r = call("SetSoundBussParams", with({{"_", Vm::makeKey(0)}})), show("SetSoundBussParams", r, "", true);
    r = call("IsUserMusicPlaying"), show("IsUserMusicPlaying", r, "", true);
    r = call("GetDisplaySettings");
    show("GetDisplaySettings", r, "widescreen = true / false", keyIs(r, "widescreen", "true") || keyIs(r, "widescreen", "false"));
    r = call("IsMoviePlaying", with({{"textureslot", Vm::makeInt(0)}})), show("IsMoviePlaying textureslot 0", r, "false (none plays)", !r.answer);
    r = call("PlayMovie", with({{"movie", str("atvi")}, {"textureslot", Vm::makeInt(0)}, {"texturepri", Vm::makeInt(1000)}, {"_", flagKey("no_looping")},
                                {"_", flagKey("no_hold")}}));
    show("PlayMovie atvi (walks: not played)", r, "", true);
    r = call("KillMovie", with({{"textureslot", Vm::makeInt(0)}})), show("KillMovie textureslot 0", r, "", true);
    r = call("GetButtonsPressed"), show("GetButtonsPressed", r, "makes, device_num (0: no new press)", isInt(r, "makes") && isInt(r, "device_num"));
    r = call("GetButtonsPressed", with({{"_", flagKey("startanda")}}));
    show("GetButtonsPressed startanda", r, "makes, device_num", isInt(r, "makes") && isInt(r, "device_num"));
    r = call("GuitarControllerMake", with({{"_", flagKey("start")}, {"_", Vm::makeInt(0)}}));
    show("GuitarControllerMake start 0", r, "false (no press this frame)", r.registered && !r.answer);
    r = call("IsStandardGuitarControllerPluggedIn"), show("IsStandardGuitarControllerPluggedIn", r, "false (no unsupported guitar)", !r.answer);
    r = call("GetEnterButtonAssignment");
    show("GetEnterButtonAssignment", r, "assignment = x or circle", keyIs(r, "assignment", "x") || keyIs(r, "assignment", "circle"));
    r = call("CreateScreenElement", with({{"type", flagKey("containerelement")}, {"parent", flagKey("root_window")}, {"id", flagKey("nativetest_box")}}));
    show("CreateScreenElement", r, "the element made", fe.ui().find(K("nativetest_box")) != nullptr);
    r = call("LaunchEvent", with({{"type", flagKey("focus")}, {"target", flagKey("nativetest_box")}})), show("LaunchEvent", r, "", true);
    r = call("DestroyScreenElement", with({{"id", flagKey("nativetest_box")}}));
    show("DestroyScreenElement", r, "the element gone", fe.ui().find(K("nativetest_box")) == nullptr);
    {
        int lo = 1 << 30, hi = -(1 << 30), counts[12] = {};
        bool ints = true;
        for (int k = 0; k < 10000; ++k) {
            r = call("GetRandomValue", with({{"name", flagKey("r")}, {"_", flagKey("integer")}, {"a", Vm::makeInt(0)}, {"b", Vm::makeInt(9)}}));
            const qb::Value* v = field(r, "r");
            if (!v || v->type != qb::Type::Int) {
                ints = false;
                break;
            }
            lo = std::min(lo, v->i), hi = std::max(hi, v->i);
            if (v->i >= 0 && v->i <= 11) ++counts[v->i];
        }
        calls -= 9999;
        std::string hist;
        for (int k = 0; k <= 9; ++k) hist += " " + std::to_string(counts[k]);
        // Both ends as likely as the middle (boot.md 4.7): each within 15 % of the mean count.
        bool even = lo == 0 && hi == 9;
        for (int k = 0; k <= 9; ++k) even = even && std::abs(counts[k] - 1000) < 150;
        std::printf("native GetRandomValue a=0 b=9 integer x10000: %d..%d, counts 0..9:%s  [spec: a + floor(u (b-a+1) / 65536), 0 and 9 included, equal weight] %s\n",
                    lo, hi, hist.c_str(), even ? "ok" : "DIFFERS");
        if (!ints || !even) ++differs;
        r = call("GetRandomValue", with({{"name", flagKey("r")}, {"_", flagKey("integer")}, {"a", Vm::makeInt(9)}, {"b", Vm::makeInt(0)}}));
        const qb::Value* sw = field(r, "r");
        show("GetRandomValue integer a=9 b=0 (swapped)", r, "an integer in 0..9", sw && sw->type == qb::Type::Int && sw->i >= 0 && sw->i <= 9);
        float flo = 1e9f, fhi = -1e9f;
        bool floats = true;
        for (int k = 0; k < 2000; ++k) {
            r = call("GetRandomValue", with({{"name", flagKey("f")}, {"a", Vm::makeFloat(0.1f)}, {"b", Vm::makeFloat(0.3f)}}));
            const qb::Value* v = field(r, "f");
            if (!v || v->type != qb::Type::Float) {
                floats = false;
                break;
            }
            flo = std::min(flo, v->f[0]), fhi = std::max(fhi, v->f[0]);
        }
        calls -= 1999;
        const bool fok = floats && flo >= 0.1f && fhi <= 0.3f + 1e-6f && fhi > 0.29f && flo < 0.11f;
        std::printf("native GetRandomValue a=0.1 b=0.3 (float) x2000: %.4f..%.4f  [spec: a + (b-a) k / 999, k = floor(u 1000 / 65536)] %s\n",
                    double(flo), double(fhi), fok ? "ok" : "DIFFERS");
        if (!fok) ++differs;
    }
    {
        qb::Value a;
        a.type = qb::Type::Array;
        a.arr = std::make_shared<qb::Array>();
        for (int k = 0; k < 3; ++k) a.arr->values.push_back(Vm::makeInt(k));
        r = call("GetArraySize", with({{"_", a}})), show("GetArraySize [0 1 2]", r, "array_size = 3", isInt(r, "array_size") && field(r, "array_size")->i == 3);
    }
    r = call("StructureContains", with({{"structure", flagKey("bootup_sequence_fs")}, {"_", flagKey("Create")}}));
    show("StructureContains bootup_sequence_fs Create", r, "", true);
    r = call("GotParam", with({{"_", flagKey("x")}})), show("GotParam x", r, "", true);
    r = call("AddParams", with({{"nativetest_p", Vm::makeInt(7)}})), show("AddParams nativetest_p = 7", r, "", true);
    r = call("FormatText", with({{"textname", flagKey("t")}, {"_", str("p%i")}, {"i", Vm::makeInt(1)}}));
    show("FormatText 'p%i' i = 1", r, "", true);
    r = call("ScriptExists", with({{"_", flagKey("guitar_startup")}})), show("ScriptExists guitar_startup", r, "", true);
    r = call("Change", with({{"nativetest_global", Vm::makeInt(5)}}));
    {
        const qb::Value* g = vm.global(K("nativetest_global"));
        show("Change nativetest_global = 5", r, "the global set", g && g->number() == 5);
    }
    {
        // SetSpawnInstanceLimits (Menu_Music_On's first line, running on this screen): another start does nothing.
        int before = 0, after = 0;
        for (auto& run : vm.runs()) before += run->name == K("Menu_Music_On") && !run->finished;
        const uint32_t id = vm.spawn(K("Menu_Music_On"), qb::Struct{});
        for (auto& run : vm.runs()) after += run->name == K("Menu_Music_On") && !run->finished;
        std::printf("native SpawnScriptNow Menu_Music_On (running %d): spawn id %u, running %d  [spec: SetSpawnInstanceLimits max = 1 ignore_spawn_request: a second start does nothing] %s\n",
                    before, id, after, before >= 1 && after == before ? "ok" : "DIFFERS");
        if (!(before >= 1 && after == before)) ++differs;
        ++calls;
    }
    for (const char* n : {"SpawnScriptNow", "SpawnScriptLater", "KillSpawnedScript", "Wait", "SetSlomo", "SetSpawnInstanceLimits", "Init2DParticles"})
        std::printf("native %-36s %s\n", n, vm.hasNative(K(n)) ? "registered" : "NOT REGISTERED");
    std::printf("nativetest: %d calls, %d differ from boot.md 4.7\n", calls, differs);
    return differs == 0;
}

int Walk::finish(FrontEnd& fe) const {
    std::string path;
    for (const std::string& s : log_) path += (path.empty() ? "" : " > ") + s;
    // Every sound effect reached the device (0.1.12: none did, the menus were silent).
    const Sfx::Stats& sx = fe.sfx.stats();
    std::printf("sound effects: %llu played, %llu lost\n", (unsigned long long)sx.plays, (unsigned long long)sx.lost);
    if (!failed_ && done() && sx.lost) {
        std::printf("walktest %s: FAILED (sound effects lost on the device); reached: %s\n", name_.c_str(), path.c_str());
        return 1;
    }
    if (expectQuit_) {  // escquit: the quit is the walk's end (the last Back)
        const bool ok = !failed_ && quitSeen_ && step_ + 1 >= steps_.size() && key_ >= steps_.back().keys.size();
        std::printf("walktest %s: %s; reached: %s\n", name_.c_str(), ok ? "passed (Back x3 quit)" : "FAILED (no quit on the third Back)", path.c_str());
        return ok ? 0 : 1;
    }
    if (failed_ || !done()) {
        std::printf("walktest %s: FAILED (%s); reached: %s\n", name_.c_str(),
                    failure_.empty() ? "did not finish in time" : failure_.c_str(), path.c_str());
        return 1;
    }
    if (mouseEnum_) {
        std::printf("mouseall: %d flow states started, %d with a focused menu or help-bar pills; items %d (%d on screen, %d focused by the mouse), "
                    "pills %d (%d found by the mouse); %zu failures\n",
                    mouseStates_, mouseStatesWith_, mouseItems_, mouseItems_ - mouseItemsOff_, mouseItemsOk_, mousePills_, mousePillsOk_,
                    mouseFails_.size());
        for (const std::string& f : mouseFails_) std::printf("  mouseall: FAILED %s\n", f.c_str());
        if (!mouseFails_.empty()) {
            std::printf("walktest %s: FAILED (%zu menu items / pills the mouse does not reach); reached: %s\n", name_.c_str(), mouseFails_.size(),
                        path.c_str());
            return 1;
        }
    }
    if (uitest_) {
        std::printf("uitest: %zu flow states started, %d built no element:", states_.size(), empty_);
        for (const std::string& n : emptyStates_) std::printf(" %s", n.c_str());
        std::printf("\nuitest: every screen was started through the flow manager\n");
        std::printf("uitest: the song won's exploding You Rock!: %s\n", physResult_.empty() ? "not reached" : physResult_.c_str());
        // Every element type a disc script creates (CreateScreenElement's
        // Type, read from the bytecode), drawn or not: the screens no walk
        // reaches count too.
        std::map<uint32_t, std::vector<uint32_t>> made;
        int dynamicTypes = 0;
        std::string dynamicIn;
        // Who names what: every script's names and every global's keys (flow
        // states' Create = $script, event handlers), debugger_names (a list
        // of every name) left out. A script nothing names, or named only by
        // such scripts, is treated as unreachable [I: the C may call a script
        // by name, so these are listed, not hidden]: on this disc the THPS
        // leftovers PlaySubtitledMovie -> SubtitleMovie (movieelement) and
        // controlpadmotion_debug_create (element3d).
        std::set<uint32_t> named;
        std::map<uint32_t, std::set<uint32_t>> namers;  // script -> the scripts naming it
        std::set<uint32_t> allScripts;
        const uint32_t kDebuggerNames = qbkey::key("debugger_names");
        std::function<void(const qb::Value&)> keysOf = [&](const qb::Value& v) {
            if (v.type == qb::Type::Key || v.type == qb::Type::KeyPtr) named.insert(v.key);
            if (v.st)
                for (const qb::Item& it : v.st->items) named.insert(it.name), keysOf(it.value);
            if (v.arr)
                for (const qb::Value& a : v.arr->values) keysOf(a);
        };
        for (const auto& name : fe.vm().globals().names()) {
            const qb::Value* v = fe.vm().globals().find(name);
            if (!v) continue;
            if (v->type != qb::Type::Script || !v->script) {
                if (name != kDebuggerNames) keysOf(*v);
                continue;
            }
            allScripts.insert(name);
            for (const qs::Token& t : qs::tokenize(v->script->code.data(), v->script->code.size())) {
                if (t.op == qs::kName && t.u != name) namers[t.u].insert(name);
                if (t.st) {
                    qb::Value sv;
                    sv.type = qb::Type::Struct, sv.st = t.st;
                    keysOf(sv);
                }
            }
        }
        // Unreachable: no global names it and every script naming it is unreachable.
        std::set<uint32_t> dead;
        for (bool grew = true; grew;) {
            grew = false;
            for (uint32_t sc : allScripts) {
                if (dead.count(sc) || named.count(sc)) continue;
                const auto it = namers.find(sc);
                bool allDead = true;
                if (it != namers.end())
                    for (uint32_t by : it->second) allDead = allDead && dead.count(by);
                if (allDead) dead.insert(sc), grew = true;
            }
        }
        for (const auto& name : fe.vm().globals().names()) {
            const qb::Value* v = fe.vm().globals().find(name);
            if (!v || v->type != qb::Type::Script || !v->script) continue;
            const auto toks = qs::tokenize(v->script->code.data(), v->script->code.size());
            for (size_t i = 0; i < toks.size(); ++i) {
                if (toks[i].op != qs::kName || toks[i].u != qbkey::key("CreateScreenElement")) continue;
                bool found = false;
                for (size_t j = i + 1, depth = 0; j < toks.size() && !found; ++j) {
                    const qs::Token& t = toks[j];
                    if (t.op == qs::kStartStruct) ++depth;
                    else if (t.op == qs::kEndStruct && depth) --depth;
                    else if ((t.op == qs::kEndOfLine || t.op == qs::kEndOfLineNumber) && depth == 0) break;
                    else if (t.op == qs::kInlineStruct || t.op == qs::kInlineStruct2) {
                        if (const qb::Value* ty = t.st ? t.st->find(qbkey::key("type")) : nullptr)
                            made[ty->key].push_back(name), found = true;
                    } else if (t.op == qs::kName && t.u == qbkey::key("type") && j + 2 < toks.size() && toks[j + 1].op == qs::kEquals) {
                        if (toks[j + 2].op == qs::kName) made[toks[j + 2].u].push_back(name);
                        else ++dynamicTypes, dynamicIn += " " + qbkey::name(name);  // a type from a parameter
                        found = true;
                    }
                }
            }
        }
        int notDrawn = 0;
        std::string list;
        for (const auto& [type, scripts] : made) {
            const bool ok = ui::UiSystem::drawsType(type);
            const bool reachable = std::any_of(scripts.begin(), scripts.end(), [&](uint32_t sc) { return !dead.count(sc); });
            notDrawn += !ok && reachable;
            list += " " + qbkey::name(type);
            if (!ok) list += reachable ? " (NOT DRAWN, e.g. " + qbkey::name(scripts.front()) + ")" : " (not drawn; only in scripts nothing names: " + qbkey::name(scripts.front()) + ")";
        }
        std::printf("uitest: the disc's scripts create %zu element types (%d from a parameter:%s):%s\n", made.size(), dynamicTypes, dynamicIn.c_str(), list.c_str());
        // Gate 6: no element type the UI cannot draw, no font missing from the disc.
        uint64_t unsupported = 0, fontTexts = 0;
        std::string types, fonts;
        for (const auto& [t, n] : fe.ui().unsupportedTypes())
            unsupported += n, types += " " + qbkey::name(t) + " x" + std::to_string(n);
        for (const auto& [f, n] : fe.ui().missingFontKeys()) fontTexts += n, fonts += " " + qbkey::name(f);
        std::printf("uitest: unsupported elements: %llu (%zu types)%s\n", (unsigned long long)unsupported, fe.ui().unsupportedTypes().size(),
                    types.c_str());
        std::printf("uitest: missing fonts: %zu%s%s\n", fe.ui().missingFontKeys().size(), fonts.c_str(),
                    fontTexts ? (" (" + std::to_string(fontTexts) + " text draws with the stand-in)").c_str() : "");
        if (!failure_.empty()) std::printf("uitest: FAILED: %s\n", failure_.c_str());
        return unsupported || notDrawn || !failure_.empty() || !fe.ui().missingFontKeys().empty() ? 1 : 0;
    }
    // Gate 6 on every walk: no element the UI cannot draw on any screen it reached.
    if (!fe.ui().unsupportedTypes().empty()) {
        std::string types;
        for (const auto& [t, n] : fe.ui().unsupportedTypes()) types += " " + qbkey::name(t) + " x" + std::to_string(n);
        std::printf("walktest %s: FAILED (element types not drawn:%s); reached: %s\n", name_.c_str(), types.c_str(), path.c_str());
        return 1;
    }
    // Every loading screen stayed up 2 s (GD06-040).
    const double shown = fe.vm().minLoadingShownMs();
    if (shown >= 0) std::printf("walk: loading screens up at least %.0f ms\n", shown);
    if (shown >= 0 && shown < qs::Vm::kLoadingHoldMs - 50) {
        std::printf("walktest %s: FAILED (a loading screen passed in %.0f ms); reached: %s\n", name_.c_str(), shown, path.c_str());
        return 1;
    }
    // Quick play and career put the loading screen up before every song (create_loading_screen) [C scripts].
    if (songsWithoutLoading_ > 0) std::printf("walk: %d song(s) started without a loading screen\n", songsWithoutLoading_);
    if (songsWithoutLoading_ > 0 && (name_ == "quickplay" || name_ == "career" || name_ == "career_quickplay")) {
        std::printf("walktest %s: FAILED (a song started without its loading screen); reached: %s\n", name_.c_str(), path.c_str());
        return 1;
    }
    std::printf("walktest %s: passed (%s); songs started %d, ended %d\n", name_.c_str(), path.c_str(), songsStarted, songsEnded);
    return 0;
}
