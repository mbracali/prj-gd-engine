# gd08 venue lighting: fake spots, crowd environ, preset stepping, outfit girth, light hue (Rock Band 2)

Research spec, 2026-12-28, revision 1. It answers five questions from build round C62 (notes in `~/gd-scratch/gd08/c62/`):

- A. How a fake spot (light type 2) lights a band member.
- B. Which environ lights the crowd.
- C. The exact rule for stepping manual light-preset keyframes.
- D. The outfit-girth bake (MeshDeform on exo_* bones) and the creator's default weight and height.
- E. Why small_club_01 looks cooler in the port. The cause is a per-preset hue remap table (LightHue) that the port does not have.

Sources:

- The original executable: the environ's per-object light selection and upload, the light-preset manager and preset animation, the WorldCrowd draw, the CompositeCharacter deform update and the MeshDeform bake, and the LightHue load and colour translate.
- Disc data: big_club_char, small_club_char, small_club_geom, small_club_lighting, small_club_01, small_club_10 and male_guitar milos. Also midi_parsers.dtb, worldbase.dtb, characters.dtb and the song eyeofthetiger.mid.
- Four new single-frame Xenia GPU traces of the original in song (solo quickplay, venue small_club_10, song "Pretend We're Dead"). Traces and per-draw light tables are in `~/gd-scratch/gd08/r59/tr/` (files `l*.txt` and `list*.txt`).
- Earlier traces: `c49/tr/lobby_lights.txt` (band lobby) and `ppfx/arena.pkl`.

Scratch for this round: `~/gd-scratch/gd08/r59/`.

Confidence tags:

- **[C]**: confirmed from the original's code, or measured in a trace or in disc data.
- **[I]**: inferred.
- **[OPEN]**: not settled; the section says how to settle it.

Conventions:

- Transforms are row-vector Milo transforms: 3 rotation rows, then the position.
- "Y axis" of a light is the second row of its world rotation.
- 480 ticks make one beat.

---

## 0. Shared background: how an environ fills the light slots

The standard shader takes 7 light slots, each with a `gLight` and a `gLightCol` constant, plus one `gAmbient` [C].

When an object is drawn, the active environ is selected at a position P. Each slot is then filled as follows [C].

**Which lights are used [C].** A light is used only if both of these hold:

- it is showing, and
- its colour owner's colour, quantised to bytes (×255, per channel), is not all zero.

**Point mode [C].** If the environ's light list contains any point light (type 0), only point lights are uploaded, at most 4 slots. Directional lights and fake spots are then ignored completely.

**Otherwise, up to 7 slots in light-list order [C]:**

- Directional (type 1): `gLight` = (minus the light's world Y axis, 0). `gLightCol` = (owner rgb, 1).
- Fake spot (type 2): evaluated per selected position P. See section A.
- Projected / floor spot (type 3): fills slots from slot 6 downwards (at most 2 to 3). Every unused slot is zeroed.

**Point light upload [C]:**

- `gLight` = (world position, w).
- w = 1 / (falloff_start − range).
- `gLightCol.a` = −range · w.
- The shader's attenuation is d · w + a, which is (range − d) / (range − falloff_start).

Trace check (small_club_10, room geometry) [C]:

- stage_point_c (range 112) shows w = −0.0089 = −1/112.
- stage_point_a and stage_point_b show w ≈ −1/120 and −1/125, although their file range is 300. So the light preset animates the range as well as the colour. A preset light entry carries a range, and it is blended like the colour.

**Who selects which environ, and at which position [C]:**

- A Character (RndDir draw) and a Group select their own environ, if they have one, at their own world origin. A character's origin is its root, at the feet.
- The selection runs only when the environ differs from the current one. The previous environ and position are restored after the draw.
- Band members get the environ of their venue placeholder `player_*` (band.env), through the world's light_characters.

**Camera-parented lights [C, data + trace].** In small_club_char, band.env's three directional lights char_left, char_right and char_rim have default.cam as their parent. Their world directions therefore follow the shot camera:

- In the small_club_10 traces, the band draws show 3 directional slots whose directions change from frame to frame.
- Their colours and band.env's ambient are animated by the preset. For example, ambient (0.1219, 0.1242, 0.0575) and L0 colour (0.135, 0.379, 0.002) in one frame.

If the port evaluates these lights in their file space without the camera parent, the band's shading direction is wrong in every small club.

---

## A. Fake spot (light type 2)

### A.1 Math [C]

Light data:

- world transform with Y axis Y (unit vector) and position Lp;
- R = range, with R ≤ 0 meaning 10000;
- falloff_start fs;
- top radius `top` and bottom radius `bot`;
- softness s, stored as ±1/s on load;
- displacement k.

P is the select position, which for a band member is the character's root at the feet.

```
v      = P − Lp
a      = dot(Y, v)                      distance along the axis
radius = top + (bot − top) · a / R      cone radius at that distance
         if radius < 0.001 the light contributes nothing
perp   = sqrt(max(0, |v|² − a²))        distance from the axis
ratio  = perp / radius
cone   = s > 0.001 ? clamp((1 − ratio) / s, 0, 1)
                   : (ratio > 1 ? 0 : 1)
dist   = fs < R ? clamp((a − R) / (fs − R), 0, 1) : 1
I      = dist · cone                    if I < 0.001 the light is skipped
t      = k · a · ratio
S      = Lp + Y · t                     apparent source point
dir    = normalize(P − S)
gLight    = (−dir, 0)                   a directional slot pointing at the source
gLightCol = owner.rgba · I              skipped if it quantises to 0
```

So a fake spot is a directional light, evaluated once per drawn object. Its direction points from the object's origin back to the spot (or to a point displaced along the axis), and its colour is scaled by the cone and range terms at the object's origin. It is not evaluated per pixel or per vertex.

### A.2 How it combines with other lights [C]

- It takes a normal slot in light-list order, next to the directionals. The shader treats it exactly like a directional light (N·L times colour) and adds it to the ambient.
- It is dropped entirely when the environ has any point light (point mode).
- Its colour comes from its colour owner. The preset's light entries set that owner's colour, which is how fake_spot_*_preset lights change with the preset.

### A.3 Which meshes get it [C]

Every mesh drawn while the environ is active at that position: the whole character (body, outfit, hair, instrument children drawn through the character), all with the one P at the feet.

### A.4 Disc data: big_club_char band.env [C]

Light list, in order:

1. char_left, char_right, char_rim: directional.
2. fake_spot_h2h_01_Preset, fake_spot_h2h_02_presetlit, fake_spot_h2h_1, fake_spot_h2h_2: fake spots.
3. ShadowRef: type 4.
4. fake_spot_bass, fake_spot_drums, fake_spot_guitar, fake_spot_vocals: top 95, bot 0, softness 0.5.
5. fake_spot_*_preset: top 65, bot 5, softness 0.12, animated colour.

Other values:

- Ranges are 1000, 3000 or 5000. falloff_start 0. displacement 0.
- Example: fake_spot_guitar at (104.5, −198.3, 110.33) with Y = (0, 0.171, −0.985), pointing down.
- band.env has no point light, so it is in directional mode and the fake spots apply.
- Ambient is 0.2431.

With k = 0, S = Lp, so each fake spot acts as a directional light from the spot position to the feet. It is scaled by a cone falloff around the spot's axis and by a linear range falloff (1 − a/R when fs = 0).

Because only 7 slots exist and the list is filled in order, at most 7 lights reach the shader:

- 3 directionals and up to 4 fake spots, in list order;
- fake spots whose intensity is below 0.001, or whose owner colour is black, do not take a slot.

### A.5 Trace check [OPEN]

- small_club_char's band.env has only the three directionals, so the small_club_10 traces cannot show a fake spot.
- In the band lobby trace, slots 5 and 6 hold (0, 0, 0.9999, 0) with colours. Those are projected (type 3) slots filled from the top, not fake spots.

To settle it:

1. Trace a song in big_club_08 (preset coop_dischord): touch `xn/trace.req` with a band member on screen.
2. In that trace, pick a band draw.
3. Compute dir and I from the formulas above, with P = that member's placeholder origin. Compare with the slot values (expect slots 3 to 6).

Quickplay picks the venue, so it can take several "New Song" tries to land in big_club.

---

## B. Which environ lights the crowd

### B.1 What the code does [C]

Disc data:

- The WorldCrowd objects in big_club_char and small_club_char hold environ = band.env.
- They sit in crowd.grp, whose environ is crowd_group.env.
- The crowd Characters (crowd_male_04 and others) each carry environ crowd.env.

**3D placements.** Each crowd character is drawn as a Character, so it selects its own crowd.env at its own origin. crowd.env holds directionals crowd_left and crowd_right, with ambient 0.2863 (big club) or 0.2745 (small club).

**Impostor path:**

1. WorldCrowd selects its own environ (band.env) at a computed position and renders a character into the impostor texture. Inside that render, the character's crowd.env takes over, by the rule in section 0.
2. The impostor material's "use environ" flag is set to (WorldCrowd environ is set).
3. The crowd billboard mesh is then drawn under the environ that is current again after the restore: crowd_group.env, at crowd.grp's position.

crowd_group.env:

- big club: only point lights crowd_stage_floor_top and crowd_stage_floor_bottom (ranges 350 and 360), so point mode, ambient 0.1529;
- small club: ambient 0.1569.

So, by the code:

- 3D crowd characters: crowd.env.
- Billboards: their baked texture (lit by crowd.env during the impostor render), times crowd_group.env when the impostor material uses the environ.
- band.env is only the environ that is active around the impostor render. The character's crowd.env replaces it inside the render.

### B.2 Trace [C for what is measured, OPEN for the crowd itself]

Three small_club_10 in-song frames:

- No draw uploads crowd.env's ambient (0.2745) or crowd_group.env's ambient (0.1569).
- Every lit draw is one of:
  - band members under band.env (3 camera-parented directionals);
  - room geometry under room.env and room10.env (point mode: stage_point_a/b/c, plus the floor spot in slot 6);
  - cords and props;
  - HUD.
- The 14 small-texture draws with many indices (128x64 textures, 1884 to 13701 indices) are the cord_tangle meshes of small_club_10 under cords01.grp's room.env (index counts match the meshes). They are not crowd.
- The crowd seen on screen is therefore drawn by standard-shader draws without light constants, the unlit group (259, 173 and 87 draws in the three frames). That is consistent with impostor billboards that do not use the environ in this venue [I].

Side observation [C]: room10.env's point lights are uploaded with ambient 0.2314, which is room.env's value, not room10.env's 0.3451. The ambient constant is not always the selected environ's own. Not needed for B. Flagged in case the port's room ambient differs.

### B.3 What to do in the port [I]

- 3D crowd characters: crowd.env, selected at each character's own origin. Not crowd_group.env.
- Crowd billboards: the impostor texture already carries crowd.env's lighting. Darken them further by crowd_group.env only when the WorldCrowd has an environ and the material uses it. The traced frames suggest they are drawn unlit.
- Lighting crowd rows with crowd_group.env (point mode, ambient about 0.157, small-range floor lights) is what makes the port's small_club_01 rows too dark (15/9/9 against 31/23/24).

To settle the billboard question [OPEN]: trace small_club_01 at a wide crowd shot, take the crowd billboard draw (the large textured quad batch) and check for gAmbient and gLight.

---

## C. Manual light-preset keyframe stepping [C]

**Queueing.** The manager's next, previous and first handlers are ignored while a preset is forced or lighting events are ignored. Each accepted step is queued as (command, beat = now_beat + 4.0), with command +1 for next, −1 for previous and 0 for first.

**Preset start:**

- current keyframe = 0, previous = none, blend length = 0;
- start beat = now beat.

**Per frame, for a manual preset:**

1. Drop queued entries whose beat is ≤ the preset's start beat.
2. Take the front entry. Apply it when now ≥ entry.beat − fade_out(current keyframe) / 480 beats. Applying it means:
   - previous = current; blend start = the preset's current frame;
   - "first" does nothing if already at 0;
   - otherwise current += command;
   - a non-looping preset clamps to [0, n−1]; a looping one wraps mod n.
3. Blend length = 0 if now ≥ entry.beat, else (entry.beat − now) · 480 ticks. Pop the entry.
4. At most one step is applied per frame.

**Render.** Apply the current keyframe fully, then blend the previous keyframe over it with weight 1 − t, where t = clamp((frame − blend start) / blend length, 0, 1).

**Automatic presets.** Keyframe i starts at its frame, holds for its duration, then fades over its fade_out.

**Delayed preset switch:**

- delay = max(0, 4 − fade_in / 480) beats.
- If the new switch would land before a pending one, it becomes min(pending beat, at + fade_in / 480).

**Chart.** The world_lighting parser in midi_parsers.dtb has start_offset −4, zero_length TRUE and compress TRUE. Text events use start = max(5, start).

**Worked case: small_club_01, Eye of the Tiger, coop_Stomp.** coop_Stomp is manual, loop 1, fade_in 60, with 2 keyframes:

- KF0 "on": duration 0, fade_out 120.
- KF1 "off": duration 0, fade_out 60.

`[lighting (stomp)]` is at 13.298 s (beat 24). Note-48 steps fall at 13.571, 14.393, 14.667, 14.804, 15.078, 15.215, 15.489 and 16.585 s. Following the rule:

- the fade to "off" starts at beat 24.25 (13.435 s) and ends at 13.571 s;
- "on" returns from 14.32 s.

The port's 13.44 s fade start matches the rule. The disagreement at song 13.8 s most likely comes from the reference frame's time mapping. The gig1 capture has one frame every 5 s and an estimated offset (song = capture + 8.6 s).

To settle it [OPEN]: take a dense original capture (play.py at about 10 Hz from 12 to 16 s) of this song in small_club_01, then compare brightness against the note-48 times above.

**Preset light entries.** The field of a preset light entry that reads as small integers (0 to 4) is the light type [I], not a falloff.

---

## D. Outfit girth: the MeshDeform bake

### D.1 Record [C]

The record holds, in order:

1. revision 0;
2. object header;
3. mesh name;
4. vertex count V and bone count B;
5. weights[V][B];
6. per bone: name, matrix A, matrix Bm;
7. a mesh transform M. A flag marks it as identity, and then it is skipped.

### D.2 Bake [C]

For each bone:

```
Chain = local(exo bone) · local(parent) · ...   current locals, walking up
                                                while the ancestor's name starts
                                                with "exo_"; stop at the first
                                                non-exo ancestor
D     = A · Chain · Bm
```

For each vertex:

```
v' = v · Σ_i w_i · D_i      then · M if M is not identity
```

Normals: build two tangents perpendicular to the normal, transform them by the blended 3x3, and take their normalised cross product.

The bake runs once:

- a "baked" flag is set after it;
- it runs again only when forced, or when the mesh changes;
- vertices are overwritten in place.

"Current locals" are the exo bones' locals right after the deform pose below.

### D.3 Disc check, and the port's difference [C]

For every exo bone checked (male_guitar exo locals against the admiraljacket MeshDeform), A · Chain_bind · Bm = identity, with exo_armpit as the only exception. So Bm = (A · Chain_bind)⁻¹, not A⁻¹, and the original's net vertex change is:

```
D = A · Chain_now · Chain_bind⁻¹ · A⁻¹
```

The port computes offset · (Chain_now · Chain_bind⁻¹) · rest, with rest = Bm. That is A · Chain_now · Chain_bind⁻¹ · Chain_bind⁻¹ · A⁻¹, so the bind chain is removed twice.

**Fix:** D = A · Chain_now · Bm. Use Bm as stored and do not divide by the bind chain.

This matters wherever the bind chain is not identity:

| Bone | Bind local |
|---|---|
| exo_spine1 | local z scale 1.165 |
| exo_L-shoulder / exo_R-shoulder | position (5.19, 0, ∓0.52), scale 0.997 |
| exo_L-foreTwist2 / exo_R-foreTwist2 | positions (0.42, 0, −0.10) and (0.31, 0.24, −0.12) |
| exo_neckbase | position 9.12 |
| exo_*-ankle | position (4.65, −0.48, …) |
| exo_*-boot-size | position 17.17, parent exo_*-knee |

For bones with an identity bind chain (exo_*-upperarm, exo_*-clavicle, the upper twists, thigh, forearm), both formulas give the same result.

### D.4 The deform pose that feeds the bake [C]

**Defaults.** The CompositeCharacter constructor sets height = 0.5 and weight = 0.5. worldbase.dtb's preview dude also sets height 0.5 and weight 0.5. Premades take theirs from characters.dtb; for example male_guitar's rocker uses weight 0.5 and height 0.75. So the creator default is (0.5, 0.5).

**Sample points.** The 5 deform-clip samples sit at these (weight, height) points:

| Sample | (weight, height) |
|---|---|
| 0 | (0.5, 0.5) |
| 1 | (1, 1) |
| 2 | (1, 0) |
| 3 | (0, 1) |
| 4 | (0, 0) |

The triangles are (0,2,1), (0,1,3), (0,3,4) and (0,4,2). Weight is the x coordinate and height the y coordinate. Barycentric weights blend the samples. The port's table and axis order match.

**Posing order.** Positions first, then rotations, then scales. A scale channel sets each rotation row's length to the channel value. The value is absolute, not multiplied. The port matches.

**Upper arm.** With these matching, the 1.25 to 1.8x thinner upper arm is not explained by the defaults, the sample table or the scale rule. The upper arm's exo chain is identity, so the double bind-chain error above does not reach it directly. However, the upper-arm vertices of shirts and jackets are weighted partly to exo_*-shoulder and exo_armpit, whose bind is not identity. In those vertices the port's error shrinks girth.

**[OPEN]** After fixing D.3, re-measure the arm (c62/armw.py). If the arm is still thin, dump one jacket vertex near the biceps:

- its MeshDeform weights;
- the five sample values of exo_L-upperarm.scale and exo_L-shoulder.scale from the deform clip;
- then compute v' by hand with D = A · Chain_now · Bm and compare with the port.

---

## E. small_club_01 colour balance: LightHue [C]

### E.1 Data

small_club_01 (and most other venue variants) contains a LightHue object:

- LightHue.hue, with file `../../shared/hues/hue_red_greens.bmp`;
- small_club_02 also has a second one, LightHue01.hue.

Each variant's WorldDir holds a list of (preset, hue) pairs. In small_club_01 there are 22 pairs, and all of them map to LightHue.hue:

- coop_blackout_fast, coop_blackout_slow, coop_bre, coop_chorus, coop_dischord, coop_frenzy;
- coop_harmony, coop_intro_quick, coop_intro_venue, coop_intro;
- coop_loop_cool, coop_loop_warm, coop_lose, coop_manual_cool, coop_manual_warm;
- coop_searchlights, coop_silhouettes, coop_silhouettes_spot, coop_sweep, coop_verse, coop_win, coop_win_bre.

coop_Stomp and coop_flare_* have no hue in small_club_01.

The LightHue record stores, after the bitmap path, a u32 count (256) and 256 entries of 4 floats (h, s, l, key). key = i/256. h, s and l are the HSL of the bitmap's first-row pixel i. An identity bitmap (pixel i = HSL(i/256, 1, 0.5)) gives no change.

### E.2 Translate (applied to a preset's colours) [C]

The translate is applied when a preset that has a hue writes:

- a light entry's colour, which is then blended toward by the preset weight, like an untranslated colour;
- an environ entry's ambient and fog colour;
- a spotlight entry's colour.

The original colour is used directly when the preset has no hue.

```
m          = max(r, g, b), but at least 1
(h, s, l)  = HSL(rgb / m)               h in [0, 1)
(H, S, L)  = table entry at key h, linearly interpolated between neighbours;
             clamped to the first and last entry
out        = RGB(H, S · s, clamp(2 · L · l, 0, 1)) · m
alpha      = unchanged
```

### E.3 hue_red_greens effect (from the stored table) [C]

Table, h → (H, S, L):

| h | H | S | L |
|---|---|---|---|
| 0 | 0.000 | 0.643 | 0.439 |
| 0.125 | 0.121 | 1.000 | 0.455 |
| 0.25 | 0.247 | 1.000 | 0.455 |
| 0.375 | 0.368 | 1.000 | 0.455 |
| 0.5 | 0.500 | 0.172 | 0.455 |
| 0.625 | 0.625 | 0.286 | 0.439 |
| 0.75 | 0.750 | 0.286 | 0.439 |
| 0.875 | 0.854 | 0.286 | 0.439 |

Examples, input → output:

| Input | Output |
|---|---|
| red (1, 0, 0) | (0.722, 0.157, 0.157) |
| orange (1, 0.5, 0) | (0.816, 0.439, 0.094) |
| green (0, 1, 0) | (0, 0.910, 0) |
| cyan (0, 1, 1) | (0.376, 0.533, 0.533) |
| blue (0, 0, 1) | (0.324, 0.314, 0.565) |
| magenta (1, 0, 1) | (0.565, 0.314, 0.565) |
| white (1, 1, 1) | (0.878, 0.878, 0.878) |
| lavender (0.5, 0.5, 0.8) | (0.523, 0.518, 0.624) |

So blues, cyans and purples lose about 70 to 80 % of their saturation and some brightness. Reds and greens keep theirs.

This is the global colour factor the question asks about. It explains why the port, which applies preset colours raw, is cooler: its B/R is 0.86 against the original's 0.66.

The port has no LightHue support. It needs:

- the record (path, count, 256 × (h, s, l, key));
- the WorldDir (preset → hue) list;
- the translate above, applied wherever a preset sets a colour.

### E.4 Other colour paths checked [C]

None of these adds a colour shift in small_club_01:

- Every small_club environ has its colour-adjust flag off and an all-zero HSL block.
- No PostProc object is in small_club_01. The post colour matrix comes from the shared post_process_fx set (see gd08_postproc_fx.md).

---

## Summary for the builder

- **A.** A fake spot is a per-object directional light: direction from the feet to the spot, intensity = cone × range falloff at the feet (math in A.1). It takes a slot in list order. It is ignored if the environ has any point light. The values in A.4 are the big club ones. Trace verification is still open.
- **B.** 3D crowd characters use crowd.env at their own origin, never crowd_group.env. In three small_club_10 frames the crowd was drawn unlit (impostors). Do not light crowd rows with crowd_group.env.
- **C.** The port's stepping already matches the rule (C). The 13.8 s difference is a reference-timing issue. Re-capture the reference densely.
- **D.** Bake D = A · Chain_now · Bm, without dividing by the bind chain (the port removes it twice). Defaults are weight 0.5 and height 0.5. The sample table, axis order and absolute scale rule match.
- **E.** Add LightHue: a per-preset HSL remap of every preset colour. small_club_01 uses hue_red_greens for 22 of its presets, which desaturates blues. Expected B/R drops toward the original's.
- **Camera parent.** small club band lights are parented to default.cam, so their directions follow the camera (section 0).
