# gd08 PostProc (rev 20) effects: what the music-video venues need (Rock Band 2)

Research spec, 2026-12-27, revision 3 (rev 2: GPU traces of the three music-video venues; rev 3: GPU traces of video_02's tiger shots, see "What changed in revision 3"). It covers the full-screen post pass of a selected PostProc: colour transform, posterize, mirror, trails, "hall of time", distortion, noise and flicker. It is written for the music-video venues (world/video/video_01..04).

Sources:

- The game's PostProc save/load order and property names.
- The per-frame constant setup of the post pass.
- The post shader's permutations, from the disc's shader pack (`xbox_shaders`, family `postprocess`, 133 precompiled permutations).
- One Xenia GPU frame trace (normal venue, PostProc ProFilm_a): the colour matrix, noise and bloom constants the shader received.
- **Rev 2:** 31 single-frame Xenia GPU traces of the original in Quickplay (autoplay): video_02 (Today, 9 traces), video_04 (That's What You Get, 10), video_01 (So What'cha Want, 12). For each frame: the post permutation that ran (matched byte for byte against the disc's shader pack), its constants, the draw list before and after it with blend, depth and resolve state, and the vertex colours of the ScreenMask quads. Traces and frames: `~/gd-scratch/gd08/ppfx/v01`, `v02`, `v04`. Tools: `ppfx/match2.py` (exact permutation match + constants), `ppfx/scn2.py` (draw list with depth/blend/resolve state), `ppfx/xtrvb.py` (vertex buffers of chosen draws), `ppfx/pa.py` (PropAnim key decoder).
- The round-5 captures in `~/gd-scratch/gd08/xref/round5/video_0N_run1/`.

Confidence tags: **[C]** confirmed from the original's code or shader, or measured in a trace. **[I]** inferred from the data and captures. **[OPEN]** not settled; how to settle it is given.

### What changed in revision 2 (read this first)

1. **Posterize by vector length is confirmed** in the shader that actually ran in video_02 (§2.2). The builder's per-channel {0, 0.5, 1} fit is not the rule. The flat video_02 colours come from three other things the port is missing or has in the wrong place (§5): an additive green ScreenMask in the scene, the mask draw order, and the vignette drawn **after** the post pass.
2. **ScreenMasks and the shot's post-proc overrides (§4, rewritten):** the overlay masks listed in a shot's postproc_overrides (video_02: overlay01.mask = multiply vignette, overlay_film_grain.mask = subtract dust) are drawn **twice**: once in the world draw (before the post pass) and again on top of the post output, every displayed frame, before the track and HUD. The port currently drops them from the world list. Mat-less ScreenMasks are flat vertex-coloured quads with normal alpha blend and no depth write.
3. **video_01 (§7.2) is solved:** the song's VENUE track has `[verse]` at 0.00 s. verse.trig plays verse_chorus.anim at frame 0, which sets musicvideo1_standard's contrast to 0 and saturation to 0. Setting a property rebuilds the matrix from all the parameters, so it becomes identity for the whole song (chorus.trig's anim entries have empty names and do nothing). The trace shows exactly that: identity × the flicker factor. **The port's hard-coded exception goes.** The general rule is "a PropAnim key on a PostProc colour parameter rebuilds the matrix" (§3).
4. **The hall-of-time mask is the scene's depth buffer (§2.5, §7.1 solved).** It uses reversed depth, cleared to 0 (far), so "subject" means a depth-writing draw covered the pixel. ScreenMasks and z-mode 0/2 materials never write depth, so they count as empty. **Noise is applied after the hall-of-time choice**, to trail pixels too, and before the colour transform (the old order was wrong).
5. **video_04's band colours (§2.5):** hall_of_time_color is keyed by kick.trig / snare.trig (kick_anim, snare_anim: a 3-frame flash to blue / red / orange, then back) and by post_proc_color_switches.anim. verse_chorus.anim, fired on `[chorus]`, rebuilds saturation and turns on rate and mirror for several looks. That is where the red/blue alternation comes from. The stored contrast-25 matrices on the disc are **1.2256 / -0.0736**, not 1.33 / -0.165 (§3).
6. **The venue picture runs at its own rate (§2.1, §7.3):** the 3D scene and the post pass are rendered only on some displayed frames. Every displayed frame copies the last post output to the back buffer, then draws the post-proc overrides, the track and the HUD [C for the structure, I for the rate].
7. A per-PostProc table of the constants measured in the traces is in §8.

### What changed in revision 3 (video_02 tiger shots; read this first)

Sources: 31 single-frame GPU traces of the original playing We Got the Beat in video_02 (Quickplay, guitar Expert, autoplay). 15 of them caught a post frame: 3 ran the tiger look's permutation (hall of time MIX + posterize + noise + colour transform), 12 ran musicvideo2_standard's (posterize + noise + colour transform). A 15 Hz recording of the same song (0..115 s from the difficulty screen) and the round-5 Today captures were used for the colours and the shot counts. Files: `~/gd-scratch/gd08/cam/v02t/` (traces 25927, 29678, 30609 = tiger; 26627 = standard), `~/gd-scratch/gd08/cam/wgtb1.npz` (frames, 320x180, 15 Hz), `~/gd-scratch/gd08/cam/ps_600006.txt` (the tiger permutation, disassembled).

1. **In a hall-of-time permutation, posterize runs AFTER the hall-of-time choice [C, traced].** It works on the picked value, so trail pixels are quantised again on every step, just like they get the noise and the colour transform again. The order is: hall-of-time choice, then posterize, then noise, then colour transform (§2, §2.5). Rev 2 had posterize before hall of time, on the scene colour only. That is right for the trails permutations (posterize, noise, transform, then the trail choice), but wrong for hall of time.
2. **That is the whole tiger difference.** The constants the original uploads for the tiger look are exactly the stored ones: rate 10, mix 0.2, colour (1.0, 0.706, 0.078), posterize (2, 0, 0, 2), noise (10, 10, 1.3591, 0.6), the musicvideo2_standard diagonal matrix. The mask is the same depth test as rev 2. With posterize after the choice:
   - A trail pixel whose length is below 0.5 becomes black, then the matrix turns black into **(0, 0, 54)** (navy). A length from 0.5 up to 1 is cut to 0.5.
   - That makes a **dark trap**: from length 0.5 the next lerp toward orange stays below length 1, so it is cut to 0.5 again. It settles on dark slate **(61, 66, 109)** or navy (0, 0, 54) (8-bit, before the vignette) and never leaves.
   - Bright pixels (length >= 1 after the lerp) are not quantised. Without noise they would settle on a light grey-pink, (208, 155, 146).
   - But the noise overlay (0.6) changes every frame and darkens most values. As soon as it pushes a pixel below length 1, the pixel falls into the trap.
   - [I: simulation; the noise overlay was modelled as the product of two uniform samples x top 1.3591, mixed at 0.6.] Simulated with posterize + noise in the loop, 86..100 % of pixels are dark within 12 steps, whether they start yellow, cyan or green. With posterize outside the loop (rev 2), the same simulation gives a grey-purple, mean (80..153, 81..85, 112). That is the port's result.
   - The zoom is x2 per step, so the screen is all trail within about 4 post frames.
   - Measured in the original, centre top of the tiger shots, after the vignette: **(46, 50, 89)** (Today, 6 frames) and (40, 53, 86) (We Got the Beat). That is slate x vignette ~0.78. The edges are darker teal, (14..19, 50..63, 55..68): green silhouette copies on their way to slate, x vignette ~0.6.
3. **How often the original shows the tiger look [C, measured]:**
   - Today (round-5 run, 1 s steps, song 0..74 s): 4 tiger shots, at about 5, 24..26, 35..37 and 45..47 s, holding for 1..3 s each. About 12 % of the frames.
   - We Got the Beat: 3 of the 15 traced post frames (20 %).
   - In the original the tiger look is dark slate / navy with green-teal silhouette copies. It does not add a large saturated-blue area. The saturated blue in the original's video_02 comes from other shots (chorus looks).
   - So the port's 21.9 % blue (original 2.6 %) should mostly go away with the order fix. Re-measure before you also change shot frequencies.

---

## 1. Record layout (rev 20) and field names

The record order is as stored. The names are the game's property names.

| # | field | type | notes |
|---|---|---|---|
| 1 | bloom_color + bloom_alpha | 4 floats | rgb + alpha |
| 2 | bloom_size | float | |
| 3 | bloom_intensity | float | |
| 4 | bloom_threshold | float | |
| 5 | luminance_map | string | |
| 6 | ColorXfm block | u32 version 0, then 12 floats, then hue, saturation, lightness, contrast, brightness, then 4 colours (in_lo, in_hi, out_lo, out_hi; rgba each) | the 12 floats are the stored matrix: 3 rows of 3, then the 3-value offset (see §3) |
| 7 | flicker intensity | 2 floats | min, max |
| 8 | flicker secs_range | 2 floats | min, max |
| 9 | noise_base_scale | 2 floats | |
| 10 | noise top scale | float | |
| 11 | noise_intensity | float | |
| 12 | noise_stationary | byte | |
| 13 | noise_map | string | |
| 14 | trail threshold | float | |
| 15 | trail duration | float | seconds |
| 16 | emulate_fps | float | |
| 17 | num_levels | float | posterize |
| 18 | min_intensity | float | posterize |
| 19 | mirror | float | |
| 20 | **distortion_scale** | float | |
| 21 | **hall_of_time_rate** | float | |
| 22 | **hall_of_time_color** | 4 floats | rgba; the alpha is not used by the shader |
| 23 | **hall_of_time_mix** | float | |
| 24 | **hall_of_time_solid** | byte | bool |

**[C]** The port's 7 unnamed rev-20 tail floats and the byte are fields 20 to 24, in that order: distortion_scale, rate, color r g b a, mix, then solid as the byte. There is no kaleidoscope field in RB2. "mirror" (field 19) is the only mirror/kaleidoscope control.

---

## 2. The post pass: features, when each one is on, and pass order

All features run in **one full-screen pixel pass** (one shader permutation per combination of features). The pass reads the scene colour target. The track, HUD and UI are drawn after it and are not affected.

**When each feature is on [C]:**

| feature | on when |
|---|---|
| colour transform | any of hue, saturation, lightness, contrast, brightness is not 0, **or** the levels are not the default (in_lo 0, in_hi 1, out_lo 0, out_hi 1). The levels are compared after quantising to 8 bits per channel (value x 255). |
| posterize | num_levels x min_intensity >= 1 |
| mirror | mirror > 0. Mode A when mirror > 0.5, mode B when 0 < mirror <= 0.5. |
| trails | trail threshold < 1 **and** trail duration > 0 |
| hall of time | hall_of_time_rate != 0. Mode MIX when solid = 0, mode SOLID when solid = 1. |
| noise | noise intensity term is non-zero (the existing port rule is fine) |
| bloom, depth of field, fog | as already implemented |
| distortion | distortion_scale > 0 **and** a distortion source is active. The sources are runtime shock-wave quads from flash pots and pyro; see §2.7. |

Mirror modes A and B, trails and hall-of-time MIX/SOLID are separate shader permutations. Hall of time and trails never appear together in the shader pack. In the data, no PostProc with a non-zero rate has trails on.

**Pixel pass order [C], from the shader microcode:**

1. **Mirror** the sampling coordinate (§2.3). Everything below samples at the mirrored coordinate: the scene, the noise map and the previous frame.
2. Sample the scene colour (`c`).
3. **Depth of field** and **bloom** add-in (existing port behaviour).
4. **Posterize** (§2.2), here only when hall of time is off. **[C rev 3, traced]** With hall of time on, posterize runs after step 5, on the picked value.
5. **Trails** (§2.4) or **hall of time** (§2.5): they take the previous output frame.
   - Trails compare against the colour **after** the colour transform. Posterize, noise and transform run on the scene colour first (step 4 above, traced in the trails + posterize permutation rev 3).
   - **[C rev 2, traced]** Hall of time picks per pixel between the new scene pixel and the trail. **[C rev 3]** Posterize, then noise (step 6), then the colour transform (step 7) run on the picked value. Trail pixels are quantised, grained and transformed again on every step.
6. **Noise / film grain** (existing port behaviour: an overlay blend of the colour with the product of two noise-map samples, mixed by noise_intensity; measured in all three traced permutations).
7. **Colour transform** (§3), the last step: `out.rgb = M x rgb + offset`.
8. Output alpha: used only by trails and hall of time, as the next frame's history mask.

Without trails or hall of time, the order is posterize, then noise, then colour transform [C rev 2, traced in video_02]. The port already does that.

**Rev 2 correction:** in rev 1, noise came before hall of time. The traced hall-of-time permutation (New_hall_of_white) runs: hall-of-time choice, then noise, then the colour transform. Trails were not traced; keep their position as in rev 1.

### 2.0 Where the post pass sits in a displayed frame [C rev 2, traced]

These are three separate GPU passes. They do not all run on every displayed frame:

1. **Scene frame:** the world is drawn into a 1280x720 colour + depth target. The world includes every showing ScreenMask, in draw order. Then the depth is resolved to a texture (the hall-of-time / depth-of-field depth, §2.5), and the colour to the "scene" texture.
2. **Post frame:** one full-screen draw of the selected post permutation. It reads the scene texture, plus the previous post output for trails and hall of time. Its result is resolved to the "previous frame" texture, which is both the history and the picture shown.
3. **Every displayed frame:**
   - copy the previous-frame texture to the back buffer (a plain texture copy, no maths);
   - draw the current shot's **postproc_overrides** objects (§4);
   - draw the track and the HUD.

So the post-proc overrides and the HUD refresh every displayed frame, but the venue picture refreshes only when steps 1 and 2 run (§2.1).

### 2.1 Frame time `dt` [C]

A PostProc keeps its own clock. `dt` = real seconds since this PostProc last updated, clamped to 0..1. The trail fade and the flicker use it. **Hall of time does NOT use `dt`**: it steps once per post-processed frame (§2.5).

**Rev 2:** "post-processed frame" means a frame on which the post pass actually runs (§2.0), not every displayed frame.

- In video_02 (emulate_fps 24 on every look): of 9 traces, each about two displayed frames long, the scene pass ran in 2 and the post pass in 1. The other displayed frames only re-showed the stored picture.
- In video_01 (emulate_fps 24): the post pass ran in 7 of 12 traces.

Xenia ran below full speed, so the exact rate cannot be read from these numbers. [I] The venue picture, and with it the hall-of-time and trail history steps, advances at emulate_fps (24 or 30). The HUD and the post-proc overrides do not. Implement it as: run scene + post only when the PostProc's emulate_fps clock ticks, and re-show the last post output in between.

### 2.2 Posterize [C, traced in video_02]

Posterize works on the **length of the RGB vector, not per channel**. Hue (the rgb direction) is always kept.

**Rev 2 trace:** this is the permutation that ran for musicvideo2_standard (posterize + noise + colour transform). Its constants:

- The posterize constant is (L, 0, 0, L x min_intensity), here (2, 0, 0, 2).
- The code computes the length, the unit direction and n = len x L.
- It sets a predicate when L x min_intensity > n (that is, len < min_intensity) and truncates n only under that predicate.
- Then rgb = direction x n / L.

The side question from rev 1 is closed: only pixels **below** min_intensity are quantised.

```
len  = sqrt(r*r + g*g + b*b)              (0 .. 1.732)
n    = len * L                            L = num_levels
if len < min_intensity:   n = floor(n)    (only values below min_intensity are quantised)
rgb' = (rgb / len) * (n / L)
```

- Pixels whose length is at or above min_intensity pass unchanged.
- A pixel with len 0 stays black.
- Example, video_02 standard (L 2, min 1): every pixel with length below 1 becomes black (len' 0) or half length (len' 0.5) **in its own hue**. Brighter pixels are untouched.
- The quantised length is floor (truncation), not rounding. There is no "+k".

The port posterizes each channel with `floor(c*L + k)/L`. That produces new hues: a blue-ish pixel whose red and green fall into different steps turns purple or magenta.

**Rev 2:** the per-channel "round up to {0, 0.5, 1}" fit to the original's flat backgrounds is a coincidence. It is the length rule plus the additive green mask and the post vignette (§5) that reproduces those backgrounds. Do not switch to per-channel.

### 2.3 Mirror [C]

The mirror is horizontal only, on the sampling u (0 = left, 1 = right). `m` = mirror.

- **Mode A (m > 0.5):** where u > m, sample u' = 2m - u. The right part shows the left part reflected about the vertical line at x = m.
  - m = 0.6: the right 40 % mirrors 0.2..0.6.
  - m = 1.0: nothing changes (video_03's musicvideo2_standard_blue).
- **Mode B (0 < m <= 0.5):** where u < m, sample u' = 2m - u. The left part shows the right part reflected about x = m.
  - m = 0.5: the left half mirrors the right half (a symmetric frame).
  - m = 0.2: the left 20 % mirrors 0.2..0.4.

Video PostProcs that set it:

- video_02: musicvideo2_mirror (0.60, A), musicvideo2_mirror_notrail (0.20, B)
- video_03: musicvideo2_standard_blue (1.00, A, no visible effect), musicvideo2_standard_trails (0.60, A), ProFilm_mirror_a01 (0.51, A)
- video_04: New_hall_of_time03, video_HALL_OF_TIME02, video_HALL_OF_TIME03 (all 0.50, B)

Shared fx: ProFilm_mirror_a (0.50, B).

### 2.4 Trails (trail threshold / duration) [C]

This is a brightness "max hold" with a linear fade. The history is the previous frame's **final** post output, at the same (mirrored) coordinate, not offset.

Per frame:

```
fade      = dt / duration                      (per second of real time)
p         = prev.rgb - fade                    (subtract from each channel)
pb        = (p.r + p.g + p.b) / 3
if pb <= threshold: pb = 0                     (too dark: no trail)
cur       = current pixel after posterize, noise and colour transform
cb        = (cur.r + cur.g + cur.b) / 3
if pb > cb:  out.rgb = p,   out.a = 1          (keep the fading trail)
else:        out.rgb = cur, out.a = 0
```

- A trail pixel is the old colour fading linearly to black. A white pixel takes `duration` seconds to reach black.
- Hue is kept while fading, so a coloured silhouette leaves coloured copies behind it as it moves.
- That is video_03's "RGB ghost copies to the side":
  - The posterized, saturated characters move, and each one leaves fading copies in its own primary.
  - When the camera or the character moves, the copies line up beside the figure.
  - The ghosts **are not drawn offset on purpose**: they are history.
- Video PostProcs with trails on:

| PostProc | threshold | duration (s) |
|---|---|---|
| video_02 musicvideo2_FX1, FX02 | 0.681 | 0.10 |
| video_02 musicvideo2_mirror | 0.0 | 1.0 |
| video_03 musicvideo2_standard_trails | 0.30 | 0.50 |
| video_03 musicvideo2_standard_trails01 | 0.10 | 0.40 |
| video_03 musicvideo2_standard_blue | 0.0 | 0.10 |

- Many PostProcs store threshold 0.001 with duration 0, or threshold 1. Those mean off.

### 2.5 Hall of time (hall_of_time_rate / _color / _mix / _solid) [C: shader math and mask source, traced in video_04 rev 2]

The history is the previous frame's final post output (rgb + alpha). It is sampled **zoomed in about the screen centre**, so every step pushes the old picture outward:

```
s   = 1 - 0.05 * rate
uvH = uv * s + 0.025 * rate          (equals 0.5 + (uv - 0.5) * s)
H   = previous output at uvH         (rgba)
C   = hall_of_time_color rgb         (shader alpha forced to 1)
```

Per rate, the history expands by 1/s per frame:

| rate | s | expansion per frame |
|---|---|---|
| 0.5 | 0.975 | +2.6 % |
| 2 | 0.90 | +11 % |
| 4 | 0.80 | +25 % |
| 8 | 0.60 | +67 % |
| 10 (video_02 tiger) | 0.50 | x2 |

**Mask [C rev 2]:** each pixel is "subject" or "empty". The test is on `d`, the scene pass's **depth buffer**, resolved to a 1280x720 24-bit depth texture. Depth of field uses the same texture. Subject when d > 0.01; empty when d <= 0.01.

- The scene uses **reversed depth**: the buffer is cleared to 0 (the far plane), and opaque draws test "greater" and write.
- So d > 0.01 means "a depth-writing draw covered this pixel", at any distance short of the far plane.
- **Writes depth:** in the traced video_04 scene, the characters, instruments and props: every lit standard-shader draw, z mode normal.
- **Never writes depth:** every ScreenMask (mat-less or not), and every material with z mode 0 (disabled) or 2 (transparent).
  - On the disc, video_04's overlay.mat, overlay01_subtract.mat, savior.mat and snow_vhold*.mat are z mode 2; stripes.mat and radial_wipetest.mat are z mode 0.
- The coloured / black backgrounds behind the bands are therefore always "empty":
  - ScreenMask fills;
  - the scene's clear colour, which was dark red (0.30, 0, 0) in the traced video_04 frame.
- Port rule: a pixel is subject only if a draw whose material writes depth (z mode 1, or a mat-less mesh's default material) covered it in this scene pass.
- [I] The "depth-writing white background mesh" seen in our video_04:
  - In the traced original frame, no full-screen or 4-vertex card wrote depth. The smallest depth-writing draw had 72 indices.
  - Candidates are video_04's rendered_screen_rec02.mesh / rendered_screen_rec03.mesh (mat '', 2 faces). On the disc they hang from Cam.cam, have showing 0, and are listed as BandCamShot **band targets** (teleported to a camera-relative xfm) in shots such as coop_b_c.
  - Check that our build does not show them, or draw them with a material, in shots where the original has nothing there. If the original draws them, they would be subject there too.
  - Settle it with a trace of a shot that lists them (coop_b_c uses video_security_stroby.pp).

**SOLID mode (solid = 1)**, used by most of video_04:

```
trail.rgb = lerp(C, H.rgb, H.a)       H.a = 1: keep the old trail; H.a = 0 (was subject): solid colour C
subject pixel: v = scene pixel, out.a = 0
empty pixel:   v = trail.rgb,   out.a = 1
v = posterize(v)                      (rev 3: only if the PostProc posterizes; no video_04 look does)
v = noise overlay(v)                  (rev 2: grain on trail pixels too, see §2 step 6)
out.rgb = colour transform(v)         (the alpha is unchanged)
```

- Last frame's subject area becomes a **solid C-coloured silhouette**, scaled up 1/s about the centre.
- The trail pixels of earlier frames are kept and scaled up again.
- The colour transform is applied again **every frame** to everything, trail pixels included. Each older band has had the transform applied one more time.
  - **Rev 2:** the stored matrix of every New_hall_of_* / video_HALL_OF_TIME* look except New_hall_of_timeblue is **gain 1.2256, offset -0.0736**, measured in the trace.
  - Its fixed point is 0.326: channels above 0.326 rise toward 1 each pass, channels below it fall toward 0.
  - New_hall_of_timeblue stores 1.33 / -0.165.
  - After `[chorus]`, verse_chorus.anim sets saturation on most of these looks, which rebuilds them to the formula (contrast 25 gives 1.3299 / -0.1649) (§3).
- That makes the **stepped bands**: concentric silhouettes, one per frame of age, each pushed further toward a primary, secondary, white or black than the one inside it.
- **[C rev 2] Colour per band:** hall_of_time_color itself changes over time, so consecutive bands get different starting colours. Keyed by PropAnims (§8.2):
  - **kick.trig** (kick_anim.anim) and **snare.trig** (snare_anim.anim) flash C for about 3 frames, then return to the base colour. For example, New_hall_of_white: kick to (0.19, 0.25, 1.00), snare to (1.00, 0.19, 0.19), base (0.81, 0.83, 0.87). New_hall_of_white2: red (1, 0, 0) on both.
  - **post_proc_color_switches.anim**, started by game_start.trig, cycles C for New_hall_of_time, New_hall_of_time2, video_security_blink, video_security01 and video_security_stroby over 30 frames.
  - The red / blue / orange alternation in the original's bands is these flashes, frozen into the trail at the frames when they happened.
- With fast rates (4..8), 4..8 bands are visible before they leave the screen.
- hall_of_time_mix is uploaded but **not used** in SOLID mode.

**MIX mode (solid = 0)**, used by video_HALL_OF_TIME, _02, _03, video_security02 and video_02's musicvideo2_standard_tiger:

```
trail.rgba = lerp(H.rgba, (C, 1), mix)    (the zoomed old frame, faded toward C by mix each step)
subject pixel: v = scene pixel, out.a = 1
empty pixel:   v = trail.rgb, out.a = trail.a
v = posterize(v)                          [C rev 3, traced in video_02 tiger: by length, §2.2, on the picked value]
v = noise overlay(v)                      [C rev 3, traced]
out.rgb = colour transform(v)
```

- **[C rev 3] video_02 tiger (rate 10, mix 0.2, orange, posterize L 2 / min 1, musicvideo2_standard matrix):** per empty pixel and post frame, `x = lerp(x, C, 0.2)` (zoomed x2), then posterize by length, then noise, then the matrix, clamped to 8 bits.
  - Start dark (length after the lerp < 0.5): black, then the matrix gives (0, 0, 54). It stays there.
  - Start at a length between 0.5 and 1 (grey, the green silhouette): it settles on about (61, 66, 109) within 5..10 steps. The silhouette path is (0, 123, 54), (11, 119, 56), (31, 105, 85), (42, 92, 98) ...
  - Start bright (the yellow or cyan fills, length > 1): without noise it heads for (208, 155, 146). The per-frame noise drops it below length 1 within a few steps, and from there it joins the dark trap above.
  - The post vignette (overlay01, after the post) then gives the original's (46, 50, 89) at the centre top and dark teal / navy at the edges.
  - With posterize outside the loop there is no trap. The trail stays a grey-purple / grey-pink, which the original never shows.

- The old picture (subject and all) zooms outward. Each step it moves a fraction `mix` toward C, and the transform is applied again.
- The result is a smeared tunnel of tinted copies rather than hard bands.
- mix = 0 (video_security02): the zoomed copies keep their colour and pick up only the repeated transform.

**Step rate:** one step per frame on which the post pass runs (§2.0, §2.1). The rate is not scaled by time. [I] That is the emulate_fps cadence (30 on all of video_04's hall-of-time looks); see §7.3.

**Traced constants (New_hall_of_white, video_04):**

- c115 = (rate 2, mix 0.4), c116 = (0.8118, 0.8275, 0.8706, 1).
- Shader literals: 0.05 and 0.025 (zoom), 0.99 (the mask test is written as "1 - d >= 0.99").
- The shader writes alpha = 1 for empty pixels and alpha = 0 for subject pixels (SOLID).

**Data (rate / colour / mix / solid):**

| PostProc | rate | colour | mix | solid |
|---|---|---|---|---|
| New_hall_of_time | 4 | (0.20, 1.00, 0.31) | 0.4 | yes |
| New_hall_of_time03 | 2 | (0.50, 0.50, 1.00) | 0.4 | yes, mirror 0.5 |
| New_hall_of_time2 | 2 | (0.72, 0.48, 0.49) | 0.4 | yes |
| New_hall_of_timeblue | 0.5 | (0.52, 0.55, 0.65) | 0.4 | yes |
| New_hall_of_white, _white2, _white_stripes | 2 | (0.81, 0.83, 0.87) | 0.4 | yes |
| video_HALL_OF_TIME | 5 | (0.78, 0.57, 0.71) | 0.4 | no |
| video_HALL_OF_TIME02 | 0.5 | (0.57, 0.38, 0.52) | 0.26 | no, mirror 0.5 |
| video_HALL_OF_TIME03 | 8 | (0.69, 0.77, 0.71) | 0.35 | no, mirror 0.5 |
| video_security01 | 2.1 | (0.89, 0.75, 0.51) | 0.1 | yes |
| video_security02 | 5 | (0.74, 0.67, 0.76) | 0.0 | no |
| video_security_blink | 1 | (0.42, 1.00, 0.51) | 0.1 | yes |
| video_security_stroby | 2.1 | (0.45, 0.27, 0.27) | 0.1 | yes |
| video_02 musicvideo2_standard_tiger | 10 | (1.00, 0.71, 0.08) | 0.2 | no |

- All of the above are video_04 except the last row.
- video_02 musicvideo2_standard stores the same orange colour with rate 0, which is **off**.
- All other video PostProcs have rate 0.

### 2.6 Flicker [C]

The flicker scales only the **3x3 part** of the colour transform by a factor `f`. The offset is not scaled.

It is active when secs_range.min > 0, secs_range.max > 0 and intensity.max > 0. Then:

- Every random interval T (uniform in secs_range), pick a new random target v1 (uniform in the intensity range). The old target becomes v0.
- Within the interval, with t = elapsed / T:

```
e = t*t*(3 - 2t)
f = 1 - (v0 + (v1 - v0) * e)
```

- Otherwise f = 1.
- For example, intensity 0..0.1 gives f between 0.9 and 1.

### 2.7 distortion_scale [C, partly]

The distortion is a screen-space refraction from runtime "ripple" sources: expanding ring quads emitted by pyro and flash pots, drawn into a small offset target. distortion_scale is the offset strength in pixels, applied only when it is >= 1. None of the video venues has a ripple source in the captures. Values of 10/11/45/50 there therefore have **no visible effect**. Builders can ignore distortion for the music-video venues.

---

## 3. Colour transform: the true rule

**[C] The shader uses the stored 3x4 matrix exactly as stored** (times the flicker factor on the 3x3 part), whenever the transform is on (§2). The game does **not** rebuild the matrix from hue, saturation, lightness, contrast, brightness and levels at load time.

- It rebuilds the matrix only when one of those properties is changed through the property system: editor, script `set`, the PostProc blend, **or a PropAnim key** (rev 2, see below).
- The GPU traces confirm it:
  - ProFilm_a: the colour constants were exactly the stored rows (0.9333 0.0333 0.0333 / ...).
  - video_02 musicvideo2_standard: the stored diagonal (1.0574, 0.9827, 0.7671) with offsets (-0.0874, -0.0107, 0.2111).
  - video_04 New_hall_of_white: the stored 1.2256 / -0.0736. The formula for its contrast 25 would give 1.33 / -0.165, so the stored matrices on the disc are stale relative to their own parameters. Use the stored one until something sets a property.

**[C rev 2] PropAnim keys on PostProc colour parameters rebuild the matrix.** A venue PropAnim that keys hue, saturation, lightness, contrast, brightness or a levels colour of a PostProc sets that property. The whole matrix is then rebuilt from all current parameters with the formula below, and that rebuilt matrix stays until the next set. This is what happens in the venues:

- **video_01:**
  - The song's VENUE track has `[verse]` at 0.00 s (So What'cha Want; more `[verse]` at 64.97 and 137.93 s, `[chorus]` at 42.33, 109.87 and 182.85 s).
  - verse.trig (event verse) plays verse_chorus.anim at frame 0: musicvideo1_standard contrast 0, saturation 0, and ScreenMask.mask showing 1. Frame 1 would be contrast 80, saturation -100, mask hidden.
  - With hue / lightness / brightness 0 and identity levels, the rebuilt matrix is **identity**. The trace shows identity x the flicker factor (diagonal 0.902 .. 0.983, offset 0) on every traced frame, with the noise constants of musicvideo1_standard (base 15 x 10, intensity 0.3).
  - chorus.trig (event chorus) has two anim entries with **empty names** on the disc, so it changes nothing. The grey high-contrast look of frame 1 never shows.
  - **Remove the video_01 exception**, and implement the general rule.
- **video_04:** chorus.trig plays verse_chorus.anim at frame 1 (start = end = 1). That sets:
  - saturation 0 on New_hall_of_time, _time2, _time03, _timeblue, video_HALL_OF_TIME, _02, _03, video_security_blink;
  - saturation 20 on video_security02;
  - contrast -50 and saturation 100 on video_security01;
  - hall_of_time_rate 5 / 8 / 5 / 2.1 on video_HALL_OF_TIME / _03, video_security02, video_security01;
  - mirror 0.5 on video_HALL_OF_TIME02 / _03.
  - verse.trig does not include verse_chorus.anim. Before the first `[chorus]` these looks use their stored data; after it, the rebuilt matrices (for example contrast 25 with saturation 0 gives 1.3299 / -0.1649).
- **video_02:** Screenmask_FX.anim keys the **Environ** pink_yellow_blink.env levels (in_lo .. out_hi). That is a material-side colour adjust (`gColorXfmEnv`), not the PostProc.

**How the stored matrix relates to the parameters [C].** When it is rebuilt, the matrix starts as identity and is multiplied by each step in this order:

1. **Hue** h (degrees): a hue rotation that mixes the channels cyclically. It is built piecewise in 120-degree segments with sine and cosine of (h / 120 x 90 degrees). The existing port formula can stay; hue is 0 on every video PostProc except FX1/FX02 (-0.72).
2. **Saturation** s = saturation / 100: the factor is k = 1 + (2/3)s if s <= 0, else k = 1 + s. The diagonal is k and the off-diagonals are (1 - k)/2. At s = -100 every entry is 1/3 (grey).
3. **Lightness** l = lightness / 100: if l < 0, scale by 1 + l with offset 0. Else scale by 1 - l with offset l.
4. **Contrast** c = contrast / 100: the gain is g = 1 + 0.99213c if c <= 0, else g = 1 / (1 - 0.9921875c). The offset is (1 - g)/2.
5. **Brightness** b: offset = b / 200.
6. **Levels**, per channel: gain = (out_hi - out_lo)/(in_hi - in_lo), or 0 if the input span is 0. Offset = out_lo - in_lo x gain.

The stored matrices on the disc match this formula. For example, musicvideo1_standard (sat -100, contrast 80) gives g = 4.848 and every entry 4.848/3 = 1.616, with offset -1.924. That is exactly what is stored.

**Matrix orientation [C, the port already does this].** The 9 stored floats are by input channel (row vector x matrix). The shader takes rows per output channel, so the stored 3x3 is transposed for the shader. fail_snow's capture confirms it.

**The video_01 contradiction: SOLVED in rev 2.** The stored grey gain-4.85 matrix of musicvideo1_standard is replaced at song time 0 by the identity matrix that verse_chorus.anim's frame 0 rebuilds (see above).

- The transform stays "on", so the flicker still scales it: diagonal 0.90..1.0, which is the slight brightness flicker.
- **Remove the port's exception** (and any "|contrast| > 75" rule). Replace it with the general rule: PropAnim keys set PostProc properties, which rebuild the matrix.
- If PropAnims on PostProcs are not implemented yet, the exact equivalent for video_01 is "musicvideo1_standard: matrix = identity from song start". The transform stays on, so the flicker applies.

---

## 4. ScreenMask (.mask) and overlays [C rev 2, traced in video_02 and video_04]

**In the world draw.** A ScreenMask is a full-screen quad (screen-pixel positions, z = 1) drawn as an ordinary Draw object at its place in the world's draw order. It goes into the scene colour target **before the post pass**, in the same display-referred 0..1 space as everything else.

- The posterize, the noise, the trails / hall of time and the colour transform then run over it.
- It never writes depth, so under hall of time its pixels are "empty" (§2.5).

**Quad colour = mask colour x material colour, as a vertex colour.** For example, transitions_fake.mask (1, 1, 1, 1) x transitions_fake.mat (0, 1, 0, 0.8) was drawn with the vertex colour (0, 1, 0, 0.8).

**Blend, by the material's blend field (traced render states):**

| Mat blend | GPU blend | effect |
|---|---|---|
| no material (mat '') | src x src.a + dst x (1 - src.a), no texture | flat colour fill; opaque when alpha is 1 |
| 1 (src) | replace | |
| 4 (src-alpha add) | dst + src x src.a | |
| 5 (subtract) | dst - src (one, one, reverse subtract) | |
| 6 (multiply) | dst x src | |

**The shot's postproc_overrides are drawn a second time, after the post pass.** These are the objects named in CamShot rev 36's postproc_overrides list, for example video_02's shots: overlay01.mask, overlay_film_grain.mask. On every displayed frame, right after the post output is copied to the back buffer and before the track and HUD (§2.0), they are drawn again with the same quad, colour and blend.

- They are **also** still drawn in the world draw. The trace shows the same vertex data and blend in the scene pass: overlay01 as the first scene draw, the film grain as the last but one.
- The port currently takes them **out** of the world list (agents/CHANGES.md C19). Put them back in the world list as well.

**video_02 masks as the traced frames drew them** (vertex colours read from the vertex buffers):

| draw position | object | colour (r, g, b, a) | blend |
|---|---|---|---|
| scene, 1st | overlay01.mask (glow_overlay_screen_rec.mat, whiteroom_screenrec.tex) | (1, 1, 1, 1) | multiply (no effect: nothing is drawn yet) |
| scene, 2nd | ScreenMask_Pink_FX.mask (no mat) | (0.600, 0, 0.298, 1) | normal alpha (opaque) |
| scene, 3rd | screenmask_FX02.mask (no mat) | (0.976, 0.855, 0, 1) | normal alpha (opaque; covers the pink) |
| scene, 4th | screenmask_FX1.mask (no mat) | (0.980, 0.855, 0, 1) | normal alpha (opaque) |
| scene | band silhouettes, characters, particles | | |
| scene, last but one | overlay_film_grain.mask (film_grain_matanim.mat, film_dust / film_dust_2.tex, scrolled quad y -2293 .. 4907 px) | (0.82, 0.19, 0.55) / (0.37, 0.08, 0.24) / (0.20, 0.04, 0.13), animated by film_grain_recanim.anim | subtract |
| scene, last | transitions_fake.mask (transitions_fake.mat, no texture) | (0, 1, 0, 0.8) | src-alpha add: **+0.8 green on every pixel** |
| after post | overlay01.mask | (1, 1, 1, 1) | multiply: **the vignette** (whiteroom_screenrec: 0.99 at the centre, 0.61 mid-left edge, 0.49 in the corners, 0.78 mean) |
| after post | overlay_film_grain.mask | as above | subtract (dust specks only: the dust texture is about 0.1 % lit) |

- The 0% magenta of the original's video_02 comes from the mask order plus the green add. ScreenMask_Pink_FX is drawn first, so the opaque FX02 / FX1 fills cover it (directory order: Pink_FX is earlier than FX02 and FX1). FX02's own pink half (0.6, 0, 0.3) is turned grey-green by the +0.8 green (§8.2).
- video_04 has the same structure: overlay.mask (overlay.mat, multiply (0.93, 0.38, 0.38) x whiteroom_screenrec) and overlay01.mask (overlay01_subtract.mat, subtract (0, 0.10, 0.52) x whiteroom_screenrec_subtract) are in the shots' postproc_overrides and in the scene.

---

## 5. video_02: what decides the colour pairings [C rev 2]

In the traced shots the pipeline is:

1. **Scene:**
   - mask fills in draw order (the last opaque fill wins, here yellow (0.98, 0.855, 0));
   - the band silhouettes and characters;
   - the film-grain subtract;
   - **+0.8 green** from transitions_fake.mask, on every pixel.
2. **Post (musicvideo2_standard):** posterize by length (L 2, min 1), then noise overlay (0.6), then the stored matrix (diagonal 1.0574 / 0.9827 / 0.7671, offset -0.0874 / -0.0107 / 0.2111).
3. **After the post:** multiply by the whiteroom_screenrec vignette (overlay01), then the dust subtract.

That reproduces the original's flat colours with one vignette value (about 0.69..0.71 at the measured spots):

| original pixel | scene value before the post | after posterize | after the matrix | x vignette 0.70 |
|---|---|---|---|---|
| yellow (171, 176, 35) | yellow fill + green: (0.98, 1, 0), length 1.40 | unchanged (length >= 1) | (242, 248, 54) | (170, 174, 38) |
| cyan (0, 176, 176) | screenmask_FX1 in the second half of its Screenmask_FX.anim cycle, (0, 0.68, 1) (or ScreenMask_blue (0, 0.675, 0.996)), + green: (0, 1, 1), length 1.41 | unchanged | (0, 248, 249) | (0, 174, 174) |
| dark green (0, 85, 35) | black (silhouette) + green: (0, 0.8, 0), length 0.8 | floor(1.6) / 2: length 0.5, so (0, 0.5, 0) | (0, 123, 54) | (0, 86, 38) |

So the port needs:

- posterize by length (done in e41f8977; keep it);
- **transitions_fake.mask** drawn in the scene (showing 1 on the disc; mat blend 4, colour (0, 1, 0, 0.8));
- the **ScreenMask draw order** of the directory: Pink_FX, then FX02 / FX1;
- overlay01 / film grain drawn **after** the post **and** in the scene.

That accounts for the 1.6 % vs 33.7 % green and the magenta gap: our magenta is Pink_FX left visible with no green added.

The shot's PostProcs, for reference:

- **musicvideo2_standard**: posterize L 2 / min 1, noise 0.6 (noise_mono, 10 x 10), stored diagonal matrix as above. It stores hall_of_time_rate 0, so hall of time is off.
  - The trace still uploads stale hall-of-time constants (10, 0.2) / (1, 0.706, 0.078). They are left over from musicvideo2_standard_tiger and unused by this permutation.
- **musicvideo2_standard_tiger**: the same, plus a MIX-mode hall of time (rate 10, orange, mix 0.2). **[C rev 3]** Its permutation posterizes after the hall-of-time choice. The empty area therefore goes dark slate / navy, not grey-purple (§2.5, "What changed in revision 3"). The shots that select it are on screen about 12..20 % of the time in the original.
  - Correction to rev 2: the (10, 0.2) constants are uploaded only while the selected PostProc's rate is not 0. In the musicvideo2_standard frames they are left over from the last tiger shot. That is still "unused".
- **FX1 / FX02**: trails 0.681 / 0.1 s; FX1 noise 0.3, FX02 noise 1.0.
- **musicvideo2_mirror** (L 5, mirror 0.6, trails 0 / 1 s) and **musicvideo2_mirror_notrail** (L 2, mirror 0.2).
- **musicvideo2_static** (no posterize, noise 1.0).

A frame of the original with a maroon / pink background was also captured (`ppfx/v02_u1.png`, posterize permutation, same constants). In that shot the opaque yellow fills and the green add are evidently hidden: shot show/hide lists and transitions.anim. Magenta is therefore possible in the original; it depends on which masks a shot shows.

---

## 6. video_01: the line-art outline on the band

No PostProc feature draws outlines:

- The post pass has no edge detection.
- No video_01 PostProc has posterize, trails or hall of time.
- The original's video_01 frames (round 5) show **no** line-art outline on the band: a normally shaded, coloured band in a grey studio, with grain and depth of field.

If the port draws an outline in video_01, it most likely comes from the musicvideo1_standard grey gain of 4.85 applied to the band. That is the threshold look of GAP-031: the dark rims of shaded geometry turn black and read as ink lines. **Rev 2:** the original never shows that matrix, because `[verse]` at 0.00 s rebuilds it to identity (§3).

---

## 7. Open questions and how to settle them

### 7.1 What the hall-of-time mask's depth value is: SOLVED (rev 2)

The mask is the scene pass's depth buffer, resolved to a 24-bit depth texture: reversed depth, cleared to 0. Subject = d > 0.01 = covered by a depth-writing draw. ScreenMasks and z-mode 0/2 materials never write depth (§2.5).

Still open: whether rendered_screen_rec02/03.mesh are drawn in the shots that list them as band targets (§2.5, last bullet).

### 7.2 Why musicvideo1_standard's colour transform does not show in video_01: SOLVED (rev 2)

`[verse]` at 0.00 s, then verse.trig, then verse_chorus.anim frame 0 sets contrast 0 and saturation 0. The matrix is rebuilt to identity (traced: identity x flicker). chorus.trig's anims are empty (§3).

### 7.3 emulate_fps (partly settled in rev 2)

The structure is traced (§2.0): scene, post and display copy are separate, and the post-proc overrides and HUD are drawn every displayed frame. The exact rate is not settled, because Xenia ran slow. [I] The scene + post refresh at emulate_fps (24 or 30), and the trail / hall-of-time history steps with it.

To settle it: trace a run of consecutive frames (`trace_gpu_frames = "N,N+1,...,N+11"`) and count the post passes against the guest's frame clock.

### 7.4 Bit-exact clamp behaviour

Values are clamped between steps (render-target format). The history target is 8-bit per channel: the "previous frame" texture is 1280x720 8:8:8:8 in the traces. Repeated transforms therefore saturate cleanly at 0 and 1, and that is what makes the bands flat.

---

## 8. Measured constants per PostProc (rev 2 traces)

### 8.1 Post-pass constants as uploaded

The shader-side registers:

- poster = (L, 0, 0, L x min_intensity)
- matrix rows = the 3x4 colour transform, one row per output channel, in the shader orientation
- noise = (base scale u, base scale v, top scale, intensity)
- hot = (rate, mix)
- hotC = hall_of_time_color

| venue / PostProc | features in the permutation that ran | poster | matrix rows (gain, offset) | noise | hot / hotC |
|---|---|---|---|---|---|
| video_02 musicvideo2_standard | posterize, noise, colour transform | (2, 0, 0, 2) | r 1.0574 / -0.0874, g 0.9827 / -0.0107, b 0.7671 / +0.2111 (diagonal) | (10, 10, 1.3591, 0.6) | stale, unused |
| video_02 musicvideo2_standard_tiger (rev 3) | hall of time MIX, then posterize, noise, colour transform | (2, 0, 0, 2) | as musicvideo2_standard | (10, 10, 1.3591, 0.6) | (10, 0.2) / (1.0, 0.7059, 0.0784) |
| video_04 New_hall_of_white | hall of time SOLID, noise, colour transform | (0, 0, 0, 0) | 1.2256 / -0.0736 on all three (diagonal) | (15, 15, 1.3591, 1.0) | (2, 0.4) / (0.8118, 0.8275, 0.8706) |
| video_01 musicvideo1_standard (after `[verse]`) | noise, colour transform (+ depth of field) | (0, 0, 0, 0) | identity x flicker f; f seen 0.902, 0.923, 0.945, 0.955, 0.977, 0.983; offset 0 | (15, 10, 1.3591, 0.3) | stale, unused |
| arena (rev 1) ProFilm_a | as rev 1 | | stored rows 0.9333 / 0.0333 ... | | |

Every displayed frame also has the plain copy of the post output (no constants used).

Stored matrices of video_04, from the disc (the trace matched the first row):

- 1.2256 / -0.0736: New_hall_of_time, _time03, _time2, _white, _white2, _white_stripes, video_HALL_OF_TIME, _02, _03
- 1.3299 / -0.1649: New_hall_of_timeblue
- 1.0079 diagonal, -0.2520 off-diagonal, +0.2480 offset: video_security01
- 1.1283 / -0.0940 / +0.0691: video_security02
- identity: video_security_blink
- 2.0 / -0.5 / +0.5: video_security_stroby

### 8.2 Venue PropAnims that drive PostProc and mask properties (disc data)

Key frames are at 30 per second.

- **video_04 kick_anim.anim (kick.trig, event kick_drum)**, hall_of_time_color, 2-3 keys over 3 frames, then back to base:
  - video_security_stroby: (0.82, 0, 0.02), then (0.43, 0.26, 0.26)
  - New_hall_of_white: (0.19, 0.25, 1.00), then (0.81, 0.83, 0.87)
  - New_hall_of_white_stripes: (0, 0, 1), then base
  - New_hall_of_timeblue: (0.72, 0.33, 0.33), then (0.52, 0.55, 0.65)
  - New_hall_of_white2: (1, 0, 0), then base
- **video_04 snare_anim.anim (snare.trig)**, hall_of_time_color:
  - New_hall_of_white: (1, 0.19, 0.19), then base
  - New_hall_of_white_stripes: (1, 0.5, 0) for 2 frames, then base
  - New_hall_of_timeblue: (0.68, 0.71, 0.29), then base
  - New_hall_of_white2: (1, 0, 0), then base
  - snare.trig's event on the disc really is **kick_drum** (checked in the raw record), the same as kick.trig, so both flashes fire on kick-drum events. Whichever anim is applied last wins where both key the same look.
- **video_04 post_proc_color_switches.anim (game_start.trig)**, hall_of_time_color, frames 0..30:
  - New_hall_of_time: (0.50, 0.50, 1.00) @0, (0.51, 0.69, 0.53) @15..26, (0.20, 1.00, 0.31) @30
  - New_hall_of_time2: (0.51, 0.69, 0.53) @0, (0.50, 0.50, 1.00) @10, (1.00, 0.78, 0.39) @20..26, (0.72, 0.48, 0.49) @30
  - video_security_blink: (0.53, 0.89, 0.59) @0, (0.50, 0.50, 1.00) @14..26, (0.42, 1.00, 0.51) @30
  - video_security01: 8 keys, 0..30
  - video_security_stroby: (0.45, 0.27, 0.27)
  - It also keys New_hall_of_time's hall_of_time_solid.
- **video_04 kick_noise.anim:** video_security01 noise_intensity, hall_of_time_solid, noise_map, noise_base_scale.
- **video_04 verse_chorus.anim (chorus.trig, frame 1):** see §3.
- **video_01 verse_chorus.anim (verse.trig, frame 0):** musicvideo1_standard contrast 0, saturation 0; ScreenMask.mask showing 1 (§3).
- **video_02 Screenmask_FX.anim (game_start.trig):**
  - The keys switch at frame 240 of a 480-frame cycle.
  - screenmask_FX1 colour: yellow (0.98, 0.86, 0) .. (1, 0.87, 0) for frames 0..240, then cyan (0, 0.68, 1) for 240..480
  - screenmask_FX02 colour: yellow (0.98, 0.86, 0) for 0..240, then pink (0.6, 0, 0.3) for 240..480
  - ScreenMask_Pink_FX colour: (0.6, 0, 0.3) throughout
  - pink_yellow_blink.env levels in_lo / in_hi / out_lo / out_hi: (0.6, 0, 0.3) for 0..240, then (1, 0.87, 0) for 240..480
  - So when FX1 shows, the background alternates yellow / cyan each half cycle. When only FX02 shows, it alternates yellow / pink. In that pink half, +0.8 green turns (0.6, 0, 0.3) into (0.6, 0.8, 0.3), length 1.04, which is unposterized and graded to about (140, 198, 112) before the vignette: grey-green, not magenta.
