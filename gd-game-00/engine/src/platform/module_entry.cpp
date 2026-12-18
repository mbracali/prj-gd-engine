// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// gd-game-00 as a Guitar Dream Universal Launcher module
// (gd-engine-launcher/sdk/gd_host.h): runs the program's main in the
// launcher's process and window, through the SDL shims.
#include "gd_host.h"
#include "gd_module_shim.h"

#include <cstddef>
#include <string>
#include <vector>

int gd00Main(int argc, char** argv);
std::vector<std::string>& gd00HostDiscs();
std::string& gd00HostGameDir();
bool& gd00WindowClosed();

// The player closed the window (the OS close button): the launcher closes
// too, as closing any app's window would (sdk/gd_host.h; an older launcher
// shows "ended with code 76" and stays).
#ifndef GD_GAME_EXIT_QUIT
#define GD_GAME_EXIT_QUIT 76
#endif

extern "C" GD_MODULE_EXPORT int gd_game_run(const GdHost* host) {
    gdshim_begin(host);
    gd00HostDiscs().clear();
    gd00HostGameDir() = host->game_dir ? host->game_dir : ".";
    if (host->size >= offsetof(GdHost, extra_disc_count) + sizeof(host->extra_disc_count))
        for (uint32_t i = 0; i < host->extra_disc_count; ++i)
            if (host->extra_discs[i].path) gd00HostDiscs().push_back(host->extra_discs[i].path);
    int rc = gd00Main(host->argc, const_cast<char**>(host->argv));
    gdshim_end();
    return rc == 0 && gd00WindowClosed() ? GD_GAME_EXIT_QUIT : rc;
}
