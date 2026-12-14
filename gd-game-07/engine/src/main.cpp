// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_main.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "app.h"
#include "gd/core/inputs/devices.h"
#include "app_ids.h"
#include "platform/paths.h"
#include "render/shadertest.h"
#include "tests/audittest.h"
#include "tests/formattest.h"
#include "tests/scripttest.h"
#include "tests/drumtest.h"
#include "tests/selftest.h"
#include "tests/chartest.h"
#include "tests/exploretest.h"
#include "tests/shoptest.h"
#include "tests/castest.h"
#include "tests/instrtest.h"
#include "tests/tuttest.h"
#include "tests/careertest.h"
#include "tests/enhancedtest.h"
#include "tests/jamtest.h"
#include "tests/venuetest.h"
#include "video/movie_player.h"
#include "tests/sfxtest.h"
#include "tests/songaudiotest.h"

namespace {

void usage() {
    std::printf(
        "%s %s: Guitar Hero World Tour (Xbox 360) reimplementation\n"
        "usage: %s [options] [disc.iso | disc folder]\n"
        "  --song <id>          play one song directly (e.g. slowride), then quit\n"
        "  --difficulty <0-3>   0 Easy, 1 Medium, 2 Hard, 3 Expert (default 3)\n"
        "  --autoplay           play the chart automatically\n"
        "  --no-fail            the rock meter cannot fail you\n"
        "  --formattest         parse every pak on the disc and every file in it to its end\n"
        "  --selftest           check the data (song list, every chart), auto-play every chart\n"
        "  --drumtest           data-free checks of the gh4 drum judge and the drum-kit input guard\n"
        "  --uitest             boot through the menus, then start every flow state's screen in turn (headless)\n"
        "  --walktest <walk>    play through GH3's own menus: quickplay, lose, back, boot, mouse, gamepads, enhanced,\n"
        "                       stickyaxis, touch, options, practice, store, hub, venues, career, career_quickplay, pause, pausequit, coop, faceoff, proface,\n"
        "                       battle, boss, boss_devil, boss_helper, vault, cheats, glitches, attract (headless:\n"
        "                       SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy)\n"
        "  --audittest [--out f] the asset / reference audit: names the scripts call and pak types the engine lacks\n"
        "  --scripttest         tokenize every script; run the boot script against the natives (GD07_UILOG=1 logs\n"
        "                       every unhandled call once)\n"
        "  --sfxtest            decode every sound of every FMOD bank (GD07_SFXTEST_LIMIT=<n>: the first n)\n"
        "  --songaudiotest <song>  decode a song's banks, print each stereo pair's level every 5 s\n"
        "  --playmovie <name>   play one video (atvi, ns_logo, GH3_Intro, ...), then quit; GD07_MOVIE_DUMP=<f.yuv>\n"
        "                       decodes GD07_MOVIE_FRAMES (120) pictures headless; GD07_SKIP_MOVIES=1 skips videos\n"
        "  --shadertest [disc]  compile every shader on this GPU and report (with a disc: also GH3's material shaders; GD07_GLES=1: OpenGL ES)\n"
        "  --venuetest          draw every venue with a song's camera cuts and light show; check they are the\n"
        "                       same at 60 and 240 fps (GD07_VENUE=<zone>, GD07_VENUETEST_SONG / _FRAMES / _SHOTS=<dir>);\n"
        "                       in a song GD07_VENUE=<zone> picks the venue, GD07_NO_VENUE=1 draws none\n"
        "  --chartest           load, skin and animate every character, outfit and instrument; the band in every\n"
        "                       venue (60 vs 240 fps, framed by its cameras); GD07_CHARTEST_SHOTS=<dir> saves grids\n"
        "  --shoptest           the World Tour store headless: the real CAS purchase catalog, a purchase deducts cash,\n"
        "                       sets the save's purchased flag + unlocks the item, and persists through a save round-trip\n"
        "  --castest            Create-A-Rocker headless: build the editable CAS slot set, create/name/edit a character\n"
        "                       (shop ownership enforced), round-trip the created characters through a save, build a member\n"
        "  --exploretest        the launcher's model explorer headless: every Explore category (Venues / Guitars /\n"
        "                       Bass / Drums / Mics / Chars) loads and render-adds its models (module_explore path)\n"
        "  --instrtest          the Create-A-Rockstar instrument editor headless: CAS slots/options per kind, choose\n"
        "                       (option + ownership gated), name, and a save->reload round-trip\n"
        "  --jamtest            parse every GHTunes .jam header (markers/bpm/tracks) and classify its note payload\n"
        "  --tuttest            Tutorial/Training headless: build the select menu + the 9 training scripts from the disc,\n"
        "                       and run each lesson's clock/gate advance (a gate blocks until the scripted input satisfies it)\n"
        "  --enhancedtest       the Enhanced menu + cheats + The Glitches headless: catalogue/defaults/store, each\n"
        "                       cheat's real effect, and the fully-unlocked house band\n"
        "  --careertest         the World Tour Career headless: load the five careers (tiers/gigs/unlock order/rewards),\n"
        "                       autoplay a gig to award cash, unlock the next gig + its venue, grant the CAS reward\n"
        "                       (closing the store loop), and persist through a save round-trip\n"
        "Environment: GD07_KEYS=\"<ms>:<key>,...\" scripted menu keys; GD07_SCREENSHOT=<file.bmp> with\n"
        "  GD07_SCREENSHOT_AT=<ms>[,<ms>...] saves frames; GD07_LOG=<file> also writes the log to that file\n"
        "  (Windows: gd07.log in the save folder); GD07_STATS=1 logs fps; GD07_PERF=1 a frame-time breakdown.\n"
        "The disc folder is the disc's files (DATA/, default.xex). Without one, the disc image picked\n"
        "last time is used (or an .iso next to the program), else the first screen asks for it.\n",
        app::kProgram, app::kVersion, app::kProgram);
}

// GD07_LOG=<file>: every SDL_Log line also goes to that file (the Windows
// build is a GUI program, so its log otherwise only reaches a debugger).
SDL_LogOutputFunction gDefaultLog = nullptr;
void* gDefaultLogData = nullptr;
std::FILE* gLogFile = nullptr;

void logToFile(void*, int category, SDL_LogPriority priority, const char* message) {
    if (gLogFile) {
        std::fprintf(gLogFile, "%s\n", message);
        std::fflush(gLogFile);
    }
    if (gDefaultLog) gDefaultLog(gDefaultLogData, category, priority, message);
}

#ifdef _WIN32
LPTOP_LEVEL_EXCEPTION_FILTER gPrevFilter = nullptr;

// A crash on Windows: its code and address (as an offset into gd07.exe or the
// module) in the log before the program ends, for bug reports.
LONG WINAPI logCrash(EXCEPTION_POINTERS* e) {
    const void* at = e && e->ExceptionRecord ? e->ExceptionRecord->ExceptionAddress : nullptr;
    HMODULE mod = nullptr;
    char name[MAX_PATH] = "?";
    if (at && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                 static_cast<LPCSTR>(at), &mod))
        GetModuleFileNameA(mod, name, MAX_PATH);
    SDL_Log("crash: exception 0x%08lx at %s+0x%llx", e && e->ExceptionRecord ? e->ExceptionRecord->ExceptionCode : 0ul, name,
            static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(at) - reinterpret_cast<uintptr_t>(mod)));
    if (gLogFile) std::fflush(gLogFile);
    return gPrevFilter ? gPrevFilter(e) : EXCEPTION_CONTINUE_SEARCH;
}
#endif

// Windows has no console for it: without GD07_LOG the log goes to gd07.log
// in the save folder, for bug reports.
void openLogFile() {
    const char* env = std::getenv("GD07_LOG");
    std::string path = env ? env : "";
#ifdef _WIN32
    if (!env) path = prefDir().empty() ? "" : prefDir() + "gd07.log";
    gPrevFilter = SetUnhandledExceptionFilter(logCrash);
#endif
    if (path.empty() || gLogFile) return;
    gLogFile = std::fopen(path.c_str(), "w");
    if (!gLogFile) return;
    SDL_GetLogOutputFunction(&gDefaultLog, &gDefaultLogData);
    SDL_SetLogOutputFunction(logToFile, nullptr);
}

// The log back to SDL's own, the file closed (the launcher module returns
// to the launcher, which keeps logging).
void closeLogFile() {
#ifdef _WIN32
    SetUnhandledExceptionFilter(gPrevFilter);  // the launcher may unload this module
#endif
    if (!gLogFile) return;
    SDL_SetLogOutputFunction(gDefaultLog, gDefaultLogData);
    std::fclose(gLogFile);
    gLogFile = nullptr;
}

int run(int argc, char** argv);

}  // namespace

// The program: main() below, or the launcher module's gd_game_run
// (platform/module_entry.cpp) in the Guitar Dream Universal Launcher.
int gd07Main(int argc, char** argv) {
    openLogFile();
    const int rc = run(argc, argv);
    closeLogFile();
    return rc;
}

namespace {

int run(int argc, char** argv) {
    Options opt;
    std::string movie;
    bool audittest = false, formattest = false, shadertest = false, selftest = false, sfxtest = false, scripttest = false;
    bool venuetest = false, chartest = false, drumtest = false, exploretest = false, shoptest = false, castest = false;
    bool instrtest = false, jamtest = false, tuttest = false, careertest = false, enhancedtest = false;
    std::string songAudio;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", a.c_str());
                return std::string();
            }
            return argv[++i];
        };
        if (a == "--song") opt.song = value();
        else if (a == "--difficulty") opt.difficulty = std::atoi(value().c_str());
        else if (a == "--autoplay") opt.autoplay = true;
        else if (a == "--no-fail") opt.noFail = true;
        else if (a == "--formattest") formattest = true;
        else if (a == "--selftest") selftest = true;
        else if (a == "--venuetest") venuetest = true;
        else if (a == "--chartest") chartest = true;
        else if (a == "--exploretest") exploretest = true;
        else if (a == "--shoptest") shoptest = true;
        else if (a == "--castest") castest = true;
        else if (a == "--instrtest") instrtest = true;
        else if (a == "--jamtest") jamtest = true;
        else if (a == "--tuttest") tuttest = true;
        else if (a == "--careertest") careertest = true;
        else if (a == "--enhancedtest") enhancedtest = true;
        else if (a == "--drumtest") drumtest = true;
        else if (a == "--sfxtest") sfxtest = true;
        else if (a == "--songaudiotest") songAudio = value();
        else if (a == "--scripttest") scripttest = true;
        else if (a == "--audittest") audittest = true;
        else if (a == "--out") opt.out = value();
        else if (a == "--shadertest") shadertest = true;
        else if (a == "--walktest") opt.walk = value();
        else if (a == "--uitest") opt.walk = "uitest";
        else if (a == "--playmovie") movie = value();
        else if (a == "--help" || a == "-h") { usage(); return 0; }
        else if (!a.empty() && a[0] == '-' && a.rfind("-psn_", 0) != 0) { usage(); return 2; }  // -psn_: macOS Finder
        else if (a.rfind("-psn_", 0) != 0) opt.dataPath = a;
    }
    // GDALL-083: a test sees only the virtual pads it attaches, never the real ones.
    gd::core::inputs::hidePhysicalControllersIfTestRun(argc, argv, "GD07_KEYS");
    if (shadertest || !movie.empty() || audittest || formattest || selftest || sfxtest || scripttest || venuetest || chartest ||
        exploretest || !opt.walk.empty())
        SDL_setenv_unsafe("GD07_SEED", "12345", 0);  // the tests' scripts pick the same randoms every run
    if (shadertest) return runShaderTest(opt.dataPath);
    if (drumtest) return runDrumTest();  // data-free: the drum judge + input guard
    if ((!movie.empty() || audittest || formattest || selftest || sfxtest || scripttest || venuetest || chartest || exploretest ||
         shoptest || castest || instrtest || jamtest || tuttest || careertest || enhancedtest || !opt.walk.empty()) &&
        opt.dataPath.empty()) {
        usage();
        return 2;
    }
    if (!movie.empty()) return runPlayMovie(opt.dataPath, movie);
    if (formattest) return runFormatTest(opt.dataPath);
    if (selftest) return runSelfTest(opt.dataPath);
    if (venuetest) return runVenueTest(opt.dataPath);
    if (chartest) return runCharTest(opt.dataPath);
    if (exploretest) return runExploreTest(opt.dataPath);
    if (shoptest) return runShopTest(opt.dataPath);
    if (castest) return runCasTest(opt.dataPath);
    if (instrtest) return runInstrTest(opt.dataPath);
    if (jamtest) return runJamTest(opt.dataPath);
    if (tuttest) return runTutTest(opt.dataPath);
    if (careertest) return runCareerTest(opt.dataPath);
    if (enhancedtest) return runEnhancedTest(opt.dataPath);
    if (sfxtest) return runSfxTest(opt.dataPath);
    if (!songAudio.empty()) return runSongAudioTest(opt.dataPath, songAudio);
    if (scripttest) return runScriptTest(opt.dataPath);
    if (audittest) return runAuditTest(opt.dataPath, opt.out);
    return runApp(opt);
}

}  // namespace

#ifndef GD07_MODULE
int main(int argc, char** argv) { return gd07Main(argc, argv); }
#endif
