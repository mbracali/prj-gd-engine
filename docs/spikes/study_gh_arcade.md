# Study: Guitar Hero Arcade (Raw Thrills, 2009)

Study, 2026-12-08 (W12F-32, GitHub #178, backlog GDALL-087). Research only: nothing was built, run, dumped or
imported. Facts come from public pages (sources at the end); anything not seen in the game's own data is marked
**[I]** (inferred) and must be re-checked on a real dump before any work starts. Every section ends with an empty
**Owner's take:** line.

## Executive summary

| Game | Made by | Year | Base | Fits | Verdict | Value (1-10) |
|---|---|---|---|---|---|---|
| Guitar Hero Arcade | Raw Thrills with Activision and Konami (arcade cabinet) | 2009 (some lists say late 2008) | Guitar Hero III: Legends of Rock gameplay, cut down for arcades [I: same Neversoft engine] | A delta on gd-game-04 (GH3), like gd-game-06 (Aerosmith) | **Researching, in the backlog.** Technically a small delta on gd04 once the data is known; the blocker is the data source (a cabinet's hard drive), not the engine | 4 |

**The key findings.**

- **Same family as our gd04.** The arcade game plays GH3's rules with fewer features (no whammy, Star Power only by
  tilting the guitar, no practice, no character customisation). If its data is GH3's PAK / QB / FSB family, a
  module would reuse almost all of gd04 and only change the menus and the arcade flow, as gd06 does.
- **The songs are already GH3 songs.** The cabinet has 50 songs, and every one of them also exists in GH3 (main
  setlist, bonus songs or GH3's downloadable songs). The issue's "exclusive songs that only came to GH3 as DLC" are
  GH3 DLC on the console side. So most of the value (playing those songs) is a gd04 DLC / song-sharing question
  (GDALL-042), not a new module.
- **The data source is the blocker.** There was never a disc. The game ships on the cabinet's own hard drive and
  operators bought updates from Raw Thrills. Our rule is "the user brings their own original data"; only cabinet
  owners have that, and we have no dump to study. Without one, no format work can start.

Owner's take:

## What it is

| Item | Fact | Source |
|---|---|---|
| Cabinet | Two-player upright, 32" LCD, 8 speakers, 400+ LEDs, two hard-wired "Enduro-AX" guitars with metal frames inside | Raw Thrills product page, arcadeclub.co.uk |
| Guitars | Based on the World Tour guitar, without the slider; heavier than the home guitars | arcade-game-sales.com, arcadeclub.co.uk |
| Developer / publisher | Raw Thrills, with Activision and Konami (Konami distributed it in some regions) | Raw Thrills, arcadeclub.co.uk |
| Release | 2009 (Giant Bomb: 2009-03-15); Arcade Museum lists 2008 | search results, arcade-museum.com |
| Hardware | PC-based Raw Thrills board [I: CPU / GPU / OS not confirmed] | search results |
| Songs | 50 (early material said "over 40"), lead or bass | Raw Thrills, arcade-game-sales.com |
| Updates | Operators could download / buy new software and songs from Raw Thrills; service bulletins (loading-screen hang fix, software enhancements) | Raw Thrills product page |
| Status | Not in production | Raw Thrills product page |

Owner's take:

## Gameplay against GH3 (our gd04)

| Area | Arcade | GH3 (gd04) | What a module would change |
|---|---|---|---|
| Rules | GH3's note, HOPO and scoring rules [I] | Implemented | Nothing, if the tuning data matches |
| Whammy | None | Yes | Hide whammy, no sustain whammy effects |
| Star Power | Tilt only (no Select button) | Tilt or button | Input: tilt only |
| Difficulties | Easy 3 frets, Medium 4, Hard / Expert 5 (same as GH3) | Same | Nothing |
| Modes | Song pick for one or two players (lead / bass), no practice, no career [I: exact mode list unknown] | Career, quickplay, co-op, battle, practice | New front end: attract, insert coin / press start, song pick, results |
| Characters | No customisation | Full | Fixed characters [I: which ones] |
| Credits / timer | Arcade credits, song count per credit [I] | None | An "Arcade rules" menu (free play by default on PC) |
| Lights | 400+ cabinet LEDs driven by the game [I] | None | Optional: ignore, or map to RGB devices later |

Owner's take:

## How it would fit the repo

1. **Get a dump first.** A user who owns a cabinet images its drive (or the operator update media) and tells us the
   file layout. Nothing else can start before that. We never ask for or host the data.
2. **Discovery (GDNN-001 style).** Identify the OS and the executable (likely an x86 PC binary [I], so Ghidra
   without a PowerPC step), the archive formats (expected: GH3's `.pak` / `.qb` / FSB family, maybe the PC
   suffixes of GH3 PC rather than `.xen`), the song list and the tuning QB.
3. **Module as a gd04 delta**, the way gd06 (Aerosmith) reuses gd04: new game-info signature for the launcher,
   new front end (attract, song pick, results), the arcade input rules (tilt-only Star Power, no whammy), everything
   else shared.
4. **Songs without the cabinet.** Independently of the module, the 50 songs are GH3 / GH3 DLC songs, so a GH3 owner
   with those packs gets them through gd04 and song sharing (GDALL-042). That is the cheap path for most players.

Effort, from our git history: gd06, a GH3-family delta, reached 34 % playable over about 10 active days of
commits. An arcade delta should be smaller (no career, fewer menus): **a rough 3-6 active days of agent time after
a dump exists**, plus discovery. Without a dump: zero, nothing to do.

Owner's take:

## Risks and blockers

- **No data source.** No disc, no digital store; only cabinet drives. Very few users can play it with their own
  data, which conflicts with "buy the original media". This is the main reason to keep it in research.
- **Unknown platform.** The board's OS and executable format are not confirmed; protection or encryption on the
  drive is unknown [I].
- **Licensing.** Same rule as every module: no original code or asset in the repo; read the user's own data only.
- **Low reach.** The songs are already reachable through GH3; the arcade adds the flow and the cabinet rules.

Owner's take:

## Backlog candidates

- GDALL-087 (added): research Guitar Hero Arcade as a gd04 delta; blocked until a cabinet dump and its layout are
  available; then a Discovery task and a module number from the owner.

Owner's take:

## Sources

- Raw Thrills product page: https://rawthrills.com/?p=367
- Arcade Club (UK) game page: https://www.arcadeclub.co.uk/games/guitar-hero-arcade/
- Arcade Museum entry: https://arcade-museum.com/Videogame/guitar-hero-arcade
- Arcade Game Sales news: https://www.arcade-game-sales.com/news/guitar-hero-arcade/188.html
- Giant Bomb: https://www.giantbomb.com/games/3030-27138/
- Wikipedia, Guitar Hero series (arcade paragraph): https://en.wikipedia.org/wiki/Guitar_Hero
- Gameplay video from the request (#178): https://www.youtube.com/watch?v=lhUeKY_43H4
