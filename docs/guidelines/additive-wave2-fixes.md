# Additive Music — Wave 2 FIXES contract (owner test round, 2026-11-27)

Owner tested the shipped AppImage and found bugs across the five-game additive
cross-play. This is the single source of truth for the fix round. It supplements
`additive-wave2-contract.md` (do not contradict it). Reference implementation that
WORKS: GH2 (`gd-game-02`) — its overlay opens on the yellow fret, lists the other
games, and plays them. When in doubt, mirror gd02.

Games (README / launch-year order — **this is the canonical order everywhere**):
`gd-game-01` GH1 → `gd-game-02` GH2 → `gd-game-03` Rocks the 80s →
`gd-game-04` GH3: Legends of Rock → `gd-game-05` Rock Band.

## Cross-cutting rules (ALL hosts)

1. **Overlay game order = canonical order by game id.** The Custom Songs overlay
   lists the OTHER four games sorted by gd-game id ascending (01,02,03,04,05 →
   GH1, GH2, Rocks the 80s, GH3, Rock Band), skipping the host. Do NOT order by
   disc-scan order, hash, or whatever came back from config. Sort explicitly.

2. **Open-trigger fret.** The overlay opens with the **yellow fret** on the Quick
   Play song-select screen in every host **except Rock Band (gd-game-05)**. In
   gd02 the binding is the helpbar item `{fret3, port_custom_songs}` inserted
   before `strum` on `qp_selsong_screen`, plus the fret3 handler calling
   `openCustomSongs()`. Mirror that. Map "yellow" to your engine's correct fret
   token (gd02: yellow = `fret3`, blue = `fret4`).

   - **gd-game-05 (Rock Band) uses the BLUE fret, not yellow.** Rock Band's
     setlist already binds yellow to change the sort, so the overlay must move to
     blue (`fret4`), and the sort stays on yellow. Fix the conflict so yellow only
     sorts and blue only opens the overlay.

3. **The legend/help bar MUST show the overlay hint** (e.g. "CUSTOM SONGS") on the
   song-select screen, and it must NOT overlap the adjacent legend buttons. gd02's
   hint currently renders slightly on top of its neighbours — nudge spacing so it
   sits cleanly in the row.

4. **Foreign songs must actually load and list.** If the overlay opens but shows
   no other games' songs, the foreign library was not populated for that host —
   fix the loader so every enabled source (gd-game-01/02/03/04/05 minus the host)
   appears.

5. **Band + venue present for every foreign song**, matching GH1/GH2 as shipped:
   a real native venue (never battle/empty) and the band on stage and present.
   Exact guitarist fretting/strum sync to the foreign chart stays the deferred
   limitation — but the band must still be ON STAGE. "No band on stage" is a bug.

6. **No freeze, no hard FPS collapse.** Selecting or starting a foreign song must
   not hang or tank the frame rate. If a host transcodes foreign audio (gd01/gd03
   VGS path), do not block the main thread decoding the whole song up front;
   stream/transcode incrementally like the native path.

## Build / verify (RAM-bounded — STRICT)
- Build ONLY your own game's module/devv target, at **`-j2`**. Do NOT run the full
  launcher build or build an AppImage — the supervisor does the bundle.
- Do NOT run any git commit/reset/checkout/add. Leave your changes uncommitted in
  the working tree; the supervisor commits each game separately.
- Touch ONLY files under your own `gd-game-0X/`. Siblings are editing other games
  in the same tree concurrently.
- Headless-verify your host: overlay opens on the right fret, lists the other four
  games in canonical order, a foreign song from each troubled source loads +
  plays + shows a band. Report: root-cause diagnosis, files changed, exact verify
  command + result, and anything you could NOT verify. No false "fixed" claims.

## Authorship
English only. No launcher version bump. Commits (supervisor makes them) are
authored as the owner with **no Claude co-author / footer**.
