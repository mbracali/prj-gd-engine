# gd08 character hand IK: how the original keeps the hands on the guitar (Rock Band 2)

Research spec, 2026-12-28, revision 1; revision 2 (same day) adds sections 6 to 10 (CharIKMidi, the hand IK weights from the clip flags, the arm twists, the poll order) and corrects one line of the short answer (see "Revision 2"). Revision 3 (same day) answers what the original does for a **female** guitarist in `duo_d_02` (see "Revision 3").

## Revision 3 (2026-12-28): the female guitarist in duo_d_02

Question: revision 2 says the hand IK is off in `duo_d_02` because the clip's flags have kLeftArm | kRightArm. That is the male clip. The female clip `char/female/anim/guitar/dircut/gen/cam_duo_d_02` has 0xe037ff72 (kRightArm only), so her `left_hand.weight` stays 1 and fret.ikhand pulls the left hand to `spot_neck_fret02`, which the port finds out of reach (shoulder to goal 23.1, arm 21.36, guitar overhead, ~110–113 s of We Got the Beat). What does the original do for her?

**Answer: the same thing the port does without its spot slide. For a female guitarist the original keeps the fret IK fully on through `duo_d_02` and nothing limits the reach. If the goal is out of reach, the original's hand stretches off the forearm (stretch = 1, revision 1 / 2.2), and the elbow swing and fore-twist follow sections 2.3 and 8.** There is no gender-specific rule anywhere in the chain:

- **The flags word is read the same way.** It is the clip's own u32, measured again in both files: male 0xe037ff73, female **0xe037ff72**. Nothing else feeds the weight: no second flags word, nothing from the CharClipGroup / ClipSet, no gender override. [C data; the read is revision 2's C]
- **No event turns the arm flag on at run time.** The musician clip type has `set_leftarm_true` / `set_leftarm_false` handlers (they OR / clear kLeftArm in the clip's flags and give `left_hand.weight` a 0.5-beat blend), but neither `cam_duo_d_02` file has any event (no event strings in either). The CharClipSamples `init` that writes `[flags]` runs only when the editor makes a new clip. [C data: char_objects.dta and both clips]
- **The female dircut is the same single clip** (one CharClipSet / CharClipGroup / CharClipSamples, `duo_d_02`), with no companion clip and no other driver. The band loads `char/<gender>/anim/guitar/dircut/<group>.milo`, so a woman gets the female file. [C data]
- **The IK objects are the same.** `female_guitar.milo` has the same objects as `male_guitar.milo`, with the same values that matter here: fret.ikhand (weight `left_hand.weight`, finger `bone_tip`, target `bone_tip_fret`, orientation 1, stretch 1, scalable 0, move_elbow 1, **elbow_swing 0.7**, always_ik_elbow 0); `left_hand.weight` and `right_hand.weight` setters (driver `main.drv`, flags 1 / 2, offset 1, scale −1, **no cap**); fret.ikmidi (`bone_target_fret`, `fret_add.drv`, anim_blend_max 1.0). The poll group `hand_iks` has the same order. [C data]
- **left_hand.ikhand cannot stop it.** Its weight is its own 1.0 (the weightable names itself, so it uses its own weight). It runs first in `hand_iks` and places the hand on the four clip-called hand spots. fret.ikhand runs after it at w = 1 and moves the hand to the fret goal. The guitar_left_hand type only changes its targets on the loading screen. [C data]
- **CharIKMidi is not gated by the camera or the clip.** It is a sink of `guitar_fret_pos` from the type's `enter` until `exit` / `game_over`, or until the player is disabled (GUITAR_THINGS on `disable_player`). For a playing guitarist it follows the chart through the dircut. [C data]

**The female clip is made to have the IK drive her left hand.** In the female `duo_d_02`, `bone_L-hand.quat` and every left finger channel except the thumb are in the clip's **one-sample (static) set**: they hold one constant value for the whole clip. In the male clip they are animated over time. Over all single-clip guitar dircuts, kLeftArm is set **only** on clips that animate the left hand (male 35, female 19 with the flag; none has kLeftArm without animated left-hand keys). So 0xe037ff72 is not a data slip. The female animator left the left hand to the IK, and the original obeys it. [C data, `~/gd-scratch/gd08/r55/scan2.py`]

| clip | flags | kLeftArm | left hand keyed over time | fret IK weight in the clip |
|---|---|---|---|---|
| male `duo_d_02` | 0xe037ff73 | yes | yes | 0 (the clip's arm is drawn) |
| female `duo_d_02` | 0xe037ff72 | no | no (one constant sample) | **1** (IK to the chart spot) |

Other single-clip guitar dircuts whose arm bits differ by gender (the same rule applies to all of them): `cam_duo_b_06` (M 0x…72, F 0x…70), `cam_duo_b_07` (M …72, F …78), `cam_rhythm_02` (M …73, F …70), `cam_rhythm_09` (M …7c, F …7e), `intro_cam_left03` and `intro_noninteract` (M …72, F …73), `intro_walk05` (M …7f, F …7e).

**Female geometry is not the male's.** If the port's reach numbers come from a mix of male and female data, the gap could be the port's own. Check these against the female file [C data, `char/female/gen/female_guitar.milo`, neutral body]:

| bone (local, parent) | female | male |
|---|---|---|
| `bone_L-upperArm` (clavicle) | (3.83, 0, 0), rotated | (5.02, 0, 0) |
| `bone_L-foreArm` (upper arm), b | 10.03 | 11.75 |
| `bone_L-hand` (forearm), a | 9.74 | 12.03 |
| `bone_tip` (L-hand), the finger | (4.79, 1.34, 0) | (5.24, 2.92, 0) |
| `bone_tip_fret` (bone_target_fret) | **(1.50, −11.10, −40.26)**, own rotation | (0.50, −1.40, −39.75) |
| `bone_target_belly` (pelvis) | (6.08, 5.39, 0) | (5.54, 4.75, 0) |
| `bone_L-hand_L-hip` / `_mouth` / `_pegs` rest | (−3.98, 2.02, 8.06) / (−22.02, −3.18, 14.08) / (1.73, −9.19, −42.19) | (−3.10, 0.50, 16.54) / (−22.24, −3.27, 23.07) / (0.86, −0.21, −40.77) |

The female neutral arm is a + b = 19.77; the port's 21.36 implies the deform lengthened it by 8 %. Section 3 still applies: the lengths must be the deformed ones.

**Capture.** No new Xenia capture was made. A reference run of We Got the Beat from 2026-12-23 (drums, a stage venue) is framed in that dircut as a close two-shot of two heads at 109.5–110.0 s, then wide shots from 110.5 s. The guitarist's left arm is not readable in any of those frames. So the original's stretched arm, if it happens, is mostly off screen or tiny. To see it, run the original with a female guitarist (a created female rocker, since the premade genders are random) on We Got the Beat at 109–113 s and use a free camera or a venue whose shots show her.

**What this means for the port (C55's keepSpotInReach):**

1. The weights are right as they are: for the female clip, `left_hand.weight` = 1 in `duo_d_02` is the original's behaviour. Do not force the arm flag by gender.
2. The spot slide is a port-only change. The original has no counterpart for either gender, so keeping it is a deliberate visual deviation, not fidelity. Matching the original means removing it (or leaving it off by default) and accepting the stretch and twist at ~110–113 s, which the original's cameras mostly hide. That choice is for the owner. If it stays, it should be documented as a deviation.
3. Before deciding, check that the reach gap uses only female data (the table above, with the deformed lengths). The large female `bone_tip_fret` y offset (−11.10 against the male's −1.40) moves the goal by about 10 units relative to the spot. If the port took any of these values from the male file, the 23.1 / 21.36 numbers are wrong.

## Revision 2 (2026-12-28): short answer

- **In `duo_d_02` the original does not use the hand IK at all** (male clip only; the female clip keeps the fret IK on, see revision 3). The clip's flags word is 0xe037ff73, which has **kLeftArm (1) and kRightArm (2)** set. `left_hand.weight` (the weight of fret.ikhand) and `right_hand.weight` (strum.ikhand) are `1 − (main.drv's eased weight of clips with that flag)`, so both IK weights fall to 0 as `duo_d_02` blends in, and the clip's own arms and hands are drawn. With the weight at 0 (and always_ik_elbow off), CharIKHand does nothing: no elbow solve, no hand placement. So nothing has to keep spot_neck_fret02 in reach, and the elbow swing does not twist anything (section 7). [C code + C data]
- The `stand_rhythm_norm_*` clips (74 s, 91 s) have neither flag (0xe2310220, 0xe2310120), so the IK is fully on there. Over all male guitar clips: 677 have neither flag, 424 have both, 30 only kRightArm, 1 only kLeftArm. [C data]
- **CharIKMidi has no reach logic of any kind.** It does not clamp the spot along the neck, does not use the arm length and does not look at the clip's hand. It moves `bone_target_fret` onto the spot's world transform over the blend (section 6). The port's "spot slide toward the body" (keepSpotInReach) has no counterpart in the original. Once the flag weights work (check 10.1), it should never trigger in `duo_d_02`. Remove it, or keep it behind its switch only as a diagnostic.
- **Correction to revision 1:** CharIKMidi *is* in the fret hand's chain. fret.ikmidi moves `bone_target_fret`, and fret.ikhand's target `bone_tip_fret` is a child of `bone_target_fret`. It is still not involved in the strum hand.
- The port's two twist polls match the original's math (section 8). Two differences remain: the fore-twist ratio is recomputed after every deform, and repeated spots are ignored (section 10).

Question: in our port the premade guitarist (body weight 0, height 1) has the strum pick target about 15 % out of arm's reach in `stand_rhythm_norm_d_med_08` / `_10` (~74 s) and `stand_rhythm_norm_c_med_12` (~91 s) of We Got the Beat, and the fret hand out of reach in `duo_d_02` (~110 s). Every CharIKHand has stretch = 1. Does the original scale or offset anything to keep the hands on the guitar? And what are the CharIKHand rev-8 fields?

Confidence tags: **[C]** read from the original's code (behaviour only) or measured on the disc data; **[I]** inferred; **[Q]** open.

## Short answer

- **The original does not scale or offset the guitar, the targets, the hand or the arm to make the hand reach.** CharIKHand has no stretch-to-fit, no arm-length scale and no target pull. With stretch on, a hand whose goal is out of reach is put at the goal anyway and leaves the forearm, exactly as in the port. [C]
- So in the original the targets must be **in reach** in those clips. What makes the reach in the original is the **body deform recomputing the arm lengths** (and the deform clip moving `bone_target_belly`), described in section 3. That is the first thing to check in the port (section 5).
- **CharIKScale is not about arms.** It scales the animated pelvis height by the deform and shifts the ankles. [C]
- ~~**CharIKMidi / CharIKRod are not involved** in the guitarist's hands~~ (revision 2: CharIKMidi moves the fret hand's target, see section 6; CharIKRod is still not involved). [C]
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

## 6. CharIKMidi (revision 2)

### 6.1 Fields (rev 5)

In disc order, after the object header [C: the original's save order, property table and copy]:

| Field | Type | Meaning |
|---|---|---|
| `bone` | Trans | The bone that is moved onto the spot. fret.ikmidi: `bone_target_fret`. |
| `anim_blend_weightable` | weightable | rev 5. Its weight is set by the IK midi while the bone moves between spots. fret.ikmidi: `fret_add.drv`. |
| `anim_blend_max` | float | rev 5. The ceiling of that weight, and the scale of its ramp (6.3). fret.ikmidi: **1.0**. |

- Runtime-only properties: `cur_spot` (setting it starts a blend to that spot with length 0; see 6.2) and the message `new_spot <spot> <length>`.
- The object header's type is `musician`, with property `parser`. On the disc it is `bass_fret_pos`. The guitar character's `world_configure` sets it to `guitar_fret_pos` for a guitarist and `bass_fret_pos` for a bassist. The type's `enter` adds the IK midi as a sink of that parser; `exit` and `game_over` remove it (config `char/gen/char_objects.dta`). [C data]
- `fret_add.drv` is a CharDriver on `bone.servo` with clip set `male_fret`. The guitar type's `enter` runs `{fret_add.drv play open}` once. The clip stays playing, and CharIKMidi only changes the driver's weight. [C data]
- Spots: `new_spot` names a Trans in the character's tree (`spot_neck_fret01..20.mesh`, which come with the instrument). `bone_tip_fret` (fret.ikhand's target) hangs under `bone_target_fret` at local (0.50, −1.40, −39.75) with its own rotation. So the fingertip goal is **the spot's world transform composed with that fixed offset**. [C data]

### 6.2 new_spot (spot S, length L in beats)

1. If S is the spot already pending (the last one set), **nothing happens**: no restart and no new open-hand pulse. [C]
2. Otherwise: mark "spot changed", pending spot = S.
3. If L ≤ 0.1, L = 0.1. Blend fraction t = 0, rate = 1 / L.
4. Driver weight a = 0. If L > 0.2, the driver ramp rate r = anim_blend_max / L. **For L ≤ 0.2, r keeps its previous value.** (r starts at 0.)
- `cur_spot` set from a script calls this with L = 0, so it becomes 0.1. The character's debug menu items `fret_hi` / `fret_med_hi` / `fret_med` / `fret_med_low` / `fret_low` (spots 20 / 15 / 10 / 05 / 01) use it.
- The constants 0.1 and 0.2 are doubles in the executable; 0.1 as stored is a float. [C]

### 6.3 One poll

Nothing happens without a bone. Δ = the frame's delta on the **beat** timeline.

1. If "spot changed":
   - Clear the flag.
   - If there is no current spot (the first spot ever): the current spot becomes **the bone itself**, and the offset O = identity.
   - O₀ = O · (current spot world) · inverse(pending spot world). This is the bone's present pose expressed in the new spot's frame. When the previous blend is cut off half way, this is the exact pose that was on screen.
   - Current spot = pending spot.
2. If there is a current spot:
   - t = clamp(t + Δ·rate, 0, 1).
   - **w = 0.5 − 0.5·cos(π·t)** (computed as 0.5 − 0.5·sin(π·t + π/2)).
   - Driver (only if r > 0 and the weightable exists): a = a + Δ·r while **t < 0.5**, a = a − Δ·r once t ≥ 0.5; clamp a to [0, anim_blend_max]. Then set the driver's weight to a. This happens every poll, so after the blend it keeps setting 0.
     - So the open-hand clip rises linearly to **anim_blend_max / 2 (0.5)** at the middle of the move and falls back to 0 at its end: a triangle over the blend. A new spot restarts it from 0 (6.2 step 4).
     - **anim_blend_max does not scale or limit the spot blend.** It only sets the open-hand pulse.
   - O.position = O₀.position · (1 − w).
   - O.rotation = **nlerp** from O₀'s rotation to identity by w: q' = normalise(q₀·(1 − w) + (0, 0, 0, ±w)), where the sign follows q₀'s w so the shorter way is taken. At w = 0, q' is q₀; at w = 1, q' is the identity exactly.
   - **The bone's world transform = O · (current spot world).** It is set as a world placement on every poll, so the bone rides with the spot (the guitar neck) and ends exactly on it.
- The port lerps world positions and slerps rotations between a start held in the spot's parent's frame and the spot. That is the same at both ends. In between, the original scales the offset in the *spot's* frame. The difference is small while spots differ only by a translation along the neck.

### 6.4 Where the spots and lengths come from (guitar_fret_pos)

`guitar_fret_pos` (config `midi_parsers.dta`): track `PART GUITAR`; notes 40..59 → `spot_neck_fret01..20.mesh`; `message_type new_spot`; `inverted`, `append_length`, `compress` TRUE; init sets `min_gap` 0.25. The parser rules below are the port's model of the MidiParser (rb_midi_parser.cpp), which a previous dig read from code; this revision re-read only the property names and what `compress` does.

- **min_gap 0.25 (beats):** when an event is added, the previous event's end is pulled back so that the gap between it and the new event's start is at least 0.25: prev.end = start − clamp(start − prev.end, 0.25, max_gap). max_gap is unset (huge), so gaps are never shortened.
- **inverted:** each event's (start, end) becomes (previous event's end, its own start). The message for note k is sent **when note k−1 ends** (pulled back by min_gap), and lasts until note k starts. So the hand travels during the gap and arrives exactly as the position note begins. The first event's start is the lead-in, which is very far in the past.
- **append_length:** the event's length (end − start, in beats, after inversion) is appended. That is L in 6.2. It is always ≥ 0.25 for every message after the first, so in practice the open-hand ramp always runs (L > 0.2).
- **The first message:** after inversion its length is about 10³⁰ beats. Its rate is effectively 0, so the bone stays where it was until the second message (the end of the first position note). [I: from the port's parser model; it follows from the lead-in being "huge"]
- **compress:** a storage choice only. With it, the parser keeps one shared message template, (receiver slot, `new_spot`, value slot, length slot if append_length), and stores just each event's value and length. The message that is sent is the same. [C for the template; I that nothing else changes]
- A long gap between two position notes gives a **long, slow** move (L can be many beats). That is how the original moves too.

### 6.5 Reach

- There is **no clamp**: no limit along the neck, no arm length, no clip hand. [C: the whole poll and new_spot are above]
- In the original, an unreachable spot does not matter while the body clip has the arm flag. The hand IK is then off and the clip's hand is drawn (section 7). `duo_d_02` is such a clip.

## 7. The hand IK weights come from the clip flags (revision 2)

The IK hands' weights on the guitar character [C data, `male_guitar.milo`]:

| CharIKHand | its weight (weightable) | that weight's setter |
|---|---|---|
| fret.ikhand | `left_hand.weight` | driver `main.drv`, flags **1** (kLeftArm), offset **1**, scale **−1**, beats_per_weight 0 |
| strum.ikhand | `right_hand.weight` | driver `main.drv`, flags **2** (kRightArm), offset **1**, scale **−1**, beats_per_weight 0 |

The guitar type's `enter` also sets both to beats_per_weight 0 and weight 0.

CharWeightSetter, one poll [C]:

1. With a driver: base = offset + scale · F, where F is the driver's **flag weight**:
   - Walk the driver's blend stack from the newest clip to the oldest. For each clip: e = 0.5 − 0.5·cos(π·(its blend weight)). If (clip flags & setter flags) ≠ 0, F += e·R. Then R = R·(1 − e), starting from R = 1.
   - So F is "how much of what is on screen comes from clips that animate this arm".
2. Without a driver but with a source weightable: base = source weight · scale + offset.
3. A cap weightable (if any): base = min(base, cap's weight).
4. The weight moves toward base: immediately when beats_per_weight ≤ 0, else by at most Δbeats / beats_per_weight per poll.

Clip flags (macros: kLeftArm 1, kRightArm 2) are the first u32 after frames_per_sec in the clip [C: property table order and the setter's read]. Measured [C data]:

| clip | flags | arm bits | fret IK weight | strum IK weight |
|---|---|---|---|---|
| `duo_d_02` (cam_duo_d_02.milo) | 0xe037ff73 | both | 0 | 0 |
| `duo_d_02` female (revision 3) | 0xe037ff72 | right only | 1 | 0 |
| `stand_rhythm_norm_d_med_08` | 0xe2310220 | none | 1 | 1 |
| `stand_rhythm_norm_c_med_12` | 0xe2310120 | none | 1 | 1 |
| `stand_intro_walk_03` | 0xe237ff7e | right only | 1 | 0 |

So at ~109–113 s of We Got the Beat (duo_d_02 fully in), the original draws the clip's own left and right arms. The clip's fingertip at neck z ~24.3 is where the original's hand is. During the cross-fade into and out of the clip, the IK weight is 1 − e: the goal is lerp(hand, target, w), so the stretch shrinks with w. (2.3 still replaces the forearm's rotation for any w ≠ 0; see 8.4.)

## 8. Arm twists: CharUpperTwist and CharForeTwist (revision 2)

Both are on every RB2 character (guitar, drum, vocal) [C data]:

- `upperTwist_L.ik` / `_R`: CharUpperTwist rev 1: `upper_arm` (bone_X-upperArm), `twist1` (bone_X-upperTwist1), `twist2` (bone_X-upperTwist2).
- `foreTwist_L.ik` / `_R`: CharForeTwist rev 2: `offset` (degrees: **+90** L, **−90** R), `hand` (bone_X-hand), `twist2` (bone_X-foreTwist2), `bias` (**0.38** on the disc; recomputed, see 8.3).
- Hierarchy: upperTwist1 and upperArm are both children of the clavicle, at the same place; upperTwist2 is under upperTwist1. foreTwist1 and foreArm are both children of the upper arm, at the same place; foreTwist2 is under foreTwist1; the hand is under foreArm.

**Twist angle of a bone B relative to its parent** (both polls use it) [C]:

1. x = B's local rotation's first row (the bone axis in the parent's frame). If √((x₀ + 1)/2) > 1e−7, q = the shortest rotation taking x onto the parent's x axis: q = (0, x₂·k, −x₁·k, s) with s = √((x₀+1)/2), k = 0.5/s. Otherwise q = (0, 0, 1, 0) (180° about z).
2. v = B's local y row rotated by q (the swing taken out).
3. **θ = atan2(v.z, v.y).**

### 8.1 CharUpperTwist poll (needs all three bones)

θ = the upper arm's twist (above), from its **local** rotation, so after the IK's shoulder solve when polled after the IK.

- If twist2's parent is twist1 (true on all RB2 characters):
  - twist1.local rotation = RotX(−0.666·θ) · upperArm.local rotation (the rotation applied in the upper arm's own frame first). Its roll is θ/3.
  - twist2.local rotation = RotX(0.333·θ). Its roll is 2θ/3 in total.
- Else: twist2 = RotX(−0.5·θ) · upperArm, then twist1 = RotX(−0.5·θ) · (twist2's new rotation).
- Positions are not touched. The constants are −0.666 and 0.333 as stored (not exactly 2/3 and 1/3). [C]

### 8.2 CharForeTwist poll (needs hand, twist2 and both parents)

1. θ = the hand's twist from its **local** rotation (relative to the forearm).
2. φ = wrap(θ + offset·π/180), where wrap(x) = fmod(x + π, 2π) − π, plus 2π when the fmod is negative: a range of [−π, π).
3. a = φ · 0.333333.
4. twist2.local rotation = RotX(a).
5. twist2's parent (foreTwist1).local rotation = RotX(a) · (hand's parent, the forearm).local rotation.
6. If bias > 0: twist2.local position x = hand.local position x · bias (y and z kept).
- So foreTwist1 carries a, foreTwist2 2a, and the hand 3a = φ: the hand's roll, centred by the offset, spread in thirds. **The wrap is at φ = ±180°.** A hand rolled about 180° away from its rest (θ + offset near ±π) flips the twist bones from +120° to −120° between two frames. That is the original's behaviour, not a port bug.

### 8.3 The bias after the deform

After the deform poses the body (section 3), each CharForeTwist recomputes **bias = twist2.local x / hand.local x** from the deformed pose. It runs after the CharIKScale capture and the CharIKHand lengths, before CharCollide. So the disc's 0.38 is never used once a deform has run. At the neutral body it would be 4.01 / 12.03 = 0.333 (L) and 4.62 / 12.03 = 0.384 (R). [C code + data] The port uses the disc value.

### 8.4 With the hand IK's elbow_swing

- The order is IK, then twists (section 9). 2.3 replaces the forearm's local rotation with the bend and the swing. 2.2 step 6 puts the hand at the target rotation in world. The hand's local rotation, and so θ in 8.2, is therefore whatever roll is left between the solved forearm and the target. elbow_swing changes θ by up to its clamp (0.7 rad ≈ 40°) and the shoulder roll by the opposite. CharUpperTwist reads the shoulder roll (after the IK's shoulder rotation Q), and CharForeTwist reads the rest.
- When the weight is 0 (and always_ik_elbow is off, as on all four guitar hands), the IK does nothing. The twists then read the clip's forearm and hand.
- [I] For any w ≠ 0 the forearm's local rotation is the solver's pure bend (2.3 step 3): the clip's own forearm roll is dropped, even at w = 0.01. So during a cross-fade the forearm's roll jumps once when w leaves 0. The hand's world rotation is still slerped by w, so it is the hand's local roll (and the fore-twist) that absorbs the jump.
- **For the port at 109.9–110.1 s and 112.7 s (75–89° fore-twist):** with duo_d_02's flags the original has w = 0 there, and its twists follow the clip. Check 10.1 first. After that, measure φ in 8.2 for frames where w > 0. If φ is near ±180° the large twist is the original's too, and the cause is upstream (target rotation vs. forearm).

## 9. Poll order (revision 2)

- **CharPollGroup** `hand_iks` (male_guitar) polls its members **in list order**, as one unit: `left_hand.ikhand`, `fret.ikhand`, `right_hand.ikhand`, `strum.ikhand`, `expression.drv`, `face_accent.dmidi`. Its dependency lists are the union of its members' lists. The directory's own poll list drops the members of a group, which are polled only through the group. [C] (male_vocal: `hands.pgrp` = mic, left_hand_mic_stand, right_hand_mic_stand ikhands.)
- Each pollable declares what it **reads** (changed by) and what it **writes** (changes) [C]:
  - CharIKHand: reads the hand, the finger and the targets. With move_elbow it also reads the forearm and upper arm. It writes the hand and finger, and with move_elbow the forearm and upper arm.
  - CharIKMidi: reads the bone and the current spot; writes the bone.
  - CharUpperTwist: reads the upper arm; writes twist1 and twist2.
  - CharForeTwist [I: same pattern]: reads the hand; writes twist2 and its parent.
- **The character's sort** [C for the steps; I where marked]:
  1. Build a graph. For each pollable P: an edge P → X for each X it reads, and an edge Y → P for each Y it writes. Every Trans met this way also gets an edge to its parent, and the parent's own chain is added [I: the parent is the value pushed; the cast is to the transformable type]. An edge A → B means "A needs B first". Through the parent edges, `bone_tip_fret` (read by fret.ikhand) needs `bone_target_fret`, which needs fret.ikmidi. So fret.ikmidi runs before the hand_iks group, and the arm twists (which read the hand and upper arm that the group writes) run after it.
  2. Order the pollables by an internal pointer order (effectively arbitrary) [I]. Insert them one at a time into the output: each goes **just before the first already-placed pollable that needs it (directly or through any chain)**, or at the end. This is an insertion order, not a full topological sort. A pollable can still land before something it needs when that something comes later in the input order. Do not reproduce that quirk; a correct topological order gives the same result for the guitar character.
- Before revision 2 the port already polled the twists after the hand IK group (rig.cpp). With the rules above, its position in the sort is now explained instead of inferred.

## 10. What to check in the port (revision 2), in order

1. **Hand IK weights in duo_d_02.** Log `left_hand.weight` and `right_hand.weight` (and main.drv's flag weight for flags 1 and 2) at 105–115 s of We Got the Beat. They must reach **0** while duo_d_02 is fully blended (flags 0xe037ff73). Today keepSpotInReach runs there, so fret.ikhand's weight is above 0, so this is the bug. Things to check: the dircut clip must be played on `main.drv` (the driver the setters name); its flags must be read as the first u32 after frames_per_sec; the setter's base = 1 − F with beats_per_weight 0 (set by the type's `enter`).
2. Then remove the spot slide (keepSpotInReach, C53). It is not in the original, and with item 1 fixed it has nothing to do.
3. CharIKMidi: read `anim_blend_weightable` and `anim_blend_max`, and drive fret_add.drv's weight with the triangle in 6.3 (`fret_add.drv play open` at enter). Ignore a `new_spot` equal to the pending spot (6.2 step 1). Floor L at 0.1. Keep the previous ramp rate when L ≤ 0.2.
4. CharForeTwist: recompute bias = twist2.x / hand.x after each deform (8.3).
5. Optional fidelity: the offset decay in the spot's own frame with nlerp to identity (6.3) instead of lerp/slerp in the spot's parent frame.

## Sources

- The original's CharIKHand poll, length, elbow and copy code, its property table, the CharIKScale poll and capture code, and the character deform routine. Read for behaviour only; scratch: `~/gd-scratch/gd08/r50/ik*.c`, not to be copied.
- Disc: `char/male/gen/male_guitar.milo` (the CharIKHand records and bones), `char/male/anim/gen/male_guitar_deform.milo`, `male_guitar_mod.milo`, `male_bass_offset.milo`, `male_strum.milo`, `char/instruments/guitar/gen/*_resource.milo`. Extracted under `~/gd-scratch/gd08/r50/ark/x`; bone dump tool `~/gd-scratch/gd08/r50/tr.py`.
- Constants read from the executable: 144, 0.001, 2, −1, 1, 16, π/2.
- Revision 2: the original's CharIKMidi poll, new-spot handler, property table, save, copy and dependency lists; CharUpperTwist and CharForeTwist polls, loads and dependency lists; the twist-angle, wrap and rotation helpers; CharPollGroup poll; the character's poll sorter; CharWeightSetter poll and the driver's flag weight; the CharClip property table; the beat-timeline delta; the deform routine's post-pose list. Read for behaviour only; scratch `~/gd-scratch/gd08/r53/` (not to be copied).
- Revision 2 disc data: `char/male/gen/male_guitar.milo` (fret.ikmidi, fret_add.drv, hand_iks, left_hand.weight / right_hand.weight, the twist objects and bones), `male_drum.milo`, `male_vocal.milo`; clip flags from `char/male/anim/guitar/**` (cam_duo_d_02, rocker/banger/dramatic/spazz); `config/midi_parsers.dta` (guitar_fret_pos), `char/gen/char_objects.dta` (guitar type enter / world_configure, the CharIKMidi musician type, the fret_* debug items), `macros.dta` (kLeftArm 1, kRightArm 2).
- Revision 3 disc data: `char/female/anim/guitar/dircut/gen/cam_duo_d_02.milo` and the male one (flags, sample sets, no events), `char/female/gen/female_guitar.milo` (IK, setter and bone records), all single-clip guitar dircuts of both genders (arm bits against animated hand channels), `char/gen/char_objects.dta` (musician clip events, guitar_left_hand, GUITAR_THINGS). Scratch `~/gd-scratch/gd08/r55/`.
- Revision 2 constants: 0.1, 0.2 (doubles), 0.1, 0.5, π, π/2, −0.666, 0.333, −0.5, 0.333333, π/180, 1e−7.
