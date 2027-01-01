# gd09 r15 spec: PostProc blending for real, the sticky bloom threshold, start-trigger order, environ colour adjust

Clean room. Written against the engine on feature/wave15-insects at a546b032 (read only).
Tags: [C] confirmed (GPU trace constants, the original's code read for meaning only, disc data, or dense
recordings of the original); [I] inferred; [Q] open.

Evidence made here (all in ~/gd-scratch/gd09/r15):
* hg1/: dense recording of the original, Hello Goodbye 0-78 s (about 42 frames/s, frame mean RGB in m.txt,
  320x180 thumbnails). Song time = recording time - 1.9 s (aligned on the bright.pp keys; every ramp starts
  exactly on the previous key with this offset).
* ct1/: the same for Come Together, song 9.2-97 s (song time = recording time + 9.2 s, aligned on the
  transition_white key at 92.20 and the BW_normal cut at 81.13).
* Four GPU traces of the original's frames (parsed t_*.pkl / d_*.txt): two in Hello Goodbye bright.pp decays,
  two in Come Together's BW_normal section (about 90 s and 100 s).
* Tools: rb2.py (fits a traced colour transform against "lerp the stored matrices" and "lerp the parameters,
  then rebuild"), ys.py (Yellow Submarine white fade prediction), bins.py / pick.py (recording means and
  sheets), rec.py / watch.py (recorder, flash-triggered trace request), pp.py / refs.py (disc dumps).

Summary:

| # | rule | fixes | confidence |
|---|---|---|---|
| 1 | The director's PostProc blend lerps the colour transform's PARAMETERS and rebuilds the matrix; it does not lerp the stored matrix | bright.pp peaks and decay shape (Hello Goodbye), Yellow Submarine white fade too fast, every cross-fade with contrast | high [C trace, 2 frames] |
| 2 | The bloom THRESHOLD is not blended. The world's bloom mask uses the threshold of the director's working PostProc, which is film_16mm.pp's (3) from song start and only changes on a full copy | bright.pp over-bloom (T 1 in ours, 3 in the original); Come Together bloom too weak in ours (T 8 / 25, original 3) | high [C trace x4 + C code] |
| 3 | Bloom colour and bloom intensity are lerped separately; K = lerp(colour) x lerp(intensity) | exact c6 | high [C trace] |
| 4 | A lone key ramps in from the previous key and out to the next (both linear); confirmed in the original | HG s60 is not a ramp problem but a peak-strength one (rules 1, 2) | high [C recording] |
| 5 | Making a dir current fires its start trigger at once, BEFORE the scenetrigger's own `<trig>`; re-making the current dir does nothing | Come Together members in colour from 0 to 40.8 s in ours (ns_start undoes BW_normal) | high [C code + C log + C recording] |
| 6 | The Environ colour transform is a per-environ shader constant that both lit and unlit standard shaders read; rainbow_screen.mat has use_environ 1 anyway | Hello Goodbye projector: not a gating rule; the keyed environ and the drawn environ differ somewhere in the engine | medium |

---------------------------------------------------------------------------------------------------

## 1. The director's PostProc blend: which fields, how [C code + C trace]

Each frame the director builds its WORKING PostProc (one object it owns) as follows:
* If a forced PostProc is active at full weight, or an override PostProc is set (r5 8: the shot's
  cam_postproc / forced blend), the working PostProc is a full COPY of that one (every field, including
  the bloom threshold).
* Else it is blended in place from (from = previous key, to = next key, t = linear fraction between the two
  key frames, as r14 1 said). The blend writes only these fields, and leaves every other field as it was:
  - Numbers lerped: bloom colour (r, g, b, a), bloom intensity, the colour transform's parameters (hue,
    saturation, lightness, contrast, brightness and the four level colours in_lo, in_hi, out_lo, out_hi),
    then the colour transform is REBUILT from those lerped parameters (r14 section 3 formula, the
    transposed hue step). Also lerped: flicker intensity (2), flicker seconds range (2), noise base scale
    (2), noise top scale, noise intensity, trail threshold, trail duration, emulate fps, num_levels,
    min_intensity, kaleido complexity / size / angle / radius, distortion scale, mb_blend, mb_weight (4),
    gm_opacity / gm_index / gm_start / gm_end, refract distance / scale (2) / panning (2) / angle /
    velocity (2), chromatic aberration, vignette colour (4) and intensity.
  - Taken from `to` when t > 0, else from `from`: luminance_map, noise_map, gradient_map, refract_map,
    noise_stationary.
  - kaleido_flipuvs: from `to` only when t >= 1, else from `from`.
  - Hall of time (hot_rate, hot_color, hot_mix, hot_solid): NOT lerped. If `from`'s hot_rate is 0 the
    working hot_rate becomes 0; otherwise all four are copied from `from`.
  - NOT written at all: bloom_threshold (section 2).
  - If only one of from / to exists, both are that one (r14 1).
* A PostProc whose "disabled/locked" byte is set is not blended [I: name unknown; not seen in the data].

Trace check (Hello Goodbye, bright.pp -> film_contrast_red.pp): the traced post colour transform rows
(5.779, -0.826, -0.826, -0.085) / (-0.566, 3.957, -0.566, -0.020) / (-0.766, -0.766, 5.354, -0.069)
equal the REBUILD of the parameters lerped at t = 0.249 (max error 0.002). Lerping the stored matrices
fits no t (best error 0.02 at t = 0.38, and that t disagrees with the bloom's). The bloom constant
K = (1.788, 1.311, 1.085) is lerp(bloom colour) x lerp(intensity) at the same t = 0.249 (a lerp of
the product does not fit). Second trace (bright.pp -> video_bloom.pp, t = 0.074): K, noise intensity
(0.2926) and noise base scale (12.30, 8.15) match at t = 0.074; the transform matches the parameter
rebuild within 0.008 when the hue step is the transposed one (r14 3; hue lerped 0 -> 10 gives 0.74
degrees).

Why it matters: contrast enters the matrix as gain 1 / (1 - 0.99 c/100), so a parameter blend is far
from a matrix blend. bright.pp (contrast 75, contrast gain ~3.9) to video_bloom (contrast 0) at t = 0.5: the parameter
blend's contrast gain is ~1.6, the matrix blend's ~2.45 (the mean of 3.9 and 1), before the levels. Ours (matrix lerp) stays much
brighter through every bright.pp decay and every fade from / to a high-contrast grade.

Engine change (render/post_fx.cpp interpPostProc + wherever the PostProcState is built):
* Carry the PostProc's colour-transform parameters (hue, saturation, lightness, contrast, brightness,
  levels) in PostProcState; lerp them; rebuild the 3x4 with scene::buildColorXfm (the C22 shared
  builder); the switch (xfmOn) from the rebuilt parameters (non-zero / non-identity levels, as
  postProcState already decides). Keep the stored matrix when t = 0 or from == to (identical anyway,
  C22 selftest).
* Do NOT lerp bloomThreshold (section 2). Lerp bloomColor and bloomIntensity separately (already so);
  K must be their product after the lerp (check the shader takes colour x intensity, not a lerped K).
* Hall of time: from `from` (zero rate when `from` has none), not lerped.
* kaleido / mirror flip flag: from `from` until t reaches 1.
* blendPostProc (the RB2 path) is not used by gd09's director; leave it.

### 1.1 Measured shape in the original (Hello Goodbye, frame mean RGB, song time)
* 4.47 film_16mm -> 4.81 bright -> 6.04 film_contrast_red: 62 47 34 flat until 4.5, rises 4.5 -> 4.8
  (78, 106, 145, 176 R), peak 176 103 68 at 4.8, then 174, 170, 166, 161, 155, 147, 138, 129, 122, 117,
  111, 106, 103 (every 0.1 s) to 103 63 57 at 6.1 (flat after).
* 59.85 video_bloom -> 60.35 bright -> 64.00 video_bloom: 63 44 39 flat to 59.8; 75, 98, 120, 144, 164,
  174 (60.4); slow decay 173 .. 134 (62.1) then a cut.
* Peaks in the original: 176 103 68 / 190 119 100 / 219 161 148 / 198 115 97 / 174 94 64 (shot
  dependent). Ours reached 224 179 121 (C22 s12.5).
So: every key, lone or not, is a linear blend with both neighbours (ramp in over the gap from the
previous key, ramp out to the next). Rule 4 of the table: the C22 HG s60 35.0 is the peak strength
(rules 1 and 2), not the ramp.

## 2. The bloom threshold is sticky: film_16mm's 3 unless a full copy replaces it [C code + C trace]

* When the director resets for a song it copies film_16mm.pp (a name hard-wired in the director) into its
  working PostProc, and uses it as both `from` and `to` until the first key. film_16mm's
  bloom_threshold is 3.0.
* The key blend (section 1) never writes the threshold. Only a full copy (forced PostProc at full
  weight, or the override PostProc) changes it, and the new value then stays after the override ends.
* The world's lit shaders write the bloom mask with gBloomColor = (0.3, 0.59, 0.11) / T, w = T,
  T = max(working threshold, 1) (r10 3.1 / r13 1.3; the constant is set by the PostProc object the
  renderer currently uses, i.e. the working one).
* Trace: Hello Goodbye under bright.pp (threshold 0) blending to film_contrast_red / video_bloom
  (threshold 4): c7 = (0.1, 0.1967, 0.0367, 3), T = 3 in both frames. Come Together under
  film_b+w_dark (threshold 8): c7 T = 3 in both frames. (r10 / r13 saw T = 3 on Rooftop / Budokan and
  took it for film_rooftop's own 3.)
* The bloom combine itself (pyramid, screen with K = bloom colour x intensity, then the colour transform)
  is unchanged (r10 3.3, r13 1.1); K DOES follow the keys (c6 follows the lerp).

Engine change: keep a director-owned "bloom threshold" = 3 at song start (film_16mm.pp's value, read
from the disc object, not a constant), set it only when a full PostProc copy is applied (forced at full
blend, the shot's override); use it for bloomMaskInvT / the pyramid's T instead of the current or
lerped PostProc's threshold. Front end / UI PostProcs (beginUi) keep their own threshold rules (C10 /
C21 / C33 measured there; not covered by this trace).

Effect to expect:
* bright.pp (threshold 0): ours T = 1, original T = 3: the mask is 3x too strong in ours, with K about 2
  (bloom colour 0.99 0.96 0.77 x 2): a large part of the over-bright peaks.
* Come Together: film_b+w_dark (8), film_b+w_grainy_cometogether (25), its _gradient (25),
  film_sepia_ink2 (0): ours masks with T 8 / 25 (almost no bloom) or 1; the original with 3. With
  K = 1 (film_b+w_dark) this is a visible glow on the lit faces and lamps that ours lacks (section 4).
* Yellow Submarine transition_white (threshold 2, intensity 4): original T = 3.

## 3. Yellow Submarine white fade [C data + model]

Keys: FLUX.not.altered 41.05 -> transition_white 41.82 -> FLUX.far 48.54. transition_white is saturation
-100, lightness 100, contrast -100, brightness 100 (pure white). Prediction for a 0.2 grey scene
(ys.py, mean output 0-255) against the original's measured means:

| song s | 42 | 43 | 44 | 45 | 46 | 47 | 48 | 48.5 |
|---|---|---|---|---|---|---|---|---|
| original | 225 | 223 | 213 | 195 | 169 | 139 | 84 | 53 |
| parameter blend (rule 1) | 255 | 252 | 237 | 214 | 183 | 145 | 100 | 72 |
| matrix blend (engine now) | 251 | 223 | 196 | 168 | 140 | 113 | 85 | 71 |

The parameter blend holds near white longer, as the original does (the a2 labels also lag 0.3-0.5 s,
r14 7). So "fades out of white a bit fast" is rule 1, no separate rule. Confidence medium-high (scene
grey assumed).

## 4. Come Together [C trace + C recording + C code]

### 4.1 Brightness
* Two recordings of the original differ by shot picks: luminance median over song 10-97 s is 31.7 (a2)
  and 26.0 (this r15 recording); ours (c22 _f) 20.3. So about 6 of the 11-level gap is shot choice; the
  rest is rendering.
* Post in the BW_normal section (traced at about 90 and 100 s): film_b+w_dark exactly (saturation -100,
  lightness 5, contrast 40, brightness -30, levels in 0.106..0.569 -> out 0.188..1). Traced rows
  (0.9211, 0.9211, 0.9211, -0.6924) x 3, i.e. out = 0.921 (R + G + B) - 0.692 for every channel (grey
  g -> 2.76 g - 0.69), K = (1, 1, 1), grain 0.3 at scale (12, 8). The post grade is black-and-white on
  its own (r14 2.1 said "not B&W": that holds for film_b+w_grainy_cometogether (-20) and the _gradient
  (-50), not for film_b+w_dark (-100), which is the grade for most of the song: keys at 2.44 .. 69.13,
  81.13 .. 92.05, 92.51 ...).
* The world bloom T is 3 (section 2) while ours uses 8 (film_b+w_dark) or 25 (grainy): the original's
  faces and lamps bloom (screen with K 1 at intensity 1) where ours does not. This is the rendering
  candidate found; it brightens highlights (faces, white shirts, the lamp), not the dark room. [I: size
  not measured; re-measure after rules 1-2.]
* Not traced: member env / room environ constants in those frames (the traces are kept:
  xrun/scratch/gpu/454108B1_23433.xtr and _24455.xtr, parsed t_23433.pkl / t_24455.pkl, if someone
  wants c1 ambient / c109 environ colour rows per draw).

### 4.2 s70 red John and the start trigger [C code + C log + C recording]
Original rule for making a dir current (complements r9 1.2):
1. If the dir is already current: nothing at all (no reset, no start trigger). The engine already
   returns early in setCurrentDir; the c22 logs (cometogether_f.log, ct_t.log) show NO start trigger
   after the song start, so the "dir change at ~69 s" is not in those runs. [Q: the C22 claim could not
   be reproduced from its logs.]
2. Else: reset the previous start trigger, make the dir current, and FIRE its start trigger
   immediately (custom_start_trigger for a venue-type dir, else ns_start.trig). This happens inside the
   scenetrigger apply (r9 1.1 step 2), BEFORE step 4 fires the scenetrigger's `<trig>`.
3. The engine defers the start trigger ("pending until the App fires it"), so at song start it fires
   cometogether_BW_normal.trig first and abbeyroad01's ns_start.trig after it (cometogether_f.log lines
   68 and 70). ns_start sets Char_colors.anim AND char_sihllouette.grp to frame 0; those anims key the
   same member-env properties (saturation, contrast, out_lo, out_hi) as BW_normal's Char_colors frame
   300. Last writer wins: the members lose BW_normal's saturation -100 until the next BW_normal at
   40.8 s. The original (recording, song 10-40 s) is black-and-white throughout, including the sepia
   section 39.09-40.6 (film_sepia_ink2, saturation -65 only), which shows the members themselves were
   desaturated: BW_normal won.
   Engine change: fire the start trigger synchronously when the dir becomes current (inside the
   scenetrigger apply, and at the director's initial dir), before the scenetrigger's own trigger.
4. PropAnims set by triggers are set once when the trigger fires (range start == end sets that frame);
   they are not re-evaluated from song time [I: consistent with both logs and the recording].
5. The original at s70 (dc_j_lookatcam, 69.12 s; halfOUT trigger only touches wf_* anims) shows John
   plain black-and-white, normal contrast. The silhouette colours (john_sihllouette.anim: frame 100 blue,
   200 orange, 300 dark red (0.25, 0, 0) as both out_lo and out_hi, 600 contrast 60 / saturation -75) are
   only reachable through char_sihllouette01..04.trig, which NO song key, shot or other trigger names
   (disc-wide search). So a red John means the engine set char_sihllouette / john_sihllouette to a frame
   other than 0 (check the group-anim frame mapping: a Group driven to frame 0 must drive its member
   anims to frame 0), or evaluated the level keys between frames. [I]
* s80 white-face John: contrastgrey at 79.75 (J_CLOSEUP_HEAD) gives a white field with a black
  silhouette in the original, held from 79.75 to 81.13 (means about 195). Rules 1 / 2 of r14 already
  target this.

## 5. Hello Goodbye projector (rainbow_screen.env) [C code + C data; I for the cause in ours]

* Original: an Environ's colour transform (the 3x4, identity when use_color_adjust is 0) is loaded into a
  pixel-shader constant block (3 rows) when the Environ is selected for drawing. Every standard shader
  variant with the "environ colour adjust" key bit reads it, and that bit exists in 358 UNLIT variants
  (no ambient / light constants) as well as the lit ones (1566 of 3600 standard variants carry it). So
  the colour adjust is not limited to lit or use_environ materials [I: the key bit is set from the
  current environ's use_color_adjust; the variant list proves unlit draws can take it].
* rainbow_screen.mat (vines01): blend 3, colour (1, 1, 1, 0.5), use_environ = 1, texture rainbow.tex,
  animated by rainbow.mnm. So even the engine's `m.useEnviron` gate passes for it: the missing colour
  change is NOT a gating rule.
* The original's backdrop visibly changes hue at the colour triggers (recording: lilac after teal,
  yellow-green after yellow, pink after pink ...; hg1 frames song 28.5 / 31 / 34 / 37.5 / 65-67.5).
* Likely engine cause [I]: the environ the keys write is not the environ drawn. rainbow_screen.mesh also
  exists in silhouette.milo; check with GD09_ENVKEYLOG that the keyed rainbow_screen.env address equals
  the one the drawn rainbow_screen.grp selects, and that a keyed hue reaches the colorAdjustRows used by
  that draw (and that a blend-3 unlit-looking draw still takes the ColorAdjust shader key).
* Optional engine change (faithful, low risk only if measured): drop `m.useEnviron` from the ColorAdjust
  key condition so unlit materials under an adjusting environ also take it. Measure Abbey Road and the
  greenscreen scenes before / after.

## 6. Not done
* Within You s70 / s80 backdrop colours (r14 open item 8): not researched (time). Re-measure after
  rules 1-2; psychedelic -> mandala_orange blends and the sticky T = 3 both change that section.
* bright.pp rendering in full (pixel-exact): the traces hold the render targets; not replayed.
