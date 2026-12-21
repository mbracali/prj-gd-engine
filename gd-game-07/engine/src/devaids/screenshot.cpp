// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "devaids/screenshot.h"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "render/canvas.h"

namespace {

// GD07_SCREENSHOT_AT's song times ("15000" or "15000,15100,...").
std::vector<double> shotTimes() {
    std::vector<double> v;
    const char* at = SDL_getenv("GD07_SCREENSHOT_AT");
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
    const char* file = SDL_getenv("GD07_SCREENSHOT");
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
        if (!SDL_SaveBMP(shot, path.c_str())) SDL_Log("GD07_SCREENSHOT: cannot save %s: %s", path.c_str(), SDL_GetError());
        else SDL_Log("GD07_SCREENSHOT: saved %s at song time %.0f ms", path.c_str(), songMs);
        SDL_DestroySurface(shot);
    } else {
        SDL_Log("GD07_SCREENSHOT: cannot read the frame: %s", SDL_GetError());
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
    const char* file = SDL_getenv("GD07_SCREENSHOT");
    if (!file) return false;
    struct Shot {
        double at;
        bool song;
        std::string tag;
    };
    static std::vector<Shot> shots = [] {
        std::vector<Shot> v;
        const char* at = SDL_getenv("GD07_SCREENSHOT_AT");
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
    // GD07_SCREENSHOT_SONG=<n>: the song-time shots in the n-th song only (a
    // song starts when its clock comes back more than 5 s; the second song
    // of a walk, e.g. battle's sudden death).
    static const int wantSong = SDL_getenv("GD07_SCREENSHOT_SONG") ? std::atoi(SDL_getenv("GD07_SCREENSHOT_SONG")) : 0;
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
    // GD07_PRESENT_CAPTURE=<file> (development aid): this frame as the window
    // gets it too (after the display gamma and the scaling to the window),
    // tagged as the screenshot; "1": next to it, as <shot>_present.bmp.
    if (const char* pc = SDL_getenv("GD07_PRESENT_CAPTURE"); pc && *pc) {
        std::string pp = std::strcmp(pc, "1") == 0 ? "" : pc;
        const size_t dot = (pp.empty() ? path : pp).rfind('.');
        const std::string base = pp.empty() ? path : pp;
        std::string tag = pp.empty() ? "_present" : "";
        if (!pp.empty() && shots.size() > 1) tag = "_" + shots[next - 1].tag;
        pp = dot == std::string::npos ? base + tag : base.substr(0, dot) + tag + base.substr(dot);
        canvas.capturePresent(pp);
    }
    if (saveScreenshot(canvas, path)) SDL_Log("GD07_SCREENSHOT: saved %s", path.c_str());
    else SDL_Log("GD07_SCREENSHOT: cannot save %s: %s", path.c_str(), SDL_GetError());
    return shots.empty() || next >= shots.size();
}
