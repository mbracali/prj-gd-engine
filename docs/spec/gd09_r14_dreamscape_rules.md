# gd09 r14 spec: dreamscape colour rules (Come Together, Within You, Hello Goodbye, Getting Better, Lucy, Yellow Submarine)

Clean room. Written as differences from the engine on feature/wave15-insects at 000e3bf0 (read only).
Tags: [C] confirmed in disc data, in the original's code (read for meaning only) or in measured frames; [I] inferred; [Q] open.
Evidence: a3 recordings (ours: a3/ours/w_<song>, original: a2/rec/beginner with the a2 INDEX offsets), disc data through
the r4/r6/r9 decoders. Tools in r14/: sk.py (song.anim keys by property), cx.py / fit.py / fitenv.py (colour-transform
rebuild checked against every stored matrix), cmpm.py (orig vs ours frame means over time), lag.py, hist.py (keyed
properties per dir).

Summary, one line per cause (details below):

| # | rule the build is missing | songs and symptoms it explains | confidence |
|---|---|---|---|
| 1 | PostProc keys from song.anim always cross-fade linearly to the next key, whatever the keyset's interpolation flag | Within You s10 grey, s60 blue; Hello Goodbye flashes held too long; Yellow Submarine white transition held 7 s then cut; Lucy cosmos colour steps; Come Together fades | high |
| 2 | Environ hue / saturation / lightness / contrast / brightness PropAnim keys rebuild the Environ's colour transform (with the levels) | Come Together members in colour, John red/dark at s70/s80; Hello Goodbye vines backdrop hue; Abbey Road studio saturation in every abbeyroad01* song | high (CT), medium (others) |
| 3 | The colour-transform rebuild: the hue step is the transpose of the one in the engine; stored layout is per input channel | every rebuilt matrix with hue not 0 (Hello Goodbye rainbow screen) | high (254/254 PostProcs, 524/524 Environs) |
| 4 | A camera keyframe parent / focal subpart can be a CharCollide (`head.coll`) | Within You s36-s40, s52-s55, s76-s82 (dc_g_singcu): flat field, no George | medium-high |
| 5 | ParticleSys `frame` PropAnim keys drive the particle system's time | Yellow Submarine bubbles in the studio (38.4-41 s) | medium (that it is the cause), low (exact semantics) |
| 6 | Light `range` (and intensity / topradius / botradius / texture) PropAnim keys | Abbey Road room lights per configuration (back_wall range 235 -> 140), ocean spot_switch | medium (small effect) |
| - | not rules: a3 timing / shot-pick artefacts | Getting Better s50 green and s100 blocks; Hello Goodbye s20 stage | medium |

---------------------------------------------------------------------------------------------------

## 1. PostProc keys: always a linear cross-fade between neighbouring keys [C]

Original behaviour [C code]: the director's `postproc` keyset is an object keyset with an interp handler
(`postproc_interp`). On every director poll the keyset calls the handler with (previous key's PostProc, next key's
PostProc, fraction), the fraction being (frame - previous key frame) / (next key frame - previous key frame). The handler
stores the three values, and the director then builds the drawn PostProc as interp(from, to, fraction). The keyset's own
interpolation flag (0 on all 44 Beatles keysets) does not change this.

PostProc interp(from, to, t) [C code, read for behaviour]:
* If only one of the two exists, both are that one.
* Every number field is lerped: value = from + (to - from) x t. This includes the colour transform as its stored 3x4
  matrix, bloom colour / intensity / threshold, noise, hall-of-time rate / colour / mix, gradient opacity and range,
  vignette, refraction numbers, posterize numbers, kaleidoscope numbers, trail numbers.
* Every non-number field (texture / map names, flags such as hot_solid, the colour-transform on switch) is taken from
  `to` when t > 0, else from `from`. (Not "t >= 0.5" as the r4 3.7 guess said.)
* Then the usual priority still applies: a forced PostProc (blend >= 1) or the shot's `cam_postproc` replaces it (r5 8).

Engine: P9 Director::update uses key i only when the keyset's interp is 0 (gd09 C9, r6 5.1, env GD09_PPSTEP_LEGACY).
Change: always set from = key i, to = key i+1, t = linear fraction (clamped 0..1), for any interp value; the existing
blendPostProc already lerps the numbers (check that it takes non-numbers from `to` for t > 0). Keep the forced and
shot overrides as they are. The r6 5.1 evidence (Hello Goodbye "pink held 85-91.5 s") does not contradict this:
h_o_t_film_pink and h_o_t_film_yellow differ only in bloom colour and hot colour, so the blend changes little there.

Authoring pattern that only makes sense with a blend [C data]: keys come in pairs at the same time, "X at t1, X at t2,
Y at t2", i.e. hold X, then jump; and single "bright.pp" keys between two holds make a quick flash that decays
(Hello Goodbye: film_16mm 0 / film_16mm 4.47 / bright 4.81 / film_contrast_red 6.04 / film_contrast_red 7.33 / bright
7.61 ...).

Measured, original vs ours (frame mean RGB, 0.5 s steps, song time as labelled by the a2 offsets):
* Yellow Submarine: keys FLUX.not.altered 41.05 -> transition_white 41.82 -> FLUX.far 48.54. Original fades from white
  linearly: 42.0 225, 43.0 223, 44.0 213, 45.0 195, 46.0 169, 47.0 139, 48.0 84, 48.5 53. Ours holds 225 until 48.5
  and cuts to 43 at 49.0 (step).
* Within You: transition_black 0 -> film_b+w_darkhighthresh 7.28 -> abbey_color_film 18.00. Original mean saturation
  (HSV, 0-100) rises 8 (7.5 s), 11, 14, 17, 22, 26 (10.0 s), 31, 33, 37, 42, 47, 54 (13.0 s); brightness also rises
  from black 0..7.5 s. Ours stays at 7-8 (grey) the whole time and jumps at 7.28 / 18.0. This is a3 item 5 "s10
  greyscale". s60 "dark blue vs white/blue": ProFilm_psychedelic_blue_red 55.96 -> photo_negative 62.68, so at 60 s the
  original is ~60% of the way to the negative (white / pale blue); ours holds the blue psychedelic grade.
* Hello Goodbye: the original peaks shortly after each bright.pp key and decays over the following segment
  (4.5: 176 103 68, 5.0: 155 82 63, 5.5: 119 69 60, 6.0: 102 61 55). Ours holds the bright grade for the whole
  segment (12.5 and 13.0: 224 207 136; 43.5 and 44.0: 217 184 164; 98.0: 229 212 150; 100.0: 222 208 147).
* Lucy: the cosmos grades (lucy_bloom 56.68, lucy_pink 58.95, lucy_orange 66.89 ...) have no duplicate keys, so the
  original drifts continuously between colours; ours steps.

[Q] Residual: at a bright.pp key (t near 0) the original's frame is not near white (peaks seen 176-204 R, 103-117 G)
while ours reaches 218-229 / 197-221 / 136-165 on some shots. After rule 1 the time at full bright becomes an
instant, so this matters much less; re-measure before changing bright.pp's rendering.

## 2. Environ colour-transform PropAnim keys [C data, C code for the matrix]

PropAnims key an Environ's `hue`, `saturation`, `lightness`, `contrast`, `brightness` (float keys) and `in_lo`,
`in_hi`, `out_lo`, `out_hi` (colour keys). Setting any of them rebuilds the Environ's colour transform from all nine
values (the current keyed value, else the file's value) with the formula in section 3. The engine applies only the
four levels (World::propAnimFrame, Environ branch; scene_gpu re-derives the hue/sat part from the stored rows); the
five float properties are dropped.

Change:
* World::propAnimFrame: for an Environ, accept hue / saturation / lightness / contrast / brightness (type 0, linear
  between keys when interp 1) into the env state, next to the levels.
* scene_gpu env colour adjust: when any of the nine is keyed, build the whole transform with section 3 from the nine
  values and use it in place of the stored one (no recovery of H from the stored rows). Keep the stored matrix when
  nothing is keyed (they agree anyway, section 3).
* The transform is applied only when the Environ's use_color_adjust is 1 (every Environ keyed below has it).
* Clamp the colour-adjusted result to 0..1 before it is written [I: the original writes to a fixed-point target; with
  the RGBA16F world buffer, a contrast-100 transform (gain 128) would otherwise produce values in the hundreds that
  then feed the bloom].

### 2.1 Come Together (abbeyroad01wallfade + its sub-file abbeyroad01) [C data]
Triggers (in abbeyroad01wallfade) start anims that live in the sub-file abbeyroad01.milo (found by the venue-wide
lookup the engine already does):
* `Char_colors.anim` keys john.env, paul.env, george.env, ringo.env (abbeyroad01's member envs, the ones our log
  shows in use: "member envs in abbeyroad01wallfade: george=george.env ..."):
  - saturation 0 at frame 0 -> -100 at 300 (linear), held after.
  - contrast 0 at 0 -> 100 at 1800 (linear; so 16.67 at frame 300).
  - lightness 0 at 0 and 300 -> 20 at 1800.
  - in_hi (1,1,1) at 0 and 300 -> (0.627, 0.627, 0.627) at 1800; out_hi (1,1,1) -> (0.071, 0.071, 0.086) at 1800.
* Frames used: ns_start (abbeyroad01) 0 (colour); cometogether_BW_normal / BW_chars / cometogether_Lines1 300
  (black-and-white, slight contrast); Lines02_cntrst 1800, contrastgrey / BW_cntrst_chars 3000 (held at the 1800
  values: hard black / white).
* At 1800 the levels look dark (out 0.016..0.071) but they come AFTER a gain-128 contrast step in the composed
  transform, so the result is a threshold: grey g -> about 0.0157 + 0.088 x (102.4 g - 37.9); black below g = 0.37,
  white above g = 0.48 (red channel; blue similar). This is the original's high-contrast white-face John at s70/s80.
  The engine today applies only those levels, so the members go nearly black with a blue-red cast: the "red John with
  only white glasses" and a large part of the darkness (luminance median 18.8 vs 30.7).
* Song keys: BW_normal at 0, 40.8, 81.13, 110.03, 185.5; contrastgrey at 79.75, 120.29, 155.01; Lines02_cntrst at
  115.29, 179.74, 196.16. So from 0 s on the members are desaturated (-100) in the original; at s40 ours shows John
  in colour under film_sepia_ink2 (saturation -65 only).
* `color_BW_shift.anim` (studio envs main_room, control_room, sound_walls, main_room_simple: saturation 0 -> -100 at
  300) and `color_BW_highconstrast.anim` (same envs, the same 1800 threshold as the members) do the same for the room.
* The Come Together post grades (film_b+w_dark, film_b+w_grainy_cometogether: saturation -20 only, ..._gradient:
  -50 with gradient_blue_orange.tex at 0.3) are NOT black-and-white on their own; the B&W band at s70 / s80 with the
  colour swirl behind at s80 comes from rule 2 on the member envs while the swirl planes keep their colour.

### 2.2 Abbey Road start state for every abbeyroad01* song (Lucy, Getting Better, Yellow Submarine, Hello Goodbye) [C data]
abbeyroad01.milo's ns_start.trig sets color_BW_shift.anim and Char_colors.anim to frame 0: main_room / control_room /
sound_walls / main_room_simple saturation 0 (the files store -23.6). Without rule 2 our studio stays at -23.6. This
fits the measured saturation deficit (Lucy 47.0 vs 56.8, Yellow Submarine 28.7 vs 33.9) [I: share of the difference].
color_Bulldog_shift.anim (frame 0 at ns_start) is identity at frame 0.

### 2.3 Hello Goodbye vines01 backdrop [C data]
vines01's colour triggers set color_swapping.anim to one frame each: purple 0, yellow 0, orange 2, pink 4, teal 6,
red 10. It keys rainbow_screen.env hue: -50 (frame 0), 90 (2), 0 (4), 80 (6), 0 (8), ... (7 keys, linear). rainbow_screen.env
has use_color_adjust 1 and is the environ of rainbow_screen.grp (rainbow_screen.mesh). It also keys area.lit /
vines_area.lit / paul_left / paul_right colours (already applied) and background.env / vines.env ambient (applied).
Without rule 2 the rainbow screen stays at the file's hue -50 for the whole song; that is the a3 "projector lacks
green" at s32-s40 and s72 (all inside vines01 periods 26.0-43.2 and 64.0-81.3) [I: the size of the effect not
measured]. Needs rule 3 (hue).

## 3. The colour-transform rebuild formula [C: matches every stored matrix on the disc]

Inputs: hue h (degrees), saturation s, lightness l, contrast c, brightness b (each -100..100), and per channel the
levels in_lo, in_hi, out_lo, out_hi. Work with column vectors (out = A v + t), compose step by step
(A <- S A, t <- S t + t_S):
1. Hue (only if h != 0): h' = h mod 360 in 0..360. For each whole 120 degrees: the cyclic permutation P with
   rows (0,0,1), (1,0,0), (0,1,0). Then the rotation R(a), a = (h' remainder) / 120 x 90 degrees, rows
   (cos a, 0, sin a), (sin a, cos a, 0), (0, sin a, cos a). The hue step is the TRANSPOSE of (R x P^n), i.e. rows
   (cos a, sin a, 0), (0, cos a, sin a), (sin a, 0, cos a) composed with P transposed. (The engine's
   rebuildColorXfm uses R x P^n untransposed: wrong for h != 0.)
2. Saturation (s != 0): k = 1 + (2/3)(s/100) when s <= 0, else 1 + s/100; matrix k on the diagonal, (1 - k)/2 off it.
3. Lightness (l != 0): l < 0: scale 1 + l/100; l > 0: scale 1 - l/100 plus offset l/100.
4. Contrast (c != 0): gain g = 1 + 0.99213 c/100 for c <= 0, else 1 / (1 - 0.9921875 c/100); offset (1 - g)/2.
5. Brightness (b != 0): offset b/200.
6. Levels, last, per channel: gain = (out_hi - out_lo) / (in_hi - in_lo), 0 when in_hi == in_lo; offset
   out_lo - in_lo x gain.
Steps 2-6 are as the engine has them. Stored layout on the disc (PostProc and Environ alike): the 3x3 is A transposed
(per input channel), then t. The engine transposes PostProcs at load (so they hold A) and reads Environ rows as
per-input (out = v M + t); a rebuilt Environ transform must be written in the same layout as the stored one.

Check: rebuilding from the stored parameters reproduces the stored matrix within 0.002 for 254 of 254 PostProcs in
camera.milo and 524 of 524 Environs under world/ (r14/fit.py, r14/fitenv.py). With the engine's hue order only 191
of 254 PostProcs match.

## 4. Camera parented to a CharCollide (Within You dc_g_singcu) [C data + C engine code; I for the fix's sufficiency]

dc_g_singcu (greenscreen.milo, category dc_g_singcu; song keys 33.64, 51.81, 75.64, 101.45): hide list john, paul,
ringo; two keyframes, fov 0.349, xfm pos (-0.19, 31.17, -9.61) then (2.6, 61.8, -17.0), rotation about 180 degrees
around z, parent (george, head.coll), focal (george, head.coll), use_parent_rot 1, target (george, bone_neck.mesh);
George teleported with anim closeup_sing. The original's s40 / s80 show a huge George head / hair silhouette over
the backdrop. Ours shows a flat field.

Engine path: CameraDirector parentXfm -> Band::objectXfm(george, head.coll) -> Character::worldOf -> the Skeleton
index. Skeleton::build adds only objects that gfx::transOf recognises; transOf does not know chr::CharCollide (it
has its own Trans), so `head.coll` is never in the skeleton; worldOf fails and objectXfm falls back to the
character's ROOT transform. The camera then sits 31 units from George's feet pointing the wrong way.
Change: give CharCollide a transform in the skeleton (transOf, or the skeleton builder, recognises it; its parent is
its bone, its local the stored one), so a camera parent / focal / target subpart naming a .coll resolves to the
collide's world transform. Same for CharCuff if it appears (not seen in Beatles shots) [I]. Also the fallback: in the
original an unresolved subpart is not silently the root [I]; log it.

## 5. ParticleSys `frame` keys (Yellow Submarine bubbles) [C data; I semantics]

abbeyroad01ocean_bubblestart (38.38 s) fires bubblestart.trig: bubble01..06.anim (each keys mr_bubbles0N.part
`frame` 0 -> 101..120 over 100 or 160 anim frames) and bubblesoff.anim (shows the six systems from frame 2 to 100,
hides at 101). The original brightens 61 -> 126 (mean) between 39.0 and 41.0 s before the white pp ramp: the white
bubbles filling the studio. Ours has no bubbles (dark studio). World::propAnimFrame has no ParticleSys `frame`
handler. Semantics to implement [I: Milo ParticleSys is an animatable whose frame is its simulation time]: a keyed
`frame` sets the system's own time; the system advances (emits, ages, moves) by the change in frame (frames at 30 per
second), instead of by wall time, while it is being keyed; going backwards restarts it. Also listed missing by r9
2.2: ParticleSys mat, mid_alpha_low / high (ocean seaweed).

## 6. Light range and the other Light keys [C data]

Light keys the engine drops (it applies only `color`): `range` (abbeyroad01 room_lights.anim: back_wall.lit 235 at
frame 0, 140 at 1, 161 at 3, 235 at 10; main_room_light.lit 315), `intensity` (main_room_light 1.0 everywhere,
ocean spot_switch), `topradius`, `botradius`, `texture` (ocean spot_switch). room_lights is set by the per-
configuration ns_kP9*_lights.trig (Paul 1, GeorgeJohnPaul 2, George 3, John 4, Ringo 5, KeyboardJohn 6, KeyboardPaul 7,
KeyboardGeorge 8, Sitar 9, JohnPaul 0). Apply range / intensity as the Light's own fields (intensity multiplies the
colour [I]). Small effect on Abbey Road studio brightness (Lucy 69 vs 93 median is NOT explained by this alone) [I].

## 7. a3 differences that are not missing rules [C measured, I interpretation]

* Timing of the a2 beginner recording: on Getting Better the original's frame at label 100.5 s (77 63 65) equals
  ours at 100.0 s (76 63 64); on Hello Goodbye the bright.pp peaks appear at labels about 0.3-0.5 s before the key;
  on Yellow Submarine the white plateau starts at label 41.5 for a 41.82 key. So the a2 labels lag song time by
  about 0.3-0.5 s on these songs. Re-derive the offsets before comparing 1-second loops.
* Getting Better s50 "green curtains": point_lines_spin.trig loops curtain_mat_spins.anim 0..30 (1 s): white ->
  green (frame 14.5) -> white with point_lines_spin.tex, point_lines_red.tex at frame 30. Both the original and ours
  alternate warm / green every 0.5 s (orig 45.0: 195 176 145, 45.5: 153 159 104; ours 45.0: 121 141 81, 45.5:
  175 151 109): the same loop sampled half a cycle apart. Not a rule.
* Getting Better s100 "blocks vs zigzags": blocks_spin fires at 99.55; with the label lag the original at "100" is
  still before it. Not a rule.
* Hello Goodbye s20 "stage missing": the original's P_CLOSEUP_HEAD pick looks across Paul at the stage (John, George
  behind); ours picked another shot of the category, from the other side, into the dark wings. A shot-pick
  difference (r9 part 4), not missing scenery.

## 8. Open items [Q]

* Within You s70 (original yellow tie-dye, ours blue) and s80 backdrop colours: same post key (psychedelic, held
  68.24-94.96) on both sides; mandala_orange starts at 71.31. Re-check after rules 1-4.
* Getting Better s40: the original shows the sparkly curtain lit with the additive clouds_blue.tex (clouds.mat, blend
  4, alpha keyed 0.02 for beats 0-2 then 1.0 by clouds_beat.anim at rate 3, i.e. per beat); ours is black behind the
  cloud cut-outs (cloud_mask.mat, blend 3, alpha cut 200). Candidates: the curtain not lit / hidden in ours, or the
  per-beat step key of clouds.mat alpha. Not traced.
* Yellow Submarine underwater members darker (s60 original 68 48 61, ours 44 33 43; post key identical). The
  submarine dir keys only Environ ambient and Light colour / rotation (applied). Member envs there are preset-1
  environs with ambient 0.086 (george.env etc.) and 0.067/0.137/0.224 (george01.env ...). Check which member env the
  original uses (the "01" set vs the plain one) and the char_lights.anim light colours.
* Lucy darkness (luminance 69 vs 93): rules 1, 2.2 and 6 move it towards the original; measure again before
  looking further.
* bright.pp full strength (section 1 residual).
