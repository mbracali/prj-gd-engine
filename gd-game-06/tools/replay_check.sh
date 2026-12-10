#!/bin/bash
# replay_check.sh [--build] - replay every gd06 tape and print only the summary.
# Replaces per-tape agent relays: run after each lab batch; only differences need an agent.
# --build: rebuild build/linux first (-j4, one build at a time through memguard).
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/engine/build/linux/gd06"
TAPES="${GD06_TAPES:-$HOME/.local/share/gd-engine/tapes/gd06}"
ISO="${GD06_ISO:-$ROOT/../original_isos/X360 - Guitar Hero - Aerosmith (USA, Europe).iso}"
MG="${GD06_MEMGUARD:-/tmp/claude-1000/s/707650979043/scratchpad/memguard.sh}"
LOG="${GD06_REPLAY_LOG:-/tmp/gd06_replay_check.log}"
run() { if [ -x "$MG" ]; then "$MG" "$@"; else shift; "$@"; fi; }
if [ "${1:-}" = "--build" ]; then
  run build ninja -C "$ROOT/engine/build/linux" -j4 >/dev/null || { echo "build FAILED"; exit 1; }
fi
run run "$BIN" "$ISO" --replay-all "$TAPES" >"$LOG" 2>&1
# Summary lines, then the first difference of every tape that is not identical.
grep -E '^[a-z0-9]+: [0-9]+ of [0-9]+ tapes identical' "$LOG"
grep -E '^replay: .*(differ|first difference|stops|error|cannot)' "$LOG" | head -20
echo "full log: $LOG"
