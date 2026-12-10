# gd06 status (short; read this first, PROGRESS.md is the full log)

Updated 2026-12-10. Branch feature/gd06-next-level. Runbook: "20261208 - New game from ISO V1.md".

## Gates
- 0-4 pass, 6 pass (12-10).
- 5 Gameplay: MATCH 39/50 (78%), replay 100/102 (only bot-slow _1/_2, 1 frame at 0.8, parked).
- 7 Stage: venuetest 60/240, chartest, 390 lineups green; 5-moments comparison waits on lab stage tapes (--stagetest ready, 096fb8e3).
- 8 Modes: pass 12-10 (open research: Q1, cash screen after LEAVE).
- 9 Universal: pass 12-10.
- 10, 11 open.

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

## Research queue (next research agent)
- OPEN_QUESTIONS.md Q1: String vs WString equality in the script VM (new save opens band choice instead of name entry).
- Career: second song after LEAVE skips the cash screen (check career_find_newspaper_successor).

- seed7 pair (new lab tapes): song_time jumps 10.583 -> -3.000 at line 1120 (restart?), replay differs there. Ask the lab what that run did.

## Lab
The queue runs unattended (see research/handoff_lab.md). Stage tapes step 1 (cam rot/fov, rng_a) and step 2 (cam metadata, 2 builds max) come after the Gate 5 items.
