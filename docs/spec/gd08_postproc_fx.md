# gd08 PostProc (rev 20) effects: what the music-video venues need (Rock Band 2)

Research spec, 2026-12-27. It covers the full-screen post pass of a selected PostProc: colour transform, posterize, mirror, trails, "hall of time", distortion, noise and flicker. It is written for the music-video venues (world/video/video_01..04).

Sources:

- The game's PostProc save/load order and property names.
- The per-frame constant setup of the post pass.
- The post shader's permutations, from the disc's shader pack (`xbox_shaders`, family `postprocess`, 133 precompiled permutations).
- One Xenia GPU frame trace (normal venue, PostProc ProFilm_a): the colour matrix, noise and bloom constants the shader received.
- The round-5 captures in `~/gd-scratch/gd08/xref/round5/video_0N_run1/`.

Confidence tags: **[C]** confirmed from the original's code or shader, or measured in a trace. **[I]** inferred from the data and captures. **[OPEN]** not settled; how to settle it is given.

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
4. **Posterize** (§2.2).
5. **Noise / film grain** (existing port behaviour).
6. **Trails** (§2.4) or **hall of time** (§2.5): they take the previous output frame.
   - Trails compare against the colour **after** the colour transform.
   - Hall of time decides per pixel between the new scene pixel and the trail **before** the colour transform. The colour transform is then applied to **both**, trail pixels included.
7. **Colour transform** (§3), the last step: `out.rgb = M x rgb + offset`.
8. Output alpha: used only by trails and hall of time, as the next frame's history mask.

Without trails or hall of time, the order is posterize, then noise, then colour transform. The port already does that.

### 2.1 Frame time `dt` [C]

A PostProc keeps its own clock. `dt` = real seconds since this PostProc last updated, clamped to 0..1. The trail fade and the flicker use it. **Hall of time does NOT use `dt`**: it steps once per post-processed frame (§2.5).

### 2.2 Posterize [C]

Posterize works on the **length of the RGB vector, not per channel**. Hue (the rgb direction) is always kept.

```
len  = sqrt(r*r + g*g + b*b)              (0 .. 1.732)
n    = len * L                            L = num_levels
if len < min_intensity:   n = floor(n)    (only values below min_intensity are quantised)
rgb' = (rgb / len) * (n / L)
```

- Pixels whose length is at or above min_intensity pass unchanged.
- A pixel with len 0 stays black.
- [I] Which side gets quantised comes from reading a predicated floor in the microcode: quantise only when len < min_intensity. If the video_02 frames do not match after the fix, try the opposite side (quantise len >= min_intensity) before anything else.
- Example, video_02 standard (L 2, min 1): every pixel with length below 1 becomes black (len' 0) or half length (len' 0.5) **in its own hue**. Brighter pixels are untouched.

The port posterizes each channel with `floor(c*L + k)/L`. That produces new hues: a blue-ish pixel whose red and green fall into different steps turns purple or magenta. **That is the main cause of GAP-032** (video_02's purple and magenta floods, §5).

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

### 2.5 Hall of time (hall_of_time_rate / _color / _mix / _solid) [C for the shader math; OPEN for the mask source]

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

**Mask:** each pixel is "subject" or "empty". The test is on the scene's depth-derived texture, the same one depth of field samples, red channel `d`: subject when d > 0.01, empty when d <= 0.01. [OPEN: §7.1.]

**SOLID mode (solid = 1)**, used by most of video_04:

```
trail.rgb = lerp(C, H.rgb, H.a)       H.a = 1: keep the old trail; H.a = 0 (was subject): solid colour C
subject pixel: out.rgb = scene pixel, out.a = 0
empty pixel:   out.rgb = trail.rgb,   out.a = 1
then out.rgb = colour transform(out.rgb)   (the alpha is unchanged)
```

- Last frame's subject area becomes a **solid C-coloured silhouette**, scaled up 1/s about the centre.
- The trail pixels of earlier frames are kept and scaled up again.
- The colour transform is applied again **every frame** to everything, trail pixels included. Each older band has had the transform applied one more time. With video_04's contrast-25 matrix (gain about 1.33, offset about -0.165), every pass pushes each channel away from 0.5 toward 0 or 1.
- That makes the **stepped bands**: concentric silhouettes, one per frame of age, each a little more saturated or shifted than the one inside it. Their colour starts at C and walks toward a saturated primary or secondary. It is not a fixed tint.
- With fast rates (4..8), 4..8 bands are visible before they leave the screen.
- hall_of_time_mix is uploaded but **not used** in SOLID mode.

**MIX mode (solid = 0)**, used by video_HALL_OF_TIME, _02, _03, video_security02 and video_02's musicvideo2_standard_tiger:

```
trail.rgba = lerp(H.rgba, (C, 1), mix)    (the zoomed old frame, faded toward C by mix each step)
subject pixel: out.rgb = scene pixel, out.a = 1
empty pixel:   out.rgba = trail.rgba
then out.rgb = colour transform(out.rgb)
```

- The old picture (subject and all) zooms outward. Each step it moves a fraction `mix` toward C, and the transform is applied again.
- The result is a smeared tunnel of tinted copies rather than hard bands.
- mix = 0 (video_security02): the zoomed copies keep their colour and pick up only the repeated transform.

**Step rate:** one step per post-processed (displayed) frame. The rate is not scaled by time. [I] emulate_fps (30 on all of video_04's hall-of-time looks) may hold the history update to 30 Hz; see §7.3.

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

- It rebuilds the matrix only when one of those properties is changed through the property system: editor, script `set`, or the PostProc blend.
- The GPU trace confirms it. With ProFilm_a selected, the colour constants were exactly the stored rows (0.9333 0.0333 0.0333 / ...).

**How the stored matrix relates to the parameters [C].** When it is rebuilt, the matrix starts as identity and is multiplied by each step in this order:

1. **Hue** h (degrees): a hue rotation that mixes the channels cyclically. It is built piecewise in 120-degree segments with sine and cosine of (h / 120 x 90 degrees). The existing port formula can stay; hue is 0 on every video PostProc except FX1/FX02 (-0.72).
2. **Saturation** s = saturation / 100: the factor is k = 1 + (2/3)s if s <= 0, else k = 1 + s. The diagonal is k and the off-diagonals are (1 - k)/2. At s = -100 every entry is 1/3 (grey).
3. **Lightness** l = lightness / 100: if l < 0, scale by 1 + l with offset 0. Else scale by 1 - l with offset l.
4. **Contrast** c = contrast / 100: the gain is g = 1 + 0.99213c if c <= 0, else g = 1 / (1 - 0.9921875c). The offset is (1 - g)/2.
5. **Brightness** b: offset = b / 200.
6. **Levels**, per channel: gain = (out_hi - out_lo)/(in_hi - in_lo), or 0 if the input span is 0. Offset = out_lo - in_lo x gain.

The stored matrices on the disc match this formula. For example, musicvideo1_standard (sat -100, contrast 80) gives g = 4.848 and every entry 4.848/3 = 1.616, with offset -1.924. That is exactly what is stored.

**Matrix orientation [C, the port already does this].** The 9 stored floats are by input channel (row vector x matrix). The shader takes rows per output channel, so the stored 3x3 is transposed for the shader. fail_snow's capture confirms it.

**The video_01 contradiction [OPEN, §7.2].** By the rule above, video_01's musicvideo1_standard must turn every frame into a grey near-threshold image:

- All 229+ video_01 shots name it as their postprocess.
- BandCamShot's start_shot selects it.
- Its transform is on (saturation and contrast are non-zero).
- The stored matrix is the grey gain 4.85.

The original shows a normally coloured band. Measured outside the HUD: 4..21 % of pixels have chroma > 40, and only 0.4..4 % are near black. Film grain (noise_mono) and depth-of-field blur are visible, so the post pass **does run** in video_01. Only the colour matrix is missing from the result.

- Not yet explained: something in the original keeps this PostProc's colour transform from applying in video_01.
- Until §7.2 is settled, **keep the port's fitted exception**: musicvideo1_standard draws with the colour transform off. The levels-only treatment is equivalent here, because its levels are identity.
- **Do not** extend the "|contrast| > 75" rule to anything else. It has no basis in the original's code. Every other PostProc must use its stored matrix, as the trace shows.
- A narrower and equally safe statement of the exception: "video_01's musicvideo1_standard: colour transform off".

---

## 4. ScreenMask (.mask) and overlays

[I] A ScreenMask is a full-screen quad drawn with its material, as an ordinary Draw object at its place in the world's draw order. So it is drawn **into the scene colour target before the post pass**, in the same (non-linear, display-referred, 0..1) colour space as everything else in the scene.

Its material's blend runs against the scene drawn before it:

- multiply: dst x colour, for example (0.93, 0.38, 0.38) tints the scene red
- subtract: dst - src
- add: dst + src

After that, the PostProc chain of §2 runs over the result: posterize, noise, trails or hall of time, colour transform. So an overlay's tint **is** posterized and colour-transformed.

Consequences:

- A multiply-red overlay under a posterize + transform look comes out as the posterized and transformed version of the tinted scene, not a red wash on top.
- Under hall of time, a full-screen mask that does not write depth leaves those pixels "empty" (§2.5). They are then replaced by trail pixels, which is §7.1's question.

The overlays and masks are switched by the venue's EventTriggers and shot show/hide lists.

- video_01's masks: ScreenMask, _Pink, _add, _subtract, Snow_Vhold, black_screen, countdown, failed, intro_HIDEME, intro_black, savior, verse_chorus_transition.

[OPEN] This draw order was not checked in a trace. To verify: trace a frame with overlay.mask showing and check that its draw comes before the post pass draw.

---

## 5. video_02: what decides the colour pairings

The colour of each shot comes from, in this order:

1. **The scene itself:** the shot's visible background meshes and colour fields (shot show/hide lists), and the band's materials under the venue's lighting.
2. **The shot's PostProc:**
   - **musicvideo2_standard**: posterize L 2 / min 1, colour transform with lightness -10 and contrast 15, and levels out_lo (0, 0.071, 0.275). Its stored matrix is a diagonal (1.057, 0.983, 0.767) with offset (-0.087, -0.011, 0.211): it lifts blue and pulls red down in the darks.
   - **musicvideo2_standard_tiger**: the same, plus a MIX-mode hall of time (rate 10, orange, mix 0.2).
   - **FX1 / FX02**: trails 0.681 / 0.1 s; FX1 noise 0.3, FX02 noise 1.0.
   - **musicvideo2_mirror** (L 5, mirror 0.6, trails 0 / 1 s) and **musicvideo2_mirror_notrail** (L 2, mirror 0.2).
   - **musicvideo2_static** (no posterize, noise 1.0).

Because the original's posterize keeps each pixel's hue (§2.2), video_02 **cannot create colours that are not already in the scene**, apart from the colour transform's shift.

- The palette (yellow 30.8 %, green 33.7 %, cyan 27.7 %, blue 2.6 %, purple 0 %) is the scene's own colours, made darker or lighter in whole steps of length.
- The port's blue, purple and magenta floods come from posterizing each channel. With the blue lift (+0.211), dark navy or teal pixels have r, g and b quantised differently, and that gives magenta or purple.

**Fix:** posterize by length (§2.2), then apply the stored transform. If purple remains after that, check the scene: which background meshes and colours each shot shows.

---

## 6. video_01: the line-art outline on the band

[OPEN] No PostProc feature draws outlines:

- The post pass has no edge detection.
- No video_01 PostProc has posterize, trails or hall of time.
- The original's video_01 frames (round 5) show **no** line-art outline on the band: a normally shaded, coloured band in a grey studio, with grain and depth of field.

If the port draws an outline in video_01, it most likely comes from the musicvideo1_standard grey gain of 4.85 applied to the band. That is the threshold look of GAP-031: the dark rims of shaded geometry turn black and read as ink lines. It disappears with §3's exception.

If an outline is seen in a specific original frame, name the song time and it can be traced.

---

## 7. Open questions and how to settle them

### 7.1 What the hall-of-time mask's depth value is

The shader tests the red channel of the depth-of-field depth texture against 0.01. Subject is d > 0.01.

Unknown:

- how that texture is produced (its format, and the value where nothing was drawn)
- whether full-screen colour fields, ScreenMasks and backdrop planes write depth

In video_04 the bands spread over coloured backgrounds, so those backgrounds must count as "empty".

Settle it with a GPU frame trace in video_04 while a New_hall_of_time look is active (That's What You Get, about 50 % chance per Quickplay try). In the trace:

- read the sampler-9 fetch constant (format and size)
- read the draw that produces that texture
- check the PS constants c115 (rate, mix) and c116 (colour)

The tooling is ready: native trace build, `xtr2.py`, and the matcher in `~/gd-scratch/gd08/ppfx/match.py`.

### 7.2 Why musicvideo1_standard's colour transform does not show in video_01

Settle it with a GPU frame trace in video_01 (So What'cha Want, Quickplay, about 50 % chance). Read:

- which post permutation is used
- c92..c94, the colour matrix

If the matrix is identity, find what cleared it: perhaps a blend or interp that rebuilds the matrix from the parameters of another PostProc. If it is 1.616/-1.924, compare the trace's result frame with the capture.

Three tries this session all gave normal venues. One normal-venue trace confirmed the stored-matrix rule.

### 7.3 emulate_fps

The value is loaded (24 or 30 on every video PostProc). Its effect on the history update rate was not traced. It probably sets the rate at which the grain pattern and the history refresh (film cadence). Until it is confirmed, step trails and hall of time once per displayed frame.

### 7.4 Bit-exact clamp behaviour

Values are clamped between steps (render-target format). The history target is 8-bit per channel [I]. Repeated transforms therefore saturate cleanly at 0 and 1, and that is what makes the bands flat.
