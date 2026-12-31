# gd09 spec: venues, band and camera direction in gameplay

Audience: a build agent working in `gd-game-09/engine` who never sees the executable. This document
describes what The Beatles: Rock Band does, in terms of differences from the gd08 (Rock Band 2) engine.
Today gameplay draws only the track on black. Following this spec should give the venue, the band, the
crowd, the camera cuts and the post-processing of the original.

Evidence tags: **[C]** confirmed (record layout matched to the game's own save routine and checked over
every record on the disc, or behaviour read from the code); **[I]** inferred (consistent with data and code,
but not proven); **[Q]** open question.

All layouts are big-endian. `u8/u32/f32` as usual. `str` = u32 length + bytes (symbols, object names and
paths all use it). `list` = u32 count + that many `str`. `Color` = 4 f32 (r g b a). `Vec3` = 3 f32.
`Xfm` = 12 f32 (3x3 rotation row by row, then position), the same as gd08's transform.
`Hdr` = the object header gd08 already reads: u32 revision, str type, u8 hasProps (1: a DataArray),
then str note if revision > 0.

---------------------------------------------------------------------------------------------------

## 0. Parse coverage (all records on the disc, Python checks over the extracted ARK)

"parse" means the decoder described here consumes the record exactly up to its 0xADDEADDE end marker.

| class (rev) | records parsed / total |
|---|---|
| PropAnim (11) | 3432 / 3432 |
| P9SongPref (20) | 45 / 45 |
| PostProc (30) | 318 / 318 |
| CamShot (42) | 19 / 19 |
| BandCamShot (27) | 6227 / 6227 |
| Mesh (36) | 11955 / 11955 |
| Tex (10) | 5886 / 5886 |
| Mat (55) | 7780 / 7780 |
| Light (13) | 1017 / 1017 |
| Environ (9) | 945 / 945 |
| Group (14) | 5984 / 5984 |
| Trans (9) | 9483 / 9483 |
| Spotlight (32) | 137 / 137 |
| CharClipSamples (15, contains CharClip 12) | 3318 / 3318 |
| CharLipSync (0) | 185 / 185 |
| CharBone (8) | 421 / 421 |
| CharHair (11) | 108 / 108 |
| WorldCrowd (10) | 71 / 71 |
| P9WaypointConfiguration (11) | 22 / 22 |
| ObjectDir (22) | 262 / 262 |
| RndDir (10) | 622 / 622 |
| PanelDir (7) | 203 / 203 |
| WorldDir (18) | 77 / 77 |
| WorldInstance (1) | 398 / 398 |
| Character (15) | 403 / 403 |
| P9Character (8) | 12 / 12 |
| CharClipSet (24) | 354 / 354 |
| CharBoneDir (3) | 6 / 6 |
| whole-file structure (milo containers) | 1185 / 1185 |

The dir-class rows count both a file's own directory record and every entry record of that class
(proxies / inline copies), which use the same layout (exceptions noted per class).

Not decoded (present in venues; skip them or keep gd08 behaviour): LightPreset 14 (only the two Sullivan
`.pst` presets exist), ParticleSys 37, EventTrigger 12 (gd08's rev 12 reader already applies), MatAnim 7,
TransAnim 7, CubeTex 2, Flare 5, MoggClip 1, CharInterest 6, CharEyes 17, CharLookAt 5, CharIKHand 10,
CharDriver 7 (unchanged from gd08), CharServoBone 1, CharCollide 5, P9CrowdAudio 5, P9TransDraw 1,
Cam 12 (unchanged), SpotlightDrawer, Synth*.

---------------------------------------------------------------------------------------------------

## 1. Container rule you must get right first: inline sub-directories

gd09's ObjectDir rev 22 already reads inline sub-directories for a file's own record. On the venue,
character and song files the same thing happens **inside entry records** too, and the gd08/gd09 loader
must handle both:

* An inline directory is stored *inside* the record that owns it, before that record's end marker.
  Layout of such a record: owning record's leading fields -> nested directory header (version 25,
  class, name, string counts, entry list) -> the nested directory's own record -> MARKER -> each nested
  entry record followed by a MARKER -> the owning record's remaining fields -> the owning MARKER.
* This happens for the dir's own record (the `inline_subdirs` names) **and** for entries whose class is a
  directory (WorldInstance, Character, P9Character, RndDir, CharClipSet ...).
* Skipping must be non-greedy: from the current position, look for the next inline header before the
  next end marker; if one is there, skip that whole nested directory (recursively) and look again.
  A greedy "find marker" scan desynchronises on cavern/shea/dreamscape files (14 files failed before the
  fix; 0 after).
* **WorldInstance rev 1** has one extra byte (see 4.1): after the inline-subdir list, `u8 flag`;
  0 means the shared file's persistent objects follow as an inline directory (class "WorldInstance",
  name "<x>.inst", entries Tex/Mat/Mesh/Group/CubeTex), 1 means none follows. Own WorldInstance files
  (world/shared/...) always have 1 [C: 398/398].

---------------------------------------------------------------------------------------------------

## 2. How a song picks and loads its venue

### 2.1 The files

| role | file |
|---|---|
| world root | `world/world.milo` (WorldDir 18). Sub-directories: `shared/camera.milo`, `shared/director.milo`, `../char/crowd/anim/shared_clips.milo`. Holds `world.outfit` (OutfitLoader type `world`) and a P9CrowdAudio. |
| director | `world/shared/director.milo`: RndDir with one **P9Director** and 12 inline `venue_lyricNN` RndDirs (lyric text styles). |
| camera / post | `world/shared/camera.milo`: one Cam, 254 PostProc (`*.pp`) objects, one CharInterest. All `postproc` keys and `cam_postproc` values name PostProcs here. |
| band | `world/shared/chars.milo`: P9Characters `george`, `john`, `paul`, `ringo` (proxies to `char/<m>/<m>.milo`), amp RndDirs `george_amp`, `john_amp`, `paul_amp`, `mixer` (each with an OutfitLoader), male/female extras loaders, a P9TransDraw, `mic_<m>.trans`. |
| song | `songs/<song>/gen/<song>.milo` (ObjectDir 22, type `song`; sub-dirs `../../world/shared/camera.milo`, `../../world/shared/director.milo`; inline ObjectDirs george/john/paul/ringo each holding `<m>.lipsync`; plus P9SongPref, `song.anim`, `lyric_config.anim`). |
| historical venues | `world/<v>/<v>.milo` for v in cavern, sullivan, shea, budokan, rooftop (WorldDir 18; each has an inline `<v>_lighting.milo` RndDir; rooftop also `rooftop_bank.milo`). Shea also has `cop.milo`, rooftop `street_geom.milo` (loaded as their sub-files). |
| dreamscape root | `world/dreamscape/greenscreendir/greenscreendir.milo` (loaded first for every dreamscape song). |
| minivenues | `world/dreamscape/<m>/<m>.milo`: abbeyroad01 (+ variants abbeyroad01default, -field, -ocean, -helter, -hillside, -ussr, -within, -wallfade, -end, each a WorldDir whose only sub-dir is `../abbeyroad01/abbeyroad01.milo`), field, goodmorning, hillside, ocean, pepperland, performancespace01-04, 02rev, 06, submarine, walrus, weeps. |
| scenes | `world/dreamscape/greenscreen/scene/<s>.milo` (38 files: birds, fireworks02, kaleido01, vines01 ...). Each is a WorldDir with sub-dir `../greenscreen.milo`; `world/dreamscape/greenscreen/greenscreen.milo` has the shots and the greenscreen_char dir. |
| blank | `world/blank/blank.milo` (sub-dir `../shared/chars.milo`); with venue "blank" no shot is ever picked. |

`songs.dta` venue per song: dreamscape 21, cavern 4, sullivan 4, shea 5, budokan 5, rooftop 6.

### 2.2 Load order [C]

1. Gameplay loads `world/world.milo`. Its OutfitLoader `world` has categories `songs`, `lyric_font`,
   `venue0..venue3`, `scene0..scene7` (outfitloader.dta). Its script `create_path` returns:
   `songs` -> `song_mgr song_file_path <song> ".milo"`; `lyric_font` -> `world/lyric_font/<font>.milo`;
   everything else -> `P9Director venue_path <category>` (2.3). Every `on_outfit_loaded` is forwarded to
   the P9Director (`$p9director on_outfit_loaded $cat $dir`).
2. The `songs` category loads the song milo. On its `on_outfit_loaded` the director:
   1. finds `P9SongPref`, `song.anim` (required) and `lyric_config.anim` (optional) in it;
   2. calls the script handler `pick_venue` on itself (returns `meta_performer get_venue` when set,
      else the song pref's `venue`) and stores the result as the current venue symbol;
   3. clears the venue queue and the scene queue;
   4. unless venue is `none`: loads `world/shared/chars.milo` into the world (as a sub-dir), finds
      `world.wind` and remembers it;
   5. **historical venue** (venue is not `dreamscape`): pushes the venue name onto the venue queue, and
      takes the outfit symbol from the script method `venue_outfit` (world_objects.dta:
      budokan -> budokan01/budokan02, cavern -> cavern/cavern02, rooftop, shea, sullivan);
      **dreamscape**: pushes `greenscreendir` onto the venue queue, then, unless a forced minivenue /
      scene is set (debug), pushes every name of P9SongPref `minivenues` onto the venue queue and every
      name of `scenes` onto the scene queue;
   6. gets the era from script `venue_era` (budokan/cavern/shea/sullivan = early, else dream);
   7. per member (george john paul ringo) that exists in chars.milo, unless venue is `blank`: sets the
      P9Character's outfit / era / tempo / song / venue fields and its instruments (script
      `WORLD_SET_OUTFITS`: per configuration, `kP9Sitar` -> sitar; keyboard configurations -> piano:
      greenscreen -> piano_organ, dreamscape -> piano_steinwaygrand, else piano_voxcontinental; ringo's
      drums from `venue_drums` -> `drum_<venue>`), the `"%s_amp"` amp outfit loaders (category `amps`,
      value from P9SongPref `<m>_amp`), the `mixer` loader (P9SongPref `mixer`), and the extras loaders
      (`male_extras`/`female_extras`, category `venues`; base clips `male_base`/`female_base`);
   8. starts loading `venue0..venue3` for up to 4 queued venues and `scene0..scene7` for up to 8
      queued scenes.
3. Each `venueN` / `sceneN` category asks `venue_path`, which pops the next name from its queue (2.3).
4. On `on_outfit_loaded` for a category starting with `v`: the dir goes into the director's venue list;
   if its name is `greenscreendir`, its first sub-object is remembered as the greenscreen backdrop.
   Other categories (scenes) go into the scene list. Then the director re-evaluates the current venue.
5. Historical venue: the first (only) venue dir becomes current immediately (2.4). Dreamscape: the
   current dir is chosen by `scenetrigger` keys in `song.anim` (3.6); P9SongPref `scene_groups` and
   script `find_first_abbeyroad` give the start (the first abbeyroad minivenue in the list).

### 2.3 `venue_path` [C]

* Category name starts with `v`: if the venue queue is not empty, take its front name `n`;
  path = `../world/dreamscape/<n>/<n>.milo` when the song is a dreamscape song, else
  `../world/<n>/<n>.milo`.
* Otherwise (scenes): if the scene queue is not empty, front name `s`; path =
  `../world/dreamscape/greenscreen/scene/<s>.milo`.
* Empty queue: the symbol `none` (the loader treats "none" as nothing to load).

(Paths are relative to the world dir, i.e. resolve to `world/...` in the ARK.)

### 2.4 Making a venue dir current [C]

When the director switches to a venue/minivenue/scene dir `D` (skip if `D` is already current):
1. find `P9WaypointConfiguration` in `D` and remember it (5.2); mark shot-dirty, configuration-dirty and
   outfit-dirty;
2. for each member: give the P9Character the environment `<member>.env` found in `D` (every venue,
   minivenue and scene has george.env/john.env/paul.env/ringo.env); place the character with the
   waypoint configuration for the current configuration (5.2); in dreamscape also tell the character
   whether `D`'s name contains `abbeyroad` (studio look vs dream look);
3. hand `Wind.wind` from `D` to the world wind if present;
4. stop the previous start trigger; if `D`'s type is `venue`, take its `custom_start_trigger` property,
   else the EventTrigger `ns_start.trig` in `D`; trigger it;
5. the camera manager now draws shots from `D` (3.4).

What is drawn: the current venue WorldDir (with its inline lighting dir and WorldInstances) plus the
characters dir. In dreamscape the greenscreendir backdrop plus the current scene or minivenue.

### 2.5 Record layouts for the directory classes

**ObjectDir 22** (gd09 already reads this for ui; confirm these details) [C: 262/262]:
`u32 22, u32 hdrRev, str hdrType, u32 nViewports, nViewports x (4 Vec3), u32 curViewport, u8,
str proxyFile, list subdirs, u8, list inlineSubdirs, [inline dirs, see section 1], [WorldInstance only:
u8 flag + optional inline dir], str, str, u8 hasProps, [DataArray], [str note if hdrRev > 0]`.
Inline directories are only present for names whose header actually follows (check for the version-25
header at the position; entry copies of a dir often list names without bodies).

**RndDir 10**: `u32 10, ObjectDir, Anim(u32 4, f32 frameEnd, u32 rate), Draw(u32 3, u8 showing, Vec3
center, f32 radius, f32 order), Trans(u32 9, Xfm local, Xfm world, u32 constraint, str target,
u8 preserveScale, str parent), str environ, str testEvent` [C: 622/622].

**PanelDir 7**: `u32 7, RndDir, [own record only: str cam], u8 canEndWorld, list, list, u8`
(unchanged from gd08's rev 7) [C: 203/203].

**WorldDir 18** (gd08 reads 17): the rev-18 fields come **first**, before PanelDir:
`u32 18, u32 (0 everywhere), f32 (1.0 everywhere; blur_grow), str hud (e.g. ../../test/hud/hudpre_4p_wide.milo),
PanelDir 7, [own record:] Xfm camXfm, list hideOverrides, u32 n + n x (str, str) bitmapOverrides,
u32 n + n x (str, str) matOverrides, u32 n + n x (str, str) presetOverrides, list (camshot list;
e.g. abbeyroad01wallfade: pk_far04.shot ...), list ps3PerPixelHides, list, str` [C: 77/77].
Note: in gd08's rev 17 the pairs/lists came after the PanelDir too; the difference is the 4 leading
fields and the ordering mat/preset/bitmap above (bitmap first, then mat, then preset).

**WorldInstance 1**: `u32 1, str sharedFile (e.g. ../shared/amps/ac_100_bass.milo; empty in the shared
file's own record), RndDir 10 (with the extra u8 flag described in section 1)` [C: 398/398].
Resolve by loading the shared file, then applying the inline persistent objects over it.

---------------------------------------------------------------------------------------------------

## 3. The song milo, `song.anim` and the P9Director

### 3.1 P9SongPref rev 20 [C: 45/45]

`u32 20, Hdr, str venue, list minivenues, list scenes, u32 n + n x (str name, list scenetriggers)
scene_groups, str dreamscape_outfit, str studio_outfit, list george_instrument, list john_instrument,
list paul_instrument, list ringo_instrument, str tempo, str song_clips, str dreamscape_font,
str george_amp, str john_amp, str paul_amp, str mixer, u32 dreamscape_camera, str lyric_part`.
`song_clips` names the per-song mocap package (`none` for 9 songs; 4.4).
`dreamscape_camera` is a shot-filter bit mask (3.4).

### 3.2 P9Director rev 5 [C: 1/1]

`u32 5, Hdr, Hdr (the record repeats the header), Draw 3, str venue` (73 bytes; venue `none`).
The object is a drawable that owns all direction state; everything else below is behaviour.

### 3.3 `song.anim` PropAnim 11 and its timing [C]

PropAnim 11 layout (gd09 already has rb_prop_anim rev 11; confirm): `u32 11, Hdr, Anim, u32 nKeysets`,
each keyset `u32 type, u32 type (repeated), str target, property path (u8 0 = none, or u8 1 + u16
count + u16 line + u16 unused + nodes: u32 nodeType + str for symbol-like nodes, u32 otherwise),
u32 interpolation, str interpHandler, u32 exception, u32 nKeys, keys`. Key payloads by type:
0 float (f32), 1 colour (4 f32), 2 object (str dir, str name), 3 bool (u8), 4 quaternion (4 f32),
5 Vec3, 6 symbol (str); each followed by `f32 frame`.
Interpolation: 0 step, 1 linear, 2 spline, 3 slerp, 4 hermite [I]. Exception: 0 none, 5 "handle
interp" (call the named handler on the target), 6 "macro" (symbol keys are macro names whose integer
value is used) [I from data; 5 and 6 are the only ones in song.anim].

**Clock:** every director update sets the anim's frame to `max(1e-6, songSeconds * 30)` (the record's
rate field says 1 but is ignored for this anim). Verified: hellogoodbye keys fall on MIDI EVENTS
note-26 times (frame 132.6 = 4.42 s); the last keys sit at ~6307 against a song end of 6312 frames.
Skip the update when the director's "disable" flag is set (debug only).

All song.anim keysets target `P9Director`. Signatures found over all 44 songs (count of keysets):

| property | key type | interp | handler / exception | meaning |
|---|---|---|---|---|
| `shot` (44) | symbol | step | - | shot category to cut to (R_NEAR, J_CLOSEUP_HEAD, GJPR_FAR, dc_crwd_cls_01 ...; 111 distinct) |
| `postproc` (44) | object | step | `postproc_interp`, 5 | PostProc from camera.milo (129 distinct: film_16mm.pp, bright.pp, video.pp ...) |
| `configuration` (44) | symbol | step | macro, 6 | band configuration (3.5) |
| `scenetrigger` (20) | symbol | step | - | dreamscape scene switch / trigger (3.6) |
| `dream_outfit` (9) | symbol | step | - | `hist` / `dream` (outfit set) |
| `lyric_transition` (4) | symbol | step | - | lyric animation in director.milo (skyline_blue.anim ...) |
| `hist_lightpreset` (4) | symbol | step | `hist_lightpreset_interp`, 5 | only value `BRIGHT`; **ignored** (setter is a no-op) |
| `body_<m>` (176) | symbol | step | - | body mode message (4.5) |
| `hist_clip_<m>` (85) | symbol | step | - | named clip group to play (4.5) |
| `face_clip_<m>` (125) | symbol | step | - | face clip; `ADD_` prefix additive, `BLEND_` prefix blended, prefix stripped |
| `attention_<m>` (90) | symbol | step | - | CharInterest to look at (`FOCUS_john_between_eyes.intr`, `FILTER_Crowd` ...) |
| `face_weight_<m>` (125) | float | linear or hermite | - | face clip weight |
| `lookat_<m>` (84) | float | linear/spline/hermite | - | look-at weight |
| `sing_<m>` (67) | float | linear/spline/hermite | - | singing weight (lipsync mix) |

Float keysets interpolate normally. Symbol keysets apply the value of the last key at or before the
current frame, once, when it changes.

### 3.4 Shots: categories, filters and the pick [C unless marked]

Shots are **BandCamShot** objects in the current venue/minivenue/scene dir (cavern 385, abbeyroad01
1116, greenscreen 379). The camera manager keeps, per category, an ordered list of shots.

Director update (each frame, after setting the anim frame):
1. if the scene-dirty flag is set, apply the pending scenetrigger (3.6);
2. if a forced shot is set, cut to it and clear it;
3. else if shot-dirty (set when the `shot` key changes, the configuration changes, or the current dir
   changes) and picking is not blocked (blocked while a shot is "locked" by script or during the
   game-over sequences): clear the flag, pick (below) and cut.

Pick:
* venue `blank` -> no shot.
* Build the filter (all filters are "any bit matches": `(shot.flags & value) != 0` [I]):
  1. the current configuration bits (3.5);
  2. facing: unless the category is "special", `~(currentShot.flags & 0xF000) & 0xF000`, i.e. any facing
     *other* than the current shot's (prevents same-side cuts). Special categories (any facing, mask
     0xF000): names starting `dc_`, and `WIN`, `LOSE`, `INTRO_VENUE`, `OUTRO_VENUE`, `OUTRO_MULTI`,
     `OUTRO_FINALE`;
  3. in dreamscape: P9SongPref `dreamscape_camera`.
* Walk the category's list in order; take the first shot that is enabled, passes all filters and whose
  script `shot_ok` handler does not return false (unhandled = ok).
* Rotate the list: the chosen shot and every shot skipped before it move to the end (round-robin).
* If nothing passes: fall back to walking all shots of the category, skipping the current one.

Shot flag bits (BandCamShot `flags`): configuration bits 0-10 (3.5), facing kP9CamLeft 4096,
kP9CamRight 8192, kP9CamCenter 16384, kP9CamBehind 32768, dream kP9DreamSlow 65536, kP9DreamFast
131072, kP9DreamPsych 262144 (example value 0x727FF = all configurations + left/right/center + slow/psych).

On cut (BandCamShot script, world_objects.dta): `start_shot` sets `cam_postproc` to the shot's
`postprocess` property (if any); `dc_lyrics*` categories start lyric display; WIN/INTRO/OUTRO categories
play smiles; `lighting_preset` property -> force preset; per-shot crowd settings (crowd_anim, density,
lod, face_camera); start/stop movie. On `shot_over`: LOSE/WIN/OUTRO_VENUE -> `game_outro`,
OUTRO_MULTI -> `pick_new_shot`. A shot also ends after its duration (sum of keyframe durations, clamped
by min_time/max_time) and then a new pick happens with the same category [I: the duration/next
handling is gd08's BandCamShot behaviour; the record fields are the same].

### 3.5 Configuration [C]

`configuration` keys are macro symbols; the integer is a single bit:
kP9JohnPaul 1, kP9Paul 2, kP9GeorgeJohnPaul 4, kP9George 8, kP9John 16, kP9Ringo 32,
kP9KeyboardJohn 64, kP9KeyboardPaul 128, kP9KeyboardGeorge 256, kP9Sitar 512, kP9RingoSolo 1024.
The bit *index* (0..10) selects the slot in P9WaypointConfiguration (5.2) and the instrument set
(2.2 step 7). Setting it marks shot-dirty and repositions the band.

### 3.6 Scenetrigger (dreamscape only) [C]

The setter ignores the key unless the song is a dreamscape song. Applying `name`:
1. split at the **first** `_`: `dir = name[:i]`, `trig = name[i+1:]` (no `_`: whole name is the dir);
2. find `dir` among the loaded venue slots (venue0..3) by name: make it current (2.4). Else among the
   scene slots (scene0..7): activate it as the scene shown on the greenscreen, current dir name
   becomes `greenscreen`;
3. if `trig` is not empty: stop the previously fired scene trigger, find the EventTrigger
   `<trig>.trig` in the current dir and trigger it.
Examples: `abbeyroad01default` (switch), `abbeyroad01default_film_grain_on`
(switch + `film_grain_on.trig`), `fireworks02_fireworks_FIRE` (scene fireworks02 + `fireworks_FIRE.trig`).
The editor's trigger list per dir is `[dir]` plus `<dir>_<trigger without extension>` for every
EventTrigger whose name does not start with `ns_`.

`dream_outfit` (`hist`/`dream`) also acts only in dreamscape: it switches each P9Character between its
historical outfit set and its dreamscape outfit set (OutfitLoader categories `historical` /
`dreamscape`, set names `hist` / `dream`).

### 3.7 Post-processing over time [C]

Draw-time selection, in priority order:
1. `force_postproc` set (script `set_force_postproc pp rate` from worldbase.dta game won/lost):
   if `force_postproc_blend >= 1` use it alone; otherwise blend from the current choice towards it by
   `force_postproc_blend`, and each frame `force_postproc_blend += dt * force_postproc_blend_rate`;
2. else `cam_postproc` set (from the current shot's `postprocess` property): use it;
3. else the song.anim `postproc` keyset: its handler `postproc_interp(from, to, t)` stores the PostProc
   of the previous key, the next key and `t`; draw `lerp(from, to, t)` field by field (colours, floats;
   strings/maps from `to` when t >= 0.5 [I]). `t` is the linear fraction between the two keys' frames
   [I: the handler receives it; with all keys step-interpolated this gives timed cross-fades such as
   x.pp -> transition_black.pp -> y.pp].

Dreamscape win: `scenetrigger find_first_abbeyroad` and force `film_16mm.pp`. Finale: `film_rooftop.pp`,
then `transition_white.pp`, then `transition_black.pp`.

### 3.8 Lights

There is no light-preset sequencing in Beatles gameplay: `hist_lightpreset` is ignored and only two
LightPresets exist (Sullivan lights on/off). Venue lighting is static Environ + Light objects (4.7) plus
EventTriggers (`lights.trig`, `ns_kP9JohnPaul_lights.trig` per configuration, `char_envs_blue.trig` ...)
fired by scenetriggers, waypoint configurations and BandCamShot triggers, and PropAnims inside the venue
(`light_flicker.anim`, `Char_colors.anim` ...) started by those triggers. Characters are lit by
`<member>.env`, or by a BandCamShot target's `env_override` for that shot.

---------------------------------------------------------------------------------------------------

## 4. Record layouts that differ from gd08

### 4.1 CamShot 42 [C: 19/19 standalone, 6227/6227 inside BandCamShot]

**The gd09 engine's current `readCamShot42` was fitted to data shape; replace it with this order.**
`u32 42, Hdr, Anim, u32 nKeys, keys, u8 looping, u32 loop_keyframe, f32 near, f32 far, u8 use_dof,
f32 filter, f32 clamp_height, str path, f32 fade_time, str category, u32 platform_only, list hide_list,
list show_list, str glow_spot, list draw_overrides, list postproc_overrides, u8 ps3_per_pixel,
u32 flags, str sync_anim, u32 nCrowds, nCrowds x (str crowd, u32, u32 n + n x (u32, u32), u32)`.
Key: `f32 duration, f32 blend, f32 blend_ease, f32 fov, Xfm, f32 screen_offset[2], f32 blur_depth,
f32 max_blur, f32 min_blur, f32 focus_blur_mult, u32 nTargets + nTargets x Target, Target focal,
Target parent, u8 use_parent_rot, f32 shake[2], f32 shake_max_angle[2], f32 zoom_fov, u8`.
Target: `u32 42, str object, str anim`.
Data notes: nKeys mostly 1-3, use_dof mostly 1, about 12% of shots have crowds, `.tnm` paths are rare.

### 4.2 BandCamShot 27 [C: 6227/6227]

`u32 27, CamShot 42 (as above), u32 nTargets, nTargets x BandTarget, f32 zero_time (always 0),
u32 n + n x (f32 frame, str triggerName) triggers, str event_at_start, str event_at_end,
u32 min_time, u32 max_time, list next_shots, f32 crowd_audio_volume, u8 reset_event_at_start`.
BandTarget, in order: `str target, u8 teleport, Xfm to, str anim, u8 return, u8, f32 freeze_delay,
f32 (50/120/...), str forward_event, u8 self_shadow, u8 spot_cutout, u8, str target_ik, str world_ik,
str, str, str env_override, u8 teleport_hold, u32 force_lod, str focus_interest, str focus_dir,
f32 focus_start, f32 focus_duration, f32 focus_headweight, f32 focus_headblend_in,
f32 focus_headblend_out`. Triggers fire EventTriggers (e.g. `char_lights_normal.trig`) at the frame,
mostly 0.0 (cut time), also -25, 80, 217.

### 4.3 PostProc 30 [C: 318/318]

**The gd09 engine's `readPostProc30` is wrong after the noise block** (it calls a field "mirror", has five
unknown floats where motion blur is, and leaves 56 bytes unnamed). C1's undecodable record is one of the
five `invert_*.pp` objects whose header carries properties (`hasProps = 1`, a DataArray of `shows` /
`anims`); read the header properties and they parse.

`u32 30, Hdr,
Color bloom_color, f32 bloom_intensity, f32 bloom_threshold, str luminance_map,
ColorXfm: u32 0, 12 f32 matrix (3 Vec3 rows + offset Vec3), f32 hue, f32 saturation, f32 lightness,
  f32 contrast, f32 brightness, Color in_lo, Color in_hi, Color out_lo, Color out_hi,
f32 flicker_intensity[2], f32 flicker_secs_range[2], f32 noise_base_scale[2], f32 noise_top_scale,
f32 noise_intensity, u8 noise_stationary, str noise_map,
f32 trail_threshold, f32 trail_duration, f32 emulate_fps, f32 num_levels (posterize), f32 min_intensity,
f32 kaleidoscope_complexity, f32 kaleidoscope_size, f32 kaleidoscope_angle, f32 kaleidoscope_radius,
u8 kaleidoscope_flipUVs, f32 distortion_scale,
f32 hall_of_time_rate, Color hall_of_time_color, f32 hall_of_time_mix, u8 hall_of_time_solid,
f32 motion_blur_blend, Color motion_blur_weight,
str gradient_map, f32 gradient_map_opacity, f32 gradient_map_index, f32 gradient_map_start,
  f32 gradient_map_end,
str refract_map, f32 refract_dist, f32 refract_scale[2], f32 refract_panning[2], f32 refract_angle,
  f32 refract_velocity[2], f32 chromatic_aberration_offset,
Color vignette_color, f32 vignette_intensity`.
Size check: 398 bytes with noise_map "noise_mono.tex", 384 with an empty one.
The engine's existing colour matrix convention (rev 20: stored per input channel) still applies.
Priority effects for the look: bloom, colour transform/levels, noise + noise_map (film grain), vignette,
trails/motion blur (video looks), posterize; kaleidoscope/refraction/hall-of-time/gradient map are used
by dreamscape looks.

### 4.4 Mat 55 [C: 7780/7780]

gd09's reader stops at the normal-detail map and skips 72 bytes. Full order:
`u32 55, Hdr, u32 blend, Color color (alpha in .a), u8 use_environ, u8 prelit, u32 z_mode,
u8 alpha_cut, u32 alpha_threshold, u8 alpha_write, u32 tex_gen, u32 tex_wrap, Xfm tex_xfm,
str diffuse_tex, str next_pass, u8 intensify, u8 cull, f32 emissive_multiplier,
Color specular_rgb (power in .a), str normal_map, str emissive_map, str specular_map,
str environ_map, u8 per_pixel_lit, u32 stencil_mode, str fur, f32 de_normal, f32 anisotropy,
f32 norm_detail_tiling, f32 norm_detail_strength, str norm_detail_map, u8 point_lights,
u8 proj_lights, u8 fog, u8 fade_out, u8 color_adjust, Color rim_rgb (power in .a), str rim_map,
u8 rim_always_show, u8, u32, Color specular2_rgb (power in .a), Color, u32, str alpha_mask,
u8 ps3_force_trilinear`.
(The engine's "four u32" after per_pixel_lit are `stencil_mode, fur, de_normal, anisotropy`; they line up
only because `fur` is usually empty.)

### 4.5 Mesh 36, Tex 10, Group 14, Trans 9, Light 13, Environ 9, Spotlight 32

* **Mesh 36**: the gd09 engine's reader is correct [C: 11955/11955] (packed 36-byte vertices; the u8
  `packed` is 0 on 203 meshes that keep RB2's 80-byte vertices; the trailing u8 is 1 on 28 of those).
* **Tex 10**: unchanged from gd08 (header, width, height, bpp, file, mip_map_k f32, type u32, u8
  use_ext_path, bitmap) [C: 5886/5886].
* **Group 14**: gd09's reader is correct (one u8 at the end) [C: 5984/5984].
* **Trans 9**: unchanged [C: 9483/9483].
* **Light 13**: gd09's reader is correct; the trailing Xfm is the light's texture transform
  [C: 1017/1017]. Field order: `Hdr, Trans, Color color, f32 range, u32 type, f32 falloff_start,
  u8 animate_color_from_preset, u8 animate_position_from_preset, f32 topradius, f32 botradius,
  f32 softness, f32 displacement, str texture, str color_owner, Xfm texture_xfm`.
* **Environ 9** [C: 945/945]: `u32 9, Hdr, list lights, Color ambient_color, f32 fog_start,
  f32 fog_end, Color fog_color, u8 fog_enable, u8 animate_from_preset, u8 fade_out, f32 fade_start,
  f32 fade_end, f32 fade_max, str fade_ref, f32 left_out, f32 left_opaque, f32 right_opaque,
  f32 right_out, str ambient_fog_owner, u8 use_color_adjust, ColorXfm (same block as PostProc)`.
  [names of the fog/fade fields I; order C]. Each venue has many Environs (cavern: Cavern_01.env ...
  stage.env, crowd.env, george.env ...); meshes/groups name theirs through RndDir `environ` /
  Group `environ`.
* **Spotlight 32** [C: 137/137]: `u32 32, Hdr, Draw, Trans, f32 spot_scale, f32 spot_height,
  display block (u8, u32 x 6 [floats], str, u32, u32 x 2, u32, str, u32, u32, list, u32, u32),
  str, str, str, f32 light_can_offset, u8 light_can_sort, Color color, f32 intensity, str color_owner,
  f32 damping_constant, str, str, u32 x 2 (flare offset pair), u32 x 2, u32, f32 flare_offset,
  u8 flare_enabled, u8 flare_visibility_test, f32 lens_size, f32, str, list additional_objects,
  list (light list), u8 target_shadow, u8, u8 animate_position_from_preset, str`
  (individual names of the display block are [Q]; the record parses). Rendering spot cones is optional
  for a first pass.

### 4.6 Character 15, P9Character 8, CharClipSet 24, CharBoneDir 3 [C]

* **Character 15** (gd08 reads 12): `u32 15, RndDir 10, then [own record only]: u32 n + n x (u32 [f32
  screen size], str group, str) lods, str shadow, u8, str driver (e.g. bone_pelvis.mesh), Vec3 + f32
  bounding sphere, u8 self_shadow, u32 force_lod (0xFFFFFFFF = auto), CharacterTesting block
  (u32 10, str driver, str clip1, str clip2, str teleport_to, list, str, u32, u8, u32, u8, u8, u8, str,
  u8, u8, u32, str, u32, str)` [403/403]. Entry copies (proxies in a venue / chars.milo) stop after
  the RndDir.
* **P9Character 8**: `u32 8, Character 15, u32, str tempo (slow/medium/fast), str era (early/dream),
  str song, str venue, u32, str waypoint (body.way), str mic_ik (mic.ikhead)` [12/12]. Proxies in
  chars.milo point at `char/<m>/<m>.milo` with sub-dirs `char/blinktrack.milo`,
  `char/<m>/<m>_skeleton.milo`, `char/shared/piano_bench.milo` (not ringo).
* **CharClipSet 24**: `u32 24, ObjectDir 22, [own record only:] str char_file_path, str preview_clip,
  u32 filter_flags, u32 (90), u8, str preview_walk` [354/354].
* **CharBoneDir 3**: `u32 3, ObjectDir 22, u32 move_context, list filter_bones, list filter_names, u8`.

### 4.7 CharBone 8, CharHair 11, CharLipSync 0 [C]

* **CharBone 8** (gd08 reads 5): `u32 8, Hdr, Trans, u32 position_context, u32 scale_context,
  u32 rotation, u32, str target, u32 n + n x (u32 context, f32 weight) weights` [421/421].
* **CharHair 11** (gd08 reads 9): `u32 11, Hdr, f32 stiffness, torsion, inertia, gravity, weight,
  friction, min_slack, max_slack, u32 nStrands, strands, u8 simulate, str wind (world.wind)`.
  Strand: `str root, f32 angle, u32 nPoints, points, 9 f32 matrix, 9 f32 matrix, u32 hookup`.
  Point: `Vec3 pos, str bone, f32 length, f32 radius, f32 outer_radius, f32 side_length,
  Vec3` (the trailing Vec3 is new) [108/108].
* **CharLipSync 0**: identical to RB2 (gd08's `RbLipSync::decode` reads it): `u32 0, Hdr, list visemes,
  u32 frames, u32 bytes, frames x (u8 n, n x (u8 viseme index, u8 weight))` with each frame updating
  only the listed visemes [185/185]. **30 frames per second** from song time 0 (hellogoodbye: 6238 /
  7071 frames = 208 / 236 s). The viseme names are the face clips of `char/<m>/viseme.milo` (also
  inside `<m>.milo`'s `viseme` CharClipSet): jaw_open, jaw_fwd, r_smile_closed, m_lips_close, tongue_roll,
  l_brow_up ... (18-52 per track; the set varies per song and member).

### 4.8 CharClipSamples 15 / CharClip 12 [C: 3318/3318]

`u32 15, CharClip, CharBonesSamples full, CharBonesSamples one, u32 n + n x (str bone, f32 weight)`.
The trailing list is non-empty only on relative (face) clips (456 records; e.g. `head_rot_neg_z` relative
to `Base`, 52 face bones).

CharClip 12: `u32 12, Hdr (type = clip set type, e.g. guitar_body_right, viseme), f32 start_beat,
f32 end_beat, f32 beats_per_sec, u32 flags, u32 play_flags, f32 blend_width, f32 range,
str relative, u32 (2, or 0xFFFFFFFF on viseme clips), u8 do_not_compress, u32,
u32 n + n x (str dest, u32 m + m x (f32, f32)) transitions, u32 n + n x (str script, f32 frame) events`.
(gd08's rev 9 reader matches up to `relative`; then one more u32 before do_not_compress.)

CharBonesSamples (rev 16 in every record): `u32 16, u32 nBones, nBones x (str name, f32 weight),
u32 offsets[7] (start index of pos, scale, quat, rotx, roty, rotz, total), u32 compression,
u32 nSamples, u32 nTimes, nTimes x f32 times, nSamples x sample`.
* Bone channel type from the name suffix: `.pos`, `.scale`, `.quat`, `.rotx`, `.roty`, `.rotz`; names
  sorted by type (as in gd08).
* compression is **2** in every record. Per-channel sizes: compression 0: pos/scale 16 (Vec3 + pad),
  quat 16 (4 f32), rot 4 (f32); compression 1: pos/scale 16, quat 8 (4 s16), rot 2 (s16);
  compression 2: **pos/scale 6 (3 s16)**, quat 8, rot 2; compression >= 3: quat 4 (4 s8).
  Each sample is padded to a multiple of 16 bytes.
* Decoding: pos/scale with compression >= 2: `s16 * 0.039674062` (= 1300/32767, game units);
  quat with compression 1-2: `s16 / 32767`; quat with compression >= 3: `s8 / 127`;
  single-axis rotation with compression > 0: `s16 * 0.0006103515625` radians.
  (gd08's bonesData assumes pos is always 16 bytes: wrong for compression 2.)
* `times`: empty on 1585 clips (uniform sampling, as gd08). When present (1733 clips) it is a
  monotonic table whose values run from 0 to nSamples-1 (e.g. 226 entries over 41 samples): entry i is
  the (fractional) sample position to use at uniform output frame i [I]. Treat clip length as nTimes
  frames and interpolate between the two samples around `times[i]`.
* The second set ("one") is the subset used for one-shot/additive evaluation as in gd08 (often 0-3
  bones, up to 38).

### 4.9 WorldCrowd 10 [C: 71/71]

`u32 10, Draw 3, str placement_mesh, u32 num, u32 nChars, nChars x (str character, f32 height,
f32 density, f32 radius, u8), str environ, str environ_3d, then per character: u32 n + n x (Xfm,
f32 x 4), u32 lod, u8 show_3d_only, Hdr` (the header comes last, as in gd08).
Difference from gd08 (rev 8): a u8 per character entry, a second environ name, and 4 f32 after each
placement transform (values in 0..1, e.g. 0.667 0.686 0.306 0.467: per-instance variation [Q]).

### 4.10 P9WaypointConfiguration 11 [C: 22/22]

`u32 11, Hdr, u32 configuration (default bit), u32 nConfigs (11), u32 nEntries,
nEntries x (str objectName, nConfigs x (Xfm, u8 enabled)), nConfigs x str trigger`.
Entries are the members (george, john, paul, ringo) and props (mics, e.g. `mic_sullivan`). Slot i
corresponds to configuration bit i (3.5): slot 0's trigger in abbeyroad01 is
`ns_kP9JohnPaul_lights.trig`, slot 5 `ns_kP9Ringo_lights.trig` ...; shea uses `ns_vox_hide.trig` for the
keyboard slots. On configuration change (or venue change): for each entry, place the named object at
the slot's Xfm (relative to the venue dir) and show/hide by the `enabled` byte; fire the slot's trigger
if not empty.

---------------------------------------------------------------------------------------------------

## 5. The band

### 5.1 Character files [C]

`char/<m>/<m>.milo` (P9Character own record, plus `body` and `viseme` CharClipSets, sit/stand groups,
CharLookAts, twists, an OutfitLoader of type `beatle`, a Waypoint, a CharDriver `main.drv`),
`char/<m>/gen/<m>_skeleton.milo` (Character with ~110 bone Trans and CharCollides),
`char/blinktrack.milo`, `char/<m>/viseme.milo`, outfits `char/<m>/outfit/<outfit>.milo` (Character with
meshes, a CharHair), bodies `char/<m>/body/<instrument>_<era>_<tempo>.milo`, venue clips
`char/<m>/venue/<venue>.milo`, song clips `char/<m>/song/<song_clips>.milo`, drum rigging
`char/rigging/drum/stick_<side>_<tempo>.milo`, `char/rigging/<guitar_lh|guitar_rh|drum>.milo`.

### 5.2 The `beatle` OutfitLoader [C: outfitloader.dta]

Categories: `historical`, `dreamscape` (outfit sets, path `../outfit/<outfit>.milo`), `rigging`
(path `char/rigging`; george/john guitar_rh, paul guitar_lh, ringo drum), `instrument0..3`, `body_drum`,
`body_guitar`, `body_keys`, `body_sitar` (path `../body/<x>.milo`), `body_add` (ringo:
`drum_add_<era>_<tempo>`), `stick_left`/`stick_right` (`../../rigging/drum/<x>.milo`), `song`
(default path: `../song/<song_clips>.milo`), `venue` (default path: `../venue/<venue>.milo`).
On `change_outfit` (when not loading):
* ringo: body_drum = `drum_<era>_<tempo>`, body_add = `drum_add_<era>_<tempo>`,
  sticks `stick_left_<tempo>` / `stick_right_<tempo>`, the other bodies none;
* others: body_guitar = `guitar_<era>_<tempo>` if an instrument slot holds a `guitar_`/`bass_` outfit,
  body_keys = `keys_<tempo>` if a keyboard, body_sitar = `sitar_<tempo>` if a sitar;
* song = P9Character `song`, venue = P9Character `venue`.
On load: historical -> set name `hist`, dreamscape -> `dream`; body_*, song and venue dirs are all
renamed `body` (their CharClipSets merge into one `body` clip namespace); body_add/sticks keep their
category name; instruments are renamed `instrumentN` and announced with `loaded_instrument`; then
`bone_pelvis.mesh` is re-parented to the loader.

### 5.3 Clip selection over time [C for routing, I for blending]

* `body_<m>` symbol -> sent to the character as a script message: play, play_mellow, play_energetic,
  idle, idle_mellow, idle_realtime, hold, lean_in, lean_out, step_in, step_out, inst0/inst1/inst2.
  The character's script maps play/idle/hold to `set_play kP9Play*` (kP9PlayIdleRealtime 4096,
  Idle 8192, IdleMellow 16384, Mellow 32768, Normal 65536, Energetic 131072, Hold 262144),
  lean_* to `set_leanin`, inst* to the instrument slot. These play modes select among the clip groups
  of the merged `body` clip set by their flags (e.g. guitar_early_fast has groups song_dlc_play_norm_01,
  song_dlc_play_mel_01, song_dlc_play_int_01, singplay variants, stand, step_in2, step_out2), the same
  CharClipGroup flag matching gd08 uses for its band.
* `hist_clip_<m>` symbol -> play that clip group by name from the merged `body` set (song groups such as
  `song_intro`, `song_solo`, `song_play_nearend` from `char/<m>/song/<song_clips>.milo`, venue groups
  `ending_bow`, `tap_foot` from `char/<m>/venue/<venue>.milo`); empty string returns to the play mode.
  Song clips are beat-synchronised: their CharClip start/end beats and beats_per_sec map onto the song's
  tempo map (gd08's beat-clip playback).
* `face_clip_<m>` -> face clip (`smile_01`, `smile_02`), additive (`ADD_`) or blended (`BLEND_`), weight
  from `face_weight_<m>`.
* `sing_<m>` -> lipsync weight; `lookat_<m>` -> look-at weight; `attention_<m>` -> CharInterest target
  (`FOCUS_*.intr` objects in the venue / band, `FILTER_Camera` / `FILTER_Crowd` filters).
* Lipsync: play `songs/<song>/<song>.milo`'s `<m>/<m>.lipsync` (4.7) at 30 fps against the viseme clips.

### 5.4 Instrument props

Instruments are outfits loaded in the `instrument0..3` categories from the configuration's instrument
list (P9SongPref `<m>_instrument`), selected per configuration (2.2 step 7; slot = `inst0/1/2` body
messages). Piano/organ/sitar props come from `world/shared/props/instruments/...` WorldInstances placed
by the waypoint configuration; amps and mixer come from the `<m>_amp`/`mixer` loaders in chars.milo
(`world/shared/amps/<x>.milo`, WorldInstance files).

---------------------------------------------------------------------------------------------------

## 6. Crowd [C for files, I for behaviour]

Historical venues have crowds; dreamscapes do not. Cavern: 9 WorldCrowd objects (`back_main.crd` ...)
and 8 crowd Characters (`crowd_female04` ... `crowd_male07`) in the venue's char dir; Shea has tiered
crowds and `cop.milo`. Crowd animation: `char/crowd/anim/shared_clips.milo` (world sub-dir) and the
`crowd_anim` OutfitLoader (`char/crowd/anim/<female|male>/tempo/<slow|medium|fast>.milo`, clips like
`c_clap_164_01`), tempo from P9SongPref `tempo`. Extras: `male_extras` / `female_extras` loaders in
chars.milo with category `venues` and base clips `male_base` / `female_base`.
Drawing: as gd08 (instanced crowd characters at the WorldCrowd placements, `num` = count, environ for
lighting), with the 4.9 layout. Per-shot changes come from the CamShot `crowds` list and the
BandCamShot script (crowd_anim, density, lod, face_camera). `hi_res_crowd_switch_on/off.trig` and
`crowd_env_switch.anim` switch close-up crowds. P9CrowdAudio (world.milo) drives crowd sound
(out of scope here).

---------------------------------------------------------------------------------------------------

## 7. Build order suggestion

1. Container: inline dirs inside entry records + WorldInstance flag (section 1, 2.5). Check: every
   world/char/songs milo loads without "trailing bytes".
2. Readers: WorldDir 18, Character 15, P9Character 8, CharClipSet 24, CharBone 8, CharHair 11,
   CharClipSamples 15 with compression 2, WorldCrowd 10, P9WaypointConfiguration 11, Environ 9,
   Spotlight 32 (parse/skip), Mat 55 full, CamShot 42 / BandCamShot 27, PostProc 30.
3. Director: song load -> venue queue -> venue_path -> current dir (2.2-2.4); song.anim clock (3.3);
   shot pick and cut (3.4); post-proc selection (3.7).
4. Band: chars.milo, beatle OutfitLoader paths, waypoint placement per configuration, body modes,
   hist clips, lipsync.
5. Dreamscape: greenscreendir + minivenues + scenes, scenetrigger (3.6), dream_outfit.
6. Crowd.

## 8. Open questions

* Exact blending rules inside `postproc_interp` for strings/maps, and whether `t` is clamped/eased.
* Meaning of the CharBonesSamples `times` table (inferred as a resampling map), the WorldCrowd
  per-placement 4 floats, the unnamed BandTarget fields, the WorldDir trailing list/string, and the
  Spotlight display-block names.
* Shot duration / next-shot rules are assumed unchanged from gd08.
* Clip-group flag matching for the kP9Play* modes was not traced in the executable; assume gd08's
  CharClipGroup flag behaviour.
