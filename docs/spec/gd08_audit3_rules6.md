# gd08 audit 3 - rules, part 6 (open questions after fix batch 7)

Companion to `gd08_audit3.md` and `gd08_audit3_rules.md` .. `rules5.md`. Behaviour, plain math, measured
values and disc-data names only.

Tags:
- [M] measured in the original, in Xenia, this round (new captures, named).
- [T] measured from a GPU frame trace of the original (per-draw constants, render targets), stated as behaviour.
- [C] read from the original's disc data and stated as a rule.
- [I] inferred, not seen on screen.
- [Q] open.

Scratch: `~/gd-scratch/gd08/r65/`. Screenshots (1280 x 720 guest frames) are in `r65/shots/`; frame
recordings in `r65/quitrec/`, `r65/song2/`; audio in `r65/au/` (`*.wav` + press logs, monotonic ms).
This round ran Xenia three times (the autoplay patch was on for the songs and is off again at the end).
Two of the four song starts hung in the emulator before the track appeared (venue drawn, no track,
audio dead afterwards). That is the known emulator hang, not game behaviour.

---

## 1. big_club_08 crowd lighting (A3-061 / A3-047) [T + C data + M]

Traces: `tr/bc_a` (intro, crowd close-up shot), `tr/s045`, `tr/s121` (song 45 s and 121 s, We Got the Beat,
Saville Row). The crowd draws are the ones whose ambient is 0.153 (`crowd_group.env`).

### 1.1 Yes, the two green lights light the crowd
- Every crowd draw (the crowd billboard/impostor draws and the crowd plane) carries `crowd_group.env`:
  - ambient **0.153** grey;
  - light slot 0 at **(−3.8, −367.9, 409.4)** with range **350** = `crowd_stage_floor_top.lit`;
  - light slot 1 at **(12.6, −161.9, 99.8)** with range **360** = `crowd_stage_floor_bottom.lit`.
  - (When a light's colour is black in the current preset, it is left out and the other one moves to slot 0.)
- The band and the room use other environs; only the crowd gets these two lights.
- `gd08_venue_light.md` B.3 ("do not light crowd rows with crowd_group.env") is wrong for the big club.

### 1.2 How they light it (per vertex) [T]
For each crowd vertex at world position P:

    colour_vertex = mat_colour * (ambient + sum over the env's lights of  atten_i * light_colour_i)
    atten_i       = clamp(1 - |light_pos_i - P| / range_i, 0, 1)
    pixel         = texture * colour_vertex      (no further lighting in the pixel stage)

- **Per vertex**, not per pixel. **No N·L term**: the crowd's normals are not used; only distance counts.
- Falloff: **linear from full at the light to zero at `range`** (falloff_start 0 in both light records).
- No clamp on the sum: a vertex near a light can go above 1 before the texture multiply.
- `mat_colour` was (1, 1, 1) in every crowd draw.

### 1.3 The light colours come from the lighting presets, not from the light records [T + C data]
- The records hold top (1.58, 4.00, 0.77) and bottom (0.40, 1.00, 0.84), but the traced colours were:

  | Trace | top light colour | bottom light colour |
  |---|---|---|
  | intro (bc_a) | (0.327, 3.030, 2.278) | (0.424, 3.922, 2.949) |
  | song 45 s | (1.206, 2.970, 2.488) | (1.877, 0.833, 0.203) |
  | song 121 s | black (left out) | (0.646, 0.630, 0.000) |

- All 37 `.pst` presets of `world/big_club/gen/big_club_lighting.milo` list `crowd_stage_floor_top.lit` and
  `crowd_stage_floor_bottom.lit` (with `crowd_left.lit`, `crowd_right.lit`, `char_*.lit`, `stage_*.lit` ...).
  So the presets animate these two lights like any other preset light. rules5 §11.1 ("not animated by any
  preset") was wrong.
- Port rule: drive the two crowd lights from the preset keyframes and light the crowd with them as in 1.2.

### 1.4 Measured crowd colour [M]
- Intro close-up (`shots/now.png`, the crowd between camera and stage; top/bottom colours as in the intro row):
  - crowd next to the stage (x 0..300, y 380..720): mean 25/35/32, lit pixels (max > 40) 36 %,
    **lit mean 47/71/61 (teal-green), 58 % of lit pixels green-dominant**;
  - crowd nearest the camera (x 300..1000, y 420..720, far from both lights): mean 22/16/13, lit mean 65/40/39
    (texture under ambient only, red-brown), 3 % green-dominant;
  - right side (x 1000..1280, y 470..720): mean 15/15/12, lit mean 63/52/46.
- This matches 1.2: only the people within ~350 of the stage-floor lights turn teal; the rest show the
  texture times 0.153.
- Far-shot averages over nine windows (from the earlier capture `fa/orig/nB_g_bc08`, A3-061): mean 16.1/13.5/11.5,
  5 % of lit pixels green-dominant.
- Verify: port at big_club_08 in the intro shot; the crowd rows nearest the stage must read teal (G > R by
  ~25, lit mean about 47/71/61 with the intro preset), the front rows red-brown.

---

## 2. TexRenderer with no camera (VIEW SETLIST `cloth_texture.tex`, A3-115) [T + M]

Trace `tr/vs` (gig guide, VIEW SETLIST open on "Make a Setlist"). The 408 x 600 render target is drawn
before the main pass, then shown on the cloth.

### 2.1 The rule
A TexRenderer whose camera field is empty renders **through a default camera**, not through the
directory's `Cam.cam`:
- position **(0, 0, 0)** in world space, **no rotation** (looks down +Y, +Z up, +X right);
- **near 1, far 1000**;
- **y FOV 0.6024 rad** (34.5°), so the focal factor is 1 / tan(0.3012) = **3.219** vertically;
- aspect = **the output texture's width / height** (408 / 600 = 0.68): the horizontal factor is 3.219 / 0.68 = **4.734**.
- No off-centre shift.

The traced projection (rows, applied to world (x, y, z, 1)):

    ( 4.7337, 0,     0,       0     )
    ( 0,      0,     3.2189,  0     )
    ( 0,      1.001, 0,      -1.001 )
    ( 0,      1,     0,       0     )

### 2.2 What it means for the popup
- `tour_world_details.milo`'s RenderDir sits at (12.21, 1000, −7.28), so `event_details.grp` is 1000 units in
  front of the default camera, just inside the far plane.
- At depth 1000 the texture spans x −211.3 .. +211.3 and z −310.7 .. +310.7 (world units), centred on
  x = 0, z = 0 (not on the group's origin).
- The port's fitted 1.556x narrowing came from using the outer camera. That camera is `Cam.cam` (31.85, −617.65,
  −22.13), y FOV 0.5934, at depth 1617.65, and it sees ±494.5 vertically; 494.5 / 310.7 = 1.59.
  - Replace the fit with the default camera.
- The outer pass (popup on screen) does use `Cam.cam` (traced: eye (31.85, −617.65, −22.13), y FOV 0.5934).
- The texture pass ran twice in the traced frame with identical constants [T]; drawing it once is enough [I].
- Verify: `shots/vs_make.png`. Text in the popup: event name y 116..165, x 286..573 (lilac 120/114/183);
  "SETLIST" y 176..205, x 284..407 (160/160/187); rows "(Choose a Song)" y 227..247 and 251..271, x 287..469
  (121/120/138). Purple frame left edge x 258..273 at y 300; bottom ornament y 536..558.

### 2.3 Song rows and the random slot [M]
- "Make a Setlist": two rows "(Choose a Song)" (`shots/vs_make.png`).
- "Simple Mystery Setlist": two rows **"(Random Song)"** (x 287..456, same y as above, `shots/vs_myst.png`).
  This is the same text as the song list's first row "(Random Song)" (`shots/q2.png`).
- A two-line event name grows upward. "Simple Mystery / Setlist" is drawn at y 90..122 and 128..160
  (38 px line pitch), and "SETLIST" stays at y 176..205. So the title block is bottom-aligned above
  "SETLIST".

---

## 3. Greyed DRUM TRAINER text (A3-005) [T + M]

Trace `tr/train` (Training submenu, guitar controller, TUTORIALS focused). The four text draws of the
submenu were matched to their screen rows by projecting their glyph quads.

### 3.1 Constants on the DRUM TRAINER text draw [T]
- material colour **0.502** grey (the disabled custom colour), ambient **0.451** grey (`Environ.env`);
- **one** point light, colour **(1.0, 1.0, 0.502)**, **no distance falloff** (constant attenuation 1). The
  record's range 100 equals its falloff start, and the game then applies no falloff;
- the other three light slots black.

### 3.2 The light is per button and sits off to the side [T]
- Each button has its own `Light.lit` (in `button_submenu_nozbuffer.milo`, child of `highlight.mesh`,
  local (117.3, −22.6, −9.2)). A label is lit only by its own button's light.
- In the label's local frame (glyphs in its x–z plane, facing −y, before the label's 1.5 scale), the light
  sits at:
  - **not focused (normal or disabled): (321.6, −20.5, −11.3)**, about 2.3 label-widths to the right;
  - **focused: (55.9, −22.8, −11.2)**, just in front of the text.

  The y / z match the record. The x difference (265) is the highlight mesh's own offset between the two
  states [I: focus animation of the bar].
- World values in the traced frame: DRUM TRAINER label origin (−294.4, 545.1, −77.7), light (169.4, 681.2,
  −94.6), 341.5 from the text centre; TUTORIALS (focused) light (−203.9, 541.6, −4.6), 68.7 from its text.

### 3.3 Shading [T]
Per **pixel**:

    text_rgb = mat_colour * (ambient + sum_i clamp(N·L_i, 0, 1) * atten_i * light_colour_i) * glyph_texture
    N   = the label's facing normal in world space (local −y turned by the label's transform)
    L_i = normalize(light_pos_i − P)

- For DRUM TRAINER, N·L runs from **0.066 at the left end to 0.143 at the right end** of the text, because the
  light is off to the right.
- Predicted text level (R, G / B): 66 / 62 at the left .. 76 / 67 at the right. Ambient alone gives 58 / 58.
- Measured brightest pixels per 30-px column (`shots/train.png`, row y 372..420):

  | text x | 327 | 392 | 466 | 540 | 605 |
  |---|---|---|---|---|---|
  | N·L | 0.066 | 0.075 | 0.090 | 0.112 | 0.143 |
  | predicted R/G/B | 66/66/62 | 67/67/63 | 69/69/64 | 72/72/65 | 76/76/67 |
  | measured max R/G/B | 61/60/55 | 63/61/56 | 64/62/57 | 65/64/57 | 71/69/60 |

  - The left-to-right rise (+10 on R, +5 on B) matches exactly.
  - The constant 5 below prediction is the glyph texture's peak / edge blending.
- The full `Environ.env` overshoot (146 / 89) came from N·L = 1 or a light at the focused position. The
  ambient-only result (55) misses the gradient.
- Port rule:
  - light labels per pixel with their own button's light at the positions in 3.2, with Lambert N·L and no
    falloff;
  - the brightest DRUM TRAINER pixels must then read about 61 → 71 (R) from left to right, against the bar
    at 51/50/46.
- The same light reaches the button's bar (`highlight.mesh`, `disabled.mat`) [I: same environ]. Original bar
  mid-level 51/50/46, ours 47.

---

## 4. Menu move sound and QUIT (A3-046) [M + C data]

### 4.1 Move sound only when the focus moves [M]
Recorded from Xenia's audio stream (`au/*.wav`) with a focus probe after every press (`au/pz2.log`, `pz3.log`,
`t2.log`).
- Pause menu (RESUME / RESTART / LEFTY MODE / NEW SONG / QUIT; the song paused, so the background is silent):

  | Press | Focus change | Sound |
  |---|---|---|
  | up on RESUME | none | none (4 of 4 presses) |
  | down on QUIT | none | none (3 of 3) |
  | any press that moves the focus | moves | `button_toggle`, 40..80 ms after the press (13 of 15) |

  - The two moves without sound came after three sounds in a row (pz2 4th move, pz3 3rd move of a run).
    Read them as emulator / voice-limit dropouts, not a rule.
- Training submenu (TUTORIALS / PRACTICE MODE / greyed DRUM TRAINER): up on TUTORIALS silent; down from
  PRACTICE MODE stays (the disabled row is skipped, nothing below it) and is silent; down TUTORIALS → PRACTICE
  plays the sound.
- Neither list wraps: the pause menu stops at RESUME and QUIT; Modify Game stops at the last LOCKED row
  (4.3).
- Rule (agrees with `ui.dta`: `button_toggle` on SCROLL_MSG / FOCUS_MSG): **no sound on a press that does not
  change the focus or the scroll**. Ours must not call the move sound from the raw key; only from an actual
  focus or scroll change.

### 4.2 Pause QUIT timing [M]
- Quickplay pause > QUIT opens "You will lose all unsaved progress if you continue. Are you sure you want to
  continue?" with YES / NO, **NO focused** (yellow), helpbar SELECT only (`shots/quit1.png`).
- Tour pause: the row is "QUIT TO WORLD MAP"; its dialog reads "Abandon Gig? You will lose 28 fans!" (YES / NO,
  NO focused). The fan count is the gig's.
- Timing after YES (`quitrec/`, 10 fps, t = 0 at the press, `shots/quit_sheet.jpg`):

  | t | What is on screen |
  |---|---|
  | 0..0.5 s | the dialog fades |
  | 0.6 s | the LOADING screen (green band, band silhouettes) |
  | **3.2 s** | the main menu, QUICKPLAY focused |

- The emulator runs slower than hardware, so 3.2 s is an upper bound. Ours ≥ 7 s is too long.

### 4.3 Modify Game end of list [M]
- 9 rows confirmed: (ENTER UNLOCK CODE), NO FAIL MODE, BREAKNECK SPEED, SELECT VENUE SCREEN, PERFORMANCE MODE,
  then **4 × LOCKED** (`shots/mg_scroll.jpg` 10 downs, `shots/mg_up.jpg` 5 ups from the end).
- Down presses after the 4th LOCKED row change nothing (no wrap).
- The window shows 3 rows:
  - going down, the focus walks to the bottom slot and then the list scrolls;
  - going up from the end, the focus first moves to the middle slot, then the top slot, then the list scrolls.
- Each LOCKED row: name "LOCKED", no description, a round white-ring padlock in place of the checkbox
  (`shots/mgd8.png`).
- Helpbar:
  - **SELECT** on (ENTER UNLOCK CODE);
  - **TOGGLE OPTION** on a modifier row (`shots/mgsv2.png`);
  - BACK on the left.

---

## 5. Created rocker upper arms (deform clip) [C data]

Source: `char/male/anim/gen/male_guitar_deform.milo` and `char/female/anim/gen/female_guitar_deform.milo`,
CharClipSamples `deform`.
- The first bone set has 5 samples, compressed, 90 channels (male) / 127 (female).
- Sample points (weight x, height y): 0 (0.5, 0.5), 1 (1, 1), 2 (1, 0), 3 (0, 1), 4 (0, 0).

### 5.1 Upper-arm girth bones, scale (x along the bone; y, z = girth)

| Bone (L and R equal) | s0 | s1 (fat, tall) | s2 (fat, short) | s3 (thin, tall) | s4 (thin, short) |
|---|---|---|---|---|---|
| male exo_*-upperarm.scale | 1, 1, 1 | 0.983, 1.50, 1.50 | 1.000, 1.45, 1.45 | 0.904, 0.72, 0.72 | 0.904, 0.72, 0.72 |
| male exo_*-upperTwist1.scale | 1, 1, 1 | 1.114, 1.50, 1.50 | 1.036, 1.45, 1.45 | 0.766, 0.72, 0.72 | 0.766, 0.72, 0.72 |
| male exo_*-upperTwist2.scale | 1, 1, 1 | 1.000, 1.50, 1.50 | 0.819, 1.45, 1.45 | 1.000, 0.72, 0.72 | 1.000, 0.72, 0.72 |
| male exo_*-shoulder.scale | 0.998, 0.997, 1 | 1.451, 1.451, 1.455 | 1.384, 1.384, 1.388 | 0.884, 0.884, 0.886 | same as s3 |
| male exo_armpit.scale | 1, 1, 1 | 1.457, 1, 1 | 1.347, 1, 1 | 0.711, 1, 1 | 0.711, 1, 1 |
| female exo_*-upperarm.scale | 1, 1, 1 | 0.983, 1.47, 1.47 | 1.153, 1.50, 1.50 | 1.064, 0.923, 0.923 | 1.064, 0.902, 0.902 |
| female exo_*-upperTwist1.scale | 1, 1, 1 | 1.282, 1.47, 1.47 | 1.195, 1.50, 1.50 | 0.901, 0.923, 0.923 | 0.901, 0.902, 0.902 |
| female exo_*-upperTwist2.scale | 1, 1, 1 | 1.164, 1.47, 1.47 | 0.944, 1.50, 1.50 | 1.177, 0.923, 0.923 | 1.177, 0.902, 0.902 |

### 5.2 Positions (local offsets) of the same bones

| Bone | s0 | s1 | s2 | s3 | s4 |
|---|---|---|---|---|---|
| male exo_*-upperarm.pos x | 0 | 0 | −1.277 | 0.756 | 0.756 |
| male exo_*-upperTwist1.pos x | 0 | −0.656 | −0.869 | −0.308 | −0.308 |
| male exo_*-upperTwist2.pos x | −0.092 | −0.356 | −0.662 | −0.232 | −0.232 |
| female exo_*-upperarm.pos x | 0 | 1.238 | −1.277 | −0.889 | −0.889 |
| female exo_*-upperTwist1.pos x | 0 | −0.525 | −0.869 | −0.578 | −0.578 |
| female exo_*-upperTwist2.pos x | −0.092 | 0.228 | −0.382 | −1.139 | −1.139 |

- The limb bones move too, e.g. male `bone_L-upperArm.pos` x 5.019 / 7.033 / 6.459 / 3.842 / 3.842.
- Full dump: `python3 r65/py/clipdump.py r65/dm/0002_CharClipSamples_deform.bin <regex>` (female: `r65/dmf/`).

### 5.3 Blend
- Triangles around the centre: (0 2 1) right, (0 1 3) top, (0 3 4) left, (0 4 2) bottom.
- Barycentric weights of (weight, height) in the triangle that holds it; the samples not in it weigh 0.
- Each channel = Σ wᵢ·sampleᵢ (scales and positions alike).
- Example, male `contestant_number_one` (w 0.25, h 0.0): bottom edge → w4 0.75, w2 0.25:
  - upper-arm girth = 0.75·0.72 + 0.25·1.45 = **0.903**;
  - at the old port default (0.5, 0.5) it is 1.0.
- **The girth reaches the outfit only through the outfit meshes' MeshDeform weights on these exo bones.**
  The port does not bake them (its `deform.h` says so). That is why the arm width is wrong whatever the
  weight.

### 5.4 Default weight / height of a new rocker [C data]
`config/characters.dta (creator ...)`: a new rocker (and each re-request when MALE / FEMALE is focused)
takes one contestant entry. The random choice is rules2 §6 / A3-087.

| | weight | height |
|---|---|---|
| male contestant_number_one | 0.25 | 0.0 |
| male contestant_number_two | 0.75 | 1.0 |
| male contestant_number_three | 1.0 | 1.0 |
| male contestant_number_four | 0.5 | 0.5 |
| male contestant_number_five | 0.0 | 0.0 |
| female contestant_number_one | 0.25 | 0.5 |
| female contestant_number_two | 0.25 | 0.0 |
| female contestant_number_three | 0.5 | 0.25 |
| female contestant_number_four | 0.75 | 1.0 |
| female contestant_number_five | 0.5 | 0.5 |

- There is no separate "random body" rule: a random rocker is a random contestant, so the same table
  applies.
- The sliders then step in 5 positions (`charcreator.dta`: set_num_steps 5).

---

## 6. On-screen confirmations [M]

### 6.1 Modify Game scrolled to the end
See 4.3 (`shots/mg_scroll.jpg`, `mgd8.png`, `mg_up.jpg`).

### 6.2 Vocal Options spin arrows and helpbar
`shots/vo_sheet.jpg`: vo1 normal, vo2 after Confirm, vo3 after Right, vo4 after Back.
- Normal, VOCAL STYLE focused:
  - label yellow (216/219/2);
  - value "Scrolling" grey (156) at x 723..844, no arrows;
  - helpbar BACK / CHANGE SETTING.
- Edit (Confirm on the row):
  - label turns white-grey (183/185/185);
  - **two grey arrowheads (≈150/156/160) at x 672..691 and 859..878**;
  - the value white (228) and **right-aligned to x 844**: "Scrolling" 722..844, "Static" 767..845;
  - helpbar **CANCEL / CONFIRM SETTING**.
- Right steps the value (Scrolling → Static). The arrows do not move.
- Back restores the old value, the label is yellow again, helpbar BACK / CHANGE SETTING.
- Row y 320..349.

### 6.3 VIEW SETLIST rows
See 2.2 / 2.3 (`shots/vs_make.png`, `shots/vs_myst.png`).

### 6.4 Random song slot text
"(Random Song)", in VIEW SETLIST of a mystery set and as the first song-list row.

### 6.5 Gig guide focus after a gig that unlocks events
Played this round: Make a Setlist at Charles Pub (Eye of the Tiger + My Own Worst Enemy, guitar Expert, autoplay).
The gig unlocked a venue.
- Results, in order:
  1. song result;
  2. "GIG COMPLETED! 95,726 (star) 10/10" with "You earned $50 / You gained 388 fans / New gigs available: 5 /
     New venues unlocked: 1" and the hint "To become locally known, you need more stars in Boston."; helpbar
     RETURN TO GIG GUIDE (`shots/gig_completed.png`);
  3. the venue congratulations page ("Congratulations! The booker for The Establishment ...", CONTINUE,
     `shots/new_venue.png`).
- Gig guide afterwards (`shots/guide_after_gig_venues.png`):
  - it opens at **CHOOSE VENUE** (the venue list), not at the setlist list;
  - **focus on CHARLES PUB, the venue just played** (the first row here), not on the new venue;
  - rows: CHARLES PUB / THE ESTABLISHMENT with a yellow italic **NEW** right after the name / HANCOCK THEATER
    greyed with a padlock;
  - footer 15/40 stars; band bar stars 15, fans 486;
  - helpbar RETURN TO PRACTICE SPACE / CHOOSE VENUE.
- Entering CHARLES PUB again (`shots/guide_after_gig_setlists.png`):
  - **focus on Make a Setlist, the gig just played**, now showing "10/10 (star)" on its bar;
  - the NEW tags on Simple Mystery Setlist / Make a Setlist are gone (seen once);
  - the band icon "X" plus the instrument glyphs sits left of the focused row.
- Rule [M + I]: after a gig, the guide shows the venue list with the focus on the venue just played. Inside a
  venue, the focus is on the gig played last there. New venues / gigs only get NEW tags; they do not take the
  focus.
  - The earlier entry (before any gig at this venue, `fa/orig/st/r65_g1`) also focused Make a Setlist.
  - [Q] With no gig played at a venue, whether the default is the last row or the first unplayed one: not
    separable from this save.

---

## 7. A3-047, 060, 062 .. 066

- **A3-047 big club lighting**: see §1 for the crowd. The presets also drive `char_*`, `stage_*`,
  `floor_spot*`, `ceiling.lit` and the environs `band.env`, `big_club_stage.env`, `stage_fog.env`,
  `big_club_smoke.env`, `backlight_color1..3.env` (all 37 presets list them).
  - Traced non-crowd lights at song 45 s (`tr/s045`), shared by stage draws:
    - ambient (0.176, 0.267, 0.149);
    - point lights with linear falloff ranges 135..270, colours up to 4.0, e.g. (4.0, 2.494, 1.616) range
      135 at (169.2, −44.6, 87.3);
    - (0.212, 2.0, 1.498) range 150 at (−79.0, −4.9, 202.6);
    - (0.941, 2.318, 1.941) range 250 / 350.
  - [I] The 20 % darkness is most likely lights over 1.0 being clamped, or falloff applied with the wrong
    range, in the port. Compare one preset's light constants against these.
- **A3-063 brighter while failed** [C data]: preset picking filters on `min_excitement` / `max_excitement`
  (`system/run/world/gen/world_objects.dta`, LightPreset).
  - While a player is failed the excitement is kExcitementBoot (rating below `warning_level` 0.15).
  - Only presets whose range includes Boot can be picked, at the next section change.
  - `worldbase.dta player_failed` also picks the instrument's `BFTB_*_FAIL` shot, and `start_directed_cut`
    stops forcing directed shots while `num_players_failed` > 0.
  - The port already filters presets by excitement. [Q] Check that the port sends the excitement change and
    re-picks the preset when the player fails, not only at section changes; and that the BFTB fail shot
    is taken.
- **A3-062 crowd meter hold** [C data, rule Q]:
  - guitar Expert crowd: range 0.65 .. 0.90, free_ride 0.0, note_weight 0.008, phrase_weight 0.2,
    initial_display_level 0.8333;
  - levels great 0.95 / okay 0.66 / bad 0.33 / warning 0.15 / lose 0.01.
  - Not traced this round.
- **A3-064 / A3-065 / A3-066 / A3-060** [Q]: not reached this round (time spent on the emulator hangs).
  For A3-065 the port takes the held glow width from `track_graphics.dta` gem `tail_glow_width` (default 1.5,
  tight 0.7); not compared against a trace this round.
  rules5 §7 still holds.

---

## 8. Leaderboards, offline local [M]

- Extras > LEADERBOARDS:
  - first the dialog "You will only be able to see local leaderboards while logged out of Xbox LIVE." with
    CONTINUE;
  - then SOLO / BAND BY FANS / BAND BY SONG, with TUG OF WAR and SCORE DUEL greyed;
  - the hub's LEADERBOARDS shows the same list on the red hub panel.
- SOLO: SELECT INSTRUMENT (GUITAR / BASS / DRUMS / VOCALS), then the song list with **"Career Leaderboard" as
  the first row**, above the WARMUP header.
  - Header: "SOLO | <song or CAREER LEADERBOARD> | NOW SHOWING: LOCAL PLAYERS";
  - the instrument icon top-left;
  - with nothing recorded: **"There are no local scores."** centred (y ≈ 337), helpbar BACK only
    (`shots/lb5.png`, `lb7.png`).
  - With the Tester profile signed in and a tour band that has played Pretend We're Dead, the solo guitar
    board for that song was still empty. So tour gigs do not fill the solo boards [I].
- BAND BY FANS (`shots/hl7.png`):
  - header line: band logo tile, skull rank icon, "1  Chewed-Up Interface  98";
  - **one row per local band**: rank, name centred, fans (right), the focused row on a yellow bar;
  - helpbar BACK / HOLD FOR FRIEND MENU (yellow) / VIEW BAND PROFILE.
- BAND BY SONG (`shots/hl9.png`):
  - song list sorted by band difficulty (Eye of the Tiger, My Own Worst Enemy, I Was Wrong, So What'cha
    Want, E-Pro, Hungry Like the Wolf, Pretend We're Dead, ...);
  - the board for a song with no band score shows "There are no local scores." under the logo tile.
- [Q] Several bands / several rows per instrument: the save holds one band and no solo scores, so a
  multi-row board could not be produced. The fans board's one-band row implies one row per band, ranked by
  fans [I].

---

## Not done / open
- §7 A3-060, 062 (hold rule), 064, 065, 066: not researched this round.
- §8 multi-band and per-instrument rows: no data in the save.
- The autoplay patch is back to is_enabled = false. Xenia was stopped (own PIDs) at the end.
- The GPU traces and parsed pickles (`tr/`) were deleted at the end: they carry shader microcode and memory
  dumps. The constants quoted here are the evidence.
