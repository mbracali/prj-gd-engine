# gd08 character hand IK: how the original keeps the hands on the guitar (Rock Band 2)

Research spec, 2026-12-28, revision 1.

Question: in our port the premade guitarist (body weight 0, height 1) has the strum pick target about 15 % out of arm's reach in `stand_rhythm_norm_d_med_08` / `_10` (~74 s) and `stand_rhythm_norm_c_med_12` (~91 s) of We Got the Beat, and the fret hand out of reach in `duo_d_02` (~110 s). Every CharIKHand has stretch = 1. Does the original scale or offset anything to keep the hands on the guitar? And what are the CharIKHand rev-8 fields?

Confidence tags: **[C]** read from the original's code (behaviour only) or measured on the disc data; **[I]** inferred; **[Q]** open.

## Short answer

- **The original does not scale or offset the guitar, the targets, the hand or the arm to make the hand reach.** CharIKHand has no stretch-to-fit, no arm-length scale and no target pull. With stretch on, a hand whose goal is out of reach is put at the goal anyway and leaves the forearm, exactly as in the port. [C]
- So in the original the targets must be **in reach** in those clips. What makes the reach in the original is the **body deform recomputing the arm lengths** (and the deform clip moving `bone_target_belly`), described in section 3. That is the first thing to check in the port (section 5).
- **CharIKScale is not about arms.** It scales the animated pelvis height by the deform and shifts the ankles. [C]
- **CharIKMidi / CharIKRod are not involved** in the guitarist's hands (they are not in the guitar character's hand chain). [C]
- The **rev-8 fields** are `always_ik_elbow` (bool), `constrain_wrist` (bool), `wrist_radians` (float). strum.ikhand has 0 / 1 / 0.5. The port's wrist model is **not** the original's; the original's is in section 2.4. [C]
- The rev-6 float that the port reads and then ignores is **`elbow_swing`**: fret.ikhand has **0.7**. It does not change reach, but it changes where the elbow points (section 2.3). [C]
- The third rev-5 bool, which the port calls `scaleX` and uses as "every frame", is **`scalable`**: recompute the arm lengths on every poll. The port's use is right; only the name is wrong. [C]

## 1. Fields (property names from the original's property table)

In disc order:

| Field | Type | Meaning |
|---|---|---|
| `hand` | Trans | The hand bone. Its parent is the forearm, the forearm's parent the upper arm. |
| `finger` | Trans | Optional. A bone under the hand (strum: `bone_pick.mesh`; fret: `bone_tip.mesh`) that is placed on the target instead of the hand. |
| `targets` | Trans list | One or more targets. |
| `orientation` | bool | The hand also takes the target's orientation. |
| `stretch` | bool | The hand is put exactly at the goal, even out of reach. |
| `scalable` | bool | Recompute the arm lengths on every poll (otherwise only when marked dirty). |
| `move_elbow` | bool | Solve the elbow and shoulder. Off: only the hand is moved. |
| `elbow_swing` | float | rev 6. Radians: the most the elbow plane may swing about the upper arm (2.3). |
| `always_ik_elbow` | bool | rev 8. Solve the elbow even when the IK weight is 0. |
| `constrain_wrist` | bool | rev 8. Limit how far the wrist bends (2.4). |
| `wrist_radians` | float | rev 8. The bend limit. |

The guitarist's hands in `char/male/gen/male_guitar.milo` (female the same layout) [C data]:

| CharIKHand | finger | target(s) | orient | stretch | scalable | move_elbow | elbow_swing | always_ik_elbow | constrain_wrist | wrist_radians |
|---|---|---|---|---|---|---|---|---|---|---|
| strum.ikhand | bone_pick | bone_pick_strum | 1 | 1 | 0 | 1 | 0 | 0 | 1 | 0.5 |
| fret.ikhand | bone_tip | bone_tip_fret | 1 | 1 | 0 | 1 | **0.7** | 0 | 0 | 0 |
| left_hand.ikhand | none | 4 (L-hip, mouth, pegs, fret hand spots) | 1 | 1 | 0 | 1 | 0 | 0 | 0 | 0 |
| right_hand.ikhand | none | 2 (mouth, R-hip) | 1 | 1 | 0 | 1 | 0 | 0 | 0 | 0 |

## 2. One poll, exactly

w is the IK's weight (its weightable).

### 2.1 Lengths

- a = |hand's local position| (forearm length), b = |forearm's local position| (upper arm length).
- Stored: `a² + b²` and `1 / (2·a·b)`.
- Recomputed when `scalable` is on (every poll) or when marked dirty. The body deform marks them recomputed right after it poses the body (section 3). [C]

### 2.2 Goal

1. Return if there is no hand or no target. (w = 0 does not return here; see step 5.)
2. Target position and rotation:
   - One target: its world position; with orientation, its world rotation (orthonormalised).
   - Several: each target i weighs `k_i = 144 / max(|local position of target i|², 0.001)`. With `S = Σ k_i`: if S < 1, w becomes w·S. Normalised weights `k_i / S`. Position = Σ (k_i/S)·world position; rotation = the weighted sum of the target quaternions, normalised. (This is what the port already does.)
3. Finger: the hand goes where the finger lands on the target. Take H = (hand world) · inverse(finger world), the hand seen from the finger; the hand's target transform is H · (target rotation, target position). Its position and rotation become the target. [C]
4. **goal = lerp(hand world position, target position, w)** (w = 0 gives the hand's own position, w = 1 the target).
5. forearm = the hand's parent, or none when `move_elbow` is off. If **w ≠ 0 or `always_ik_elbow`**: if the forearm has no parent, there is no forearm; then solve the elbow (2.3).
6. If **w ≠ 0** and (no forearm, or orientation, or stretch):
   - M = hand world transform.
   - If no forearm, or stretch: **M.position = goal.**
   - If orientation: M.rotation = target rotation; if w < 1, slerp(hand's current world rotation, target rotation, w).
   - Set the hand's world transform to M.
7. If **`constrain_wrist`, w > 0 and a forearm**: wrist constraint (2.4).

### 2.3 Elbow and shoulder (forearm F, upper arm U)

1. `d² = |U world position − goal|²`.
2. `c = (d² − (a² + b²)) · 1/(2ab)`, clamped to **[−1, 1]**; `s = −sqrt(1 − c²)`.
3. F's local rotation is **replaced** by a bend about z: rows (c, s, 0), (−s, c, 0), (0, 0, 1). The clip's own forearm rotation is discarded; F's local position is kept.
4. **elbow_swing** (only when > 0):
   - v1 = the hand's world position in U's frame; v2 = the goal in U's frame.
   - `sinθ = (v2.y·v1.z − v2.z·v1.y) / sqrt(max(v1.y²+v1.z², 16) · max(v2.y²+v2.z², 16))` (the 16 is a floor on the squared lengths).
   - Clamp sinθ to [−elbow_swing, +elbow_swing] and use the clamped value as an angle in radians, θ.
   - Rotate F's local rotation by −θ about U's x axis (the upper arm's long axis): for each of the three rows (x, y, z) of F's local rotation, y' = y·cos(−θ) − z·sin(−θ), z' = z·cos(−θ) + y·sin(−θ). This swings the forearm and hand around the upper arm, so the shoulder has less to roll.
   - Recompute v1.
5. Shoulder: v1 = the hand's world position in U's frame (after 3 and 4), v2 = the goal in U's frame. Q = the shortest rotation taking v1 to v2 (if they are opposite: 180° about z). U's local rotation = Q · U's local rotation (row-vector convention: Q acts in U's own frame first).

- The reach is decided by step 2 only. elbow_swing does not change how far the hand gets, only where the elbow points.

### 2.4 Wrist constraint (the original's model)

Done after the hand has its final transform from 2.2 step 6.

1. X_f = the forearm's world x axis (its first rotation row: the bone axis). X_h, Y_h, Z_h = the hand's world axes (rotation rows).
2. **bend = acos(Z_h · X_f) − π/2.** It is 0 when the hand's z axis is square to the forearm.
3. If |bend| > wrist_radians:
   - excess = bend − wrist_radians if bend > 0, else bend + wrist_radians.
   - R = rotation by **excess about the hand's own Y axis** (quaternion (Y_h·sin(excess/2), cos(excess/2))).
   - New hand axes: X' = X_h · R (row vector times matrix), Y' = Y_h (kept), Z' = X' × Y'.
   - Put the hand at its old position with the new axes; read the finger's new world position P_new (P_old = the finger's position before).
   - **New hand position = old hand position − (P_new − P_old).** The finger (pick) stays exactly where it was, on the target.
   - That position becomes the goal. Solve the elbow again (2.3) toward it.
   - Set the hand's world transform to (X', Y', Z', new position). This is a world placement: the hand is put there whatever the elbow reached.
4. [I] The rotation's sign is meant to bring the bend back to exactly ±wrist_radians. Check it in the port by measuring the bend after the correction; if it grows, the quaternion convention is flipped.

Differences from the port's model (rig.cpp pollHand):

- The port slerps the whole hand rotation toward the forearm's "free" rotation when the **total** angle (twist included) is over the limit. The original measures **only the bend of Z_h against the forearm axis**, rotates **only about the hand's Y**, keeps the finger fixed, and moves the hand.
- The port iterates 4 passes before the elbow solve; the original corrects once, after the hand is placed, then re-solves the elbow once.
- The port ignores elbow_swing and always_ik_elbow, and returns at w = 0 (the same as the original when always_ik_elbow is off, which it is for all four hands).

## 3. Body deform (height, weight) and the IK

The character's deform ("$this deform", run whenever height or weight change) [C]:

1. Pose the body from the `deform_clips` clip set's `deform` clip: frame 0 at weight 1, then the five frames blended by the slider weights (the port's `deformFrameWeight` already matches this).
2. Before posing: each **CharIKScale** stores its dest bone's local z (`capture before`).
3. After posing:
   - Each CharIKScale: scale = dest local z (after) / dest local z (before).
   - **Each CharIKHand recomputes its arm lengths (2.1)** from the deformed forearm and hand local positions.
   - Each CharForeTwist and CharCollide updates from the new pose.
- The `deform` clip (male_guitar_deform.milo) sets positions on the arm bones (clavicles, upper arms, forearms, hands, twist bones, fingers), the spine, neck, head, the hip targets, and **`bone_target_belly`** (the guitar hangs from it: `bone_target_belly` > `bone_guitar` > `bone_guitar_rh_mod` > `bone_guitar_lh_mod` > `bone_target_strum` / `bone_target_fret`). So the deform both lengthens the arms and moves the guitar. [C data]

So in the original, for a tall character the IK solves with the **deformed** (longer) arm lengths, and the guitar sits where the deformed belly target puts it.

## 4. CharIKScale (pelvis.ikscale), for completeness

Fields: weightable, `dest` (bone_pelvis), `scale`, rev 3: a bone list (the ankles), a bool, two floats (29, 36 on the disc). [C]

One poll (only with a dest):

1. w = the weight. If the bool is on, w is replaced by a ramp on the dest's animated local z: 0 below the first float, 1 above the second, linear between (z 29..36: the pelvis low, as when kneeling, gets no scaling).
2. Dest local z = z · ((scale − 1)·w + 1). x and y unchanged.
3. With bones in the list: compute the dest's world position with the full scale and with the weighted scale; subtract the difference from each listed bone's local position, so the ankles stay where the fully scaled pelvis would put them.

- It only changes the pelvis height above the floor. The arms and the guitar are both children of the pelvis, so it changes nothing about the hands' reach. [C]
- The port does not implement it yet (deform.h says so); that affects the feet and the floor, not this bug.

## 5. What to check in the port, in order

1. **Arm lengths after the deform.** Log, for strum.ikhand and fret.ikhand, a + b as used by the solver and |forearm local| + |hand local| read right after `applyDeform` at height 1 / weight 0. They must be equal. If the solver's lengths were measured before the deform (for example by a poll during loading, which clears `lengthsDirty`), a tall body solves with neutral arm lengths and runs out of reach. The original recomputes them inside the deform (section 3).
2. **The deform's `bone_target_belly` position** must survive clip playback: compare the belly target's local position at ~74 s with the neutral body. If the body clips overwrite it with the neutral value, the guitar is in the neutral place while the shoulders moved with the deformed spine.
3. **The wrist model (2.4)** for strum.ikhand: the pick offset (hand to `bone_pick`) is several units, and which way it points decides where the hand goes. A different wrist rule can move the hand by a few units toward or away from the shoulder; 15 % of the arm (a + b ≈ 24) is about 3.6 units.
4. **elbow_swing 0.7 on fret.ikhand** (2.3 step 4): needed for the elbow direction, not for reach.

Not the cause, checked:

- The `guitar_mod` clip set (`char/<gender>/anim/gen/<gender>_guitar_mod.milo`: clips `pull_back`, `pull_forward`, `pull_up` on `bone_guitar_rh_mod`) is never loaded: no clip set in male_guitar.milo, no script and no code names it. [C]
- `male_bass_offset` (clips `base`, `offset` on bone_guitar, target_belly, spine, pelvis, neck, head) is played by `zBassOffset.drv` for bassists only (the port already does this).
- [Q] Each guitar's own `_resource.milo` (char/instruments/guitar/gen/) carries its own `bone_target_strum` / `bone_target_fret` local positions. They differ from the character's built-in ones: the character has target_strum (3.61, 0.55, 4.88) and target_fret (2.15, 0.17, 28.92); axe has (1.43, −0.16, 7.35) and (1.02, 0.13, 29.17); teardrop (1.38, −0.22, 9.75); wings (1.40, −0.21, 10.56). This spec did not establish whether the original copies the instrument's bone locals onto the character when it attaches the instrument. If it does, the strum target moves by 2.5 to 5.7 units along the guitar per model. Check this only if checks 1 and 2 do not close the gap.

## Sources

- The original's CharIKHand poll, length, elbow and copy code, its property table, the CharIKScale poll and capture code, and the character deform routine. Read for behaviour only; scratch: `~/gd-scratch/gd08/r50/ik*.c`, not to be copied.
- Disc: `char/male/gen/male_guitar.milo` (the CharIKHand records and bones), `char/male/anim/gen/male_guitar_deform.milo`, `male_guitar_mod.milo`, `male_bass_offset.milo`, `male_strum.milo`, `char/instruments/guitar/gen/*_resource.milo`. Extracted under `~/gd-scratch/gd08/r50/ark/x`; bone dump tool `~/gd-scratch/gd08/r50/tr.py`.
- Constants read from the executable: 144, 0.001, 2, −1, 1, 16, π/2.
