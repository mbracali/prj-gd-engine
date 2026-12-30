# r67 spec - The Establishment (big_club_06) backdrop and band hair

## A. Render-to-texture rigs must not be drawn in the world view (the "rainbow glowing thing")
A1. A directory or group that exists only to feed a TexRenderer is not drawn in the venue's world pass. In big_club_06:
    the `crows_flying` sub-directory (inside `master_animation.grp`) and `bandname_anim.grp` / `bandname_render.grp` appear only through
    their textures (`crows_flying.tex`, `bandnames_gold.tex`). `master_animation.grp` stays a target of animation (master_anim.filt) but draws
    nothing in the world. Generic test: an object reachable from a TexRenderer's `draw` is not drawn by the world pass (unless also listed
    in a shot's draw list).
A2. "Parented to a Cam follows the view camera" applies only to the band's light rig (char_left / char_right / char_rim / intro_label
    lights under the characters' default camera). Objects parented to any other Cam (e.g. `Cam.cam` of crows_flying, `bandname_render.cam`)
    use that Cam's own world transform.
A3. A TexRenderer whose cam field is empty and whose draw target is a directory renders that directory through the directory's own camera
    (`Cam.cam` for crows_flying: pos -546.7 -64.3 102.1, fov 0.60, near 1, far 1000) into its output texture; it must not be skipped.
    A TexRenderer that names a camera inside its own drawn group (bandname_gold.rndtex -> bandname_render.cam) renders with that camera.
    (Keep the existing world-camera behaviour only for the video-venue renderers it was made for.)
A4. Resulting look (original): behind the stage a dark room with a wall of separate TV sets; the crow picture (purple/lavender or cyan field,
    colour cycling via color_shift.mnm, noise grain, black crow particles) appears only on the TV faces via screen_all.mesh / screen_z.mat.
A5. Screen states follow the venue triggers: intro_start, music_start, lighting_VERSE -> screen_all shown, screens.grp hidden;
    lighting_CHORUS -> screens.grp (movies screen_a..d) shown, screen_all hidden; game_lost -> screens with static filter;
    game_won -> screens + gold band name.
Acceptance:
- GD08_ENVLOG=1 on battery big_club_06 prints NO "follows the view camera" line for widescreen_plane.mesh, noise_plane.mesh, psrticles.grp
  (the char_*.lit / intro_label.lit lines stay).
- Stills every 3 s over battery (4 players): no frame where >40% of the area above the highways is one continuous bright saturated region;
  in wide/medium shots (e.g. s316000 outro, s118000) the TV frames and the dark gaps between screens are visible
  (region mean luminance of the gaps < 40/255 while screen faces > 100/255).
- GD08_VENUELOG=1 logs "venue tex renderer crows_flying.rndtex: crows_flying, N of M pixels lit" with N > 30% of M.
- Side-by-side against sbs/backdrop_orig63s_vs_ours118s.jpg: the crow picture is confined to TV faces as in the left image.

## B. Band hair
B1. Every CharHair with simulate = true is stepped every frame of the character's poll with the disc parameters (stiffness, torsion,
    inertia, gravity, weight, friction, min_slack, max_slack - e.g. hair_ramones: 0.1 0.1 0.7 1.0 0.5 0 0 0) and its strand bones drive the
    skinned hair mesh (already true in ours - keep).
B2. The hair's step rate must be checked against the original before keeping the 24 Hz paced rate under ProFilm post-processing:
    measured in ours 8009 steps over the 334 s song (24 Hz) for every hair object. If the original steps the hair once per displayed frame
    (60 Hz) even while the film look paces the world at 24, step at 60 (with gravity scaled by the step rate as now).
B3. Rest direction / collision: a strand at rest (head still for 2 s) must hang OUTSIDE its hooked collides with zero push; points inside any
    collide (informative bandcheck line) must drop from the current 37-73% of point-steps to under 10%. If the strand rest frame is wrong
    (the port uses the second of the two stored 3x3 matrices, unverified), the rest pose pushes into the head/shoulder proxies and the
    collision pins the strands - verify which matrix gives a rest pose that matches the hair mesh's bind shape (bone_hair_* bind positions).
B4. Free swing: with soft parameters the strand tips must lag head motion and overshoot (damped, ~20-step period at stiffness 0.1 /
    inertia 0.7) and settle within ~1.5 s after the head stops.
Acceptance (add a dev log: per hair point, the segment direction in the HEAD bone's frame, per step):
- Battery drummer close-up (shot coop_d_c02 at 49.97 s, close-up 51.5-52.5 s) and vocalist close shots: head-frame segment angle of the
  japanhair1 / pigtail tips varies by >= 10 degrees over 3 s (rigid = ~0), and its peak lags the head's angular velocity peak by >= 1 step.
- Head frozen (pose held) for 2 s: tip angle change < 0.5 degrees per step after 1.5 s (settled), no point inside a hooked collide.
- Visual: in a 50 ms still burst of the drummer close-up the red side strands change silhouette relative to the face between consecutive
  100 ms frames, as the original's dreadlocks do between every consecutive 15 fps frame (sbs/orig_drummer_dreads_98_100s_15fps.jpg).
- Calibrate the angle range against a Xenia capture at a known distinct-frame rate (count distinct frames first; per-step physics runs
  slower when the emulator draws fewer frames).

## C. Song completion
C1. Battery 4-player autoplay completes headless (1527/1527, score 234,140). No rule needed; the owner's 57/1527 was a closed window.
