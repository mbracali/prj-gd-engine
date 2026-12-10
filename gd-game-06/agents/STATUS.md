# gd06 status (short; read this first, PROGRESS.md is the full log)

Updated 2026-12-10. Branch feature/gd06-next-level. Runbook: "20261208 - New game from ISO V1.md".

## Gates
- 0-4 pass, 6 pass (12-10).
- 5 Gameplay: MATCH 39/50 (78%), replay 128/128 identical (12-10).
- 7 Stage: venuetest 60/240, chartest, 390 lineups green; 5-moments comparison waits on lab stage tapes (--stagetest ready, 096fb8e3).
- 8 Modes: pass 12-10 (open research: Q1, cash screen after LEAVE).
- 9 Universal: pass 12-10.
- 11 Bundles: pass 12-10 (Wine and CHD not run, reasons in bundle.md).
- 10 open (after 5 and 7).
- New save with The Glitches (U13) opens band choice by design; walks use GD06_NO_GLITCHES=1 to test name entry.

## How work runs now (token rules, owner 2026-12-10)
- Fresh agent per work package, ~10-line brief pointing at a handoff file; retire at ~150k context.
- Handoffs: agents/handoff/{dev1,dev2,ui}.md, research/handoff_lab.md.
- Replay check: tools/replay_check.sh (102 tapes in ~5 s); agents only for differences.
- Reports <= 10 lines; results in files.
- Sonnet for recounts/walks/docs.
- At most 2 working agents.

## D19 (owner 12-10)
Partial: lab 240 FPS, bot-slow last frame. Prove: everything below except those two.
- boss battle tape;
- tilt;
- gem screen positions;
- light colours;
- band bones;
- lab 240 FPS;
- bot-slow last frame.

## Pending code
- ui/song_screen.cpp: live boss KO must call SongEnd::bossKo(lostMs_, deltaS) instead of failed() (round 30); do after the render agent commits song_screen.cpp.

## Research queue (next research agent)

- tapes.md: the strum column is the bar state (a strum held over consecutive lines counts once; 111 cases in seed tapes). Confirm and add to tapes.md.
- Q2 meter line L+4 (tapes) vs L+5 (code): one lab log of crowd/meter over L..L+8.

## Lab
The queue runs unattended (see research/handoff_lab.md). Stage tapes step 1 (cam rot/fov, rng_a) and step 2 (cam metadata, 2 builds max) come after the Gate 5 items.
