# gd08 audit 3 - rules, part 4 (open questions from fix batch 4)

Companion to `gd08_audit3.md` and `gd08_audit3_rules.md` .. `rules3.md`. This part answers the nine open
questions left after fix batch 4. Behaviour, plain math, measured values and disc-data names only.

Tags:
- [M] measured in the running original (Xenia, 2026-12-29, session r63, or an earlier capture named).
- [C] read from the original's code or disc data and stated as a rule.
- [I] inferred, not seen on screen.
- [Q] open.

Scratch: `~/gd-scratch/gd08/r63/`. It holds the stills (`x/*.jpg`), the GPU frame traces as draw lists
(`x/hair_dl.txt`, `x/hub_dl.txt`, `x/gender_dl.txt`) and the parsers (`spots.py`, `spot3.py`).

---

## 1. Panel spotlight beams (practice space hth_enter, store hair close-up)

### 1.1 What the original shows [M]
Spotlight beams draw as "depth volume" passes: a quarter-size density map (320x180), then one volume
draw per spotlight, then a composite in the post. Count of beam volume draws in each traced panel frame:

| Frame (screen, shot) | Session | Beam volume draws |
|---|---|---|
| Store, HAIR SALON close-up (`hair.shot`) | r63, today | **0** |
| Practice-space hub (CONTINUE TOUR menu) | r63 | **0** |
| Choose Gender (`creator`) | r63, after visiting the shop | **0** |
| Band lobby (`coop_enter`) | c49 | **0** |
| Rocker Maker (two frames) | r57 | **0** |
| Choose Gender, Rocker Maker, band lobby, one more maker frame | r57 | **11 each** |

Observations:
- The same screen (Choose Gender, the lobby) has beams in one session and none in another. So no per-shot
  flag, per-spotlight showing, near-camera cull or distance fade decides it.
- When the pass runs, the count is **11 on every screen**, whatever the camera. Spotlights outside the view
  are drawn too. Their volumes simply cover no pixels. Frustum culling does not pick the beams.
- None of today's frames (store close-up, hub, Choose Gender) drew a beam, and the store hair close-up never
  showed the red band or bright wedge that ours draws.

### 1.2 The rule behind it [C]
- **Queueing.** Every lit spotlight that draws in a frame joins one global queue. Lit means:
  - showing;
  - beam flag on (on for every record on the disc);
  - colour-owner colour × intensity, each channel rounded to 8 bits, not black.

  A queued spotlight with beam length > 0 gets a volume.
- **Only the selected spotlight drawer runs the beam pass.**
  - There is one globally selected drawer.
  - The selected drawer runs the density map, the volume draws and the composite after the world. It runs
    them only when the queue is not empty and the drawer is showing.
  - The pass clears the queue when it finishes.
- **Which drawer is selected:**
  - A SpotlightDrawer becomes the selected drawer **when its milo finishes loading**. The last drawer loaded
    wins.
  - When the selected drawer is deleted (its milo unloads), a built-in default drawer is selected instead.
  - The messages `select` / `deselect` exist, but no script on the disc sends them.
- **UI milos with a SpotlightDrawer:**
  - `ui/practice/practice_space.milo` (total 1.0, base_intensity 2.0, smoke 1.0);
  - `ui/shop/space/store.milo` (1.0, 2.0, 1.0);
  - `ui/tour_world/tour_world_map.milo` (1.0, 8.0, 0.5);
  - `ui/loading/template_drummer_box.milo` (the loading screen, 0.6, 0.1, 0.4).

  Every venue world also has one.
- So whether the panels show beams depends on the load history: which drawer milo loaded last, and whether
  it has unloaded since. Loading screens and shop visits load and unload drawer milos. In today's normal flow
  (boot, tour, lobby, hub, shop, back) no panel frame had beams. [M]
- [Q] Why the built-in default drawer draws no volumes (today's frames had a non-empty queue and the default
  drawer selected) was not traced. It may be its showing flag or its zero parameters. Either way the
  observed result is "no beams".

### 1.3 What the port should do
- **Draw no beam volumes or beam sheets in the UI panels** (practice space, store, tour map). That matches
  every frame traced in the normal flow, the store close-up included. It removes the red diagonal band
  (Spotlight04 / 05 colour (1, 0.275, 0.176), cones down from z 90.8) and the bright wedge.
- Venue beams in gameplay are unaffected: the venue's drawer loads with the venue, after any UI drawer, and is
  selected.
- If later work wants the r57-style panel beams, do not use a per-shot rule. Use the "selected drawer = last
  loaded drawer milo, default after it unloads" rule.

### 1.4 Consistency with `gd08_render_misc.md` D
- D.1 (the drawer proxy `beam_dust.grp` never goes into the picture) still holds.
- D.3's open point ("the lobby queued nothing, so colour / beam flag / drawer showing must differ") is
  answered differently:
  - the queue is filled on every screen;
  - what differs is **whether the selected drawer runs the pass**;
  - D.2's Choose Gender trace (r57) came from a session in which it did.
- D.3's sphere table no longer decides anything: the pass, when it runs, draws all 11.

Spotlights against the panel cameras, for reference (`r63/spot3.py`; IN = sphere at least partly in view):

| Spotlight | Colour × intensity | hth_enter | coop_enter | creator |
|---|---|---|---|---|
| Spotlight02 | white × 0.2 | IN | IN | out |
| Spotlight04 | (1, 0.275, 0.176) × 1.0 | IN | out | IN |
| Spotlight05 | (1, 0.275, 0.176) × 0.5 | IN | behind | IN |
| Spotlight06 | (0.98, 0.96, 0.35) × 0.03 | IN | IN | out |
| floor_spot_B / floor_spot_left | beam length 0 / intensity 0 | never a volume | | |

hth_enter camera: position (181.7, -4.4, 104.5), looking (-0.04, 0.998, 0.036), fov 0.489, near 10.

---

## 2. Shop close-ups (tattoo_* / hair / heads / makeup clips): how the rocker is placed

### 2.1 Placement comes from the shot [C data]
- Every store shot (`ui/shop/space/store.milo`) has one band target, `char0`, with **teleport on**.
- Its target transform is a world transform in the store. When the shot is selected, the rocker's root is put
  there at once, with that position and that rotation.
- The target transform is not a "look at the camera" turn. The rotation is authored per shot.

| Shot(s) | Clip group | Rocker position | Rocker x axis (yaw) |
|---|---|---|---|
| hair, hair01-03 | tattoo_hair | (-100.1, -399.4, 89.5) | (0.653, -0.757, 0), -49.2° |
| heads, heads01-02 | tattoo_face | (50.2, -417.8, 95.3) | (0.772, -0.635, 0), -39.4° |
| makeup | tattoo_face | (-154.3, -414.5, 95.3) | -8.5° |
| makeup01-02 | tattoo_face | (-139.4, -400.3, 95.3) | -8.5° |
| tattoo_front, 01 | tattoo_chest | (-107.3, -376.0, 95.3) | -148.8° |
| tattoo_front02 | tattoo_chest | (-107.3, -376.0, 95.3) | -93.6° |
| tattoo_left | tattoo_arm_left | (-133.7, -390.9, 95.3) | -92.2° |
| tattoo_left01-02 | tattoo_arm_left | (-133.7, -390.9, 95.3) | -95.0° |
| tattoo_right / 01 / 02 | tattoo_arm_right | (-130.3, -386.2) / (-134.2, -387.4) / (-138.9, -390.5), z 95.3 | -167.6° / -128.3° / -99.6° |
| tattoo_idle | shell_idle | (-145.5, -397.9, 88.8) | -39.0° |
| idle | shell_idle | (55.2, -428.7, 89.0) | -39.4° |
| closeup_idle | shell_idle | (50.4, -418.1, 95.3) | -38.1° |
| enter | shell_idle | (42.8, -433.7, 89.1) | -39.3° |

- Check (all close-ups): the shot camera always lies on the rocker's **local +Y side**, measured in the
  rocker's horizontal plane:
  - hair: (−0.62, +0.78);
  - heads: (−0.19, +0.98);
  - tattoo_front: (−0.10, +0.99);
  - tattoo_left: (+0.06, +1.00);
  - idle: (−0.15, +0.99).

  So with the target transform applied as given (rows = the rocker's local x, y, z axes in world), the
  rocker's front (+Y) faces the camera.
- **If ours shows the back or the side of the head, check two things:**
  - the target rotation is applied (not only the position);
  - our character front is +Y. Do not mirror the rotation or swap its rows and columns.

### 2.2 Clip groups and the root [C data]
- Male shell clip set (`char/male/anim/*/shell`):
  - `tattoo_hair` = { tattoo_hair_01, **tattoo_face_01** };
  - `tattoo_face` = { tattoo_face_01 };
  - `tattoo_chest` = { tattoo_face_01 }. The male set has no chest clip;
  - `tattoo_arm_left` = { tattoo_arm_left_01 };
  - `tattoo_arm_right` = { tattoo_arm_right_01 }.
- Female set: `tattoo_hair` = { tattoo_hair_01, stand_pose_shell_hair_02 }; `tattoo_chest` = { tattoo_chest_01 };
  the others are the same.
- So "tattoo_hair → tattoo_face_01" is the group's second clip, not an error: the group plays its member
  clips. tattoo_face_01 is the face close-up pose.
- These clips carry absolute `bone_facing.pos` / `bone_facing.rotz` channels and **no `bone_facing_delta`**.
  - The facing is the pose's own offset under the pelvis. It does not accumulate into the root between
    clips.
  - The root stays at the shot's target transform for every clip of the group.
  - A port that adds each clip's facing to the root (as "move self" does) turns the rocker a bit further with
    every clip change. [I]

---

## 3. Art Maker layer limit [C]
- Every patch (tattoo slot, face paint, band logo) is created with **50 layer slots**. A saved patch reloads
  with the slot count it was saved with.
- The free-slot rule is unchanged: the first slot without a sticker, or none when all 50 are used.
  - "(NEW)" and the layer menu's NEW LAYER / COPY stay available until then.
  - The "cheat_fill_patch_layers" script fills slots until none is free.
- The 13 seen in the earlier capture (`gd08_audit3_rules2.md` 3.4) was where the emulator froze. It is not a
  limit.

---

## 4. Horizontal UIList (PLAY CHALLENGE tiles)

### 4.1 Disc data [C]
- `ui/tour_challenge/tour_challenge.milo`, `challenges.lst` (BandList, type `challenge`):
  - spacing 90;
  - display_num 7;
  - scroll time 0.15 s;
  - scroll past min and past max both on.
- Type `challenge` (`ui_objects.dta`):
  - `(vertical FALSE)`;
  - resource `resource/list_challenge.milo`;
  - back / next arrows `back.mesh` / `next.mesh`;
  - highlight `highlight.mesh` drawn first;
  - element anim `new.tnm` at 120 fps.
- Tile elements:
  - `album` (mesh `album.mesh`; a locked challenge uses `locked.mat`);
  - `name` (`challenge.lbl`);
  - `newburst`;
  - `icon` (`icon.lbl`);
  - `in_progress` (yellow "IN PROGRESS");
  - `new` (black "NEW");
  - `playerdiff` (`diff_players.pdiff`).
- Name colours:
  - not focused: 0.6 grey;
  - focused row: (1, 1, 0) yellow;
  - disabled: 0.3 grey.
- **Cover art:** `ui/tour_challenge/cover_art/<cover_art>_keep.png`. `<cover_art>` is the challenge's
  `(cover_art "...")` in `tour_challenge.dta`, for example band0, gtr0, alltier0, 80s. The back art is
  `ui/tour_challenge/back_art/<back_art>_keep.png`.
- A locked challenge (prerequisites not met) shows a round padlock badge instead of art, and its name is
  greyed.

### 4.2 Behaviour [M] (r63 `x/c3.jpg`, `x/c456.jpg`, LOCAL UPSTART tier)
- **The selected tile stays at the screen's horizontal centre.**
  - Frame about x 540..740, y 270..430, at 1280x720.
  - The list scrolls under it, one tile per step, at the scroll time above.
  - Neighbours sit about 222 px apart, so up to 2 full tiles show on each side, with a partial one at the
    edges.
- On the first tile, the left side is empty (scroll past min). At the end, the right side is empty in the same
  way.
- Gold arrowheads `<` `>` flank the selected tile (x about 515 and 765, y about 350). The left one is hidden on
  the first tile.
- The selected tile has a gold frame (the highlight). Its name, under the tile, is yellow. The other names are
  grey.
- **Navigation:** right and down both move to the next tile; left and up move to the previous one. Measured:
  right twice, then down once, gave tiles 2, 3, 4. Confirm opens the challenge details.

---

## 5. VIEW SETLIST: `tour_world_details.milo` [C data]
- The screen is `tour_world_details_screen`. Its panels, in order: meta, `tour_world_bg_panel` (the map,
  `tour_world_map.milo`), `tour_world_details_panel`, lower-third, status.
- The details panel's script only sets labels and lists (event name, award group, `song.lst` or
  `requirements.lst`). It does **not** move the map camera, set a render target or show any group.
  Everything that is visible comes from the milo itself.
- **The milo is a RenderDir named `charcreator_maker`** (a copy of the Art Maker popup). It draws its picture
  in three steps:
  1. **TexRenderer.rndtex** draws `event_details.grp` into `cloth_texture.tex`.
     - `event_details.grp` holds event_name.lbl, event_playable.grp, event_locked.grp, award.grp and the
       corner trims.
     - `cloth_texture.tex` is a render target of 408 x 600, 32-bit.
     - The TexRenderer names no camera of its own. [Q] which camera it uses.
  2. **`popup_bg.mesh`** (material `popup_bg.mat`, diffuse = `cloth_texture.tex`) is the only visible surface.
     - It is skinned to the cloth bones bone_01 .. bone_20 (`cloth.grp`).
     - `CharHair.hair` simulates the bones as cloth strands. `cloth_controller.mesh` / `cloth_controller.tnm`
       drive them.
  3. The RenderDir draws `charcreator_maker.grp` (popup_bg.grp, main_text.grp, cloth.grp, environ
     `shop_clothing.env`) with its own camera `Cam.cam`.
- On `ui_enter`:
  - `enter.trg` plays `cloth_controller.tnm` (the unfurl);
  - `UITrigger.trg` loops `trim_animate.mnm`;
  - `exit.trg` handles the exit.
- **Why a port draws nothing here, while other RenderDir panels work:** the labels never reach the screen
  directly.
  - If the TexRenderer does not render `event_details.grp` into `cloth_texture.tex`, the popup has no
    content.
  - If `popup_bg.mesh` is not skinned to the cloth bones (bones at rest, collapsed or unposed), the popup has
    no visible surface.
  - Either fault gives an empty screen over the map.
  - The port needs the TexRenderer pass and the skinned cloth mesh, plus at least the bones' rest pose if the
    hair simulation is not run.
- The same structure is used by the Art Maker popup that the milo was copied from.

---

## 6. Character creator details

- **Weight / height sliders** [C script]:
  - `weight.sld` and `height.sld` have 5 steps;
  - their frame = the character's weight / height (0..1, steps of 0.25);
  - each scroll calls set_weight / set_height and re-deforms the character.
- **Default body of a new character:** the creator builds new rockers from `characters.dta` `(creator (male
  ...) (female ...))` entries.
  - The first male entry (`contestant_number_one`) has weight 0.25 and height 0.0.
  - Others range from 0.0 to 1.0.
  - The minimal-outfit base character has weight 0.4, height 1.0.
- [Q] Which entry the original picks for a new male, and the weight-to-width deform curve, were not traced
  this round. If ours is 0.65..0.8x the original's width, compare the weight value we pass (should be 0.25
  for the first entry) before touching the deform.
- **Edit colour and arrowheads; hair popup:** these are as measured in `gd08_audit3.md` A3-085 / A3-090. No
  new data:
  - edited value yellow, label white;
  - light-grey arrowheads at x about 205 and 582;
  - "CHOOSE MAIN COLOR" popup with **5 swatches** between arrowheads, white frame on the current one.
  The swatch strip is a BandSwatch list. Its count comes from the list record's display count, not from the
  palette size. [I]

---

## 7. BAND PROFILE [C script]
- Header:
  - band name;
  - `"%s Career Score"` = fmt_score(tour score, without the extras), shown only when non-zero;
  - star rating (formatted by the band);
  - `rating.pdiff`: number of players = roster size, difficulty = the band's difficulty rating.
- Body:
  - creation info `"Formed on %d %s, %d"` / `"Formed on %s in %s by %s"`;
  - motto (default "[No quote entered]");
  - logo = the band's logo patch, through `logo.rndtex`;
  - `"%s Fans"` = fmt_score(fans);
  - stars = world fame;
  - `"%s Total Score"` = fmt_score(tour score, with the extras);
  - `top_songs.lst` from the band's top-songs provider;
  - battles list.
- Roster:
  - `lineup.lst` from the lineup provider (the band's members; the local tour band marks the
    session's players);
  - with write permission, `standin.lst` (stand-ins) is shown too.
  The lists refresh on remote join, leave or change and on sign-in change.
- fmt_score: digits with "," every 3 from the right (`gd08_audit3_rules2.md` 3.1).
- [Q] Top-songs ordering and row format (the provider's own rules) were not traced this round.

---

## 8. Calibration beat sound [C]
- One stream is opened when the test starts: `sfx/streams/sync_clap` (the hardware sensor test uses
  `sfx/streams/sync_beep`). Any previous stream is released first.
- It plays at the calibration volume. Its start position is derived from the beat period (605 ms normal,
  455 ms sensor; `gd08_audit3_rules2.md` 4).
- Each hit sample = hit time − nearest beat time.
- [Q] Whether the clap restarts each cycle or plays as one long stream was not settled.

---

## 9. Shop colours in the in-game band
Not verified. No item was bought and no gig was played in Xenia this round, for lack of time. The earlier
statement (the outfit's main / detail colour indices are stored on the rocker and used wherever the rocker
is built) stays [I].

---

## Not done / open
- Item 1: the reason the built-in default drawer draws no volumes [Q]. The port rule in 1.3 does not depend on
  it.
- Item 2: no frame-by-frame capture of a male rocker in the hair close-up through the group's clip change.
- Items 6 (deform curve), 7 (top-songs rules), 8 (restart timing) and 9: open as marked.
- Xenia session: Tester signed in. No purchase, no save change, autoplay patch untouched (is_enabled =
  false). Xenia stopped at the end.
