# gd09 r10 spec: extra camera cuts, Rooftop beam, bloom combine

Clean-room behaviour spec for the gd09 build agent. Confidence tags: [C] confirmed (code or data read
directly), [I] inferred, [Q] open. Shader names and variant keys refer to the game's own shader
archive (`ark/xbox_shaders`), which the engine already reads for other passes.

Priority order: 3 (bloom, certain and easy) -> 2 (beam) -> 1 (cuts: mostly audit-tool work).

---------------------------------------------------------------------------------------------------

## 1. Extra camera cuts

### 1.1 Result: the original has no other cut source during gameplay [C code, C measurement]

Every gameplay cut in the original goes through the P9 director, and the director cuts only when:
1. a script forces a shot (`force_shot`, debug/test only during play);
2. the shot-dirty flag is set and the director is not locked and no free camera is active.

The shot-dirty flag has only three writers:
- the `shot` property setter (the song.anim `shot` keys; every key-index change, even if the
  category repeats);
- making a new dir current (venue / minivenue / scene switch from a scenetrigger);
- a debug "forced configuration" setter (development only; it also re-places the band).

Nothing else asks the camera manager for a new shot. There is no minimum/maximum shot time, no
beat, section, star-power, streak or solo rule, and no per-shot sub-cut timer in the P9 path. The
script `shot_over` handler re-picks only for INTRO_VENUE and OUTRO_MULTI (WIN/LOSE/OUTRO_VENUE end
the game). The engine's C16 behaviour (follow the keys, no re-pick at shot end, configuration keys do
not cut) is correct, and should NOT be changed back.

Hard cuts inside one shot do exist, but only from shot data that the engine already plays:
- a keyframe followed by a zero-length blend (instant jump to the next keyframe);
- `next_shots` chains (9 shots on the disc);
- the shot's own event list (EventTriggers fired at shot-relative times; they change lights/props,
  not the camera).

### 1.2 Why the audit counted more cuts in the original [C measurement]

Audit method: the c16 `motion.py` (2 fps frames, a cut = frame-to-frame normalised correlation below
0.25, HUD and highway masked), original recordings a1/a2, ours from `full/<song>` with the c16 log.

| Song | Orig detected | Ours detected | Ours shots actually started | Ours starts NOT detected in ours | ...of those, original shows a cut there |
|---|---|---|---|---|---|
| Hello Goodbye | 114 | 89 | 107 | 30 | 23 |
| I Want to Hold Your Hand | 75 | 54 | 64 | 15 | 13 |

- Our engine starts about as many shots as the original shows cuts (107 vs 114, 64 vs 75). The
  "missing" cuts are cuts we DO make that the detector does not see in our frames: consecutive shots
  in our render look too similar (dark or low-contrast frames, same framing after the round-robin),
  so the correlation stays above 0.25. In 23 of 30 (HG) and 13 of 15 (IWTHYH) such cases the
  original does show a visible cut at the same song time.
- With a 1 s tolerance only 8 original detections per song are left unexplained. About half of them
  are pairs of consecutive detections inside one shot (fast camera moves: the `fast_*` shots have
  6-7 keyframes with 10-frame blends; at 2 fps they read as cuts) and the rest sit 1-2 s after one
  of our cuts, which is the recording's timing drift (the Ed Sullivan recording is known to be about
  0.9 s off in places; the HG offset is about 0.25 s off at the chosen alignment).
- The original's shot ORDER is shuffled per session, so it may play a fast-move shot where we play
  a static one; that adds detections on its side only.

### 1.3 What to do

- Engine: no cut-logic change. [C]
- Audit: compare the engine's own shot-start log (GD09_SHOTLOG "shot started") with the original's
  detected cuts, not our detected cuts with theirs. Use a 1 s tolerance, or re-align per 30 s window
  to absorb the recording drift. Treat runs of two or more consecutive detections as one event.
- The visual similarity of our consecutive shots is a rendering issue (the DOF, bloom and lighting
  work), not a cut-logic issue.

---------------------------------------------------------------------------------------------------

## 2. Rooftop white sky: the spotlight beam pass

### 2.1 The engine runs Rock Band 2's beam shader; gd09 has its own [C data]

The game's shader archive holds a `depthvolume` family of 12 variants. The cone variant (variant key 0,
and key 0x1000 which is identical code) is 1952 bytes and has these inputs:

gDepthHalf c9, gCamPos c10, gSpotPos c25, gSpotDir c26, gSpotToCam c27, gConst_u c28, gCamDir c30,
gFogDensity c82, gXSectionStrength c86, gPlaneRight c87, gPlaneLeft c88, gZRange c89, gFogColor c90,
gFogRange c91; samplers gFogDensityMap s5, gFocalBlurDepth s9, gSpotXSectionMap s11, gFogDepth s12.

There is NO gRadii (c29) input. The engine's translated beam shader is the Rock Band 2 one (2352 bytes,
with gRadii c29 tests and the density map on s6). Its cone maths, its length/radius caps and its
cross-section use all differ from gd09's. The fix is to translate gd09's own cone variant (same
pipeline as the other translated passes) and feed it the constants in 2.3. Section 2.2 gives the
algorithm, so the translation can be checked against it.

Other variants: key 2 / 0x1002 (shape 2 beams), 4 / 0x1004 (shapes 3 and 4), and the 0x80xxxx keys are
short (164-172 bytes) depth-only variants. Every Rooftop/Budokan beam is shape 0 or 1, so it uses the
cone variant.

### 2.2 What gd09's cone shader computes, per pixel [C microcode, decoded]

Inputs: the clip position, and the world position of the beam-mesh fragment being shaded.

1. uv = clip.xy / clip.w * (0.5, -0.5) + 0.5 (screen position). Read the scene depth (s9) at uv.
   The depth is stored as 1 - z.
2. v = normalize(frag - camPos); fragDist = |frag - camPos|.
3. Scene view depth: z = (1 - depthTex)*c89.z - c89.w, zs = near*far / (far - z*(far - near)),
   with c89 = (near, far, 1, 0). Ray limit
   tMax = min(zs, fragDist). The ray NEVER goes past the beam-mesh fragment being shaded.
4. Infinite double cone about the axis through the apex c25.xyz with direction d = c26.xyz and
   cos^2 of the half-angle = c28.w. With cp = c27.xyz (camera minus apex), m = d.cp, vd = d.v,
   vc = v.cp:
   - A = vd^2 - c28.w
   - B = vd*m - c28.w*vc
   - C = m^2 - c28.w*|cp|^2
   - D = B^2 - A*C. If D <= 0 the pixel has no span (output 0).
   - t1, t2 = (-B -+ sqrt(D)) / A.
   - Keep only intersections on the forward nappe (axial coordinate d.(cp + t v) > 0). If one root
     is on the backward nappe, replace it with the open end (the ray enters or leaves through the
     open side, toward infinity). If the camera is inside the forward cone, the entry is t = 0.
   - Clamp both to [0, tMax]: tin <= tout.
   There is no top cap, no bottom cap and no radius test. The far end is bounded only by the falloff
   in step 7 and by tMax.
5. Entry and exit points Pin = camPos + v*tin, Pout = camPos + v*tout.
   View depths along the camera forward axis: zin = c30.xyz.Pin + c30.w, zout = c30.xyz.Pout + c30.w.
6. Depth span: S = 0.625 * (min(zout, zs) - min(zin, zs)) + 0.375 * (min(zout, zf) - min(zin, zf)),
   where zf is the view depth decoded the same way from the "fog depth" texture s12 (the cut-out depth,
   black8x8 when the light has no cut-outs, which decodes to the far plane: no effect).
7. Falloff from the APEX: fin = sat(1 - |Pin - apex| * c25.w), fout = sat(1 - |Pout - apex| * c25.w);
   F = 0.5 * (fin + fout).
8. Saturation: G = 1 - sat(hd / (|S| + hd)) = |S| / (|S| + hd), with hd = c91.y (the drawer's
   half_distance).
9. Cross-section: u = 2*a/(a + b) - 1, with a = frag.c87.xyz - c87.w and b = c88.w - frag.c88.xyz.
   X = (1 - c86.x) + c86.x * xsection(|u|, 0).x. (A BLEND toward the cross-section texture by
   c86, not a product.)
10. Density term (c82 in this pass is (0, 1/far, 0, 0), so it is 1): H = 1 - sat(sat((clip.w -
    c82.x)*c82.y) * (dens/(dens + c9.x) * c82.w + c82.z)), with dens = s5 sample .y and c9.x = 0.125.
11. Output rgb = c90.rgb * X * F * G * H, alpha 0. Additive into the beam buffer.

### 2.3 Per-beam constants (CPU side) [C code]

Notation: P = the spotlight's world position, d = its world y row (unit), L = beam length,
rT = top_radius*expand, rB = bottom_radius*expand, each multiplied by (1 - side_border*0.7) when
is_cone is false (top/bottom side border respectively). rMin = min(rT, rB).

- apexDist = rMin*L / (rB - rMin) when rB > 0, else 0. apex = P - d*apexDist. Lfull = apexDist + L.
- c25 (gSpotPos) = (apex, 1/Lfull). NOT the light position, NOT 1/L.
- c26 (gSpotDir) = (d, Lfull).
- c27 (gSpotToCam) = (camPos - apex, 1).
- c28 (gConst_u): x, y, z as below (not read by gd09's shader; keep them for parity); w = cos^2 of the
  half-angle, half-angle = atan(rB / Lfull). The shader reads only .w.
  - k = (rB - rMin)/Lfull, a = rMin/(rB - rMin)*Lfull + (camPos - apex).d.
  - x = k^2 + 1, y = a*k^2 + m, z = |cp|^2 - m^2 - a^2 k^2.
- c29 = (rMin, rB, d.apex, d.apex + Lfull): set by the game but unused by this shader.
- c10 = (camPos, 1); c30 = (camera world y row = forward, -forward.camPos).
- c90 (gFogColor) = owner colour.rgb * owner intensity * 8 * brighten (times the light's material
  colour when the "animate colour from preset" flag is off and a material is set); w = 1.
- c91 = (0, half_distance, 0, 1/far) in the beam pass.
- c82 = (0, 1/far, 0, 0) in the beam pass. c9 = 0.125 (all four). c89 = (near, far, 1, 0) [I: the last two].
- c86 (gXSectionStrength), from the view direction and NOT from a point-in-cone test:
  - q = |d . normalize(P - camPos)| (the cosine between the beam axis and the line from the camera to
    the light);
  - t = (rB*0.5) / Lfull; c = (1 - t^2) / (1 + t^2) (about cos of the half-angle);
  - if q < c: g = c - q; value = 1, and if g < 0.02 then value = 1 - (1 - 50*g)^4;
  - else value = 0.
  So 0 when the camera looks along the beam axis (within the cone's angle), fading to 1 over 0.02
  cosine units outside it.
- c87 / c88 (gPlaneRight / gPlaneLeft): the two side planes through the camera that bound the beam's
  silhouette, each scaled so that the two plane distances sum to 1 across the beam (the engine's
  current construction matches this [I: not re-derived line by line]).

### 2.4 What is drawn, and the passes [C code]

- Beams are queued per spotlight when the colour bytes (intensity x r, g, b as 0..255) are not all
  zero, the light is showing, and the light's "on" flag is set. Presets can clear "on". The queue is
  sorted by the packed colour.
- The beam pass runs when the drawer is showing. Per queued spotlight with length > 0, by beam shape:
  0 or 1 -> the cone variant with the constants above; 2 -> the shape-2 variant; 3/4 -> its variant.
- GEOMETRY: each beam is drawn by rasterising the spotlight's own beam MESH (the BeamDef mesh that
  `sections` / `segments` build), not a camera-facing sheet. Because the shader stops the ray at the
  shaded fragment (2.2 step 3), the mesh surface that is rasterised decides how much of the beam is
  integrated, and which pixels get any beam at all. [Q: the cull state of the pass. The game sets
  its device "mode 3" before the beam constants. Find out whether that is front-face culling (the
  far wall is drawn: the full chord), or something else. This is the most likely remaining cause of
  Rooftop's white; see 2.6.]
- After all beams: the beam buffer is blurred in place, horizontally then vertically, with 5 taps at
  -2, -1, 0, 1, 2 texels of the beam buffer. Weights: 0.1, 0.25, 0.3, 0.25, 0.1. The engine does
  not do this.
- Composite (post shader, confirmed): scene.rgb + beam.rgb * (dens.x * c82.y + c82.x) * c91.x, with
  c82 = (base*0.01, smoke*0.01*(1 - base*0.01)) and c91.x = total*32. dens.x is the density map's
  RED channel here (the beam shader reads .y). Clamped to 0..1. This matches the engine.

### 2.5 Engine change list

1. Translate gd09's own cone variant (depthvolume, key 0) and use it in place of the RB2 shader.
   Bind the density map at s5, the depth at s9, the cross-section at s11 and the fog depth at s12.
2. Constants per 2.3: apex-based c25/c26/c27, c28.w = cos^2(atan(rB/Lfull)), and c86 from the view
   angle.
3. Draw the spotlight's beam mesh (cone of `sections` x `segments`) instead of the sheet, with the
   cull state resolved per [Q] in 2.4.
4. Add the 5-tap H+V beam-buffer blur before the composite.
5. Keep GD09_BEAMS_LEGACY for the old path.

### 2.6 What is still open, and how to settle it [Q]

- An estimate with the decoded shader still gives a strong beam at Rooftop's sky if the whole chord
  from the camera to the cone wall is integrated. The light is at about (-45, -21, 1000), radius 850
  at the light, so cameras on the roof are inside the cone. Yet the original shows no visible beam
  in any of the s22/s40/s60/s90 stills (r10/roof_sheet.jpg). So in the original either:
  (a) the mesh faces seen from inside the cone are not rasterised (cull state), so sky pixels get
      no beam fragment; or
  (b) the light's "on" flag is clear on Rooftop, so it is never queued.
- To settle it, take a Xenia trace of one Rooftop gameplay frame and list the draws that use the
  depthvolume cone pixel shader. If there are none, it is (b). If there are some, note their cull
  mode and vertex count, which gives (a) or the mesh shape.

---------------------------------------------------------------------------------------------------

## 3. Bloom: how the three levels combine [C code + C microcode]

### 3.1 The bright mask is written by the scene shaders, not by a bright pass

- Every lit scene shader writes alpha = dot(final rgb, gBloomColor.rgb) into the 8-bit scene target,
  so it saturates at 1. gBloomColor (c7) = (0.3, 0.59, 0.11) / T, w = T, with
  T = max(bloom_threshold, 1). So mask = sat(luminance / T).
- The engine's equivalent: compute the mask from the final scene colour at the start of the bloom
  (the same thing, as long as the scene target keeps that luminance).

### 3.2 Pyramid

Three levels, each at a quarter of the previous size each way: W/4 x H/4, W/16 x H/16, W/64 x H/64.
Each level has a ping-pong pair.

- Level 0 source: the scene. Four bilinear taps at the 4x4 footprint corners (each tap averages 2x2),
  each tap's rgb multiplied by THAT TAP's alpha (the mask), then averaged (x 0.25):
  L0' = 0.25 * sum(tap.rgb * tap.a).
- Levels 1 and 2 source: the previous level's FINAL (blurred) result. A plain 4-tap bilinear average
  (x 0.25), with no mask.
- Each level is then blurred: a separable 15-tap pass along one axis into the partner buffer, then
  the other axis back. Tap i (0..14) samples at offset o_i / size along that axis, where size is the
  level's width or height:
  - o = -6.5, -5.5, -4.5, -3.5, -2.5, -1.5, -0.5, 0.5, 1.5, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5 (NOT
    symmetric: it relies on bilinear filtering);
  - w = .01593 .02708 .04242 .06125 .08151 .09997 .11299 .1177 .11299 .09997 .08151 .06125 .04242
    .02708 .01593 (sum 1.0).
  bloom_size is NOT used by this path.
- Enabled when bloom_intensity > 0 or bloom_color.a > 0.

### 3.3 Final combine (the post shader) [C]

    B   = L0 + L1 + L2                       (plain sum, weight 1 each, each sampled bilinear at the pixel's uv)
    K   = bloom_color.rgb * bloom_intensity  (c6; w = 0)
    out = 1 - (1 - scene.rgb) * (1 - B * K)  (a SCREEN blend, not an add)

- Order inside the post shader: the bloom screen first, then the colour transform (ColorXfm 3x4,
  applied to (rgb, 1)). The engine's existing order (bloom before ColorXfm and grain) stays.
- The target is 8-bit, so out is clamped to 0..1. If B*K > 1 the factor (1 - B*K) goes negative and
  out goes above 1, then clamps to white.
- Engine change: replace `c.rgb += bloom * gain` (and the GD09_BLOOM9_AVG / x3 sum choices) with the
  sum of the three levels and the screen formula above, with no extra gain. The screen blend also
  explains why Budokan's bright billboards over-bloomed with the additive sum: bright scene pixels
  gain little from a screen blend.
- Values: film_budokan / film_rooftop bloom colour (1, 0.5, 0, 1), intensity 0.75, threshold 3, so
  K = (0.75, 0.375, 0) and T = 3.

---------------------------------------------------------------------------------------------------

## 4. Budokan black roof / slab

Not researched in r10 (time). r9 section 2.2 is still open. The beam changes in section 2 (fragment-
limited ray, mesh geometry, apex falloff) are expected to change Budokan's hard-edged floor slab too,
since it is the same pass [I].
