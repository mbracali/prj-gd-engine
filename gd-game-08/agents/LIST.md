# gd08 LIST (new game, milestones)

Mode: **new game**. Base: gd-game-05 (Rock Band 1) engine copied as gd08 (owner: "just make it work", 12-22).

| Milestone | What I see in the launcher | Status |
|---|---|---|
| M1 Boots | RB2 starts in the launcher, its own logo/title | done (C1) |
| M2 Main menu | RB2's real menu, fonts, navigable | done (C3): camshot framing, focus highlight, submenus on open; mouse not checked by hand |
| M3 Song list | every disc song, real name/artist | partly (C3): every disc song A-Z with real names, picks and starts the song; artist/album art panel and other sorts not drawn yet |
| M4 Song plays | audio + highway in time | partly (C2): RB2 track, notes in time, venue; silent (mogg v12 cipher, U-C2-1) |
| M5 Playable | hit/miss, score, streak, SP | partly (C2, C6): judged and scored, Overdrive; RB2 HUD drawn on the track (Overdrive bar, multiplier dial, deploy look, smasher anims) |
| M6-M10 | full loop, stage, screens, modes, inputs | later runs |

Disc facts: title ID 45410869; gen/main_xbox.hdr = same Park-Miller cipher as RB1, header version 5
(path list of the 3 arks, u64 entry offsets, 24-byte entries, 9177 files).
Blocked: Xenia reference captures (hangs on the EA logo; retrying with less logging).
Unknowns (C2): U-C2-1 mogg v12 (all 84 songs): 72 bytes after the map (16-byte counter, 2 u64, 32 bytes, u64 index 0..10); the v11 key does not decipher it. U-C2-2 RB2's strum rule for strummed gems under 52 ms apart (bodhisattva Expert).
