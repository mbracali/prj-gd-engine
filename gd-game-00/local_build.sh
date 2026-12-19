#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
# Builds The Jam! (gd-game-00) into gd-game-00/local_builds/ (git-ignored).
set -euo pipefail
cd "$(dirname "$0")"
OS=$(uname)
B=engine/build/release-$(echo "$OS" | tr '[:upper:]' '[:lower:]')
run() { if [ "$OS" = Darwin ] && [ "$(uname -m)" = x86_64 ] && sysctl -n hw.optional.arm64 2>/dev/null | grep -q 1; then arch -arm64 "$@"; else "$@"; fi; }
run cmake -S engine -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release
run cmake --build "$B" --target gd00
mkdir -p local_builds
if [ "$OS" = Darwin ]; then
  rm -rf local_builds/gd00.app && cp -R "$B/gd00.app" local_builds/
  echo "built local_builds/gd00.app"
else
  rm -rf local_builds/gd00 && mkdir -p local_builds/gd00 && cp "$B/gd00" local_builds/gd00/ && cp -R "$B/res" local_builds/gd00/
  echo "built local_builds/gd00/gd00"
fi
