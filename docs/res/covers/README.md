# Per-game cover art

One cover per game, named by its Guitar Dream id (`gdNN.<ext>`), matching the
ids in [`gd-engine-launcher/package/recomplauncher.json`](../../../gd-engine-launcher/package/recomplauncher.json)
and the game table in the root [`README.md`](../../../README.md). Portrait box
art (~800 x 1186).

## How these reach the RecompLauncher store

RecompLauncher has **no manifest field and no release-file convention for
per-game cover art**. A pack's per-game covers are set on the
**recomplauncher.com developer dashboard**, not from this repo:

1. Sign in at <https://recomplauncher.com/dev> with the GitHub account that owns
   the repo; it finds the claimed recomp (`mbracali/prj-gd-engine`).
2. Open the recomp's page and edit its art; upload each `gdNN` cover for the
   matching game in the pack.

Until a per-game cover is uploaded there, the store falls back to the release's
hero/cover for every tile (which is why all games showed the same image). The
manifest controls the per-game **console tag** (`games[].console`) and the tile
**name** (where we also note "% playable"); it cannot control the cover.

## Mapping

| id | Game |
|----|------|
| gd01 | Guitar Hero |
| gd02 | Guitar Hero II |
| gd03 | Guitar Hero Encore: Rocks the 80s |
| gd04 | Guitar Hero III: Legends of Rock |
| gd05 | Rock Band |
| gd06 | Guitar Hero: Aerosmith |
| gd07 | Guitar Hero World Tour |
| gd09 | The Beatles: Rock Band |
| gd10 | Guitar Hero: Metallica |
| gd11 | Guitar Hero: Smash Hits |
| gd12 | Guitar Hero 5 |
| gd13 | Lego Rock Band |
| gd14 | Band Hero |
| gd15 | Guitar Hero: Van Halen |
| gd16 | Green Day: Rock Band |
| gd17 | Guitar Hero: Warriors of Rock |
| gd18 | Rock Band 3 |
| gd19 | Rock Band 4 |
| gd25 | DJ Hero |
| gd26 | DJ Hero 2 |
| gd27 | Guitar Hero Live |
