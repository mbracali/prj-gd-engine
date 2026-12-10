# gd06 bundle check (Gate 11)

Run 2026-12-10, branch feature/gd06-next-level, launcher_version 1.1.18 (unchanged).
Local builds with `gd-engine-launcher/scripts/build.sh <platform> --only 06` (one at a time, CMAKE_BUILD_PARALLEL_LEVEL=4, behind memguard).
`--only 06` rebuilds the gd06 module and reuses the other games' modules from the previous local build.
Output is in `gd-engine-launcher/local_builds/gdul-1.1.18-<platform>/` (git-ignored).

## verify_bundle.sh

| Platform | Command | Result | Evidence |
|---|---|---|---|
| Linux | `scripts/verify_bundle.sh local_builds/gdul-1.1.18-linux-x86_64` | pass, rc 0 | "complete (8 game module(s) with their libraries)"; `gd-game-06/gd-game-06.so` 11.8 MB, buildkey 4d07e84d..., libavcodec.so.61, libavformat.so.61, libavutil.so.59, libopenal.so.1; `nm -D` exports gd_game_run, gd_game_explore, gd_game_songs, gd_game_ui_sounds |
| AppImage | `scripts/build.sh appimage`, then `scripts/verify_bundle.sh local_builds/gdul-1.1.18-appimage-x86_64/gdul-1.1.18-linux-x86_64.AppImage` | pass, rc 0 | "complete (8 game module(s) ...)"; unpacked with --appimage-extract, `squashfs-root/gd-engine-games/gd-game-06/gd-game-06.so` present (modules 01..07 listed) |
| Steam Deck | `scripts/build.sh steamdeck --only 06` (podman, Valve sniper SDK), then verify on `gdul-1.1.18-steamdeck-x86_64` | pass, rc 0 | "complete (8 game module(s) ...)"; STEAM-DECK.txt present; gd-game-06.so 13.4 MB with the same four FFmpeg/OpenAL libraries |
| Windows | `scripts/build.sh windows --only 06` (MinGW-w64), then verify on `gdul-1.1.18-windows-x86_64` | pass, rc 0 | "complete (8 game module(s) ...)"; gd-game-06.dll 11.5 MB, avcodec-61.dll, avformat-61.dll, avutil-59.dll, OpenAL32.dll, libwinpthread-1.dll; launcher is a PE32+ x86-64 GUI exe |
| Android | `scripts/build.sh android --only 06,07` (NDK 28.2, JDK 21), then verify on `gdul-1.1.18-android-arm64/gdul-1.1.18-android-arm64.apk` | pass, rc 0 | "APK ABI: arm64-v8a", "complete (8 game module(s) ...)"; apk has lib/arm64-v8a/libgd-game-01..07.so and 10 (including libgd-game-06.so) |
| Android on a real device | | not tested | no device; the runbook allows `not tested` |

Notes:
- verify_bundle.sh on the Linux folder with `steamdeck` as the system fails on purpose (no STEAM-DECK.txt). It is the wrong folder for that argument.
- The previous local Android APK (1.1.15) had no gd06 and no gd07 module. Its verify said "complete (6)" because gd06 was not ready_to_play then. A new build with `--only 06` alone stops with "--only cannot skip it (no reusable previous module)" for gd07; 06,07 fixes it. Reused modules of other games are "may be stale" by design of `--only`.
- The Windows launcher did not compile at first: `launcher/src/explorer.cpp:778` uses `%zu` in SDL_snprintf, which MinGW warns about, and build.sh treats any launcher warning as a failure. Not in gd-game-06 or the bundle scripts. I built with a temporary one-line change (`%llu` plus a cast), reverted afterwards (working tree clean). Fix to schedule for the launcher owner: use `%llu` with `(unsigned long long)` there.
- gd06's Android module build shows 5 warnings: two in gd-game-06 (unused `this` capture in app.cpp:598, unused `printed_` in tests/formattest.cpp:91), both fixed in this run (behaviour neutral, uncommitted). The other three come from gd-engine-core (gh3 xma_stream.h `frames_`, rb1 vorbis_stream.h `seek` missing `override`); left alone. Because of these two edits the Linux/Windows/Deck modules built before them have a different build key than the current source, with identical behaviour.

## Wine

not run: wine is not installed on this machine (no `wine`, `wine64`). The Windows build was checked as a PE and by verify_bundle.sh only. No large install made.

## Paths with special characters

Name used for the folders and files: spaces, accents, an em dash, brackets, an ampersand, an emoji, an apostrophe and double quotes, for example `stage Ünï & [x] 🎸 it's "q"/original_isos/Aerosmith — Édição (USA) [x] "q".iso` (a symlink to the real ISO).

| Case | Command | Result |
|---|---|---|
| ISO, dev binary | `gd06 "<special folder>/Guitar Hero — Aerosmith (Édição) [USA] 🎸 it's "q".iso" --selftest` | pass, rc 0, "selftest: all charts fully hit" |
| ISO, launcher (Linux bundle copied into a special-named folder, special-named ISO in its original_isos/) | `launcher --explore gd06 --exit-after` with GDUL_SCRIPT, offscreen | pass, rc 0: disc found, module loaded, "explore gd-game-06: Chars / Axel shown", screenshot saved under the same special path |
| ISO inside a sub-folder of original_isos | same | not found: the launcher's scan is not recursive, by design (0 .iso) |
| CHD | see below | see below |
| CHD | not run | chdman createdvd used ~20 GB of RAM on the 7.8 GB ISO and was killed by the kernel OOM killer twice (08:52, 10:26), taking the session with it. CHD reading is shared core code (gd/core/platform/chd.h, GDUL-030); the owner can make a CHD outside the session and test it later. |
