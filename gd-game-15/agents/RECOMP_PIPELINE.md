# gd-game-15 recomp-assisted pipeline (working notes)

Status: Phase 1 complete, 2026-12-19. Tooling only. Nothing here is shipped.

## What this is
XenonRecomp (MIT, `hedge-dev`) is used as an **analysis tool and a runnable
oracle** to accelerate the clean-room reimplementation of Guitar Hero: Van Halen
(gd-game-15), exactly as Ghidra and Xenia are used. The shipped product stays a
clean-room C++17/SDL3/OpenGL engine (delta on gd-game-10). All recompiler input
and output lives under git-ignored paths and is **never committed or shipped**:
- `extracted/default.xex`            — the owner's own disc (`*.xex` ignored)
- `local_builds/xenonrecomp/`        — the MIT toolchain, built with Clang 20
- `local_builds/recomp-out/`         — generated artifacts (jump tables, C++)

## Facts re-derived from OUR disc
- XEX: media ID `4B8BD7DD`, title ID `4156083D`; 10.53 MB.
- Image base `0x82000000`, size `0xDD0000`; entry `0x821CA530`.
- `.text` `0x820F0000` size `0x7395F4` (~7.5 MB of code).
- Register save/restore helpers (found by first-instruction byte patterns,
  `local_builds/find_addrs.cpp`):
  - restgprlr_14 `0x8253E550`  savegprlr_14 `0x8253E500`
  - restfpr_14   `0x8253EDDC`  savefpr_14   `0x8253ED90`
  - restvmx_14   `0x8253EAA8`  savevmx_14   `0x8253E810`
  - restvmx_64   `0x8253EB3C`  savevmx_64   `0x8253E8A4`

## Outputs
- `recomp-out/vh_switch_tables.toml` — 7,055-line jump-table map (XenonAnalyse).
- `recomp-out/vh.toml`               — recompiler config (paths + the 8 addresses).
- `recomp-out/ppc/`                  — 211 files, 134 MB generated C++.
  - `ppc_func_mapping.cpp` — **53,222 functions** with exact boundaries. This is
    the scaffold for Ghidra: create a function at every address instead of
    hand-discovering them, then transfer gd-game-10's confirmed names.

## Reproduce
```
# 1. extract the XEX (one-shot script, scratchpad)
python3 <scratchpad>/extract_xex.py "<VH iso>" extracted
# 2. build the toolchain (Clang 20 required; gcc rejected: anon-aggregate ctors)
cmake -S local_builds/xenonrecomp -B local_builds/xenonrecomp/build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=/home/marcelobracali/tools/llvm-20.1.8/bin/clang \
  -DCMAKE_CXX_COMPILER=/home/marcelobracali/tools/llvm-20.1.8/bin/clang++
cmake --build local_builds/xenonrecomp/build -j4
# 3. jump tables, then recompile
.../XenonAnalyse extracted/default.xex recomp-out/vh_switch_tables.toml
.../XenonRecomp recomp-out/vh.toml .../XenonUtils/ppc_context.h
```

## Phase 2 gap (to make the oracle RUN) — finite and known
### CPU opcodes: 1,708 -> 47 sites (97% done, compile-verified)
Implemented in `XenonRecomp/recompiler.cpp` (our edit, after `PPC_INST_ATTN`),
each an exact mirror of an existing sibling: all load/store-with-update
(lhzu/lhau/lhzux/lbzux/lwzux/lfsu/lfsux/lfdu/sthu/sthux/stbux/stdux/stfsu/
stfsux/stfdu), bdzf, lhbrx, eqv, addc, dcbst(no-op), vsel128, vandc.
Re-run: `recomp-out/recomp_run2.log`.

**Still deferred (47 sites, correctness-sensitive — leave as loud debug-breaks
until verified against XenonTests / Xenia PPC tests, do NOT guess):**
subfze(15), addme(14) — carry-flag 32/64-bit semantics; vpkswss128(13),
vcfpuxws128(1) — saturating pack / fp->uint convert (reversed-vector
convention); frsqrte(2) — scalar reciprocal-sqrt estimate precision.

### Function boundaries
- **17 functions** need explicit `functions = [...]` boundaries in vh.toml
  (jump tables crossing the analyzer's function bounds, "jump outside function").
- Runtime: `~/tools/rexglue-sdk-v0.13.1` (Xenia-derived) is the candidate runtime
  (GPU/audio/kernel) to pair with the generated C++. To evaluate for the oracle
  only; not a shipped dependency.

## The runnable oracle: ReXGlue (the better path, done)
`~/tools/rexglue-sdk-v0.13.1` (BSD-3 source; GPL binary via FFmpeg) is a full
end-to-end SDK (its own recompiler + Vulkan/audio/kernel runtime + cross-platform
app, Linux/macOS/arm64). It is **already built** at
`out/install/linux-amd64` — no heavy SDK rebuild needed. Used as a local oracle
only; never copied into our engine, never shipped.

Pipeline (project git-ignored at `local_builds/rexglue-vh`):
```
rexglue init --project-name gd15vh --xex-path <default.xex> --game-root <extracted> --project-root rexglue-vh
rexglue codegen gd15vh_manifest.toml --threads 4          # 258 files / 133 MB, 0 unrecognized, 0 jumptable errors
cmake -S . -B out/build/linux -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_C_COMPILER=.../clang-20 -DCMAKE_CXX_COMPILER=.../clang++ \
  -DCMAKE_PREFIX_PATH=~/tools/rexglue-sdk-v0.13.1/out/install/linux-amd64 \
  -DREXGLUE_LLD=~/tools/llvm-20.1.8/bin/ld.lld                # lld required (large code model)
ninja -C out/build/linux -j4                                  # peak RSS ~0.7 GB, 14 GB free throughout
```
Result: **native `gd15vh` executable (91 MB) runs**; all runtime modules load
(filesystem/hid/apu/ui/gpu-xenos-vulkan/xam/xbdm/kernel), SDL input inits, and
it reaches window creation. ReXGlue's recompiler cleanly handles the whole XEX
(exceptions/vtables/jump tables), so the hedge-dev 47-opcode/17-boundary gap is
moot for the oracle.

### To render actual frames (remaining)
1. **Vulkan display** — TitleApp requires a real window surface; `SDL_VIDEODRIVER=dummy`
   loads but can't present. Needs a Vulkan-capable display (the owner's `:5`
   Xenia display, or Xvfb+lavapipe for a slow software frame), not pure headless.
2. **Full game filesystem** — `extracted/` has only `default.xex`. Boot needs the
   whole partition (~4.8 GB, extract with `xdvdfs.py extract` or ReXGlue `vfs`).

## Next
- Ghidra: load decompressed image (PowerPC 64 BE) at `0x82000000`, create
  functions from `ppc_func_mapping.cpp`, transfer gd-game-10 names by matcher.
- Engine: M0 delta-copy gd-game-10 -> gd-game-15 (its own milestone).
