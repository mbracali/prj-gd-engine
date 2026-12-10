#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
# gd06 gate 11 (packages) checks against launcher bundles. It builds nothing.
#
# Usage: gd-game-06/tools/phase11_check.sh <bundle> [<bundle> ...]
#   <bundle>: a build folder, .zip, .tar.gz, .apk or .AppImage (any system).
# Environment:
#   GD06_ISO   the Aerosmith ISO (default: <repo>/original_isos/X360 - Guitar Hero - Aerosmith (USA, Europe).iso)
#   GD06_CHD   a CHD of that ISO (default: ~/.cache/gd06-audit/chd/aerosmith.chd); missing = CHD rows
#              fail (make one: chdman createdvd -i <iso> -o <chd>)
#   GD06_ODD   folder for the odd-path copies (default: ~/.cache/gd06-audit/odd); must be on the same
#              filesystem as the ISO/CHD (hard links, no copies of 7 GB)
#   GD06_WALK  game arguments for each disc run (default: --walktest boot)
#   GD06_RUN   a prefix for each launcher run (example: scratchpad/memguard.sh run)
# For every bundle:
#   1. verify_bundle.sh (the launcher's own completeness check, every ready game's module)
#   2. gd06 is in the bundle: gd-engine-games/manifest.json lists gd-game-06 with its module, and
#      gd-game-06/game-info.yaml in the repo says ready_to_play: true
# For every Linux folder bundle or AppImage (runnable here), the launcher with --play gd-game-06
#   --exit-after --iso <disc> -- $GD06_WALK, for these discs: ISO and CHD, each
#   a. at a path with spaces, accents and brackets (unicode folder and file names)
#   b. in a read-only folder
#   c. through a symlink
#   pass = exit code 0, the game's "disc: <that path> (Guitar Hero: Aerosmith disc: 64 songs)" line, and
#   "walktest ...: passed".
# Other systems (windows, android, steamdeck folder on a non-Deck) get 1 and 2 only.
# Prints one PASS/FAIL line per check and a total; exit 1 when any check failed.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
[ $# -ge 1 ] || { sed -n '4,27p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }
iso="${GD06_ISO:-$repo/original_isos/X360 - Guitar Hero - Aerosmith (USA, Europe).iso}"
chd="${GD06_CHD:-$HOME/.cache/gd06-audit/chd/aerosmith.chd}"
odd="${GD06_ODD:-$HOME/.cache/gd06-audit/odd}"
walk="${GD06_WALK:---walktest boot}"
pass=0 failn=0
ok() { printf 'PASS  %s\n' "$*"; pass=$((pass + 1)); }
bad() { printf 'FAIL  %s\n' "$*"; failn=$((failn + 1)); }
logdir="$(mktemp -d "${TMPDIR:-/tmp}/phase11.XXXXXX")"
cleanup() { chmod -R u+w "$odd" 2>/dev/null; rm -rf "$logdir"; }
trap cleanup EXIT

# The odd-path discs (hard links: same filesystem, no copy).
prepare_discs() {
  local kind src ext u ro sl
  discs=()
  rm -rf "$odd" 2>/dev/null || { chmod -R u+w "$odd"; rm -rf "$odd"; }
  for kind in iso chd; do
    src="$iso" ext=iso
    [ $kind = chd ] && src="$chd" ext=chd
    if [ ! -f "$src" ]; then bad "$kind: no source disc at $src"; continue; fi
    u="$odd/Jogos é ção [X360] (teste) $kind"
    ro="$odd/só leitura $kind"
    sl="$odd/link $kind"
    mkdir -p "$u" "$ro" "$sl"
    ln -f "$src" "$u/GH Aerosmith [ação] (é).$ext" || { bad "$kind: cannot hard-link $src into $odd (other filesystem?)"; continue; }
    ln -f "$src" "$ro/GH Aerosmith somente leitura.$ext"
    # Only the folder is made read-only: the file is a hard link of the source (same inode, same mode).
    chmod a-w "$ro"
    ln -sf "$u/GH Aerosmith [ação] (é).$ext" "$sl/GH Aerosmith → link.$ext"
    discs+=("$kind unicode path|$u/GH Aerosmith [ação] (é).$ext"
            "$kind read-only folder|$ro/GH Aerosmith somente leitura.$ext"
            "$kind symlink|$sl/GH Aerosmith → link.$ext")
  done
}

run_discs() {  # $1 = launcher executable, $2 = label
  local exe="$1" label="$2" entry name path log rc xdg
  for entry in "${discs[@]}"; do
    name="${entry%%|*}" path="${entry#*|}"
    log="$logdir/run.log"
    xdg="$logdir/xdg" && rm -rf "$xdg" && mkdir -p "$xdg"
    # shellcheck disable=SC2086
    ${GD06_RUN:-} env XDG_DATA_HOME="$xdg" SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy \
      SDL_GAMECONTROLLER_IGNORE_DEVICES=0x1bad/0x0002,0x045e/0x028e SDL_JOYSTICK_IGNORE_DEVICES=0x1bad/0x0002,0x045e/0x028e \
      timeout 600 "$exe" --play gd-game-06 --exit-after --iso "$path" -- $walk >"$log" 2>&1
    rc=$?
    if [ $rc -ne 0 ]; then bad "$label: $name: exit code $rc ($( (grep -m1 -iE 'error|fail|cannot' "$log" || tail -1 "$log") | cut -c1-160))"; continue; fi
    if ! grep -qF "disc: $path (Guitar Hero: Aerosmith disc: 64 songs)" "$log"; then
      bad "$label: $name: no 'disc: <path> (Guitar Hero: Aerosmith disc: 64 songs)' line ($(grep -m1 '^disc' "$log" | cut -c1-160))"; continue
    fi
    if ! grep -qE '^walktest .*: passed' "$log"; then bad "$label: $name: $(grep -m1 '^walktest' "$log" | cut -c1-160)"; continue; fi
    ok "$label: $name: disc read (64 songs), $(grep -m1 '^walktest' "$log" | cut -d'(' -f1)"
  done
}

discs=()
prepared=0
grep -qE '^ready_to_play:[[:space:]]*true' "$repo/gd-game-06/game-info.yaml" \
  && ok "repo: gd-game-06/game-info.yaml ready_to_play: true" || bad "repo: gd-game-06/game-info.yaml is not ready_to_play: true"

for target in "$@"; do
  target="$(realpath -s "$target")"
  label="$(basename "$target")"
  if out="$("$repo/gd-engine-launcher/scripts/verify_bundle.sh" "$target" 2>&1)"; then
    ok "$label: verify_bundle.sh ($(printf '%s\n' "$out" | grep -m1 -E 'complete|rc' | sed 's/^ *//' | cut -c1-140))"
  else
    bad "$label: verify_bundle.sh: $(printf '%s\n' "$out" | grep -m3 -E 'MISSING|BROKEN' | tr '\n' ' ' | cut -c1-200)"
  fi
  # Unpack when needed, to read the manifest and run the launcher.
  root="$target" exe=""
  case "$target" in
    *.AppImage)
      root="$logdir/appimage" && rm -rf "$root" && mkdir -p "$root"
      (cd "$root" && "$target" --appimage-extract >/dev/null 2>&1)
      root="$root/squashfs-root"
      exe="$(find "$root" -maxdepth 3 -type f -name 'Guitar Dream Universal Launcher' -perm -u+x | head -1)" ;;
    *.zip|*.apk) root="$logdir/zip" && rm -rf "$root" && mkdir -p "$root" && python3 -I -m zipfile -e "$target" "$root" ;;
    *.tar.gz|*.tgz) root="$logdir/tgz" && rm -rf "$root" && mkdir -p "$root" && tar -xzf "$target" -C "$root" ;;
  esac
  manifest="$(find "$root" -maxdepth 6 -name manifest.json -path '*gd-engine-games*' | head -1)"
  if [ -n "$manifest" ] && python3 -I -c '
import json,sys,os
m=json.load(open(sys.argv[1])); g=m.get("games",{}).get("gd-game-06")
assert g and g.get("module"), "gd-game-06 not in the manifest"
p=os.path.join(os.path.dirname(sys.argv[1]),"gd-game-06",g["module"])
assert os.path.getsize(p)>0, p
print(m.get("os"), g["module"], g.get("guitar_dream_version"))' "$manifest" >"$logdir/m.txt" 2>&1; then
    ok "$label: gd-game-06 in the bundle ($(cat "$logdir/m.txt"))"
  else
    bad "$label: gd-game-06 module missing from the bundle ($(tail -1 "$logdir/m.txt" 2>/dev/null) ${manifest:-no manifest.json})"
  fi
  # Runnable here: a Linux folder or AppImage.
  if [ -z "$exe" ] && [ -d "$root" ] && [ -x "$root/Guitar Dream Universal Launcher" ] && file -L "$root/Guitar Dream Universal Launcher" | grep -q 'ELF 64-bit.*x86-64'; then
    exe="$root/Guitar Dream Universal Launcher"
  fi
  if [ -n "$exe" ]; then
    [ $prepared = 1 ] || { prepare_discs; prepared=1; }
    run_discs "$exe" "$label"
  else
    printf 'SKIP  %s: not runnable on this machine (disc runs not made)\n' "$label"
  fi
done
printf '%d passed, %d failed\n' "$pass" "$failn"
[ $failn -eq 0 ]
