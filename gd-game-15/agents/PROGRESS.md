# gd-game-15 (Guitar Hero: Van Halen) — progress

## 2026-12-19 — Recomp-assisted bring-up + M0

Branch: `feature/recomp-store-overhaul` (shared with another agent on gd-game-07;
I work only in `gd-game-15/` + git-ignored tooling, never touch gd07/gd10).
Nothing committed/pushed — owner commits. Memory-safe throughout (≤~1 GB builds).

### Tooling (git-ignored; never shipped — see RECOMP_PIPELINE.md)
- hedge-dev XenonRecomp (MIT) built with Clang 20; recompiled VH's own XEX ->
  **53,222-function map** (`local_builds/recomp-out/ppc/ppc_func_mapping.cpp`).
  The clean-room RE accelerator: create every function in Ghidra from this,
  transfer gd-10 names by matcher, instead of hand-finding them.
- ReXGlue SDK (BSD-3 src / GPL binary via FFmpeg), already built locally, used
  as a runnable oracle: `rexglue init`+`codegen` -> clean recompile (0 unknown
  ops), built a native `gd15vh` (91 MB) that boots the full runtime
  (Vulkan/audio/kernel) to window creation. Rendering frames still needs a
  Vulkan display + the full disc (see RECOMP_PIPELINE.md).

### M0 — DONE: gd-game-15 is a clean-room engine (delta on gd-game-10)
- Delta-copied gd-game-10's 349 tracked source files -> gd-game-15, renamed
  gd10->gd15 / GD10->GD15 (content + paths: GD15Activity.java, gd15.icns/.ico,
  gd15_icon*.png). Zero stale gd10 references. gd15's own identity files
  (game-info.yaml, KICKOFF, README, agent-instructions, CHANGELOG, agents/)
  preserved; recomp tooling preserved.
- Builds clean: `cd engine && cmake -S . -B build/linux -G Ninja
  -DCMAKE_BUILD_TYPE=Release -DGD15_VIDEO=OFF && CMAKE_BUILD_PARALLEL_LEVEL=4
  cmake --build build/linux` -> `build/linux/gd15` (12 MB), **0 warnings**,
  385 steps. Binary runs.
- Version left at 0.0.0 (never bump unasked). ready_to_play still false.

### Next (the clean-room reimplementation proper, per docs/spikes/GD-GAME-15_KICKOFF.md)
- Ghidra: import VH XEX, create functions from the 53k map, transfer gd-10
  names by matcher. Every gd-10 rule is [I] here until re-confirmed at VH's
  addresses on our disc.
- M1 data layer -> M4 proof-of-concept (one song, one VH venue), then M5+.
- Write `gd-game-15/docs/vh-vs-metallica.md` (the main delta doc).
- The copied engine is still Metallica's logic/data expectations; adapt to VH's
  songlist.qb, venues, characters, menus, store — found on OUR disc, our words.
