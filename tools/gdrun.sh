#!/usr/bin/env bash
# gdrun.sh - run a game instance or a build so it can never take the machine down.
#   tools/gdrun.sh game  <cmd...>   one game/emulator at a time (global lock), capped at GDRUN_GAME_MAX (5G)
#   tools/gdrun.sh build <cmd...>   one build at a time (global lock), capped at GDRUN_BUILD_MAX (6G)
# Each run lives in its own systemd user scope (gdrun-*.scope) with MemoryMax and no swap, so if it
# grows too big the kernel kills THAT process, never a terminal / Claude session.
# Before starting it waits (max GDRUN_WAIT s, default 900) for the lock and for memguard (>= 10 GB free).
# `memguard.sh watch` also stops every gdrun-*.scope when free RAM falls under 5 GB.
set -u
kind="${1:-}"; shift || true
[ "$kind" = game ] || [ "$kind" = build ] || { echo "usage: $0 game|build <cmd...>" >&2; exit 2; }
[ $# -gt 0 ] || { echo "gdrun: no command" >&2; exit 2; }
ROOT="$(cd "$(dirname "$0")" && pwd)"
SCRATCH="${GD_SCRATCH:-$HOME/gd-scratch}"; mkdir -p "$SCRATCH"
if [ "$kind" = game ]; then max="${GDRUN_GAME_MAX:-5G}"; else max="${GDRUN_BUILD_MAX:-6G}"; fi
wait_s="${GDRUN_WAIT:-900}"
exec 9>"$SCRATCH/gdrun-$kind.lock"
flock -w "$wait_s" 9 || { echo "gdrun: another $kind is still running after ${wait_s}s, not started" >&2; exit 75; }
MEMGUARD_MIN_GB="${MEMGUARD_MIN_GB:-10}" "$ROOT/memguard.sh" wait "$wait_s" >&2 || { echo "gdrun: not enough free RAM, not started" >&2; exit 75; }
unit="gdrun-$kind-$$-$(date +%s)"
echo "gdrun: $kind in $unit (MemoryMax $max)" >&2
systemd-run --user --scope --quiet --unit="$unit" -p MemoryMax="$max" -p MemorySwapMax=0 -- "$@"
