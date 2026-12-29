# gd08 audit 3 - rules, part 5 (open questions after fix batch 6)

Companion to `gd08_audit3.md` and `gd08_audit3_rules.md` .. `rules4.md`. Behaviour, plain math, measured
values and disc-data names only.

Tags:
- [M] measured in the original (an existing Xenia capture, named; no new Xenia run this round).
- [C] read from the original's disc data or code and stated as a rule.
- [I] inferred, not seen on screen.
- [Q] open.

Scratch: `~/gd-scratch/gd08/r64/`. Evidence sheets made this round: `g_sheet.jpg`, `g06_crop.jpg` (VIEW SETLIST),
`ours_vs1.jpg` (ours), `mg_sheet.jpg` (Modify Game), `od_sheet.jpg`, `odbar.png` (Overdrive meter),
`trsub.jpg` (Training, original top / ours bottom), `prof.jpg` (BAND PROFILE). The milo dumps used are
`twd/` (tour_world_details), `lbc/` (list_band_chooser), `lm/` (list_modifiers), `bsn/`
(button_submenu_nozbuffer), `bcc/` (big_club_char), `ov/` (options_vocal), `tempo.py` (chart tempo map).

---

## 1. VIEW SETLIST popup (A3-115 / A3-122)

### 1.1 Where the original draws it [M]
- **The "x 800..1130" in the audit is a contact-sheet coordinate.** It was read off a 3-across sheet: the popup
  sits in the third column, from about 943 to 1055 of 1281. In the 1280 x 720 frame (`fa/orig/nC/g06.jpg`)
  the purple-framed popup is at:
  - x **262 .. 602** (outer frame columns);
  - y from under the top ornament band (the frame top is hidden, y < 25) down to y **about 550**;
  - so the popup stands over the left half of the map, where the gig guide panel was. The BOSTON sign shows
    to its right.
- Text inside the popup (1280 x 720 px):

  | Element | y | x | Colour (mean of lit pixels) |
  |---|---|---|---|
  | event name (lilac blackletter, "Make a Setlist") | 116 .. 165 | 286 .. 560 | 132/124/199 |
  | "SETLIST" | 177 .. 205 | 284 .. 407 | 164/164/191 |
  | song row 1 "(Choose a Song)" | 227 .. 247 | 287 .. 469 | 124/123/139 |
  | song row 2 "(Choose a Song)" | 251 .. 271 | 287 .. 469 | 122/121/136 |

  Song rows are **24 px apart**.

### 1.2 Ours against it [M]
- Ours (`f6/ours/vs1/title_v1.png`): frame x 290 .. 504, y 50 .. 436; event name y 162 .. 194 (33 px high
  against 50); "SETLIST" y 198 .. 216 (19 against 29); **no song rows**.
- Ours is the original **scaled down by 1.52 .. 1.59 about a point near (340, 240)**. Sizes and positions both
  fit that one scale:
  - left edge 262 = 340 + 1.59 (290 − 340);
  - right edge 602 = 340 + 1.59 (504 − 340);
  - bottom 550 = 240 + 1.59 (436 − 240);
  - text heights 50 / 33 and 29 / 19 are about 1.52.
- So the popup is the right content in the right corner of the screen. **It is too small (about 1 / 1.55) and
  the song rows are missing.**

### 1.3 Disc data that places it [C data] (`ui/tour_world/gen/tour_world_details.milo`)
- RenderDir transform: position (12.21, 1000, −7.28), no rotation. Its objects hang from it.
- `Cam.cam`:
  - position (31.85, −617.65, −22.13), looking down +Y;
  - near 3, far 3000;
  - y_fov 0.5934 rad;
  - screen rect 0,0,1,1.
- `cloth_controller.mesh`:
  - local (−20, 0, 540), turned 90° about X;
  - `cloth_controller.tnm` keys: position (−20, 80, 540) at frame 0, then (−20, 0, 540) at frame 1, so the
    cloth moves 80 units toward the camera when it unfurls; rotation key (−0.7071, 0, 0, 0.7071).
- Cloth bones:
  - two strands of 10 bones each, `bone_01`..`bone_10` and `bone_11`..`bone_20`;
  - the strand tops are at (−160, 77.5, 0) and (+160, 77.5, 0) in the controller's space;
  - each next bone is 115 below the previous one.
- `popup_bg.mesh`:
  - local (−20, 80, 540);
  - 441 vertices, bind extent x ±400, z ±575;
  - skinned to the 20 bones.
- `TexRenderer.rndtex` draws `event_details.grp` into `cloth_texture.tex` (408 x 600). The popup material
  shows that texture (`gd08_audit3_rules4.md` §5).
- [I] A uniform 1.55x size error that keeps the corner placement points to the skinned cloth's size, not to
  the camera:
  - a camera FOV error would scale about the screen centre (640, 360);
  - so the likely faults are the bone rest pose or skin offsets, or the strand spacing used when the cloth
    is posed.
  - **Check:** after the unfurl, with the port's own projection, the strands' outer edges must reach x ≈ 262
    and 602.

### 1.4 Song rows [C data + C]
- `song.lst` is type `event_song` (`ui_objects.dta`, resource `resource/list_event_song.milo`, element
  `song.lbl`):
  - colours: normal / focused / selecting 0.8 grey; disabled 0.3 grey;
  - record: spacing 19, display_num 9.
- The panel script (`tour_world.dta`, `tour_world_details_panel` enter):
  - for a playable event: `song.lst set_provider {tour event_song_provider}`, and focus goes to `song.lst`;
  - for a locked event: `requirements.lst` with the requirement provider, and no focus.
- One row per song slot of the event:
  - a concrete song shows its title;
  - an "any" slot shows `tour_any_song` = "(Choose a Song)".
  - "Make a Setlist" (`(songs any any)`) gives the two "(Choose a Song)" rows seen.
- [I] A random slot shows the mystery text. The mystery-setlist popup was not captured.

---

## 2. Band select row: logo tile (A3-075) [C data + C]
- The band list (`tour_band_sel.milo` `band.lst`) is type `band_chooser`, resource
  `resource/list_band_chooser.milo`.
- Its element `logo` is the mesh `logo.mesh`:
  - colours 0.8 grey, highlighted 1.0;
  - material `logo.mat`, whose diffuse is `logo.tex`;
  - `logo.tex` is a **90 x 90 render target** ("User created patches are rendered into this texture");
  - `logo.rndtex` renders into it.
- For each band row, the band's logo object is drawn into that texture:
  - **if the band has a usable logo patch:** the patch (the band's Art Maker logo);
  - **otherwise:** the shared default logo, `ui/tour/tour_default_logo.milo`. It is a RndDir with one
    full-frame `Tex.tex` + `Mat.mat` + `ScreenMask` (the "BAND LOGO" dashed placeholder seen at x 350..405,
    y 322..377).
  - The game loads that milo once and keeps it.
- The same rule feeds the BAND PROFILE "Logo" box (`logo.rndtex` there, `gd08_audit3_rules4.md` §7).
- Other elements of the row:
  - `name.lbl`;
  - `owner_name.lbl`, `owner_online.lbl`;
  - `rating_stars.lbl`;
  - `rating.pdiff` (difficulty letter + member icons);
  - grouped in `band.grp`.

---

## 3. BAND PROFILE: top songs and the lineup (A3-073)

### 3.1 Top songs [C]
- `tour.dta` profile enter: `{{$this get_top_songs_provider} init_from_band $band}`.
  `init_from_band` asks the band for its **top 5** songs.
- Rows (list type `top_songs`, `resource/list_top_songs.milo`):
  - text normal 0.6 grey, focused 0.8 grey;
  - no highlight, no arrows.
- `name.lbl`, in order of preference:
  1. the song's title from the song library, when the song is known;
  2. else the name stored in the band's record;
  3. else `unknown_song` = "(Unknown Song)".
- `score.lbl`: the stored score as a number with "," every 3 digits.
- **Empty list:** one row whose name is `tour_profile_no_songs_played` = "No songs played", score blank.
- [Q] The order inside the 5 was not traced. Highest score first is the obvious reading [I].

### 3.2 Lineup rows (`lineup.lst`, resource `list_profile_lineup.milo`) [C]
Each row is one band member.
- `user_name`: the member's user name (gamertag).
- `char_name`: the member's character name. The original shows "Ady" here, indented about 55 px (`prof.jpg`).
- `icon`: one character of the icon font, chosen by the member's instrument code:
  - 0 → empty;
  - 1 → "G";
  - 2 → "D";
  - 3 → "V".

  The single local member in the capture shows no icon.
- `status`:
  - members flagged as a regular member → empty;
  - the others → `band_profile_sub` = "Sub".
- `black_bar` mesh: material `black_bar.mat` on the same "not a regular member" rows, none otherwise.
- The members box title is "Members". The stand-ins box lists four "No Stand-In" rows with the four
  instrument icons (`list_profile_standin.milo`).

---

## 4. PLAY CHALLENGE tiles

### 4.1 NEW and IN PROGRESS [C]
- Challenge status (`kTour*` in `macros.dta`):
  - **kTourPlayed (2)** once the challenge has been played;
  - else **kTourNew (3)** if it is in the band's list of new challenges;
  - else **kTourUnlocked (1)** if its prerequisites are met;
  - else **kTourLocked (0)**.
- "In progress" = at least one of its songs played, but not all.
- Tile elements (`list_challenge.milo`):
  - `new` text = `tour_new` ("NEW") and the `newburst` mesh: shown only when the challenge is **not in
    progress and its status is kTourNew**;
  - `in_progress` = "IN PROGRESS": when in progress and status ≠ locked;
  - `name`: the challenge name, only when status ≠ locked and the name is meant to be shown;
  - `album`: the cover art, or the locked art when locked.
- [I] Challenges are added to the new list when a gig unlocks them. The tour_challenge screens report the
  count with `num_new_challenges` / `num_new_challenge_unlocks`.

### 4.2 fade_offset [C data + M]
- UIList field `fade_offset` (system `ui_objects.dta` editor: "Number of elements to fade from beginning/end
  of list", int 0..10). In `challenges.lst` it is **4**:
  - the record reads spacing 90, arrow_showing 0;
  - arrows only when scrolling is possible;
  - arrows on the highlight, highlight always;
  - fade 4, display_num 7, scroll time 0.15.
- Measured (r63 `x/c3..c6.png`, tile centres x 196 / 418 / 640 / 862 / 1084, the selection at the centre):
  - same challenge's label at distance 1: 99.5 % level 115;
  - at distance 2: 95;
  - tile mean 72 → 49.
- Rule [I, fits the numbers]: a slot k positions in from the edge of the visible window (k = 0 at the edge)
  is drawn with alpha **(k + 1) / fade_offset** while k < fade_offset; slots further in get alpha 1.
  - With 7 slots and fade 4: edge slot 0.25, next 0.5, next 0.75, centre 1.0.
  - Check: label 0.5 × 153 + 0.5 × 30 ≈ 92 against 95 measured; 0.75 gives ≈ 122 against 115.
- During a scroll step the alpha follows the slot's moving position [I].

### 4.3 ™ as a superscript [C data]
- The locale writes it as markup: `gtr0` "Fender<sup>TM</sup> Warmups" (and the Fender shop items).
- The size factor is `text_superscript_scale` **0.42** in `config/band.dta` (also `milo_tool.dta`). The
  port's generic `<sup>` rule uses 0.4.
- The run is raised to the top of the line (the original's "TM" sits at cap height, r63 `x/c4.jpg`).
- Ours strips `<sup>` / `</sup>` from challenge names and draws "FenderTM" flat. The label should keep the
  markup and lay it out at 0.42 of the size.

---

## 5. Greyed row text (A3-005 DRUM TRAINER) [C data + M]
- `drum_freestyle.btn` (main.milo) is a BandButton of type `main_submenu_nozbuffer`
  (`resource/button_submenu_nozbuffer.milo`, macro `BAND_BUTTON_MAIN_SUBMENU`).
- Text colour: the button's `custom_colors`, 5 values packed 0x00BBGGRR (the same on all 36 training/options
  submenu buttons):
  - normal 0x000000 (black);
  - focused 0xFFFFFF;
  - **disabled 0x808080 (0.502 grey)**;
  - selecting 0x0080FF;
  - fifth 0.
- The font material colour is 1.0 and lit. The macro's `text_env` is `Environ.env`:
  - ambient 0.451 grey;
  - plus `Light.lit`, colour (1.0, 1.0, 0.502).
- Bar: mesh `highlight.mesh` with `disabled.mat` (colour 0.361 grey, texture `main_submenu_bg_1`), and
  `normal.mat` / `highlight.mat` for the other states.
- Measured (`trsub.jpg`, row y 375..405):

  | | Brightest text RGB | Bar level |
  |---|---|---|
  | Original | 67/65/58 | 50 |
  | Ours | 55/54/50 | 47 |

  - Ours equals 0.502 × 0.451 × 255 = 58 (ambient only).
  - The original adds about 0.07 of light on R/G and half that on B, which is the light's (1, 1, 0.5) colour.
- Rule: light the button text with the full `Environ.env` (ambient + `Light.lit`), not the ambient alone.
  The bar is 6 % too dark for the same reason [I].

---

## 6. Overdrive drain (A3-050): no difference in the drain [M + C data]
- Data: `band_energy (deploy_beats 32)` means a full bar lasts 32 beats. Drain = **1/32 of a full bar per beat
  of the chart's tempo map**, from the deploy moment.
  - `star_power (deploy_rate 0.125)` per measure gives the same rate in 4/4.
- **The audit's "24 beats = 9.47 s" assumed a constant tempo.** We Got the Beat has tempo changes:
  - 150 BPM from tick 48000;
  - 147 BPM from tick 57600.
  - 24 beats from song 48.669 s take **9.76 s** by the tempo map (`tempo.py`).
- Original Overdrive meter (the gold bar on the lower rail, row y 638..652; `odbar.png`):
  - fill x = 379 + 520 × energy px (0.25 → 509, 0.75 → 769; the multiplier disc hides x ≈ 600..680);
  - drain fitted on the clean left segment: **16.22 px per beat in both deploys** (residual 0.1 px), i.e.
    16.22 / 520 = **0.0312 = 1/32 per beat**.
- From that fit:

  | | Bar empty at | Deploy (= empty − beats) | Seen in the original | Ours |
  |---|---|---|---|---|
  | First deploy | 58.52 s (beat 144.95) | 24 beats → 48.76 s | gold track from 48.75 | 48.669 → 58.468 = 24.1 beats |
  | Second deploy | 121.64 s (beat 302.63) | 40 beats (1.0 + the phrase at 112.6 s) → 105.56 s | gold from 105.55 | 105.399 → 121.499 = 40.1 beats |

- So both run 1/32 per beat. The 0.3 s gap came from:
  - the different deploy press times;
  - the gold-pattern detector losing the fading track early.
- **Port: leave the drain as it is.**

---

## 7. A3-047, 060 .. 066

- **A3-047 big club lighting / A3-061 far-shot crowd green** [C data]: see §11.1 for the crowd. Room and stage
  light presets: `world/big_club/big_club_lighting.milo` (`coop_*.pst`, e.g. `coop_chorus.pst` for the
  red chorus).
  - [Q] Preset-by-preset levels against ours not done this round.
- **A3-060 video venue palettes** [Q]: not researched this round.
- **A3-062 crowd meter hold** [C data, rule partly Q]: `scoring.dta` crowd block for guitar Expert:
  - range, free_ride 0.4, note_weight;
  - `initial_display_level` 0.8333, `save_level` 0.8333;
  - `crowd_loss_per_sec` 0.04 (multiplayer drain of failed members), `time_to_return_from_brink` 3.5.
  - The original holds 2.0 s at the first step, ours 0.6 s; the slope after it is equal.
  - [Q] Which of these sets the hold was not traced. The likely candidate is the meter display staying at
    the first step until the rating falls below the displayed level.
- **A3-063 venue brighter when failed** [Q]: no script reacts to the fail state with lights. The camera has
  per-instrument fail categories `BFTB_G/B/V/D_FAIL` (`camera_cats.dta`). Not traced further.
- **A3-064 sustain tail width** [C data]: `track_graphics.dta` gem block:
  - `tail_glow_width` 1.7 (held), `tail_glow_tight_width` 2 (star, not held);
  - `tail_min_amp` / `tail_max_amp` 0.25 / 1.5;
  - `tail_fade_distance` 20.
  - The original's bright core is 16..20 px, ours 5..9.
  - [Q] The unit of the glow width (world units against screen pixels) was not settled. Check what the port
    multiplies 1.7 by before changing the value.
- **A3-065 solo surface / sparks** [Q]: not researched.
- **A3-066 unison box leaves early** [C data, timing Q]: the box is an `EndingBonusDir` (the BRE / unison
  popup) driven by `unison_start` / `unison_end` / `unison_succeed`. Its stay comes from the milo's triggers
  and animations, not from a script timer. Not measured in the milo this round.

---

## 8. Modify Game: padlock, locked rows, spin arrows

### 8.1 Padlock (A3-026) [C data + C]
- The modifier list (type `modifier`, `resource/list_modifiers.milo`) has these elements:
  - `entermodifier`, `name`, `description`;
  - `check_bg` (mesh, `checkmark_bg.png`);
  - `active`: text style `checkmarks`, text "X" when the modifier is on;
  - `locked`: text style **`icons_tour`**, text **"L"** for a locked modifier, i.e. the padlock glyph of
    the tour icon font. The original draws it as a round white-ring padlock, about 30 px, at x ≈ 917.
- A locked row shows:
  - name `modifier_locked_name` = "LOCKED";
  - description empty;
  - "L" in `locked.lbl`;
  - no checkbox (the original shows the padlock in its place, `mg_sheet.jpg`).
- Confirm on a locked row plays `button_error`. Its helpbar is BACK only (`modifiers_screen.dta`).

### 8.2 Which locked modifier is omitted: none [C data + C]
- The row list is row 0 "(ENTER UNLOCK CODE)" followed by **every** entry of `modifiers.dta`, in file order:
  1. mod_nofail;
  2. mod_doublespeed (Breakneck Speed);
  3. mod_choose_venue;
  4. mod_nohud (Performance Mode);
  5. mod_unlockall;
  6. mod_newvenuesonly;
  7. mod_demomode;
  8. mod_awesome.

  That is **9 rows: 4 named, then 4 LOCKED**. The `hidden` flag (only on mod_nofail) does not remove a row.
- The audit's 8 rows came from 7 Down presses (`mg1..mg8`). The 8th still had the focus on the bottom row, so
  one more Down reaches the fourth LOCKED row.
- [Q] Verify with 8 Downs in the original.

### 8.3 Spin arrows (A3-010) [C data]
- Vocal Options `vocalhudtype.lst` is type `spin` (`BAND_SPIN_TYPE`, `resource/list_spin.milo`):
  - arrows `back.mesh` / `next.mesh` (`bug_arrow.mat`);
  - slot `spin.lbl`: normal 0.5 grey, focused yellow (1, 1, 0);
  - record: display_num 1, circular on, arrow_offset 5, **arrow_showing 1 = kListOnlyFocused**, arrows not
    limited to "only when scrolling".
- So both arrowheads show whenever the list has focus, and the list wraps.
- `options_vocal.dta`:
  - Confirm on `vocalstyle.btn` stores the value and **moves the focus to `vocalhudtype.lst`**;
  - Confirm on the list commits and returns the focus to the button;
  - Back undoes and returns.
- The helpbar follows the focus:
  - on the .lst / .sld: `helpbar_cancel` / `helpbar_confirmsetting` ("CANCEL" / "CONFIRM SETTING");
  - on the buttons: BACK / CHANGE SETTING.
- The value is drawn white between grey arrowheads (`gd08_audit3.md` A3-010) because the focused slot uses
  the list's focused colour. The `highlight` colours apply.
- The audio sliders (`mic_gain.sld` etc., type `audio`) use the same focus hand-over.

---

## 9. A3-046 and A3-099

### 9.1 QUIT loading time [C data]
- Pause QUIT > YES → `pause_panel on_quit` → `meta_loading_quit_early_screen`, then:
  1. 3 frames after the transition: the `meta_loading_screen` (the band-silhouette loading screen);
  2. clear the session (leaving early), clear the tour band, reset the config;
  3. autosave wait;
  4. the game mode's `quit_early_screen`.
- **No minimum time in the data.** The loading screen leaves as soon as `{char_cache meta_configure_done}` is
  true (the menu characters are loaded) and the autosave check passes.
- The original was at the main menu within 8 s in the emulator. Ours ≥ 7 s means our menu character load is
  the cost [I].

### 9.2 Move sound on presses that do not move [C data]
- `ui.dta`: `button_toggle` plays on `SCROLL_MSG` (unless the screen's `scroll_sfx` handler returns FALSE)
  and on `FOCUS_MSG` (not during a transition).
- Both messages are sent only when the selection or focus actually changes [I: message semantics].
- So a press at the end of a non-wrapping menu (pause menu top / bottom) is **silent** in the original.
  Ours plays the sound on such presses.

### 9.3 A3-099 Battle of the Bands with modifiers [C data]
- `tour.dta` `tour_no_botb_screen`: the dialog text is `tour_no_botb` when `modifier_online_feature` is
  enabled, else `modifer_mode_denied` = "This mode is disabled due to modifiers.". Then CONTINUE pops back.
- These modifiers disable the online feature (`modifiers.dta`):
  - mod_nofail;
  - mod_choose_venue;
  - mod_unlockall;
  - mod_demomode.
- The same check guards rock_central destinations (`network_connect.dta` `online_feature_disabled_screen`).

---

## 10. Gig guide focus, NEW tags, leaderboards

### 10.1 NEW tag on gig rows (A3-121 / A3-122) [C + C data]
- A world event row shows "NEW" (`tour_new`) when the event's status is **kTourNew (3)** and the row is not
  flagged otherwise. The count "New gigs available: N" counts the events that became new.
- **Event identity:** the original treats two events with the same symbol inside the same block as one
  event [I, fits every observation].
  - A block is a tier in `config/tour_world.dta` (`tier1_1` ...) or a venue-size block in the city file
    (`tour/boston.dta` `small_club` / `big_club`).
  - `tier1_1` holds `random_easy` twice: in the small-club group (Charles Pub, PREREQ_GENERIC_SMALL_CLUB)
    and in the big-club group (The Establishment, PREREQ_GENERIC_BIG_CLUB).
  - The first one unlocked after gig 1 (NEW at Charles Pub). So the Establishment's "Simple Mystery Setlist"
    was already unlocked when the venue opened: **no NEW, not counted**.
  - "Make a Setlist" is `any` in `boston.dta` `small_club` and separately in `big_club`: different blocks, so
    it is NEW at the Establishment.
  - Result: Hungry Like the Wolf, Drain You, PDA (tier1_1 `song6`/`song11`/`song12`) + Make a Setlist =
    **4**, as the original shows. Ours counts the second `random_easy` too (5).
- Battle of the Vans (`unlock_van`, fame town 28) stays locked.

### 10.2 Gig guide focus on entry (A3-117) [C data + M; selection rule I]
- `tour_world_event_panel` refresh selects the band's current event by name (`{tour event}`, set by
  `update_selection` whenever the focus moves). It keeps the scroll offset otherwise.
- The original lands on "Make a Setlist" (the last row, scrolled so Pretend We're Dead is first) after the
  first gig. Ours keeps the played song (Eye of the Tiger).
- So after a gig the original's current event is no longer the played one.
- [I] It becomes the last newly unlocked (NEW) event of the venue. Rule for the port: on returning to the
  guide after a gig that unlocked events, select the last NEW row and scroll so it is visible at the bottom.
  - [Q] Not checked at the second venue.

### 10.3 Leaderboards per instrument, multi-band rows [Q]
- Only the script side was read:
  - the instrument buttons map guitar / bass / drums / vocals to kTrackGuitar / kTrackBass / kTrackDrum /
    kTrackVocals (`leaderboards.dta`);
  - the filter cycles kByAll / kByFriends / kByLocal;
  - Career shows when `get_song_sym` = career.
- The providers that fill the rows are in the executable and were not traced this round.

---

## 11. big_club_08 crowd and the created rocker's arms

### 11.1 Why the original crowd is green [C data]
- `world/big_club/big_club_char.milo`: `crowd.grp` uses environ **`crowd_group.env`**:
  - ambient 0.153;
  - two point lights, **not animated by any `big_club_lighting.milo` preset** (no preset names them):

  | Light | Position | Colour (r, g, b, a) | Range |
  |---|---|---|---|
  | `crowd_stage_floor_top.lit` | (−3.8, −367.9, 409.4) | **(1.58, 4.00, 0.77, 0.77)** | 350 |
  | `crowd_stage_floor_bottom.lit` | (12.6, −161.9, 99.8) | **(0.40, 1.00, 0.84, 0.84)** | 360 |

- Both are green-dominant, the top one at 4x intensity on green. That is the crowd's green wash near the
  stage (A3-061: 5 % green-dominant lit pixels in the original, 1 % in ours).
- `gd08_venue_light.md` B.3 tells the port not to light crowd rows with crowd_group.env. That was drawn from
  small-club traces, where crowd_group.env has no coloured lights.
- [I] In the big club the green must reach the crowd: either the billboards are drawn under crowd_group.env
  (the WorldCrowd environ is set, so the impostor material uses the environ), or the 3D rows are.
  - [Q] Settle with one GPU trace of a big_club far shot: look for a light constant (1.58, 4.0, 0.77) on the
    crowd draws.
- Frame-rate independence: the crowd clips, the light presets and the drain all run on song time / beats.
  A3-061's "20 % less motion" was measured at 0.2 s spacing, so it does not depend on frame rate.
  - [Q] The cause (clip choice or playback rate) was not traced.

### 11.2 Created rocker upper-arm width [C data, values Q]
- Body shape comes from the character's `deform` clip (CharClipSamples). It has 5 samples placed on the
  (weight, height) square:
  - sample 0 at the centre (0.5, 0.5);
  - 1 at (1, 1);
  - 2 at (1, 0);
  - 3 at (0, 1);
  - 4 at (0, 0).
- The rocker's (weight, height) picks the triangle around the centre and blends the 3 samples
  barycentrically.
- The samples key the outfit's `exo_*` girth bones. The outfit meshes follow them through their MeshDeform
  weights.
- **The upper-arm width is the exo upper-arm bones' scale from that blend.**
- Check list:
  1. the created rocker's weight (the creator's default body is the chosen `characters.dta` creator entry,
     e.g. `contestant_number_one` weight 0.25, height 0.0, `gd08_audit3_rules4.md` §6; ours defaults to 0.5);
  2. the triangle choice;
  3. the exo bone keys of samples 0..4.
- [Q] The per-sample bone values were not extracted this round.

---

## Not done / open
- No Xenia run this round. All [M] values come from captures already on disk (`fa/orig/nC`,
  `fa/orig/nB_g_bc08`, `fa/orig/st`, r63 `x/`).
- The autoplay patch was left untouched (is_enabled = false). No Xenia process is running.
- Open:
  - 1.3 the skinning fault;
  - 3.1 top-songs order;
  - 7 (A3-060, 062 hold rule, 063, 064 unit, 065, 066);
  - 8.2 one-Down check;
  - 10.2 second-venue check;
  - 10.3 leaderboards;
  - 11.1 trace;
  - 11.2 bone values.
