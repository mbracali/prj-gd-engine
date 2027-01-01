#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#
# The per-card quick gate for agents (under 5 minutes): memguard, build,
# selftest (if fast), the headless quickplay walk, and recorded-session replays.
#
#   tools/check.sh <game>        game: gd07, 07 or 7 (gd07, gd08 and gd09 are wired; others exit 2)
#                                gd09: as gd08, plus the results walk (song end > results > NEW SONG)
#                                and the story walk (LOCAL STORY > a chapter song > its rewards)
#                                gd08 (new game): build, a headless boot to the main menu (Start
#                                pressed on the title screen), the selftest, one song autoplayed
#                                (--song, 20 s of song time, mix RMS > 0.01); then the quickplay walk (--walktest quickplay:
#                                title > QUICKPLAY > SOLO > song list > difficulty > a playing song)
#
# Environment:
#   CHECK_ISO=<path>             the disc (default: original_isos/<the game's iso>)
#   CHECK_SELFTEST_SECS=<n>      selftest time limit; over it the step is skipped (default 60)
#   CHECK_WALK_SECS=<n>          the walk's time limit (default 180)
#   GD_SCRATCH=<dir>             logs go to $GD_SCRATCH/gdNN/check (default ~/gd-scratch)
# Exit: 0 when every row is PASS, WARN or SKIP; 1 on any FAIL; 2 game not wired / bad usage.
repo_tools="$(cd "$(dirname "$0")" && pwd)"
set -uo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"

arg="${1:-}"
[ -n "$arg" ] || { echo "usage: tools/check.sh gdNN" >&2; exit 2; }
n="${arg#gd}"; n="${n#game-}"
[[ "$n" =~ ^[0-9]+$ ]] || { echo "check: bad game '$arg'" >&2; exit 2; }
g="$(printf '%02d' "$((10#$n))")"
case "$g" in
  07) iso_default="$root/original_isos/X360 - Guitar Hero World Tour (USA, Europe) (En,Fr,De,Es,It).iso"
      engine="$root/gd-game-07/engine" build="build/devv" target=gd07 ;;
  08) iso_default="$root/original_isos/X360 - Rock Band 2 (USA).iso"
      engine="$root/gd-game-08/engine" build="build/devv" target=gd08 boot_step=1 song_id=aceofspades selftest_default=150 ;;
  09) iso_default="$root/original_isos/X360 - Beatles, The - Rock Band (World) (En,Fr,De,Es,It).iso"
      engine="$root/gd-game-09/engine" build="build/devv" target=gd09 boot_step=1 ;;
  *) echo "check: gd$g not wired (only gd07, gd08 and gd09 so far)"; exit 2 ;;
esac
boot_step="${boot_step:-0}" song_id="${song_id:-}" walk_skip="${walk_skip:-}" selftest_skip="${selftest_skip:-}"
iso="${CHECK_ISO:-$iso_default}"
bin="$engine/$build/$target"
logs="${GD_SCRATCH:-$HOME/gd-scratch}/gd$g/check"
mkdir -p "$logs"
selftest_secs="${CHECK_SELFTEST_SECS:-${selftest_default:-60}}"
walk_secs="${CHECK_WALK_SECS:-180}"

rows=()
row() { rows+=("$(printf '%-16s %-5s %5ss  %s' "$1" "$2" "$3" "$4")"); }
t_start=$SECONDS

# 1. memguard
t0=$SECONDS
if "$root/tools/memguard.sh" check >"$logs/memguard.log" 2>&1; then
  row memguard PASS $((SECONDS - t0)) "$(tail -1 "$logs/memguard.log")"
else
  row memguard FAIL $((SECONDS - t0)) "$(tail -1 "$logs/memguard.log"); STOP flag or low RAM, nothing run"
  printf '\n%-16s %-5s %6s  %s\n' step result time note; printf '%s\n' "${rows[@]}"; exit 1
fi

# 2. build
t0=$SECONDS
if "$repo_tools/gdrun.sh" build timeout 240 ninja -C "$engine/$build" -j4 "$target" >"$logs/build.log" 2>&1; then
  row build PASS $((SECONDS - t0)) "ninja -j4 $target"
else
  row build FAIL $((SECONDS - t0)) "see $logs/build.log"
  printf '\n%-16s %-5s %6s  %s\n' step result time note; printf '%s\n' "${rows[@]}"; exit 1
fi
[ -f "$iso" ] || { row disc FAIL 0 "no disc at $iso (set CHECK_ISO)"; printf '%s\n' "${rows[@]}"; exit 1; }

headless() {  # <secs> <log> <save dir> args...: runs the game headless in its engine folder
  local secs=$1 log=$2 save=$3; shift 3
  mkdir -p "$save"
  (cd "$engine" && XDG_DATA_HOME="$save" SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy \
     "$repo_tools/gdrun.sh" game timeout -k 5 "$secs" "$bin" "$iso" "$@") >"$log" 2>&1
}

# 3b. new games: boot headless, press Start on the title screen and require
# the main menu (the script's main_screen).
if [ "$boot_step" = 1 ]; then
  t0=$SECONDS
  P="GD${g}"
  if ! "$root/tools/memguard.sh" check >/dev/null 2>&1; then rc=99; else
  rm -rf "$logs/save-boot"
  (export "${P}_UILOG=1" "${P}_SKIP_MOVIES=1" "${P}_KEYS=8000:start,12000:confirm"; headless 30 "$logs/boot.log" "$logs/save-boot")
  rc=$?; fi
  if [ $rc = 99 ]; then row boot FAIL 0 "memguard STOP/low RAM, not run"
  elif grep -q 'enter main_screen' "$logs/boot.log"; then row boot PASS $((SECONDS - t0)) "title screen > main menu"
  elif [ $rc -gt 128 ] && [ $rc != 137 ]; then row boot FAIL $((SECONDS - t0)) "crash (signal $((rc - 128))), see $logs/boot.log"
  else row boot FAIL $((SECONDS - t0)) "main menu not reached, see $logs/boot.log"; fi
fi

# 3. selftest (skipped when slower than the limit)
t0=$SECONDS
if [ -n "$selftest_skip" ]; then rc=98
elif ! "$root/tools/memguard.sh" check >/dev/null 2>&1; then rc=99; else
headless "$selftest_secs" "$logs/selftest.log" "$logs/save-selftest" --selftest; rc=$?; fi
if [ $rc = 98 ]; then row selftest SKIP 0 "$selftest_skip"
elif [ $rc = 99 ]; then row selftest FAIL 0 "memguard STOP/low RAM, not run"
elif [ $rc = 0 ]; then row selftest PASS $((SECONDS - t0)) ""
elif [ $rc = 124 ] || [ $rc = 137 ]; then row selftest SKIP $((SECONDS - t0)) "slower than ${selftest_secs}s, skipped (run it by hand)"
else row selftest FAIL $((SECONDS - t0)) "exit $rc: $(grep -m1 "^FAIL " "$logs/selftest.log" | cut -c1-100)"; fi

# 3c. one song without the menus: --song <id> --autoplay, 20 s of song time
# (the debug screenshot quits after it); the summary line must show every
# note so far hit in one streak, a score and the 4x multiplier.
if [ -n "$song_id" ]; then
  t0=$SECONDS
  P="GD${g}"
  if ! "$root/tools/memguard.sh" check >/dev/null 2>&1; then rc=99; else
  rm -rf "$logs/save-song" "$logs/song.f32"
  (export "${P}_SCREENSHOT=$logs/song.bmp" "${P}_SCREENSHOT_AT=s20000" "${P}_AUDIO_DUMP=$logs/song.f32"
   headless 60 "$logs/song.log" "$logs/save-song" --song "$song_id" --autoplay)
  rc=$?; fi
  sum="$(grep -m1 -o "^$song_id: score [0-9]*, [0-9]*/[0-9]* notes, longest streak [0-9]* (top multiplier [0-9]*x" "$logs/song.log")"
  read -r score hits streak mult < <(echo "$sum" | sed -E 's/.*score ([0-9]+), ([0-9]+)\/[0-9]+ notes, longest streak ([0-9]+) \(top multiplier ([0-9]+)x.*/\1 \2 \3 \4/')
  track="RB track"; grep -q 'using the debug highway' "$logs/song.log" && track="debug highway"
  # the song's audio: the mixed output (f32 stereo) must not be silent
  rms="$(python3 -I -c 'import sys,array,math
d=open(sys.argv[1],"rb").read(); a=array.array("f"); a.frombytes(d[:len(d)//4*4])
print("%.4f" % math.sqrt(sum(v*v for v in a)/max(1,len(a))))' "$logs/song.f32" 2>/dev/null || echo 0)"
  if [ $rc = 99 ]; then row song FAIL 0 "memguard STOP/low RAM, not run"
  elif [ -z "$sum" ]; then row song FAIL $((SECONDS - t0)) "exit $rc, no song summary, see $logs/song.log"
  elif ! awk -v r="$rms" 'BEGIN{exit !(r > 0.01)}'; then row song FAIL $((SECONDS - t0)) "$song_id: silent audio (mix RMS $rms)"
  elif [ "${hits:-0}" -gt 0 ] && [ "$streak" = "$hits" ] && [ "${score:-0}" -gt 0 ] && [ "$mult" = 4 ]; then
    row song PASS $((SECONDS - t0)) "$song_id 20 s: $hits notes in a streak, score $score, 4x, $track, audio RMS $rms"
  else row song FAIL $((SECONDS - t0)) "$song_id: $sum"; fi
fi

# 4. quickplay walk: boot > main menu > one song > results
t0=$SECONDS
if [ -n "$walk_skip" ]; then row walk:quickplay SKIP 0 "$walk_skip"; else
rm -rf "$logs/save-quickplay"
: >"$logs/walk-quickplay.log"
if ! "$root/tools/memguard.sh" check >/dev/null 2>&1; then rc=99; else
headless "$walk_secs" "$logs/walk-quickplay.log" "$logs/save-quickplay" --walktest quickplay; rc=$?; fi
secs=$((SECONDS - t0))
stutter="$(grep -o 'FAILED the no-stutter check.*' "$logs/walk-quickplay.log" | head -1)"
if [ $rc = 99 ]; then row walk:quickplay FAIL 0 "memguard STOP/low RAM, not run"
elif [ $rc = 0 ]; then row walk:quickplay PASS $secs ""
elif [ $rc = 124 ] || [ $rc = 137 ]; then row walk:quickplay FAIL $secs "timeout ${walk_secs}s"
elif [ $rc -gt 128 ]; then row walk:quickplay FAIL $secs "crash (signal $((rc - 128)))"
elif [ $rc = 1 ] && [ -n "$stutter" ] && ! grep -q 'walktest quickplay: FAILED' "$logs/walk-quickplay.log"; then
  row walk:quickplay PASS $secs "walk completed"
  row no-stutter WARN $secs "${stutter#FAILED the }"
else row walk:quickplay FAIL $secs "exit $rc: $(grep -m1 -o 'walktest quickplay: FAILED.*' "$logs/walk-quickplay.log" | cut -c1-120)"; fi
fi

# 4b. gd08 and gd09: song end > results > complete > back to the song list (pause/lose walks stay manual: time budget)
if { [ "$g" = 08 ] || [ "$g" = 09 ]; } && [ -z "$walk_skip" ]; then
t0=$SECONDS
rm -rf "$logs/save-results"; : >"$logs/walk-results.log"
if ! "$root/tools/memguard.sh" check >/dev/null 2>&1; then rc=99; else
headless "$walk_secs" "$logs/walk-results.log" "$logs/save-results" --walktest results; rc=$?; fi
secs=$((SECONDS - t0))
if [ $rc = 99 ]; then row walk:results FAIL 0 "memguard STOP/low RAM, not run"
elif [ $rc = 0 ]; then row walk:results PASS $secs ""
elif [ $rc = 124 ] || [ $rc = 137 ]; then row walk:results FAIL $secs "timeout ${walk_secs}s"
elif [ $rc -gt 128 ]; then row walk:results FAIL $secs "crash (signal $((rc - 128)))"
else row walk:results FAIL $secs "exit $rc: $(grep -m1 -o 'walktest results: FAILED.*' "$logs/walk-results.log" | cut -c1-120)"; fi
fi

# 4c. gd08 only (card C14): the menus with real keyboard keys only (SDL key events through the
# input layer): focus moves checked by name, GAMEPADS, Enhanced Options, Custom Songs, a song started
if [ "$g" = 08 ] && [ -z "$walk_skip" ]; then
t0=$SECONDS
rm -rf "$logs/save-realkeys"; : >"$logs/walk-realkeys.log"
if ! "$root/tools/memguard.sh" check >/dev/null 2>&1; then rc=99; else
headless 90 "$logs/walk-realkeys.log" "$logs/save-realkeys" --walktest rb_realkeys; rc=$?; fi
secs=$((SECONDS - t0))
if [ $rc = 99 ]; then row walk:realkeys FAIL 0 "memguard STOP/low RAM, not run"
elif [ $rc = 0 ]; then row walk:realkeys PASS $secs ""
elif [ $rc = 124 ] || [ $rc = 137 ]; then row walk:realkeys FAIL $secs "timeout 90s"
elif [ $rc -gt 128 ]; then row walk:realkeys FAIL $secs "crash (signal $((rc - 128)))"
else row walk:realkeys FAIL $secs "exit $rc: $(grep -m1 -E 'FAIL [^U]|walktest rb_realkeys: FAILED' "$logs/walk-realkeys.log" | cut -c1-120)"; fi
fi

# 4d. gd09 only (card C10): story mode, from STORY > LOCAL STORY through a chapter song to its rewards
if [ "$g" = 09 ] && [ -z "$walk_skip" ]; then
t0=$SECONDS
rm -rf "$logs/save-story"; : >"$logs/walk-story.log"
if ! "$root/tools/memguard.sh" check >/dev/null 2>&1; then rc=99; else
headless "$walk_secs" "$logs/walk-story.log" "$logs/save-story" --walktest story; rc=$?; fi
secs=$((SECONDS - t0))
if [ $rc = 99 ]; then row walk:story FAIL 0 "memguard STOP/low RAM, not run"
elif [ $rc = 0 ]; then row walk:story PASS $secs ""
elif [ $rc = 124 ] || [ $rc = 137 ]; then row walk:story FAIL $secs "timeout ${walk_secs}s"
elif [ $rc -gt 128 ]; then row walk:story FAIL $secs "crash (signal $((rc - 128)))"
else row walk:story FAIL $secs "exit $rc: $(grep -m1 -o 'walktest story: FAILED.*' "$logs/walk-story.log" | cut -c1-120)"; fi
fi

# 5. recorded sessions (tapes)
tapes="$HOME/.local/share/gd-engine/tapes/gd$g"
if [ -d "$tapes" ] && [ -n "$(ls -A "$tapes" 2>/dev/null)" ] && "$bin" --help 2>&1 | grep -q -- '--replay'; then
  row replay SKIP 0 "tapes found but no replay runner wired in check.sh yet"
else
  row replay SKIP 0 "no gd$g tapes / no --replay option"
fi

printf '\n%-16s %-5s %6s  %s\n' step result time note
printf '%s\n' "${rows[@]}"
echo "total $((SECONDS - t_start))s, logs: $logs"
printf '%s\n' "${rows[@]}" | grep -q ' FAIL ' && exit 1
exit 0
