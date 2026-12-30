# r68 spec - gd08 band hair (CharHair) - resets, collision, step cadence

Supersedes r67 B2/B3 targets where they conflict. Behaviour and data fields only.

## Resets
H1. Hair is reset ONLY through the character's `reset_hair` (and a CharHair's own `reset N` message). In songs it
    comes from the BandCamShot script handler `teleport_char ($char) {$char reset_hair}` (shot type `band`), which
    runs whenever a shot moves a Character: at shot start for each band target with `teleport` = true (moved to the
    target's `to`), and at shot end for each target with `return` = true (moved back to where it was at the start).
    `teleport_hold` (re-applying `to` every frame of the shot) does NOT reset. Type `shell` shots do not reset.
    The port's current behaviour (reset at each teleporting shot start, 181 resets over battery, where every target
    has teleport = true) is faithful: KEEP it. Do not add resets on venue load / large root moves beyond this.
H2. A reset (counter N > 0, N = 1 for reset_hair) at the hair's next poll: rebuild each strand from the strand
    root's parent world transform down the hair bones' ANIMATED chain (each bone's local transform times the running
    parent, never the bone transform the simulation wrote last), point i at bone i+1's position, the last point at
    its bone position + bone y x length, velocity and previous velocity 0, up = bone z; then with inertia and
    friction temporarily 0 run N steps at rate 15; restore; counter 0. (Already so in the port; keep.)

## Collision
H3. A point is tested only against the collides in its own list, built at hookup: collide `flags` AND strand
    `hookup_flags` non-zero, and collide world radius + max(point `radius`, `outer_radius`) + cumulative point
    `length` > distance(collide world position, strand root world position). Unhooked collides are ignored by the
    simulation. Shapes 1/2/3/4 = sphere outside / sphere inside / capsule outside / capsule inside, shape 0 only a
    warning, > 4 skipped; hard radius = point radius + collide radius, the band up to outer_radius + collide radius
    only turns the up vector. (Port matches; keep.)
H4. Resting contact is expected: a point resting on a hooked collide is pushed out by a small amount every step
    (gravity pulls it in again). "Points inside any collide" and "zero push at rest" are NOT acceptance targets.

## Step cadence (the one behavioural mismatch)
H5. Exactly one simulation step per hair poll; no substeps, no time accumulator. The step's rate value only scales
    gravity: gravity per step = `gravity` x -3.8582678 x 60 / rate^2.
H6. rate = the active PostProc's `emulate_fps` when it is > 0, else 60. When the film look paces the world at
    emulate_fps (ProFilm_a.pp: 24), the character, hence the hair, is polled at that paced rate: 24 steps per second
    with rate 24. Unpaced shots: one step per 60 Hz frame with rate 60. Replace the fixed 60 Hz substepped clock
    (f9 B2) by this; the previous paced behaviour (one step per paced world frame) is the faithful one.
H7. If the game clock's frame delta is 0 (paused), do not step; only re-place the hair bones from the current points
    so the hair follows the head.
H8. Neighbour slack (point `side_length` >= 0, against the same point index of strand (s + 1) mod n): when the
    distance d is below lo = side - `min_slack`, k = lo^2 / (lo^2 + d^2) - 0.5; above hi = side + `max_slack`,
    k = hi^2 / (hi^2 + d^2) - 0.5; this point moves by k x delta and the neighbour's velocity changes by -k x delta.
    (Port uses side^2 for both bounds - fix; no effect when both slacks are 0.)
H9. There is no wind, music-driven hair amplitude, angle limit or per-strand stiffness in RB2's CharHair; parameters
    are per hair object (stiffness, torsion, inertia, gravity, weight, friction, min_slack, max_slack, simulate).

## Objective acceptance checks
A1. Step count: battery (big_club_06, ProFilm_a.pp on every in-song shot), GD08_BANDCHECK=1: hair steps per hair
    object over the song = paced world frames +-2% (about 24 x 334 = 8,000), not ~20,000.
    A shot without emulate_fps (GD08_WORLD_FPS=0 dev run): steps = displayed 60 Hz frames +-2%.
A2. Gravity scaling: same held pose (GD08_HAIR_HOLDPOSE) run at rate 24 and at rate 60: after settling, the strand
    rest directions agree within 1 deg; the number of STEPS to settle (tip change < 0.5 deg per step) agrees within
    10%, so in seconds the rate-24 run settles 2.5x (+-0.3) later.
A3. Resets: GD08_HAIRANGLELOG reset lines = number of shot starts that teleport the member (+ intro shots), and no
    reset line at a shot start whose targets all have teleport = false (check with a forced shot that has teleport
    false, or a dev-modified shot: 0 resets). Every reset is followed by exactly one rate-15 settling step.
A4. Reset rest frame: at each reset the first segment's direction vs the bind chain (base x root-parent) is
    0.0 +- 0.5 deg for all strands (already logged by GD08_HAIRLOG "hair rest").
A5. Free swing within a shot (paced 24 Hz): over any 3 s window without a reset in a close shot of the drummer
    (japanhair1) or guitarist (hair_ramones), the tip angle in the head frame varies by >= 10 deg, and with the head
    held (GD08_HAIR_HOLDPOSE) the tip change per step is < 0.5 deg after 36 steps (1.5 s at 24 Hz).
A6. Rendered, not only simulated: in a held-pose close-up, toggling the simulation off (simulate forced false, dev
    switch) vs on must move the hair mesh silhouette: >= 3% of the hair-mask pixels differ between the two 1280x720
    renders 1 s after the hold; if 0%, the skinned hair is not driven by the strand bones (separate bug).
A7. Hookup unchanged: bandcheck hooked pairs per hair identical before/after (hair_ramones 24 pairs); hooked points
    inside their hooked collide after a step: 0.
A8. Calibration against the original (to do, not done in r68): unlock the venue-select modifier, play a song in a
    non-video venue with a long-haired member close to camera, record at >= 20 fps, count distinct world frames per
    second first (expect 24 under ProFilm), then track the tip vs head over 3 s; ours on the same hair asset and shot
    type must give a tip-angle range within +-30% of the original's.
