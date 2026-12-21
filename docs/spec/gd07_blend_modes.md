# gd07 material blend modes 0-14 (card 28b)

Clock: none (per-draw render state). Evidence: gd-game-07/research/card28b/ (evidence.md, out.txt). Xenos/D3D enums: factors 0 ZERO, 1 ONE, 6 SRCALPHA, 7 INVSRCALPHA, 8 DESTCOLOR, 9 INVDESTCOLOR; ops ADD, REVSUBTRACT. The word goes raw into render target 0's blend control (evidence.md line 2).

1. Colour (src, op, dst) / alpha (src, op, dst), any mode not 1-14 = mode 0:
   0 ONE ADD ZERO / same. 1 SRCALPHA ADD ONE / same. 2 SRCALPHA REVSUBTRACT ONE / same. 3 SRCALPHA ADD INVSRCALPHA / same. 4 ZERO ADD SRCALPHA / same. 5 DESTCOLOR ADD ONE / same. 6 DESTCOLOR ADD ZERO / ONE ADD ZERO. 7 ONE ADD ONE / same. 8 SRCALPHA ADD INVSRCALPHA / ONE ADD ZERO.
   9 SRCALPHA ADD INVSRCALPHA / ONE ADD ONE. 10 ONE ADD INVSRCALPHA / same. 11 ONE ADD SRCALPHA / same. 12 DESTCOLOR ADD ONE / ONE ADD ZERO. 13 INVDESTCOLOR REVSUBTRACT ONE / ONE ADD ZERO. 14 ONE REVSUBTRACT ONE / same.
2. Versus the port's 13-entry table: WT inserted two modes. WT 9 and 11 are new; WT 10 = port 9 but with the alpha channel blended the same way (port: alpha ONE/ZERO); WT 12, 13, 14 = port 10, 11, 12. So port 9-12 must shift and 13-14 are missing (evidence.md line 2).
3. The blend mode changes nothing else: alpha test, depth write, depth test, cull and stencil come only from the material flags word (alpha test off = flag 64, depth write off = flag 32), set in the same function before the blend (evidence.md line 3).
4. Disc materials: 0 of 5389 scene/model/skin materials use modes 9-14 (mode 0: 4525, 1: 149, 3: 713, 5: 2; out.txt). Modes 9-14 only come from code-made materials.
5. Mode 10 (premultiplied) is set by code for: the 3D light volumes and 2D light volumes (sys_lightvolume3d / sys_lightvolume2d, venue light cones and haze; also alpha test off, depth write off, no stencil ref), materials whose template has flag 4096 (also depth write off), a draw path whose shader has flag 262144 (alpha test off), and one more element class that turns alpha test off (evidence.md lines 5-7).
6. Mode 11 is set by code for sys_noise (screen noise) and sys_uberscreenfx (bloom/screen effects) (evidence.md line 8). Test: venue light cones and main-menu haze (mode 10), bloom and film noise (mode 11).
7. UNKNOWN: no writer of modes 9, 12, 13 or 14 found; I grepped constant stores only, not modes copied from a variable (e.g. UI/particle blend keys).
