// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "app/app.h"

namespace {
void usage() {
    std::printf(
        "usage: gd00 [options]\n"
        "  --windowed            force a window\n"
        "  --backend <id>        vulkan | sdl3 | opengl3 (this run only)\n"
        "  --shot <file.png>     save a frame and quit (--shot-delay <s>, default 2.5)\n"
        "  --walk <name>         drive the menus by script (see app/walks.cpp)\n"
        "  --disc <image>        read songs from this disc (repeatable)\n"
        "  --selftest            headless checks; exit 0 on success\n");
}
}  // namespace

// The launcher's shared discs (module_entry.cpp fills it before gd00Main).
std::vector<std::string>& gd00HostDiscs() {
    static std::vector<std::string> d;
    return d;
}
// The module's folder (GdHost::game_dir), empty when run as a program.
std::string& gd00HostGameDir() {
    static std::string d;
    return d;
}

// The player closed the window with the OS close button (App::windowClosed):
// the launcher closes too (module_entry.cpp).
bool& gd00WindowClosed() {
    static bool c = false;
    return c;
}

// The program and the launcher module share this entry (module_entry.cpp).
int gd00Main(int argc, char** argv) {
    gd00::LaunchOptions opt;
    opt.discs = gd00HostDiscs();
    if (!gd00HostGameDir().empty()) {
        opt.hosted = true;
        opt.resDir = gd00HostGameDir() + "/res";
    }
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--windowed") opt.windowed = true;
        else if (a == "--backend") opt.backend = next();
        else if (a == "--shot") opt.shotPath = next();
        else if (a == "--shot-delay") opt.shotDelay = float(std::atof(next().c_str()));
        else if (a == "--walk") opt.walk = next();
        else if (a == "--selftest") opt.selftest = true;
        else if (a == "--disc") opt.discs.push_back(next());
        else if (a == "--help" || a == "-h") { usage(); return 0; }
        // anything else (a disc path from the launcher) is ignored: gd00 needs no disc
    }
    if (const char* s = std::getenv("GD00_SCREENSHOT")) opt.shotPath = s;
    gd00::App app;
    gd00WindowClosed() = false;
    const int rc = app.run(opt);
    gd00WindowClosed() = app.windowClosed();
    return rc;
}

#ifndef GD00_MODULE
int main(int argc, char** argv) { return gd00Main(argc, argv); }
#endif
