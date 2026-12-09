#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#
# gd01's headless walks (offscreen video, dummy audio), one at a time, each
# in its own empty save folder (XDG_DATA_HOME), so your own settings are
# never read or written. Keys are injected with GD01_KEYS (app.cpp
# injectDebugKeys: "keyReturn" goes through Input like the real keyboard,
# "clickX_Y" is the mouse at menu units, "vpadN" a button of
# GD01_VIRTUAL_PAD). Each walk prints PASS / FAIL; the exit status is the
# number of failures.
#
#   tools/walks.sh <gd01 binary> <Guitar Hero (PS2) .iso> [walk ...]
#
# Walks (all by default): selftest logo_skip band quickplay mouse enhanced
# gamepads gamepads_pad store store_character tutorial_pause. song_end and career_win are run by name (each plays a whole song),
# tutorial_cartoons, tutorial_pulloff and tutorial_wrapup_vo too, intro_music too (about 40 s each), gpu_free and menu_cycle too (about 1-2 min), skip_intro too, screen_fit too, custom_preview too (needs the Rock Band .iso), custom_scroll too. "band" runs first when another walk needs its save.
# The universal menus (universal_mechanisms.md) are covered by: logo_skip and
# band (1.1.1 skips, 1.1.2 band naming, band_typing), mouse (1.1.3, credits skip,
# song row hover, one Back in Enhanced),
# enhanced (1.2.2 Modes, old enhanced.json, HDR, backends), gamepads / gamepads_pad (1.2.1).
set -uo pipefail
bin="$(realpath "$1")"
iso="$(realpath "$2")"
shift 2
walks=("$@")
[ ${#walks[@]} -eq 0 ] && walks=(selftest logo_skip band quickplay mouse enhanced gamepads gamepads_pad store store_character tutorial_pause)

work="$(mktemp -d "${TMPDIR:-/tmp}/gd01-walks.XXXXXX")"
trap '[ -n "${WALK_KEEP:-}" ] && cp "$work"/*.log "$WALK_KEEP"/ ; rm -rf "$work"' EXIT
fails=0
seed=""
extra_args=()  # more command-line arguments for run (custom_preview: --extra-disc)

# run <name> <seconds to quit after> <GD01_KEYS> [VAR=value ...]: the log is $work/<name>.log.
run() {
  local name="$1" quit="$2" keys="$3"
  shift 3
  rm -rf "$work/$name" && mkdir -p "$work/$name/xdg"
  [ -n "$seed" ] && cp -r "$seed/." "$work/$name/xdg/"
  (cd "$work/$name" && env XDG_DATA_HOME="$work/$name/xdg" SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy \
     GD01_UILOG=1 GD01_NO_DESKTOP_ENTRY=1 GD01_KEYS="$keys" GD01_SCREENSHOT="$work/$name/shot.bmp" \
     GD01_SCREENSHOT_WALL="$quit" "$@" timeout "$(( quit / 1000 + 60 ))" "$bin" "$iso" "${extra_args[@]}" >"$work/$name.log" 2>&1)
}
save() { echo "$work/$1/xdg/gd-engine/gd01"; }
result() {  # <name> <ok 0/1> <what>
  if [ "$2" = 1 ]; then echo "PASS $1: $3"; else echo "FAIL $1: $3"; fails=$((fails + 1)); fi
}
has() { grep -q "$2" "$work/$1.log" && echo 1 || echo 0; }
json() {  # <file> <python expression on d>: prints 1 when true
  python3 -I -c "import json,sys; d=json.load(open(sys.argv[1])); print(1 if ($2) else 0)" "$1" 2>/dev/null || echo 0
}
needs_band() {
  if [ -z "$seed" ]; then walk_band >/dev/null; fi
}

walk_selftest() {
  local out
  out="$("$bin" --selftest "$iso" 2>/dev/null)"
  echo "$out" | grep -E "input self-test|all charts|not fully"
  result selftest "$(echo "$out" | grep -q "all charts fully hit" && echo "$out" | grep -q "input self-test: all" && echo 1 || echo 0)" \
    "every chart fully hit, input rules"
}

# 1.1.1: Enter skips the boot logos (they last about 10 s); a click too.
walk_logo_skip() {
  run logo_skip 5000 "1500:keyReturn"
  result logo_skip "$(has logo_skip "goto_screen bootup_load")" "Enter skips the logos"
  run logo_click 5000 "1500:click640_360"
  result logo_click "$(has logo_click "goto_screen bootup_load")" "a click skips the logos"
}

# First boot: logos (Enter), create the save (Enter), the intro movie (red),
# press start, the guitar help, then NAME YOUR BAND: Down, Down (C), green
# takes it, Down (the d-pad / strum), Enter accepts "CD" (1.1.2).
walk_band() {
  seed=""
  run band 33000 "1500:keyReturn,9500:keyReturn,13000:keyReturn,17500:red,20500:keyReturn,23500:keyReturn,26000:keyDown,26300:keyDown,26600:green,27000:down,27400:keyReturn"
  local ok
  ok=$(( $(has band "goto_screen nameprof") && $(has band "goto_screen main") && $(json "$(save band)/career.json" "d['profiles'][0]['name'] == 'CD'") ))
  result band "$ok" "logos, movie (red) skipped; band named CD with up / down, green and Enter"
  [ "$ok" = 1 ] && seed="$work/band/xdg"
  walk_band_typing
}

# Enhanced > Skip Intro (W12F-15, #169), with a band saved and no key
# pressed: on, the logos (3 x 3 s) and ghintro.pss are skipped, so the title
# (splash) is up within 8 s with no movie started; off (the control run), the
# logos alone still hold it back at 8 s.
walk_skip_intro() {
  needs_band
  local keep="$seed" s on off
  for mode in on off; do
    s="$work/skip_intro_seed_$mode" && rm -rf "$s" && cp -r "$keep" "$s"
    printf '{"fps_counter": false, "skip_intro": %s}\n' "$([ $mode = on ] && echo true || echo false)" > "$s/gd-engine/gd01/enhanced.json"
    seed="$s"
    run "skip_intro_$mode" 8000 ""
  done
  seed="$keep"
  on=$(( $(has skip_intro_on "goto_screen splash") && $(has skip_intro_on "skip intro: movie videos/ghintro.pss skipped") ))
  [ "$(has skip_intro_on "movie .*: starts")" = 1 ] && on=0
  off=$(( ! $(has skip_intro_off "goto_screen splash") && ! $(has skip_intro_off "skip intro:") ))
  result skip_intro "$(( on && off ))" "on: no logos, no intro movie, the title within 8 s; off: still on the logos at 8 s"
}

# Enhanced > Screen Fit (W12F-20, #150), a 20:9 phone's window (2400 x 1080,
# GD01_WINDOW) on the title with a band saved: fit, the 16:9 picture at
# 240,0 1920x1080, the bar's inner edge at menu x 0 and the frame's outer 3%
# each side black; stretch, the picture the whole window, the window's
# corners at the menu's 0,0 and 1280,720, the frame's sides drawn
# (GD01_SCREENFIT_PROBE logs the picture and the pointer; the shot is read back).
walk_screen_fit() {
  needs_band
  local keep="$seed" s mode ok=1 sides
  for mode in fit stretch; do
    s="$work/screen_fit_seed_$mode" && rm -rf "$s" && cp -r "$keep" "$s"
    printf '{"fps_counter": false, "skip_intro": true, "screen_mode": "windowed", "screen_fit": "%s"}\n' "$mode" > "$s/gd-engine/gd01/enhanced.json"
    seed="$s"
    run "screen_fit_$mode" 6000 "" GD01_WINDOW=2400x1080 GD01_SCREENFIT_PROBE=1
    grep -m1 "screen fit" "$work/screen_fit_$mode.log" | sed 's/^.*screen fit/  screen fit/'
    sides="$(python3 -I - "$work/screen_fit_$mode/shot.bmp" <<'PY'
import struct, sys
b = open(sys.argv[1], 'rb').read()
off = struct.unpack_from('<I', b, 10)[0]
hsize, w, h, _, bpp, comp = struct.unpack_from('<IiiHHI', b, 14)
masks = struct.unpack_from('<IIII', b, 54) if (comp == 3 or hsize >= 56) and bpp == 32 else (0xff0000, 0xff00, 0xff, 0)
H, bytes_px = abs(h), bpp // 8
rgb = masks[:3]
def drawn(x0, band):
    n = a = 0
    for y in range(0, H, 2):
        row = off + y * ((w * bytes_px + 3) & ~3)
        for x in range(x0, x0 + band, 2):
            v = int.from_bytes(b[row + x * bytes_px: row + (x + 1) * bytes_px], 'little')
            c = max(((v & m) >> ((m & -m).bit_length() - 1)) if m else 0 for m in rgb)
            a += 1; n += c > 12
    return n / a
band = max(1, w * 3 // 100)
print(w, H, "%.2f" % drawn(0, band), "%.2f" % drawn(w - band, band))
PY
)"
    echo "  screen fit $mode: the shot ${sides:-not read} (width height, left / right drawn)"
    if [ "$mode" = fit ]; then
      grep -q "screen fit fit: window 2400x1080 .*picture 240,0 1920x1080, pointer (0.0,0.0)..(1280.0,720.0) from x 240" "$work/screen_fit_$mode.log" || ok=0
      [ "${sides:-}" = "2400 1080 0.00 0.00" ] || ok=0
    else
      grep -q "screen fit stretch: window 2400x1080 .*picture 0,0 2400x1080, pointer (0.0,0.0)..(1280.0,720.0) from x 0" "$work/screen_fit_$mode.log" || ok=0
      python3 -I -c "import sys; w,h,l,r=sys.argv[1].split(); sys.exit(0 if (w,h)==('2400','1080') and float(l)>0.05 and float(r)>0.05 else 1)" "${sides:-0 0 0 0}" || ok=0
    fi
  done
  seed="$keep"
  result screen_fit "$ok" "a 2400x1080 window: fit, the 16:9 picture between black bars, the pointer from the bar's edge; stretch, the whole window, drawn to its sides, the pointer from its corners"
}

# The intro movie plays alone (W12F-14, #182): first boot, logos (Enter), the
# save (Enter), then the intro movie is left to play 8 s before red skips it.
# The meta loop must not start while the movie plays, only after it ends.
walk_intro_music() {
  local keep="$seed"
  seed=""
  run intro_music 26000 "1500:keyReturn,9500:keyReturn,13000:keyReturn,23000:red"
  seed="$keep"
  local r
  r="$(awk '/movie .*: starts/ { m = 1; s = 1 } /movie .*: ends/ { m = 0; e = 1 }
            /menu music: .* starts/ { if (m) bad = 1; else if (e) after = 1 }
            END { print (s && e && !bad && after) ? 1 : 0 }' "$work/intro_music.log")"
  result intro_music "$r" "the menu music starts only after the intro movie, not over it"
}

# Custom songs preview off the UI thread (W12F-11, #173 / #189), with Rock Band
# (the .iso beside GH1's, or RB_ISO=...) shared: the Rock Band folder opened,
# then Down six times 100 ms apart (each row passed under the 400 ms settle
# time asks for no preview), a rest, two more Downs and a rest. Exactly the two
# rested songs are asked for; each plays with no UI frame over 50 ms while the
# worker transcoded it (it took 250-400 ms inside one frame before), and its
# window is at most 30 s (a song with no preview window was the whole song).
walk_custom_preview() {
  local rb="${RB_ISO:-$(dirname "$iso")/X360 - Rock Band (USA).iso}"
  if [ ! -f "$rb" ]; then result custom_preview 0 "no Rock Band disc at $rb (RB_ISO=...)"; return; fi
  extra_args=(--extra-disc "gd-game-05=$rb")
  run custom_preview 11000 "3000:keyDown,3300:green,4000:keyDown,4100:keyDown,4200:keyDown,4300:keyDown,4400:keyDown,4500:keyDown,7000:keyDown,7100:keyDown" \
    GD01_SKIP_BOOT=1 GD01_SCREEN=custom_songs GD01_PREVIEWLOG=1
  extra_args=()
  grep -E "^preview |additive: transcoded" "$work/custom_preview.log" | sed 's/^/  /'
  local r
  r="$(awk '/^preview .*: asked for/ { asked++ }
            /^preview .*: plays/ { played++;
                                   match($0, /\(([0-9]+) ms loop\)/, l); match($0, /meanwhile ([0-9]+) ms/, f)
                                   if (l[1] + 0 > 30000 || f[1] + 0 > 50) bad = 1 }
            END { print (asked == 2 && played == 2 && !bad) ? 1 : 0 }' "$work/custom_preview.log")"
  result custom_preview "$r" "only the rested songs are previewed, each transcoded off the UI thread (no frame over 50 ms), at most 30 s"
}

# Custom songs scrolling (W12F-12, #174): with no other disc the overlay's
# first folder is GH1's own songs, opened. The list is 206..614 (408 units),
# rows 32, the bar at x 1066..1074; "scrollprobe" logs its offset / most /
# cursor. Two wheel steps scroll 192 (3 rows a step) with the cursor still on
# the folder (no preview starts); a click on the track's bottom takes the
# thumb there (the list's end), dragged to the track's middle it is half way,
# dragged up over the view tabs it is still the bar's (the top); after the
# release a hover focuses the third row; three wheel steps scroll it away
# (288) and Down brings the view back to the cursor (the fourth row, 96).
walk_custom_scroll() {
  run custom_scroll 7500 "3000:green,3600:scrollprobe,3700:wheeldown,3850:wheeldown,4000:scrollprobe,4100:click1070_613,4200:scrollprobe,4300:hover1070_410,4400:scrollprobe,4500:hover600_150,4600:scrollprobe,4700:release,4800:hover600_300,4900:scrollprobe,5000:wheeldown,5150:wheeldown,5300:wheeldown,5450:scrollprobe,5600:keyDown,5800:scrollprobe" \
    GD01_SKIP_BOOT=1 GD01_SCREEN=custom_songs
  grep -E "list scroll:" "$work/custom_scroll.log" | sed 's/^/  /'
  local r
  r="$(awk 'BEGIN { split("0:0 192:0 most:0 mid:0 0:0 0:2 288:2 96:3", want, " ") }
            /list scroll: offset/ { n++; match($0, /offset ([0-9.]+) of ([0-9.]+), cursor (-?[0-9]+)/, m)
                                    split(want[n], w, ":"); o = w[1] == "most" ? m[2] : w[1] == "mid" ? m[2] / 2 : w[1]
                                    d = m[1] - o; if (d < 0) d = -d
                                    if (d > 1 || m[3] != w[2] || m[2] < 300) bad = 1 }
            END { print (n == 8 && !bad) ? 1 : 0 }' "$work/custom_scroll.log")"
  result custom_scroll "$r" "the wheel and a dragged scrollbar scroll the list without moving the cursor; a button brings it back"
}

# NAME YOUR BAND with the keyboard (#76): letters typed straight in (H is
# also a player 2 key: here it is a letter), Backspace deletes the last one,
# Enter accepts the name "ROCKH".
walk_band_typing() {
  local keep="$seed"
  seed=""
  run band_typing 31000 "1500:keyReturn,9500:keyReturn,13000:keyReturn,17500:red,20500:keyReturn,23500:keyReturn,26000:keyR,26200:keyO,26400:keyC,26600:keyK,26800:keyBackspace,27000:keyK,27200:keyH,27400:keyReturn"
  seed="$keep"
  result band_typing "$(( $(has band_typing "goto_screen nameprof") && $(json "$(save band_typing)/career.json" "d['profiles'][0]['name'] == 'ROCKH'") ))" \
    "band name typed on the keyboard, Backspace deletes, Enter accepts ROCKH"
}

walk_quickplay() {
  needs_band
  run quickplay 26000 "3000:keyDown,3300:keyReturn,6000:keyReturn,8500:keyReturn,11000:keyReturn,13500:keyReturn" GD01_SKIP_BOOT=1
  result quickplay "$(( $(has quickplay "goto_screen qp_selsong") && $(has quickplay "ui: start game") ))" "main > Quick Play > song > difficulty > the song plays"
}

# W12F-10 (#172): the GPU frees each song's venue. Quick Play's first song,
# then Restart from the pause menu twice: the GPU's objects between songs
# (venue freed) stay the same (before: a whole venue more each time, until
# Vulkan ran out of memory and songs drew without their venue and HUD).
walk_gpu_free() {
  needs_band
  local keep="$seed"
  seed="$work/gpu_free_seed"
  cp -r "$keep" "$seed"
  echo '{"fps_counter": false}' > "$seed/gd-engine/gd01/enhanced.json"  # no text changing every frame
  run gpu_free 50000 "${GPU_FREE_KEYS:-3000:keyDown,3300:keyReturn,6000:keyReturn,8500:keyReturn,11000:keyReturn,13500:keyReturn,22000:keyReturn,24000:keyDown,24500:keyReturn,27000:keyReturn,36000:keyReturn,38000:keyDown,38500:keyReturn,41000:keyReturn}" GD01_SKIP_BOOT=1
  seed="$keep"
  local counts
  counts="$(grep -o "gpu objects before the venue: .*" "$work/gpu_free.log" | sed 's/gpu objects before the venue: //')"
  echo "$counts" | sed 's/^/  /'
  grep -o "gpu objects with the venue: .*" "$work/gpu_free.log" | head -1 | sed 's/^/  /'
  result gpu_free "$(( $(echo "$counts" | grep -c .) >= 3 && $(echo "$counts" | sed -n '2,$p' | sort -u | wc -l) == 1 ))" \
    "three song starts, the GPU's objects between songs the same (each venue freed)"
}

# W12F-10 (#172): song > menus > song round trips. Quick Play's first song,
# then each round: the pause menu's Quit (Down x3) to the song list, Escape to
# the main menu, Quick Play again and a song, the other one each round (I Love
# Rock 'n Roll / alterna, then two rows down / nu_metal: the HUD's status
# picture and the highway's surface change). The GPU's objects at each song
# start (the last venue freed) and on each song list stay the same from the
# second round on (before: two textures more on each character change, the
# pictures replaced but never freed). Also logs each screen's enter cost.
walk_menu_cycle() {
  needs_band
  local keep="$seed"
  seed="$work/menu_cycle_seed"
  cp -r "$keep" "$seed"
  # No text changing every frame; MENU_CYCLE_BACKEND=local / opengl3 / sdl3 another backend (default vulkan).
  # settings_version 3 (the current one) so an older file's "local" is not migrated to the default backend.
  echo "{\"fps_counter\": false, \"settings_version\": 3${MENU_CYCLE_BACKEND:+, \"graphics_backend\": \"$MENU_CYCLE_BACKEND\"}}" > "$seed/gd-engine/gd01/enhanced.json"
  local keys="3000:keyDown,3300:keyReturn,6000:keyReturn,8500:keyReturn,11000:keyReturn,13500:keyReturn" q=25000 i
  for i in $(seq "${MENU_CYCLE_ROUNDS:-4}"); do
    keys+=",$((q - 3000)):keyReturn,$((q - 1000)):keyDown,$((q - 700)):keyDown,$((q - 400)):keyDown,$q:keyReturn"
    keys+=",$((q + 2500)):keyEscape,$((q + 5000)):keyReturn"
    [ $((i % 2)) = 1 ] && keys+=",$((q + 7000)):keyDown,$((q + 7300)):keyDown"
    keys+=",$((q + 7500)):keyReturn,$((q + 10000)):keyReturn,$((q + 12500)):keyReturn"
    q=$((q + 24000))
  done
  run menu_cycle "$((q - 5000))" "$keys" GD01_SKIP_BOOT=1
  seed="$keep"
  local log="$work/menu_cycle.log" starts lists
  grep -oE "start game: song [0-9]+.*character [a-z_]+" "$log" | sed 's/^/  /'
  starts="$(grep -oE "gpu objects before the venue: .*" "$log" | sed 's/.*: //')"
  lists="$(grep -oE "enter qp_selsong took .*" "$log" | sed 's/.*gpu objects //')"
  grep -oE "enter [a-z_]+ took [0-9.]+ ms" "$log" | sed 's/^/  /'
  echo "$starts" | sed 's/^/  song start: /'
  echo "$lists" | sed 's/^/  song list: /'
  # The texture and mesh counts must match exactly from the second round on.
  # The MB total may rise a little early and level off: CoreRenderer::updateMesh
  # keeps a reused mesh's buffer at the largest size it has needed (a high-water
  # mark, never shrunk), so a dynamic mesh (panel text, the highway's strips)
  # that once gets longer grows its buffer for good, at a frame-timing-dependent
  # round. So the MB check is a bound: over the later rounds it moves less than
  # 0.1 MB (the leak this guards was 0.2-0.4 MB per round, with the counts).
  local counts_flat mb_flat
  counts_flat=$(( $(echo "$starts" | sed -n '2,$p' | sed -E 's/, [0-9.]+ MB.*//' | sort -u | wc -l) == 1 && \
    $(echo "$lists" | sed -n '3,$p' | sed -E 's/, [0-9.]+ MB.*//' | sort -u | wc -l) == 1 ))
  mb_spread() { grep -oE '[0-9.]+ MB' | awk '{ v = $1 + 0; if (NR == 1 || v < lo) lo = v; if (NR == 1 || v > hi) hi = v }
    END { print (NR == 0 || hi - lo < 0.1) ? 1 : 0 }'; }
  mb_flat=$(( $(echo "$starts" | sed -n '2,$p' | mb_spread) && $(echo "$lists" | sed -n '3,$p' | mb_spread) ))
  echo "  counts flat: $counts_flat, MB within 0.1: $mb_flat"
  result menu_cycle "$(( $(echo "$starts" | grep -c .) >= 4 && $(echo "$lists" | grep -c .) >= 6 && counts_flat && mb_flat ))" \
    "$(echo "$starts" | grep -c .) song starts over menu round trips, the GPU's texture and mesh counts between songs and on the song list the same (MB within 0.1)"
}

# Issue #43: the first song (I Love Rock 'n Roll) on autoplay, to its end and
# the results; the game must leave the song by itself.
walk_song_end() {
  needs_band
  local keep="$seed"
  seed="$work/song_end_seed"
  cp -r "$keep" "$seed"
  echo "${SONG_END_SETTINGS:-{\"autoplay\": true\}}" > "$seed/gd-engine/gd01/enhanced.json"
  run song_end "${SONG_END_MS:-235000}" "${SONG_END_KEYS:-3000:keyDown,3300:keyReturn,6000:keyReturn,8500:keyReturn,11000:keyReturn,13500:keyReturn}" GD01_SKIP_BOOT=1
  seed="$keep"
  result song_end "$(has song_end "goto_screen post_show")" "the song ends and the game moves on to the results"
}

# Mouse only: OPTIONS, Enhanced Settings, collapse MODES and CONTROLS, the Resolution
# dropdown (720p), its own "< Back", Enhanced again, "< Back" again,
# then Credits, skipped with green (1.1.1).
walk_mouse() {
  needs_band
  run mouse 24000 "3000:click640_554,5500:click520_376,8000:click200_190,8500:click200_252,9000:click480_489,9300:keyUp,9400:keyUp,9500:keyUp,9700:keyReturn,10500:click490_687,13000:click520_376,15500:click490_687,18000:click600_564,21000:green" GD01_SKIP_BOOT=1
  local backs
  backs=$(grep -c "goto_screen options" "$work/mouse.log")
  result mouse "$(( $(json "$(save mouse)/enhanced.json" "d['internal_res'] == '720'") && backs >= 4 && $(has mouse "goto_screen credits") ))" \
    "clicks through Options and Enhanced, a dropdown, the help bar's BACK twice, credits skipped"
  # The main menu's GAMEPADS pill opens GAMEPADS on a click (#51).
  run mouse_gamepads 6000 "3000:hover560_685,3500:click560_685" GD01_SKIP_BOOT=1
  result mouse_gamepads "$(has mouse_gamepads "goto_screen gamepads")" "a click on the help bar's GAMEPADS opens GAMEPADS"
  walk_mouse_highlight
  walk_mouse_song_hover
  walk_mouse_song_gaps
  walk_mouse_away
  walk_mouse_character
  walk_enhanced_one_back
}

# The character select (#98, GD01-322): the portraits take the pointer
# (before: only the wheel): a hover on Johnny Napalm focuses him, a locked
# portrait (Grim Ripper) takes nothing, a click on Casey Lynch picks her.
walk_mouse_character() {
  run mouse_character 7000 "3000:hover398_115,3500:hover400_572,4000:click278_267" GD01_SKIP_BOOT=1 GD01_SCREEN=sel_character_new
  local seq
  seq="$(grep -oE "ui: (mouse focus [a-z_.]+|goto_screen sel_guitar)" "$work/mouse_character.log" | tr '\n' '|')"
  result mouse_character "$([ "$seq" = "ui: mouse focus sc_char_punk.pic|ui: mouse focus sc_char_classic.pic|ui: goto_screen sel_guitar|" ] && echo 1 || echo 0)" \
    "a portrait hovered and one clicked, a locked one ignored ($seq)"
}

# The song list (#98, GD01-322): the pointer moved slowly down from row 1 to
# row 3 (4 units a step) highlights rows 1, 2, 3 only: the gaps between rows
# belong to a row (before: each gap dropped the highlight back to the selection).
walk_mouse_song_gaps() {
  local k="3000:keyDown,3300:keyReturn" t=4500 y
  for y in $(seq 400 4 560); do k="$k,$t:hover450_$y"; t=$((t + 60)); done
  run mouse_song_gaps 8000 "$k" GD01_SKIP_BOOT=1
  local seq
  seq="$(grep -oE "ui: (hover row -?[0-9]+|highlight [a-z ]+)" "$work/mouse_song_gaps.log" | tr '\n' '|')"
  result mouse_song_gaps "$([ "$seq" = "ui: hover row 1|ui: hover row 2|ui: hover row 3|" ] && echo 1 || echo 0)" \
    "rows 1 to 3 under the pointer with no gap between them ($seq)"
}

# The menus (#98, GD01-322): the highlight follows the pointer only over the
# items: off them (empty space) nothing is highlighted; back on an item, it
# is; a key press gives the focus its highlight back.
walk_mouse_away() {
  run mouse_away 6500 "3000:hover640_340,3500:hover100_100,4000:hover640_340,4500:hover100_100,5000:keyDown" GD01_SKIP_BOOT=1 GD01_SCREEN=options
  local seq
  seq="$(grep -o "ui: highlight [a-z ]*" "$work/mouse_away.log" | tr '\n' '|')"
  result mouse_away "$([ "$seq" = "ui: highlight none|ui: highlight menu focus|ui: highlight none|ui: highlight menu focus|" ] && echo 1 || echo 0)" \
    "no highlight while the pointer is off the items ($seq)"
}

# The song list (#76): the pointer on Smoke on the Water (row 3) highlights
# it while the selection stays on the first song (no scroll); Down gives the
# highlight back to the selection, which moves one row (to row 1).
walk_mouse_song_hover() {
  run mouse_song_hover 6000 "3000:keyDown,3300:keyReturn,4500:hover450_542,5000:keyDown" GD01_SKIP_BOOT=1
  local seq
  seq="$(grep -o "ui: hover row -*[0-9]*" "$work/mouse_song_hover.log" | tr '\n' '|')"
  result mouse_song_hover "$(( $(has mouse_song_hover "goto_screen qp_selsong") && $([ "$seq" = "ui: hover row 3|ui: hover row -1|" ] && echo 1 || echo 0) ))" \
    "the hovered song row takes the highlight, a key gives it back ($seq)"
}

# Enhanced Settings has one Back, the help bar's original BACK pill (#98,
# GD01-322; #76 had a "< Back" box and no BACK in the bar): a click where the
# box was does nothing, a click on the pill goes back to OPTIONS, and Esc too.
walk_enhanced_one_back() {
  run enhanced_one_back 10000 "3000:click520_376,5000:click150_606,6000:click490_687,7500:click520_376,9000:keyEscape" GD01_SKIP_BOOT=1 GD01_SCREEN=options
  local n
  n=$(grep -c "goto_screen options" "$work/enhanced_one_back.log")
  result enhanced_one_back "$(( $(grep -c "goto_screen enhanced_settings" "$work/enhanced_one_back.log") >= 2 && n >= 2 ))" \
    "the help bar's BACK and Esc go back, the old < Back spot does not (options entered $n times)"
}

# One highlight at a time (#76): the mouse on the help bar's BACK takes the
# highlight from the menu's focus; a key press gives it back; the mouse on a
# menu entry keeps it there.
walk_mouse_highlight() {
  run mouse_highlight 6000 "3000:hover490_687,3600:keyDown,4200:hover490_687,4800:hover640_340" GD01_SKIP_BOOT=1 GD01_SCREEN=options
  local seq
  seq="$(grep -o "ui: highlight [a-z ]*" "$work/mouse_highlight.log" | tr '\n' '|')"
  result mouse_highlight "$([ "$seq" = "ui: highlight help bar|ui: highlight menu focus|ui: highlight help bar|ui: highlight menu focus|" ] && echo 1 || echo 0)" \
    "help bar hover mutes the menu focus; a key or a menu hover gives it back ($seq)"
}

# Enhanced: a 1.1.6 enhanced.json (old values, XInput / Rock Band toggles)
# loads; MODES > Good Old Days sets its preset.
walk_enhanced() {
  needs_band
  local s
  s="$work/enhanced_seed" && rm -rf "$s" && cp -r "$seed" "$s"
  printf '{"bloom":"high","chromatic":true,"rockband":true,"xinput":false,"fps_counter":true}\n' > "$s/gd-engine/gd01/enhanced.json"
  local keep="$seed"
  seed="$s"
  run enhanced 6000 "3000:keyDown,3150:keyDown,3300:keyDown,3450:keyDown,3600:keyDown,3750:keyDown,3900:keyDown,4200:keyReturn" GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings
  seed="$keep"
  result enhanced "$(json "$(save enhanced)/enhanced.json" "d['color_grade'] == 'sepia' and d['internal_res'] == '448' and d['bloom'] == '3x' and d['fps_counter'] is True and 'rockband' not in d and 'xinput' not in d and d['hdr'] == 'none'")" \
    "Good Old Days preset applied over a migrated 1.1.6 file"
  walk_no_transitions
  walk_easy_chords
  walk_enhanced_hdr
  walk_calibration_reset
  walk_av_offsets
  walk_enhanced_backends
}

# Enhanced > Disable Menu Transitions (#76): off by default (OPTIONS opens after
# the original's out and in anims, about 1 s); Enhanced turns it on (the last
# row of PERFORMANCE & GRAPHICS) and saves it; the next start loads it and
# OPTIONS opens at once.
walk_no_transitions() {
  local keys="" keep="$seed" i ms_on ms_off
  run nt_default 6000 "3000:click640_554" GD01_SKIP_BOOT=1
  for i in $(seq 0 41); do keys+="$((2500 + i * 60)):keyDown,"; done
  run nt_set 7000 "${keys}5500:keyReturn" GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings
  seed="$work/nt_set/xdg"
  run nt_on 6000 "3000:click640_554" GD01_SKIP_BOOT=1
  seed="$keep"
  ms_off="$(sed -n 's/.*ui: screen options up after \([0-9]*\) ms.*/\1/p' "$work/nt_default.log" | head -1)"
  ms_on="$(sed -n 's/.*ui: screen options up after \([0-9]*\) ms.*/\1/p' "$work/nt_on.log" | head -1)"
  result no_transitions "$(( $(json "$(save nt_set)/enhanced.json" "d['no_menu_transitions'] is True and not d.get('no_shaky_cam', False)") && ${ms_off:-0} >= 900 && ${ms_on:-9999} < 100 ))" \
    "off by default (${ms_off:-?} ms), Enhanced saves it, the next start loads it (${ms_on:-?} ms)"
}

# Enhanced > Accessibility > Easy Chords (GDALL-039): off on a fresh save (an
# export says false); Enter turns it on (saved) and Export writes it; from a
# fresh save again, Load User Settings with that file turns it on. Rows: 39
# downs reach Disable Menu Transitions, then ACCESSIBILITY, Easy Chords,
# CHEATS & ENHANCERS, Export User Files, Load User Settings.
walk_easy_chords() {
  local s keys="" keep="$seed" i
  s="$work/easy_chords_seed" && rm -rf "$s" && cp -r "$seed" "$s"
  printf '{}\n' > "$s/gd-engine/gd01/enhanced.json"
  seed="$s"
  for i in $(seq 0 43); do keys+="$((2500 + i * 60)):keyDown,"; done  # down to Easy Chords
  mkdir -p "$work/ec_default" "$work/ec_on"
  run ec_default 8000 "${keys}5200:keyDown,5400:keyDown,5600:keyReturn" GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings GD01_DIALOG="$work/ec_default"
  run ec_on 8000 "${keys}5200:keyReturn,5600:keyDown,5800:keyDown,6000:keyReturn" GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings GD01_DIALOG="$work/ec_on"
  run ec_load 8000 "${keys}5200:keyDown,5400:keyDown,5600:keyDown,5800:keyReturn" GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings \
    GD01_DIALOG="$work/ec_on/GD01-user-settings.json"
  seed="$keep"
  result easy_chords "$(( $(json "$work/ec_default/GD01-user-settings.json" "d['easy_chords'] is False") && \
    $(json "$(save ec_on)/enhanced.json" "d['easy_chords'] is True") && \
    $(json "$work/ec_on/GD01-user-settings.json" "d['easy_chords'] is True") && \
    $(json "$(save ec_load)/enhanced.json" "d['easy_chords'] is True") ))" \
    "off by default, Enter turns it on and saves it, Export writes it, Load User Settings brings it back"
}

# Enhanced > Graphics Backend / Audio Backend (GDCORE-006): a value the build
# does not offer is dropped at start (the default: Vulkan on Linux, GDALL-050;
# the walks run on Linux); the two rows are the first of PERFORMANCE &
# GRAPHICS (local, SDL3, Vulkan, OpenGL3); Right steps Graphics to OpenGL3,
# then local (each change asks Restart Now / Later: Esc is Later), the Audio
# dropdown picks OpenAL (Later again); MODES > Steam Deck keeps both; the next
# start reads them (the "backends:" log line). Then Restart Now restarts at once.
walk_enhanced_backends() {
  local s keys="" keep="$seed" i
  s="$work/enhanced_backends_seed" && rm -rf "$s" && cp -r "$seed" "$s"
  printf '{"graphics_backend":"metal","audio_backend":"nope"}\n' > "$s/gd-engine/gd01/enhanced.json"
  seed="$s"
  for i in $(seq 0 15); do keys+="$((2500 + i * 100)):keyDown,"; done  # down to Graphics Backend
  keys+="4500:keyRight,4800:keyEscape,5100:keyRight,5400:keyEscape,"  # OpenGL3, Later; local, Later
  keys+="5700:keyDown,6000:keyReturn,6200:keyDown,6400:keyDown,6700:keyReturn,7000:keyEscape,"  # dropdown: OpenAL, Later
  for i in $(seq 0 15); do keys+="$((7300 + i * 100)):keyUp,"; done  # up to MODES > Steam Deck
  run enhanced_backends 11000 "${keys}9800:keyReturn" GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings
  result enhanced_backends "$(( $(has enhanced_backends "backends: graphics vulkan, audio local") && \
    ! $(has enhanced_backends "restart:") && \
    $(json "$(save enhanced_backends)/enhanced.json" "d['graphics_backend'] == 'local' and d['audio_backend'] == 'openal' and d['max_fps'] == '60'") ))" \
    "unknown backends dropped (Vulkan, local); Graphics local, Audio OpenAL saved; Steam Deck mode keeps them"
  cp "$(save enhanced_backends)/enhanced.json" "$s/gd-engine/gd01/enhanced.json"
  run enhanced_backends_start 4000 "" GD01_SKIP_BOOT=1
  seed="$keep"
  result enhanced_backends_start "$(has enhanced_backends_start "backends: graphics local, audio openal")" "the next start reads the saved backends"
  # Restart Now: Graphics from Vulkan (the default) to OpenGL3, Restart Now; the
  # game starts again in the same process on Enhanced Settings.
  s="$work/enhanced_restart_seed" && rm -rf "$s" && cp -r "$keep" "$s"
  printf '{}\n' > "$s/gd-engine/gd01/enhanced.json"
  seed="$s"
  keys=""
  for i in $(seq 0 15); do keys+="$((2500 + i * 100)):keyDown,"; done
  run enhanced_restart 12000 "${keys}4500:keyRight,5000:keyReturn" GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings
  seed="$keep"
  result enhanced_restart "$(( $(has enhanced_restart "restart: Enhanced Settings asked") && $(has enhanced_restart "backends: graphics opengl3, audio local") && \
    $(grep -c "goto_screen enhanced_settings" "$work/enhanced_restart.log") >= 2 ))" "Restart Now starts the game again on the new backend, back on Enhanced Settings"
}

# Enhanced > Reset Calibration (#47): a saved calibration goes back to 0 ms.
walk_calibration_reset() {
  local s keys="" keep="$seed" i
  s="$work/calibration_seed" && rm -rf "$s" && cp -r "$seed" "$s"
  printf '{"audio_offset":"40","video_offset":"-20"}\n' > "$s/gd-engine/gd01/enhanced.json"
  seed="$s"
  for i in $(seq 0 11); do keys+="$((2500 + i * 100)):keyDown,"; done  # down to Reset Calibration
  run calibration_reset 6000 "${keys}4500:keyReturn" GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings
  seed="$keep"
  result calibration_reset "$(json "$(save calibration_reset)/enhanced.json" "d['audio_offset'] == '0' and d['video_offset'] == '0'")" \
    "Reset Calibration sets the audio and video delays back to 0 ms"
}

# Enhanced > Audio / Video Offset (W12F-37): the calibration's two results set
# by hand, the rows under Reset Calibration. From 0: Right Right Left (audio
# 1), Return (10 ms steps) Right (11), Down Left (video -10), Return (1 ms)
# Right (-9). From 495 / -295: Right Right Left Return Right Right (audio held
# at 500), Down Left (video held at -300), Return Right (-299).
walk_av_offsets() {
  needs_band
  local s keys="" keep="$seed" i ok=1 start
  for i in $(seq 0 12); do keys+="$((2500 + i * 100)):keyDown,"; done  # down to Audio Offset
  for start in '{}' '{"audio_offset":"495","video_offset":"-295"}'; do
    s="$work/av_offsets_seed" && rm -rf "$s" && cp -r "$keep" "$s"
    printf '%s\n' "$start" > "$s/gd-engine/gd01/enhanced.json"
    seed="$s"
    if [ "$start" = '{}' ]; then
      run av_offsets 8000 "${keys}4300:keyRight,4500:keyRight,4700:keyLeft,4900:keyReturn,5100:keyRight,5300:keyDown,5500:keyLeft,5700:keyReturn,5900:keyRight" \
        GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings
      [ "$(json "$(save av_offsets)/enhanced.json" "d['audio_offset'] == '11' and d['video_offset'] == '-9'")" = 1 ] || ok=0
    else
      run av_offsets_ends 8000 "${keys}4300:keyRight,4500:keyRight,4700:keyLeft,4900:keyReturn,5100:keyRight,5300:keyRight,5500:keyDown,5700:keyLeft,5900:keyReturn,6100:keyRight" \
        GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings
      [ "$(json "$(save av_offsets_ends)/enhanced.json" "d['audio_offset'] == '500' and d['video_offset'] == '-299'")" = 1 ] || ok=0
    fi
  done
  seed="$keep"
  result av_offsets "$ok" "Audio / Video Offset: Left / Right 1 ms, Return 10 ms steps, held at -300 .. 500"
}

# Enhanced > HDR (universal_mechanisms.md 1.2.2): from a file without the key
# (None), Right steps the row through Emulated, True HDR (offscreen has no HDR
# surface: the logged fallback to Emulated), None and Emulated again, each
# applied and saved. Then the Enhanced screen's backdrop at a fixed time:
# HDR None draws the same pixels as a file without the key, Emulated does not.
walk_enhanced_hdr() {
  local s keys keep="$seed" i
  s="$work/enhanced_hdr_seed" && rm -rf "$s" && cp -r "$seed" "$s"
  # local (OpenGL), settings_version 2 so GDALL-050 keeps it: the fallback wording checked
  # is OpenGL's (on Vulkan True HDR would take effect at the next start instead).
  printf '{"bloom":"original","graphics_backend":"local","settings_version":2}\n' > "$s/gd-engine/gd01/enhanced.json"
  seed="$s"
  keys=""
  for i in $(seq 0 25); do keys+="$((2500 + i * 100)):keyDown,"; done  # down to the HDR row
  run enhanced_hdr 9000 "${keys}5000:keyRight,5800:keyRight,6600:keyRight,7400:keyRight" GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings
  result enhanced_hdr "$(( $(json "$(save enhanced_hdr)/enhanced.json" "d['hdr'] == 'emulated'") && $(has enhanced_hdr "hdr: mode none") && \
    $(has enhanced_hdr "hdr: mode emulated - Emulated") && $(has enhanced_hdr "hdr: mode true - True HDR unavailable.*Using Emulated") ))" \
    "HDR row: None > Emulated > True HDR (fallback logged) > None > Emulated, saved"
  local hashes=() j
  for j in '{"bloom":"original"}' '{"bloom":"original","hdr":"none"}' '{"bloom":"original","hdr":"emulated"}'; do
    printf '%s\n' "$j" > "$s/gd-engine/gd01/enhanced.json"
    run enhanced_frame 5000 "" GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings GD01_FIXED_CLOCK=16.6667
    hashes+=("$(md5sum < "$work/enhanced_frame/shot.bmp" | cut -c1-32)")
  done
  # #80: True HDR in Steam Deck Gaming Mode (gamescope) on OpenGL says why and what to change.
  printf '%s\n' '{"bloom":"original","hdr":"true","graphics_backend":"local","settings_version":2}' > "$s/gd-engine/gd01/enhanced.json"
  run enhanced_hdr_gamescope 3000 "" GD01_SKIP_BOOT=1 GD01_SCREEN=enhanced_settings GAMESCOPE_WAYLAND_DISPLAY=gamescope-0
  result enhanced_hdr_gamescope "$(has enhanced_hdr_gamescope "hdr: mode true - True HDR unavailable: in Steam Deck Gaming Mode (gamescope) OpenGL has no HDR; set Graphics Backend to Vulkan")" \
    "True HDR under gamescope on OpenGL: fallback reason names the Vulkan backend"
  seed="$keep"
  result enhanced_hdr_frame "$([ "${hashes[0]}" = "${hashes[1]}" ] && [ "${hashes[0]}" != "${hashes[2]}" ] && echo 1 || echo 0)" \
    "fixed frame: HDR None identical to no HDR key, Emulated differs"
}

# GAMEPADS (blue / F4): Player 1 (keyboard) > Customize inputs, Green Fret
# KEY 2 = G, Save; Player 2 off; Export.
walk_gamepads() {
  needs_band
  mkdir -p "$work/export"
  run gamepads 9500 "1500:keyF3,3500:keyDown,3700:keyDown,3900:keyDown,4100:keyReturn,4500:keyDown,4600:keyDown,4700:keyDown,4800:keyDown,4900:keyDown,5000:keyDown,5100:keyDown,5200:keyDown,5400:keyRight,5600:keyReturn,5900:keyG,6800:click1005_614,7500:click120_238,8300:click280_616" \
    GD01_SKIP_BOOT=1 GD01_DIALOG="$work/export"
  local f
  f="$(save gamepads)/controllers.json"
  result gamepads "$(( $(json "$f" "d['devices']['keyboard']['bindings']['green'] == [{'kind': 'key', 'index': 49}, {'kind': 'key', 'index': 103}] and d['player2'] is False") && $(json "$work/export/GD01-controllers.json" "d['version'] == 2") ))" \
    "bind G to Green KEY 2, Save, Player 2 off, Export"
}

# A virtual PS3 pad (player 1): Player 2 > Bind to > Detect, then the pad's
# button: the pad becomes player 2 and the keyboard takes player 1.
walk_gamepads_pad() {
  needs_band
  run gamepads_pad 7500 "3000:keyF3,5000:click400_256,5600:click400_372,6200:vpad0" GD01_SKIP_BOOT=1 GD01_VIRTUAL_PAD=054c:0268
  result gamepads_pad "$(json "$(save gamepads_pad)/controllers.json" "d['devices']['keyboard']['player'] == 0 and [v['player'] for k, v in d['devices'].items() if k != 'keyboard'] == [1]")" \
    "Detect binds the pad to Player 2"
}

# A copy of the band save where every <diff> career song is beaten except
# the last one of the last venue (the campaign's final song); [cash] too;
# [band] = the character and guitar already picked (skips those screens).
career_seed() {  # <out dir> <easy|medium|hard|expert> [cash] [band]
  rm -rf "$1" && cp -r "$seed" "$1"
  echo '{"autoplay": true}' > "$1/gd-engine/gd01/enhanced.json"
  python3 -I - "$1/gd-engine/gd01/career.json" "$2" "${3:-0}" "${4:-}" <<'EOF'
import json, sys
p, diff, cash, band = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
order = [('basement', 'iloverockandroll iwannabesedated thunderkiss65 smokeonthewater infected'),
         ('small_club', 'ironman morethanafeeling yougotanotherthingcomin takemeout sharpdressedman'),
         ('big_club', 'killerqueen heyyou stellar heartfullofblack symphofdestruction'),
         ('theatre', 'ziggystardust fatlip cochise takeitoff unsung'),
         ('fest', 'spanishcastlemagic higherground nooneknows aceofspades crossroads'),
         ('arena', 'godzilla texasflood frankenstein cowboysfromhell barkatthemoon')]
if diff == 'easy':
    order = order[:5]  # Easy has no Arena (campaign.h numVenues)
d = json.load(open(p))
c = d['profiles'][0]['careers'][diff]
items = {}
for vi, (v, songs) in enumerate(order):
    items['venue:' + v] = {'unlocked': True}
    for si, s in enumerate(songs.split()):
        beaten = not (vi == len(order) - 1 and si == 4)
        items['song:' + s] = {'unlocked': True, 'beaten': beaten, 'score': 100000 if beaten else 0, 'stars': 4 if beaten else 0}
c.update(items=items, cash=cash)
if band:
    c.update(character='metal', guitar='gibson_sg_cherry')
d['profiles'][0].update(last_difficulty=diff, tutorials_done=3)
json.dump(d, open(p, 'w'))
EOF
}

# The tutorial's pause menu (#98, GD01-325): the guitar's Start pauses the
# first lesson, Down, Down and green pick QUIT; the keyboard's Down and Enter
# pick RESTART; the mouse shows the cursor over it (the game stays Playing).
walk_tutorial_pause() {
  needs_band
  local tut="4000:keyDown,4300:keyDown,4600:keyReturn,7000:keyReturn"
  run tutorial_pause 15000 "$tut,10000:start,11500:down,12000:down,12500:green" GD01_SKIP_BOOT=1
  result tutorial_pause "$(has tutorial_pause "goto_screen tutorial_quit")" "guitar: Start, Down, Down, green on the tutorial's pause quits"
  run tutorial_pause_keys 15000 "$tut,10000:keyReturn,11500:keyDown,12500:keyReturn" GD01_SKIP_BOOT=1
  result tutorial_pause_keys "$(( $(grep -c "goto_screen tut_loading" "$work/tutorial_pause_keys.log") >= 2 ))" "keyboard: Down, Enter on the tutorial's pause restarts the lesson"
  run tutorial_pause_cursor 13000 "$tut,10000:start,11000:hover100_100" GD01_SKIP_BOOT=1
  result tutorial_pause_cursor "$(has tutorial_pause_cursor "cursor: shown")" "the mouse shows the cursor on the tutorial's pause"
}

# Lesson 1's cartoons (#98, GD01-322): the fretting hand (t1_demo_3.mnm, with
# intro_2 at ~24 s) and the strumming hand (t1_demo_1.mnm, intro_3 at ~30 s)
# drawn over the guitar diagram: each region differs from the frame before
# them (22 s) by a mean of 20+ (measured 76 and 57).
walk_tutorial_cartoons() {
  needs_band
  local tut="4000:keyDown,4300:keyDown,4600:keyReturn,7000:keyReturn"
  run tutorial_cartoons 34000 "$tut" GD01_SKIP_BOOT=1 GD01_SCREENSHOT_WALL=22000,28000,34000
  local d="$work/tutorial_cartoons" r
  r="$(python3 -P -c "
import sys
from PIL import Image
import numpy as np
d = sys.argv[1]
im = lambda t: np.asarray(Image.open(f'{d}/shot_{t}.bmp').convert('RGB').resize((1920, 1080))).astype(float)
b = im(22000)
def diff(t, x0, y0, x1, y1): return abs(im(t)[y0:y1, x0:x1] - b[y0:y1, x0:x1]).mean()
f, s = diff(28000, 500, 500, 740, 680), diff(34000, 1200, 380, 1600, 640)
print(f'fretting hand {f:.1f}, strumming hand {s:.1f}', 1 if f > 20 and s > 20 else 0)
" "$d" 2>&1 | tail -1)"
  result tutorial_cartoons "${r##* }" "lesson 1's fretting and strumming hand cartoons drawn (${r% *})"
}

# Lesson 3's pull-off trainer (#98, GD01-322; TutorialHopoTrain, FUN_001576c0):
# GD01_TUT_STATE=pulloff starts there; three runs of hold G+R+Y, strum, lift Y,
# then R (then G) each count (hopo_hit's VO hit_vo) and the trainer ends.
walk_tutorial_pulloff() {
  needs_band
  local keys="4000:keyDown,4300:keyDown,4600:keyReturn,7000:keyReturn" k b
  for k in 0 1 2; do
    b=$((36000 + k * 3000))
    keys+=",$b:+green,$((b + 50)):+red,$((b + 100)):+yellow,$((b + 300)):+strum,$((b + 400)):-strum,$((b + 600)):-yellow,$((b + 900)):-red,$((b + 1200)):-green"
  done
  run tutorial_pulloff 47000 "$keys" GD01_SKIP_BOOT=1 GD01_TUTLOG=1 GD01_TUT_STATE=pulloff
  result tutorial_pulloff "$(( $(grep -c "play_vo hit_vo" "$work/tutorial_pulloff.log") == 3 && $(has tutorial_pulloff "end_hopo_train") ))" \
    "three pull-off runs (G+R+Y, strum, lift Y, R, G) count and end the trainer"
}

# The first tutorial's wrap-up (#123, W12F-29): wrapup1_1 (22.1 s, words to
# 19.3 s) starts and the script leaves for tutorial_quit 19 s later. The
# TutorialPanel's Exit (0x153d10) leaves the voice-over playing (its Unload
# ends it), so the narrator finishes after the screen changes: the voice-over
# stream ends 21+ s after play_vo (it was cut at 19 s).
walk_tutorial_wrapup_vo() {
  needs_band
  run tutorial_wrapup_vo 40000 "4000:keyDown,4300:keyDown,4600:keyReturn,7000:keyReturn" GD01_SKIP_BOOT=1 GD01_TUTLOG=1 GD01_TUT_STATE=wrapup
  local r
  r="$(awk '/play_vo wrapup1_1/ { split($0, a, "tutorial "); split(a[2], b, " "); p = b[1] }
            /goto_screen tutorial_quit/ { q = 1 }
            /voice-over ended/ && p != "" && q { split($0, a, "tutorial "); split(a[2], b, " "); printf "%.1f", b[1] - p; exit }' \
        "$work/tutorial_wrapup_vo.log")"
  result tutorial_wrapup_vo "$(awk -v r="${r:-0}" 'BEGIN { print (r >= 21 ? 1 : 0) }')" \
    "the wrap-up's voice-over plays to its end past tutorial_quit (${r:-?} s after play_vo, file 22.1 s)"
}

# Unlock Shop: Career > UNLOCK SHOP > Guitars > the Gibson ES-335 ($600),
# SOLD, back out twice: the purchase is saved by the shop's autosave_goto.
walk_store() {
  needs_band
  local keep="$seed"
  career_seed "$work/store_seed" medium 50000 band
  seed="$work/store_seed"
  run store 27000 "3000:keyReturn,5500:keyReturn,8000:keyDown,8300:keyDown,8600:keyDown,9000:keyReturn,12000:keyReturn,14500:keyReturn,17000:keyReturn,19500:red,22000:red" GD01_SKIP_BOOT=1
  seed="$keep"
  result store "$(( $(has store "goto_screen store_bought") && $(json "$(save store)/career.json" "d['profiles'][0]['careers']['medium']['cash'] == 49400 and d['profiles'][0]['careers']['medium']['items']['guitar:gibson_es335']['unlocked']") ))" \
    "buy the ES-335 for \$600, saved on leaving the shop"
}

# A character bought in the Unlock Shop is selectable at once (#181): Career
# (Medium) > HERO, where Izzy Sparks (hair_metal) is locked and skipped; back,
# UNLOCK SHOP > Characters > Izzy ($5000), SOLD, back out; HERO again now
# stops on him. The sel_character panel is unloaded between the visits
# (UIScreen Enter 0x208878), so init_pic_state's disabled pictures reset.
walk_store_character() {
  needs_band
  local keep="$seed" keys="3000:keyReturn,5500:keyReturn,8000:keyDown,8500:keyReturn" t
  for t in $(seq 11000 500 14000); do keys+=",$t:keyDown"; done
  keys+=",15000:red,18000:keyDown,18300:keyDown,18800:keyReturn,21500:keyUp,21900:keyUp,22500:keyReturn,25000:keyReturn,27500:keyReturn,30000:red,32500:red,35500:keyUp,35800:keyUp,36300:keyReturn"
  for t in $(seq 39000 500 42000); do keys+=",$t:keyDown"; done
  career_seed "$work/storec_seed" medium 50000 band
  seed="$work/storec_seed"
  run store_character 45000 "$keys" GD01_SKIP_BOOT=1
  seed="$keep"
  local visits
  visits=$(awk '/goto_screen sel_character_edit/ {n++} /focus sc_char_hair_metal.pic/ {h[n]=1} END {print (h[1] ? 1 : 0) (h[2] ? 1 : 0) n}' "$work/store_character.log")
  result store_character "$(( $([ "$visits" = 012 ] && echo 1 || echo 0) && $(json "$(save store_character)/career.json" "d['profiles'][0]['careers']['medium']['cash'] == 45000 and d['profiles'][0]['careers']['medium']['items']['character:hair_metal']['unlocked']") ))" \
    "Izzy locked on the first HERO visit, bought for \$5000, selectable on the next without a restart ($visits)"
  walk_unlock_all_character
}

# Enhanced > Unlock All (cheat_unlock_all, campaign set_all_access): a new
# Medium career's HERO screen stops on every character, Izzy and Grim too.
walk_unlock_all_character() {
  needs_band
  local keep="$seed" keys="3000:keyReturn,5500:keyReturn,8000:keyDown,8500:keyReturn" t
  for t in $(seq 11000 500 14500); do keys+=",$t:keyDown"; done
  career_seed "$work/unlock_seed" medium 0 band
  echo '{"cheat_unlock_all": true}' > "$work/unlock_seed/gd-engine/gd01/enhanced.json"
  seed="$work/unlock_seed"
  run unlock_all_character 17000 "$keys" GD01_SKIP_BOOT=1
  seed="$keep"
  result unlock_all_character "$(( $(has unlock_all_character "focus sc_char_hair_metal.pic") && $(has unlock_all_character "focus sc_char_grim.pic") ))" \
    "Unlock All: Izzy and Grim selectable on HERO"
}

# The campaign's final song (Bark at the Moon, Expert) on autoplay: win_game,
# the Battle Axe (display_battleaxe, Expert only), the results, the cash
# award and back to the career (goto_endgame_complete). About 6 minutes.
walk_career_win() {
  needs_band
  local keep="$seed" keys="3000:keyReturn,5500:keyReturn,8000:keyReturn,10500:keyReturn,13000:keyReturn,18000:keyReturn,21000:keyReturn,24000:keyReturn" t
  for t in $(seq 316000 8000 356000); do keys+=",$t:keyReturn"; done
  career_seed "$work/win_seed" expert
  seed="$work/win_seed"
  run career_win 365000 "$keys" GD01_SKIP_BOOT=1
  seed="$keep"
  local order
  order=$(grep -oE "goto_screen (post_show|win_game|endgame|status|cashaward|career)$" "$work/career_win.log" | awk '{print $2}' | uniq | tr '\n' ' ')
  result career_win "$( [[ "$order" == *"post_show win_game endgame status cashaward career"* ]] && echo 1 || echo 0 )" \
    "final song won: win_game, Battle Axe, results, cash award, career"
  result career_win_axe "$(json "$(save career_win)/career.json" "d['profiles'][0]['careers']['expert']['items']['guitar:battleaxe']['unlocked'] and d['profiles'][0]['careers']['expert']['items']['song:barkatthemoon']['beaten']")" \
    "the Battle Axe is unlocked and the final song saved as beaten"
}

for w in "${walks[@]}"; do
  if declare -F "walk_$w" >/dev/null; then "walk_$w"; else echo "unknown walk: $w"; fails=$((fails + 1)); fi
done
echo "walks: $fails failure(s)"
exit "$fails"
