// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "net/http.h"

#include <SDL3/SDL.h>

#include <vector>

namespace gd00 {

namespace {
#if !defined(__ANDROID__)
std::string curlPath() {
#if defined(_WIN32)
    const char* root = SDL_getenv("SystemRoot");
    return std::string(root && *root ? root : "C:\\Windows") + "\\System32\\curl.exe";  // Windows 10 1803+
#elif defined(__APPLE__)
    return "/usr/bin/curl";
#else
    return "curl";
#endif
}
#endif
}  // namespace

bool readFile(const std::string& path, std::string& out) {
    size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);
    if (!data) return false;
    out.assign(static_cast<const char*>(data), size);
    SDL_free(data);
    return true;
}

bool writeFileAtomic(const std::string& path, const std::string& data) {
    std::string tmp = path + ".part";
    if (!SDL_SaveFile(tmp.c_str(), data.data(), data.size())) return false;
    if (SDL_RenamePath(tmp.c_str(), path.c_str())) return true;
    SDL_RemovePath(path.c_str());  // Windows will not rename over a file on some setups
    if (SDL_RenamePath(tmp.c_str(), path.c_str())) return true;
    SDL_RemovePath(tmp.c_str());
    return false;
}

bool httpGet(const std::string& url, const std::string& tmpFile, int timeoutSec, std::atomic<bool>* cancel,
             std::string& body, std::string& error) {
#if defined(__ANDROID__)
    (void)url, (void)tmpFile, (void)timeoutSec, (void)cancel, (void)body;
    error = "no curl on Android";
    return false;
#else
    std::string maxTime = std::to_string(timeoutSec);
    std::vector<std::string> args = {curlPath(), "-fsSL", "--connect-timeout", maxTime, "--max-time", maxTime,
                                     "-A", "gd00-the-jam", "-o", tmpFile, url};
    std::vector<const char*> argv;
    for (const std::string& a : args) argv.push_back(a.c_str());
    argv.push_back(nullptr);
    SDL_RemovePath(tmpFile.c_str());
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
#ifdef _WIN32
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);  // no console flash
#endif
    SDL_Process* p = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!p) return error = "curl did not start: " + std::string(SDL_GetError()), false;
    int code = 0;
    while (!SDL_WaitProcess(p, false, &code)) {
        if (cancel && cancel->load()) {
            SDL_KillProcess(p, true);
            SDL_WaitProcess(p, true, &code);
            SDL_DestroyProcess(p);
            SDL_RemovePath(tmpFile.c_str());
            return error = "cancelled", false;
        }
        SDL_Delay(30);
    }
    SDL_DestroyProcess(p);
    // On Windows a background process reports 0: the file on disk decides.
    bool got = readFile(tmpFile, body);
    SDL_RemovePath(tmpFile.c_str());
    if (code != 0) return error = "curl failed (exit " + std::to_string(code) + ")", false;
    if (!got || body.empty()) return error = "empty response", false;
    return true;
#endif
}

}  // namespace gd00
