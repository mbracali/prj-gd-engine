# gd08 audit 3 - rules, part 2 (open questions from fix batch 1)

Companion to `docs/spec/gd08_audit3.md` and `docs/spec/gd08_audit3_rules.md`. This part answers the open
questions left after fix batch 1. Behaviour and plain math only.
Sources: the disc's scripts (quoted by file and key), milo contents (object names), behaviour of the
original executable (stated as rules), and a new Xenia session on 2026-12-29 (drum controller, saved band
"Chewed-Up Interface", rocker Ady, $125). "Measured" = seen in the running original. "Inferred" = read
from data or behaviour and not seen on screen.

---

## 1. Tutorials (A3-012)

### 1.1 What draws what
- The tutorial screen's panels are drawn in this order (`tutorial/guitar_tutorial.dta`,
  `tutorials_guitar_main_screen`; drums and vocals are the same with their own main panel):
  preload panels, `tutorials_background_panel`, `game` (the track and the 3D game), `tutorials_state_panel`,
  `tutorials_tv_screen_panel`, `coop_track_panel` (the HUD), `tutorials_tv_overlay_panel`,
  `tutorials_guitar_main_panel`.
- The three tutorial panels (`TutorialBackgroundPanel`, `TutorialTVScreenPanel`, `TutorialTVOverlayPanel`)
  hold no scene of their own. When the main tutorial panel enters it registers itself as their source.
  On draw, each one looks up named groups in the main panel's loaded directory and draws the ones it finds,
  in this order:
  - background panel: `background.grp`
  - TV screen panel: `tv_screen_specific.grp`, `tv_screen.grp`, `tv_screen_generic.grp`
  - TV overlay panel: `tv_ui_overlay_specific.grp`, `tv_ui_overlay.grp`, `tv_ui_overlay_generic.grp`, `tv_overlay.grp`
  A missing group is skipped silently.
- The main panel's directory comes from the tutorial mode (`config/modes.dta`):
  guitar `tutorial/guitar_tutorial_righty.milo` or `..._lefty.milo` (PanelDir `guitar_tutorial`, which
  includes `guitar_tutorial.milo`, which includes `tutorial.milo` and `guitar_tutorial_audio.milo`, camera
  `ui.cam`); drums `drum_tutorial_righty` / `_lefty`; vocals `vocals_tutorial_scrolling` / `_static`.
- `tutorial.milo`:
  - `background.grp` = `tutorial_bg_screen.mesh`, `blacksquare`, `colorbars.mesh`, `whitesquare.mesh`,
    `blackdot_parent.grp`, `tutorial_bg.mesh`, plus the anims `colorbars_off.tnm`, `whitesquare_off.tnm`.
    The CRT / desk / VCR picture is the 2D texture `tutorial_bg.tex`. Textures `0-8` .. `8-8` are the VCR digits.
  - `tv_screen_generic.grp` = `tutorial.grp`, `tv_score.grp`, `tv_labels_generic.grp`.
  - `tv_overlay.grp` = `tutorial.grp`, `tv_overlay_sub.grp`.
  - `tv_overlay.mov` plays `image/tv.xbv` into `tv_overlay.tex` (the scanline / glass overlay).
    `tv_overlay.trg`: on `ui_enter`, play the movie, looped.
- `guitar_tutorial_righty.milo`: `tv_screen_specific.grp` = `tutorial_guitar_righty.grp`, `tv_guitar.grp`,
  `tv_guitar_tune.grp`; `tv_ui_overlay_specific.grp` = `tutorial_guitar_righty.grp`, `tv_arrows_righty.grp`.
  `HideAll.trig` hides the labels banner / info / part / score / tv_banner / tv_demo / tv_info / tv_part /
  tv_score and `blackdot.grp`.
- `track/trackpanel.milo` `tutorial_setup.trig` hides the HUD's `star_meter_multiplier`, `scoreboard` and
  `crowd_meter`; its reverse trigger shows them again.
- `tutorial_background.milo` (WorldDir `store_rock`) is not used by anything. Do not load it.

### 1.2 How the track gets "into the TV"
Two property anims, frames 0..30, two keys each (linear):
- `track/trackpanel.milo` `tutorials_tv_camera.anim`: HUD camera `Cam.cam` y_fov 34.52 -> 60.0 degrees,
  and `screen_rect.y` 0 -> -0.095.
- `track/tracksystem.milo` `tutorials_game_camera.anim`: game camera `game.cam` y_fov 21.05 -> 36.59 degrees,
  and `screen_rect.y` 0 -> -0.095.
Frame 30 is the "in the TV" state; frame 0 is full screen. By the tan ratio the track is drawn about
0.56x (game) and 0.54x (HUD) its normal size and 9.5 % of the screen height higher.
`tv_state` (`globals/tv.dta`): 0 = track full screen (TV off), 1 = colour bars, 2 = white screen. All periods
are macros in `tv.dta` (TV_PAUSE_DURATION 1.0 s; bars on 0.15 / 0.30 s; off 0.2 / 0.37 s; label fades
0.05 / 0.1 s).

### 1.3 Lesson flow and the main panel's native commands
The lesson flow itself is script (`tutorial/tutorial*.dta`, `tutorial_state.dta`). The commands it needs:
- `fade_song_out sec`: fade the song to -30 dB over `sec`. `fade_song_in`: back to 0 dB.
- `start_autoplay_bre period flag` (guitar 0.2 / FALSE, drums 0.7 / TRUE): for each of the 5 lanes, the next
  hit time = now + uniform(0, period). When it is due, the lane is hit as if by the player (with the hit
  sound if `flag`), the lesson's hit counter goes up (it starts at 5), and the lane gets a new random time.
  `stop_autoplay_bre` stops it.
- `enable_controller` / `disable_controller`: turn the player's input on / off.
- `start_ambient_loop`: plays `tutorial_amb.cue`.
- Lesson time is in seconds (song clock ms x 0.001).
- Input: Start from the tutorial player (when not paused) pushes `tutorials_pause_screen`. Back is not
  allowed (`allow_back FALSE`).

---

## 2. Shop cameras (A3-072, A3-107)

### 2.1 CHANGE CAMERA ANGLE
- `select_cam cat`: base = `cat`, index 0, shot `<cat>.shot`.
- `select_next_cam` (the CHANGE CAMERA ANGLE button): index + 1; try, in order, `<cat>_<n>.shot`,
  `<cat><n>.shot`, `<cat>0<n>.shot`, `<cat>_0<n>.shot`. If none exists, wrap to index 0 (`<cat>.shot`).
  The cut is immediate (no blend).
- `has_multiple_cameras` is true when index >= 1 or a next shot exists.
- Camera category = the outfit category's `(cam X)` if it has one, else the category name:
  `eyes`, `lips`, `facehair`, `glasses`, `earrings`, `piercings` -> `heads`; `hands` -> `wrist`;
  instruments `bass` / `guitar` -> `guitar`. Set by script: `idle`, `closeup_idle`, `enter`, `tattoo_idle`,
  `hair`, `makeup`; patch select uses `tattoo_front` / `tattoo_left` / `tattoo_right`; the creator uses the
  practice-space cameras `creator` / `creator_heads`.
- Measured (drum shop): five presses step through 5 different views and the 6th is the first again
  (drum, drum01..04).

### 2.2 Shots in `ui/shop/space/store.milo` and the rocker clip each one plays
| shots | rocker clip |
|---|---|
| closeup_idle, enter, idle, tattoo_idle | shell_idle |
| drum, drum01-04, drum_front | hold_instrument (+ `band_instrument.env`) |
| guitar, guitar01-03, guitar_front; mic, mic01-02 | hold_instrument |
| feet | show_shoes |
| feet01, feet02; gloves | show_wrists |
| feet03 | show_torso_back |
| hair, hair01-03 | tattoo_hair |
| heads, heads01-02; makeup, makeup01-02 | tattoo_face |
| legs, legs01 | show_shoes |
| legs02-05 | show_torso_back |
| rings, rings01-02 | show_rings01 |
| rings03-04 | show_rings |
| tattoo_front, 01-02; torso_front | tattoo_chest |
| tattoo_left, 01-02 | tattoo_arm_left |
| tattoo_right, 01-02 | tattoo_arm_right |
| torso, torso01 | show_torso |
| torso02-07, torso_back, torso_left, torso_right | show_torso_back |
| wrist, wrist01-02 | show_wrists01 |

Cycle lengths: torso 8, legs 6, drum 5, rings 5, feet 4, hair 4, guitar 4, heads 3, wrist 3, mic 3,
makeup 3, each tattoo side 3.

---

## 3. Shop rules (A3-069, A3-070, A3-101, A3-104, A3-106)

### 3.1 Money format
`fmt_money n` = the localized `general_cash_format` ("$%s") with `n` in digits, the `locale_separator` (",")
inserted every 3 digits from the right, and a leading "-" if negative. Measured: "$13", "$125", "$19,798".

### 3.2 Item list content and order
- Order (unless the category has `(sort FALSE)`; heads have it, so heads keep data order): cost ascending,
  then the displayed name (ui_name token if present, else the outfit token), case-insensitive.
- Clothing / hair / make-up (outfit lists): skip `(exclude TRUE)`; `(shop_category X)` must match the panel's
  category; in the creator skip `(creator FALSE)`; `none` only when the category allows none; My Closet lists
  owned items only; the genre must match the store's genre; `(filter heads)` keeps only outfits whose name
  starts with "<current head>_" (facehair, eyes, lips).
- Instruments (lists of groups, `char/instruments.dta`): a group is listed if (shop mode and it has a cost)
  or it is owned. Reward kits with no cost (`rewarddrumgold/silver/clear`, mic gold/silver/clear) appear only
  once owned.
- Every entry is listed whatever its price. Measured (drum shop, $125): the list wraps; Up from "Hobo Crate
  Kit" $13 goes to "Baroque Stage Kit" $19,798 (the most expensive), Down comes back to Hobo.
- On a drum controller the item list moves with the yellow pad (up) and blue pad (down); the D-pad does not
  move it (measured). The audit's "Hobo is the only kit" came from pressing the D-pad.
- Drum groups and costs: trash ("Hobo Crate Kit") 13, generic 599, rust 849, ludclassic 5070, dw 6280,
  pearl 6599, ludvista 7299, electronic 10000, goth ("Baroque Stage Kit") 19798.

### 3.3 Item card
Labels in the card: `outfit.lbl` (name), `outfit_cost.lbl`, `outfit_bought.lbl`, `outfit_desc.lbl`.
- Price: shown only when the item is NOT owned and has a cost; text = fmt_money(cost).
- "Purchased" stamp: shown when the item is owned and has a cost (and the panel is not in a no-stamp mode).
- Free items (cost 0, e.g. all EYES make-up): no price line at all; the description sits in its usual place.
  `[none]` has no price and no description. Measured: "Stardust", "Conjunctivisual", "Smoke Rings", "[none]".
- Cannot afford (not owned and money < cost): name, price and description all switch to their red
  ("disabled") state, and the description text is replaced by `shop_cant_afford_text` ("You can't afford this
  yet. You need to get back on the road and earn more money."). Measured: price red ~(220, 20, 30); the
  yellow name bar was dimmer in the grab (about half brightness; not confirmed as a rule).
- Otherwise the description is the token `<item>_desc`.
- Helpbar right action:
  - the item has a group (finish) choice: "CHOOSE FINISH" (`shop_hb_choosegroup`) (measured on Baroque Stage Kit);
  - not owned: "PURCHASE";
  - owned with a colour configuration: "CHOOSE COLOR"; owned without: "SELECT".
  Plus "ADD ART" (`shop_hb_patch`) when the item takes art and is owned, and CHANGE CAMERA ANGLE when the
  category has more than one camera.
- Purchase flow (script, `ui/shop/outfit.dta` / `shop.dta`): not owned and cost > money -> money error
  screen; has a group choice -> group select; has a colour configuration -> colour select (main, then
  detail) -> confirm; already worn -> "that's what you have NOW"; not owned with a cost -> Purchase? confirm;
  otherwise wear it.

### 3.4 Art Maker (TATTOOS / FACE PAINT, A3-101) - measured
- SELECT ART: a vertical list of art slots on the left ("NEW" for empty slots), title "SELECT ART"; the
  focused slot is drawn in a framed silver box with arrowheads above and below; the list keeps the focused
  slot in the middle once scrolled. Helpbar BACK / CHANGE CAMERA ANGLE / SELECT.
- First entry shows a help page "USING THE ART MAKER" (helpbar CONTINUE).
- Then "Select Layer": a preview square at the top, then the list "(NEW)" plus one row per layer, newest
  first, each row "<n>) <STICKER NAME>" with the sticker's icon.
- "(NEW)" -> "Select Art Category" (artist rows with an icon, e.g. AARON DEMUTH, ADAM CARRIUOLO,
  DARE MATHESON) -> "Select Art" (sticker rows with icon) -> the layer menu.
- Layer menu (header = the layer row): MODIFY / SELECT LAYER / NEW LAYER / COPY / RE-ORDER / DELETE / FINISH.
  NEW LAYER and COPY are disabled when no free layer slot is left.
- MODIFY: MOVE / ROTATE / SCALE / COLOR / WARP / FLIP / CHANGE ART / DONE (helpbar BACK / MODIFY STICKER).
  MOVE shows a box "Move Sticker" with a stick icon, helpbar CANCEL / CONFIRM.
- COPY adds a copy as the next layer number and returns to Select Layer with the new layer focused.
- Layer count: 13 layers were made; at 13 the "(NEW)" row was no longer listed, but the emulator froze at
  that moment, so 13 as the maximum is not confirmed. The free-slot rule: the first layer slot without a
  sticker, or none if all are used.
- Move / rotate / scale per frame (dt capped at 1/30 s), per axis velocity v:
  dead zone 0.1 (|stick| < 0.1 counts as no input); input opposite to v sets v = 0; no input: v *= (1 - 30 dt);
  input from rest: v = +-0.1; held input: v *= (1 + 8 dt); clamp |v| <= 1.
  Position += 6 v, clamped x in [-250, 250], y in [-200, 200]. Rotation += 6 v (degrees).
  Scale x / y += 0.15 v, clamped to [0.3 / base, 5.0 / base] (x may go negative = mirrored range). Warp += 0.3 v,
  clamped [0, 50]. Base size 1 unless set. FLIP: D-pad up/down flips Y, left/right flips X.

---

## 4. Calibration (A3-025)

- Helpbar: the screen's helpbar wins. The panel's enter state sets BACK / SELECT / option, but the screen's
  helpbar (CANCEL, SET LAG MANUALLY, CONTINUE) is applied after it, so that is what shows first. Later state
  changes do apply: calibrating = BACK only; success = BACK + SELECT.
- Test parameters (`ui/calibration/calibration.dta`):
  - normal: 32 hits, drop the 8 lowest and the 4 highest, beat every 605 ms, max spread 75 ms;
  - hardware sensor test: 24 hits, drop 3 and 3, beat every 455 ms.
- Beat sound: stream `sfx/streams/sync_clap.mogg` (hardware test: `sync_beep.mogg`), restarted every cycle
  at the calibration volume.
- Each hit's sample = hit time minus the nearest beat time (ms).
- Result: sort the samples ascending, average samples from index `bottom` to `count - top - 1`,
  then floor(avg + 0.5) ms.
- Pass if count >= num_hits - top - bottom AND (largest kept - smallest kept) < 75 ms. Pass stores the new
  lag; cancel restores the old value.
- Manual: steps of 5 ms (snapped to multiples of 5), range -300..300. Quick slider: 15 steps x 5 ms.
- Complete screen: `audiospeaker.mnm` / `strum.mnm` loop frames 0-4, period 0.5 s.

---

## 5. Band select focus, shop colours in game

- SELECT YOUR BAND focus on entry: the row of the last band used if it is still listed; else the first band
  row; else row 0 "(START A BAND)". Measured: with the saved band the highlight is on "Chewed-Up Interface",
  not on START A BAND. So after the in-process restart the port must land on the band row.
- Measured row look: "(START A BAND)" + "Start a band and rock the world!", header "Tester's Bands" (green
  icon), band row with the BAND LOGO box, name, and the member icons; helpbar BACK / VIEW PROFILE / SELECT BAND.
- Shop colours: each outfit stores `(colors main detail)` palette indices on the rocker. The game's outfit
  loader uses the same values, so in-game the rocker wears the colours chosen in the shop (inferred; not
  checked in a gig).

---

## 6. Character creator (A3-083, A3-084, A3-088)

- Value labels: the localized `ui_name` token if the outfit has one, else the outfit name token. Examples:
  `male_head_13` "Hero", `youngozzy_resource` "Curtained", `none_facehair` "Clean Shave".
- Heads keep data order (head_12, 2, 10, 1, 13, 3, 4, 11, 9, 5, 6, 14). Hair is sorted by cost then name
  (`none`, cost 5, "Chrome Dome", first). Facial hair is filtered to the current head's prefix.
- Eye colour popup: `eyecolor_panel` with `color_select.milo` and the character's `eye_color_palette`.
  Skin: the body's skin palette. Hair / facial hair: CHOOSE MAIN COLOR then CHOOSE DETAIL COLOR popups (same
  colour popup as the shop: 5 swatches between arrowheads, white frame on the current one, live recolour).
- CHANGE CAMERA ANGLE: cycles the practice-space shots of the `creator` / `creator_heads` category with the
  same next-shot rule as the shop (2.1). The audit counted 4.
- Random new rocker: `request male|female` takes a template from `config/characters.dta` (creator: male
  `contestant_number_one`..`five`, female five). It uses entry (stored random index mod 5), then draws a new
  random index on every request, so consecutive new rockers differ. The template gives attitude,
  skin / eye / eyebrow colour indices, height and weight (0 / 0.25 / 0.5 / 0.75 / 1), and the full outfit
  with colours.

---

## 7. Lobbies (A3-041, A3-042, A3-043, A3-080, A3-112)

### 7.1 CHOOSE CHARACTER list
- Tour: "(Create New)", header "MY BAND MEMBERS", the band's characters (by name, case-insensitive), header
  "MY CHARACTERS", the profile's other characters (by name). Measured (drum slot, band with one member):
  `[Create New]`, `MY BAND MEMBERS` (grey header), `Ady` (focused, yellow bar). A character already listed as
  a band member is not repeated, and an empty section has no header.
- Other modes: "MY CHARACTERS" (if there is a profile), header "SESSION MUSICIANS", "(random)", then the
  selectable prefabs (`(selectable TRUE)`) not used by another player in the session, sorted by their name
  token (`prefab_<id>`), case-insensitive. The 20: Buzzsaw, Nicky Overdrive, Earl Stephens Jr.,
  Mothership Q, Fritzi Kostopoulos, Dora Sullivan, Penny Twilight, Grace Williams, Mekon Gemini,
  Heather Moonbeam, Maynard Winter, Ol' Smokey, Megan Scott, American Phil, The Duke of Gravity,
  Moosejaw Boudreau, Sir Thomas, Sharky, Quentin Lance, Penelope McQueen.

### 7.2 Lobby slots
- Band lobby slots in order guitar, drum, vocals, guitar (`COOP_SLOTS_ORDER`). Measured (Tour, drum pad):
  four slots, the empty ones "Connect Controller" with the instrument icon in a dark circle; the slot of the
  joining controller's instrument shows a green button + "Join" with a white circle icon. After joining: the
  rocker stands in that slot, the top tag shows the profile name and the instrument icon, then the
  CHOOSE CHARACTER popup. When ready: "PRESS START TO CONTINUE" bar.
- Tug of War / Score Duel (head-to-head arrangement): `band_only_slots.grp` hidden, `h2h_slot0.tnm` and
  `h2h_slot1.tnm` set to frame 1 (the two slots move to their head-to-head places), and the slots have no
  fixed instrument. Band lobbies use frame 0 and show the band-only slots.
- A second controller: its button press joins the slot of its own instrument type (local user is added to
  the session); it then gets its own CHOOSE PART (guitar / bass) and CHOOSE CHARACTER. Its Confirm acts on
  its own slot only; it never starts the tour for player 1. Only the session leader's Start continues.
- Lobby slot states (groups in `matchmaking.milo`): `join.grp`, `sign_in.grp`, `guest_not_first.grp`,
  `remote_only.grp`, `no_instrument.grp`, `user_name_list.grp`, `user_name_joined.grp`,
  `bottom_choose_part.grp`, `bottom_choose_char.grp`, `finding.grp`.

---

## 8. Tour screens (A3-073, A3-074, A3-095, A3-115, A3-116, A3-118, A3-119, A3-120, A3-122)

### 8.1 Where CONTINUE TOUR / PLAY CHALLENGE land
- CONTINUE TOUR: if a hint is pending, the hint's screen; else, if the band can leave its home town, the
  town list (`tour_world_town_screen`); else if it can leave the home venue, the venue list
  (`tour_world_venue_screen`); else the gig guide (`tour_world_event_screen`).
- PLAY CHALLENGE: hint screen if pending (first time: `tour_challenge_welcome_screen`), else the tier list
  (`tour_challenge_tier_screen`), or straight to the challenge list when asked to skip the tiers and the band
  has no tier choice yet.

### 8.2 PLAY CHALLENGE
- Tier list ("Select Challenge Difficulty", camera `coop_select_sel_dif` in the practice space). One row per
  difficulty tier with three texts:
  - name: the tier's name if any challenge in it is unlocked, else "(LOCKED!)";
  - status: "%i of %i completed" (challenges played / challenges in tier) if unlocked, else
    "Play more challenges to unlock this tier!";
  - "NEW" if any challenge in the tier is new.
  Confirm on a tier with nothing available plays `button_error`.
- Challenge list (title = the tier name): per challenge the name (only when it is unlocked and it shows its
  list name), "NEW" when new and not in progress, "in progress" text (`tour_challenge_in_progress`) when it
  is the band's current challenge, and the cover art. Confirm on a locked one plays `button_error`.
- Challenge details: name, description ("%i Songs, %s"), song list; if requirements are not met, the
  requirement list; else the unlock box: "%i new challenge!" / "%i new challenges!" and the character
  unlock line. When played: number of players and difficulty icons and "stars/total". Confirm (helpbar
  PLAY) goes to `tour_challenge_seldiff_screen` (practice space background); not met: `button_error`
  and the requirement rows animate.
- Data: `tour/tour_challenge.dta` (e.g. band0 tier 0, 3 songs, min 2 players, $7 per star; band1 tier 1 needs
  band0; money per star by tier 7/10/15/20/30/40/60).

### 8.3 BAND PROFILE (`tour_profile_panel`)
Tabs: summary, roster, stats, battle history (battle history disabled when offline). Summary shows
"Formed on %s in %s by %s" (`band_profile_creation_info`, date "Formed on %d %s, %d"), the motto
("[No quote entered]" if none), the band logo, fans ("%s" fans via the score format), stars (world fame),
total score, career score ("%s Career Score"), star rating, top songs list. The change-name box shows only
with write permission. VIEW PROFILE on the band select screen opens this panel for the focused band
(read-only for other profiles).

### 8.4 Map: city list, venue list, gig guide
- City list: rows from the town provider; the visible count is made even. Tooltip: fans "N" and "/total"
  for the town, number of new gigs ("%i new gigs") hidden when 0. Confirm on a locked city: `button_error`.
  Helpbar: Return to Practice Space / Select City (+ Call Manager when there is a next item / all items).
- City and venue list rows have three texts: name; "NEW" (`tour_new`) when the row's status is New and it is
  not excluded; and an icon column that is the padlock glyph "L" (icon font) when the status is Locked, else
  the row's item icon text (status values: locked 0, unlocked 1, played 2, new 3).
- Venue list (CHOOSE VENUE): the background map zooms in. Right side: unlocked venue = `summary_unlocked.grp` with stars "N" and "/total " and the
  new-gig count; locked venue = `summary_require.grp` with the requirement list. Confirm on a locked venue:
  `button_error` and the requirement rows animate; it does NOT open the venue.
- Requirement rows (shared by venues, gigs and challenges): each row has a met flag, an icon and a text:
  - stars (world): met "N"; not met "%s more" (`tour_more_stars`, needed - have);
  - stars in a town: met "%s in %s" (have, town); not met "%s more in %s" (needed - have, town);
  - fans: met "%s fans"; not met "%s more fans" (needed - have);
  rows not met are drawn in the list's unmet state.
- Gig guide (`tour_world_event_panel`): venue name and description tokens, event list rows: name; a stars
  column and a fame column (for a multi-gig event: "*" and "%i/%i" of its parts, inferred); "NEW" when the
  status is New; item icon text; song count. Scrolling plays the
  preview of the gig's first song when it is unlocked and has exactly one song. Helpbar: Leave Venue (or
  Return to Practice Space) / Choose Setlist / View Setlist.
  - Confirm on an unlocked gig: if the setlist has open slots ("Make a Setlist" gigs), go to the song list in
    setlist mode; else confirm the gig and go to the difficulty screen. Locked gig: open the details.
  - Option (VIEW SETLIST): opens `tour_world_details_screen`: gig name, award item (if not owned), and either
    the song list (playable) or the requirement list (locked; helpbar BACK only). On a locked gig the details
    must still show the requirements (A3-122).
- Hints: before showing the gig guide the pending hint is shown first. `tour_world.dta` hints:
  welcome, first_event (once), new_venue (once, `tour_world_firstvenue_screen`, text `tour_band_firstvenue`
  with the venue name), new_item, item_available (once), first_manager (once), first_fans_lost (once),
  buzz caps, lose_staff, new_staff. Confirm advances the hint and goes to the tour screen again.

### 8.5 Make a Setlist (A3-116)
- In setlist mode the song list's left panel shows the gig's setlist; the next open slot is focused.
  Each chosen song fills the next open slot and the list stays; when no open slot is left the setlist is
  finalised and the game moves on to the difficulty screen. In tour mode Start cannot finish early.
- A held Confirm on a header adds all its songs (result: all added -> move on; none -> "fail add header";
  too many -> "too big"; some -> "incomplete").

### 8.6 New-venue offer page / moments (A3-120)
- After the difficulty screen, in a world gig that is not a battle, if the band has a pending "moment"
  (`next_moment`), the game shows `tour_world_moment_screen` before loading: picture
  `ui/tour_world/moments/<moment>_keep.png`, title token `<moment>`, description `<moment>_desc`; an
  "opportunity" moment shows YES / NO (`opportunity.grp`), otherwise the gig's song and by-line
  (`not_opportunity.grp`). The choice is stored, then the game loads.
- The "new venues unlocked" line is on the gig-complete page: "New venues unlocked: %s" with `get_venue.cue`.

### 8.7 CHOOSE DIFFICULTY background
- World gigs use `tour_world_seldiff_screen`: panels = the tour map background (`tour_world_bg_panel`, the
  city map), the difficulty panel and its border. Challenges use the practice space instead.
- Back from it: battle -> battle details; no song picked -> gig guide; else the song list.
- Marathon gigs (those with a warning screen) go to `tour_world_marathon_screen` first (the 84-song warning).

---

## Notes on the Xenia session (2026-12-29)
Drum controller (pad subtype 8), Local Tour, saved band "Chewed-Up Interface", rocker Ady, $125.
Grabs under `~/gd-scratch/gd08/r61/x/` (m7 band select, m9 choose character, p2/p3 drum shop and list
wrap, p4 can't-afford card, p5 drum camera cycle, p7 free make-up cards, p8-p17 Art Maker).
The emulator froze in the Art Maker after the 13th layer. Xenia was stopped afterwards; the patch file and
config were not changed (autoplay off).
