// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "module_host.h"

#include <cstdlib>
#include <vector>

#include "action_log.h"
#include "gd_host.h"
#include "platform.h"

namespace {

// The game's SDL_Log lines: on the console as usual, and in
// logs/<game id>.log in the launcher's save folder (one file per game, the last run).
struct LogTee {
    SDL_LogOutputFunction fallback = nullptr;
    void* fallbackData = nullptr;
    SDL_IOStream* file = nullptr;
};

void SDLCALL teeLog(void* user, int category, SDL_LogPriority priority, const char* message) {
    auto* tee = static_cast<LogTee*>(user);
    if (tee->fallback) tee->fallback(tee->fallbackData, category, priority, message);
    if (tee->file && message) {
        SDL_WriteIO(tee->file, message, SDL_strlen(message));
        SDL_WriteIO(tee->file, "\n", 1);
    }
}

struct HostLog {
    ActionLog* log;
    std::string id;
};

void hostLogLine(void* user, const char* line) {
    if (user && line) static_cast<HostLog*>(user)->log->add("game " + static_cast<HostLog*>(user)->id + ": " + line);
}

// Development aid: GDUL_GAME_QUIT_AFTER=<ms> quits the game that long after
// it starts (SDL_EVENT_QUIT, as closing the window would), for scripted runs.
Uint32 SDLCALL quitTimer(void*, SDL_TimerID, Uint32) {
    SDL_Event e{};
    e.type = SDL_EVENT_QUIT;
    e.quit.timestamp = SDL_GetTicksNS();
    SDL_PushEvent(&e);
    return 0;
}

// The controllers already connected, announced again: the game opens its
// controllers when SDL says they were added, and SDL says so only once per
// process.
void announceDevices(SDL_Window* window) {
    int n = 0;
    if (SDL_JoystickID* ids = SDL_GetJoysticks(&n)) {
        for (int i = 0; i < n; ++i) {
            SDL_Event e{};
            e.type = SDL_EVENT_JOYSTICK_ADDED;
            e.jdevice.timestamp = SDL_GetTicksNS();
            e.jdevice.which = ids[i];
            SDL_PushEvent(&e);
            if (SDL_IsGamepad(ids[i])) {
                SDL_Event g{};
                g.type = SDL_EVENT_GAMEPAD_ADDED;
                g.gdevice.timestamp = SDL_GetTicksNS();
                g.gdevice.which = ids[i];
                SDL_PushEvent(&g);
            }
        }
        SDL_free(ids);
    }
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    SDL_Event r{};
    r.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    r.window.timestamp = SDL_GetTicksNS();
    r.window.windowID = SDL_GetWindowID(window);
    r.window.data1 = w, r.window.data2 = h;
    SDL_PushEvent(&r);
}

std::vector<std::string>& extraGameArgs() {
    static std::vector<std::string> a;
    return a;
}

// Other games' discs the player exposed (Additive Music tool): (game id, path).
// Set by the launcher before a Play and read into GdHost.extra_discs.
std::vector<std::pair<std::string, std::string>>& extraDiscs() {
    static std::vector<std::pair<std::string, std::string>> d;
    return d;
}

// What a module gets: the GdHost and everything it points to.
struct HostSetup {
    std::vector<std::string> args;
    std::vector<const char*> argv;
    std::string saveDir, gameDir, launcherVersion;
    HostLog logUser;
    GdHost host{};
    LogTee tee;

    int discFd = -1;        // Android: the opened document (see below)
    std::string discError;  // why the disc could not be opened, or ""
    // Extra discs (GdHost.extra_discs): backing storage, kept stable for the host.
    std::vector<std::string> extraIds, extraPaths;
    std::vector<GdDisc> extraDiscList;
    std::vector<int> extraFds;  // Android documents opened for extra discs

    HostSetup(const HostSetup&) = delete;
    HostSetup& operator=(const HostSetup&) = delete;
    ~HostSetup() {
        platform::closeDocument(discFd);
        for (int fd : extraFds) platform::closeDocument(fd);
    }
    HostSetup(SDL_Window* window, SDL_GLContext context, const Game& game, const std::string& version, ActionLog& log)
        : launcherVersion(version), logUser{&log, game.id} {
        // The game's command line: its program name, then the disc image.
        args.push_back("gd" + game.id.substr(game.id.size() >= 2 ? game.id.size() - 2 : 0));
        if (const char* extra = SDL_getenv("GDUL_GAME_ARGS"))  // development aid: more options, space separated
            for (std::string a; ; ++extra) {
                if (*extra == ' ' || *extra == 0) {
                    if (!a.empty()) args.push_back(a), a.clear();
                    if (*extra == 0) break;
                } else {
                    a += *extra;
                }
            }
        for (const std::string& a : extraGameArgs()) args.push_back(a);
        // Android: a disc chosen in the file dialog is a content:// document;
        // the game gets /proc/self/fd/<n> (it opens files with fopen; the
        // module runs in this process, so the descriptor is its own too).
        std::string disc = game.iso;
        if (platform::isDocument(disc)) {
            discFd = platform::openDocument(disc, discError);
            if (discFd >= 0) {
                disc = "/proc/self/fd/" + std::to_string(discFd);
                SDL_Log("gdul: %s's disc %s opened as %s", game.id.c_str(), game.iso.c_str(), disc.c_str());
            } else {
                SDL_Log("gdul: %s's disc %s cannot be opened: %s", game.id.c_str(), game.iso.c_str(), discError.c_str());
                log.add("disc of " + game.id + " cannot be opened (" + game.iso + "): " + discError);
            }
        }
        args.push_back(disc);
        for (const std::string& a : args) argv.push_back(a.c_str());
        argv.push_back(nullptr);
        saveDir = platform::saveDir();
        gameDir = platform::parentDir(game.modulePath);
        host.abi_version = GD_HOST_ABI_VERSION;
        host.size = sizeof(GdHost);
        host.window = window;
        host.gl_context = context;
        host.argc = int(args.size());
        host.argv = argv.data();
        host.launcher_version = launcherVersion.c_str();
        host.game_id = game.id.c_str();
        host.game_dir = gameDir.c_str();
        host.save_dir = saveDir.c_str();
        host.log = &hostLogLine;
        host.log_user = &logUser;
        host.flags = (platform::isSteamDeck() ? GD_HOST_HANDHELD : 0u) | (platform::bigPicture() ? GD_HOST_FULLSCREEN : 0u);

        // Other games' discs the player exposed (Additive Music tool). Build the
        // backing strings fully first, then the GdDisc pointer array (so no
        // reallocation invalidates a c_str()).
        for (const auto& [id, p] : extraDiscs()) {
            if (id == game.id) continue;  // never a game's own disc
            std::string path = p;
            if (platform::isDocument(path)) {
                std::string err;
                const int fd = platform::openDocument(path, err);
                if (fd < 0) {
                    log.add("extra disc of " + id + " for " + game.id + " cannot be opened (" + p + "): " + err);
                    continue;
                }
                extraFds.push_back(fd);
                path = "/proc/self/fd/" + std::to_string(fd);
            }
            extraIds.push_back(id);
            extraPaths.push_back(std::move(path));
        }
        extraDiscList.reserve(extraIds.size());
        for (size_t i = 0; i < extraIds.size(); ++i) extraDiscList.push_back({extraIds[i].c_str(), extraPaths[i].c_str()});
        host.extra_discs = extraDiscList.empty() ? nullptr : extraDiscList.data();
        host.extra_disc_count = uint32_t(extraDiscList.size());
        extraDiscs().clear();  // single-use: the launcher sets it again before the next Play
    }

    // The game's SDL_Log lines into logs/<file> in the save folder too.
    void captureLog(const std::string& file) {
        SDL_GetLogOutputFunction(&tee.fallback, &tee.fallbackData);
        SDL_CreateDirectory(platform::join(saveDir, "logs").c_str());
        tee.file = SDL_IOFromFile(platform::join(saveDir, "logs/" + file).c_str(), "wb");
        SDL_SetLogOutputFunction(&teeLog, &tee);
    }
    void releaseLog() {
        SDL_SetLogOutputFunction(tee.fallback, tee.fallbackData);
        if (tee.file) SDL_CloseIO(tee.file);
        tee.file = nullptr;
    }
};

// request_window (sdk/gd_host.h): the launcher's window made again for
// another graphics API, during gd_game_run.
struct WindowRequests {
    SDL_Window** window;
    SDL_GLContext* context;
    const WindowSwitch* switchWindow;
    GdHost* host;
    ActionLog* log;
    std::string gameId;
    uint32_t api = GD_WINDOW_API_OPENGL;
    int switches = 0;
};

const char* apiText(uint32_t api) {
    switch (api) {
    case GD_WINDOW_API_OPENGL: return "OpenGL";
    case GD_WINDOW_API_SDL_GPU: return "SDL_GPU";
    case GD_WINDOW_API_VULKAN: return "Vulkan";
    case GD_WINDOW_API_METAL: return "Metal";
    default: return "an unknown API";
    }
}

void* requestWindow(void* user, uint32_t api) {
    auto* r = static_cast<WindowRequests*>(user);
    if (api == r->api) return *r->window;
    if (api > GD_WINDOW_API_METAL || !r->switchWindow || !*r->switchWindow) {
        SDL_Log("gdul: %s asked for a window for %s: not offered here", r->gameId.c_str(), apiText(api));
        return nullptr;
    }
    std::string error;
    if (!(*r->switchWindow)(api, *r->window, *r->context, error)) {
        SDL_Log("gdul: %s asked for a window for %s: %s", r->gameId.c_str(), apiText(api), error.c_str());
        r->log->add("game " + r->gameId + ": no window for " + apiText(api) + " (" + error + ")");
        r->host->window = *r->window, r->host->gl_context = *r->context;
        return nullptr;
    }
    SDL_Log("gdul: %s: the window is made for %s now", r->gameId.c_str(), apiText(api));
    r->log->add("game " + r->gameId + ": window made for " + apiText(api));
    r->api = api;
    ++r->switches;
    r->host->window = *r->window;
    r->host->gl_context = *r->context;
    // The game learns the new window's size as after any resize.
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(*r->window, &w, &h);
    SDL_Event e{};
    e.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    e.window.timestamp = SDL_GetTicksNS();
    e.window.windowID = SDL_GetWindowID(*r->window);
    e.window.data1 = w, e.window.data2 = h;
    SDL_PushEvent(&e);
    return *r->window;
}

// The launcher's window state again after a module had it.
void takeBack(SDL_Window* window, SDL_GLContext context) {
    SDL_GL_MakeCurrent(window, context);
    SDL_GL_SetSwapInterval(1);
    SDL_SetWindowRelativeMouseMode(window, false);
    SDL_ShowCursor();
    SDL_StopTextInput(window);
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
}

}  // namespace

GameRun runGameModule(SDL_Window*& window, SDL_GLContext& context, const Game& game, const std::string& launcherVersion,
                      ActionLog& log, const WindowSwitch& switchWindow) {
    GameRun run;
    std::string error;
    void* lib = platform::openLibrary(game.modulePath, error);
    if (!lib) {
        run.error = "cannot load " + platform::fileName(game.modulePath) + ": " + error;
        return run;
    }
    auto entry = reinterpret_cast<GdGameRunFn>(platform::librarySymbol(lib, GD_GAME_RUN_SYMBOL));
    if (!entry) {
        run.error = platform::fileName(game.modulePath) + " has no " GD_GAME_RUN_SYMBOL;
        run.unloaded = platform::closeLibrary(lib, game.modulePath);
        return run;
    }
    HostSetup setup(window, context, game, launcherVersion, log);
    if (!setup.discError.empty()) {
        run.error = "its disc image (" + platform::displayName(game.iso) + ") cannot be read: " + setup.discError +
                    ". Choose it again with Load ISO.";
        run.unloaded = platform::closeLibrary(lib, game.modulePath);
        return run;
    }

    // Hand over: no launcher input state left, the controllers announced, the
    // game's log captured.
    SDL_StopTextInput(window);
    SDL_SetWindowRelativeMouseMode(window, false);
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
    announceDevices(window);
    setup.captureLog(game.id + ".log");
    SDL_TimerID timer = 0;
    if (const char* q = SDL_getenv("GDUL_GAME_QUIT_AFTER")) timer = SDL_AddTimer(Uint32(std::atoi(q)), &quitTimer, nullptr);

    WindowRequests requests{&window, &context, &switchWindow, &setup.host, &log, game.id};
    setup.host.request_window = &requestWindow;
    setup.host.request_window_user = &requests;

    const Uint64 t0 = SDL_GetTicksNS();
    run.started = true;
    run.exitCode = entry(&setup.host);
    run.seconds = double(SDL_GetTicksNS() - t0) / 1e9;
    {  // How the game left the window (full screen in Big Picture mode, GD_HOST_FULLSCREEN).
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window, &w, &h);
        SDL_Log("gdul: %s ended, window %s %dx%d", game.id.c_str(),
                (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) ? "fullscreen" : "windowed", w, h);
    }

    // Take everything back: the OpenGL window first, if the game had it made
    // for another API.
    if (timer) SDL_RemoveTimer(timer);
    setup.releaseLog();
    run.windowSwitches = requests.switches;
    if (requests.api != GD_WINDOW_API_OPENGL) {
        std::string why;
        if (switchWindow(GD_WINDOW_API_OPENGL, window, context, why)) {
            SDL_Log("gdul: back from %s: the OpenGL window again", game.id.c_str());
        } else {
            SDL_Log("gdul: back from %s: the OpenGL window cannot be made again: %s", game.id.c_str(), why.c_str());
            log.add("back from " + game.id + ": no OpenGL window (" + why + ")");
            run.windowLost = true;
            run.error = "the launcher's OpenGL window cannot be made again: " + why;
        }
        ++run.windowSwitches;
    }
    if (!run.windowLost) takeBack(window, context);
    run.unloaded = platform::closeLibrary(lib, game.modulePath);
    return run;
}

// ---- Menu sounds ----

int fetchUiSounds(SDL_Window* window, SDL_GLContext context, const Game& game, const std::string& launcherVersion, ActionLog& log,
                  GdUiSoundFn sound, void* user, std::string& error) {
    void* lib = platform::openLibrary(game.modulePath, error);
    if (!lib) {
        error = "cannot load " + platform::fileName(game.modulePath) + ": " + error;
        return 0;
    }
    int given = 0;
    if (auto entry = reinterpret_cast<GdGameUiSoundsFn>(platform::librarySymbol(lib, GD_GAME_UI_SOUNDS_SYMBOL))) {
        HostSetup setup(window, context, game, launcherVersion, log);
        if (!setup.discError.empty()) {
            error = "the disc cannot be read: " + setup.discError;
            platform::closeLibrary(lib, game.modulePath);
            return 0;
        }
        setup.captureLog(game.id + "-sounds.log");
        given = entry(&setup.host, sound, user);
        setup.releaseLog();
        SDL_GL_MakeCurrent(window, context);
        if (given == 0) error = "the module found none (see logs/" + game.id + "-sounds.log in the save folder)";
    } else {
        error = "no menu sounds in this module";
    }
    platform::closeLibrary(lib, game.modulePath);
    return given;
}

// ---- The model explorer ----

struct ExploreSession::State {
    SDL_Window* window;
    SDL_GLContext context;
    std::string modulePath;
    void* lib = nullptr;
    std::unique_ptr<HostSetup> setup;
};

ExploreSession::ExploreSession() = default;
ExploreSession::~ExploreSession() { close(); }

bool ExploreSession::open(SDL_Window* window, SDL_GLContext context, const Game& game, const std::string& launcherVersion,
                          ActionLog& log, std::string& error) {
    close();
    void* lib = platform::openLibrary(game.modulePath, error);
    if (!lib) {
        error = "cannot load " + platform::fileName(game.modulePath) + ": " + error;
        return false;
    }
    auto entry = reinterpret_cast<GdGameExploreFn>(platform::librarySymbol(lib, GD_GAME_EXPLORE_SYMBOL));
    if (!entry) {
        error = "this " + game.id + " module has no model explorer";
        platform::closeLibrary(lib, game.modulePath);
        return false;
    }
    state_ = std::make_unique<State>();
    state_->window = window, state_->context = context, state_->modulePath = game.modulePath, state_->lib = lib;
    state_->setup = std::make_unique<HostSetup>(window, context, game, launcherVersion, log);
    if (!state_->setup->discError.empty()) {
        error = "its disc image cannot be read: " + state_->setup->discError + ". Choose it again with Load ISO.";
        state_.reset();
        platform::closeLibrary(lib, game.modulePath);
        return false;
    }
    state_->setup->captureLog(game.id + "-explore.log");
    const GdExplorer* api = entry(&state_->setup->host);
    SDL_GL_MakeCurrent(window, context);
    if (!api || api->size < sizeof(GdExplorer) || !api->item_count || !api->item || !api->select || !api->draw || !api->close) {
        error = "the " + game.id + " model explorer did not open (see logs/" + game.id + "-explore.log in the save folder)";
        close();
        return false;
    }
    api_ = api;
    return true;
}

bool ExploreSession::close() {
    if (!state_) return true;
    if (api_) api_->close(api_->self);
    api_ = nullptr;
    state_->setup->releaseLog();
    takeBack(state_->window, state_->context);
    const bool unloaded = platform::closeLibrary(state_->lib, state_->modulePath);
    state_.reset();
    return unloaded;
}

// ---- Song previews ----

struct SongSession::State {
    SDL_Window* window;
    SDL_GLContext context;
    std::string modulePath;
    void* lib = nullptr;
    std::unique_ptr<HostSetup> setup;
};

SongSession::SongSession() = default;
SongSession::~SongSession() { close(); }

bool SongSession::open(SDL_Window* window, SDL_GLContext context, const Game& game, const std::string& launcherVersion,
                       ActionLog& log, std::string& error) {
    close();
    void* lib = platform::openLibrary(game.modulePath, error);
    if (!lib) {
        error = "cannot load " + platform::fileName(game.modulePath) + ": " + error;
        return false;
    }
    auto entry = reinterpret_cast<GdGameSongsFn>(platform::librarySymbol(lib, GD_GAME_SONGS_SYMBOL));
    if (!entry) {
        error = "this " + game.id + " module has no song previews yet";
        platform::closeLibrary(lib, game.modulePath);
        return false;
    }
    state_ = std::make_unique<State>();
    state_->window = window, state_->context = context, state_->modulePath = game.modulePath, state_->lib = lib;
    state_->setup = std::make_unique<HostSetup>(window, context, game, launcherVersion, log);
    if (!state_->setup->discError.empty()) {
        error = "its disc image cannot be read: " + state_->setup->discError + ". Choose it again with Load ISO.";
        state_.reset();
        platform::closeLibrary(lib, game.modulePath);
        return false;
    }
    state_->setup->captureLog(game.id + "-songs.log");
    const GdSongs* api = entry(&state_->setup->host);
    SDL_GL_MakeCurrent(window, context);
    // The fields up to close() are required; later ones are optional (GD_SONGS_HAS),
    // so a module built before a field was appended still opens.
    if (!api || api->size < offsetof(GdSongs, close) + sizeof(api->close) ||!api->song_count || !api->song || !api->decode_preview || !api->close) {
        error = "the " + game.id + " song previews did not open (see logs/" + game.id + "-songs.log in the save folder)";
        close();
        return false;
    }
    api_ = api;
    return true;
}

bool SongSession::close() {
    if (!state_) return true;
    if (api_) api_->close(api_->self);
    api_ = nullptr;
    state_->setup->releaseLog();
    SDL_GL_MakeCurrent(state_->window, state_->context);
    const bool unloaded = platform::closeLibrary(state_->lib, state_->modulePath);
    state_.reset();
    return unloaded;
}

void setExtraGameArgs(const std::vector<std::string>& args) { extraGameArgs() = args; }
void setExtraDiscs(const std::vector<std::pair<std::string, std::string>>& discs) { extraDiscs() = discs; }
