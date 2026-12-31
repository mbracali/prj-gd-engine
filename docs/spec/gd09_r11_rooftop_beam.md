# gd09 r11 spec: why Rooftop shows no beam "shaft"

Clean-room behaviour spec. Evidence tags: [C code] = read in the executable's analysis export;
[C trace] = seen in a GPU frame trace of the original running in Xenia; [C data] = read in the disc's
venue files; [M] = measured from frames; [I] = inferred.

## 1. Rooftop spotlight beam

### 1.1 Short answer

Neither candidate cause is right. On Rooftop the original queues the beam, draws it, and the result
shows on screen. The camera sits inside the cone, so the beam does not read as a shaft. It shows up
as a fairly even, blue-tinted lift over the whole frame, strongest in the sky. That lift is the
reason the original's sky is a bright blue (about 175,209,244) and not the darker grey-blue of the
sky texture on its own. The "no beam" reading came from looking for a shaft.

- (a) Cull state: ruled out. The beam pass culls the OPPOSITE winding to ordinary meshes. So it
  draws the faces of the cone mesh that face away from the camera: the far wall from outside, and
  the whole wall around you from inside.
- (b) The "on" flag: ruled out. It is set when a spotlight is created, and only a light preset can
  clear it. Rooftop has no light presets. The gameplay camera shots also put the spotlight in their
  SHOW list.
- In both traced frames (one looking down, one looking flat at the sky) there is exactly one beam
  draw with the cone pixel shader and valid constants.

### 1.2 The Rooftop data [C data]

- The venue has three spotlights and one SpotlightDrawer:
  - `Spotlight.spot` is showing by default. Intensity 1, colour (0.435, 0.506, 1.0). Beam: cone,
    shape 0, length 1600, top radius 850, bottom radius 1650, brighten 1, expand 1, cross-section
    `light_beam_x_section_3.tex`, material `spotlight.mat`, no target.
  - `Spotlight_cam.spot` and `Spotlight_outro.spot` are hidden by default.
  - `SpotlightDrawer.sd` is showing. total 1, base_intensity 1, smoke_intensity 0.6,
    half_distance 250, colour (1, 1, 1, 1).
- There are no LightPreset objects in the Rooftop milo, in `street_geom`, or in any `world/shared`
  milo. Nothing drives this spotlight's intensity, colour or "on" flag from a preset.
- Camera shots carry a hide list and then a show list (each one is a count, then names).
  - Gameplay shots: hide `birds_others.grp`, show `Spotlight.spot`. 212 shots list it like this.
  - Crowd close-ups: hide the four band members, show the detailed crowd and
    `Spotlight_outro.spot`.
  - So during gameplay the main spotlight is showing.
- Each gameplay shot also stores a transform for `Spotlight.spot`, so the light's position moves
  per shot. The height of the light's own position seen so far: 850, 1050 and 1100. In the traces,
  the cone's apex sits at z 2719 and 2744.

### 1.3 Queue rules (confirms r10 2.4) [C code]

- A spotlight is queued for a beam when all three of these hold:
  - its packed colour bytes (intensity x r, g, b, each x 255, as bytes) are not all zero;
  - its "on" flag is set;
  - it is showing.
- "on" starts SET when a spotlight is created. Only the light-preset update clears it, and only
  when two things are true: the spotlight has the "animate position from preset" flag, and the
  preset key's spotlight entry lacks its target-present bit. No other code clears it.
- The same flag also gates whether the spotlight's target is used.

### 1.4 The beam pass render state [C code + C trace]

Per queued spotlight with beam length > 0, cone shapes (0, 1):

1. First the cut-out sub-pass runs. It has its own state and culls nothing.
2. Then the pass sets the "beam cull mode" to 3 and draws the spotlight's beam mesh with the cone
   shader.

How the material code turns the cull mode into a device cull:

| Case | Device cull |
|---|---|
| Ordinary material, single-sided flag set | clockwise faces culled (the normal back-face cull here) |
| Ordinary material, flag not set | no culling |
| Beam cull mode 3, or the depthvolume shader family | COUNTER-clockwise faces culled, the reverse of ordinary meshes |
| Beam cull mode 2 | clockwise culled |
| Beam cull mode 1, or while the cut-out sub-pass flag is on | no culling |
| Beam cull mode 0 | left as it was |

- Shapes 2, 3 and 4 draw with mode 1 (no culling). After the beam list the mode goes back to 0.

What the trace shows for the cone beam draw (both frames):

- Primitive: a triangle list of 180 indices (60 triangles).
- The polygon-mode register has the reversed cull. The ~95 ordinary single-sided draws in the same
  frame all use the normal setting.
- Depth test OFF. Blend ONE + ONE (additive). Colour mask RGBA.
- The target is 640 pixels wide (half of the 1280 frame), not multisampled.
- Right after it comes a copy of the beam buffer out of the render memory. Do not count that as a
  second beam. Then two quad passes, with the same shader and a copy after each: the H then V blur
  of r10 2.4.

Rule for our engine: draw the cone mesh with the culling reversed relative to ordinary meshes (draw
the faces that face away from the camera), with no depth test and additive blending. Clip against
the scene only through the shader's scene-depth limit (r10 2.2 step 3). With the camera inside the
cone, every pixel whose ray leaves through the cone wall gets a fragment.

### 1.5 Traced constants, Rooftop [C trace]

Frame 1, looking down at the roof:

- c10 (camera) = (-38.2, 8.6, 173, 1)
- c25 = (-45.15, -76.64, 2719, 1/3300)
- c26 = (0, 0.0326, -0.9993, 3300)
- c27 = (7.0, 85.3, -2546, 1)
- c28 = (1.059, 2902, -2.15e6, 0.8)
- c29 = (850, 1650, -2719, 580.7)
- c30 = (-0.065, 0.343, -0.937, 156.7)
- c82 = (0, 1e-4, 0, 0)
- c86 = (0, 0, 0, 0)
- c87 = (167.1, 50.2, 2.14, -5577)
- c88 = (-166.8, -52.2, -2.21, 5535)
- c89 = (10, 10000, 1.111, 0.111)
- c90 = (3.482, 4.047, 8, 1)
- c91 = (0, 250, 0, 1e-4)
- c9 = 0.125 (all four)

Frame 2, looking flat across the roof at the sky:

- c10 = (-16.7, -372.2, -0.8, 1)
- c25.z = 2744
- c27 = (28.5, -295.6, -2745, 1)
- c30 = (0.020, 0.996, 0.075, 371.3)
- Everything else is the same as frame 1.

What this shows:

- The beam points straight down: d = (0, 0.033, -0.999), apex about 2720 to 2745 up, full length
  3300, cos^2 of the half-angle 0.8 (atan(1650/3300) = 26.6 degrees). This matches r10 2.3 for
  rT 850, rB 1650, L 1600.
- The camera's angle to the axis gives cos^2 0.98 to 0.9997, above 0.8: the camera is INSIDE the
  cone.
- c86 = 0, because the camera looks along the beam axis (r10 2.3), so the cross-section blend is
  off (X = 1).
- c90 = colour x 8 (intensity 1, brighten 1).
- Composite pass constants in the same frames: c82 = (0.01, 0.00594) and c91.x = 32. This matches
  r10 2.4 for base 1, smoke 0.6, total 1.

### 1.6 What the beam adds to the sky (check) [M + I]

The r10 2.2 shader, run on the frame 2 constants:

| Ray | F | G | Beam buffer (before clamp) |
|---|---|---|---|
| Straight ahead (exits the wall about 1716 out) | 0.13 | 0.87 | (0.40, 0.46, 0.91) |
| 20 degrees up | 0.22 | 0.86 | (0.65, 0.75, 1.49) |
| 40 degrees up | 0.30 | 0.84 | (0.86, 1.00, 1.98) |

- After the composite, scene + beam x (0.01 + 0.00594 x dens) x 32 adds about:
  - +32..70 red, +38..82 green, +75..82 blue with a density sample of 0;
  - up to +52..112, +60..130, +119..130 with a density of 1.
- Sky, top 150 rows, median of each frame:

| Frame | Sky (r, g, b) |
|---|---|
| Original, s20 reference | (175, 209, 244) |
| Original, traced shot | (179, 214, 254); blue saturated |
| Ours, beams off (drawer zero) | (103, 133, 145) |
| Ours, beams on | (226, 240, 255); white |

- Original minus ours-without-beam is about (+72, +76, +99), inside the predicted range.
  So the original's sky colour already includes the beam.
- Ours adds about (+123, +107, +110): too much, mostly in red and green, so it goes white instead
  of blue. The cause is on our side, in the beam maths or the composite. It is not the cull or the
  queue. Follow r10 2.5: gd09's own cone shader, apex-based constants, blur.
- Caveat: our no-beam sky can differ from the original's for other reasons (bloom, grade), so treat
  the match as consistent with the conclusion, not as proof of it. The trace (1.4, 1.5) is what
  shows the beam is drawn.

### 1.7 Rules to carry into the engine

1. Do not hide or skip the Rooftop beam. It must be drawn.
2. Cone beams: reverse the culling relative to ordinary meshes, no depth test, additive, into the
   half-width beam buffer. Then the 5-tap H and V blur, then the composite with
   c82 = (base x 0.01, smoke x 0.01 x (1 - base x 0.01)) and c91.x = total x 32.
3. "on" starts set. Clear it only from a preset (1.3).
4. Apply each camera shot's show list and hide list to spotlights too. Gameplay shots on Rooftop show
   `Spotlight.spot`; crowd shots show `Spotlight_outro.spot`. Apply each shot's stored spotlight
   transform.
5. Objective check: on Rooftop gameplay with sky in view, our sky should come out near
   (175, 210, 245) (blue, not white). With beams off it should come out near our current
   (103, 133, 145).

### 1.8 Budokan roof and stands black, floor slab hard-edged

Not researched in r11 (out of time).
