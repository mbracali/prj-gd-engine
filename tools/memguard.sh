#!/usr/bin/env bash
# RAM watchdog for agent runs (docs: game-from-ISO V3 "Machine rules").
#   memguard.sh check          exit 0 if MemAvailable >= limit, else 1 (prints GB free)
#   memguard.sh wait [secs]    block until enough RAM is free, give up after secs (default 600)
#   memguard.sh watch          loop: create/remove the STOP flag file every 5 s (run in background)
# The STOP flag ($GD_SCRATCH/memguard.STOP) means: do not start a new build or game instance.
# Limit: MEMGUARD_MIN_GB (default 8).
MIN_GB="${MEMGUARD_MIN_GB:-8}"
SCRATCH="${GD_SCRATCH:-$HOME/gd-scratch}"
FLAG="$SCRATCH/memguard.STOP"
mkdir -p "$SCRATCH"

avail_gb() { awk '/MemAvailable/ {printf "%d", $2/1048576}' /proc/meminfo; }

case "${1:-check}" in
  check)
    a=$(avail_gb); echo "memguard: ${a} GB free (min ${MIN_GB})"
    [ "$a" -ge "$MIN_GB" ] && [ ! -e "$FLAG" ] ;;
  wait)
    deadline=$(( $(date +%s) + ${2:-600} ))
    while :; do
      a=$(avail_gb)
      if [ "$a" -ge "$MIN_GB" ]; then echo "memguard: ${a} GB free, go"; exit 0; fi
      if [ "$(date +%s)" -ge "$deadline" ]; then echo "memguard: timeout, only ${a} GB free" >&2; exit 1; fi
      sleep 5
    done ;;
  watch)
    echo $$ > "$SCRATCH/memguard.pid"
    trap 'rm -f "$FLAG" "$SCRATCH/memguard.pid"; exit 0' INT TERM
    while :; do
      a=$(avail_gb)
      if [ "$a" -lt "${MEMGUARD_KILL_GB:-5}" ]; then
        # last line of defence: stop every capped game/build (tools/gdrun.sh), never anything else
        for u in $(systemctl --user list-units --type=scope --no-legend --plain 'gdrun-*' 2>/dev/null | awk '{print $1}'); do
          echo "$(date +%T) ${a} GB free: stopping $u" >&2; systemctl --user stop "$u"
        done
      fi
      if [ "$a" -lt "$MIN_GB" ]; then
        [ -e "$FLAG" ] || echo "$(date +%T) ${a} GB free: STOP" | tee "$FLAG" >&2
      else
        rm -f "$FLAG"
      fi
      sleep 5
    done ;;
  *) echo "usage: $0 check|wait [secs]|watch" >&2; exit 2 ;;
esac
