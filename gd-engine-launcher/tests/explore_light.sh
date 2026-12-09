#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#
# Explore models: how bright the models come out (W12F-23, issue #162).
# Per game, the launcher opens its explorer (GDUL_SCRIPT), shows a character
# from the front and saves the transparent PNG three times; the launcher's
# log gives the mean luma of the model's solid pixels each time:
#   flat     <GD>_EXPLORE_FLAT=1: ambient 1, no key light = the model's own
#            (unlit) colours, the reference
#   default  the portrait light (Light 100%)
#   bright   Light 150% (the Light control)
# PASS when default / flat is 0.95 .. 1.40 (the lit front at about the
# model's own colours; before the fix: 0.35 .. 0.50) and bright / default
# >= 1.25, the Light control shown for the model (its log line).
#
#   gd-engine-launcher/tests/explore_light.sh [--build <dir>] [game ...]
#     --build <dir>  the launcher build with its module builds in gd-game-NN/
#                    (default gd-engine-launcher/build/linux)
#     game           04 06 07 10 (default: all four; gd05's disc lists no
#                    character, its venues take the Light control as well)
#
# Runs one launcher at a time (DISPLAY must be set; an Xvfb works) and waits
# for 6 GB of free memory first. Its work folder (a staged launcher, its own
# XDG_DATA_HOME so the shots and settings stay out of yours) is
# ~/.cache/gd-explore-light/. Exit status: the number of games that FAIL.
set -uo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
build="$root/gd-engine-launcher/build/linux"
games=()
while [ $# -gt 0 ]; do
  case "$1" in
    --build) build="$(cd "$2" && pwd)"; shift 2 ;;
    -h|--help) sed -n '5,26p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) n="${1#gd}"; n="${n#-game-}"; games+=("$(printf '%02d' "$((10#$n))")"); shift ;;
  esac
done
[ ${#games[@]} -eq 0 ] && games=(04 06 07 10)
exe="$build/Guitar Dream Universal Launcher"
[ -x "$exe" ] || { echo "no launcher at $exe"; exit 99; }

work="${XDG_CACHE_HOME:-$HOME/.cache}/gd-explore-light"
stage="$work/stage"
rm -rf "$stage" && mkdir -p "$stage/gd-engine-games" "$work/data"
cp "$exe" "$stage/launcher"
ln -s "$root/original_isos" "$stage/original_isos"
printf 'games:\n' > "$stage/gd-engine-games/games.yaml"
libs=""
for g in "${games[@]}"; do
  mod="$build/gd-game-$g"
  [ -f "$mod/gd-game-$g.so" ] || { echo "gd$g: no module at $mod"; continue; }
  mkdir -p "$stage/gd-engine-games/gd-game-$g"
  for f in "$mod"/*; do ln -s "$f" "$stage/gd-engine-games/gd-game-$g/"; done
  ln -sf "$root/gd-game-$g/game-info.yaml" "$stage/gd-engine-games/gd-game-$g/game-info.yaml"
  echo "  - gd-game-$g/game-info.yaml" >> "$stage/gd-engine-games/games.yaml"
  # The module's FFmpeg (a bundle carries it next to the module; a build tree in the game's own builds).
  lib="$(find "$root/gd-game-$g/engine/build" -maxdepth 2 -name 'libavformat*.so.*' -printf '%h\n' 2>/dev/null | head -1)"
  [ -n "$lib" ] && libs="$libs:$lib"
done

wait_memory() {
  while [ "$(free -g | awk '/Mem:/{print $7}')" -lt 6 ]; do echo "  waiting for memory..."; sleep 60; done
}

# run <game> <tag> <extra script> [env...]: the model's luma (empty: no capture).
run() {
  local g="$1" tag="$2" extra="$3"; shift 3
  wait_memory
  local log="$work/gd$g-$tag.log"
  (cd "$stage" && env "$@" XDG_DATA_HOME="$work/data" LD_LIBRARY_PATH="${LD_LIBRARY_PATH:-}$libs" \
    GDUL_SCRIPT="1000:turntable=0;1500:pick=chars ;5000:instrument=0;${extra}9500:shotpng;11000:quit" \
    timeout 180 ./launcher --explore "gd$g" --exit-after >"$log" 2>&1)
  sed -n 's/.*model luma \([0-9.]*\) over.*/\1/p' "$log" | tail -1
}

fails=0
for g in "${games[@]}"; do
  [ -f "$stage/gd-engine-games/gd-game-$g/gd-game-$g.so" ] || { fails=$((fails + 1)); continue; }
  flat="$(run "$g" flat "" "GD${g}_EXPLORE_FLAT=1")"
  def="$(run "$g" default "")"
  bright="$(run "$g" bright "7000:light=1.5;")"
  shown="$(grep -c "light 150%" "$work/gd$g-bright.log")"
  model="$(sed -n 's/.*explore gd-game-[0-9]*: \(Chars \/ [^(]*\) shown.*/\1/p' "$work/gd$g-default.log" | tail -1)"
  verdict="$(python3 -c "
import sys
f, d, b, s = [float(x) if x else 0.0 for x in sys.argv[1:5]]
ok = f > 0 and d > 0 and 0.95 <= d / f <= 1.40 and b >= 1.25 * d and s > 0
print(('PASS' if ok else 'FAIL') + ' default/flat %.2f, bright/default %.2f' % (d / f if f else 0, b / d if d else 0))
" "$flat" "$def" "$bright" "$shown")"
  echo "gd$g ${model:-?}: luma flat ${flat:-none}, default ${def:-none}, light 150% ${bright:-none}: $verdict"
  case "$verdict" in PASS*) ;; *) fails=$((fails + 1)) ;; esac
done
echo "logs: $work"
exit "$fails"
