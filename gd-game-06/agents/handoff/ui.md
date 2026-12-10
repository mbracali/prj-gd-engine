# UI / walks handoff (gd06)

Lane: ui/ (not song_screen.*), tests/walk.*, uitest, scripttest, enhancedtest.

## Gate 8 walks (tests/walk.cpp; only file uncommitted)
- career_gate: new band on Easy; dreampolice and alltheyoungdudes played whole with autoplay
  (GD06_END_AT=-1); each scores 5 stars and pays 300 cash (band1_info_p1_career.cash 300, then 600);
  the Aerosmith confirmation is offered (BRING ON AEROSMITH / LEAVE); songs 3 and 4 unlock, the encore stays locked; LEAVE, then setlist.
- career_gate_reopen: run with the same XDG and GD06_WALK_KEEP_SAVE=1. The band is listed, there is no character select,
  and stars, unlocks, aerosmith_unlocked and cash 600 are kept. PASSED.
- online: Xbox LIVE is greyed and not focusable (GD06-101); online_signin_fs is started directly (flow: act),
  shows the port's "Online play is not available" popup, and CANCEL goes back to the main menu. PASSED.
- coop: extended to the song, then win, top rockers and setlist. PASSED.
- battle: extended to the song, sudden death, the KO and the results. PASSED.
- Already passing: quickplay, faceoff, proface, practice, tutorial (guitar attached), battle_sd.
- New acts: flow:<state>, check:tag:<tag>.<f>>=<n>, watch:sudden_death, check:sudden_death_shown/_start.

## How to run (one instance; free -g >= 8; build -j4 under memguard)
- scratchpad/ux/run.sh <log> --walktest <walk>   (fresh XDG each run)
- career: rm -rf scratchpad/ux/xdg-keep; TMO=1500 runkeep.sh c --walktest career_gate;
  then GD06_WALK_KEEP_SAVE=1 runkeep.sh r --walktest career_gate_reopen  (about 12 min in all)

## Open (other lanes)
- vm.cpp ~556 (dev1): String '' != WString '' (types differ, so not equal). A fresh save goes to
  career_choose_band_fs, not career_enter_band_name_fs (main_menu_get_any_band_names_exist, modes.md 3).
- Career after LEAVE: results go straight to the setlist with no cash screen for song 2 (cash is paid).
  Check career_find_newspaper_successor; the walk step is optional for now.
- Spec conflict: modes.md 7 says Xbox LIVE is selectable and leads to sign-in; the port greys it (GD06-101).
- song_screen.cpp ~612 (dev2): static endAt/failAt keep the first song's walk end (sudden-death song included).
- app.cpp ~1821 (dev2): battle_sd needs bots that hold their cards for a real save_num_powerups check (now 0).
- GuitarEvent_SongWon saves <current_powerups_pN> (a local arg): check that it falls back to the global (dev1).
- uitest: 10 flow states build no element (pass-through states).
