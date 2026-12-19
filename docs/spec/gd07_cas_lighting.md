# gd07 Select-Rocker / VIP lounge / Create-a-Rocker lighting (static: card9/z_soundcheck_qbdump.txt = "zq", card2/all.txt = "all"; evidence + dumps in gd-game-07/research/card9, ~/gd-scratch/gd07/card11)

- **Musician light group (script).** Every frontend/CAS musician is built with lightgroup `band` (the default for a band member; the CAS rebuild keeps the object's own `band` tag) (all 66176, 66369, 66447-66450, 74092-74098, 32458). Only lights in group `band` light it. The room's other lights (`Env_TentAmbient01` ambient I 1.0, `ENV_Direct_Front_03`, `Tent_Ambient`; group None) light the room only, not the characters (zq 6787, 7011, 7029).
- **Same spot for Select-Rocker and VIP lounge.** The VIP-lounge (single-player hub) camera aliases the select camera, so both show the rocker at `CAR_Select` (-2.944, 0.004, 3.803) m. The 2-player hub uses Player1/Player4_Start, x -3.284, z 3.861 / 6.553 (zq 3416-3437; cameras.txt). Our near-silhouette hub band is therefore lit by the lights in the next bullet.
- **Lights at the select spot (zone data, all `band`, RenderToViewport + SelectRenderOnly).** Colour is linear 0-1, positions in m, attenuation start-end in m:
  - `Char_Ambient01`: **ambient**, (0.7373, 0.6588, 0.5686), I 0.2822, atten 15.35-70.55, at (2.092, 0, 1.743). It covers both screens (zq 6803).
  - `Char_Select_Direct_Front_01`: dir, (0.9137, 0.8824, 0.8431), I 1.1655, atten 0-11, hotspot 3.0, field 5.0, at (-0.501, 3.043, 5.360) (zq 6924).
  - `Char_Select_Spot_Left_01`: point, (0.8667, 0.5922, 0.5216), I 0.2393, atten 4-5, at (-4.234, 1.510, 5.453) (zq 6942).
  - `Char_Select_Spot_Right01`: point, (0.6275, 1.0, 0.9882), I 1.0, atten 4-5, at (-3.273, 2.176, 2.531) (zq 6959).
  - `Char_Select_BackLight_01`: dir, (0.9137, 0.8667, 0.7804), I 0.5889, atten 4.96-5.0, hotspot 1.5, field 3.5, at (-3.158, 3.491, 3.386) (zq 7045).
  - The _02.._05 copies sit at z -21..-43 m, out of range.
- **Lights at the CAS spot `CAR_Start` (2.910, 0, -3.340).** `Char_Ambient01` and the three `Char_Edit_*` lights listed in gd07_cas_scene.md light it. `GFX_FX_CARBackLIght_01` also lights it: dir, group `band`, (0.8667, 0.7490, 1.0), I 0.8711, atten 0-7.56, hotspot 43, field 45, at (0.574, 5.116, -5.556) (zq 9761). Specular intensity equals I for the points; the dirs list it separately: Edit 0.503, Select_Direct same as I.
- **Lightshow / mood (script + zone).** On zone init the room's lightshow cycles snapshots First→Second→Third→Fourth: one every 2 s (wall clock), blend 0.1 s. These snapshots set only the `LFX_Ambient01`, `LFX_Ambient_Crowd01`, `LFX_Env_StageAmbient01` and `LFX_Speaker_light01` lights, all at the concert stage x≈-28. They never touch group `band` (zq 6-12, 87-2450; all 15726). The CAS `edit` snapshot is played by nothing, and the zone's snapshot table has no `edit` entry, so it would do nothing. No menu mood is set.
- **Post-processing (script, global).** The background viewport gets `Default_TOD_Manager` when it is set up (all 88285). The zone has no screen-FX override: no `z_soundcheck_SetupScreenFX` script exists (all 21270-21293). Default_TOD_Manager:
  - DOF: strength 0.
  - **Bloom** (bloom2, eq2, material filter 1): subtract (0.2, 0.2, 0.2, 1.0), colour modulate (5, 5, 5, 15), saturation 1.0, thickness 40.
  - Godray: off.
  - Noise_Lite: intensity 0.08, colour (0.5, 0.5, 0.5, 0.5), uv (8, 6).
  - uberscreenfx: no parameters.

  A menu camera replaces only the DOF entry; bloom and noise stay on (all 141978-142030). I found no exposure or tonemap parameter anywhere.
- **Per-camera DOF (dof3, distances in m; it blurs, it does not change brightness).**
  - `DOF_CAR_SelChar`: strength 1.0, near-blur end 0, far blur 2.5→5.5. Select and VIP lounge use it, with no blend.
  - `DOF_CAR_Main`: strength 1.0, far blur 1.5→4.5. It is the transition DOF for Gender/Genre/Customize; their steady DOF is SelChar.
  - `DOF_CAR_SelGender` (L/R cameras): strength 1.0, far blur 1.0→5.13, plus a godray (colour modulate (1, 1, 1, 3), steps 33.69, light at (-23, 5, -36)).
- **Other.** Shadow intensity on the permanent lights is 0.35 (all 26410). The background viewport element is drawn with rgba 128/128/128/255 (all 88404). I did not verify whether 128 means 1.0 or 0.5 for this element.
- **Likely cause, in order (not runtime-verified).** (1) Our musician is missing group `band` or the `Char_Ambient01` ambient light. (2) The Default_TOD bloom is missing (colour modulate ×5). (3) The 128 viewport tint is treated as 0.5.
