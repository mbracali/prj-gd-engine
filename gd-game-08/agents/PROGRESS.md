# gd08 progress

Mode: **new game** (run 1, 12-22, branch feature/wave-14-rockband2plusplus). Base: gd05 engine copied.

- 12-29..30 audit 3 batches 6-8 and owner demo fixes (rules 5-13): big club TV wall crow rig only in its texture (no rainbow
  sheet), hair stepped per paced picture with resets from the animated pose, bass super streak / highway / spotlight scroll
  every frame (anim filter wrap precision), drummer keeps playing after directed cuts, lyrics from text events (13 songs),
  skin composite flip no longer flips normal/spec maps (forehead, jaw, neck, arm and chest marks gone), band normal decode,
  half-Lambert ramp, skin specular. Venue halftone art confirmed as the original's.
- Open: slowdown (one run missed 36/1527 autoplay notes), vocalist side-bang twist, rim blow-out at strong rim presets
  (needs an original frame), skin vs clothes colour adjust in silhouette venues, rb_creator_textures focus step.
- 12-28 rounds 2-8 vs the original in Xenia (C14-C38): real-key menus, menu motion and layout, music-video venues
  (band via TexRenderers, film leader, PostProc rev-20 effects from GPU traces), song intro cards, band rigs playing their
  parsers, crowd clips, fail retract, Tour from a new save to the first gig and back (Boston world map, CONTINUE TOUR),
  first-boot dialogs, menu video + SFX (devv now built with FFmpeg). Two full audits: docs/spec/gd08_gaps.md (50) and
  gd08_gaps2.md (old 50: 31 fixed, 13 partly; 13 new). Scores match the original (drums 99,925/942, bass 78,386 vs 78,385).
- Open: right tentacle (projected type-3 light), UI depth of field / creator + hub framing, lobby rocker offset, video_02
  blue (15.6 vs 2.6 %), fail static bands, small score drift, dialog wraps; vocals unverifiable (no mic in Xenia).
- 12-22 run 1 (C1-C13): boots, all 84 songs play (mogg v12), RB2 HUD, full loop, band, vocals, Options/Extras/Training/Store.
- Reference: Xenia works (patches, HOWTO ~/gd-scratch/gd08/xn/); captures under ~/gd-scratch/gd08/xref/.
- Check: `tools/check.sh gd08`. Launcher: `gd-engine-launcher/scripts/build.sh linux --only 08`. Specs: docs/spec/gd08_*.md.

## Earlier

- C1 boot to main menu; C2 a song plays (silent, mogg v12); C3 menus reach a song: quickplay walk title > main > quickplay submenu > song list > difficulty > game, check.sh gd08 all PASS (walk 19 s).
