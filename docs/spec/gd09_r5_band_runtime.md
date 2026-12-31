# gd09 r5 build spec: characters at run time, Char* records, scenes, crowd, win/lose

Clean-room spec for The Beatles: Rock Band (gd09), written as differences from the current gd09 engine
(branch feature/wave15-insects, build/devv/gd09). Sources: the executable's exported decompilation, the
game's scripts (r1 dta dump), and the shipped milos. Addresses are kept in notes.md, not here.

Marks: [C] confirmed on data or code; [I] inferred (behaviour likely, details unchecked); [Q] open.
"Hdr" is the object header (u32 rev, str type, u8 has_props [+DataArray], str note when rev > 0).
"W" is CharWeightable: `u32 2, f32 weight, str weight_owner` (the second field is an f32: 1.0 on disc
is 0x3f800000, so the engine must not read it as flags) [C].
"Body" is the CharDriver body: `u32 7, Hdr, W, str bones, str clips, (clips empty: str clips_object),
u8 realign, u32 apply, str starved_clip` (the engine's readCharDriverBody, unchanged) [C].

## 0. Coverage

Engine scene test (`--scenetest`, 1185 milos, 686 inline subdirs): 1060 typed objects fail. The Char*
part is five classes, all version gates; no byte layout in the engine is wrong for them except the new
trailing fields listed below.

| class | rev | records | engine reads | r5 decoder: parsed to end marker |
|---|---|---|---|---|
| CharHair | 11 | 108 | 9 | 108/108 [C] |
| CharEyes | 17 | 42 | 7/8 | 42/42 [C] |
| CharLookAt | 5 | 90 | 3 | 90/90 [C] |
| CharIKHand | 10 | 11 | 6/8 | 11/11 [C] |
| CharDriverMidi | 6 | 21 | 3/4 | 21/21 [C] |
| CharInterest | 6 | 100 | untyped | 100/100 [C] |
| CharFaceServo | 3 | 4 | untyped | 4/4 [C] |
| CharLipSyncDriver | 6 | 4 | untyped | 4/4 [C] |
| CharEyeDartRuleset | 1 | 1 | untyped | 1/1 [C] |
| CharIKHead | 3 | 4 | untyped | 4/4 [C] |
| CharIKFoot | 5 | 2 | untyped | 2/2 [C] |
| CharSleeve | 0 | 10 | untyped | 10/10 [C] |
| Wind | 1 | 8 | untyped | 8/8 [C] |
| ColorPalette | 1 | 76 | (crowd palettes) | 76/76 [C] |
| WorldCrowd | 10 | 71 | yes (r4 4.9) | 71/71 (r4) [C] |

CharLipSync rev 0 (185 records) is untyped in the scene test; its layout is gd08's and the engine's
lipsync reader (rb_band) already reads it [C: john.lipsync in songs/hellogoodbye, 47 visemes, 7071
frames]. Non-Char failures seen in the same run and left out of this spec: Mat 22 (fur outfit mats),
CubeTex 77, Flare 114, LightPreset 2, BandList 46, BandLabel 19, RandomGroupSeq 62, SerialGroupSeq 1.

Decoders: r5/py/chardec.py (run it: prints the table above, saved to r5/coverage.txt).

---------------------------------------------------------------------------------------------------

## 1. Record layouts

### 1.1 CharHair 11 [C 108/108]

```
u32 11, Hdr,
f32 stiffness, f32 torsion, f32 inertia, f32 gravity, f32 weight, f32 friction,
f32 min_slack, f32 max_slack,                       (rev >= 8)
u32 nStrands, nStrands x Strand,
u8 simulate,
str wind                                            (rev >= 11: a Wind object, usually world.wind)
Strand: str root, f32 angle, u32 nPoints, nPoints x Point,
        Mat3 base_mat (3 Vec3), Mat3 base_mat2 (3 Vec3), u32 hookup_flags
Point:  Vec3 pos, str bone, f32 length, f32 radius, f32 outer_radius, f32 side_length,
        Vec3 rest_pos                               (rev >= 10)
```
Difference from the engine: accept 10 and 11; read `rest_pos` per point (rev >= 10) and the trailing
`wind` name (rev 11). Everything else is the engine's rev 9 reader.

### 1.2 CharEyes 17 [C 42/42]

```
u32 17, Hdr, W,
u32 nEyes, nEyes x (str eye_lookat, str upper_lid, str lower_lid),
u32 nInterests, nInterests x str interest,
str face_servo,
str camera_weight,                 (rev > 7)
u32 default_interest_categories,   (rev > 9)
str view_direction,                (rev > 10)
str head_lookat,                   (rev > 11)
f32 max_extrapolation,             (rev > 12)
f32 max_look_angle_deg,            (rev > 13)   35 on disc; clamps the projected look point [I name]
f32 upper_lid_up, f32 upper_lid_down, f32 lower_lid_up_a, f32 lower_lid_up_b,
f32 lower_lid_down_a, f32 lower_lid_down_b,      (rev > 14)  lid tracking factors [I names]
f32 p9_a, f32 p9_b,                (rev > 15)   [Q]
u8  p9_flag                        (rev > 16)   [Q]
```
Older gates the loader still has (not on disc): rev < 5 old eye list; rev 3-4 an extra field; rev 4-8
old interest list of (str, u32); weightable only when rev > 5.
Disc values (john.milo): eyes = (l_eye.lookat, upLid_L, loLid_L), (r_eye.lookat, ...); interests
`john_fret_hand.intr`; face_servo `face.faceservo`; categories 549; view_direction `spot_look.mesh`;
head_lookat `head.lookat`; weight owner `animate_eyes.weight`; floats
`10, 35, 1, 1, 0.75, 0, 0.75, 0, 0, 0`, flag 0.
The last two floats and the u8 match the editor's script fields `p9hack_camera_zoffset`,
`p9hack_camera_hweight`, `p9hack_scale_zoffset_with_dist` (char_objects.dta) [I]; all zero on disc, so
they may be ignored.

### 1.3 CharLookAt 5 [C 90/90]

```
u32 5, Hdr, W,
str source, str pivot, str target,
f32 half_time, f32 min_yaw, f32 max_yaw, f32 min_pitch, f32 max_pitch,
f32 min_weight_yaw, f32 max_weight_yaw, f32 weight_yaw_speed,   (rev >= 2)
u8 allow_roll,                                                    (rev >= 3)
u8 flag4, f32 value4a, f32 value4b,                               (rev >= 4)  [Q meaning]
f32 source_radius                                                 (rev >= 5)
```
The engine's rev 3 reader stops after allow_roll; add the rev 4 and 5 tails. On the eye lookats
flag4 = 1 and value4b = 0.2 [C data]; the RB2 runtime can ignore them until their meaning is known [Q].

### 1.4 CharIKHand 10 [C 11/11]

The engine's rev 8 layout exactly: `u32 10, Hdr, W, str hand, str finger, u32 n + n x str targets,
u8 orientation, u8 stretch, u8 scalable, u8 move_elbow, f32 elbow_swing, u8 always_ik_elbow,
u8 constrain_wrist, f32 wrist_radians`. Rev 9 had an extra str + bool; rev 10 dropped them. Accept 10
with the rev 8 path.

### 1.5 CharDriverMidi 6 [C 21/21]

```
u32 6, Body, str inactive_clip, str parser, str flag_parser, f32 blend_override_pct
```
The engine reads 3/4 (Body, inactive_clip, parser). Add `flag_parser` and `blend_override_pct`
(1.0 on the drum dmidis, 0.75 on the strum ones) [C data]. Its use is in 3.2.

### 1.6 New readers for untyped classes (all [C] on every record)

- **CharInterest 6**: `u32 6, Hdr, Trans 9, f32 max_view_angle, f32 priority, f32 min_look_time,
  f32 max_look_time, f32 refractory_period, str dart_ruleset_override, u32 category_flags,
  u8 overrides_min_target_dist, f32 min_target_dist_override`.
- **CharFaceServo 3**: `u32 3, Hdr, str clips, str blink_clip_left, str blink_clip_right,
  str blink_clip_left2, str blink_clip_right2` (disc: viseme, l_lids, r_lids, l_lolid_up, r_lolid_up).
- **CharLipSyncDriver 6**: `u32 6, Hdr, W, str bones, str clips, str lipsync, str test_clip,
  f32 test_weight, str override_clip, str override_options, u8 apply_override_additively,
  f32 override_weight` (disc song.lipdrv: bones face.faceservo, clips viseme, lipsync blinktrack.lipsync).
- **CharEyeDartRuleset 1**: `u32 1, Hdr, f32 min_radius, f32 max_radius, f32 on_target_angle_thresh,
  u32 min_darts_per_sequence, u32 max_darts_per_sequence, f32 min_secs_between_darts,
  f32 max_secs_between_darts, f32 min_secs_between_sequences, f32 max_secs_between_sequences,
  u8 scale_with_distance, f32 reference_distance` (WorldCamEyeDart.dart: .5 2 5 2 5 .25 .65 1 2 1 70).
- **CharIKHead 3**: `u32 3, Hdr, W, str head, str spine, str mouth, str target, f32 target_radius,
  f32 head_mat_weight [Q name; 0.5 on disc], str offset (bone_guitar.mesh), Vec3 offset_scale`.
  This is mic.ikhead: its target is set to `mic_<name>.trans` on enter; its weight is the director's
  sing_<member> (2.5).
- **CharIKFoot 5**: `u32 5, <CharIKHand 10 record incl. its own u32 10>, str other, str data,
  u32 data_index`.
- **CharSleeve 0**: `u32 0, Hdr, str sleeve, str top_sleeve, f32 inertia, f32 gravity, f32 stiffness,
  f32 range, f32 neg_length, f32 pos_length`.
- **Wind 1**: `u32 1, Hdr, Vec3 prevailing, Vec3 random, f32 time_loop, f32 space_loop` (5).
- **ColorPalette 1**: `u32 1, Hdr, u32 n, n x (f32 r, g, b, a)` (crowd `random1.pal`, a = 0) (8).

---------------------------------------------------------------------------------------------------

## 2. Band play selection (P9Character), replacing assembleP9's fixed group

Today assembleP9 loads `body/<guitar|drum>_<era>_<tempo>` on main.drv and plays one group
(play_norm / sit) for the whole song. The game instead runs a small state machine per member, driven
by the director's song.anim keys.

### 2.1 State

Per P9Character: `flags` (u32), `song_group` (string), `override` (group, restart, offset, units,
event), `instrument` name, `stand` flag. Flag bits (band_macros.dta kP9Play*) [C]:
- mode bits, mask 0x7f000: realtime idle 0x1000, idle 0x2000, idle_mellow 0x4000, mellow 0x8000,
  normal 0x10000, energetic 0x20000, hold 0x40000 (Mellow|Normal|Energetic = 0x38000);
- singing: 0x100 lean-in (kP9Singing), 0x200 lean-out (kP9NotSinging);
- kP9PlayAndAttitudeFlags = 0x7ff00 (used by strum, 3.2); kP9PlayDirectedCut = 0x7f000.

`set_play m`: flags = (flags & ~0x7f000) | m, then re-pick (2.3). `set_leanin 1/0`: replace the
0x300 bits with 0x100 / 0x200, re-pick.

### 2.2 Base group and drivers

Base group from the loaded instrument: none -> `mic_sit` / `mic_stand`; name starts `piano` ->
`keys_sit` / `keys_stand`; starts `sitar` -> `sitar_sit` / `sitar_stand`; else `sit` / `stand`
(`_stand` / `stand` when the stand flag is set) [C].

Active driver: `main_add.drv` when the group is `sit` and flags & 0x38000 (the drummer playing), else
`main.drv`. When main_add is active the other driver plays clip `still` (and the reverse) [C].
main.drv clips = `body` (Ringo: drum_<era>_<tempo>), starved clip `still`; main_add.drv (drum.milo,
type drum_add) clips = `body_add` = `char/ringo/body_add/drum_add_<era>_<tempo>.milo` group `sit`
holding play_* clips, weight owner `main_play.weight`, apply 2 [C data].

### 2.3 Picking a clip

Re-pick when forced, when the active driver changed, when the playing clip has none of the wanted
flag bits, or when the clip ended / is starved [C]:
1. Group name: override group if set; else song_group if not empty; else base group.
2. Wanted flags = flags; group `realtime_idle` forces mode 0x1000; groups whose name starts
   `song_dlc` match with mode and singing bits cleared (mask 0xfff80cff) [C].
3. If the group has its "keep" flag (group flags bit 1) and the current clip is in it, keep it.
4. Else FindClip(group, wanted flags) (gd08's matcher) and play it on the active driver with the play
   blend default (time constant 1e30, i.e. the clip's own transition/blend rules) [C].
5. step_in / step_out flags play `step_in2` / `step_out2` once, then resume [C].
Example flags: `j_e_play_norm_fast_02` 0x10200, `idle` 0x1300, `still` 0x7f300; `stand`/`sit` hold all
modes; `song_dlc_*` groups have flags 0xFFFFFFFF.

### 2.4 Director keys (song.anim on P9Director; key type 6 symbol, 0 float, 2 objptr) [C]

| key | effect |
|---|---|
| `body_<m>` | message to the character: idle_realtime / idle / idle_mellow / play_mellow / play / play_energetic / hold -> set_play; lean_in / lean_out -> set_leanin; step_in / step_out; inst0..3 / inst_mic -> instrument; hide_on / hide_off |
| `hist_clip_<m>` | stores song_group (no immediate play); applied at the next shot start (2.5) |
| `face_clip_<m>` | strip `ADD_` (additive) or `BLEND_` prefix; set song.lipdrv override_clip + additive flag |
| `face_weight_<m>` | song.lipdrv override_weight (float keys, interp 4) |
| `lookat_<m>` w | head.lookat weight w, neck.lookat weight 0.5 w |
| `sing_<m>` | mic.ikhead (CharIKHead) weight |
| `attention_<m>` | `""` clears; `blank` ignored; `FOCUS_<obj>.intr` forced interest; `FILTER_<cat>` category filter (with the member's own bit); `FILTER_NO_AUTHORED_INTERESTS` filter 0 |
| `scenetrigger` | section 6 |
| `dream_outfit` | section 5 |

hist_clip examples: twistandshout `song_verse`, `song_shakeit`, `song_ending`; getback
`song_intro_idle`, `song_intro`, `song_play`. These are groups inside the member's song clip milo
`char/<m>/song/<song>.milo` (loaded as an extra clip set for the song) [C data, I loading path].

### 2.5 Shot start: play_group per target

Every BandCamShot start sends, per target, `{$char override_group $grp TRUE FALSE $fwd $units $event}`
where `$grp` is the target's `anim` (empty on 25,747 of 27,345 targets) [C].
`override_group(group, restart, ?, offset, units, event)`: an empty group means "song_group, else base
group"; a named group (venue clips: `ending_bow`, `tap_foot`, `walk_play_01`, `ringo_quartet`, ...) is
played from `offset` (units 1 = seconds, else beats x the clip's rate) or from the clip event named
`event` [C]. So the song_group set by hist_clip takes effect at the next shot cut [C].

---------------------------------------------------------------------------------------------------

## 3. Ringo's drumming

### 3.1 Parsers (midi_parsers.dta, track RINGO) [C]

The engine's RbMidiParser runs them unchanged (rt_compute_space, insert_idle, sec_offset_all, ...);
WORLD_OFFSET_SEC = -0.05 (sec_offset_all). Space thresholds TAP 0.22, NORM 0.37, BIG 0.75 select the
message variant. Parsers and the group each sends:
- `drums_right_hand` notes 27 31 32 36-42 47 49 51 -> snare_big / snare / snare_tap / snare_hover,
  hihat*, fig8_l / fig8_r / fig8_return, crash_l / crash_r (+ grabs), ride*, tom_l / tom_r*, floortom*;
- `drums_left_hand` notes 26 30 34 35 40 41 46 48 50, same vocabulary, idle inserted;
- feet: `drums_left_foot` hihat_open / hihat_down; `drums_right_foot` kick_big / kick_01;
- pieces (`drums_snare`, `drums_hihat`, `drums_kick`, toms, cymbals, ride): hit_big / hit_norm /
  hit_tap, kick, hit_closed / hit_open.
Each parser's message is `drum_lhand` / `drum_rhand` / `strum` with (group, length).

### 3.2 CharDriverMidi (dmidi) [C]

drum.milo dmidis: right_hand / left_hand (clips = stick set `char/rigging/drum/stick_<side>_<tempo>
.milo`, apply 1, bones limbs.blender), right_foot / left_foot, and one per kit piece (clip sets
drum_snare, drum_hihat, drum_kick, drum_L-cymbal, drum_R-cymbal, drum_ride, drum_L-tom, drum_R-tom,
drum_floortom, drum_L-foot, drum_R-foot; bones bone.servo). Sticks are added to instrument.grp. On
enter right_hand / left_hand play `ready`.

Message handling (script type musician):
- `drum_lhand` / `drum_rhand` (group, length) -> drum_hit: group = clips.find(group); clip =
  group.get_clip (no flags); midi_parser(clip, length).
- `strum` (guitars): flags = character play flags & kP9PlayAndAttitudeFlags; clip =
  group.find_clip(flags), else get_clip; midi_parser(clip, length). `strum_no_flags` skips flags.
- `game_over`: leave the parser.

midi_parser(clip, length) (native):
1. If the clip is beat-based (clip flags & 0x200): length (beats) -> seconds until `now_beat + length`
   (tempo map) x the clip's frames-per-second scale; else length as given.
2. length = max(length, 0).
3. Play the clip at time `-length` (it starts `length` before its frame 0, so frame 0, the hit, lands
   on the note), and set that play node's blend duration to `blend_override_pct x length`.
The engine's rbDriverClip already does steps 1-3 with blend = length; the difference is the
`blend_override_pct` factor (drums 1.0 = unchanged, strum 0.75) and the beat test on the clip flag.

### 3.3 Body add

While Ringo is in a play mode (0x38000) main_add.drv plays the body_add `sit` group clip matching his
flags (play_mellow / play / play_energetic) on top of main.drv's `still`, weighted by
main_play.weight, apply 2 (additive [I]) (2.2). The hands' and pieces' dmidis then add the strokes.
Engine change: load body_add on main_add.drv, apply the 2.2 driver switch.

---------------------------------------------------------------------------------------------------

## 4. Face: lipsync, blinks, eyes, look-at

### 4.1 Lipsync driver (song.lipdrv, CharLipSyncDriver) [C]

Scripts (CharLipSyncDriver type proj9): `play_blink` -> lipsync = `blinktrack.lipsync` (char/gen),
looping, song_offset random 0..1000; `play_smile` -> `smile.lipsync` (char/<m>), looping;
`play_song` -> `<dirname>.lipsync` (songs/<song>: george/john/paul/ringo.lipsync) with
song_offset = +0.05 (minus WORLD_OFFSET_SEC), else play_blink. Enter runs play_song; BandCamShot
start_shot runs play_smile on INTRO_VENUE / WIN / OUTRO shots and play_song at the intro's end.

Poll each frame:
1. W = driver weight; if an override clip is set, non-additive and override_weight > 0:
   W *= 1 - override_weight.
2. t = task seconds (song clock in game); looping: t = fmod(t + song_offset, (frames - 1)/30 - 0.001).
3. Evaluate the lipsync at 30 fps; each viseme clip of `clips` gets its weight x W (test_clip
   unscaled; zero when a song owner drives it). A viseme clip with start < end plays frame
   start + fmod(t x rate, end - start).
4. The override clip (face_clip_<m>) at override_weight, added on top when additive.
5. Blink: the face servo's blink clips left / right get weight `blink x (1 - lid offset)` (lid offset
   from the eyes, 4.3), where blink is the lipsync's `Blink` viseme [C].

### 4.2 Interests

CharInterest objects (100: per venue and per member, e.g. john_fret_hand.intr, crowd05.intr,
john_between_eyes.intr) have a position (Trans), max_view_angle, priority, look times, refractory
period, an optional dart ruleset and category_flags. Categories (kP9InterestCategory*) [C]:
Camera 1, Mic 2, Crowd 4, FretHand 8, DrumTarget 16, John 32, George 64, Ringo 128, Paul 256, Eyes 512.

### 4.3 CharEyes poll [C behaviour, I constants marked]

1. Blink detection: blink weight falls below 0.3 after being above 0.8 -> blink event.
2. Interest timer += dt. Pick a new interest when timer > max_look_time (default 3 s), or > min_look_time
   (default 1 s) and (a blink happened or the current target left the view cone) - only while the
   camera_weight is 0.
3. Picker: the director's forced interest (attention FOCUS_) if visible and not filtered; else project
   a look point (head motion x 45, clamped by max_look_angle_deg, a random 20..100 x 12 units out, kept
   above the floor), then the best-scoring interest by priority and angle, excluding the current one
   and those in their refractory period; categories filtered by the director's FILTER_ mask (default
   = default_interest_categories). Records the look time; dart ruleset from the interest's override or
   the default (WorldCamEyeDart.dart) [I scoring weights].
4. Darts: within a target, small offsets of min..max_radius, sequences of min..max darts, waits per the
   ruleset; scaled by distance / reference_distance when scale_with_distance.
5. Eye target lerps toward the camera by camera_weight; each eye's lookat (CharLookAt, 1.3) aims at it.
6. Lids: upper lid pitch follows eye pitch x upper_lid_up (looking up) / upper_lid_down (down); lower
   lid by lower_lid_* the same way; both scaled by (1 - blink).

### 4.4 Look-at weights

head.lookat / neck.lookat follow the director's lookat_<m> (2.4) and target the current interest
(head_lookat in CharEyes). CharLookAt runtime = engine's RB2 one (half_time smoothing, yaw/pitch limits,
weight-by-yaw) [I for the rev 4 extra fields].

---------------------------------------------------------------------------------------------------

## 5. Hair rev 11 and dream_outfit

### 5.1 Hair [C]

Differences from the engine's RB2 simulation (char/rig.cpp):
- One step per frame at a fixed rate of 60 (gravity scaling uses 60 as the rate); dt == 0 -> pose only.
- Reset (on enter, and when the character teleports): every point = root parent world x rest_pos
  (rev 10), zero velocity, rebuild up vectors by cross products, then N settle steps with inertia and
  friction 0 and simulate forced on.
- Wind: once per hair per step, sample the Wind at the first strand root's world position with the
  task seconds; displacement += wind x 0.5 x 60 / rate^2 on x, y, z of every point.
- Wind sample: timeRate = 1/time_loop x (1, 0.773437, 1.38484); spaceRate = 1/space_loop x the same;
  w[i] = noise(timeRate[i] t + spaceRate[i] pos[i] + seed[i]) x random[i] + prevailing[i], seeds
  (0, 0.3384, 0.66844); noise(x) = linear interpolation in a 1025-entry random table at fmod(x, 1)
  [I table contents: filled at startup with uniform -1..1 values].
- The CharHair init script finds `world.wind` when the record's wind name is empty.
- freeze_pose (tool): 200 steps at 60, then rest_pos = point in root-parent space. Not needed at run time.

### 5.2 dream_outfit (dreamscape only) [C]

The director key `dream_outfit` stores a symbol and a pending flag (ignored outside dreamscape). In the
director poll, when pending:
1. dream = scene is a dreamscape; abbey = the current scene dir path contains `abbeyroad`;
2. useDream = dream and (symbol is empty ? !abbey : symbol == "dream");
3. each member (george, john, paul, ringo): select its OutfitLoader outfit = the dreamscape outfit when
   useDream, else the historical one (the character's two outfit names, from the beatle OutfitLoader);
4. `george_amp`, `john_amp`, `paul_amp` and `mixer` objects: shown = abbey;
5. clear pending.
Win / lose in dreamscape send `dream_outfit ''` (6.2), which puts the members in their historical
outfits for the abbeyroad finale.
Material swap (P9Character set in_dreamscape b): for each of the character's Mats, when its
`in_dreamscape` prop differs from b: b = true saves diffuse / specular / normal tex into
`saved_diffuse` / `saved_specular` / `saved_norm` and uses the `dreamscape_diffuse` /
`dreamscape_specular` / `dreamscape_norm` props; b = false restores the saved ones; then sets
in_dreamscape = b [C code; I which outfits carry these props].

---------------------------------------------------------------------------------------------------

## 6. Scenes: scenetrigger and EventTriggers

### 6.1 scenetrigger key [C]

Only in dreamscape (historical venues: the current venue dir and its start trigger). Value
`<scene>_<trigger>` (e.g. `vines01_vines_01_grow`, `abbeyroad01default`, `performancespace03`):
1. split at the first `_`: scene dir name, trigger name (none when there is no `_`);
2. switch the current scene to that dir (the engine does this today);
3. unless a forced trigger is set: reset the previously fired trigger, find `<trigger>.trig` in the
   new current dir, fire it, remember it.
Engine change: implement step 3 with World::trigger (the comment in applySceneTrigger).

### 6.2 What the triggers drive, and on which clock

EventTrigger 12 already decodes (4110 records, no failures). Firing plays its anims (PropAnim / MeshAnim
/ MatAnim / TransAnim of the scene dir: vines01 has vines_group_0N.anim, NN_leaf_*.msnm,
rainbow.mnm, color_swapping.anim), shows / hides objects, fires sounds and next_random - the engine's
World::trigger. Clock: the anims' rate field; over world/: PropAnim rate 0 887, 1 5, 3 8; MeshAnim 0 42;
MatAnim 0 62; TransAnim 0 395 [C]. Rate 0 = 30 frames per task second, which in game is the song clock
(so scene anims pause and seek with the song); 1 = 480 per beat; 3 = 1 per beat [C rates, I clock
binding in gd09 = the engine's existing World clock].
The previous trigger's reset (step 3) stops its anims [I].

---------------------------------------------------------------------------------------------------

## 7. Crowd in historical venues

### 7.1 Data [C]

WorldCrowd 10 (r4 4.9): per crowd up to 8 crowd characters (`crowd_male01..08`, `crowd_female01..14`,
`*_pepperland` in dreamscape; 30 names) with (height 75 / 85 / 95, density 1, radius 10, u8 1); per
character a list of placements (Xfm + 4 f32). The 4 f32 are an RGBA colour (a = 0); about half match an
entry of that character's `random1.pal` ColorPalette (3994 of 8497) [C], the rest are presumably
from an older palette - per-instance tint [I]. The trailing u32 (r4 "lod") ranges 1..18 [Q meaning].
show_3d_only = 0 on all 71.

Crowd characters (char/crowd/<name>.milo): Character (type crowd), one skinned mesh, `main.drv`
(bones bone.servo, clips empty), random1.pal, hands groups (clap.grp / fist.grp / horns.grp /
lighter.grp chosen by the character's `hand` prop on enter).

Animation sets: venue `male_base` / `female_base` = char/crowd/anim/male_base / female_base.milo
(CharClipSet with groups bad, pepperwave, realtime_idle, rooftop_bad / ok / great / win, win) and an OutfitLoader `clips.outfit` of type crowd_anim with tempo outfits none / slow / medium /
fast = char/crowd/anim/<sex>/tempo/<tempo>.milo (groups bad, ok, great, rooftop_ok, rooftop_great)
[C files]. Shared clips: char/crowd/anim/shared_clips.milo.

### 7.2 Loading [C]

At song load the director calls `load_tempo <song tempo>` (default `medium`) on male_base and
female_base -> clips.outfit selects that tempo and loads it. The crowd characters play on these sets:
one clip set per sex shared by all crowd characters of that sex [I binding: main.drv's clips are empty
on disc, so the base set is attached at run time].

### 7.3 Run time (crowd.dta, WorldCrowd type band) [C]

Globals: `$crowd.game_excitement` (from the game: excitement messages; game_lost -> Lost; game_won* ->
Won), `$crowd.authored_excitement` (song.anim / shot messages crowd_realtime -> Idle, crowd_mellow ->
Bad, crowd_normal -> Okay, crowd_intense -> Great, crowd_won -> Won), `$crowd.authored_action`
(crowd_fists_on / off -> `fists`), `$crowd.idle_flags` = NoBlend|GraphLoop|RealTime,
`$crowd.play_flags` = NoBlend|GraphLoop (playing_final_cam adds RealTime). Excitement values: Boot 0,
Bad 1, Okay 2, Great 3, Idle -1, Won -2, Lost -3, Invalid -4.

On enter: set_fullness 1 1; rooftop = the dir path contains `rooftop`.
`crowd_update` (each shot start, with override_anim / rotate / set_fullness / lod from the shot's
crowd list):
1. override group set (override_anim) -> all characters play it (play_flags);
2. else authored_action -> play it;
3. else level = min(authored, game); only when it changed:
   Idle -> realtime_idle (idle_flags); Lost -> lose; Boot -> animate 1 0 0; Bad -> animate .8 .2 0;
   Okay -> animate 0 .8 .2; Great -> animate 0 0 1; Won -> win / rooftop_win (idle_flags).
`animate bad ok great` = iterate_frac: the characters shuffled and split by the fractions, each part
plays group bad / ok / great (rooftop_ prefix in rooftop) with play_flags.

Difference from the engine's Crowd (GH2 model: cards + one pose per archetype): gd09 crowds are 3D
characters at each placement [I: per-placement instancing of the archetype's pose, as GH2's 3D path],
groups as above, tempo from the song, tint per placement, no lighters.

### 7.4 Extras [C scripts, I visibility]

Each historical venue has `extras.outfit` (OutfitLoader type extras_<venue>, categories
`detailed_male_crowdNN` / `detailed_female_crowdNN`, outfits `male_extrasNN` / `female_extrasNN` from
char/extras, proxy, not merged). On change the director's `select_extras` gathers every outfit name of
all categories, removes duplicates, shuffles them, and gives each category a distinct one. Loaded
extras are renamed to their category and hidden; the proxy in the venue copies its bounding sphere.
Characters of type extras are hidden outside edit mode on enter; they are shown by the camera shots
that use them [Q: which shot field shows them]. world/shared male_extras / female_extras dirs are
loaded at song load with the `venues` outfit = the venue name (`blank` -> none).

---------------------------------------------------------------------------------------------------

## 8. force_postproc on win and lose [C]

Director poll, post-processing choice: force set and blend >= 1 -> the forced PostProc; else the
shot's cam_postproc when set; else postproc_interp(from, to, t) from song.anim. While a force is set and
blend < 1: current = lerp(current, forced, blend); blend += dt x rate.
`set_force_postproc pp rate`: force = pp, blend = 0, rate = rate.

Scripts (world/gen/worldbase.dta):
- game_lost: director disabled; historical: set_force_postproc transition_black.pp 1, game_outro after
  1 s; dreamscape: scenetrigger find_first_abbeyroad, shot LOSE, dream_outfit '', postproc_interp
  film_16mm film_16mm 0.
- game_win_camera: director disabled; dreamscape: scenetrigger first abbeyroad, dream_outfit '',
  set_force_postproc film_16mm.pp 1; shot OUTRO_FINALE / OUTRO_VENUE / WIN.
- game_won_finale: postproc_interp film_rooftop; after 1 s set_force_postproc transition_white.pp 0.5;
  after 3 s postproc_interp transition_white + set_force_postproc transition_black.pp 1; at 4 s
  game_outro.
- BandCamShot shot_over on WIN / LOSE shots -> game_outro. Crowd: game_lost / game_won set the
  excitement (7.3).

---------------------------------------------------------------------------------------------------

## 9. Open questions

- [Q] CharEyes rev 16-17 fields (two floats + u8; zero on disc) and CharLookAt rev 4 (u8 + 2 floats).
- [Q] CharIKHead second float (0.5) name/meaning.
- [Q] WorldCrowd trailing u32 (1..18) and whether the placement colour is used as a tint.
- [Q] How crowd characters bind to male_base / female_base clip sets (main.drv clips empty on disc).
- [Q] What shows extras (shot field or trigger).
- [I] Interest picker scoring weights; wind noise table contents; previous-trigger reset behaviour.
