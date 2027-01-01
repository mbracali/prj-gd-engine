# gd09 progress

Mode: **new game** (wave 15, 12-30, branch feature/wave15-insects). Base: gd08 engine copied.

- 12-30..31 run 1 (C1-C12, research r1/r2/r4-r7, audit a1):
  - Boots through the four logo cards and the intro movie to the main menu; every menu branch opens.
  - Quickplay: lobby, song list (album art, difficulty bars), part (Vocals or Harmony) and difficulty, loading, gameplay, results.
  - Story: a local profile, story select, chapter hub and select, chapter songs, results, rewards.
  - Gameplay: venue and scenes from P9SongPref, the P9Director on song.anim (shots, configurations, post, scene triggers),
    the four Beatles lit by their member environs, playing their parsers (Ringo's sticks on the note times, fret and strum hands),
    lipsync, eyes and blinks, hair and wind, dream outfits, 3D crowd with extras, win and lose sequences, harmony vocals (HARM1-3).
  - Song audio is silent by owner-facing decision: song moggs are v16 (per-file keys); no key or decryption is added.
- Open: track sits about 15 px high (needs a GPU trace), Cavern extras unlit, loading venue art and "Press START" wait,
  story intro movie, photos and save, story select lists about 265 px right, Shea s60/s90 extras framing, rooftop s90 shot,
  harmony vocals unverifiable against the original (no mic in Xenia).
- Reference: Xenia works (HOWTO ~/gd-scratch/gd09/xn/); stills under ~/gd-scratch/gd09/xref/ and a1/xref2/.
- Check: `tools/check.sh gd09` (boot, selftest, quickplay, results and story walks). Launcher: `scripts/build.sh linux --only 09`.
  Specs: docs/spec/gd09_*.md.

- 12-31..01-01 run 2 (C13-C23, research r8-r15, audits a2/a3):
  - Loading screens, chapter movie, rewards and photos, story save; Beatles song-list sorts and bass-score toggle (Custom Songs on the orange fret).
  - Venue start triggers, dreamscape scenes, seeded shot pick, DOF, three-level bloom with a stored mask, cone beams with the original mesh, PostProc parameter cross-fades, Environ colour keys, CharCollide camera parents, particle and light keys.
  - Verified on the Vulkan path (NVIDIA window and AMD offscreen): 120 fps at vsync 120; menus 1.0-4.0, Rooftop sky and Budokan match.
  - Released as playable at 58% (gd09 0.0.1, launcher 1.1.21). Open items: backlog GD09-004.
