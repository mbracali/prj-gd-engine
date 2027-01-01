# gd09 r9 spec: dreamscape scenery, venue lighting, shots, DOF/bloom, stars

Clean room. Written as differences from the current engine (branch feature/wave15-insects, read only).
Tags: [C] confirmed in code, data or logs; [I] inferred; [Q] open question.
Addresses are in notes.md, notes1.md and notes4.md, never here.

Sections:
- Topic 1, dreamscape scenery and empty dream shots: Part 1 below (from r9/part1.md).
- Topic 2, Budokan dark: section 2.
- Topic 3, Rooftop sky white and Lucy studio cold: section 3.
- Topic 4, shot content, pick and duration: Part 4 below (from r9/part4.md).
- Topic 5, DOF and bloom: section 5.
- Topic 6, gold stars and 3x versus 4x: section 6.
- What r4 and r6 got wrong: section 7.
- Suggested engine change order: section 8.

## 0. Shared cause: the start trigger never fires [C]

When a dir becomes current (venue, minivenue or scene), the original:
1. resets the trigger it fired last time, if there is one;
2. fires the new dir's `custom_start_trigger` property when the dir is of type venue; otherwise it fires the dir's `ns_start.trig`, looked up in the dir and its sub-files;
3. remembers that trigger so the next dir change can reset it.

The engine's P9 director only finds the waypoints, the member envs and the pending dream flag. It never fires either trigger. World start fires only game_start.trig and song_start.trig.

The waypoint apply step also has a trigger rule [C]. Each placement slot can name a trigger. When the slot's trigger differs from the one fired last, the original resets the old one and fires the new one. The engine does neither. The per-configuration triggers matter here: Abbey Road's ns_kP9*_lights.trig keys room_lights.anim frames 0 to 8, and Shea uses ns_vox_hide.

Topics 1, 2 and 3 all depend on this. Section 1.2 of Part 1 gives the detailed rule.

## 2. Budokan dark

### 2.1 What is not the cause [C]
- None of the decoder failures reported for the venues are in Budokan. The Flare failures are in the dreamscape (hillside, performancespace02 and 02rev), Shea and Sullivan. The LightPreset failures are Sullivan only. The Mat failures are character outfits.
- Budokan has no venue hide overrides. Shot hide lists only hide members, a mic and fog. The far plane is 10000.
- The member envs resolve correctly in ours. All four use paul.env as ambient and fog owner, with ambient (0.07, 0.18, 0.37) and two directional lights.

### 2.2 What is missing [C]
- **ns_start.trig.** Budokan's start trigger:
  - sets beatles_lights.anim to frame 6, which turns billboard_lights.mat white and unlit (the BEATLES letter billboard);
  - starts the looping crowd.anim and the banner anims;
  - shows voxcontinental01.
  Ours never fires it, so the billboard stays dim and the crowd and banners stay still.
- **The ceiling lamps.** The lamp meshes (dome_lights, square_lights, triangle_lights_A/B, lower_lights, 2nd_tier_lights, spotlight lenses) use light.mat, which is unlit white with use_environ 0. In the original they glow because the PostProc bloom picks them up. film_budokan's bloom is colour (1, 0.5, 0, 1), intensity 0.75, threshold 3. Our rev 30 bloom differs (section 5.2), so it does not give the same glow.
- **The large spotlight beam.** Budokan's Spotlight.spot (length 2650, radius 150 to 1250, showing) draws a hard-edged bright slab in ours. At s20 everything right of about x = 975 is brighter and smeared. With the beams switched off (GD09_SPOTS without 'b') the slab goes away. This is the same fault as the Rooftop sky (section 3.1).

### 2.3 Still open
- [Q] Why the ceiling and stands are black in ours. The ceiling group's env (ceiling.env) has ambient 0 and three point lights: skylight (0.68, 0.73, 0.84, range 900, at z 1945), skylight_l and skylight_r (about 1.5, range 2000). The seating envs also have ambient 0. If those lights fall off too fast or never reach the roof, the roof stays black. Next step: draw the roof with GD09_DRAWDBG=roof:nolight and compare that with the original at the same song time.
- [I] Engine order: first ns_start and the slot triggers, then the bloom (5.2), then the beam fix (3.1). Re-check Budokan after each step.

## 3. Rooftop sky white and Lucy studio cold

### 3.1 Rooftop: the white sky is the spotlight beam pass, not bloom [C, measured in ours]
Don't Let Me Down, s22, the same frame in each run:

| run | sky right (900..1280, 0..200) | sky left (0..300, 0..150) |
|---|---|---|
| post off | 129 162 195 | 136 173 209 |
| post on | 250 254 253 | 103 141 165 |
| post on, bloom buffer only | black | black |
| post on, DOF buffer only | 120 158 195 | 141 174 209 |
| post on, all spotlights off (GD09_SPOTS=x) | 85 122 148 | 108 145 166 |
| post on, beams only (GD09_SPOTS=b) | 249 255 255 | 108 145 166 |

- The white area has a hard vertical edge, which is the silhouette of the beam's cone.
- The beam is Rooftop's Spotlight.spot in main_stage_spotlight.grp. It is a huge cone: length 1600, radius 850 to 1650, colour (0.435, 0.506, 1.0), intensity 1, showing 1, with no trigger or PropAnim that hides it.
- The SpotlightDrawer is rev 4: total 1, base 1, smoke 0.6, range 250, with no proxy, so there is no density map. Our composite therefore adds the beam buffer × (base × 0.01) × (total × 32) = 0.32 × beam.
- The bloom theory in the earlier summary is wrong. In this frame the bloom buffer is black.
- [I] The original's beam is faint here, so either the beam buffer is much smaller in the original or the composite factor differs. Likely causes:
  - (a) the ray segment inside the cone is not clipped to the scene depth, or is clipped badly when the depth is at the far plane (sky);
  - (b) the cone is not limited to its start and end planes;
  - (c) the whole camera sits inside the cone, so the integral runs over the full far distance.
  [Q] To settle it, trace the beam pass in the original (Xenia trace build) for one Rooftop frame and compare its render-target values with ours. Budokan's slab (2.2) is the same fault.
- Smaller sky points, not verified: sky_base.mat is unlit (0.65, 0.73, 0.77), sky_box_clouds uses blend 3 with colour (0.36, 0.63, 0.85), and the city skybox texture is lit (use_environ 1). With the beams off, our sky is darker than with the post-processing off. That comes from film_rooftop's colour transform (in_lo 0.176, saturation −20, lightness +10, out_hi (1, 1, 0.906)), which is expected.

### 3.2 Lucy: the wrong member envs, and no start trigger [C]
Lucy In The Sky, s20. The first dir is abbeyroad01default, a one-record dir whose sub-file is abbeyroad01.milo.

- **Wrong environ found.** Ours logs george.env, john.env, paul.env and ringo.env with:
  - lights char_left.lit (white) and char_rim.lit (teal 0.059, 0.569, 0.553), both parented to world.cam;
  - ambient (0, 0, 0.5); paul's ambient is (0.31, 0.31, 1.0).

  Those are the member envs of the greenscreen scene milos and the field and goodmorning dreamscapes. abbeyroad01.milo's own george.env holds shadow_ref_george, george_left, george_right and george_highlight (likewise for each member).

  [I, from the engine source] Cause: ours searches the current dir's root first, and the root's lookup falls through to its *linked* dirs (the scene milos loaded for the song) before the second root, the abbeyroad01 sub-file, is tried. The original looks for `<member>.env` only in the current dir and its own sub-files.

  Fix: search the dir and its sub-files (and inline sub-dirs) first, and never the cross-milo linked set for this lookup. This is the cold purple and blue on the band.
- **No start trigger.** abbeyroad01's ns_start.trig:
  - sets char_color_default.anim at frame 0: george_left.lit warm (0.851, 0.745, 0.592) and george_right.lit blue (0.376, 0.459, 0.584);
  - sets Char_colors, color_BW_shift and color_Bulldog_shift at frame 0, which is neutral colour adjust;
  - sets the room hide and visibility anims at frame 0: wall, windows, wood_floor, doors, props, cloths, ctrlroom, screen, roomhide, oc_hide;
  - sets hide01..04 at frame 4;
  - plays filmgrain_hide over 0..1;
  - starts the ashtray smoke and tape loops;
  - shows steinwaygrand_bench and 3mm23_8track01.

  The room is dark in ours because none of this runs, and the slot trigger (Abbey Road's room_lights.anim frame per configuration) never fires either.
- Presets.anim frame 1 is a blue and purple set (main_room_light (0.384, 0.443, 0.969), ambient (0.051, 0.047, 0.137)). Nothing in Lucy triggers it, and ours does not apply it either, so it is not the cause [C].
- char_env_brighten.anim (george ambient from (0.176, 0.208, 0.267) to (0.676, 0.512, 0.384)) is keyed by triggers, not at start [I].
- After the fix, the main room env is main_room.env: ambient (0.25, 0.19, 0.19), warm key lights and colour adjust on. That already matches the original's warm walls once the hide anims and room_lights run [I].

## 5. DOF and bloom in gameplay

### 5.1 DOF [C]
**Per frame, from the CamShot**
- Interpolate blur_depth, max_blur, min_blur and focus_blur_multiplier linearly by t between the current keyframe a and the next keyframe b.
- Focus distance for a keyframe = |camera position − the world position of its focal target|.
  - With no focal target but some resolved targets, use the distance to the **average of all resolved target world positions** (the centroid, cached per keyframe).
  - When only one of the two keyframes has a focus, use that keyframe's distance for both, with no fade.
- DOF is on only when the shot's use_dof is set **and** a focal target or some target resolves. Otherwise DOF is disabled for the frame.
- The DOF set call receives focal = distance × (1 + focus_blur_multiplier).

**Differences in ours**
- Ours falls back to the first target instead of the centroid.
- Ours fades max_blur when only one keyframe has a focus.
- [Q] Ours may not disable DOF when nothing resolves.

**The set call** (global scale and offset parameters are identity unless a debug cheat changes them)
- depth = max(0, blur_depth), and at least 0.001.
- max = clamp(max_blur, 0, 1); min = clamp(min_blur, 0, 1). The effect is enabled when max > 0.
- zdev(d) = (far / (far − near)) × (1 − near / d), mapped into the camera's z range.
- zFocus = zdev(focal), or 0 when focal < near. zEdge = zdev(focal × (1 − depth)).
- zFocus is forced to at least zEdge + 0.001. Ours does not do this; it only guards a span near zero.

**The composite constant**
(1 / (zF − zE), −zF / (zF − zE), min(min_blur, max_blur), max_blur, or 1 when max_blur is negative).
Ours matches, apart from the zFocus rule above.

**Apply**
- Downsample the world buffer to a **quarter-size** buffer, W/4 × H/4 (320 × 180 at 720p). Ours uses 640 × 320.
- Blur horizontally, then vertically. Each pass has 7 taps at −2.5, −1.5, 0, 1.5, 2.5, 3.5, −3.5, each with weight 1/7.
- Each tap's UV offset = tap × width_scale × 0.666 × (W/4) / 204800 in x, and tap × width_scale × 0.666 × (H/4) / 64800 in y. At 720p that is about 0.666/640 in x and 0.666/360 in y. width_scale is 1 by default.
- Ours: 0.666/640 in x (matches) and 0.666/320 in y (the original's is 0.666/360, about 11% smaller); the blur is done at twice the original's resolution, so its footprint in pixels differs [C for the constants].

**Evidence**
Budokan s90 is the same shot in both games. The original's billboard is blurred and ours is sharp. [I] This is the centroid rule plus the buffer size.

### 5.2 Bloom [C]
- Enabled when bloom_intensity > 0 or bloom_color.a > 0.
- Bright-pass constant = (0.3, 0.59, 0.11) / T with w = T, where T = max(bloom_threshold, 1). So the threshold works on luminance divided by T. It is never "off above 8".
- Three levels at W/4, W/16 and W/64. Each level is downsampled from the previous one, then blurred with a separable 15-tap gaussian:
  - weights, symmetric about the centre: .01593 .02708 .04242 .06125 .08151 .09997 .11299 .1177 .11299 … .01593;
  - offsets −6.5 … 7.5.
  The three results are combined in the composite.
- Bloom colour constant = bloom_color.rgb × bloom_intensity.
- The record order in the PostProc file is colour, intensity, threshold.
- Values seen:
  - film_budokan: colour (1, 0.5, 0, 1), intensity 0.75, threshold 3;
  - film_rooftop: the same bloom, plus in_lo 0.176, saturation −20, lightness +10, out_hi (1, 1, 0.906).
- Ours (rev 30 path) is a fitted bloom: tinted, size 10, gain ×2, no threshold, switched off above threshold 8, using half and quarter buffers. Replace it with the three-level pyramid, the luminance/T bright pass and colour × intensity.
- [I] The bright pass's exact curve (subtract and clamp) is in the shader. The constant above is certain; how the composite combines the three levels is [Q].

## 6. Stars and multiplier

### 6.1 The star meter goes gold too early [C]
- The original never reads the plain `thresholds` list in star_thresholds; the string is not referenced at all. It picks a band_thresholds row by **instrument mask**: the row whose instrument count equals the number of set bits and whose every instrument bit is set. A single guitarist uses the guitar-only row.
- For i from 7 down to 1:
  - threshold_i = th[i] × base_score + bonus[i] × bonus_base (bonus_thresholds are all 0 in the data);
  - when the difficulty flag is set, difficulty_thresholds[i−1] must be at or below the current difficulty (Easy for the first five, then Expert, Expert);
  - the first i with score ≥ threshold_i gives stars = i + (score − th_i) / (th_{i+1} − th_i), with the fraction 0 at the top star.
- Below star 1, stars = score / th_1.
- Guitar row: 0.21, 0.46, 0.77, 1.85, 3.08, 4.52 (gold, star 6), 45.2.
- Ours uses the "(solo)" set, which falls back to the plain thresholds list (gold at 4.0 × base).
- Checks against the data:
  - I Feel Fine, base 16,633: ours goes gold at 66,532 and the original at 75,181. The original shows cream at 69,191, which matches.
  - Come Together, base 21,272: ours goes gold at 85,088. The original needs 96,149, which is above the final score of 92,450, so it never goes gold.
- Fix: a single player uses the band_thresholds row for its instrument mask, with the difficulty gate. gold_stars.trig at stars ≥ 6 stays.

### 6.2 Budokan 3x versus 4x at s20 is a capture offset [C]
- The single-player multipliers are (0 → 1x)(10 → 2x)(20 → 3x)(30 → 4x).
- In Paperback Writer Expert guitar, note 30 is at 20.13 s (a two-fret chord).
- The score through note 29 (19.94 s) is 1,943, which is ours. Through note 30 it is 2,143, which is the original.
- So the original frame is at least 0.19 s later. This is not a bug; no change.

## 7. What r4 and r6 got wrong
- r6 5.2: the DOF focal fallback is the centroid of all resolved targets, not the first target. The one-sided focus case uses that keyframe's distance for both, with no max_blur fade.
- r6 [Q] on the DOF constants: the buffer is a quarter of the picture (W/4 × H/4), not 640 × 320. The UV steps scale with the buffer (/204800 and /64800).
- r6 and the engine's rev 30 bloom: the bloom is not a tinted bloom that is off above threshold 8. It is a three-level pyramid with a luminance/T bright pass and colour × intensity (5.2).
- r4 2.4 step 4 (ns_start) and r4 4.10 (slot triggers) were right, but the engine implemented neither. r4 did not say that custom_start_trigger replaces ns_start for venue-type dirs, or that the previous trigger is reset.
- The member-env rule (r6 1.2 step 1) is right, but the engine's lookup reaches linked scene milos before the dir's own sub-file (3.2).
- The engine's single-player star rule (the "(solo)" set falling back to plain thresholds, from a gd08/RB2 measurement) does not apply to this title: it uses band_thresholds by instrument mask (6.1).
- The earlier r9 working theory that bloom causes the white Rooftop sky is wrong. It is the beam pass (3.1).
- r4 3.4/3.5 and r6 2.2 (shot pick, empty dream shots): see Part 4 section 4.8 and Part 1 section 5.
- r4 3.6 and 3.8: see Part 1 section 5.

## 8. Suggested engine change order
1. Placement before the cut teleports (Part 1 section 3.1).
2. Start trigger and slot triggers (section 0; Part 1 section 1.2).
3. Member-env lookup scope (3.2).
4. Scene transform to the camera (Part 1 section 1.3).
5. PropAnim property appliers (Part 1 section 2.2).
6. Single-player star rows (6.1).
7. Shot pick rules (Part 4 section 4.9).
8. DOF centroid, zFocus rule and quarter buffer (5.1).
9. Bloom pyramid (5.2).
10. Beam pass trace and fix (3.1, 2.2).
11. Projected render targets (Part 1 section 4.1).


---

# Part 1 (topic 1)

# gd09 r9 part 1: dreamscape scenery and dreamscape shots without the band

Written as differences from the current engine (feature/wave15-insects, binary build/devv as of the a2 audit).
Tags: [C] confirmed in code, data or our own run logs; [I] inferred; [Q] open. Addresses are in notes1.md.
Evidence runs (ours, headless, GD09_SHOTLOG): ~/gd-scratch/gd09/r9/run/{lucy1,within1,ct1}.log and their stills;
original frames from a2/rec/beginner (song time = rec time - offset in a2/xref3/INDEX.txt).
Data tools: r9/p1/trig.py (EventTrigger decode, every record reads to its end), r9/py/pa.py (PropAnim dump),
r6/py/envdump.py, r6/py/mats.py, r6/py/shots.py.

Summary of causes, by symptom

| symptom (a2 D1 / D2) | cause(s), section |
|---|---|
| Getting Better: plain grey curtain all song | PropAnim `mat` key on a Mesh not applied (2.2); tex_xfm x / x_scale / y_scale not applied (2.2); Group rotation not applied (2.2) |
| Lucy s56-s115: flat purple, no band | scene directory transform not hung from the camera (1.3); ns_start.trig never fired (1.2); teleports lost after a dir change (3.1) |
| Within You s36 / s49: nothing behind the track | teleports lost after a dir change (3.1, s49); camera parented to a member's `head.coll` (3.2, s36) [Q]; scene transform (1.3) |
| Come Together from s124: studio stays / no swirls | PropAnim `mat`, position / rotation / scale, tex_xfm x, Environ ambient_color not applied (2.2) |
| Hello Goodbye s20 / s60: beige wall, no flowers | venue TexRenderer output never reaches projected lights (4.1); ns_start.trig never fired (1.2) |
| Lucy s0: keyboard_organ.trig "not found" | trigger lookup does not search the dir's sub-files (1.2) |

---------------------------------------------------------------------------------------------------

## 1. Switching minivenues and scenes

### 1.1 What the original does on a scenetrigger [C code]
Applying a scenetrigger `name` (dreamscape only):
1. Split at the first `_` into `dir` and `trig` (as r4 3.6).
2. If `dir` names a loaded venue slot (venue0..3; minivenues and greenscreendir): make that dir current
   (1.2). The "current name" becomes the dir's name.
3. Else, if it names a loaded scene slot (scene0..7): ACTIVATE THE SCENE (1.3). The current name becomes
   `greenscreen`.
4. If `trig` is not empty: reset the previously fired scene trigger (its reset method, [I] what reset
   does), find `<trig>.trig` in the CURRENT DIR (searching its sub-directories, see 1.2) and trigger it;
   remember it as the last scene trigger. If not found, nothing else happens.
A director "forced scene" debug setting replaces `dir` when set (debug only).

### 1.2 Making a dir current: the start trigger [C code]  (engine: MISSING)
Every time the current dir changes (venue, minivenue AND scene), after the waypoint configuration, the
members' environs, the dreamscape material flag and Wind.wind (all already done, r6):
1. Reset the previous dir's start trigger (if any) and forget it.
2. If the new dir's type is `venue`: the start trigger is the object named by the dir's
   `custom_start_trigger` property.
3. If there is none: the start trigger is `ns_start.trig`, looked up in the new dir.
4. Trigger it (fire it now) and remember it.

Engine: there is no `ns_start` / `custom_start_trigger` code at all. What this loses [C data]:
* kaleido01 (Lucy s56-s115): ns_start starts plane01/02/03.mnm (MatAnim loops), sets planecolor.anim to
  frame 30 (plane colours, ScreenMask colour, member light colours) and kaleidoshow.anim (shows the 3
  planes and the mask).
* lucykaleido: ns_start loops kaleid_mesh_rotate.anim and kaleid_go.anim and shows the kaleidoscope meshes.
* performancespace03 (Hello Goodbye s14-s26, s52-s64 ...): ns_start loops renderlady_back.anim and
  rainbow.anim, sets render_charlight.anim, shows the render curtains and hides the screen girls.
* abbeyroad01.milo (sub-file of every abbeyroad01* minivenue) has its own ns_start.trig.

Lookup scope [I, from the data relying on it]: the original's object find on a dir also searches the
dir's sub-directories, which include the sub-FILES it loaded (abbeyroad01default -> ../abbeyroad01/
abbeyroad01.milo). Evidence: Lucy's first key is `abbeyroad01default_keyboard_organ`, and
`keyboard_organ.trig` exists only in abbeyroad01.milo (it hides steinwaygrand_bench). Ours logs
"scenetrigger fire keyboard_organ.trig in abbeyroad01default: not found" [C log]: the App's findTrig
walks only the dir and its inline sub-dirs. Fix: search `p9::Director::dirsOf(dir)` (dir plus sub-files),
for the scenetrigger's `<trig>.trig`, for ns_start.trig and for custom_start_trigger alike.

### 1.3 Activating a scene: the scene hangs from the camera [C code + C data]  (engine: MISSING)
Activating scene dir S when it is not already current:
1. Un-parent the transform of the old current dir (parent = none).
2. Make S current (1.2: waypoints from S and its sub-file greenscreen.milo, `<m>.env`, ns_start ...).
3. Parent S's own transform to the new current dir's camera object, i.e. S's WorldDir camera
   (`world.cam` in every scene) [I: which field; C: the call and that it is a parent change].

Data [C, all 38 scene WorldDirs]: every scene's own transform already names parent `world.cam`, with a
local offset in front of the camera (kaleido01 (8, 235, 2), kaleido02 (0, 361, 17), vines01 (0, -100, 0),
moire02 (0, 120, 0), stripes0N about (0, 140..220, 6..26), fireworks0N (0, 200, -82)). The stored world
positions sit next to the greenscreen stage (kaleido01 world (-71, -165, 1285); the band is teleported
to z 1205-1240 there). greenscreendir is also parented to world.cam. Minivenues are NOT (parent empty).
Scene contents hang from the dir: kaleido01's Plane01/02/03.mesh, lucykaleido's kaleidoscope_0N.mesh,
withinkaleido's mesh and 7 of within's groups name the scene dir as their parent; others hang from
world.cam directly (char_* lights, some groups and particle systems).

Engine [C code]: render/scene_gpu ScenePose::world resolves "parent == my own dir's name" through
dirXfm_, which is only ever set by the UI view; in venues it is empty, so those objects stay at the scene
file's local origin (about z 0) while the greenscreen camera is near z 1290. Result: only the ScreenMask
(a full-screen quad, order -3) is visible, i.e. Lucy's "flat purple" (mask colour (0.204, 0.051, 0.188))
and Within You's flat blue / black.
Fix:
* For every scene (and any dir whose own Trans names a parent), give the dir a world transform:
  dir local x world(parent). When the parent is a Cam (`world.cam`), use the drawn shot camera, exactly
  as ScenePose already does for objects whose parent is a Cam (setCamParentsFollow).
* Objects whose parent is their own dir name compose with that dir transform (dirXfm_ for venue dirs).
* Only the active scene is drawn (already so), so one camera-following transform per frame is enough.

### 1.4 What is drawn, and the "greenscreen" [C data, C strings; I where marked]
* There is no chroma key and no render-to-texture of the band. The binary has no chroma / key-colour
  string; greenscreen.milo holds only color_bars.mesh, 9 camera TransAnims, a P9WaypointConfiguration
  and 379 BandCamShots; chars.milo and greenscreen.milo have no TexRenderer.
* "Greenscreen" = the band is teleported by every greenscreen shot to a stage far from any geometry
  (z about 1205-1240, all members, teleport 1 on every target), and the active scene's backdrop hangs from
  the camera (1.3). The scene's ScreenMask (draw order -3 in kaleido01, drawn first) is the background
  colour; the scene meshes, particles and projected lights draw over it; the band draws in the normal
  world pass. Ours already sorts by draw order with masks first at -3 [C], so no compositing change is
  needed once 1.3 and 3.1 are fixed.
* Scene TexRenderers exist only to feed projected lights (lightboke render01.rndtex -> render01.tex ->
  projected.lit; projectionbird; projection) or materials (renderlady.rndtex) (4.1).

### 1.5 Camera source in scenes [C code]  (engine: correct)
With the current dir of type `scene`, the camera manager's shot source is the director's greenscreen dir
(greenscreendir's first sub-directory, greenscreen.milo); else the current dir. Our pick() uses
greenscreendir + its sub-files: the same shots [C: our logs pick gjpr_f09 / j_n01 / sit_* from
greenscreen.milo]. Scene files' own BandCamShots (fireworks02 has 4) are therefore never picked by the
camera manager [I].

---------------------------------------------------------------------------------------------------

## 2. Scene animation: triggers, clocks and properties

### 2.1 Clocks [C data; I for the task units]
* Everything that moves in a dreamscape is a PropAnim / MatAnim / TransAnim / MeshAnim started by an
  EventTrigger (scenetrigger triggers, ns_start, BandCamShot triggers). Nothing in the director drives
  scene anims directly.
* EventTrigger rev 12 anim entries (r9/p1/trig.py; ours reads the same layout, scene/world_objects.cpp):
  anim, blend, wait, delay, enable, rate, start, end, period, type (range / loop), scale.
  - rate 0: 30 frames a second of song time, times `scale` (kaleido01 plane01.mnm loop 0..300 scale 0.1).
  - rate 3: one frame per beat (performancespace06 clouds_beat 0..15 loop, lighting_beat 0..10 loop).
  - start == end: set that frame once (curtain_material_switch 1.1..1.1, planecolor 30..30).
  - start > end plays backwards (wallfade cometogether_allOUT: wf_ctrlroom 20..10; halfOUT 20..17).
  Ours supports these units (World::AnimArgs) [C]. Check reverse ranges (start > end) play backwards
  rather than clamping [Q: not tested].
* The song.anim clock (frames = seconds x 30) is separate and only drives the director keys.

### 2.2 PropAnim properties the dreamscapes use that the engine does not apply [C code + C data]
World::propAnimFrame applies only: `showing`; ScreenMask color / alpha / screen_rect; Mat color, alpha,
diffuse_tex (non-empty), tex_xfm.y, tex_xfm.yaw; Environ in_lo / in_hi / out_lo / out_hi; PostProc
fields; Light color; TexRenderer draw; event keys. Counts below are keysets over all dreamscape PropAnims
(r9/py/pa.py histogram); each is missing in ours:

| target . property (key type) | keysets | where it matters |
|---|---|---|
| Mesh / Trans / Group / Light / ParticleSys `position` (5), `rotation` (4, quaternion), `scale` (5) | about 1170 | wallfade wf_planemat_swap (Plane02 scale / rotation / position), Getting Better lighting_beat / lighting_spin (charlights_parent.grp rotation: the members' light colours sweep), lucykaleido kaleid_mesh_rotate, abbeyroad01field gs_* cut-outs, fireworks trans_fire |
| Mesh `mat` (2, object) | 145 | Getting Better curtain_material_switch.anim: curtain_render.mesh is stored with curtainrender_invisible.mat and gets point_lines / clouds / dots / zig_zags / blocks .mat only through this key; curtain_mask.mesh likewise. Lucy kaleid_mat_switch, Come Together wf_planemat_swap (Plane01/02) |
| Mat `tex_xfm` x, x_scale, y_scale, z_scale, z, roll, pitch (0) | about 490 | every curtain pattern's scroll / spin (dots_beat x 2.93 -> 0.82 per beat, curtain_mat_spins x 1 -> 0 over 30 frames), Come Together stripes (ct01_stripes x 0 -> 1 over 100 frames) |
| Mat `blend` (6, symbol: kBlendSrcAlpha, kBlendSubtract ...) | 125 | Come Together wf_animdee*, indian0N colour anims |
| Mat `diffuse_tex` with an EMPTY name | (part of 47) | blocks_beat / curtain_mat_spins set blocks.mat's texture to none: ours ignores empty names; must clear the texture |
| Environ `ambient_color` (1) | 165 | wallfade wf_PropAnim / wf_animations (main_room.env, planes.env), ocean env_blue |
| Environ hue / saturation / lightness / contrast / brightness (0), fade_end | about 270 | performancespace01 curtain_color, fireworks02 char_colors, cloudy, moire03 |
| ParticleSys emit_rate.x/y, frame, mat, start/mid/end colours, sizes, mid_alpha | about 150 | within nebula_color, ocean bubbles / seaweed, field gs_george |
| Light intensity, texture, topradius, botradius, range | about 45 | ocean spot_switch, abbeyroad01 room_lights |
| Spotlight intensity / color | 18 | performancespace02 room_dimmer_spots |
| Group `environ` (2) | 16 | field materialswap |
| Mat z_mode, intensify, prelit, alpha_write; ScreenMask `mat`; MeshAnim / Flare showing | < 30 | abbeyroad01 screen.anim, russr raysmask |

Semantics to implement [I: as RB2's property handlers; the key types are C]:
* Trans position / rotation / scale set the LOCAL transform (rotation keeps scale, scale keeps rotation);
  interpolation 1 linear (rotation: slerp), 0 step, as the existing float keys.
* Mesh `mat`: the key's (dir, name) resolves a Mat (in the named dir, else the anim's dir); the mesh draws
  with it from then on (keep a per-mesh override in ScenePose, like MatState).
* Mat tex_xfm components set the material's texture transform translation (x, y, z), scale (x_scale ...)
  and Euler angles (yaw, pitch, roll); keep the existing yaw rule.
* Mat blend: symbol -> blend enum.
* Environ ambient_color: replaces the environ's ambient; hue ... brightness rebuild the environ's
  ColorXfm (the same rebuild PostProc keys already use).

### 2.3 Getting Better (performancespace06) in detail [C data]
* Each `performancespace06_<x>` key fires `<x>.trig` in performancespace06 (found: the trigs are in the
  inline performancespace06_lighting dir, which ours already searches).
* e.g. dots_spin.trig: curtain_mat_spins.anim loop 0..30 (rate 0), curtain_material_switch.anim 2..2
  (-> curtain_render.mesh = dots.mat), dots_beat.anim 30..30, char_color.anim 30..30 (member light colours),
  lighting_spin.anim loop 0..10 rate 3 scale 3; hides curtain_mask.mesh.
* regular.trig: curtain_material_switch -1..-1 (curtainrender_invisible.mat: the plain curtain), everything
  else to frame 0.
* The patterns are curtain_render.mesh drawn over the curtain with the pattern mats (blend 4, z mode 2,
  proj_lights 1), scrolled by tex_xfm keys. With 2.2 (mesh mat, tex_xfm x / scale, group rotation) and
  empty diffuse_tex this song needs nothing else.

### 2.4 Come Together (abbeyroad01wallfade) in detail [C data, C log]
* The song never changes dir: every key is `abbeyroad01wallfade_<x>`; ours fires all of them ("fired" in
  ct1.log) and the `showing` keys work (the room goes black at s128 in ours too).
* Missing: the swirl planes (Plane01/02.mesh, draw order -20, mats ct0N_stripes*) get their mat, scale,
  rotation and position from wf_planemat_swap.anim and their scroll from wf_animations0N.anim (tex_xfm x),
  the dee anims switch blends (kBlendSubtract / kBlendSrcAlpha), main_room.env / planes.env ambient comes
  from wf_PropAnim / wf_animations. All 2.2.
* [Q] At s150 ours shows the studio walls again (after ctdee03 at 149.48, which loops wf_roomhide 2..3 and
  wf_hide0N 0..1, all of whose keys are 0 = hidden in that range). Re-check after 2.2 with GD09_SHOTLOG;
  suspects: the loop wrap at the range end, or the shot's camera seeing walls outside the hide lists.

### 2.5 Resetting the previous scene trigger [I]
The original calls the previous trigger's reset method (not "stop its anims"). Ours stops the previous
trigger's anims (App onTrigger). Since every pattern trigger sets every anim it uses (range a..a), the
visible difference is small; keep ours unless a case shows otherwise [Q: the reset method's behaviour was
not decoded].

---------------------------------------------------------------------------------------------------

## 3. Dreamscape shots without the band

### 3.1 Teleports are undone when the dir or configuration changes in the same frame [C code + C log]
Original order (one director poll): apply the pending scenetrigger (which makes the dir current and
re-places every member at the new waypoints immediately, 1.2), then pick and cut; the new shot's
BandCamShot targets then teleport members (greenscreen shots teleport all four to z about 1220).
Ours: p9::Director::update picks the shot; App calls director_->forceShot(s), which starts the shot and
applies p9Place + p9Teleport at once; only AFTER that, the App sees placement() != placedApplied and
re-places every member at the waypoint slot (greenscreen waypoints are near z 35), undoing the teleports
for the whole shot.
Evidence:
* lucy1.log: "shot started gjpr_f09.shot at 56684 ms" then "p9: place george slot 0 at -139.7 -12.6 34.5";
  camera at z 1294, band left near z 35: s58 / s60 show only the backdrop. j_n01 at 61.9 s (no dir
  change) shows John (teleport kept).
* within1.log: "shot started sit_gjp_n02 at 44958 ms" then "p9: place george slot 9 ..." (scene switch to
  `within` at 44.96 s): s49 = a2's empty Within You s49. Same at 29.67 s (withinkaleido).
Fix: apply the waypoint placement (and env / outfit updates) BEFORE taking the shot in the same frame
(move the placement block above `takeShot()`), or re-apply the current shot's teleports after any
re-placement. Configuration-only changes (placement_ bump) have the same problem.

### 3.2 Within You s36: dc_g_singcu [Q]
dc_g_singcu (greenscreen.milo) hides john / paul / ringo and its two keyframes are parented to
(`george`, `head.coll`) with fov 0.349; the camera sits about 31 units in front of George's head.
`head.coll` is a CharCollide in char/george/gen/george_skeleton.milo. Ours shows nothing at s36 (no dir
change at 33.6 s, so 3.1 does not apply). Check that Band::objectXfm(george, "head.coll") resolves a
CharCollide (its own transform under its bone); if it fails, the keyframe falls back to the unparented
xfm (0, 31, -10) near the world origin. The original at s36 shows George's head as a posterised
silhouette (george_face_fx_show.trig).

### 3.3 Lucy s90 "band small and far" [I]
Probably the same GJPR_FAR / greenscreen shots: after 1.3 and 3.1 re-check. Shot choice and duration are
part 4 (other agent).

---------------------------------------------------------------------------------------------------

## 4. Render-to-texture and projected lights

### 4.1 Venue TexRenderer outputs never reach projected lights [C code]  (Hello Goodbye's flowers)
Data [C]: performancespace03 light_projector.rndtex draws light_projector.grp (flower01.part,
flower02.part, light_projector.mesh) through render_cam.cam into render_projector.tex; that texture is
projected by flower_projection01.lit / 02.lit (type 3, colour (2, 1.89, 1.69) / owner, top 130, bottom
150, range 1000), which are in performance_space_main / left / right / screen.env; the curtains' mats
(render_curtain.mat, stage_curtain.mat, floor, drum riser) have proj_lights 1. That is the pink flowered
wall. Other render-target projectors: submarine / ocean water_render.tex (caustics), lightboke /
projectionbird / performancespace02rev render01.tex, performancespace02 / 04 / projection gobo_render.tex,
hillside cloud render_texture.tex, kaleido02 projected.lit.
Engine:
* render/venue_view builds a TexRender for light_projector.rndtex, but binds its target only to materials
  whose diffuse is the output texture (none here) and never calls pose.setTexTarget (only ui_view does).
* render/scene_gpu lightEnv: `pose->texTarget(tex)` is therefore 0; render_projector.tex has no bitmap
  and no file, so `id` stays 0 and the light is SKIPPED (`if (!id.id) continue`). Even when a target is
  registered, GD09_PROJ_TARGETTEX is off by default, so the slot is left empty (bound as white).
Fix:
1. Venue TexRenderers: pose.setTexTarget(out, target texture) every frame they render.
2. For venue (gameplay) projected lights, bind the target texture (row flip as for the materials) instead
   of the empty slot. Keep the UI menu's calibrated behaviour separate if needed (it is RB2-era data).
3. Render each TexRenderer while it is showing, before the world pass (already the order).

### 4.2 Particle systems inside TexRenderers [I]
light_projector.grp's flower particles are only drawn into the texture (they are its draw children and
excluded from the world list, already so). Make sure ParticleSys update runs for systems that are only
drawn inside a TexRenderer (venue_view polls systems "only when drawn since the last poll").

---------------------------------------------------------------------------------------------------

## 5. Corrections to r4 / r6

* r4 2.4 lists the start trigger (step 4) correctly; the engine never implemented it (1.2). r4 does not
  say the lookup reaches the dir's sub-files (keyboard_organ.trig, abbeyroad01's ns_start).
* r4 3.6 step 2 "activate it as the scene shown on the greenscreen" misses the transform work: the old
  current dir is un-parented and the scene is parented to its camera (1.3). That is what places every
  scene backdrop in front of the shot.
* r4 2.4 "What is drawn ... the greenscreendir backdrop plus the current scene": greenscreendir is an
  empty WorldDir (only a sub-file reference to greenscreen.milo, parented to world.cam); the visible
  backdrop is the scene itself. No chroma keying exists (1.4).
* r4 3.8 says scene lighting changes come from triggers and PropAnims "already generic". They are not:
  most dreamscape PropAnim properties (2.2) are not applied by the engine.
* r6 2.2 guessed the empty dream shots fit "a wrong source or a hidden Ringo". The source is right; the
  cause is the re-placement after the cut (3.1) plus the missing scene transform (1.3).
* r6 2.3 (teleport) is right, but must also hold against the same-frame re-placement (3.1).
* r6 1.3 "Greenscreen scenes: char_left/char_right parented to world.cam": true, and the whole scene dir
  is parented to world.cam too (1.3).

## 6. Suggested order
1. 3.1 (placement before the cut): restores the band in the first shot after every scene / dir change.
2. 1.3 (scene dir hangs from the camera) + 1.2 (start triggers, sub-file lookup): Lucy / Within You /
   Hello Goodbye scenes appear.
3. 2.2 property appliers (mesh mat, trans, tex_xfm, empty diffuse_tex, env ambient / colour, blend):
   Getting Better, Come Together, kaleidoscopes.
4. 4.1 projected render targets: Hello Goodbye flowers, Yellow Submarine caustics.
5. Re-run a2's dreamscape pairs and the 2.4 / 3.2 [Q]s.

---

# Part 4 (topic 4)

# gd09 r9 part 4: camera shot pick and shot duration (shot content at matching cut times)

Differences from the current engine (game/p9_director.cpp, game/camera_director.cpp, app.cpp shot glue,
branch feature/wave15-insects). Tags: [C] confirmed in code or data, [I] inferred, [Q] open.
Addresses are in notes4.md. Tools: r9 scratch sim.py / simd.py / cand.py (copies in r9/py4/).

---------------------------------------------------------------------------------------------------

## 4.0 Summary

The cut TIMES are right (song.anim `shot` keys). The shot CONTENT differs for four reasons, in order of size:

1. [C] The original SHUFFLES every category list once, when the venue / minivenue / scene WorldDir is
   loaded, with a random generator seeded from a per-session random number. The engine keeps file
   order. Two original sessions of Hello Goodbye (a1/rec vs a2/rec/beginner) show different shots of
   the same category at the same song time (s30, s70, s80). So an exact per-shot match against one
   recording is not a valid target; only the category (member, distance class) and the cut time are
   reproducible.
2. [C] Round-robin: the original moves ONLY the chosen shot to the end of its category list. The
   engine rotates the chosen shot AND every shot skipped before it to the end. With the same starting
   order this alone changes 37-41 % of the picks (Twist 24/60, Ed Sullivan 27/63, Rooftop 24/65,
   Budokan 30/72; simulation over the real song.anim keys).
3. [C] When a shot's keyframes run out the original does NOT pick a new shot for gameplay categories:
   `shot_over` only acts for LOSE/WIN/OUTRO_VENUE (game outro), OUTRO_MULTI and INTRO_VENUE (pick
   again). The camera holds the last keyframe until the next `shot` key. The engine re-picks in the
   same category on every shot over (app.cpp onShotOver -> Director::shotOver), which adds cuts and
   advances the round-robin.
4. [C] A `configuration` key does NOT cause a cut in the original. It stores the configuration and a
   "configuration dirty" flag; the waypoints are applied at the NEXT cut. The engine sets shotDirty
   and re-places the band at once (extra cut, band jumps mid-shot). The NEW configuration is still
   used by the next pick's filter.

There are no category weights, no per-pick randomness, no shot history beyond the list order, and no
min/max-time rule in the P9 pick. min_time / max_time are not used by the P9 director at all.

---------------------------------------------------------------------------------------------------

## 4.1 When a pick happens [C]

* The `shot` property setter stores the category symbol and sets shot-dirty. It does this on every
  set; the PropAnim sets the symbol keyset only when the key index changes, so two consecutive keys
  of the same category (Hello Goodbye P_CLOSEUP_HEAD 22.13 -> 24.07, GJP_NEAR 50.0 -> 51.53) are two
  cuts (the second pick takes the next shot of the round-robin). Engine: same (key index change).
* Making a new dir current (venue, minivenue, scene) sets shot-dirty, configuration-dirty and
  outfit-pending. Engine: same, except configuration-dirty (see 4.5).
* `configuration` setter: stores the bit (unless a debug forced configuration >= 0 is set) and sets
  configuration-dirty only. NOT shot-dirty. (r4 3.5 is wrong here.)
* Director update, each frame, in this order:
  1. song.anim frame = max(1e-6, seconds x 30) (all keysets fire);
  2. if a scenetrigger is pending, apply it (switch dir / fire trigger);
  3. if a forced shot is set (script force_shot): cut to it and clear it;
  4. else if shot-dirty: CLEAR shot-dirty, then, unless the director is locked (script force_shot
     with a shot) or the debug free camera is on, pick and cut. A dirty flag cleared while locked is
     lost, not deferred.
* Cut = restart the director's shot timer; clear shot-dirty; if configuration-dirty, apply the
  current configuration to the P9WaypointConfiguration (members re-placed, stand flags) and clear it;
  then hand the shot to the world camera manager as "next shot". The camera manager starts it on its
  own next poll (at most one frame later).
* Song start: shot := NO_BAND, scenetrigger pending, the `pick_intro_shot` script handler may return
  a shot; otherwise the normal pick runs.

## 4.2 What ends a shot [C]

* A shot's length = sum over its keyframes of (duration + blend), in frames at 30 per second.
  Engine lengthFrames: same.
* The camera manager advances the current shot by (now - start) x rate. Past the end the camera keeps
  the last keyframe (engine frameShot: same). Looping shots wrap (36 shots on the disc, all in
  scenes such as fireworks02).
* At the end a non-looping shot sends `shot_over` once. world_objects.dta BandCamShot shot_over:
  - LOSE, WIN, OUTRO_VENUE: `game game_outro`;
  - OUTRO_MULTI: director shot := OUTRO_MULTI and pick_new_shot;
  - INTRO_VENUE: pick_new_shot;
  - every other category: NOTHING.
* `next_shots` (9 shots on the disc, all intro_venue_dummy style) play after the shot's own keyframes
  in order; the engine's sequence_ path covers this.
* Engine difference: app.cpp onShotOver calls p9_->shotOver() for every category. Fix: call it only
  for INTRO_VENUE and OUTRO_MULTI (the two that the script re-picks), or route through the script's
  pick_new_shot. Simulated effect in the sampled songs: 0-2 extra cuts per historical song (shots are
  long: 8-27 s), 1-2 per dreamscape song; each also advances the round-robin.

## 4.3 The pick [C]

1. Venue `blank`: no shot.
2. Source dir: the director's current dir; when that dir's type is `scene`, the GREENSCREEN dir
   instead. Every WorldDir (venue, minivenue, scene, greenscreen) owns its own camera manager with its
   own category lists. Engine: same source (C9), lists keyed by dir name: fine.
3. Filter: three "flags_any" entries, each passes when (shot.flags & mask) != 0 -- a zero mask passes
   NOTHING:
   - mask = the director's configuration bit;
   - mask = 0xF000 for special categories (dc_*, WIN, LOSE, INTRO_VENUE, OUTRO_VENUE, OUTRO_MULTI,
     OUTRO_FINALE) or when the world has no current shot, else ~(current.flags & 0xF000) & 0xF000;
     "current" is the WORLD camera manager's current shot (the last one started, any dir);
   - only for a dreamscape song (all its dirs, abbeyroad included): mask = P9SongPref dreamscape_camera.
   Engine differences: it SKIPS the configuration filter when config_ == 0 and the dreamscape filter
   when dreamscape_camera == 0; the original then passes nothing and falls to step 6. No sampled song
   hits either case (every song.anim has a configuration key at frame 0; the 6 checked dreamscape
   songs have 0x20000 or 0x40000) [C data for those; I for the other 15 dreamscape songs].
4. Walk the category list from the front; take the first shot that is enabled, passes the filter and
   whose "crowd ok" byte is set and `shot_ok` handler is true (always TRUE in the dta). There is no
   check against the current shot: the same shot can be picked again (a restart).
5. Move ONLY that shot to the end of the list (list splice). Engine: std::rotate moves the skipped
   ones too. Fix: `list.erase(it); list.push_back(s);`.
6. Nothing passed: walk ALL CamShots of the source dir and its sub-dirs (any category, no filter, no
   enabled or crowd check) and take the first that is not the world's current shot. Engine: stays in
   the category (crowd-ok first), and an EMPTY category returns null (the old shot keeps running).
   Fix: same walk over all of the dir's CamShots in list order. Not hit in the sampled songs (the
   simulated "fallbacks" were same-frame ordering artefacts of the simulation).

## 4.4 Category lists and the shuffle [C code, I seed origin]

* Built in the WorldDir's sync (after load), per camera manager: walk every CamShot of the dir and its
  sub-dirs (whose platform check passes) and append it to its category's list, in the walk order.
* Then, per category: re-seed the generator with the camera seed, and shuffle the list:
  for i = 0 .. n-1: j = i + (rnd() mod (n - i)); swap(a[i], a[j]).
  The generator is re-seeded for EVERY category, so a category's order depends only on the seed, its
  length and its walk order.
* Generator (an R250-style lagged XOR generator):
  - seed: 256 words; s1 = seed x 1103515245 + 12345, s2 = s1 x 1103515245 + 12345,
    word = (s2 & 0x7FFF0000) | (s1 >> 16), seed = s2; read index p = 0, q = 103;
  - next: w[p] ^= w[q]; r = w[p]; p = p+1 (back to 0 after 248); q = q+1 (back to 0 after 248);
  - range(lo, hi) = lo + (r mod (hi - lo)) (r is never negative).
* Camera seed: the WorldDir script `sync_objects` sends `camera_random_seed {gamecfg get
  net_random_seed}` before the C++ sync builds the lists. net_random_seed is set from the global
  random generator when the game session starts [C], so it differs per session [I; confirmed by the
  two Hello Goodbye sessions disagreeing].
* Walk order is the dir's hash-table order, then sub-dirs by index [I: not the file order]. With a
  random seed this does not matter for fidelity.
* Fix: at venue load, shuffle each (dir, category) list with Fisher-Yates (j in [i, n)) using a
  per-session random seed (a fixed seed via an env var for tests and audits).

## 4.5 Configuration and placement [C]

* configuration key: store the bit, set configuration-dirty; NO cut, NO re-placement.
* At the next cut (any source: shot key, dir change, script) apply the waypoint configuration for the
  stored bit, then start the new shot.
* Engine: `config_ = b, shotDirty_ = true, ++placement_`. Fix: drop shotDirty_ there and defer
  ++placement_ to takeShot() when a configuration change is pending. (Configuration keys usually sit
  on a shot key; Budokan has 9 changes, Hello Goodbye 8, Lucy 5, I Feel Fine 3.)

## 4.6 Target member, facing, min/max time: what does NOT exist [C]

* Member choice: none at run time. The category names the member(s) (R_NEAR, GP_NEAR ...); a
  BandCamShot's targets list (init: all four members, teleport FALSE, return TRUE) only carries
  teleport / anim / env_override / focus data per member.
* Facing: only the "not the current shot's facing" filter above. No left/right alternation memory.
* min_time / max_time (ints, frames at 30): used only by the BandCamShot `test_delta` handler (true
  when min_time = 0 or d >= min_time, and max_time = 0 or d <= max_time). The P9 director never sends
  it. The engine implements test_delta for scripts and does not use it in the P9 pick: correct.
  r4 3.4 "duration clamped by min_time/max_time" is wrong.
* zero_time, fade_time: not part of the pick (fade_time is 0 on all but 2 shots).

## 4.7 Concrete cases (a2 recordings, original vs ours at the same song time)

Ours' picks below come from a simulation of the engine's rules over the song.anim keys, and match a
fresh GD09_SHOTLOG run of Yellow Submarine (r9/ours/ys.log) shot for shot.

* Yellow Submarine s20 [C]: key R_CLOSEUP_HEAD at 19.58 s in abbeyroad01ocean, configuration
  kP9Ringo, dreamscape_camera 0x40000, previous shot R_NEAR at 16.90 (both sides show the same
  r_r_n.shot, facing L). Candidates (facing not L): r_r_ch.shot (R, camera (175,-29,50) in front of
  Ringo, hides george john paul) and r_r_ch02.shot (R, camera (102,-107,54) BEHIND Ringo, an over-
  the-shoulder shot whose focal target goes from john's neck to ringo's head, hides george paul).
  Ours takes r_r_ch02 (file order + rotate): the back of Ringo's head fills the frame, sharp because
  we draw no DOF. That is the "camera inside Ringo's head". The original shows Ringo face-on with the
  mic at the right = r_r_ch.shot. Valid pick on both sides; the order differs (4.4, 4.3 step 5). The
  over-the-shoulder look also depends on the DOF (topic 5).
* Rooftop s60 [C]: key R_NEAR at 56.56 (previous J_NEAR, facing L). Ours r_n03.shot (C, camera
  (-91,-66,2) low in front: "Paul+Ringo from the front"). The original shows r_n07.shot (B, camera
  (-76,65,179): the overhead Ringo), the LAST shot of the file order: only reachable through the
  shuffle.
* Rooftop s90 [C]: key GJPR_FAR at 87.27 (previous J_CLOSEUP_HEAD facing C). Ours f01.shot (R, camera
  (524,-739,5): "a wide from another roof"). The original's aerial with onlookers is one of the high
  cameras f06 (135,-511,880), f13 (74,-366,848), f05 (580,-771,407) or f02 (-822,-982,398) [I which].
  Shuffle.
* Ed Sullivan s20 [C]: NOT a pick difference. The original's still is about 0.9 s later in the song
  than ours: its score at s20 is 6,679 vs ours 6,378, and its GP_NEAR cut (key 20.45) shows between
  recording s19.25 and s19.75. So the original shows GP_NEAR (Paul, George, Ringo) while ours still
  shows J_CLOSEUP_HEAD (key 18.68). Inside the J_CLOSEUP_HEAD shot the two framings also differ (the
  original John from the right with the stage lights; ours j_ch01 from the front-left): shuffle.
  The xref3 offset for this song (11750 ms) is about 0.9 s off near s20 [I]; compare mid-shot, not
  within 1 s of a cut.
* Ed Sullivan s90 [C]: scores agree (37,353 vs 37,365). Key JP_NEAR at 89.20 (previous R_NEAR). Ours
  jp06.shot (Paul front close, George behind); the original a profile of Paul and John: another
  JP_NEAR shot. Shuffle.
* Hello Goodbye, two original sessions [C]: a1/rec (offset ~9150) vs a2/rec/beginner (11500) at the
  same song time: same shot at s16 and s40; different shots of the same category at s30 (JP_NEAR),
  s70 (P_CLOSEUP_HEAD), s80 (G_NEAR). This is the proof that the original's order is random per
  session.

## 4.8 What r4 3.4 / 3.5 and r6 2.2 got wrong

| spec | said | correct |
|---|---|---|
| r4 3.4 | round-robin: "the chosen shot and every shot skipped before it move to the end" | only the chosen shot moves to the end |
| r4 3.4 | list order = the dir's shot order | each category list is shuffled at load with a per-session random seed |
| r4 3.4 | fallback: walk the category's shots skipping the current one | walk ALL CamShots of the source dir (any category, unfiltered), first that is not the current shot |
| r4 3.4 | a shot ends after its duration, clamped by min_time/max_time, then a new pick in the same category | no clamp; at the end only shot_over, which re-picks only for INTRO_VENUE / OUTRO_MULTI; otherwise the camera holds |
| r4 3.4 | filters "any bit matches" [I] | confirmed [C]; a zero mask passes nothing |
| r4 3.5 | configuration "marks shot-dirty and repositions the band" | no cut; the waypoints apply at the next cut |
| r4 3.4 | director update order: scenetrigger, forced shot, pick | add: the anim frame first; a dirty flag is cleared even when the pick is blocked (lost) |
| r6 2.2 | fallback "take the first acceptable one" | the first CamShot of the dir that is not current; nothing is checked |
| r6 2.2 | crowd ok | correct; the byte must be NON-zero for the shot to pass (cleared when a crowd entry fails to load) |
| r6 2.2 | "the engine already does" the move-to-end | it rotates (wrong) |

## 4.9 Engine change list

1. Shuffle each (source dir, category) list once at load, Fisher-Yates with j in [i, n), per-session
   random seed (env override for tests). (4.4)
2. Move only the picked shot to the end. (4.3 step 5)
3. Do not re-pick on shot over except INTRO_VENUE and OUTRO_MULTI. (4.2)
4. configuration key: no shotDirty, re-place at the next cut. (4.5)
5. Zero masks pass nothing (configuration 0, dreamscape_camera 0 in a dreamscape song). (4.3 step 3)
6. Fallback: first CamShot of the source dir (all categories) other than the current; an empty
   category also falls back instead of keeping the old shot. (4.3 step 6)
7. Audits: compare the category and the cut time; per-shot framing can only be compared with a fixed
   seed on our side and is random on the original's. [Q] Twist And Shout shows 88 detected cuts in
   ours vs 54 in the original while the song has 60 shot keys and the simulation adds only 2 re-picks:
   the extra detections are likely in-shot motion or flashes, not picks; check with GD09_SHOTLOG.
