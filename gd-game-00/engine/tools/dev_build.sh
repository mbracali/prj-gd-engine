#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
# Dev build of gd00 (macOS/Linux), serialised with a lock so parallel agents
# never run two ninja processes on one build folder. Usage: tools/dev_build.sh
set -euo pipefail
cd "$(dirname "$0")/.."
LOCK=build/.dev_build.lock
mkdir -p build
for i in $(seq 1 600); do mkdir "$LOCK" 2>/dev/null && break; sleep 1; done
trap 'rmdir "$LOCK" 2>/dev/null || true' EXIT
run() { if [ "$(uname)" = Darwin ]; then arch -arm64 "$@"; else "$@"; fi; }
[ -f build/macos/build.ninja ] || run cmake -S . -B build/macos -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
run ninja -C build/macos -j6 gd00
