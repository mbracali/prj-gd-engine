# gd08 render misc: fail static band, particle motion, practice-space lighting (Rock Band 2)

Research spec, 2026-12-28, revision 2 (section A rewritten). It answers three questions the builders could not settle from the disc data alone:

- A. The rolling dark band of the fail static.
- B. How particles move: the difficulty-screen doves.
- C. Which lights light the practice space (lobby / band hub).

Status of each answer:

- **A, B and C are settled.** C comes from a GPU frame trace of the original.
- A comes from the texture-matrix layout traced on other materials, plus a 100 ms frame capture of a real fail, matched by a simulation of the mask's two passes. One sign in A is inferred ([I], A.2).

Sources:

- The game's particle, screen-mask and material code, read for behaviour only.
- The disc's shader pack (`xbox_shaders`, family `standard`), disassembled for the lighting maths and the texture-coordinate maths.
- One Xenia GPU frame trace of the lobby. It was taken in Band Quickplay > Local Quickplay with player 1 joined and the character list open. Trace: `~/gd-scratch/gd08/c49/tr/lobby.xtr`. Per-draw light sets: `c49/tr/lobby_lights.txt`. Screen position of each draw's object origin: `c49/tr/lobby_where.txt`. Tools: `c49/an.py`, `c49/lights.py`, `c49/where.py`; run them from `~/gd-scratch/gd08/pp`.
- Disc records:
  - `ui/practice/gen/practice_space.milo_xbox`: Light and Environ records, decoded by `c49/lit.py`.
  - `ui/gen/seldiff_border.milo_xbox`: `birds.part`, `birds2.part`, `Cam.cam`, decoded by `c49/pp.py`.
  - `world/video/video_01/gen/video_01.milo_xbox` and `world/video/video_02/gen/video_02.milo_xbox`: `snow_vhold.mat`, `snow_vhold_subtract.mat`, `Snow_Vhold.mask`, `white_static.mask`, `snow_vhold.anim`, `screen.tex`, `fail_snow.pp`, and the shot `coop_lose02`, decoded by `c49/mat.py` and `ppfx/pa.py`.
- The dove flight simulation: `c49/sim.py`.

Units:

- "Frame" means 1/30 s of the clock. It is not a rendered frame.
- Screen pixels are in the 1280x720 guest framebuffer.

---

## A. Fail static: Snow_Vhold.mask

Revision 2 (2026-12-28). **Settled.** The dark band that rolls down the fail static is the second pass of `Snow_Vhold.mask` (`snow_vhold_subtract.mat`). That pass subtracts a stretched strip of `screen.tex`, and the band is the bright red left edge of the TV photo in that texture. The animated `tex_xfm` y slides that edge down the screen.

How this was settled:

- The texture-matrix layout was confirmed from material draws in earlier GPU traces of the original: the highway materials and the meter.
- The band was measured frame by frame on a 100 ms capture of a real fail in video_02 (We Got the Beat, `~/gd-scratch/gd08/xn/run5fail`).
- A simulation of the two passes against the real `screen.tex` reproduces all of the band's measurements: position, speed, width, depth, colour and timing (table in A.5).
- No GPU trace of the fail frame itself was taken. Two attempts failed:
  - the random venue roll gave a video venue too rarely;
  - choosing the video venue through the Select Venue modifier hangs the original under Xenia, on a black screen with only the HUD drawn.
- The one point inferred rather than seen in a trace is the sign of the two off-diagonal matrix terms, marked [I] below. The band's position fixes it.

### A.1 How a ScreenMask draws

- A ScreenMask draws one rectangle of 4 vertices.
- Its rect (x, y, w, h) is in screen fractions, multiplied by the framebuffer size.
- Its colour goes into the vertex colour. A mask with no material uses the mask's colour; a mask with a material uses the material's colour.
- The rectangle is drawn once per material pass: the material, then its `next_pass`, then that pass's `next_pass`, and so on.

**Vertex UVs.** They are fixed for every tex_gen except 4, and v grows downward, the same way screen y does.

| Vertex | Screen position | UV |
|---|---|---|
| top-left | x0, y0 | (0, 0) |
| bottom-left | x0, y1 | (0, 1) |
| top-right | x1, y0 | (1, 0) |
| bottom-right | x1, y1 | (1, 1) |

**tex_gen 4 (XfmOrigin).** For it, the CPU computes the corner UVs from `tex_xfm` before drawing. Here m is the matrix (row r, column c) and t is the translation:

| Vertex | u | v |
|---|---|---|
| top-left | t.x | t.y |
| bottom-left | t.x - m10 | t.y + m11 |
| top-right | t.x + m00 | t.y - m01 |
| bottom-right | t.x + m00 - m10 | t.y + m11 - m01 |

### A.2 The texture matrix for tex_gen 1 (Xfm): the rule

The standard vertex shader outputs:

- `u' = dot(uv, R0.xy) + R0.w`
- `v' = dot(uv, R1.xy) + R1.w`

R0 and R1 are vertex constants 20 and 21. Their z component is always 0.

The material setup builds R0 and R1 from the material's `tex_xfm` as follows:

1. Use the matrix as stored. Do not invert it.
2. Centre on the texture centre (0.5, 0.5).
3. Add the translation **before** the matrix is applied, in the input UV space.
4. Flip the signs of the two off-diagonal terms. This is the same flip as the tex_gen 4 corner table.

Written out, with uv the mask or mesh UV:

- `x = u - 0.5 + t.x`
- `y = v - 0.5 + t.y`
- `u' = m00·x - m10·y + 0.5`
- `v' = -m01·x + m11·y + 0.5`

So:

- `R0 = (m00, -m10, 0, 0.5 + m00·(t.x - 0.5) - m10·(t.y - 0.5))`
- `R1 = (-m01, m11, 0, 0.5 - m01·(t.x - 0.5) + m11·(t.y - 0.5))`

Evidence:

- **Centring and the stored (not inverted) matrix.** Four materials with zero translation match the trace exactly:

| Material | Disc tex_xfm | Traced constant |
|---|---|---|
| `half_beat.mat` | u scale 60 | R0 = (60, 0, 0, -29.5) |
| `rails.mat` | v scale 50 | R1 = (0, 50, 0, -24.5) |
| `smasher_plate` | 1.1 | R0 = (1.1, 0, 0, -0.05) |
| `crowd_meter_new` | -1 | R0 = (-1, 0, 0, 1) |

  - `alpha_track` (v scale 0.5) traces as R1 = (0, 0.5, 0, -0.6966). Its translation is set by code (t.y = -1.893 under this rule).
- **Which input axis feeds which output (row layout, not column).** The band is horizontal. The column layout would make it vertical.
- **Translation before the matrix.** Only this order makes the animated y move the band down the screen at the measured speed. With the translation added after the matrix, the y keys would only change which texture row is sampled. The screen would flicker evenly instead.
- **[I] The off-diagonal sign flip.** Without it, the band would turn back at about 30 % of the screen height instead of at the top. With it, the band's position matches the capture at every frame (A.5).
  - A trace of any material with a rotated `tex_xfm` would confirm it directly. The snow_vhold pair are the only rotated materials found so far, and they draw only in this shot.

### A.3 What draws during the fail static (video_02, the shot `coop_lose02`)

The lose camera shot `coop_lose02` (category LOSE) sets four things:

- postprocess `fail_snow.pp`;
- environ `band_bw_hicontrast01.env` on all four players;
- show list: `white_static.mask`, `Snow_Vhold.mask`;
- postproc_overrides: `Snow_Vhold.mask`.

`Snow_Vhold.mask` appears in both lists. As a postproc override it draws **after** the post-process, over the graded picture. That is why the static keeps colour (blue wash, saturation 35 to 45), even though `fail_snow.pp` desaturates fully.

Draw order and effect:

1. **Scene**, with `white_static.mask` among the scene objects.
   - The mask has no material and colour (0.392, 0.392, 0.392). Its rect fields are rect (0, 0, 1, 1) and a depth / order value of 800.
   - It covers the band characters with flat grey.
   - [Q] Its blend mode, not traced (no material means the default mask material).
2. **`fail_snow.pp`** (video_02 values):

| Setting | Value |
|---|---|
| hue | 0 |
| saturation | -100 |
| lightness | 0 |
| contrast | +50 |
| brightness | 0 |
| noise | `noise_mono.tex`, scale 1.5 x 1.5, intensity 0.4, not stationary |
| flicker | 0 / 0 (video_01 has 0..0.02) |
| emulate fps | 24 |
| trails, posterize, mirror, bloom | off |

   This step turns the grey into black-and-white snow.
3. **`Snow_Vhold.mask` pass 1** (`snow_vhold.mat`): add, blue.
   - Its matrix scales are tiny, so it samples practically one texel of `screen.tex` over the whole screen.
   - The result is an even blue wash that changes over time (y and yaw keys, colour keys).
4. **`Snow_Vhold.mask` pass 2** (`snow_vhold_subtract.mat`): subtract, green-cyan. **This pass is the rolling band** (A.4).

### A.4 Disc data (video_02; video_01 differences noted)

**Snow_Vhold.mask**

| Field | Value |
|---|---|
| material | `snow_vhold.mat` |
| colour | (1, 1, 1, 1) |
| rect | (0, 0, 1, 1) |

**snow_vhold.mat** (pass 1)

| Field | Value |
|---|---|
| blend | 2 (add) |
| colour | (0, 0.392, 1) |
| tex_gen | 1 (Xfm) |
| wrap | repeat |
| diffuse_tex | `screen.tex` |
| next_pass | `snow_vhold_subtract.mat` |
| tex_xfm rows | (4.2e-7, -2.78e-5), (0.00438, 6.6e-5) |
| tex_xfm translation | (0.2, 8.648) |

- video_01: colour (0, 0.2235, 0.5725); rows (-4.204e-5, -4.550e-4), (0.07170, -0.006625); translation (0.2, 2.3574).
- Pass 1 makes no band in either venue: its matrix is too small to show any texture detail on screen.

**snow_vhold_subtract.mat** (pass 2)

| Field | Value |
|---|---|
| blend | 5 (subtract) |
| colour | (0.188, 0.745, 0.533) |
| tex_gen | 1 |
| wrap | repeat |
| diffuse_tex | `screen.tex` |
| tex_xfm rows | (0, -0.005456, 0), (0.6079, 0, -0.6079), (0.7071, 0, 0.7071) |
| tex_xfm translation | (0.2, 0.0685) |

- Only the 2D part counts: m00 = 0, m01 = -0.005456, m10 = 0.6079, m11 = 0.
- video_01: same rows; translation (0.2, 2.3040).
- The anim sets t.y every frame, so the stored t.y does not matter.

**screen.tex** (the same file in both venues)

- A 256x256 photo of a red CRT TV.
- The left edge of the cabinet is lit: it is a bright red strip at u ≈ 0.06 to 0.19.
  - Brightest texel (239, 89, 90) at u = 0.094.
  - Half-maximum width 0.062 in u, measured on row 0.5.
- The screen area is dark red, about 30. The bottom quarter is black.

**snow_vhold.anim** (PropAnim), keys as (value @ frame). The tex_xfm keys are identical in video_01 and video_02. Keys interpolate linearly. The anim's frame 0 is the first frame of the static (A.5).

- `snow_vhold_subtract.mat` tex_xfm **y**: 2.632 @ 0, 2.8 @ 30, 1.6 @ 100, 1.226 @ 192.3, 0 @ 290, 0.3407 @ 313.4, 0 @ 360.
- `snow_vhold.mat` tex_xfm **y**: 0 @ 0, 0.0734 @ 1.83, 1.504 @ 37.6, 6.127 @ 153.2, 1.0 @ 250, 20 @ 500.
- `snow_vhold.mat` tex_xfm **yaw** (degrees): -100 @ -100, -102 @ 0, -118 @ 40, -94 @ 60, -103 @ 140, -90 @ 190, -80 @ 230, -110.3 @ 248.1, -111 @ 250, -109.5 @ 255.7, -105.2 @ 271.8, -99.31 @ 293.8, -95 @ 310, -89 @ 350, -100 @ 400.
  - Setting y or yaw keeps the stored scale and rebuilds the matrix as scale × rotation about z.
- `snow_vhold_subtract.mat` **colour** (video_02): (0.20 0.77 0.55) @ 0, same @ 3, (0.15 0.59 0.42) @ 30, (0.20 0.77 0.55) @ 54, (0.17 0.65 0.47) @ 80, (0.20 0.77 0.55) @ 96, same @ 109, (0.16 0.64 0.46) @ 130, (0.39 0.85 0.68) @ 160, (0.02 0.08 0.06) @ 170, (0.20 0.77 0.55) @ 196, same @ 215, (0.07 0.29 0.21) @ 240, (0.20 0.77 0.55) @ 284, same @ 318, same @ 500. Alpha is 1 throughout.
- `snow_vhold.mat` **colour** (video_02): (0 0.39 1) @ 0, (0 0.14 0.36) @ 20, (0 0.26 0.66) @ 40, (0 0.19 0.48) @ 80, (0 0.39 1) @ 86, (0.04 0.42 1) @ 100, (0 0.26 0.66) @ 120, (0 0.35 0.90) @ 140, (0 0.16 0.42) @ 160, (0 0.37 0.94) @ 180, (0.04 0.42 1) @ 190, (0 0.37 0.94) @ 210, (0 0.39 1) @ 235, (0 0.01 0.02) @ 250, (0 0.39 1) @ 276, same @ 295, same @ 500.
- Frames are 1/30 s.

### A.5 The band, worked out, against the capture

Apply the rule in A.2 to pass 2:

- `u' = -0.6079·(v - 0.5 + y) + 0.5`, where v is the screen height fraction and y is the animated t.y.
- `v' = 0.005456·(u - 0.3) + 0.5 ≈ 0.498` across the whole screen. Every pixel samples texture row 0.5, which crosses the lit left edge of the cabinet.
- So screen height maps onto 61 % of the texture width, and the lit edge (u ≈ 0.094 + whole numbers) lands on screen at:
  - `v_band = 1.168 - y + 1.645·k` (k a whole number).
- The band moves at -dy/dt screen heights per second.

| Quantity | Model | Capture (video_02) |
|---|---|---|
| band at frame 0 (y = 2.632) | v = 0.18 | the static starts; its first 0.6 s is about 25 levels darker overall (mean 138 against 164), with the band near the top |
| turn-around, frame 30 (y = 2.8, highest y) | v = 0.013 (row 9) | rows 20 to 34, capture frames 291 to 295 (static start at 285) |
| speed, frames 30 to 100 (dy/df = -0.01714) | 0.514 screen/s = **370 px/s** | 360 to 370 px/s (row 51 at frame 296, row 699 at frame 314) |
| time from turn-around to the bottom | 1.92 s | about 2.0 s |
| band width (half maximum) | 0.062 / 0.6079 of the screen = **74 px** | 70 to 75 px |
| band colour, subtracted (pass colour × brightest texel) | (45, 60, 44) | the band is darker than its surroundings by (38, 50, 37) |
| after frame 100 (y = 1.6, then slowly to 1.226 by frame 192) | the next copy stays above the top (v from -0.43 to -0.06) | no second band; the static ends at about 3.4 s (frame 102) and the screen fades dark |

- One pass of the band per fail is all that happens, because the shot ends at about frame 102.
- The anim's frame 0 lines up with the first static frame (capture frame 284 to 285).

### A.6 What the port needs

1. Build R0/R1 by the rule in A.2:
   - centre (0.5, 0.5);
   - translation before the matrix;
   - stored matrix, not inverted;
   - off-diagonal signs flipped.

   Use it for every tex_gen 1 material, not only these two. Materials with zero rotation are unaffected by the sign flip.
2. Play `snow_vhold.anim` from the shot's start. Its tex_xfm y / yaw setters keep the scale and replace the translation y or the z rotation. Colour keys drive the material colour.
3. Draw `Snow_Vhold.mask` after the post-process: it is in the shot's postproc_overrides. Draw `white_static.mask` with the scene, before the post-process.
4. Check against the capture:
   - the band reaches the top about 1 s into the static;
   - it then rolls down at about 370 px/s;
   - it is about 74 px tall at half depth and darker by about (38, 50, 37);
   - it leaves the bottom about 2 s later.

Open items:

- [Q] The blend of a ScreenMask with no material (`white_static.mask`). It is not traced.
- [I] The off-diagonal sign. It is inferred from the band's position, not seen in a trace (A.2).
- A trace of the fail frame is still worth taking on an idle machine, from a random Quickplay roll. Use the Select Venue modifier only for non-video venues: with a video venue chosen there, the original hangs under Xenia.

---

## B. Particle motion (birds.part / birds2.part doves)

### B.1 Disc data: seldiff_border.milo, birds.part

birds2.part is the same apart from the material.

| Field | Value | Notes |
|---|---|---|
| life | 400 .. 500 frames | 13.3 .. 16.7 s |
| pos_low / pos_high | (0, 220, 257.4) / (0, -75, 0) | per axis: x = 0, y in [-75, 220], z in [0, 257.4], local units |
| speed | 2.5 .. 3.0 | units per frame |
| pitch / yaw | 0 / 0 | |
| emit_rate | 0 .. 0.1 | per frame |
| max_burst | 0 | |
| time_between / peak_rate / duration | 15..35 / 4..8 / 20..30 | unused while max_burst is 0 |
| force | (0.1, 0, 0) | units per frame² |
| drag | 0 | |
| type | 1 | "fancy": grow/shrink and mid colour; drag and bubble apply |
| max_parts | 3 | |
| bubble | on | period 10..40 frames, size 0.5..0.9 |
| relative_motion | 0 | |
| frame_drive | 0 | |
| pause_offscreen | 0 | |
| pre_spawn | 0 | |
| preserve | 0 | |
| start_size / delta_size | 55..100 / 80..115 | |
| grow / shrink ratio | 0 / 1 | |
| anim rate | 2 | does not matter here: frame_drive is off, so the system runs on the clock, not on an anim frame |

Its transform:

- The parent is `birds.grp`.
- World rows (each row is an axis): (0.782, -0.419, 0.461), (0.163, 0.852, 0.498), (-0.601, -0.314, 0.735).
- World position: (-563.4, -1047.7, 356.2).

Panel camera `Cam.cam`:

- world rows (1, 0.025, 0), (-0.022, 0.901, -0.434), (-0.011, 0.434, 0.901), position (30.75, -1437.64, 779.71);
- near 3, far 3000, yfov 0.5934 rad.
- `Camera01.tnm` also targets this camera. No UI trigger in the panel plays it.

### B.2 The clock

- The system's time is the task manager's seconds × 30. It runs in frames of 1/30 s, not in rendered frames.
- With frame_drive on, the time is instead the object's own anim frame. That does not apply to the doves.

### B.3 When the simulation runs

The simulation advances once per drawn frame, from the draw. The poll does not advance it in the normal case.

- **Each draw** checks whether the system can do anything: it has live particles, a pending explicit count, an emit rate above 0, or max_burst of at least 1.
  - If it can, the draw simulates (B.4).
  - If it cannot, the draw only stamps "last time = now".
  - Each draw also adds 1 to a draws-since-poll counter.
- **Each poll** simulates only when that counter is 2 or more, meaning it was drawn twice since the last poll. Either way it then resets the counter to 0. In the normal one-draw-per-poll case, the poll only refreshes the relative-motion transform.
- **A system that is not drawn does not move.**

Load and first draw:

- At load, "last time" is set to the object's frame, normally 0.
- **On the first frame it is drawn, dt = now - last time.** That is the whole clock since boot, or since the system was last drawn. dt is not clamped. The 4-frame clamp below exists only with pause_offscreen.

### B.4 One step, with dt in frames

1. **Clamp, only with pause_offscreen on.** If dt > 4, the excess is added to a hidden offset, dt becomes 4, and "now" is shifted back by the offset. The doves have pause_offscreen off.
2. **Move the live particles.** A particle dies when `now >= death` or `now < birth`. For each one that survives:
   - `pos += vel · dt` (explicit Euler: position first, with the old velocity);
   - `vel += F · dt`. F is the system's force vector taken through the relative-motion matrix, using that matrix's rows: `F' = (row0·f, row1·f, row2·f)`. With relative_motion 0 that matrix is never set and stays identity, so **the force is in world space**;
   - type 1 only: `vel *= (1 - drag)^(dt/30)`. Drag is per second;
   - bubble, type 1 only: `pos += B · ω·cos(ω·now + φ) · dt`, where:
     - ω = 2π / random(bubble_period);
     - φ is random in [0, 2π);
     - B = bubble_size × (sin a, 0, cos a) with a random in [0, 2π), taken through the world rotation at birth;
     - this is a wobble of amplitude bubble_size, 0.5 to 0.9 units for the doves;
   - size and colour then step through their grow / mid / shrink segments.
3. **Emit.**
   - `acc += random(emit_rate.lo, emit_rate.hi) · dt`. The random value is drawn once per step.
   - While acc ≥ 1, take a free particle and subtract 1.
   - With no free particle, acc is set to 0 and emitting stops for this step.
   - New particles are born at `now`. They do not move in the step that creates them.
4. **Birth of one particle.**
   - Lifetime is random(life).
   - Direction is `(-sin(yaw)·cos(pitch), cos(yaw)·cos(pitch), sin(pitch))`, with pitch and yaw drawn uniformly from their ranges, then multiplied by random(speed).
   - Position is uniform per axis between pos_low and pos_high.
   - Position, velocity and the bubble vector are taken through the system's world transform. That transform includes scale and its parents (`birds.grp` and up).
   - So the doves start at local x = 0 and fly along their local +y, which is world `(0.163, 0.852, 0.498)` × speed.

### B.5 What this means for the doves

- **All three doves are born together on the first frame the panel draws.** That first dt is huge, so acc passes 3 at once and the pool of 3 fills. They do not trickle in at 0.05 per frame.
- Our port starts its first step with dt = 0 and then emits at the mean rate. That spreads births over about 20 to 60 frames, which accounts for some of our later entry.
- **While all 3 live (13 to 17 s), no new dove is born.** That is why the original's doves cross once and do not come back on the screen.
- When the panel is drawn again after a gap, dt is the gap:
  - a dove whose death time has passed is removed, and its slot refills at once;
  - a dove still alive jumps forward by vel × gap.
- **Their screen speed grows over time.** The world force is +x, 0.1 per frame². After 70 frames the x velocity has grown by 7 units per frame, against a start speed of 2.5 to 3. Crossing speed therefore depends on how long a dove has been flying when it reaches the screen. It does not depend on when the bird was born relative to the press.

**Simulation check.** `c49/sim.py` runs B.4 with the transforms above and the static `Cam.cam`. It assumes yfov is the vertical field of view at 16:9; that convention is not verified. Six random doves born at t = 0:

| Measure | Simulation | Original measured |
|---|---|---|
| enter | 1.8 .. 3.0 s | 2.37 .. 2.50 s |
| enter at y | 40 .. 300 | 30 .. 380 |
| leave | at the top / right, 3.1 .. 4.7 s | right, at ~5.4 s |
| on-screen speed | 470 .. 790 px/s, rising | ~430 px/s |

- The order of magnitude and the shape match the original. Ours crosses at about 290 px/s and enters at 2.76 s.
- If ours is still slow after the birth-timing fix, the builder should compare these, in this order:
  1. that the world transform used for birth is the full world (parents included) and not the local one;
  2. that the force is not rotated into the system's space (relative_motion 0 means world);
  3. that velocity is applied as per frame with dt = seconds × 30;
  4. the projection of the panel camera.

---

## C. Practice-space (lobby) lighting

The trace was taken in Band Quickplay > Local Quickplay with player 1 joined; the room is the same as in Tour. Everything here is what the shaders received in that frame.

### C.1 Shading model (shader family `standard`, pixel shader lighting)

Each draw gets up to 7 light slots, plus a per-draw ambient and diffuse colour:

| Slots | Kind | Data |
|---|---|---|
| 0..3 | point lights | (position, w) and (colour, a) |
| 5..6 | projected lights | used by the shader variants that have them |

**Point lights.**

- att = a + w × d, where d is the distance from the light to the pixel.
- The game sets w = -1 / (range - falloff_start) and a = range / (range - falloff_start).
- So att = (range - d) / (range - falloff_start): linear, 1 at falloff_start, 0 at range. It is above 1 inside falloff_start.
- [Q] The disassembly does not show whether att, or N·L, is clamped.
- The term is colour × att × (N·L). Colour is used raw and can be above 1: the lava lamp is 1.8.

**Projected lights (Light type 3).**

- The light's slot holds a direction, (0, 0, 1) for the downward floor spots, giving an N·dir term.
- That term is multiplied by the light's texture, projected from the light through a perspective matrix, and by the shadow map.
- Example, `Light.lit`: texture coordinate = (Δx, -Δy) / (129.25 - 0.3·z) × 0.5 + 0.5, with Δ measured from (187.49, -145.77). At floor height (z ≈ 56) that is a disc of radius about 112 units.

**The final colour:**

- out = texture × gMultipliers.y × gDiffuse × (ambient + Σ light terms).
- gMultipliers was (1, 1, 0, 0) on every room draw.
- **No fog.** Every room environ has fog off.
- **No post or bloom.** The only post pass in the frame is a plain copy of the previous frame. There is no colour transform, bloom or levels.

### C.2 The lights in practice_space.milo

The table shows what the trace received. Position is in world space. Range and falloff come from the record.

| Light | Position | Applied colour | Range | Falloff start | Notes |
|---|---|---|---|---|---|
| B_bulb_01 | (198.3, -8.4, 106.3) | (1.0, 0.878, 0.5255) | 235 | 0 | |
| B_bulb_02 | (194.6, -52.1, 117.1) | (0.729, 0.471, 0.471) | 365 | 0 | |
| B_bulb_03 | (175.6, 197.3, 108.3) | (0.784, 0.216, 0.216) | 172 | 0 | |
| B_bulb_04 | (194.6, -132.3, 117.1) | (0.769, 0.592, 0.435) | 165 | 0 | |
| B_bulb_lava | (230.9, -50.3, 132.6) | (1.8, 0.2965, 0.3318) | 160 | 0 | overbright, red |
| A_bulb_01 | (-32.6, 149.9, 116.4) | **(1.0, 0.878, 0.5255)** | 200 | 0 | stored (0.249, 0.249, 0.212); colour owner `B_bulb_01.lit` |
| A_bulb_02 | (-88.5, -10.5, 114.5) | **(1.0, 0.878, 0.5255)**, a = 1.2667 | 285 | 60 | colour owner `B_bulb_01.lit` |
| A_bulb_03 | (-42.4, 229.9, 77.3) | (1, 0, 0) | 125 | 0 | |
| elevator | (396.0, 47.4, 112.0) | (0.984, 0.984, 0.984) | 138 | 0 | |
| Light.lit | (187.5, -145.8, 264.2) | (0.906, 0.647, 0.647) | | | projected, `beam_fog03_nomip.tex` |
| floor_spot_hotel | (243.5, -145.8, 186.3) | (1, 0, 0) | | | projected, `amp_cab_vibro_paint_diff.tex` |
| floor_spot_left | (-110.7, 79.1, 186.3) | (0.906, 0.647, 0.647) | | | projected, `beam_fog03_nomip.tex` |
| floor_spot_left01 | (-36.1, 284.1, 137.3) | (0.5, 0, 0) | | | projected; trace direction (-0.004, 0.640, 0.768) |

- The colour owner raises A_bulb_01 and A_bulb_02 about **4x** over their stored colour and makes them warm.
- The camera-parented directional lights (`band_hotel_T/L/R`) are listed in C.3 under band.env.

### C.3 Which environ each part of the room uses

Each mesh group draws with its own Environ. Each environ lists its lights in slot order. The trace matched every listed light to its slot.

| Environ | Ambient | Point slots 0..2 | Projected slots | Where on screen (trace) |
|---|---|---|---|---|
| **B_robot_wall.env** | 0.0902 grey | B_bulb_01, B_bulb_02, **B_bulb_lava** | Light.lit | 20 draws. Several have origins at x ≈ 75..230, y ≈ 200..730 (the **left wall and speaker**); the rest are across the back wall |
| **B_shelves.env** | **0.1255** grey | B_bulb_01, B_bulb_04, B_bulb_03 | floor_spot_hotel | **right amp and shelves** (origins near 1085, 320) |
| B.env | 0.0902 | B_bulb_01, B_bulb_02, B_bulb_03 | floor_spot_hotel (slot 5), Light.lit (slot 6) | couch, centre floor, props |
| A.env / A01.env | 0.0824 | A_bulb_01, A_bulb_02, A_bulb_03 | floor_spot_left01 (slot 5), floor_spot_left (slot 6) | the room's far-left part, mostly off-screen in this shot |
| crossover.env | 0.0824 in the trace (0 on disc) | A_bulb_01, B_bulb_01, B_bulb_03 | Light.lit | one draw |
| crossover_back.env | 0.0667 | A_bulb_02, B_bulb_02 | none | one draw |
| elevator.env | 0.0667 | elevator, B_bulb_01 | none | one draw (back right) |
| band_elevator.env | (0.0745, 0.1412, 0.1569) | three directional lights | none | 4 draws (an instrument / prop) |
| band.env | (0.2, 0.1333, 0.1333) | band_hotel_T, band_hotel_L, band_hotel_R (directional) | none | the character |

band.env's directional lights in the trace:

| Light | Direction | Colour |
|---|---|---|
| band_hotel_T | (0.9345, 0.3526, -0.0139) | (1.0, 0.7255, 0.702) |
| band_hotel_L | (-0.5548, -0.8004, -0.2221) | (0.404, 0.5, 0.469) |
| band_hotel_R | (-0.5576, 0.7999, 0.2175) | (0.265, 0.255, 0.190) |

- `shadow_ref.lit` (type 4) takes no slot.

Draw counts per light set are in `c49/tr/lobby_lights.txt`. Each draw's object origin and screen position are in `c49/tr/lobby_where.txt`.

### C.4 What to check in ours (left wall and right amp too dark)

1. **The left wall is B_robot_wall.env.** Its lava light is colour 1.8 with range 160, sitting just right of the wall's lit area. Check that ours:
   - does not clamp light colour to 1;
   - gives this group the lava lamp in a slot, not only the 3 nearest lights of some other list;
   - uses linear att = (range - d) / (range - falloff_start), not quadratic or 1/d².
2. **The right amp is B_shelves.env.** Ambient there is 0.1255, higher than the 0.0902 elsewhere. Its lights are B_bulb_01, B_bulb_04 and B_bulb_03. Check that the amp's meshes take this environ and not B.env.
3. **Colour owners.** A_bulb_01 and A_bulb_02 must take B_bulb_01's colour: (1, 0.878, 0.5255), not the stored (0.249, 0.249, 0.212).
4. **Projected floor spots.** These are Light.lit, floor_spot_hotel, floor_spot_left and floor_spot_left01.
   - Each adds colour × N·(0, 0, 1) × the projected texture × the shadow map.
   - Missing them darkens floors and up-facing surfaces under them.
   - floor_spot_hotel is pure red (1, 0, 0).
5. **Leave out fog, post and bloom.** The original applies none in this room.
