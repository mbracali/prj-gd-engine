# gd06 modes (Guitar Hero: Aerosmith, Xbox 360)

Every mode reachable from the main menu: how it starts, how it is set up,
how it ends. Written for Gate 8, one walk per mode. The screen-by-screen
flow (flow states, actions, next states) is in `screens.md` section 2;
this file gives the rules behind it. The disc evidence (script lines) is
in `research/MODES_EVIDENCE.md`.

## 1. Main menu

- Items, top to bottom: CAREER, QUICKPLAY, MULTIPLAYER, TRAINING,
  Xbox LIVE, OPTIONS. DEBUG MENU is added only when
  `enable_button_cheats` = 1; the disc has 0, so it is not shown.
- Demo build only (`is_demo_mode` = 1; the disc has 0): TRAINING and
  Xbox LIVE are drawn grey (128, 128, 128) and cannot be focused.
- On entry the menu resets: 1 player, `battle_sudden_death` 0,
  `end_credits` 0, both players' character `axel`, setlist cursor on
  tier 1 song 1 of the setlist tab.
- Each item sets the mode before moving on:

| Item | `game_mode` | Players | Next |
| --- | --- | --- | --- |
| CAREER | `p1_career` | 1 | band name entry (no band named yet) or band choice |
| QUICKPLAY | `p1_quickplay` | 1 | `quickplay_select_difficulty_fs` |
| MULTIPLAYER | `p2_faceoff` (changed on the mode screen) | 2 | `mp_select_controller_fs` |
| TRAINING | `training` | 1 | `practice_select_mode_fs` |
| Xbox LIVE | unchanged | - | `online_signin_fs` |
| OPTIONS | unchanged | - | `options_select_option_fs` |

- Every item sets both players' part to guitar.

## 2. Song list and unlocks (shared by all modes)

- Career uses the career list `GH3_Career_Songs` (prefix `career`, 6
  tiers). Quickplay, co-op, face-off, pro face-off and battle all use
  the general list `GH3_General_Songs` (prefix `general`). It has the
  same tiers and songs, but no boss song (`bossjoe`).
- Bonus tab: `GH3_Bonus_Songs` (prefix `bonus`, 1 tier, 11 songs,
  none unlocked at start).
- Tiers (songs in order; the last song is the encore):

| Tier | Title | Venue | Songs |
| --- | --- | --- | --- |
| 1 | 1. Getting the band together | `load_z_Nipmuc` | dreampolice, alltheyoungdudes, makeit, unclesalty, DrawTheLine |
| 2 | 2. First taste of success | `load_z_MaxsKC` | ihatemyselfforlovingyou, alldayandallofthenight, NoSurprize, Movinout, sweetemotion |
| 3 | 3. The triumphant return | `load_z_Fenway` | CompleteControl, PersonalityCrisis, livinontheedge, ragdoll, loveinanelevator |
| 4 | 4. International Superstars | `load_z_nine_lives` | shesellssanctuary, kingofrock, NobodysFault, brightlightfright, walkthiswayrundmc |
| 5 | 5. The Great American Band | `load_z_JPPlay` | HardToHandle, alwaysontherun, backinthesaddle, beyondbeautiful, dreamon |
| 6 | 6. Rock 'N Roll Legends | `load_z_hof` | catscratchfever, sextypething, bossjoe (career only), mamakin, ToysInTheAttic, trainkeptarollin |

- Song roles in a tier:
  - songs 1 and 2: intro (opening act);
  - song 3 (tier 6: song 4, mamakin): the Aerosmith song;
  - last song: the encore;
  - tier 6, song 3: the boss.
- State on a new save:
  - career: tier 1 unlocked, its first 2 songs unlocked;
  - general list: tiers 1 and 2 unlocked, the first 4 songs of each
    unlocked;
  - venues: tier 1's and tier 2's venues unlocked.
- Each career unlock below unlocks the same song in the general list
  too. So quickplay and multiplayer gain songs as career progresses.
- Stars for a won song (per player): 5 if score >= base score x 2.8,
  4 if score >= base score x 2, otherwise 3. A tag keeps the best stars
  and score per song.

## 3. Career (`p1_career`)

### Start

- No band named yet: `career_enter_band_name_fs`. Otherwise
  `career_choose_band_fs` (existing band, or a new one). There are 5
  band slots.
  - "Named" means a slot's `name` tag is not equal to the empty
    WString.
  - A never-named slot has the default `name = ''`, an empty plain
    String. The script `=` treats a String and a WString with the same
    characters as equal, and two empty ones as equal.
  - So a new save opens band name entry (gameplay-notes-r2.md, notes
    round 27, Q1).
- Difficulty select. Career progress is kept per band AND per
  difficulty: the tag set for (band, difficulty) is loaded here.
- The progression rules are then registered and evaluated once.
- First play of the band: character select, then the hub. Otherwise
  the hub directly.
- Hub: Play Show, Store, Change Outfit, Change Guitar.
  Play Show -> venue select -> setlist -> song. The setlist cursor
  starts on the first unlocked song of the highest unlocked tier
  without 3 stars (boss first, then the encore, if unlocked).

### Progression rules

- The rules are re-evaluated after every won or failed career song.
  "Done" for a song means 3 or more stars.
- Per tier (tiers 1-5):
  1. Two of the tier's songs done -> the Aerosmith step:
     - every non-encore song of the tier is unlocked;
     - after the song just won, a confirmation screen offers the
       Aerosmith song, which is played straight away.
  2. All 4 non-encore songs done -> the encore step:
     - the encore is unlocked;
     - after the song just won, the encore confirmation screen offers
       it, and it is played straight away;
     - Quit on either confirmation goes to the results screen; the
       song stays unlocked.
  3. Encore done -> the tier is complete:
     - the tier's completion movie (`AO_short_2` .. `AO_short_6`) is
       marked to play and unlocks as a video;
     - the next tier is unlocked: its first 2 songs and its venue;
     - the next screen after the song is the venue select.
- Tier N+1's songs only count once tier N is complete. Tier 1 needs
  no earlier tier.
- Tier 6:
  1. Two intro songs (catscratchfever, sextypething) done -> the boss
     step:
     - after the song, the battle help screen (autosave first), then
       the boss song `bossjoe`;
     - it is played as a 2-player battle against Joe Perry
       (`boss_battle` 1), with game mode still `p1_career`.
  2. Boss won -> it counts as 5 stars, and the tier 6 Aerosmith step
     runs:
     - the Aerosmith song is mamakin;
     - all non-encore songs unlock;
     - bonus song 11 (`joeperryguitarbattle`) unlocks;
     - Joe Perry (`JoeP`) becomes buyable, and "boss unlocked" text
       is shown.
  3. Boss lost:
     - each loss adds 2 to a counter;
     - from the 4th loss (counter > 6), while the boss has no score
       yet, the wuss-out screen offers a skip;
     - the skip counts the boss as won (score 1, 5 stars) and moves on
       to the Aerosmith confirmation.
  4. 5 songs done (catscratchfever, sextypething, boss, mamakin,
     ToysInTheAttic) -> encore step (trainkeptarollin).
  5. Encore done -> game beaten:
     - "beat game" screen;
     - first time only: end credits (the credits song
       `kingsandqueenscredits` in the credits venue, started when the
       setlist opens after trainkeptarollin);
     - bonus song 3 (`kingsandqueens`) unlocks;
     - the career difficulty is marked complete;
     - completion movie `singleplayer_end`.
- Winning `walkthiswayrundmc` in career makes Run-DMC (`DMC`) buyable.
- The `GH3_Career_NumSongToProgress` table (3/3/4/4) is passed to the
  rule but not used: the count is always the tier's non-encore songs.
- The tier 1/3/4/6 encore and boss rules list an extra condition that
  always fails, marked "required = 0 for every difficulty". It cannot
  block the step: tier completion needs the encore, and the game can
  be completed.

### Rewards

- Cash, career setlist tab only, when a song's best stars go up. Tiers
  marked `nocash` pay nothing (none on the disc). Amounts by
  difficulty, old -> new stars:

| Difficulty | 0->3 | 0->4 | 0->5 | 3->4 | 3->5 | 4->5 |
| --- | --- | --- | --- | --- | --- | --- |
| easy | 75 | 175 | 300 | 100 | 225 | 125 |
| medium | 150 | 350 | 600 | 200 | 450 | 250 |
| hard | 300 | 700 | 1200 | 400 | 900 | 500 |
| expert | 450 | 1050 | 1800 | 600 | 1350 | 750 |

- No cash while the end credits run.
- Cash goes to the band and is spent in the Store on:
  - bonus songs;
  - bonus videos (`Bonus_videos`, prices on the disc, for example
    `AO_Long_1` 1500);
  - characters, guitars, outfits and styles.
- Secret guitars become buyable (with an unlock screen):
  - guitars 1/3/5/7: career complete on easy/medium/hard/expert;
  - guitars 2/4/6/8: every non-boss career song at 5 stars on that
    difficulty, with every tier unlocked.
- Buyable at start: Tom Hamilton (`TomH`) and Brad Whitford (`BradW`),
  the bonus guitars, finishes and basses. Of the styles, every 12th
  plus 101 and 106 are unlocked, except 108.

### After a song

- Won:
  1. results (newspaper);
  2. an unlock screen if a guitar was unlocked;
  3. the cash screen if cash was earned and not already shown. The
     encore (or Aerosmith) confirmation screen shows the song's cash
     and uses it up. So after LEAVE the results go straight to
     autosave / setlist with no cash screen. The cash is still paid
     (notes round 27);
  4. autosave (the `autosave` option, default 1);
  5. setlist, or venue select after a tier unlock.
- The tier completion movie plays when leaving the cash screen.
- Failed: fail menu with Retry, New Song, Practice, Tutorial, Quit.
- Quit to the main menu: autosave (if on), then the main menu.

### What "progress is there" means after a close and reopen

- Saving: only the memory-card sequence writes the save. With autosave
  on, that is:
  - after every won song (the autosave step above);
  - on quitting a song to the main menu;
  - before a boss.
  Options -> Data also saves by hand.
- A walk check after reopening, for the band and difficulty played:
  - the band name is listed;
  - the same tiers and songs are unlocked;
  - each song keeps its best stars and score;
  - the band's cash, bought items and unlocked venues are kept;
  - tier completion and career completion (with the bonus songs it
    unlocked) are kept;
  - the general list keeps the songs that career unlocked.
- UNKNOWN: whether an autosave taken during a career song includes
  the (band, difficulty) progress before it is stored back on leaving
  career.

## 4. Quickplay (`p1_quickplay`)

- Start: difficulty -> setlist (general or bonus tab) -> song.
- No character screen: each song gets a random available character,
  outfit, style and guitar. The venue is random among the valid ones.
- End:
  - won: results -> top rockers -> autosave -> setlist (or Try Again
    / Save and Try Again);
  - failed: fail menu (Retry, New Song, Quit). The menu:
    - takes input from the frame after the pause;
    - focuses Retry first;
    - fires choose on a new green press.
    Retry runs `restart_song` (fast intro, clock -3.000). Frame counts
    are in gameplay-notes-r2.md, notes round 27, Q2.
- Progress: a 100 % hit sets that song's `percent100` tag. No stars,
  cash or unlocks come from quickplay.

## 5. Multiplayer

- Start: controller select (2 controllers) -> mode screen. The mode
  screen offers FACE-OFF, PRO FACE-OFF, BATTLE, CO-OP.

| Item | `game_mode` |
| --- | --- |
| FACE-OFF | `p2_faceoff` |
| PRO FACE-OFF | `p2_pro_faceoff` |
| BATTLE | `p2_battle` |
| CO-OP | `p2_quickplay` (local co-op). Online player matches use `p2_coop`. |

- Face-off, pro face-off, battle:
  1. character select and hub;
  2. venue;
  3. setlist (general list; battle also offers a help screen);
  4. one difficulty per player;
  5. song.
  End: results -> setlist (or Try Again, Quit).
- Co-op (`p2_quickplay`):
  1. character select and hub;
  2. co-op difficulty;
  3. venue;
  4. setlist;
  5. choose part (guitar / bass);
  6. song.
  End: results -> top rockers -> autosave -> setlist.
- Rules per mode are in `gameplay-2p.md` and `gameplay-notes-r2.md`:
  face-off sections and score scale (Rounds 7, 14, 15); battle
  attacks, sudden death and clock stop (Rounds 12, 16-20, 22); co-op
  star power and window (Rounds 13, 21); invincible time per mode
  (Round 21).
- Co-op career (`p2_career`) has a flow on the disc, but nothing on
  the main menu or the mode screen reaches it.

## 6. Training (`training`)

- The mode screen offers PRACTICE and TUTORIALS. TUTORIALS needs a
  guitar controller. With a pad it reads "tutorials*", a footnote is
  shown, and the choice stays on PRACTICE.
- Practice:
  1. setlist;
  2. part (only if the song has more than one);
  3. difficulty;
  4. section;
  5. speed;
  6. play.
  End: practice results with Restart, Change Speed, Change Section,
  New Song, Exit.
  - Practice is also reached from the career/quickplay/co-op pause and
    fail menus. On exit it returns to where it came from
    (`came_to_practice_from`).
  - Slowed speed changes the gem/input offset (Round 23).
- Tutorials (`tutorial`): BASIC LESSONS, STAR POWER, GUITAR BATTLE,
  ADVANCED TECHNIQUES.
  - A finished lesson is drawn in the "complete" colour.
  - Finishing a lesson autosaves, then returns to the lesson list.
  - From the career fail menu, Tutorial opens with GUITAR BATTLE
    selected.

## 7. Online (Xbox LIVE)

- The main menu item (shown as "Xbox LIVE" on Xbox 360) can always be
  selected outside the demo. It opens the sign-in splash:
  - not signed in: a popup offers SIGN IN / CANCEL;
  - network cable unplugged: a popup with CONTINUE only;
  - Cancel returns to the main menu.
- Online menu (only after sign-in): QUICK MATCH: PLAYER, QUICK MATCH:
  RANKED, CREATE MATCH, LEADERBOARDS, WWW.GUITARHERO.COM, MESSAGE OF
  THE DAY.
- Without Xbox LIVE, the online menu cannot be reached. So all six of
  these entries, and the downloadable-content action, are never
  selectable. The only visible online element is the main menu item,
  which leads to the sign-in popup and back.
- Options -> Bonus Videos and the Store are offline and reachable.

Port note: by the runbook's Gate 8 rule ("Online options visible but not selectable") the port draws the Xbox LIVE main menu item grey and does not let it be selected (GD06-101). The original behaviour above is unchanged.
