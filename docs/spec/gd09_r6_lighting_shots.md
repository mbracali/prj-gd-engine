# gd09 r6: band lighting, shots, Shea grade, see-through, DOF/tint, Abbey Road outfit, mic and HUD box

Written as differences from the current gd09 engine (branch feature/wave15-insects, working tree as of r6).
Tags: [C] confirmed in code or data, [I] inferred, [Q] open. Addresses are in notes.md.
Data tools: ~/gd-scratch/gd09/r6/py (envdump, shots, keys, wp, mats, pp).

---------------------------------------------------------------------------------------------------

## 1. Band lighting: members are dark or black silhouettes

### 1.1 Cause [C]
The original gives each Beatle an environ of its own, and the engine never does for P9.
* Every time the director's current venue/scene dir changes, for each of george, john, paul and ringo:
  look up the object `<member>.env` in the new current dir (the dir and its sub-dirs) and store it as
  that P9Character's environ (empty when absent). This runs on every dir change: venue, minivenue and
  scene alike.
* A BandCamShot target with `env_override` set replaces that character's environ for the duration of
  the shot. The old one is saved at shot start and put back at shot end.
* The character is drawn with ITS environ, not the venue's draw environ.

Engine today:
* P9Director::setCurrentDir only finds the waypoints. rb_band assembleP9 never sets slotEnviron.
* The env_override path (rbShotStart) runs only for RB shots (rbShots_), never for P9 shots.
* band_view therefore falls back to the root's environ. chars.milo has no Environ, so members get the
  default unlit LightEnv: black or flat brown silhouettes.

### 1.2 Fix
1. P9Director::setCurrentDir(d): for each member, `slotEnviron = d->find<Environ>(m + ".env")`
   (searching d and its sub-dirs; null when absent). Set it on the band member every time, including
   minivenue and scene changes.
2. For P9 shots, apply each target's `env_override` at shot start (save the old environ) and restore it
   at shot end, the same as rbShotStart. This is per target, so only the named member changes.
3. Drawing keeps today's band_view order (shotEnviron, then slotEnviron, then fallback), but the
   fallback must not be the unlit default for P9.

### 1.3 What the member envs contain [C data, envdump.py]
* Two directional lights each, `<m>_left.lit` and `<m>_right.lit`, often with colour owners pointing at
  another member's light (for example george_right's owner is paul_right.lit). Colour comes from the
  owner (RB2 rule, already in scene_gpu).
* A shadow-reference light (type 1, colour 0), already skipped.
* Ambient is mostly 0. Exceptions: rooftop george.env (0.518,0.659,0.616), and paul.env in each venue
  with a small ambient and animate_from_preset=1.
* Shea envs add `char_rim.lit` (0.757,0.651,0.576).
* abbeyroad01 envs: use_color_adjust=1 (out_lo 0.0157,0.0078,0.0549), plus a fake-spot
  `<m>_highlight.lit` (type 2, top 60, bottom 30, softness 0.6).
* Greenscreen scenes (for example birds): char_left/char_right parented to world.cam (camera-relative),
  and some have ambient 1.
* Shot overrides: hillside `<m>_silhouette.env`; ocean and submarine `<m>01.env`; sullivan
  `ringo_ambient_raise.env`; shea `crowd_hi_res_field.env` (for detailed crowd members).
* Per-dir animations and triggers drive these lights (already generic PropAnim / EventTrigger content):
  fireworks02 char_envs_*.trig; abbeyroad01 Char_colors.anim, char_env_brighten_ON/OFF.trig,
  char_sihllouette0N.trig; performancespace02 highlight_<m>.trig; submarine char_lights_*.trig; shea
  intro_char_lights.anim.

### 1.4 Character material and shader inputs, against gd08 (RB2)
* Character Mat 55 [C]: blend 1 (opaque), z 1, per_pixel 1, point_lights 0, proj_lights 1, fog 0,
  color_adjust 1. rim_rgb for example skin (0.25,0.1,0.11) power 3 with rim_always_show 1; eyes and
  teeth rim 0.35-0.5 power 4; specular2 (0,0,0,10). environ_map empty. No skin or clothes ramps.
* Shader defines in the binary [C strings]: ENABLE_RIMLIGHT, ENABLE_RIMLIGHT_ALWAYS,
  ENABLE_RIMLIGHT_MAP, NO_LIGHTS, FOUR_POINTS, DIR_LIGHTS, NUM_PROJ, COLOR2. There is NO
  CUSTOM_DIFFUSE, so gd09 has no RB2 skin ramp. Do not apply gd08's ramp path to P9.
* Engine readMat rev 55 [C]: the 4th map string is read into customDiffuseMap (it is environ_map).
  After normDetail it reads 5 flags into rb2Flags and skips 67 bytes, so rim_rgb, rim_power, rim_map,
  rim_always_show, specular2 and alpha_mask are never read. Fix: read them (mats.py has the full field
  order and every record parses with 0 bytes left).
* Rim term [I] (the shader microcode is not in the ark): rim = rim_rgb x pow(1 - saturate(N.V),
  rim_power), x rim_map when set. With rim_always_show it is added unconditionally; otherwise only
  where lit. Add it after lighting, before color_adjust.
* Light rev 13 ends with an Xfm that is the projection texture's scale. It is identity except on
  projected lights [C].

---------------------------------------------------------------------------------------------------

## 2. Camera shot choice

### 2.1 Waypoint byte = stand flag, not visibility [C]  (corrects r4)
Applying a P9WaypointConfiguration (each entry: a Trans plus one u8 per configuration slot):
* For the first 4 entries (the members): set the runtime waypoint Trans's local xfm, parent the
  character to it, and store the byte as the character's STAND flag.
* For the other entries (lights, mics): only the xfm. The byte is unused.
* The stand flag picks the base clip group: mic_stand/mic_sit, keys_stand/keys_sit,
  sitar_stand/sitar_sit, stand/sit.
* Ringo's byte is 0 in every slot (seated). So are the light and mic entries.

Engine: app.cpp calls p9Place(name, xfm, e.slots[slot].second) and p9Place sets
`character->visible = shown`. This hides Ringo in every shot, and anyone seated (for example the
kP9Sitar configuration). That explains "empty mic stand instead of Ringo close-up": Cavern s20 R_NEAR
(key at 19.76) and Rooftop s60 R_NEAR (56.56) frame an invisible Ringo and drum kit.
Fix: never change visibility from this byte. Pass it as the stand flag (p9Assemble today hard-codes
`stand = slot != "ringo"`), and re-select the base group when it changes.

### 2.2 Pick rules (check of r4 section on shot pick) [C, from the disassembly]
* flags_any = the current configuration (the director's configuration field).
* Facing: when the category is special, 0xF000. Otherwise `~(currentShot.flags & 0xF000) & 0xF000`,
  and 0xF000 when there is no current shot. r4 is correct here.
* In dreamscape the songpref's dreamscape_camera flags apply as well (r4 correct).
* MISSING in the engine: the camera manager's find also requires the shot's "crowd ok" byte to be
  nonzero. That byte is cleared when one of the CamShot's crowd entries fails to load [I], and the
  check also runs the `shot_ok` script, which is always TRUE in world_objects.dta. A shot must also be
  enabled. The chosen shot moves to the end of its list (round-robin), which the engine already does.
* Fallback when nothing passes: iterate all of the camera manager's shots, skipping the current one,
  and take the first acceptable one. The engine's fallback differs slightly. Align it.
* When the current dir's type is "scene", the camera manager source is the director's GREENSCREEN dir,
  not the scene dir. Check the engine uses the greenscreen dir's shots in scenes. "dream s40 shows
  the backdrop with no band" and "s60 blown-out white" fit a wrong source or a hidden Ringo [I].

### 2.3 Teleport and cam_teleport [C, exact parent semantics I]
* BandCamShot teleport: save the target's local xfm, copy `to` (world/venue coordinates) into it, mark
  it dirty, set the character's "teleported" flag, and call the teleport_char script, then the
  P9Character cam_teleport(result).
* cam_teleport: when the result is true, re-parent the character to its waypoint. Otherwise unparent
  it, so `to` is in world space. Also stores !result.
* At shot end, restore the saved xfm.
* The engine's p9Teleport calls setXfm only. Make sure `to` is applied as world space (unparented)
  and that the old xfm is restored at shot end.

### 2.4 step_in / step_out [C]
step_out moves the member's waypoint back 42 units along its local Y axis and plays step_out2.
step_in restores the waypoint and plays step_in2. The engine only plays the clip. Add the 42-unit
waypoint offset.

### 2.5 Rooftop s90 (brick wall) [Q]
The original's GJPR_FAR shots there (f..f19) teleport Spotlight.spot. I could not tell which shot ours
picked: there was no shot log, and the binary cannot be run during the build. Re-check after 2.1-2.3
with a shot log.

---------------------------------------------------------------------------------------------------

## 3. Shea colour grade (ours sepia, original blue night)

* [C] The song.anim has one postproc key, film_shea.pp, and no Shea shot has a postprocess
  override. film_shea.pp: out_lo (0.184,0.141,0.125), out_hi (1,0.867,0.682), bloom (1,0.6,0)
  intensity 1.3, noise 0.55, min_intensity 1. A WARM grade, and the original applies the same one.
  ColorXfm record order and AdjustLevels are standard. Do not change the grade.
* The blue comes from the venue lighting [C data]: field.lit (1.31,1.27,1.8); stadium seats_right01
  (0.64,0.73,0.98); crowd_lights (0.37,0.40,0.6) and (0.33,0.28,0.6); stage.env ambient
  (0.467,0.502,0.6); crowd_hi_res.env ambient (0.082,0.29,0.416).
* Ours at s20 draws nothing behind the band: a flat brown, which is the grade's out_lo over black.
  The stands and crowd are lit warm (crowd.env).
* Fix [I]: draw the stadium and sky behind the band, and light the stands and crowd with their own
  environs (stage.env, crowd_hi_res.env, and the shot's env_override crowd_hi_res_field.env for
  detailed crowd). With 1.2 in place, check the I Feel Fine recording at 89.8 s: RGB about
  (80,104,178). [Q] Confirm with a Xenia GPU trace when allowed.

---------------------------------------------------------------------------------------------------

## 4. See-through characters (Paul at Shea s90, John at Budokan s90)

* [C data] Those outfits' materials are opaque: blend 1, z 1, no alpha cut, alpha_write 0. Hair has
  the u32x=2 flag. No PostProc used there has trails or motion blur, and every Beatles shot has
  fade_time 0 (one Budokan shot has 0.28), so no cross-fade explains it.
* chars.milo has a P9TransDraw (trans_draw.td, chars george/john/paul/ringo) and a Group
  `sorted_band.grp` (george, john, paul, ringo) [C data]. P9TransDraw "defers drawing translucent parts
  of characters until this object is drawn" [C dta]. Its draw walks its characters and, for each one
  shown, draws only the translucent pass (the character's draw-mode field 2 = translucent only, then
  back to 1 = opaque only), with the character's environ [C code; I on the mode meaning].
* Fix [I]:
  - Members' opaque meshes (blend 1) draw first with z write.
  - Only blend != 1 meshes (hair cards, eyelashes, mic_trans) draw later, in the trans_draw.td pass,
    after the venue's opaque geometry.
  - Check band_view: blend 1 must use z-write on and blending off. Without the 1.2 environ the members
    are also near-black, which makes a dim opaque surface look like a hole in front of a bright sign.
    Re-check after 1.2.
* [Q] DOF composite: our DOF mixes the low-res blur by depth. If the band pass writes no depth, the
  background's depth (far, blurred) is used at member pixels, which makes members look washed into
  the background. Make sure the band pass writes depth before the DOF composite.

---------------------------------------------------------------------------------------------------

## 5. Depth of field and the dreamscape tint

### 5.1 Tint (ours orange, original pink) [C]
* Every postproc keyset in the Beatles song.anims (44 of 44) has interp 0 (step).
* The Hello Goodbye recording (song time = recording time - 9.0 s) holds pink/red from 85.0 to about
  91.5 s (88.5 s: about 210,80,86) and changes only at the next key (91.57 s, h_o_t_film_yellow).
* The engine's postproc branch sets from = key i, to = key i+1, t = (frame - f0) / (f1 - f0), so it
  blends pink into yellow (t is about 0.76 at s90): orange.
* Fix: with interp 0 use key i only (t = 0, no "to"). Interpolate toward the next key only for
  interp >= 1 [I for the non-zero modes, which do not occur in the data]. postproc_interp director
  keys and forced postprocs keep their own explicit blend.
* h_o_t_film_pink [C]: hot_rate 2, hot_color (1,0.318,0.745), hot_mix 0.2, bloom (1,0.76,1). This is
  the hall-of-time effect, which the post FX already implements.

### 5.2 Depth of field
* [C data] All Beatles BandCamShots have use_dof=1, and every keyframe has max_blur 1.0. min_blur is
  0-0.3 per venue (Cavern 0.1-0.3, Budokan and Shea 0, abbeyroad 0.2). blur_depth is 0.1-0.55, and
  focus_blur_multiplier is mostly 0 or negative (-0.01..-0.3).
* About half the keyframes name only an object as focal target (for example ('george', '') with no
  subpart), and many have no focal target, only targets.
* Differences in the engine:
  1. min_blur is carried in CameraDirector::Dof but DofState::fromShot drops it: the composite
     clamps blur to [least, most], and least must be min_blur, not 0. Pass min_blur. [C fields; I that
     the clamp uses it]
  2. A focal target with an empty subpart must resolve to the object's own transform (the character
     root, or the waypoint for a member). worldTargetPoint then lifts the object's own height for
     characters only when it is a venue Character. Check that band members with an empty subpart
     resolve (band->objectXfm with "").
  3. When a keyframe has no focal target, the original focuses on [I] the keyframe's first target.
     The engine applies that fallback only to menu shots (focalFallback). Apply it to song shots too,
     otherwise those shots get no DOF at all while the original blurs.
* [Q] The DOF shader constants themselves (7 taps, 640x320 low-res buffer) come from GH2 and were not
  re-checked against the gd09 binary.

---------------------------------------------------------------------------------------------------

## 6. Abbey Road studio outfit (ours Sgt. Pepper, original studio clothes)

### 6.1 Rule [C]
* Every change of the director's current dir sets the dream_outfit "pending" flag. The stored symbol
  is not changed: empty by default, or the last director key value.
* The director poll then, when pending, computes:
  - dream = the venue is dreamscape;
  - abbey = the current dir path contains "abbeyroad";
  - useDream = dream and (symbol empty ? !abbey : symbol == "dream");
  - outside dreamscape, useDream = false.
* Each member selects its OutfitLoader outfit: the dreamscape one when useDream, else the historical
  one. The amps (`<m>_amp`) and `mixer` are shown when abbey. Then pending is cleared.
* The set-current-dir step also runs the P9Character dreamscape material swap with !abbey.
* For a dreamscape song the historical outfit is the songpref's `studio_outfit`. Hello Goodbye:
  studio_outfit sgtpepper03_alt_hdp (pep03 torso: the 1967 studio shirts), dreamscape_outfit
  sgtpepper_alt (pep01: the uniform). All 4 members have both milos [C data].
* Hello Goodbye's song.anim starts in abbeyroad01default (t=0) and switches at 14.36 s to
  performancespace03. So the song opens in studio clothes and changes at each scene change.

### 6.2 Engine differences [C, from our hello.log]
1. The first "current dir abbeyroad01default" is logged BEFORE the band is built. app.cpp evaluates
   `p9_->takeDreamOutfit(sym) && band_`, which clears the pending flag while band_ is still null, so
   the first switch is lost. The band was also loaded with cfg.p9Outfit = dreamscape_outfit. Result:
   Sgt. Pepper in the studio at song start.
   Fix:
   - Only take the pending flag when band_ exists (test band_ first).
   - Better, choose the initial outfit with the rule above, from the director's initial current dir:
     abbeyroad gives studio_outfit; a dream scene gives dreamscape_outfit.
2. setCurrentDir sets pending only when the song has no dream_outfit keys. The original sets it on
   every dir change. Set it unconditionally, keeping the stored symbol.
3. The dreamscape material swap (in_dreamscape: saved and dreamscape_diffuse/specular/norm props) is
   not implemented. Apply it on each dir change with !abbey [C code; I which outfits carry the
   props].
* The studio being "dark, not warm brown" is item 1: the abbeyroad01 member envs, with color adjust
  and highlight spots.

---------------------------------------------------------------------------------------------------

## 7. Mic over the highway; teal box at Shea s90

### 7.1 Mic drawn over the highway (Budokan s60) [I]
* In ours, the vocal mic (close to the camera) appears on top of the track surface. The original draws
  the track over the whole world.
* The track is drawn after drawWorld in the same frame. The mic can win only if the track's meshes
  are depth-tested against the world's depth buffer.
* Fix: clear depth (or draw the track with its own depth range) after the world and before the
  track, as RB does for its track/HUD pass. Check rb_track_view and drawBandHud. Nothing in the world
  may sort after the track.

### 7.2 Teal rounded box above the track at Shea s90 [Q]
* It is a HUD/track object, not a venue object. Shea has no ScreenMask, TexRenderer or UI objects, no
  shot draw_overrides and no postproc_overrides [C data].
* It looks like a track feedback panel drawn with no text: a teal rounded rectangle with a cream
  border, centred just above the track's far end.
* Candidates in ui/track:
  - player_feedback.milo solo_score_bg.mesh (solo_score_bg.mat), the solo result box;
  - ending_bonus.milo unison_box.mat (unison_box.tex).
* Fix direction: find which track group the engine shows at that time (GD09_TRACKLOG), and keep it
  hidden unless its trigger (solo end, unison phrase) fired. I Feel Fine has a guitar solo before
  s90 [I].
