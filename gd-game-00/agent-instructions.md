# Agent instructions: gd-game-00 (The Jam!)

Read this before working in this folder. It applies to every AI coding agent (Claude Code, Cursor, others).

## How the system works
- Guitar Dream Engine reimplements Guitar Hero / Rock Band engines in C++17 + SDL3 + OpenGL. Each game folder holds one game's engine, docs and tools; the game loads the player's **own** disc image at run time.
- `game-info.yaml` describes the game (names, version, readiness). Keep `guitar_dream_version` equal to the engine's version.
- The Guitar Dream Universal Launcher (`gd-engine-launcher/`) loads each ready game as a module (`gd_game_run`, optional `gd_game_explore`) into its own window, and is the project's only release (`docs/platform/release-process.md`).
- Behaviour comes from the original game's executable (Ghidra project in `ghidra/`, git-ignored). The goal is to match the original exactly; mark findings **[C]** (confirmed, with address) or **[I]** (inferred) in the docs.
- Read the guidelines in `docs/guidelines/` before working (`general_guidelines.md`, `universal_launcher.md`: the GAMEPADS screen, Enhanced menu, mouse / Enter / touch and packaging, the same in every game, modelled on gd-game-01; `universal-behaviors.md`), and the single backlog `docs/tasks/gd-backlog.md` (section of this game). Update the backlog at the start and at the end of every task.

## This folder
The project's own game (C++20, SDL3, gd-engine-core's render Device: Vulkan / SDL3 GPU / OpenGL3). It is not a re-implementation, so there is no Ghidra project and no original behaviour to match: the owner's specs are the reference. Read `agents/wave01-notes.md` first (build commands, code map, decisions). Code lives in `engine/src` inside `namespace gd00`; build with `engine/tools/dev_build.sh` (serialised for parallel agents). No disc of its own: songs come from the player's other discs (never copied).

## Guardrails
- Never commit game data, ISOs, rips (`extracted/`), decoded assets, decompiler output or Ghidra files. Run `python3 .github/scripts/repo_guard.py` (0 problems) before every commit.
- Never modify `gd-game-01/` unless the owner asks for that exact change.
- Commits and PRs are written as the owner: `git commit -s`, no AI co-author or footer lines. Push and open PRs only when the owner asks.
- Only release builds run on GitHub: no PR CI, no Dependabot, never start workflows yourself.
- Match the surrounding code style; new source files start with the SPDX header; no compiler warnings. Never name anything `environ` (a MinGW macro).
- Log every unhandled script message, stub or unknown class (lesson L1); don't hide failures.
- Ask the owner when a decision is theirs; prefer the original game's behaviour over approximations, and label any temporary approximation.
- Keep notes for agents in `agents/` (scratch material in `agents/scratch/`, git-ignored).
