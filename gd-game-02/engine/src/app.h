// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Modified by YOUR NAME on 2026-11-01: online face-off options (--online, --host, --join, --port).
#pragma once

#include <string>
#include <utility>
#include <vector>

struct Options {
    std::string dataPath;  // disc image or extracted folder
    std::string song;      // --song <id>: play it, then quit
    int difficulty = 3;    // 0 Easy .. 3 Expert
    bool autoplay = false;
    bool noFail = false;
    std::string walk;      // --walktest <scenario> (tests/walktest.h)
    // Additive songs (GDALL-042): other games' discs the launcher shared, as
    // (game id, disc path), from --extra-disc <id>=<path> (module_entry.cpp
    // sets them from GdHost.extra_discs).
    std::vector<std::pair<std::string, std::string>> extraDiscs;
    // A restart from Enhanced > Graphics / Audio Backend (Restart Now): no
    // boot screens, this screen opens.
    std::string startScreen;
    // Online face-off (docs/online.md): --online opens the lobby; --host and
    // --join <ip[:port]> skip its first screen; --port changes the TCP port.
    bool online = false;
    bool onlineHost = false;
    std::string onlineJoin;
    int onlinePort = 0;
};

// The window and GH2's own front end (ui/ui_manager.h) around the song
// screen; `--song` plays one song directly, GD02_DEBUG_MENU=1 shows the
// debug song list instead of the menus. Returns the exit code.
int runApp(const Options& options);
// Enhanced > Performance > Graphics Backend / Audio Backend (GDCORE-008,
// engine-backend-guidelines.md): the ids this start of the game uses,
// "local" (the game's own code, the default) or a gd-engine-core backend:
// graphics "sdl3" / "vulkan" / "opengl3" (not "opengl3" on macOS), audio
// "miniaudio" / "openal" / "faudio". Latched once at start-up (App::run
// reads enhanced.json before SDL starts); a change in the menu applies on the
// next start. A backend that cannot start falls back to local (rule 2).
std::string startupGraphicsBackend();
std::string startupAudioBackend();
