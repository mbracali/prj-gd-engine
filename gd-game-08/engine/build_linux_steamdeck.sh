#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
# The Steam Deck download (dist/gd08-steamdeck/): built in Valve's Steam
# Runtime 3 "sniper" SDK (registry.gitlab.steamos.cloud/steamrt/sniper/sdk), the
# environment Steam runs games in, so it runs from Steam (Game Mode, as a
# non-Steam game) and from the desktop alike. SDL3 and the C++ runtime travel
# with it, and FFmpeg's libraries for the videos (build_common.sh's
# build_ffmpeg); the handheld settings are its defaults (-DGD08_STEAM_DECK=ON,
# as gd01's; gd08 has no settings of its own yet).
# Run inside that container (local_build.sh and the release workflow do).
set -euo pipefail
cd "$(dirname "$0")"
. ./build_common.sh

build_ffmpeg build/ffmpeg/steamdeck "Steam Deck" --disable-x86asm --cc=gcc-14

say "gd08 (Steam Deck): configuring (CMake)..."
configure -S . -B build/steamdeck -G Ninja -DCMAKE_BUILD_TYPE=Release -DGD08_STEAM_DECK=ON \
  -DGD08_FFMPEG_DIR="$PWD/build/ffmpeg/steamdeck/ffmpeg-prefix" \
  -DCMAKE_C_COMPILER=gcc-14 -DCMAKE_CXX_COMPILER=g++-14 \
  -DCMAKE_BUILD_RPATH='$ORIGIN' -DCMAKE_INSTALL_RPATH='$ORIGIN' -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON \
  -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc"
compile build/steamdeck "gd08 (Steam Deck)"

say "Assembling dist/gd08-steamdeck (program, SDL3, FFmpeg, icon, licences, STEAM-DECK.txt)..."
d=dist/gd08-steamdeck
rm -rf "$d" && mkdir -p "$d/licenses"
cp build/steamdeck/gd08 README.md ../../LICENSE ../../LICENSE-ADDITIONAL-TERMS.md "$d/"
strip "$d/gd08"
cp res/gd08_icon_512.png "$d/gd08.png"
sdl="$(ldd build/steamdeck/gd08 | awk '/libSDL3\.so/ {print $3}')"
cp -L "$sdl" "$d/libSDL3.so.0"
cp /usr/share/doc/libsdl3-0/copyright "$d/licenses/SDL3-LICENSE.txt" 2>/dev/null || true
cp third_party/stb_vorbis/LICENSE.txt "$d/licenses/stb_vorbis-LICENSE.txt"
cp third_party/rtmidi/LICENSE "$d/licenses/RtMidi-LICENSE.txt"
cp build/steamdeck/libav*.so.[0-9]* "$d/"
ship_ffmpeg_licence build/ffmpeg/steamdeck/ffmpeg-prefix "$d"
cat > "$d/STEAM-DECK.txt" <<'TXT'
gd08 on the Steam Deck

1. In Desktop Mode, extract this folder somewhere in your home folder (for
   example ~/Games/gd08-steamdeck), and copy your Rock Band (Xbox 360)
   .iso INTO it, next to the file "gd08". The game finds it there by itself.
2. Steam > Games > Add a Non-Steam Game to My Library > Browse > choose the
   file "gd08" in this folder > Add Selected Programs.
3. Back in Game Mode, start gd08 from your library and play.
   (Without an .iso in the folder: tap the screen to pick one.)

Icon: in Steam, gd08's Properties > the icon square > choose gd08.png from
this folder. Started once in Desktop Mode, gd08 also adds itself, with its
icon, to the desktop's application menu.
TXT
say "Ready: $d"
