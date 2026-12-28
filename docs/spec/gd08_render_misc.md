# gd08 render misc: fail static band, particle motion, practice-space lighting (Rock Band 2)

Research spec, 2026-12-28, revision 1. It answers three questions the builders could not settle from the disc data alone:

- A. The rolling dark band of the fail static.
- B. How particles move: the difficulty-screen doves.
- C. Which lights light the practice space (lobby / band hub).

Status of each answer:

- **B and C are settled.** C comes from a GPU frame trace of the original.
- **A is only partly settled.** The mask's UV input and how the shader applies the texture matrix are established, and the disc data is decoded. A worked check shows that these alone cannot make the observed band. A fail-frame trace is still needed; the plan is at the end of section A.

Sources:

- The game's particle, screen-mask and material code, read for behaviour only.
- The disc's shader pack (`xbox_shaders`, family `standard`), disassembled for the lighting maths and the texture-coordinate maths.
- One Xenia GPU frame trace of the lobby. It was taken in Band Quickplay > Local Quickplay with player 1 joined and the character list open. Trace: `~/gd-scratch/gd08/c49/tr/lobby.xtr`. Per-draw light sets: `c49/tr/lobby_lights.txt`. Screen position of each draw's object origin: `c49/tr/lobby_where.txt`. Tools: `c49/an.py`, `c49/lights.py`, `c49/where.py`; run them from `~/gd-scratch/gd08/pp`.
- Disc records:
  - `ui/practice/gen/practice_space.milo_xbox`: Light and Environ records, decoded by `c49/lit.py`.
  - `ui/gen/seldiff_border.milo_xbox`: `birds.part`, `birds2.part`, `Cam.cam`, decoded by `c49/pp.py`.
  - `world/video/video_01/gen/video_01.milo_xbox`: `snow_vhold.mat`, `snow_vhold_subtract.mat`, `Snow_Vhold.mask`, `white_static.mask`, `snow_vhold.anim`, decoded by `c49/mat.py`.
- The dove flight simulation: `c49/sim.py`.

Units:

- "Frame" means 1/30 s of the clock. It is not a rendered frame.
- Screen pixels are in the 1280x720 guest framebuffer.

---

## A. Fail static: Snow_Vhold.mask

### A.1 What is established

**How a ScreenMask draws.** A ScreenMask draws one rectangle of 4 vertices.

- Its rect (x, y, w, h) is in screen fractions, multiplied by the framebuffer size.
- Its colour goes into the vertex colour. A mask with no material uses the mask's colour; a mask with a material uses the material's colour.
- The rectangle is drawn once per material pass: the material, then its `next_pass`, then that pass's `next_pass`, and so on.

**The vertex UVs are fixed for every tex_gen except 4.**

| Vertex | Screen position | UV |
|---|---|---|
| top-left | x0, y0 | (0, 0) |
| bottom-left | x0, y1 | (0, 1) |
| top-right | x1, y0 | (1, 0) |
| bottom-right | x1, y1 | (1, 1) |

- So v grows downward, the same way screen y does.

**tex_gen 4 (XfmOrigin) is the one exception.** For it, the CPU computes the corner UVs from `tex_xfm` before drawing. Here m is the matrix (row r, column c) and t is the translation:

| Vertex | u | v |
|---|---|---|
| top-left | t.x | t.y |
| bottom-left | t.x - m10 | t.y + m11 |
| top-right | t.x + m00 | t.y - m01 |
| bottom-right | t.x + m00 - m10 | t.y + m11 - m01 |

- The signs on m10 and m01 are flipped compared with a plain row-vector multiply.

**For tex_gen 1 (Xfm), the vertex shader applies the matrix on the GPU.** The standard vertex shader takes the vertex UV and outputs:

- `u' = dot(uv, R0.xy) + R0.w`
- `v' = dot(uv, R1.xy) + R1.w`

R0 and R1 are two texture-matrix constant rows that the material setup builds from `tex_xfm`.

- The input is the mesh / mask UV. It is not a screen, view or object position.
- The material setup is reached through a run-time dispatch table, so the exact R0/R1 layout was not read. The usual Milo row-vector convention would give:
  - `u' = u·m00 + v·m10 + t.x`
  - `v' = u·m01 + v·m11 + t.y`
- [Q] That layout is the assumption the checks below use. The trace planned in A.3 settles it.

### A.2 Disc data (video_01; the other venues differ in numbers)

**Snow_Vhold.mask**

| Field | Value |
|---|---|
| material | `snow_vhold.mat` |
| colour | (1, 1, 1, 1) |
| rect | (0, 0, 1, 1) |

**white_static.mask**

| Field | Value |
|---|---|
| material | none |
| colour | (0.392, 0.392, 0.392) |
| rect | full screen |

**snow_vhold.mat** (pass 1)

| Field | Value |
|---|---|
| blend | 2 (add) |
| colour | (0, 0.2235, 0.5725), alpha 1 |
| z mode | 2 |
| tex_gen | 1 (Xfm) |
| tex_wrap | 1 (repeat) |
| diffuse_tex | `screen.tex` |
| next_pass | `snow_vhold_subtract.mat` |
| tex_xfm rows (stored) | (-4.204e-5, -4.550e-4, 0), (0.07170, -0.006625, 0), (0, 0, 1) |
| tex_xfm translation (stored) | (0.2, 2.3574, 0.2) |

- The stored rows equal scale × rotation about z: sx = 4.57e-4, sy = 0.0720, yaw = -95.3°.

**snow_vhold_subtract.mat** (pass 2)

| Field | Value |
|---|---|
| blend | 5 (subtract) |
| colour | (0.188, 0.745, 0.533) |
| tex_gen | 1 |
| wrap | repeat |
| diffuse_tex | `screen.tex` |
| tex_xfm rows | (0, -0.005456, 0), (0.6079, 0, -0.6079), (0.7071, 0, 0.7071) |
| tex_xfm translation | (0.2, 2.3040, 0.2) |

**screen.tex** is a 256x256 photo of a red CRT TV, not a noise texture.

- Column means, every 16 texels: 13, 12, 68, 24, 16, 19, 21, 23, 26, 27, 27, 29, 29, 8, 8, 2. The bright left bezel is at u ≈ 0.125.
- Row means: 28, 12, 20, 34, 35, 36, 37, 36, 34, 32, 29, 32, 9, 0, 0, 0. The bottom quarter is black.

**snow_vhold.anim** (PropAnim) keys, as (value @ frame):

- `snow_vhold.mat` tex_xfm **y**: 0 @ 0, 0.0734 @ 1.83, 1.504 @ 37.6, 6.127 @ 153.2, 1.0 @ 250, 20 @ 500.
- `snow_vhold.mat` tex_xfm **yaw** (degrees): -100 @ -100, -102 @ 0, -118 @ 40, -94 @ 60, -103 @ 140, -90 @ 190, -80 @ 230, -110.3 @ 248.1, -111 @ 250, -109.5 @ 255.7, -105.2 @ 271.9, -99.3 @ 293.8, -95 @ 310, -89 @ 350, -100 @ 400.
- `snow_vhold_subtract.mat` tex_xfm **y**: 2.632 @ 0, 2.8 @ 30, 1.6 @ 100, 1.226 @ 192.3, 0 @ 290, 0.341 @ 313.4, 0 @ 360.
- Colour tracks on both materials, 16 to 17 keys each over 0..500. Decode them with `ppfx/pa.py`.

### A.3 Worked check and what is still open

Take the fixed 0..1 UVs and the row-vector layout. Pass 1 then gives:

- `u' = 0.2 + 0.0717·v - 0.00004·u`
- `v' ≈ 2.357 - 0.0066·v`

So the whole screen samples a strip only about 7 % of the texture wide, between texture columns 51 and 69. That region is almost flat (means 24 to 16). The y and yaw keys move the strip, but it stays about 7 % wide, so the screen brightens and darkens almost evenly. **This matches "ours is uniform".**

Pass 2 maps screen height onto 61 % of the texture's width. Its y keys move the sampled texture row, not anything on screen vertically. So it does not make a band that rolls down either.

The column-vector layout fares no better: it makes vertical bands.

The observed band:

- about 40 levels deep (after fail_snow.pp: saturation -100, contrast +50);
- rolls down at 300 to 370 px/s, one pass every ~2.1 s.

A pass every ~2.1 s needs the band's texture axis to cover about one repeat per screen height, scrolling at about 0.016 per frame. No key slope fits that. The y slopes are 0.04/frame (frames 0 to 153) and 0.076/frame (frames 250 to 500).

**So something not yet seen changes the input.** Candidates, most likely first:

- (a) The material setup scales the texture matrix for Xfm by the target size, or swaps / flips an axis.
- (b) The band comes from another draw: `white_static.mask` or the fail_snow PostProc noise and flicker.
- (c) The anim plays at a rate other than 30 frames per second.

**Plan for settling it.** It takes about 20 minutes once a song plays without stalling.

1. Fail a song in a video venue: Quickplay, Expert, no No-Fail, play nothing.
2. Touch `xn/trace.req` twice, about 0.5 s apart, about 1 s after the static appears.
3. For each ScreenMask draw (4 vertices, after the scene):
   - print R0/R1 (vertex constants 20 and 21) with `c49/an.py <pkl> consts N`;
   - print the vertex UVs with `ppfx/xtrvb.py`.
4. From the two frames, R0/R1 give the exact composition. Their change between the frames gives the scroll rate.
5. If R0/R1 contain only the stored matrix, the band is in another draw: compare the blend state and texture of the draws.

**Session note (2026-12-28):** The run for this trace stalled. In We Got the Beat, the song clock froze at the strikeline after about 10 s, while the machine had load average 7 from other jobs. RESTART then hung on the pause screen. Do this trace on an idle machine.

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
