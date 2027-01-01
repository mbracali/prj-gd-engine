# gd09 r13 spec: Rooftop flat-shot sky (post chain, beam colour, bloom mask), Budokan roof / stands

Clean-room behaviour spec. Tags: [C trace] = read in a GPU frame trace of the original (Xenia);
[C replay] = the trace replayed on the GPU with a texture shown at a chosen draw; [C shader] = read from
the shader microcode on the disc; [M] = measured; [I] = inferred.

Evidence: r12's Rooftop traces (Don't Let Me Down; the flat sky shot is the third pair, George in front
of the glass house, score 8,467), one new Budokan trace (Paperback Writer, guitar, opening wide shot),
and build runs (seed 4, s16; Budokan with env logging). Tools: ~/gd-scratch/gd09/r13 (mget.py reads
memory records, td.sh replays a trace and shows a texture, fetch.py / consts.py / envs.txt dump
per-draw state, kmod.py models the beam term, roofl.py computes per-vertex light from a traced draw).

## 0. Trace method that works for render targets

- A trace starts with a download of every GPU-written memory range. A frame's work spans two traces:
  the first holds the scene draws and the scene resolve, the second the beam pass, the bloom and the
  post. So the second trace's start download holds THIS frame's resolved scene and depth (r12 read
  the wrong file, hence "stale"). Some of those ranges are reused later in the frame (the top rows of
  the scene and parts of the depth hold other data), so use regions away from them.
- Replaying the second trace with the dump tool's stop point and "present this texture" option shows
  the real beam buffer and post output at any draw. With the presenter the scene came out within
  1 level of the raw memory, so the presenter adds nothing.

## 1. Rooftop flat-shot sky

### 1.1 Post chain after bloom: exact formula [C shader + C trace + C replay]

The Rooftop post shader is the variant WITHOUT vignette (matched byte for byte to the trace). Per pixel:

1. Depth of field: a = clamp(|z * c24.x + c24.y|, c24.z, c24.w), z = 1 - depth texture value.
   S = hiRes + (loRes - hiRes) * a (the scene and the quarter-size blurred copy; alpha the same way).
   Rooftop c24 = (5.6 .. 16, -4.4 .. -13, 0 or 0.2, 1) per shot; the sky (z = 1) always gets a = 1.
2. Bloom: B = L0 + L1 + L2; Sc = 1 - (1 - S) * (1 - B * K), K = c6.rgb = (0.75, 0.3765, 0).
3. Beams: C = Sc + beam * (dens.x * c82.y + c82.x) * c91.x. Rooftop: c82 = (0.01, 0.00594),
   c91.x = 32, density map black, so C = Sc + 0.32 * beam. C is NOT clamped here.
4. Film grain: n = n0 * n1 per channel, two samples of the noise map:
   n0 at (uv + c112.xy) * (c113.x, c113.y), n1 at (uv + c112.zw) * (c113.x, c113.y) * c113.z.
   Rooftop c113 = (12, 8, 1.359, 0.6); c112 = four random phases per frame.
   overlay = 2 * C * n where C < 0.5, else 1 - 2 * (1 - C) * (1 - n) (per channel).
   G = C + (overlay - C) * w, w = c113.w = 0.6.
5. out = ColorXfm(G) (rows c92..c94, applied to (G, 1)), then the 8-bit target clamps to 0..1.

c63 = (0.35, 0.35, 0.35, 4) is NOT read by this shader (it belongs to the scene shaders' constant set);
there is no vignette, no levels and no other step on Rooftop. c123 (vignette) is set but unused.

The build's composite already has this order and these formulas (DOF, screen bloom, unclamped beam add,
overlay grain mixed at the intensity, ColorXfm). Check against the replay: raw scene sky (194, 230, 254)
plus the traced beam gives (241, 255, 255) by the formula; the replayed post output is (240, 254, 254).

Noise map: 512 x 512, grey (all channels equal), mean 0.502, standard deviation 0.10, smooth
(neighbouring texels correlate 0.86). The product n has mean 0.25, so the grain darkens: for C >= 0.5
the mean result is about 1.3 C - 0.3. The build's fallback (64 x 64 uniform white noise) has the same
mean but about 3x the spread; use the disc map if the PostProc names one, else a map with these
statistics [I: which disc file it is was not identified].

### 1.2 The original's beam in a flat shot [C replay + C trace]

- Beam buffer: 8-bit RGBA, half size (640 x 360), so each channel clamps at 1. Blend ONE / ONE.
- Flat-shot frame: c90 = (3.482, 4.047, 8), c86 = 0 (no cross-section), c91.y = 250, Lfull 3300,
  camera about 90 units from the axis, below the light. Replayed beam buffer in the sky:
  (131, 152, 254) = (0.51, 0.60, 1.00): X F G H = 0.148, blue clipped. The beam is blue because only
  blue clips.
- The r10 formula with these constants predicts 0.12 .. 0.20 for this camera (kmod.py), which
  matches. For the build's seed 4 s16 camera ((-719, -104, 136), apex (-45, -77, 2599)) the same
  formula gives 0.14 .. 0.29. The build's numbers fit 0.2 (below), so the beam maths is NOT the error.

### 1.3 What is wrong: the sky must not feed the bloom [C trace + M]

- Scene-target alpha (the bloom mask) in the sky is 0 (median 0, mean 12 / 255 over the sky).
- The sky dome, the cloud layers, the city skyline and the sunny-parts layer are drawn with colour
  writes RGB only (alpha write OFF). So the alpha stays at the cleared 0 and the sky adds nothing to
  L0. The build computes the mask from the final colour for every pixel (lum / 3), so the sky blooms
  and the K tint (0.75, 0.38, 0) adds red and green.
- Model with the 1.1 chain and the build's scene sky (135, 165, 199), mean grain:

| beam X F G H | no sky bloom | sky bloom B K = (0.2, 0.1, 0) | build measured |
|---|---|---|---|
| 0 (beams off) | 100 133 155 | 129 146 157 | 132 148 153 |
| 0.15 | 162 203 248 | 191 215 251 | |
| 0.20 | 180 223 251 | 210 236 254 | 208 233 247 (beams on) |

  The build matches the "sky bloom" column both with beams off and on. Without the sky's bloom it
  gives about 165 .. 180, 205 .. 223, 248 .. 251 against the target 175 210 245.

RULE (fixes red +35, green +20): carry the scene's bloom mask as a stored per-pixel value, cleared to 0
each frame. Only draws whose alpha write is enabled set it (value = sat(dot(rgb, (0.3, 0.59, 0.11) / T)),
T = max(threshold, 1), as r10 3.1). Draws with alpha write off keep what is under them. The bloom's
level-0 taps use that stored mask, not one computed from the final colour.

Which draws write alpha (both traces):

| Draw kind | Blend | Alpha write |
|---|---|---|
| Opaque lit scene geometry, characters, instruments | opaque | on |
| Sky dome (sky_box_clouds), 3 cloud layers, city skyline | src-alpha / inv-src-alpha | off |
| Sunny-parts cloud layer | src-alpha / one | off |
| Sun-ray particles (cloud_sun_rays, 20 quads, 256 x 512 texture) | src-alpha / one | on, with alpha combined by MAX |
| Crowd impostors (Budokan 250 draws, Rooftop many) | opaque, unlit | off |
| Fur shells, additive glows, other alpha-blended props | blended | off |
| Some unlit opaque meshes with ambient forced to 1 (Budokan) | opaque | on (12 draws) and off (14 draws) |

[I] The flag is per material (two unlit additive draws with the same blend differ). The build's Mat
decoder already reads an alpha-write field; use it, and treat opaque lit materials as writers. At
least the sky, cloud, skyline and crowd-impostor materials must not write.

Confidence: high that the sky's bloom is the +35 / +20 (data fit within 3 levels on both build
states, sky alpha 0 and RGB-only writes read in the trace); medium on the general per-material rule.

### 1.4 Secondary differences (small)

- Grain noise map statistics (1.1). Mean effect zero; spread differs.
- Sky colour in the scene: the original flat-shot raw sky reads (194, 230, 254) where it faces the
  bright clouds; not comparable to the build's shot (different region). Not checked further.

## 2. Budokan (Paperback Writer)

### 2.1 Lighting formula: same as the build [C shader + C trace]

Venue lights are evaluated PER VERTEX (lit variants; the pixel shader multiplies the texture by the
interpolated light):

    light = diffuse.rgb * (ambient.rgb + sum_i colour_i * att_i * sat(dot(Lhat_i, Nw)))
    att_i = sat((range_i - d_i) / (range_i - falloff_start_i))

uploaded as w = -1 / (range - falloff_start) and colour.w = range / (range - falloff_start)
(skylight: range 900, falloff_start 85 -> -1/815 and 1.104). Both factors are clamped. Nw = the world
transform's 3x3 times the vertex normal, NOT renormalised.

The light data the build logs for Budokan's envs equals the trace exactly (positions, ranges,
falloff_start, colours, colour owners): ceiling.env, seating.env, seating_low.env, floor.env,
floor_tv.env, crowd_mesh.env (its light rides on the camera).

### 2.2 Which draws are the roof and the stands [C trace]

World bounds from the traced vertex buffers:
- Roof: one draw, ceiling.env, z 1511 .. 2101, radius 2437. Its world transform is SCALED
  (x, y by 0.358, z by 0.141, rotated about z). Ambient 0.
- Upper stands: seating.env draws, z 734 .. 1527; ambient (0.024, 0.039, 0.043).
- Lower stands: seating_low.env, z 183 .. 770; ambient 0.
- The crowd in the stands: 250 impostor draws, crowd_mesh.env ambient (0.286, 0.294, 0.306) plus the
  camera light (1, 1, 1, range 625, falloff_start 225). Drawn unlit-style, alpha write off.

### 2.3 What the original gives there [C trace + M, roofl.py]

- Roof normals point down and inward (10:10:10 packed, z mean -0.55). Per-vertex light, with the
  unnormalised transformed normal: lit on 37% of vertices, mean 0.07 at the centre falling to 0 at
  the rim (0.05 average). With normals flipped: 0.002 (black).
- Upper stands: mean vertex light about 0.04 (ambient 0.035 + little from the lights); lower stands
  about 0.03 at the inner rows, 0 further out. So the stand STRUCTURE is dark in the original too; what
  reads as lit stands is the crowd impostors (ambient 0.29 + camera light) and the unlit lamp meshes'
  bloom (r9 2.2).

### 2.4 Answer [confidence: medium-low]

The lighting maths and the light data are not the cause. The roof is black in the build when its
normals end up facing away from the lights (outward / up): the original's roof gets light only because
its stored normals face down and in. Check, in this order:
1. The roof's normal orientation in the build (decode of the mesh normal, the sign after the world
   transform, any flip for a mirrored or scaled transform). With correct normals expect a dim centre
   (about 0.05 .. 0.07 x texture) fading to black at the rim, not uniform black.
2. Do NOT renormalise the transformed normal: the roof's scaled transform makes the original's roof
   about 3 to 7x dimmer than a normalised result. (Renormalising makes it brighter, so it is not the
   cause of black, but it is a fidelity rule.)
3. The crowd impostors: ambient 0.29 from crowd_mesh.env plus the camera-attached light; if the build
   draws them black or not at all, the stands read black.
4. Ambient is forced to (1, 1, 1) for some materials regardless of the environ's ambient (floor and
   stage draws with env ambient 0 show 1 in the trace, with the env's lights still uploaded).
   [I] Probably the materials with use_environ off; the build should give such materials full
   ambient.

Hard-edged slab under a beam: NOT answered. The new trace held the scene half only (the beam pass is
in the following trace, which was not written). r12's reasoning (open bottom of the old mesh) stands;
re-check the build's Budokan floor shots now that the caps are in.

## 3. Change list for the build

1. Bloom mask: stored per pixel, cleared to 0, written only by alpha-writing draws (1.3). Sky, clouds,
   skyline, sunny parts and crowd impostors never write it. Expected Rooftop flat sky about
   165..180, 205..223, 248..251 (target 175, 210, 245).
2. Keep the beam maths, the composite order and the grain formula (all confirmed). Optional: a grain
   map with the original's statistics (mean 0.5, standard deviation 0.1, smooth).
3. Budokan: check roof normal orientation; keep per-vertex style results; do not renormalise the
   transformed normal; give use_environ-off materials ambient 1; check the crowd impostors' lighting.
