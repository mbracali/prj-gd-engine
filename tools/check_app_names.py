#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
# Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
"""Checks every game's own names against its folder (W12F-01, #167): the
window title, the display name (SDL app metadata and the Linux .desktop
Name), the macOS bundle name and the Android app name. A name that carries
a game number ("GD Engine NN", "Game NN") must carry the game's own number;
gd07 and gd10 were copied from gd04 and said "Game 04".

    python3 tools/check_app_names.py      # exit status: problems found
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NUMBERED = re.compile(r"(?:GD Engine|Game|gd)\s*0*(\d+)\b", re.IGNORECASE)
SOURCES = [
    ("engine/src/app_ids.h", re.compile(r'k(?:Program|DisplayName|WindowTitle|AppId|PrefApp)\s*=\s*"([^"]*)"')),
    ("engine/CMakeLists.txt", re.compile(r'MACOSX_BUNDLE_BUNDLE_NAME\s+"([^"]*)"')),
    ("engine/android/app/src/main/res/values/strings.xml", re.compile(r'<string name="app_name">([^<]*)</string>')),
]


def main():
    problems, checked = [], 0
    for game in sorted(d for d in os.listdir(ROOT) if re.fullmatch(r"gd-game-\d\d", d)):
        number = int(game[-2:])
        for rel, pattern in SOURCES:
            path = os.path.join(ROOT, game, rel)
            if not os.path.isfile(path):
                continue
            text = open(path, encoding="utf-8").read()
            for name in pattern.findall(text):
                checked += 1
                for m in NUMBERED.finditer(name):
                    if int(m.group(1)) != number:
                        problems.append(f"{game}/{rel}: \"{name}\" names game {int(m.group(1)):02d}")
    for p in problems:
        print(p)
    print(f"app names: {checked} names checked, {len(problems)} problem(s)")
    return len(problems)


if __name__ == "__main__":
    sys.exit(main())
