// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "devaids/screenshot.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "render/canvas.h"

namespace {

// GD06_SCREENSHOT_AT's song times ("15000" or "15000,15100,...").
std::vector<double> shotTimes() {
    std::vector<double> v;
    const char* at = SDL_getenv("GD06_SCREENSHOT_AT");
    for (const char* p = at; p && *p;) {
        char* end = nullptr;
        const double t = std::strtod(p, &end);
        if (end == p) break;
        v.push_back(t);
        p = *end == ',' ? end + 1 : end;
    }
    return v;
}

}  // namespace

bool captureDebugScreenshot(Canvas& canvas, bool inSong, double songMs) {
    const char* file = SDL_getenv("GD06_SCREENSHOT");
    if (!file) return false;
    static const std::vector<double> times = shotTimes();
    static size_t next = 0;
    std::string path = file;
    if (!times.empty()) {
        if (!inSong || next >= times.size() || songMs < times[next]) return false;
        // Several times: <file>_<ms>.bmp each, quitting after the last.
        if (times.size() > 1) {
            const size_t dot = path.rfind('.');
            const std::string tag = "_" + std::to_string(long(times[next]));
            path = dot == std::string::npos ? path + tag : path.substr(0, dot) + tag + path.substr(dot);
        }
        while (next < times.size() && songMs >= times[next]) ++next;
    }
    if (SDL_Surface* shot = canvas.readPixels()) {
        if (!SDL_SaveBMP(shot, path.c_str())) SDL_Log("GD06_SCREENSHOT: cannot save %s: %s", path.c_str(), SDL_GetError());
        else SDL_Log("GD06_SCREENSHOT: saved %s at song time %.0f ms", path.c_str(), songMs);
        SDL_DestroySurface(shot);
    } else {
        SDL_Log("GD06_SCREENSHOT: cannot read the frame: %s", SDL_GetError());
    }
    return times.empty() || next >= times.size();
}

bool saveScreenshot(Canvas& canvas, const std::string& path) {
    SDL_Surface* shot = canvas.readPixels();
    if (!shot) return false;
    const bool ok = SDL_SaveBMP(shot, path.c_str());
    SDL_DestroySurface(shot);
    return ok;
}

bool captureMenuScreenshot(Canvas& canvas, double wallMs, double songMs) {
    // GD06_SHOT_EVERY=<ms> with GD06_SHOT_DIR=<dir> (development aid, #213):
    // a half-size frame every <ms> of wall time, <dir>/<wall ms>_<song ms or
    // menu>.bmp, for contact sheets of whole flows (walks); with
    // GD06_SHOT_SONG_WINDOWS=<from>:<to>[,...] (song ms) only song frames in
    // those windows, and menu frames always.
    if (const char* every = SDL_getenv("GD06_SHOT_EVERY"); every && SDL_getenv("GD06_SHOT_DIR")) {
        static double last = -1e18;
        static const double step = std::max(16.0, std::atof(every));
        static const std::vector<std::pair<double, double>> windows = [] {
            std::vector<std::pair<double, double>> w;
            for (const char* p = SDL_getenv("GD06_SHOT_SONG_WINDOWS"); p && *p;) {
                char* end = nullptr;
                const double a = std::strtod(p, &end);
                if (end == p || *end != ':') break;
                const double b = std::strtod(end + 1, &end);
                w.push_back({a, b});
                p = *end == ',' ? end + 1 : end;
                if (!*end) break;
            }
            return w;
        }();
        const bool inSong = songMs > -1e8;
        bool want = !inSong || windows.empty();
        for (const auto& [a, b] : windows) want = want || (songMs >= a && songMs <= b);
        if (wallMs - last >= step && want) {
            last = wallMs;
            if (SDL_Surface* shot = canvas.readPixels()) {
                SDL_Surface* half = SDL_ScaleSurface(shot, shot->w / 2, shot->h / 2, SDL_SCALEMODE_LINEAR);
                char name[96];
                if (inSong) std::snprintf(name, sizeof name, "/%08ld_s%ld.bmp", long(wallMs), long(songMs));
                else std::snprintf(name, sizeof name, "/%08ld_menu.bmp", long(wallMs));
                SDL_SaveBMP(half ? half : shot, (std::string(SDL_getenv("GD06_SHOT_DIR")) + name).c_str());
                if (half) SDL_DestroySurface(half);
                SDL_DestroySurface(shot);
            }
        }
    }
    const char* file = SDL_getenv("GD06_SCREENSHOT");
    if (!file) return false;
    struct Shot {
        double at;
        bool song;
        std::string tag;
    };
    static std::vector<Shot> shots = [] {
        std::vector<Shot> v;
        const char* at = SDL_getenv("GD06_SCREENSHOT_AT");
        for (const char* p = at; p && *p;) {
            const bool song = *p == 's';
            if (song) ++p;
            char* end = nullptr;
            const double t = std::strtod(p, &end);
            if (end == p) break;
            v.push_back({t, song, std::string(song ? "s" : "") + std::to_string(long(t))});
            p = *end == ',' ? end + 1 : end;
        }
        return v;
    }();
    static size_t next = 0;
    // GD06_SCREENSHOT_SONG=<n>: the song-time shots in the n-th song only (a
    // song starts when its clock comes back more than 5 s; the second song
    // of a walk, e.g. battle's sudden death).
    static const int wantSong = SDL_getenv("GD06_SCREENSHOT_SONG") ? std::atoi(SDL_getenv("GD06_SCREENSHOT_SONG")) : 0;
    static int songNo = 0;
    static double lastSongMs = -1e9;
    if (songMs > -1e8) {
        if (lastSongMs < -1e8 || songMs < lastSongMs - 5000) ++songNo;
        lastSongMs = songMs;
    }
    std::string path = file;
    if (!shots.empty()) {
        if (next >= shots.size()) return true;
        const Shot& s = shots[next];
        if (s.song && wantSong > 0 && songNo != wantSong) return false;
        if (s.song ? (songMs < -1e8 || songMs < s.at) : wallMs < s.at) return false;
        if (shots.size() > 1) {
            const size_t dot = path.rfind('.');
            path = dot == std::string::npos ? path + "_" + s.tag : path.substr(0, dot) + "_" + s.tag + path.substr(dot);
        }
        ++next;
    }
    if (saveScreenshot(canvas, path)) SDL_Log("GD06_SCREENSHOT: saved %s", path.c_str());
    else SDL_Log("GD06_SCREENSHOT: cannot save %s: %s", path.c_str(), SDL_GetError());
    return shots.empty() || next >= shots.size();
}
