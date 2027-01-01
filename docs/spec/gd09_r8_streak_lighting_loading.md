# gd09 r8: the "note track 14-16 px high" (streak meter placement), Cavern extras lighting, Cavern loading screen

Clean-room spec. Tags: [C] read from the code or data, [M] measured from a GPU frame trace of the original
(native Xenia, Hello Goodbye guitar Expert, autoplay, 1280x720), [I] inferred.
Traces, registers and code locations are in r8/notes.md only.

---------------------------------------------------------------------------------------------------

## 1. Result in one line

The note track itself is NOT high. Frets, gems and the track surface land on the same pixels as the
original (within 1 px). What sits 15-17 px high is the **streak meter group** (`streak.grp` in
trackpanel / tracksystem: the multiplier hub "2x/4x" and the bar across the track under the frets).
Cause: the original's `set_pitch` moves and re-tilts that group for the configured pitch; the engine
keeps the group where the file stores it, which is the place for the file's own pitch (-44.5), not -41.

## 2. GPU ground truth for the gem track (original) [M]

Render target and viewport:
* The track pass draws into a 1280x720 colour target (rendered as two 640-wide horizontal tiles; this
  does not change vertical placement). Scissor is the full 1280x720.
* Viewport: x scale 640 / offset 640, y scale -360 / offset 360 (full height, no vertical offset, no
  taller target). Depth range -1..1 for the track (the HUD pass uses its own). The resolve copies 1:1.
  No shrink-to-safe scale and no centre offset appear anywhere in the chain.

Projection and view (one matrix shared by every track draw):
* Horizontal scale 3.3615, vertical scale 5.976 = 1 / tan(9.5 deg): vertical fov 19, YRatio 0.5625.
  There is no off-centre term: the projection's vertical row is exactly 5.976 x the camera's up axis.
* Camera forward (0, 0.9925, -0.1218) = pitched down 7.0 deg; up (0, 0.1218, 0.9925).
* Camera position, relative to `static.grp` (the scrolling track origin, where `flat_curve.mesh` draws):
  (0, -95.64, +22.67). Our engine has the same (world -94.64 with `rig.grp` at y 1). So the camera
  chain is right, as r7 found.

World places of the track parts, y relative to `static.grp` (x, z in world units) and where they land:

| part | y | z | pixel (1280x720) |
|---|---|---|---|
| smashers (frets), centre slot | +1.60 | +0.25 | (640, 586) |
| smashers, outer slots (x -7.75 / +7.75) | +1.60 | -0.10 | (472, 593.5) / (808, 593.5) |
| a gem 32.7 ahead (slot 0, x -7.72) | +32.67 | -0.40 | (512, 480) |
| a gem 99.3 ahead (centre) | +99.34 | -0.05 | (640, 347) |
| track surface origin | 0 | 0 | (640, 599.5) |
| track surface 120 ahead | +120 | 0 | (640, 323) |
| streak meter: bar across the track | -11.01 | 0.00 | (640, 663) |
| streak meter: multiplier hub disc | -10.69 | +0.16 | (640, 657) |

The hub disc in the original is turned 39.0 deg about x in world (its normal leans toward the camera).

Ours vs original at the same song moment (Hello Goodbye, score 1,489 vs 1,490), best vertical shift per
region (positive = ours higher):
* fret row: 0-1 px. Gems: same (within timing noise).
* multiplier hub: 17 px. Bar band under the frets: 15 px.

## 3. What the original does [C]

GemTrackDir `set_pitch p` (called by the track panel's `update` for each gem track) does three things
when p differs from the stored `track_pitch`:
1. `rotater.grp`: local euler x = p (the engine does this).
2. The streak meter object (the GemTrackDir's streak meter, `streak_meter`): its local rotation's
   euler x is replaced by `streak_meter_tilt + p + 90` degrees; its euler y / z and its scale are kept.
3. `streak.grp`: local y = `streak_meter_offset` x (-1 / tan(-(p + 30) deg)); x and z kept.

Data: `streak_meter_offset` 2.25, `streak_meter_tilt` -34. The file stores `streak.grp` at local
(0, -8.707, 0) with scale 1.085 under `static.grp`, and `rotater.grp` at -44.5 deg. Check:
-2.25 / tan(14.5 deg) = -8.70, so the stored place is exactly rule 3 at the stored pitch -44.5.

For the solo wide config (pitch -41):
* `streak.grp` local y = -2.25 / tan(11 deg) = **-11.575** (file: -8.707; 2.868 units farther from
  the frets, toward the camera).
* streak meter tilt = -34 - 41 + 90 = **15 deg** (file value is the -44.5 one: 11.5 deg).
* With the trace's camera, moving the meter group by those 2.868 units moves the bar from 644 to 663
  and the hub from 639 to 657 (about 18 px at 720p), which is the measured 15-17 px. The 3.5 deg tilt
  change only rotates the meter's children about the group origin (sub-pixel to ~1 px).

Other configs: 2_player_wide pitch -41 gives the same -11.575 / 15 deg; 3_player_wide pitch -40 gives
-2.25 / tan(10 deg) = -12.760 and 16 deg.

## 4. Difference from the engine and fix

* `RbTrackView::configure` applies only rule 1 (and the camera's set_cam_pos / set_fov). In a solo
  game nothing applies rules 2 and 3, so `streak.grp` stays at -8.707 and the meter at its stored tilt.
* `placeBandMeters` (band only) replaces rules 2-3 with a measured screen-space approximation
  (k 0.149, plane 4.96 deg, side 0.107).

Fix: in `configure`, after the rotater, do rules 2 and 3 with the config's pitch for every track
(solo and band): set `streak.grp`'s local y to -offset / tan(-(pitch + 30) deg) (keep its x, z, scale),
and set `streak_meter`'s local euler x to tilt + pitch + 90 (keep its euler y, z and scale). Take offset
and tilt from the GemTrackDir's own properties (2.25 / -34 in the shipped data). The band
approximation should then be checked against this rule and, if it agrees, dropped [I: band captures
were not re-measured here; the band tracks' side rig (C45) still moves the camera, not the meter].
Expected result at 720p solo: hub centre about (640, 657), bar about y 663, frets unchanged.

Note: ours renders 1440x810 offscreen and the comparison scaled it to 1280x720; the offset is in
world placement, not in the scaling.

---------------------------------------------------------------------------------------------------

## 5. Cavern extras: what lights them [M]

Twist And Shout (Cavern). Only every other frame redraws the world (the others re-use the scene
image), so the trace frame that showed the extras' close-up had no world draws. The full-world frame
used is the wide shot from behind the crowd (song about 1:20), where the same 3D extras and the 2D crowd
cards draw. Per-draw lighting state:

3D extras (skinned characters near the front of the crowd):
* Ambient (environ) colour: (0.0627, 0.0706, 0.0941), a dark blue-grey.
* Two directional lights, no point lights (the other three light slots are zero):
  * key: direction (-0.671, -0.695, 0.259), colour (1.40, 1.087, 0.851) (warm, over 1);
  * fill: direction (0.771, -0.616, 0.162), colour (0.835, 0.851, 0.890) (cool white).
* Specular / rim term (0.35, 0.35, 0.35), power 4 on skin and clothes; (0.341, 0.243, 0.078) power 30
  on some parts.
* The same values on every extra in the frame, and the same ambient as the band, but the band member in
  the same frame gets a different pair (key direction (0.807, -0.475, 0.351), colour (1.40, 1.268, 1.016);
  second light = the extras' key direction with colour (0.835, 0.890, 0.851)). So the lights are chosen
  per object (nearest / most important lights of the environ), not one set for the whole shot [I].

2D crowd cards (the flat crowd in the back, 256x512 texture, many quads):
* Ambient (0.1451, 0.1451, 0.1451) grey.
* One point light at world (-86.2, 36.2, 159.9), colour (0.949, 0.937, 0.890), with a distance falloff
  term (small, -0.0029 per unit in the light's falloff slot) [I: the exact falloff form].

Set dressing (stage pieces) for comparison: ambient 0, two point lights at (6.0, -55.6, 91.2) colour
(0.854, 0.844, 0.801) intensity 1.6 and at (-176.2, -65.7, 115.1) colour (1.0, 0.929, 0.769).

Open [Q]: the close-up shot itself (the extras filling the screen) still needs a full-world frame; take
several traces during that shot and keep the large ones.

## 6. Cavern loading screen [M from screen grabs]

Quickplay Twist And Shout shows the venue art screen, not the tip screen:
* Full-screen Cavern art: the brick arches in blue shadow, the lit stage with amps and the drum kit at
  the left-centre (stage about x 210-590, y 410-600).
* Orange-gold concentric ring "sun" arcs in the top-right corner (from about x 760 to the edge, y 0-320)
  and the bottom-left corner (x 0-330, y 545-720).
* "LOADING" in white bold caps at about x 812-1007, y 572-602, with a spinning orange flower/sun icon to
  its right (about x 1012-1060).
* "Press START to continue" in white at about x 583-1008, y 528-560, right-aligned with LOADING, appears
  about 2-4 s after the screen comes up (when loading is done). In this run START was not pressed and the
  song began about 6 s later on its own [I: an auto-continue after a wait; check with a longer hold].
