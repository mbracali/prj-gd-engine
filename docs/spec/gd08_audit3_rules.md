# gd08 audit 3 - rules behind the differences (Rock Band 2, Xbox 360)

Companion to `docs/spec/gd08_audit3.md`. For each audit item below: the rule the original follows, the
disc-data names that drive it, measured constants, and how it was checked. Behaviour and plain math only.
Sources: the disc's scripts (`.dtb`, quoted by file and key), the song charts (`.mid`), behaviour of the
original executable (stated as rules), and new Xenia captures (2026-12-29, run notes at the end).
"Song time" = chart time in seconds. "Measured" = seen in the running original.

---

## A. Big Rock Ending (A3-056)

### A1. Where it is in the chart
- EVENTS track text events (Pretend We're Dead): `[section big_rock_ending]` 227.564, `[coda]` **228.324**,
  `[music_end]` 229.083, `[end]` 239.498.
- Each instrument track (PART GUITAR, PART BASS, PART DRUMS) has the five "fill" lane notes, pitches
  **120..124** (green, red, yellow, blue, orange), all from **228.324 to 235.644**. The same pitches mark drum
  fills earlier in songs; past the `[coda]` tick they are the ending lanes.
- The ending is only played when the game wants it (game script `coda` handler: when the game wants a coda and
  is playing, every active player gets `enter_coda`). No coda in practice mode or tutorials outside the BRE lessons.

### A2. Start
- At the `[coda]` tick every active player enters the coda. The player's track triggers `enter_coda.trig`
  (in `track/tracksystem.milo` and the track panels) and the track panel triggers `bre_start.trig`
  (`track/trackpanel.milo`). The world gets `coda` and picks a `BRE` / `directed_bre` camera
  (shots `coop_dir_bre` / `coop_dir-bre` / `coop_bigclub_dir_bre` in the venue camera lists).
- A popup help with the guitar "strum" (or drum "fill") loop can show (`track/popup_help` `rock_ending`).
- Gems on the normal difficulty notes that start at or after the `[coda]` tick and before the lanes end are
  **not shown and not scored** (modes default `dont_show_gems_in_fills TRUE`). In Pretend We're Dead Expert
  that hides 58 gems (228.324 .. 235.507), including the one exactly on the `[coda]` tick.
- Only the gems after the lane end are played normally: here the final gems 236.057 and 236.195 (Expert),
  or 236.195 alone (Medium, blue).

### A3. Look
- The five lanes are drawn as solid coloured bands running the full track length (green, red, yellow, blue,
  orange) from the coda start until the lane notes end at 235.644; the track then returns to normal with the
  final gems (measured; the lane mesh is `track/mash_gem_base.milo`, `bre_bone1/2`).
- Box `ending_bonus` (an `EndingBonusDir`, inline in `track/trackpanel.milo`, from `track/ending_bonus.milo`),
  in the same place as the solo box (inner box x 555..725, y 177..245 at 1280x720): title text token
  `ENDING-BONUS` ("ENDING BONUS"), a counter under it starting at "0". Measured: the box is up 0.2..0.5 s after
  the coda start, title zooms in large and settles within ~0.3 s.
- Lane hits play the smasher's `coda_hit` (`big_rock_hit.trig`) per hit (`track/gem_smasher` script).

### A4. How the ENDING BONUS counter accrues (measured exactly)
- Per player, per lane, keep the time of that lane's last hit (starts at 0 = "long ago").
- Each hit on a lane during the coda adds
  `points = int( min(now_ms - last_hit_ms[lane], max_mash_ms) * point_rate / 1000 )`, then `last_hit_ms[lane] = now_ms`.
- Constants: `config/scoring.dta` `(coda (point_rate 100) (max_mash_ms 1500))`. So the most one lane hit can give
  is **150**, earned by waiting 1.5 s on that lane; mashing one lane gives little; hitting all five lanes in turn
  every 1.5 s gives the most (5 x 150 per 1.5 s).
- Guitar: the lane is the fret strummed. Measured on guitar, Medium (strum times relative, counter after each):
  green (first) +150 -> 150; red 0.5 s later (first red) +150 -> 300; green 1.0 s after the last green +99 -> 399;
  green 2.0 s later +150 -> 549; green 2.0 s later +150 -> 699; red 5 s after the last red +150 -> 849;
  green 1.0 s later +100 -> 949. (The 99 vs 100 is the integer truncation of a 0.99x s gap.)
- The rate stays 100 per second per lane for guitar. (The original also has a single-timer variant at 5x the
  rate, 500 per second with one shared timer, for a player whose track has no separate lanes; guitar does not
  use it. Bass and drums were not measured; drums have five pads = five lanes.)
- Chords during the coda were not tested.
- The counter's number is the coda points; it is shown with `fmt_score` (thousands comma).

### A5. Paying out or losing it
- The coda resolves when the song time passes the last gem of every active player's track (the final gems).
- **Success** (every active player hit their final gems): the band gets `coda_success`; each player's coda points
  are added to their score **once, as a flat amount** (no streak multiplier, no Overdrive doubling); the box plays
  its success: the winged emblem `BRE_success.grp` / directory `bre_sucess` (textures `bre_shield.tex`,
  `bre_black_wing.tex` in `track/scoreboard.milo`, glow meshes `bre_glow_A/B`) with the bonus number on it,
  centred over the track with an orange starburst; it stays until the song-end cut. The smasher plays
  `BRE_final_gem_hit.trig` on the final gem. The world gets `coda_success` -> `bre_success` and lighting
  `win_bre` (`world/worldbase.dta`). Track panel: `bre_success.trig`.
- **Blown** (a final gem missed): `coda_blown` goes to every player of the band (the one who missed is the guilty
  one, `coda_blown_guilty` / `spotlight_fail_guilty`); every player's coda points become **0**, nothing is added;
  the box plays its failure (`failure.trig`, the `coda_end` path) and the counter shows **0**. Measured: the counter
  dropped from 949 to 0 at the moment the missed Medium final note passed (song ~236.2), no emblem followed.
- The final gems themselves add **no** normal note points in the original (measured: 107,502 frozen + 849 bonus =
  108,351 final, with both final gems hit by autoplay).

### A6. The audited score difference (ours 113,102 vs original 108,351)
- Original: score frozen at **107,502** from the coda tick (last scored gem 228.070); bonus **849**; final
  107,502 + 849 = **108,351**. The 849 is the A4 rule applied to the autoplay's lane hits (consistent with five
  first lane hits at 150 each = 750, plus one later hit ~0.99 s after a previous hit on the same lane = 99).
- Ours: the 58 hidden ending gems and the final gems were scored as normal gems at 4x (100 each): 107,502 at
  228.07 -> +5,600 -> 113,102, and no bonus. Removing the hidden-gem scoring and the final-gem points and adding
  the coda payout gives the original's number.

---

## B. Song end: win sequence (A3-044, A3-048)

### B1. Trigger and timing
- The song is won at the EVENTS `[end]` text event (We Got the Beat: last gem ~153.3, `[music_end]` 155.055,
  `[end]` **159.109**; measured cut 159.2 in both venues; ours cuts at 159.10, correct).
- At `[end]` the game sends `game_won` (solo/coop), or `game_won_band0/band1/tie` (head to head),
  `game_won_finale` (tour finale). Game script (`ui/game.dta` `game_won_common`): song clock switches to real
  time, beatmatch paused, plays `track_end.cue` (not in jukebox).
- The track exits on the same frame: every gem track triggers its win retract (`win_retract.trig`, the track's
  `retract` trigger group in `track/tracksystem.milo` / track panel milos). Measured look: an orange flame glow
  under the strikeline, the track turns into gold lane lines and folds away within ~0.5 s (gone ~1.0 s after the
  cut). The crowd meter leaves with it; score box, stars and multiplier stay until the cut to results.
  Per-instrument end labels `endgame_feedback` (`end_game_start_guitar/drum/vox.trig`) belong to this moment.
- The track and HUD must not stay drawn over the win shots (ours keeps them; A3-048).

### B2. Win camera
- `world/worldbase.dta` `game_won` -> `game_win_camera` with the mode's `win_camera`: solo/band quickplay single
  song: `WIN` (multi-song sets: `WIN` on the last song, `WIN_QUICK` otherwise).
- In coop the shot is a chain: one `WIN_PRE` shot (if the venue has one), then one `WIN` shot per active player
  focused on that player's instrument (filters `guitar_focus` / `bass_focus` / `drums_focus` / `vocal_focus`),
  each forced to a fixed length by player count: **1 player 60, 2: 50, 3: 40, 4: 30** keyframe units
  (frames at 30 fps: 2.0 / 1.67 / 1.33 / 1.0 s) with no blend; then one `WIN_POST` shot. A shot's own
  `next_shot` is followed too. Shot names in the venue lists: `coop_win_g`, `coop_win_g01/02` (guitar),
  `coop_win_b*`, `coop_win_d*`, `coop_win_v*`, `coop_win_post01..04`, `coop_win_quick*`.
- When the whole chain has run (its duration in seconds), `game_outro` is sent: the mode's win screen
  (`endgame_waiting_screen` -> results). Validation limit `MAX_WIN_LOSE_SEC` 10.8 s.
- Measured (1 guitarist, Charles Pub, 2026-12-29): `[end]` -> guitarist close-up with the gold fold-away
  (~2.0 s) -> cheering crowd shots (~3 s) -> results screen **~5.3 s after `[end]`**. The audit's We Got the Beat
  runs (cut 159.2, results 167.6..169.6) include emulator load time.
- If no win shot is found the outro starts at once (not a frozen view).

### B3. Band, crowd, lights
- Characters: the win clips are played by the band's clip sets for the win state (the port's log reports
  "no clip set ... win / win_sit": the clip-set lookup for the win state must succeed; the sitting variant is for
  the drummer / seated characters). `game_won_finale` uses the finale clip mode.
- Crowd: excitement becomes "won" (`world/crowd.dta` `game_won` -> `kExcitementWon`); crowd audio plays the win
  cheer at `[music_end]` (`config/crowd_audio.dta` `music_end`: `win_5.cue` for 5 stars, `win_4.cue` otherwise in
  band arrangement).
- World `game_over` (`world/worldbase.dta`): the world's MIDI parsers are detached and the song lighting is
  cleared; the venue, band and crowd keep rendering through the win shots.

### B4. The flat green venue (menus flow)
- In the original the venue, band and crowd keep rendering from `[end]` until the results screen cuts in; there is
  no state in which the background is a flat colour.
- Ours (menus flow only) turns the whole background behind the track flat green ~3.5 s after the last note for
  ~6 s, while the direct `--song` start shows the win shot. The log shows the missing "win" clip sets right before
  `track_end.cue`. Cause not confirmed from the original's side; what the original guarantees is: the world is not
  unloaded or blanked at `game_won` / `game_over`; only `game_outro` (after the win chain) changes screen. Check
  that the menus flow does not leave the world screen (or hand it to the results screen's empty world) at the song
  end, and that clearing the song lighting at `game_over` leaves the venue's base lighting, not an empty clear colour.

### B5. Results
- Results come only at `game_outro` (end of the win chain), not on a fixed timer.

---

## C. Song failed in a 3D venue (A3-049, related A3-020)

- Trigger: the band's crowd level drops to the lose level (`config/scoring.dta` crowd `lose_level`, multiplayer
  `multiplayer_lose_level` 0.2), unless No Fail is on.
- `game_lost` (`ui/game.dta`): song clock to real time; every player `on_game_lost`; then after **2 beats**
  (script constant `LOSE_MUSIC_SLOW_SEC` = 2, used as a beat delay) the beatmatch is paused (the music winds down
  over those 2 beats and stops).
- Track: the track panel plays `game_lost.trig` on every track (all tracks drop away together); measured in the
  original: the HUD (crowd meter, star bar, track) goes on the same camera cut, track darkens and drops.
- Crowd: excitement "lost" (`world/crowd.dta`); crowd audio `crowd_lose` plays (`config/crowd_audio.dta`).
- Camera (`world/worldbase.dta` `game_lost`): pick a `LOSE` category shot (venue shots `coop_lose`,
  `coop_lose01`); after that shot's duration send `game_outro` -> the mode's lose screen (`lose_screen`,
  SONG FAILED). If no lose shot is found, `game_outro` at once. Ours logs "No acceptable camera shot: cats(LOSE)":
  the venue's `coop_lose*` shots must be found by the LOSE category with the coop filters.
- Band: the lose clips (clip set "lose" / "lose_sit") play during the lose shot.
- Static: the grey TV-static picture seen in the audit belongs to the music-video venues' LOSE shot; in 3D venues
  the lose shot is a normal camera shot of the band (static in 3D venues was not captured).
- Measured timing (audit, PDA, video venue): HUD off at the fail cut, 3.2 s lose camera, SONG FAILED text zooms
  from ~2x over ~0.8 s, helpbar ~1.6 s after the screen.

---

## D. Solo results (A3-057, A3-058, A3-059)

### D1. Result tier and bonus
- `config/scoring.dta` `(solo (guitar (awards ...)))`, rows = (minimum percent, points per note, text token):
  | min % | points/note | token | English text (`locale`) |
  |---|---|---|---|
  | 0 | 0 | `failed_solo` | "Messy Solo" |
  | 60 | 5 | `bad_solo` | "Okay Solo" |
  | 70 | 10 | `okay_solo` | "Solid Solo" |
  | 80 | 20 | `solid_solo` | "Good Solo!" |
  | 90 | 30 | `great_solo` | "Great Solo!" |
  | 95 | 50 | `awesome_solo` | "Awesome Solo!" |
  | 100 | 100 | `perfect_solo` | "Perfect Solo!" |
- Pick the highest row whose minimum is <= the solo's integer percentage (notes hit / solo notes x 100).
  Note the tokens and texts are shifted: `solid_solo` reads "Good Solo!", `okay_solo` reads "Solid Solo",
  `bad_solo` reads "Okay Solo". The box draws the text in caps ("PERFECT SOLO!"). Ours always shows "GOOD SOLO!" =
  the `solid_solo` text.
- Bonus = points per note x notes hit in the solo. Checked: Today guitar solo (marker pitch 103, 134.06..162.93)
  has 85 gems; 100 % -> 85 x 100 = **8,500** (measured). Drum solo at 98 % -> **7,150** = 50 x 143.
  (Same table for every instrument; tambourine has its own `tamb_rating_*` table.)
- Second text: the bonus with `fmt_score` (thousands comma) + " POINTS" -> "8,500 POINTS".
- Track script (`track/player_feedback`): `solo_end ($sym $in_val)` sets `solo_rating.lbl` to the token and
  `score.txt` to the formatted number, then `solo_end.trig`.
- Timing (measured, guitar solo ending 162.93): result text ~164.1..164.9, empty box ~0.25 s, points ~165.2..165.8,
  box gone by 166.0 (ours already matches this timing).

### D2. Percentage box
- `set_percent v`: text "v%" (integer), the grow animation `percent_growth.tnm` is set to frame
  `v / 100 x end_frame` (the box grows with the percentage, so higher percent = larger), and `pop.tnm` plays on
  every update. `start_solo` sets 0 % and `in_solo`.
- The percentage stays up, full size, until the solo's end marker; then `solo_end.trig` shrinks it
  (measured: "100%" to 163.25, shrinking 163.5, empty 163.75 for a solo ending 162.93; drums "98%" at 133.8,
  shrinking 134.2). Ours shows it tiny/dim near the end (a reversed or wrongly scaled grow frame) and empties the box
  ~1 s before the solo ends.

### D3. HUD stars turning gold
- `config/star_thresholds.dta` `thresholds` (solo): 0.3, 0.6, 0.9, 1.8, 3.0, **4.0**, 5.0, as multiples of the
  part's base score (unmultiplied note value: 25 per note head, 12 per beat of sustain, `config/scoring.dta`
  `points`). Stars 1..5 at 0.3 / 0.6 / 0.9 / 1.8 / 3.0 x base; the **6th threshold (4.0 x base) is "gold"**
  (`star_ratings` `symbols`: `* ** *** **** ***** 66666 66666`). When the score reaches it, all five stars turn
  gold at once and stay gold to the end and on the results screen. Band play uses `band_thresholds`
  per instrument (guitar 4.52 for gold).
- Check: Today guitar Expert, 853 note heads (21,325) + sustain ~3,200 -> base ~24,500; gold at ~98,100 (measured
  turn at 98,147, 175.4 s); 5 stars at ~73,600 (measured between 120 and 126 s).

---

## E. Song list buttons (A3-034 .. A3-039, A3-014)

Source: `ui/song_select.dta` `song_select_panel` (a held-button panel) and its shortcut panel.

- Held buttons: `(held_buttons (kAction_Option 0.25) (kAction_Confirm <1.5 when headers are selectable and not in
  setlist mode, else -1>))`. Option = Yellow, Confirm = Green.
- Rule for a held button with a positive time: the press is **held back**. Released before the time -> it acts as
  a normal press (at the release). Held to the time -> the hold action fires at that moment (button still down).
  A time of -1 means no hold: the press acts at once.
- **Short Yellow** (released < 0.25 s): focus jumps to the next category header (`get_next_header`), ignored while
  the list is scrolling. On a header: header row highlighted with "(PLAY ALL)" at its right end, info card
  "N Songs / N Disc Songs / 0 Download Songs"; Confirm on a header plays the category in order.
- **Hold Yellow 0.25 s**: category menu (shortcut mode `groups`) replaces the art/info card: the categories of the
  current sort, focused one on a yellow bar; Up/Down move it while Yellow stays held; **releasing Yellow selects**
  the focused category (list jumps to its header) and closes the menu; Back closes it. (Holding Change Sorting
  opens the same menu for sorts.) Helpbar in the menu BACK / SELECT.
- **Short Green**: choose the song (at release). **Hold Green 1.5 s** on a song (not on "(Make A Setlist)", not in
  setlist mode): setlist mode starts with that song as pick 1 (`set_setlist_mode TRUE`, then the song is chosen
  into the setlist). Measured: held 1.2 s = still the list; held 2.7 s = setlist panel. In setlist mode and where
  headers are not selectable (practice, leaderboards) Green acts on press.
- "(Make A Setlist)" row: Confirm on it starts setlist mode with no pick. Practice mode list has no
  "(Make A Setlist)" row and no "hold to make a setlist" help (headers not selectable there).
- Setlist mode panel (`song_select_details_panel` setlist list): numbered slots "1. (Choosing...)", "2. -" ...
  "6. -"; each pick fills its slot with the song title and moves "(Choosing...)" to the next; picked rows greyed;
  focus moves to the next song; "(Play Setlist)" appears only after the first pick. Start (with >= 1 pick and not
  tour) finalises the setlist and moves on.
- **Back in setlist mode** (`kAction_Cancel`): plays `button_back`, reverts the last pick (one per press) and stays
  on the list; when there were no picks left it leaves setlist mode (back to the normal list; in Tour it leaves the
  screen). Helpbar red label: `helpbar_setlist_cancel` ("CANCEL SETLIST") with no picks, `helpbar_setlist_revert`
  ("UNDO SELECTION") with picks; centre `helpbar_play_setlist` once there is a pick (not in tour).
- Helpbar outside setlist mode: BACK; right: `helpbar_next_heading` / `helpbar_next_heading_hold` (yellow,
  "HOLD FOR CATEGORY MENU"), `leader_hb_choosesong` + `helpbar_start_setlist_hold` (green, "HOLD TO MAKE A
  SETLIST", only where headers are selectable); centre `leader_hb_songfilter` (CHANGE SORTING).
- **Hold-scroll**: first step on the press; held, auto-repeat starts **1000 ms** after the press, then one step
  every **80 ms** (measured 83 ms) until the end of the list (no wrap at either end). These are the global joypad
  values (`config/band.dta` `(joypad (hold_ms 1000) (repeat_ms 80))`); the song panel's own
  `(joypad (hold_ms 100) (repeat_ms 80))` block does not change the list's hold delay as measured.

---

## F. Boot and attract (A3-001, A3-002, A3-003)

### F1. Logo cards at boot
- Shown by the executable while it initialises, before the first UI screen, in this order:
  `ui/splash/startup_esrb.milo` (ESRB rating), `startup_mtv.milo` (MTV Games), `startup_harmonix.milo`,
  `startup_ea.milo`. Each card is a static picture on black, drawn and then held until at least
  `min_splash_time` = **3 s** (`ui/ui.dta`) has passed since it appeared (longer if loading takes longer); then the
  next card replaces it.
- Measured: ESRB ~0.75-4.0 s after launch, MTV 4.0-7.5, Harmonix 7.5-11.0, EA 11.0-14.25 (each ~3.4 s), then the
  intro cinematic.

### F2. Order after the cards
- First screen `intro_movie_screen`: video `intro` = `rb2_cinematic.bik` (`config/videos.dta`, fill width).
  Start/Confirm skips to the title; at the end -> title (`splash_screen`).
- Title: after `attract time_to_enter` = **30 s** (`config/attract.dta`, counted from entering the title, only
  when no transition is running and the title is the current screen) -> `attract_screen`; music stops. On the
  title Start acts as Confirm (Confirm on PRESS START goes on to the autoload / main menu).
- `attract_screen` = movie panel playing video set `attract` = (`letthereberock.bik`, `rb2_cinematic.bik`) +
  overlay panel `attract_overlay.milo` drawn over the video (the small ROCK BAND 2 logo + PRESS START, bottom
  centre, the whole time). Start, Confirm or Cancel -> title; at the movie's end -> title, and the 30 s count
  starts again.
- Which file: the movie panel picks at **random among the files not played recently**; when every file has been
  played it forgets the oldest until at most half remain. With two files: the first attract is either one
  (50/50), then they **strictly alternate**. Its memory is per panel (the boot intro does not count). The audit's
  original run started with `letthereberock.bik`; ours started with the cinematic, which the rule allows once, but
  ours must then alternate and must show the overlay on both.
- Measured idle cycle: title 32 s -> black ~2 s -> attract video 117 s -> title 35 s -> cinematic 94.5 s -> title...
  (`time_to_leave` 120 is not used by this flow.)

---

## G. Quickplay song list content and Select Venue (A3-016, A3-017, A3-028)

### G1. Which songs are listed (locked songs)
- A disc song (one with a `rank` block in `songs/songs.dta` and not a downloaded song) is **unlocked** when any
  of these holds:
  1. its position in the song list ordered by the **band** rank (ascending `(rank ... (band N))`, songs without a
     band rank skipped) is less than `unlock_song_initial_num` = **20** (`config/modes.dta`, quickplay modes);
  2. a signed-in profile has unlocked it (Tour progress, or the `mod_unlockall` modifier: `profile_mgr
     unlock_all_songs`);
- Otherwise it is locked and not listed in Solo Quickplay / Practice. Downloaded songs are never locked.
- The first 20 by band rank: Eye of the Tiger, My Own Worst Enemy, I Was Wrong, So What'cha Want, E-Pro,
  Hungry Like the Wolf, Pretend We're Dead, Rebel Girl, Nine in the Afternoon, Float On, Drain You, PDA,
  Man in the Box, Cool for Cats, Hello There, Today, That's What You Get, Spirit in the Sky, We Got the Beat,
  New Kid in School. One Step Closer is 23rd (band rank 214) -> locked on a fresh profile. This gives the
  audit's fresh-profile counts by guitar difficulty: WARMUP 11, APPRENTICE 7, SOLID 1, MODERATE 1 (= 20).
- Leaderboards list every song (locked included). Band Quickplay showed WARMUP (12): in band mode the band's
  unlocks apply (not re-measured here).

### G2. Select Venue Screen modifier (`mod_choose_venue`)
- Modifier: `config/modifiers.dta` `(mod_choose_venue (disables (modifier_online_feature)) unlocked)`; turning it
  on asks the confirm dialog with the feature line "Xbox LIVE Play.".
- Flow (`ui/song_select.dta` `move_on`, quickplay): after a song is chosen, if the modifier is on ->
  `qp_selvenue_screen` **instead of** picking a random venue; Select there -> the mode's ready screen
  (CHOOSE DIFFICULTY; head-to-head: track select). Back from CHOOSE DIFFICULTY returns to SELECT VENUE when the
  modifier is on (not in practice); Back from SELECT VENUE -> song list. Jukebox also uses it. Without the modifier
  the venue is random (`random_venue`, never `blank_01`).
- Screen `qp_selvenue_screen`: panels meta, movie, post-song sfx, `qp_selvenue_panel` (`qp_selvenue.milo`, list
  `venue.lst`), lower third; helpbar BACK / SELECT; label `leader.lbl` = "Leader: <leader's name>".
- List content: the song's music-video venues (when `use_video_venues_from_songs`; the video venues common to
  the chosen songs) **first**, then the mode's `venues` = the `VENUES` macro (`config/macros.dta`, 56 entries in
  this order: small_club_01..16, big_club_01..17, theater_01..11, arena_01..12; `NEW_VENUES` only with
  `mod_newvenuesonly`). Measured: Pretend We're Dead lists "High-Budget Video Shoot" first, then Charles Pub
  (small_club_01), The Wall, Heebie Jeebie's, El Ocho, Jimmy Astros, De Magische Tuin, The Rails, The Underground ...;
  the audit's other song listed "Cable Access Video Shoot" first.
- Focus on entry: the current game venue if it is in the list, else the first row. Measured default: Charles Pub
  (second row, under the video venue). Leaving the screen sets the game venue to the focused row.

---

## Xenia verification (2026-12-29)
- Run with the autoplay patch OFF (restored state checked: `is_enabled = false`), No Fail and Select Venue Screen
  modifiers turned on for the session only (they are not saved); no config or save was changed. First attempt froze
  at song start (emulator), second attempt played.
- Checked: A4/A5 (lane-hit increments, per-lane timers, 150 cap, counter to 0 on a missed final note, no emblem),
  B2 (gold fold-away + win shot at `[end]`, crowd shots, results ~5.3 s after `[end]`), G2 (video venue first,
  default focus Charles Pub, venue screen before CHOOSE DIFFICULTY), G1 (WARMUP 11 songs on this profile).
- Not run this session: drums/bass coda, chords in the coda, fail in a 3D venue (No Fail on), attract cycle (the
  audit's timings are used), solo results below 100 % (table from the disc data; the audit measured 100 % and 98 %).
