#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#
# Explore's song player seeks (W12F-22, issue #161). Per game, two checks:
#   module    tests/songs_seek.cpp loads the game's module and checks that
#             GdSongs::seek_song lands on the frame: the audio after a forward
#             and a backward seek matches a straight read from the start
#             (best lag 0 frames, RMS error < 2% of the music)
#   launcher  the launcher opens Explore (GDUL_SCRIPT, SDL's dummy audio),
#             plays a song and seeks it as the progress bar does:
#             to 60 s while playing (heard at 60.0 .. 60.8 s 300 ms later),
#             paused then 10 s back with Left (held at exactly 10 s before,
#             +-0.01), then resumed (2.5 s later 2.0 .. 3.3 s on)
# PASS when both pass.
#
#   gd-engine-launcher/tests/explore_seek.sh [--build <dir>] [game ...]
#     --build <dir>  the launcher build with its module builds in gd-game-NN/
#                    (default gd-engine-launcher/build/linux)
#     game           01 02 03 04 05 06 07 10 (default: all)
#
# Runs one program at a time and waits for 6 GB of free memory first. Its
# work folder is ~/.cache/gd-explore-seek/. Exit status: the number of games
# that FAIL.
set -uo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
build="$root/gd-engine-launcher/build/linux"
games=()
while [ $# -gt 0 ]; do
  case "$1" in
    --build) build="$(cd "$2" && pwd)"; shift 2 ;;
    -h|--help) sed -n '5,24p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) n="${1#gd}"; n="${n#-game-}"; games+=("$(printf '%02d' "$((10#$n))")"); shift ;;
  esac
done
[ ${#games[@]} -eq 0 ] && games=(01 02 03 04 05 06 07 10)
exe="$build/Guitar Dream Universal Launcher"
[ -x "$exe" ] || { echo "no launcher at $exe"; exit 99; }

disc() {
  case "$1" in
    01) echo "$root/original_isos/PS2 - Guitar Hero (USA) (PS2).iso" ;;
    02) echo "$root/original_isos/X360 - Guitar Hero II (USA) (Rev1).iso" ;;
    03) echo "$root/original_isos/PS2 - Guitar Hero Encore - Rocks the 80s (USA).iso" ;;
    04) echo "$root/original_isos/X360 - Guitar Hero III - Legends of Rock (USA) (Rev 1).iso" ;;
    05) echo "$root/original_isos/X360 - Rock Band (USA).iso" ;;
    06) echo "$root/original_isos/X360 - Guitar Hero - Aerosmith (USA, Europe).iso" ;;
    07) echo "$root/original_isos/X360 - Guitar Hero World Tour (USA, Europe) (En,Fr,De,Es,It).iso" ;;
    10) echo "$root/original_isos/X360 - Guitar Hero - Metallica (USA, Europe) (En,Fr,De,Es,It).iso" ;;
  esac
}

work="${XDG_CACHE_HOME:-$HOME/.cache}/gd-explore-seek"
stage="$work/stage"
rm -rf "$stage" && mkdir -p "$stage/gd-engine-games" "$work/data"
c++ -std=c++20 -O2 -I"$root/gd-engine-launcher/sdk" "$root/gd-engine-launcher/tests/songs_seek.cpp" -o "$work/songs_seek" -ldl || exit 99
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
  lib="$(find "$root/gd-game-$g/engine/build" -maxdepth 2 -name 'libavformat*.so.*' -printf '%h\n' 2>/dev/null | head -1)"
  [ -n "$lib" ] && libs="$libs:$lib"
done

wait_memory() {
  while [ "$(free -g | awk '/Mem:/{print $7}')" -lt 6 ]; do echo "  waiting for memory..."; sleep 60; done
}

fails=0
for g in "${games[@]}"; do
  so="$stage/gd-engine-games/gd-game-$g/gd-game-$g.so"
  [ -f "$so" ] || { fails=$((fails + 1)); continue; }
  # The module.
  wait_memory
  mlog="$work/gd$g-module.log"
  LD_LIBRARY_PATH="${LD_LIBRARY_PATH:-}$libs" timeout 600 "$work/songs_seek" "$(readlink -f "$so")" "$(disc "$g")" >"$mlog" 2>"$work/gd$g-module.err"
  mres="$(tail -1 "$mlog")"
  # A word of that song's title, for the launcher to find it in the Songs group.
  word="$(sed -n 's/^song [0-9]* "\([^"]*\)".*/\1/p' "$mlog" | tr 'A-Z' 'a-z' | awk '{print $1}')"
  # The launcher.
  wait_memory
  llog="$work/gd$g-launcher.log"
  (cd "$stage" && SDL_AUDIO_DRIVER=dummy XDG_DATA_HOME="$work/data" LD_LIBRARY_PATH="${LD_LIBRARY_PATH:-}$libs" \
    GDUL_SCRIPT="3000:exsongplay=$word;5000:exsongseek=60;5300:exsongpos;5400:exsongpause;5500:exsongseekby=-10;7500:exsongpos;7600:exsongpause;10100:exsongpos;10500:quit" \
    timeout 180 ./launcher --explore "gd$g" --iso "$(disc "$g")" --exit-after >"$llog" 2>&1)
  lres="$(python3 - "$llog" <<'EOF'
import re, sys
log = open(sys.argv[1], errors="replace").read()
seeks = [(float(a), int(b), int(c)) for a, b, c in re.findall(r"seek to ([\d.]+) s \(frame (\d+) of (\d+)\)", log)]
pos = [(float(a), b) for a, b in re.findall(r"position ([\d.]+) s \((\w+)\)", log)]
if len(seeks) < 2 or len(pos) < 3:
    print(f"FAIL seeks {len(seeks)}, positions {len(pos)}"); sys.exit()
(s1, _, _), (s2, _, _) = seeks[0], seeks[1]
(p1, st1), (p2, st2), (p3, st3) = pos[:3]
ok = (abs(s1 - 60) < 0.001 and 60 <= p1 <= 60.8 and st1 == "playing" and st2 == "paused" and abs(p2 - s2) <= 0.01
      and abs(s2 - (p1 - 10)) < 0.6 and st3 == "playing" and 2.0 <= p3 - p2 <= 3.3)
print(("PASS" if ok else "FAIL") + f" seek {s1:.3f} -> heard {p1:.3f} ({st1}); back 10 s to {s2:.3f} -> held {p2:.3f} ({st2}); resumed {p3:.3f} (+{p3 - p2:.2f} s)")
EOF
)"
  echo "gd$g module: $(grep -E '^(forward|backward)' "$mlog" | sed 's/^/    /' | tr '\n' ' ') -> ${mres:-none}"
  echo "gd$g launcher ($word): $lres"
  case "$mres $lres" in PASS*PASS*) echo "gd$g PASS" ;; *) echo "gd$g FAIL"; fails=$((fails + 1)) ;; esac
done
echo "logs: $work"
exit "$fails"
