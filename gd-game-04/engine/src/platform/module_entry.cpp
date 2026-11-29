// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// gd04 as a module of the Guitar Dream Universal Launcher (GD04_MODULE,
// gd-engine-launcher/README.md): the launcher loads gd-game-04.so / .dll into
// its own process and calls gd_game_run with its window. gd04's own main runs
// unchanged; gd_module_shim.h (force-included in the module build) points its
// SDL_Init / SDL_CreateWindow / SDL_Quit at the launcher's SDL and window.
#include <string>
#include <vector>

#include "gd_host.h"
#include "gd_module_shim.h"

int gd04Main(int argc, char** argv);

extern "C" GD_MODULE_EXPORT int gd_game_run(const GdHost* host) {
    if (!host || host->abi_version != GD_HOST_ABI_VERSION || !host->window) return 3;
    gdshim_begin(host);
    // The launcher has its own application-menu entry: none for gd04 here.
    gdshim_setenv("GD04_NO_DESKTOP_ENTRY", "1");
    // A Steam Deck (the launcher's handheld profile): the Steam Deck settings
    // are the Enhanced Options' defaults (App::enhancedValue).
    gdshim_setenv("GD04_HANDHELD", (GD_HOST_FLAGS(host) & GD_HOST_HANDHELD) ? "1" : "0");
    // RecompLauncher's Big Picture mode (GD_HOST_FULLSCREEN): Windowed counts
    // as Full Screen (No Border) for this run (App's screen mode).
    gdshim_setenv("GD04_FULLSCREEN", (GD_HOST_FLAGS(host) & GD_HOST_FULLSCREEN) ? "1" : "0");
    std::vector<std::string> args(host->argv, host->argv + host->argc);
    if (args.empty()) args.emplace_back("gd04");
    // Additive songs: other games' discs the launcher shared (GdHost.extra_discs).
    // Add them as --extra-disc flags before the disc image (kept last in argv).
    if (GD_HOST_HAS(host, extra_disc_count) && host->extra_discs) {
        std::vector<std::string> flags;
        for (uint32_t i = 0; i < host->extra_disc_count; ++i) {
            const GdDisc& d = host->extra_discs[i];
            if (d.game_id && d.path) {
                flags.emplace_back("--extra-disc");
                flags.emplace_back(std::string(d.game_id) + "=" + d.path);
            }
        }
        args.insert(args.begin() + (args.empty() ? 0 : long(args.size()) - 1), flags.begin(), flags.end());
    }
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    if (host->log) host->log(host->log_user, "gd04 " GD04_VERSION " started");
    const int rc = gd04Main(int(args.size()), argv.data());
    gdshim_end();
    return rc;
}
