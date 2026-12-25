# gd08 LIST (new game, milestones)

Mode: **new game**. Base: gd-game-05 (Rock Band 1) engine copied as gd08 (owner: "just make it work", 12-22).

| Milestone | What I see in the launcher | Status |
|---|---|---|
| M1 Boots | RB2 starts in the launcher, its own logo/title | done (C1) |
| M2 Main menu | RB2's real menu, fonts, navigable | done (C3, C5) |
| M3 Song list | every disc song, real name/artist | done (C3, C5): A-Z with real names, details card, difficulty dots |
| M4 Song plays | audio + highway in time | done (C4): all 84 songs decrypt (mogg v12) and play in time |
| M5 Playable | hit/miss, score, streak, SP | done (C6): RB2 HUD, Overdrive, judging, scoring |
| M6 Full loop | results > song list, pause, lose, every part | done (C8) |
| M7 Stage | band plays, camera cuts, lights, vocal track | partly (C7, C9, C10, C11, C13): drummer's right stick, hair/cloth physics, two-colour clothes, vocal meters open |
| M8 Screens | Options, Extras, Training, Tour, Store | partly (C12): Options/Extras/Training lists/Store offline work; Tour stops at an empty band select, lessons not started, Modify Game empty |
| M9 Modes | Tour, multiplayer | later runs |
| M10 Inputs | instruments, mic | later runs |

Disc facts: title ID 45410869; gen/main_xbox.hdr = same Park-Miller cipher as RB1, header version 5
(path list of the 3 arks, u64 entry offsets, 24-byte entries, 9177 files).
Blocked: Xenia reference captures (Windows build hangs on the EA logo; native Linux build reaches the game, then RB2 asserts at PC 0x821D0634).
Unknowns: U-C2-2 RB2's strum rule for strummed gems under 52 ms apart (bodhisattva Expert). (U-C2-1 mogg v12 solved in C4, docs/spec/gd08_mogg_v12.md.)
