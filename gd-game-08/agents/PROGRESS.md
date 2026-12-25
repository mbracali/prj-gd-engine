# gd08 progress

Mode: **new game** (run 1, 12-22, branch feature/wave-14-rockband2plusplus). Base: gd05 engine copied.

- 12-22 run 1 (C1-C13): RB2 boots to its menu, every disc song (84/84, mogg v12) plays with the RB2 HUD,
  full loop (results, pause, lose, every part), band on stage with camera cuts, RB2 vocal track,
  Options/Extras/Training/Store screens. Completeness 0.6 (M6/10), ready_to_play true.
- Open: Tour band list empty (tour band, rb_band_provider), lessons not started, Modify Game empty,
  drummer's right stick, hair/cloth physics, two-colour clothes, vocal meters, star thresholds unverified.
- Blocked: Xenia reference (Windows hangs on EA logo; Linux build asserts in game).
- Check: `tools/check.sh gd08`. Walks: `build/devv/gd08 <iso> --walktest quickplay|results|pause|lose|parts|rb2_screens|options|extras`.
- Launcher: `gd-engine-launcher/scripts/build.sh linux --only 08` (via tools/gdrun.sh build, -j4).
- Per-card detail: agents/CHANGES.md. Mogg v12: docs/spec/gd08_mogg_v12.md.

## Earlier

- C1 boot to main menu; C2 a song plays (silent, mogg v12); C3 menus reach a song: quickplay walk title > main > quickplay submenu > song list > difficulty > game, check.sh gd08 all PASS (walk 19 s).
