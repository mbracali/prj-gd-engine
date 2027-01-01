# r72 spec - gd08 character normal maps, skin shader, skin composite

These are behaviours, data-file fields and rules you can implement. Evidence is in r72/notes.md. The rules are ordered by visual impact.

**Reference shot:** battery, big_club_06, 4 parts, autoplay, GD08_FORCE_SHOT=coop_v_c07.shot, GD08_HUD=0 GD08_TRACK=0, 1440x810, song time 72.0 s (and 75.5 s). Runner: r72/run.sh NAME AT [VAR=val ...].

**Regions:** (x0, y0, x1, y1) in that frame.
- forehead (780,160,900,230)
- cheek (980,420,1080,520)
- jaw (1050,560,1140,650)
- neck (900,640,1100,700)

**Scripts:**
- r72/py/nang.py: angle between the normal-mapped normal (GD08_DBG_POS=3) and the vertex normal (GD08_DBG_POS=4).
- r72/py/pix.py: per-pixel prediction from the disc normal map through the uv debug view (GD08_DBG_POS=7).
- f13/meas.py: jaw/neck clipping and plateau.
- r72/py/acc.py: forehead and neck-line luma.

## 1. On skin-composite draws, only the composite is V-flipped. The normal and specular maps are not. (Highest impact; the cause of the jaw strip, the neck line and the forehead mark.)

**What the original does.** Every band draw uses one texture coordinate for every map: the mesh uv through the material's texture transform. In all traced frames that transform is the identity. The skin composite, the *_norm map and the *_spec map are all sampled at that same uv. The console's composite is top-down, like the disc textures.

**What ours does today.** The composite is a render target stored bottom-up, so ours flips V for it (v -> 1 - v). But the flip goes into the material's texture transform, and every texture of the draw shares that transform.
- So on every draw whose diffuse is a runtime skin composite (the heads, torsos, arms and legs of every member), the normal map and the specular map are sampled at (u, 1 - v), upside down.
- On top of that, the shader rotates the tangent-space normal by the same transform, which negates its second component.
- Effect: under the jaw and on the neck (true v 0.75-0.85) ours reads the head map's top rows (v 0.15-0.25). That area holds the painted, unused regions with values (0,0), i.e. normals tilted up to 90 deg.
- Those normals catch the rim light and give the hard bright strip along the jaw and the line on the neck. Ours also loses the real eye, lip and nose relief.
- The forehead gets the eye-socket relief, which is the mark.
- The torso, arm and leg composites have the same fault: their *_norm and *_spec maps are read upside down. This is the expected cause of the line between neck and chest and of the odd colouring on arms and chest. The specular map enters squared, see rule 4.

**Rule.**
- The V flip of a runtime-rendered texture applies to that texture's lookup only.
- The normal map, the specular map and any mask texture of the same draw use the unflipped mesh uv (material texture transform only).
- The tangent-space normal is never rotated by the flip.
- Simplest form: give the composite its own uv (or flip in its sampler), or render the composite top-down so no flip is needed.

**Data proof (r72/flip_sheet.jpg).** On the head2 mesh with the disc head_head2_diffuse, the unflipped uv gives a correct face. The flipped uv puts the eyes on the forehead. The disc maps are top-down for the mesh uvs.

**Check A (normals, GD08_POST=0, 72.0 s, py/nang.py on DBG_POS=3 vs 4):**

| region | today | limit |
|---|---|---|
| jaw | mean 28.1 deg, 35 % of pixels > 25 deg | mean <= 6 deg and <= 3 % |
| neck | mean 11.8 deg, 17 % > 25 deg | mean <= 6 deg and <= 3 % |
| forehead | | mean <= 6 deg |
| cheek | | mean <= 6 deg |

**Check B (prediction, py/pix.py with a DBG_POS=7 frame):**
- Today, the measured jaw tilt (28.1 deg) matches the prediction "sampled at the shown v" (26.3 deg). The prediction "sampled at 1 - v" (what the original reads) gives 1.5 deg.
- After the fix, the measured jaw and neck mean tilt must be within 3 deg of the "original" prediction.
- Note: DBG_POS=7 shows the flipped uv, so after the fix this script must sample at the true uv. Swap which prediction it calls the original.

**Check C (lit, post off and on, f13/meas.py):**
- At 72.0 s and 75.5 s: jaw clip <= 5 %, neck clip <= 5 %, jaw plateau <= 15 px.
- Today 75.5 s gives 27 px post on and 32 px post off, so it fails.
- In the lit post-off 72.0 s frame, the strongest 3-px vertical luma jump across the jaw/neck band (x 940..1060, rows 560..760; py/acc.py) must be <= 20. Today: median 18.1, max 36.5.

**Check D (torso, after the fix):**
- Take a drummer or guitarist close-up with bare arms and chest (f13 shots cu_d_c01, cu_g_c01; the band is random per run, so pick a run whose member is unclothed).
- Over the arm and chest skin, the share of normal-mapped pixels tilted > 25 deg from the vertex normal must be <= 3 %.
- With GD08_POST=0, no pixel cluster of more than 50 px on bare skin may have luma >= 250 under a light of colour <= 1.

## 2. Character normal-map decode (all band materials with a *_norm map; the skin and clothes shaders share it).

- **Format.** The *_norm textures are two-channel block-compressed (Tex encoding 32 = ATI2 / BC5; the GPU format is the console's two-channel normal-map format). The first 8-byte block of each 16-byte block is R, the second is G. On disc, each 16-bit word is byte-swapped. Ours already decodes this way.
  - The full mip chain is stored linearly, largest first. Each level is the box-filtered half of the one above it (checked on head_head2_norm: levels 1-5 differ from a box-downsample of level 0 by 0.4-1.8 of 255).
  - Unsigned fetch, identity channel swizzle, no exponent bias. Wrap U/V, trilinear, all levels used.
- **Scale and bias.** a = 2 R - 1, b = 2 G - 1.
- **Z.** z = saturate(1 - a^2 - b^2). Use the squared terms and no square root. Ours uses clamp(1.35 - |a| - |b|), which is wrong: it flattens the relief, with about 40 % less tilt for small slopes.
- **Strength.** The tangent-plane terms are multiplied by a strength constant: x = s a, y = s b. z uses the unscaled a and b. In every traced band draw s = 1.0. Keep 1.0 unless a material field says otherwise; no field for it was found.
- **Frame.** N = vertex normal, T = vertex tangent (xyz), w = tangent handedness (the tangent's 4th float on disc, +1 or -1).
  - Skin all three in world space: N' and T' are the bone-weighted matrix times N and T. Do not normalise them in the vertex stage.
  - B' = cross(N', T') x w.
  - n = normalize( x B' + y T' + z N' ). R goes along B' and G along T'.
  - The interpolated N', T', B' are not normalised in the pixel stage. Only the final sum is normalised. Ours normalises each vector when the material's `normalize` field is on. Harmless either way, but the original does not.
- **Mesh data (checked on head2).**
  - |T| = 1 and T is perpendicular to N.
  - w is +1 or -1 (7.7 % of vertices are -1).
  - T follows the direction in which u increases (median cosine with dP/du = 0.97).
  - B' = cross(N, T) w follows increasing v (cosine 0.99).
  - So R holds the slope along v and G the slope along u. Ours already pairs R with B' and G with T'. Keep that.
- **Texture transform.** If a material's texture transform is not the identity, its rows act on the object-space frame before skinning:
  - T_new = m00 T + m01 B + m02 N
  - N_new = m20 T + m21 B + m22 N
  - B is then rebuilt from N_new and T_new after skinning.
  - Ours instead multiplies the decoded normal by the transform's 3x3 matrix. That is the same for the identity but transposed otherwise. A render-target V flip must never enter this (rule 1).
- **Check (unit, offline):**
  - Decode head_head2_norm level 0 at texel (row 160, col 16): (181,158) gives a = 0.420, b = 0.239, z = 0.767.
  - The flat value (128,128) gives z = 1.0 (to within 1/255).
  - Pixel (0,0) gives z = 0, n = normalize(-B' - T').
- **Check (frame):** after rules 1 and 2, the cheek mean tilt (rule 1 check A) rises towards the "original" prediction of py/pix.py (2.5 deg today; ours 3.0). The eye, lip and nose relief becomes visible in the DBG_POS=3 view.

## 3. Skin lighting: all lights index the ramp by half-Lambert. Revert the plain-N.L rim.

- **Rule.** Each of the up to 7 directional lights i of the band environ contributes ramp(0.5 N.L_i + 0.5) x colour_i. The ramp is skinshader.tex, 1024x8, clamped, single level. It is read along its middle row, at v = 0.5.
  - L_i is the unit direction towards the light. The rim is no exception.
  - The sum is multiplied by the material colour. The ambient term is material colour x environ ambient.
  - The diffuse result is then (light sum + ambient) x composite x intensify (1.0).
- **Light colours above 1 are normal on band skin in the original.** Traced skin draws show the 2nd/3rd light at 1.83-2.42 and 3.0 0.40 2.73 and 3.83 3.15 0.91.
  - So the 3.0 rim from unhued presets is not a bug in itself.
  - f13's plain N.L rim (GD08_RAMP_PLAIN default = light 2) does not match the original and must go back to half-Lambert for every light.
  - The hard jaw strip it was meant to hide is rule 1.
  - The 3rd light also differs per member within one frame, e.g. 2.15 1.59 0.58 on one member and 0.18 0.41 1.33 on another. Keep per-member light selection as it is.
- **Check:** with rule 1 done and GD08_RAMP_PLAIN unset (all half-Lambert), check C of rule 1 must still pass at 72.0 s and 75.5 s, post on and off.

## 4. Skin specular

- **Rule.**
  - Two lights give the highlight: the first two directional lights (key and fill), not the rim. Ours today uses the first light only.
  - For each: (saturate(V . R_i))^p x colour_i, with R_i = 2 (N.L_i) N - L_i and V the unit vector to the camera.
  - p = max(spec map alpha x specular_power, 0.5). Ours clamps at 0.1.
  - The sum is multiplied by (spec map rgb x specular_rgb) squared, i.e. that product applied twice. Ours applies it once.
  - The specular is added after the diffuse. The output alpha is not 1: see rule 5.
- **Material values** (traced and from data): skin specular_rgb 1 1 1, specular_power 30.
- **Check (unit):** spec map texel rgb 0.5 with specular_rgb 1 gives a 0.25 highlight scale (ours today 0.5).
- **Check (frame):** on the vocalist close-up, post off, no specular clipping (>= 250) on the forehead region at 72.0 s.

## 5. Skin pixel output

- The colour is diffuse + specular as in rules 3 and 4. There is no fog, no environ colour adjust and no shadow map on skin draws.
- The output alpha is the bloom key: saturate(r k0 + g k1 + b k2 - k3).
  - The scene's bloom weights in the traced frames were 0.333 0.333 0.2745 and 0.333, or 0.5 0.5 0.41 and 1.0.
  - This is the same key the other band shaders write. Check that ours writes it on skin too, or that its bloom pass derives it the same way.
- An optional whole-draw blend towards a constant colour by 0.8 exists behind a boolean. It was off (colour 0) in every traced band frame. Do not implement it.
- The two-colour skin variant (head_naked, legs_skin) multiplies (light sum + ambient) by mix(colour, colour2, composite alpha). The composite alpha is 1 on the console, so the result is colour2. f13 already does this. Keep it.

## 6. Skin composite and tattoo overlays [partly OPEN]

**Known.**
- Head and torso composites are drawn with the same skin shader and the same constants: head and torso material colour 1 1 1, same lights, same ramp. So nothing in the shader makes the neck junction differ.
- The composite holds the tattoos. The band draw binds no tattoo texture.
- On the console the composite is block-compressed (opaque), single level, wrap, linear.
- The proxy materials draw each overlay pass (skin_*_overlay, head*_patch) with Mat blend 7 and alpha 0.4 / 0.7 / 0.9.
- Ours maps blend 7 to (ONE, INV_SRC_ALPHA) and does not scale rgb by alpha.
- The patch targets are cleared to 0 and stickers are alpha-blended in. So their rgb is already alpha-premultiplied, and blend 7 = premultiplied over is consistent with that.

**Not settled.** Whether the overlay's material alpha (0.4 / 0.9) also scales its rgb. No premultiplied-blend draw appears in any original trace (the composites are built while loading). Settle it with an in-port A/B first:
- **Check:** with a member who wears tattoos, compare GD08_SKINDUMP composites with and without GD08_SKINSKIP=skin_left_arm_overlay,skin_right_arm_overlay,skin_chest_overlay. Where no tattoo sticker lies, the composite must not change: mean abs diff <= 1 of 255 outside sticker rectangles. If it changes, the overlay adds colour where the patch alpha is 0. That is a bug whichever way the alpha question resolves.
- **Neck seam check** (after rule 1): along the head/torso junction in a post-off close-up (vocalist shot, neck region), the mean abs colour difference between 5-px bands just above and below the seam must be <= 6 of 255. In the raw composites (GD08_SKINDUMP), the median skin tone of head vs torso away from the eyes and lips must be within 6 %.

## Keep as is

- BC5 channel order (first block = R), the 16-bit byte swap, mip levels, wrap/trilinear sampling of normal and specular maps.
- R paired with cross(N, T) x w and G paired with T.
- The two-colour tint by the diffuse alpha (f13 rule 1) and composite alpha = 1 (f13 rule 3).
