# r69 spec - gd08 bass super-streak highway pattern, guitarist back hair, vocalist chin

Behaviour, data fields and implementable rules only.

## A. Bass super-streak highway pattern ("blue effect runs at a wrong frame rate") - ROOT CAUSE FOUND

Data (bass TrackDir, track/tracksystem):
- BassSuperStreak_ON.trig (fired when the bass multiplier reaches 5x/6x) shows bass_superstreak_plane.mesh
  (material bass_superstreak.mat, texture bass_superstreak_pattern.tex, blend 4, next pass
  bass_superstreak_2nd_pass.mat / bass_superstreak_glow.tex), plays bass_superstreak.msnm 0..50 once,
  loops bass_superstreak_2nd_pass.mnm 0..120 (alpha 0.2 -> 0.1 -> 0.2) at 480 frames a beat with scale 0.25
  (one pulse a beat), and bass_superstreak_emmissive_map.anim to 60.
- The blue swirl pattern MOVES through texture scrolling, not through the trigger:
  bass_superstreak_trans.mnm keys bass_superstreak.mat's texture translation (0,0) at frame 0 -> (0,-1) at
  frame 120. It is driven by bass_superstreak_sync.filt (loop, range 0..120, scale 1, period 0), a member of
  track_motion_sync.grp, which is driven by track_motion_sync.filt (loop, range 0..1000000000, scale 1.4,
  period 0), a member of rig.grp - the track's anim group, set every displayed frame to now_y.
  The same chain drives surface_sync.filt (surface.mnm, scale 1.1, 0..120) and spotlight_sync.filt
  (spotlight_design_scroll.mnm, scale 1.1, 0..120): the highway surface and the Overdrive spotlight pattern.

A1. The track's anim group frame is now_y every displayed frame (smooth; not paced by the PostProc's
    emulate_fps / world picture hold). Ours already does this; keep it.
A2. An AnimFilter's loop wrap must keep the frame's precision. For a loop filter, the output is
    lo + ((f - lo) mod len) computed so that a frame already inside [lo, hi) comes back unchanged (e.g. in
    double precision, or f - len x floor((f - lo) / len)). Never add `len` to a single-precision value before
    the modulo: with track_motion_sync.filt's len = 1,000,000,000 the 32-bit sum rounds to a multiple of 64,
    so the output frame advances in steps of 64 frames.
    That is the defect in ours: with now_y moving about 150 units/s (Expert bass, top_y 180 / view time 1.2)
    and scale 1.4, the chain's frame moves ~210 frames/s, but its output only changes every 64 frames =
    every ~0.30 s (3.3 updates/s), each update jumping the pattern by 64/120 = 0.53 of the texture.
    Correct: the pattern scrolls continuously at ~210/120 = 1.75 texture repeats (v) per second, one new
    position every displayed frame (60 per second at 60 Hz).
A3. Apply A2 to every AnimFilter type (range clamp needs no fix; shuttle has the same 2 x len addition issue).
    The highway surface (surface_sync) and spotlight pattern (spotlight_sync) are fixed by the same change.

Objective checks (battery, big_club_06, 4 parts, autoplay; bass super streak from ~66.8 s song time):
- C-A1 (pattern cadence): screenshots every 50 ms over 100.0..103.0 s; per consecutive pair, normalised
  correlation of the high-pass (blue minus red/green, minus a 4 px blur) bass-highway crop
  (x 1000..1340, y 520..690 of the 1440x810 frame). Before (d2e4aa39): pairs 0.53-0.84 except 10 pairs at
  0.03-0.14, spaced 294 ms apart (static-then-jump). After: no pair below 0.3 that is not explained by a
  gem/camera cut, and the best-match pattern shift between consecutive 60 Hz frames is non-zero on >= 90 %
  of frames.
- C-A2 (unit): loop filter range 0..1e9, scale 1.4: input frames 7280.3, 7300.0, 7310.0 must give
  10192.42, 10220.0, 10234.0 (currently all collapse onto multiples of 64 after the scale).
- C-A3: the pattern's v offset per second = scale(1.4) x now_y rate / 120 within 2 %.

## B. Guitarist back hair (hair_ramones) - data facts, cause not closed (time box)

B1. The guitarist (male_guitar, battery band) hair mesh ramones_resource.mesh is skinned to 12 bones:
    bone_hair, bone_hair_R-01/-02, bone_hair_L-01/-02, bone_hair_L2-01, bone_hair_L3-01, bone_hair_R2-01,
    bone_hair_fR-01, bone_hair_fL-01, bone_hair_B-01, bone_hair_B-02. The back of the hair is the B pair.
B2. hair_ramones.hair has 8 strands, 11 points, 16 collides, 24 hooked pairs. 11 points = the 11 non-root
    hair bones above: consistent with 3 two-point strands (R, L, B) and 5 one-point strands (L2, L3, R2, fR,
    fL), so the back strand IS in the simulated list.
B3. At every reset 9-11 of the 11 points start inside a collide; the back points sit inside back.coll
    (unhooked: ignored) and collar.coll (hooked: 2-4 points pushed every step). A back strand resting in a
    hooked collar collide is pushed out every step and pulled back by gravity: it can look pinned.
    Open checks for the implementer (no rule yet):
    - per-vertex weights of the ramones mesh's back vertices: share on bone_hair (head, rigid) vs B-01/B-02;
      if most back vertices weigh on bone_hair, the back is rigid by data (like the bassist's maleladyfro);
    - with GD08_HAIRANGLELOG, the B strand's tip angle range over 3 s windows vs the R/L strands;
    - the B strand's hookup: which collides it hooks (flags AND hookup_flags) and whether collar/back
      collides are hooked for B only.

## C. Vocalist chin marks - NOT AUDITED (time box)

The battery vocalist is female_vocals with head2.mesh (35 bones incl. bone_jaw and bone_chin), plus eyebrows, teeth, tongue, femaleglasses_catseye, femaleearrings,
furbikini_fur. A face close-up could not be forced in time (coop_dir-v cls shot names of this venue were not
found; coop_intro_match_vocals_f02.shot shows her from behind). Next steps: find a directed_vocals_cls shot
name with GD08_SHOTLOG over a whole song, then toggle GD08_LIPSYNC_LEGACY / GD08_FACEPOSE_LEGACY /
GD08_BANDHIDE=tongue,lowerteeth,upperteeth,head2 at the same song time and difference the chin region.
