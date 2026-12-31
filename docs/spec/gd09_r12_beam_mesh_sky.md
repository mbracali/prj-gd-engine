# gd09 r12 spec: inside-cone cross-section, beam mesh caps, Rooftop sky base, Budokan slab

Clean-room behaviour spec. Tags: [C trace] = read in a GPU frame trace of the original (Xenia);
[C code] = read in the executable's analysis export; [C data] = disc data; [M] = measured; [I] = inferred.

Evidence used: the r11 traces t1/t2 and five new Rooftop traces taken for r12 (song "Don't Let Me
Down", guitar, 5 gameplay frames: overhead drums, flat sky shots, close-ups). Tools and outputs are in
~/gd-scratch/gd09/r12 (planes.py, cmp.py, f17*.py, xtr_vb.py, memget.py, untile.py).

---------------------------------------------------------------------------------------------------

## 1. Side planes c87 / c88, the u coordinate, and the inside-cone case

### 1.1 Construction (CPU side) [C code, checked against 5 traced frames, relative error < 3e-5]

Inputs: P = the spotlight's world position (the light end of the beam, NOT the apex), d = its world
y axis (unit), L = beam length, rT, rB = the top and bottom radii after expand / side border (the same
values as r10 2.3), C = camera world position.

1. w = normalize(P - C) (camera to the light position).
2. s = normalize(cross(w, d)) (sideways: perpendicular to the beam axis and to the line of sight to P).
3. E = P + d*L (the far end of the beam).
4. Four edge points: A+ = P + s*rT, A- = P - s*rT, B+ = E + s*rB, B- = E - s*rB.
5. n1 = cross(A+ - C, B+ - C), n2 = cross(A- - C, B- - C) (any length).
6. Scale each plane so that its value grows by exactly 1 per world unit along s:
   k1 = 1 / dot(n1, s), k2 = 1 / dot(n2, s) (a zero dot gives 0).
7. c87 = (n1*k1, dot(n1, C)*k1), c88 = (n2*k2, dot(n2, C)*k2).

Properties (all checked numerically on the traced frames):
- Both planes contain the camera C AND the cone's apex (the line A+B+ and the line A-B- pass through
  the apex). Plane 1 holds the generatrix on the +s side, plane 2 the one on the -s side.
- In the shader, a = dot(frag, c87.xyz) - c87.w and b = c88.w - dot(frag, c88.xyz).
  At P: a = b = -rT. At E: a = b = -rB. At A+: a = 0, b = -2rT. At A-: a = -2rT, b = 0.
- u = 2a/(a + b) - 1 runs from -1 (on the +s generatrix) through 0 (on the axis plane through C)
  to +1 (on the -s generatrix). |u| = 1 is the beam's silhouette edge as seen from C.
- k1 equals k2 always (the two planes are mirror images across the plane through C, P and d), and u
  does not change when both planes are multiplied by the same factor, of either sign.

### 1.2 The engine's construction is equivalent [C trace + M]

The engine normalises with 1/dot(N, N1 + N2) and unit normals instead of 1/dot(n, s). That is a
common positive factor on both planes, so its u is identical to the original's for every fragment.
Checked on all five traced frames and on the f17 geometry: same u to rounding.
=> The c87/c88/u construction is NOT why f17 (s90, overhead) reads zero. Keep it (or switch to the
   1/dot(n, s) form above for clarity; same result).

### 1.3 c86 (unchanged, now confirmed) [C code + C trace]

q = |dot(d, normalize(P - C))| (to the light position P, not the apex); t = (rB*0.5)/Lfull with
Lfull = L + apexDist; c = (1 - t^2)/(1 + t^2). If q < c: g = c - q, c86 = 1, or 1 - (1 - 50g)^4 when
g < 0.02. Else c86 = 0. All five new frames have c86 = 0 (camera near the axis below the light).

### 1.4 What u does when the camera is inside the cone and c86 = 1 [I, from the exact formulas]

The two planes cross along the line from C to the apex. Seen from C they are two lines through the
apex's screen point (or through the opposite point, straight "down" when the apex is behind the
camera). They split the view into four sectors. In the two opposite sectors that contain the axis
(a and b with the same sign) |u| < 1; in the other two |u| > 1.

The cross-section texture (light_beam_x_section_3, 256 x 8, DXT1) is 1.0 at u = 0, falls nearly
linearly to 0 at |u| ~ 0.97 and is 0 at the last column; the sampler clamps to the edge
[C trace: fetch constant on s11 = clamp-to-edge on both axes, 256 x 8]. So |u| > 1 gives 0.

For the f17 geometry (camera (-12, -533, 491), apex (-45, -77, 3049), P = apex + 1700 d,
q = 0.84 < c = 0.882, c86 = 1):
- over the cone walls: |u| < 1 on 75% of the wall, mean X = 0.51;
- over the bottom cap: |u| < 1 on 85%, mean X = 0.66; a camera looking down sees a band through the
  middle of the frame (X = 1 under the camera, about 0 at +-200 units sideways on the roof floor).
So the original does NOT go dark on this shot: it shows the beam as a soft vertical band. The zero in
the build has another cause, section 2.

## 2. The beam mesh has caps and 10 flat sides [C trace: index and vertex buffers of the beam draw]

The cone beam draw (180 indices = 60 triangles, 32 vertices, stride 36 bytes, position = first 3
floats) in spotlight-local space (x, z across, y along the beam, 0 at the light, L at the far end):

- 10 segments. Ring vertices at angles 18 + 36k degrees in the x-z plane. Ring radius = r / cos(18deg)
  (the polygon is circumscribed: its flat faces are at distance r from the axis). Rooftop: 893.7 at
  y = 0 (rT 850) and 1734.9 at y = 1600 (rB 1650). First face centre on local +x.
- Each segment has 3 vertices: top ring, bottom ring, and a second copy of the bottom ring
  (a zero-length second section, probably the bottom side border with border 0 [I]). Per segment:
  2 wall triangles + 2 degenerate ones.
- A TOP CAP: a fan of 10 triangles from the axis point (0, 0, 0) to the top ring.
- A BOTTOM CAP: a fan of 10 triangles from the axis point (0, L, 0) to the bottom ring.
- Winding: every face's normal points outward in local space (caps: -y at the top, +y at the bottom).
  With the reversed cull (r11 1.4) the faces facing away from the camera are drawn, so from inside
  the cone every direction hits the wall or one of the caps.

Consequences (the engine draws 32 round sides and no caps):
- From inside the cone, rays that leave through the open bottom or top get no fragment, so no beam.
  f17 looks down at the roof floor (z ~ 0) while the beam ends at z ~ -250; every floor pixel's ray
  leaves through the bottom opening, so nothing is shaded: this is the s90 "beam adds nothing".
  With the bottom cap, those pixels get a cap fragment below the floor and the ray is stopped by the
  scene depth (r10 2.2 step 3), so the beam is integrated from the camera down to the floor.
- Rays looking steeply up from the roof stop at the top cap (the light's plane, z ~ 850..1350), not
  at the cone wall further up. The beam therefore ends at the light, never reaching toward the apex.
- Rule: build the beam mesh as above: N sides (Rooftop: 10; use the BeamDef segments value if read,
  else 10 [I]), circumscribed radii, the duplicate ring is harmless to omit, both cap fans. Keep the
  analytic back-face test, extended to the caps (cap normal -d at the light end, +d at the far end).

## 3. Rooftop scene under the beam: what the original draws [C trace + M]

### 3.1 Post constants: identical to the build [C trace]

Postprocess draw, Rooftop gameplay (both r11 traces and the new ones):
- ColorXfm rows: (0.91, 0.07, 0.07, -0.05), (0.0697, 0.9063, 0.0697, -0.0457),
  (0.0626, 0.0626, 0.8134, -0.0327). The build's GD09_PPLOG prints the same matrix.
- Bloom K (c6) = (0.75, 0.3765, 0, 0); bloom mask constant (c7) = (0.3, 0.59, 0.11)/3, w = 3.
- Beam composite c82 = (0.01, 0.00594), c91.x = 32. Density map on Rooftop: 8 x 8 (black8x8), so
  the composite factor is 0.01 x 32 = 0.32.
- Blur weights c47..c61 are the 15-tap set of r10 3.2. Other constants present: c63 = (0.35, 0.35,
  0.35, 4), c80 = (1, 1, 0, 0), c84 = (1, 1, 1, 1), c85 = (10, 10000, 1/640, 1/360) [meaning not
  decoded; c63 is a candidate for the grain parameters, Q].
=> The grade, the bloom gain/threshold and the beam composite are NOT the cause.

### 3.2 The sky draw [C trace + C data]

- Mesh "skybox" with material sky_box_clouds.mat: colour (0.357, 0.627, 0.851, 1) (91, 160, 217 /
  255), diffuse map sky_box_clouds.tex (256 x 256 DXT1, mean texel 0.83 grey-white, clouds).
- Drawn unlit (the same vertex shader as the screen quads, no lights, no fog: c2 = (0, 0, 0, 10)),
  depth-tested opaque. Pixel = texture x colour.
- Then 5 cloud layers, alpha blended over the sky: 120-index strips with colour (0.929, 0.929,
  0.988, a 0.6) x3, (1, 1, 1, a 0.25), (0.843, 0.929, 1, 1), textures 256 x 64 / 512 x 128 / 256 x 32.

Sky texture x colour alone = (0.30, 0.52, 0.71) on average = (76, 133, 180). Run through the bloom
(B ~ 3 x rgb x mask) and the ColorXfm: about (97, 138, 154) before the cloud layers. That matches
r11's implied no-beam base (103, 133, 145) only roughly, because the cloud layers lift it further.

### 3.3 What the build does with it [M, engine runs in r12/ours, s22, seed 1, beams off]

| Stage | Sky, top 150 rows median |
|---|---|
| Build, GD09_POST=0 (scene only) | 184 218 255 |
| Build, bloom buffer (GD09_POST_DEBUG=bloom) | 66 36 0 (K x B = 0.26, 0.14, 0) |
| Build, full post | 152 165 167 |

- The bloom buffer is consistent with the r10 rules applied to this scene (it is smaller than
  3 x rgb x mask because the blur mixes in the dark buildings). Not too strong.
- The build's post turns 184 218 255 into 152 165 167. Bloom + ColorXfm alone would give about
  205 221 226; the remaining -53 -56 -59 comes from the DOF mix and the film grain overlay
  (n = n0 x n1, mixed at 0.6) [M].

### 3.4 Answer to "which part is off" [confidence: medium-low]

- Not the ColorXfm, the bloom constants or the beam composite: all trace-identical [high].
- Not the sky material colour [high]: the original uses exactly (0.357, 0.627, 0.851) x texture, unlit.
- The target "103 133 145" is itself an estimate from r11 that assumed the beam ends at the cone wall.
  With the caps (section 2) the original beam stops at the top cap for upward rays, and from inside
  the cone the bottom cap gives fragments everywhere: the beam part of the original's sky is not what
  r11 computed, so the no-beam base is not pinned down by it. Fix the mesh first, then re-measure the
  sum against the original stills (175, 210, 245 at s20) rather than the base.
- If the sum is still bright after the mesh fix, compare stage by stage with the numbers above:
  the scene-only sky must come out as texture x (0.357, 0.627, 0.851) plus the cloud layers, unlit,
  with no environ ambient or fog. The likeliest remaining differences are the cloud layers' blend
  and the grain/DOF steps (c63 meaning unknown) [Q].
- Could not read the original's scene and bloom render targets from the trace (the resolved
  targets are not stored in it; the memory held stale data). A Xenia capture of the raw scene
  would need a render-target dump, which this trace build does not provide.

## 4. Budokan black roof / stands and the hard-edged floor slab [I, not traced]

- The hard-edged floor slab is the same missing-cap effect as section 2 [I, high]: wherever a pixel's
  ray leaves a beam through its open bottom (the beam's far end is below the floor), the build has no
  fragment and draws no beam, while neighbouring pixels whose rays exit through a side face do get
  beam. The boundary is the projection of the bottom ring: a hard-edged slab on the floor. With the
  bottom cap every such pixel gets a fragment and the ray is cut by the floor depth, so the beam fades
  smoothly. The 10 flat sides (not 32 round ones) also change the outline.
- Black roof and stands: not researched (time). Nothing found that changes r9 2.2. [Q]
- Suggested check after the mesh fix: Budokan s60/s90 floor, with GD09_BEAMLOG, and a Xenia trace of
  a Budokan song (Paperback Writer, And Your Bird Can Sing, Drive My Car, Day Tripper, Taxman: the
  guitar-difficulty list puts Paperback Writer first) for the roof/stand material draws.

## 5. Change list for the build

1. Beam mesh: 10-sided (BeamDef segments), circumscribed radius r/cos(180/N deg), with top and bottom
   cap fans; back-face test covers the caps. This restores f17's beam and the Budokan floor.
2. Keep c87/c88 (equivalent); keep c86.
3. Re-measure the Rooftop sky sum (target near 175, 210, 245 in a flat sky shot) after 1, then work
   stage by stage per 3.4 if needed.
