# gd07 crowd facing (card 268)

Source: the crowd scripts (research/card2/all.txt, lines 75742-75915), the executable's per-frame crowd-camera update (disassembly in research/card268/asm2v.txt, constants in rf2/rf4.txt) and the zone data (cm.txt). Clock: once per game frame.
1. Crowd members are not camera-facing billboards. Each crowd type is one skinned 3D ped far below the venue, at (-500, -200 - 100 x index, 0) m, with a fixed yaw of 180 deg. Its own camera renders it into the crowd atlas, and the venue's crowd cards show that picture. So the facing seen on screen comes only from that camera's direction. The ped never turns, and nothing aims at a target node.
2. Each frame the ped camera copies the venue camera's full orientation (left, up and back axes, with roll and pitch), then turns all three about world y by **angle = back.x x 25 deg** (25.0 x 0.017453292 rad). "back" is the venue camera's axis opposite its view direction. The turn is x' = x cos a + z sin a, z' = -x sin a + z cos a.
3. Position = ped position + (0, **1.07**, 0) m + turned back axis x **3.5** m. The camera looks along the turned view direction, hfov **21 deg** (set every frame), far clip 20 m.
4. The turn is skipped only for a crowd entry with a non-zero y rotation. No zone on the disc has one, so the turn always applies.
5. **Ours (gd-game-07/engine/src/render/crowd.cpp, Crowd::render) differs in 3 ways:**
   - **Sign:** ours turns the view direction f (+z) by **+25 deg x f.x**. The original turns back = -f by 25 deg x back.x, which turns the view by **-25 deg x f.x**. On side shots (|f.x| near 1) ours is up to 50 deg off, so members swing toward the camera instead of toward the stage.
   - **Height:** ours uses 1.0 m; the original uses 1.07 m.
   - **Roll:** ours rebuilds an upright camera from world up; the original keeps the venue camera's up axis (turned by the same angle).
6. Our capture: research/card268 side_s19000.png (fixed side camera at x = 9, looking -x, f.x = -1). The crowd there is too dark to judge faces by eye, so the sign was not verified visually.
