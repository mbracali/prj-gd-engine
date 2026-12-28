# gd08 — how UI-panel CamShots frame the 3D world (character creator, lobby)

Research round r57, 2026-12-28. Sources:

- GPU frame traces of the original running in Xenia: view-projection matrices per draw.
  - Choose Gender: 1 trace.
  - Rocker Maker, creator.shot: 7 traces.
  - Rocker Maker after CHANGE CAMERA ANGLE, creator01.shot: 2 traces.
  - Band lobby, coop_enter.shot: 1 trace.
- Screen grabs taken at the same moment as the traces.
- `practice_space.milo` disc data.
- The executable, for one fact: what the creator target follows.

Scratch: `~/gd-scratch/gd08/r57/` (pickles, overlays, `py/`).

[C] marks a fact confirmed from traces or code, [I] an inference.

## 1. Summary

1. **A CamShot keyframe is in world space.** [C] The panel's `Cam.cam` (the UI camera at (0, -768, 0)) does not act as its parent, and there is no "UI world" offset or other extra transform.
   - The world is drawn into a full 1280x720 viewport, and post-processing copies it to the screen 1:1.
   - The UI is drawn afterwards with its own camera (§5).
2. **With a target, the shot is built in four steps.** [C] The port already does exactly this:
   1. Put the camera at the keyframe position.
   2. Turn it to look at the target, using the keyframe's own up row as the up hint.
   3. Move it in its own plane so the target lands at the screen offset.
   4. Project with fov = the keyframe fov, as a *vertical* fov, at 16:9. The projection has no shift.
3. **The difference from the original is the target, not the camera math.** [C] In the original, `creator.trans` does not stay at its authored position (-2.6, 145.3, 117.8).
   - While the creator character is loaded, the practice-space panel copies the character's `bone_head` world transform onto `creator.trans` every frame.
   - So the shot tracks the rocker's head as he idles.
   - Measured in the original, the camera's yaw ranges from 7.3° to 15° and the target's x from -6.4 to +13 world units.
   - The port aims at the static `creator.trans`, which gives a fixed 8.6° yaw. That leaves our rocker's head off the framing point.
4. **There is no 1.33x scale and no 13° rotation in the original.** [C] The original's background is projected with exactly the same fov and aspect as ours.
   - Projecting the 24 `mini_glow` skull-light meshes with the traced camera lands on the original's skulls in the same-moment grabs. It also lands on our skulls in `c54/ours_gender_1280.png` when ours uses the same target.
   - The earlier "1.33x larger, ~13° rotated" estimate came from a scale-and-shift fit absorbing a different camera yaw. `xref/round5/tour/09_create_new.png` was taken at a 15.0° yaw, against our 8.6°.

## 2. The rule (one keyframe; blends as in the existing spec)

Inputs:

- the keyframe's world position P0 and its 3x3 rows (right, forward, up);
- fov, the screen offset (sx, sy), and the shot's near and far planes;
- the target T: the world position of the first target, or the average of several.

Steps:

1. `f = normalize(T - P0)`. The up hint is the keyframe's **up row**, not world z.
   - creator.shot's up row is (0.0036, 0.0178, 0.9998). The traced up is (0.0037, 0.0177, 0.9998).
2. `r = normalize(f x upHint)`, then `u = r x f`.
3. `d = |T - P0|`, the distance from the keyframe position, before the move.
4. `t = tan(fov / 2)` and `a = 1280 / 720`.
5. `camera = P0 - sx · d · t · a · r - sy · d · t · u`.
   - This is a move in the camera plane. The rotation stays the one from step 2.
   - The target keeps depth d, so it lands exactly at NDC (sx, sy): +x is right, +y is up.
   - In pixels that is ((sx + 1) / 2 · 1280, (1 - sy) / 2 · 720). For creator.shot, (881, 212).
6. Projection:
   - vertical fov = keyframe fov;
   - horizontal tan = t · a;
   - no off-centre shift (traced shift < 0.0003 NDC);
   - near and far are the shot's (creator: 10 and 10000; traced exactly).
7. **Without a target** (for example coop_enter), the camera is simply the keyframe's world transform, with the same projection.

Fit quality: for all 10 creator traces, the traced camera position matches step 5 to within 0.1 unit, using P0 from the disc and one free scalar d. That holds for creator.shot (8 traces) and creator01.shot (2 traces). The authored position of each of the other creator shots misses by 60 to 86 units, so the shot identification is unambiguous.

## 3. The creator target

`creator.trans` is a plain Trans in `practice_space.milo`, authored at (-2.6, 145.3, 117.8).

- **While a creator user is set and that user's character has finished loading** [C], the practice-space panel, on every update:
  1. finds `creator.trans` in its own directory and `bone_head` in the creator character;
  2. sets `creator.trans`'s world transform to `bone_head`'s world transform.
- Every shot that targets `creator.trans` therefore aims at the head: creator, creator01..03, creator_heads..., all with "targets [creator.trans]".
- The scripts set the creator user in `charcreator.dta`, in the panel's load handler (`set_creator_user` with the input user), and clear it on unload. They then call `select_cam creator`, or `select_cam creator_heads` for face editing.
- Before the character is ready, the authored position is used. [I] That is probably the first frames after "Create New".

Traced evidence that the target is the head:

- The implied targets have z 117.4 to 118.6, at eye height, and x/y move with the idle animation.
- Maker trace A: the rocker's eye meshes are at (-6.2, 137.1, 118.2) and the implied target at (-6.3, 140.2, 117.9).
  - In x and z they agree within 0.3.
  - In depth the target is about 3 units behind the eyes, consistent with a head pivot rather than the eyes.
  - The eyes themselves project to NDC (0.394, 0.429), next to the offset (0.377, 0.411).

## 4. Measured original cameras

The keyframe is P0 (-23.17, 7.88, 120.25), fov 0.4887, offset (0.377, 0.411). All frames have tan_v 0.2494, tan_h 0.4434 (16:9), near 10 and far 10000.

| frame | camera position | forward | implied target T | d |
|---|---|---|---|---|
| gender | (-46.07, 10.93, 106.04) | (0.1438, 0.9894, -0.0203) | (-3.3, 144.8, 117.4) | 138.4 |
| maker A | (-45.34, 10.42, 106.62) | (0.1263, 0.9918, -0.0180) | (-6.3, 140.2, 117.9) | 133.4 |
| maker B | (-45.14, 12.40, 106.56) | (0.2122, 0.9771, -0.0131) | (5.3, 138.9, 118.5) | 134.1 |
| maker C | (-45.41, 11.80, 106.42) | (0.1805, 0.9834, -0.0177) | (1.2, 140.8, 117.9) | 135.1 |
| maker grab 1 | (-44.63, 12.09, 106.93) | (0.2012, 0.9794, -0.0154) | (3.1, 135.8, 118.2) | 130.6 |
| maker grab 2 | (-44.99, 11.62, 106.65) | (0.1742, 0.9846, -0.0132) | (-0.1, 138.4, 118.5) | 132.6 |
| maker grab 3 | (-44.78, 12.62, 106.77) | (0.2244, 0.9744, -0.0127) | (6.5, 136.7, 118.6) | 132.2 |
| maker grab 4 | (-44.90, 10.85, 106.93) | (0.1463, 0.9891, -0.0151) | (-4.0, 137.3, 118.3) | 130.9 |

- The camera position changes by only about 2 units, because P0 is fixed and only the aim and the offset move change. The yaw swings 7.3° to 13° over a few seconds.
- With the authored target, our port's camera is (-46.2, 11.1, 106.0) looking at (0.15, 0.99), which is the "gender" row.

**Image fits.** Fitting the head target to the pink skull lights of a reference image (`r57/py/fit.py`) reproduces the traced cameras within 0.01 in forward x.

| image | head target | yaw |
|---|---|---|
| `09_create_new.png` | (13, 143, 121.5) | 15.0° |
| `10_after_gender.png` | (2.5, 143, 119) | 10.8° |

Overlay: `r57/ov_09_vs_ours.png`. The green markers land on the skulls in both images. The cyan cross at (881, 212) sits on the original rocker's head and beside ours.

**creator01.shot** (after CHANGE CAMERA ANGLE, which is the Back button). Keyframe (75.9, 27.6, 120.7), offset (0.399, 0.337).

| frame | camera position | forward | target | d | residual |
|---|---|---|---|---|---|
| angle 1 | (57.10, 14.91, 109.79) | (-0.553, 0.833, -0.017) | (4.8, 134.6, 118.5) | 128.5 | 0.07 |
| angle 2 | (56.33, 14.33, 109.41) | (-0.558, 0.830, -0.012) | (1.3, 138.6, 119.1) | 133.7 | 0.04 |

The angle change is a cut to the next creator shot. Within this shot the target is still the head.

## 5. Check on another menu shot: the lobby coop_enter.shot (no target)

Disc keyframe:

- rows: right (-0.6582, -0.7524, -0.0048), forward (0.7509, -0.6564, -0.0724), up (0.0513, -0.0513, 0.9971);
- position (19.77, 81.25, 129.55);
- fov 0.3491;
- offset (0, 0), no target.

Traced in the band lobby:

- position (19.76, 81.22, 129.55);
- forward (0.7502, -0.6572, -0.0729);
- right (-0.6592, -0.7519, -0.0055);
- up (0.0513, -0.0522, 0.9973);
- tan_v 0.1764, so vfov 0.3492 = the keyframe fov;
- tan_h 0.3135 (16:9); no shift.

So the same rule holds with no target: the keyframe world transform is the camera, and the fov is vertical at 16:9. There is no panel-camera parent.

The panel's own `Cam.cam` is the UI camera:

- position (0, -768, 0), looking along +y;
- tan_v 0.3107 (yfov 0.6024), 16:9;
- used for the UI meshes: the top border art, the panel frame.

The Choose Gender / Rocker Maker panel itself is drawn into a 408x600 target with its own camera (tan_v 0.3058, aspect 0.68). It is then placed by the UI as a textured quad. None of these touch the world camera.

## 6. What the port should change

- **Keep:** the keyframe-in-world interpretation, the look-at with the keyframe up row, the in-plane move by `sx·d·t·a` and `sy·d·t`, and the vertical fov at 16:9. Use no projection shift: the GD08_SHOTSHIFT trial is not what the original does.
- **Add:** while the character creator has a user whose character has finished loading, set `creator.trans`'s world transform to that character's `bone_head` world transform on every update, before the shot is evaluated.
  - Every creator* shot then aims at the head, and the head sits at the screen offset: (881, 212) px for creator.shot.
  - The yaw follows the idle sway, measured here at 7.3° to 15°.
- **Compare like with like.** Compare frames at a matched head position, or compare the head's screen position (it must sit at the offset point). Do not fit a whole-image scale: the original's view moves with the head, so two stills taken at different moments differ by several degrees of yaw.

## 7. Open items

- [I] The exact moment the copy starts and stops is not traced: the character-ready test and the first frames after Create New. It is the character's loaded state.
- The depth-of-field focus for these shots (no focal target, DOF on) was not measured in this round.
