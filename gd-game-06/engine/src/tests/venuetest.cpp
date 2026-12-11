// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/venuetest.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "data/disc.h"
#include "data/qbkey.h"
#include "data/venue.h"
#include "game/chart.h"
#include "render/hud2d.h"
#include "render/renderer.h"
#include "render/venue_camera.h"
#include "render/venue_stage.h"
#include "script/globals.h"

namespace {

constexpr double kStepMs = 1000.0 / 60.0;  // the game's 60 Hz step (ui/song_screen.cpp)
constexpr double kLeadInMs = 3000.0;
constexpr double kCheckMs = 250.0;

// A rock meter that swings through the three performance bands (a
// function of the 60 Hz step, as the judge's own health is).
float healthAt(double stepMs) { return 1.0f + 0.95f * float(std::sin(stepMs / 1000.0 * 2 * 3.14159265358979 / 47.0)); }

struct Sample {
    double t = 0;
    venue::CamPose pose;
    std::vector<venue::LightState> lights;
};

// GD06-GA-002/004: the mean luma (0-255) of a framed performer's face/torso
// region under the venue's own lights, to confirm the band is no longer near
// black. refcaps/gd06/OBSERVATIONS.md: real front-lit performer face/torso sits
// around 150-170/255. `member` is the framed member (cameras().lookatMember()),
// `bone` its lookatbone (bone_chest if 0). Projects the chest and head / waist /
// shoulder offsets to screen, then averages the luma of the pixels in that box
// that are above a small floor (dropping the black background). Returns -1 when
// the performer is not a sizeable close-up on screen.
float framedPerformerLuma(const VenueStage& s, double t, uint32_t member, uint32_t bone, SDL_Surface* rgb, double& boxFrac) {
    boxFrac = 0;
    venue::Vec3 chest;
    if (!s.band() || !s.band()->bonePos(member, bone ? bone : qbkey::key("bone_chest"), chest)) return -1.0f;
    const venue::CamPose c = s.camera(t);
    const venue::Vec3 fwd = venue::rotate(c.rot, {0, 0, 1}), up = venue::rotate(c.rot, {0, 1, 0}), right = venue::rotate(c.rot, {-1, 0, 0});
    const int W = rgb->w, H = rgb->h;
    const float th = std::tan(c.fov * 0.5f * 3.14159265f / 180.0f), tv = th / (16.0f / 9.0f);
    auto project = [&](venue::Vec3 p, float& sx, float& sy) -> bool {
        const float d[3] = {p[0] - c.pos[0], p[1] - c.pos[1], p[2] - c.pos[2]};
        const float z = d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2];
        if (z <= 0.05f) return false;
        const float x = d[0] * right[0] + d[1] * right[1] + d[2] * right[2];
        const float y = d[0] * up[0] + d[1] * up[1] + d[2] * up[2];
        sx = ((x / z / th) * 0.5f + 0.5f) * float(W);
        sy = (0.5f - (y / z / tv) * 0.5f) * float(H);
        return true;
    };
    // The face / torso box: head ~0.45 m above the chest, waist ~0.55 m below,
    // the shoulders ~0.35 m to each side (along the camera's right).
    const venue::Vec3 pts[5] = {chest,
                                {chest[0], chest[1] + 0.45f, chest[2]},
                                {chest[0], chest[1] - 0.55f, chest[2]},
                                {chest[0] + right[0] * 0.35f, chest[1] + right[1] * 0.35f, chest[2] + right[2] * 0.35f},
                                {chest[0] - right[0] * 0.35f, chest[1] - right[1] * 0.35f, chest[2] - right[2] * 0.35f}};
    float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
    for (const venue::Vec3& p : pts) {
        float sx, sy;
        if (!project(p, sx, sy)) return -1.0f;
        minx = std::min(minx, sx), maxx = std::max(maxx, sx);
        miny = std::min(miny, sy), maxy = std::max(maxy, sy);
    }
    const int x0 = std::max(0, int(minx)), x1 = std::min(W - 1, int(maxx));
    const int y0 = std::max(0, int(miny)), y1 = std::min(H - 1, int(maxy));
    if (x1 <= x0 || y1 <= y0) return -1.0f;
    boxFrac = double(y1 - y0) / double(H);  // a close-up fills much of the frame's height
    // The lit face / torso surface: the luma of the box pixels above a small
    // floor (the black venue behind is dropped), then the mean of the brightest
    // 30% -- the lit skin / clothing the refcaps measured, calibrated to read
    // ~120-150 on the real front-lit closes (OBSERVATIONS.md's 150-170 is a
    // tighter manual crop of the same surface).
    std::vector<float> vals;
    const uint8_t* px = static_cast<const uint8_t*>(rgb->pixels);
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const uint8_t* p = px + size_t(y) * size_t(rgb->pitch) + size_t(x) * 3;
            const float luma = 0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2];
            if (luma >= 8.0f) vals.push_back(luma);
        }
    if (vals.empty()) return -1.0f;
    std::sort(vals.begin(), vals.end());
    const size_t k = size_t(double(vals.size()) * 0.70);
    double sum = 0;
    for (size_t i = k; i < vals.size(); ++i) sum += vals[i];
    return float(sum / double(vals.size() - k));
}

// Plays the stage from the lead-in to `endMs` at `fps` as the song screen
// does: the 60 Hz steps up to each frame's time, then the frame's own
// advance (more of them at 240 fps); every kCheckMs a sample.
std::vector<Sample> simulate(VenueStage& st, double endMs, int fps) {
    std::vector<Sample> out;
    const double t0 = -kLeadInMs;
    const int perCheck = int(std::lround(kCheckMs * fps / 1000.0));
    double step = t0;
    long n = 0;
    for (long f = 0;; ++f) {
        const bool check = f % perCheck == 0;
        const double t = check ? t0 + double(f / perCheck) * kCheckMs : t0 + double(f) * 1000.0 / fps;
        if (t > endMs) break;
        while (t0 + double(n + 1) * kStepMs <= t) {
            ++n;
            step = t0 + double(n) * kStepMs;
            st.update(step, healthAt(step));
        }
        st.advance(t);
        if (!check) {
            (void)st.camera(t);
            continue;
        }
        Sample s;
        s.t = t;
        s.pose = st.camera(t);
        st.lights().evaluate(t, s.lights);
        out.push_back(std::move(s));
    }
    return out;
}

bool same(const Sample& a, const Sample& b, std::string& why) {
    auto close = [](float x, float y) { return std::fabs(x - y) <= 1e-4f * std::max(1.0f, std::fabs(x)); };
    for (size_t i = 0; i < 3; ++i)
        if (!close(a.pose.pos[i], b.pose.pos[i])) return why = "camera position", false;
    for (size_t i = 0; i < 4; ++i)
        if (!close(a.pose.rot[i], b.pose.rot[i])) return why = "camera rotation", false;
    if (!close(a.pose.fov, b.pose.fov)) return why = "camera FOV", false;
    if (a.lights.size() != b.lights.size()) return why = "light count", false;
    for (size_t i = 0; i < a.lights.size(); ++i) {
        const venue::LightState &x = a.lights[i], &y = b.lights[i];
        if (!close(x.intensity, y.intensity) || !close(x.color[0], y.color[0]) || !close(x.color[1], y.color[1]) ||
            !close(x.color[2], y.color[2]) || !close(x.attenEnd, y.attenEnd))
            return why = "light " + std::to_string(i), false;
    }
    return true;
}

// Every venue of the disc: LevelZoneArray in its order, each entry's
// LevelZones.<entry>.name (6 selectable, then viewer, credits, soundcheck --
// debug only, still loaded: the credits song, the menus) [stage.md 1.1].
std::vector<std::string> discVenues(const Globals& g) {
    std::vector<std::string> out;
    const qb::Value* arr = g.find(qbkey::key("LevelZoneArray"));
    const qb::Value* zones = g.find(qbkey::key("LevelZones"));
    if (!arr || arr->type != qb::Type::Array || !arr->arr || !zones || zones->type != qb::Type::Struct || !zones->st) return out;
    for (const qb::Value& e : arr->arr->values) {
        const qb::Value* entry = g.field(*zones->st, e.key);
        const qb::Value* name = entry && entry->type == qb::Type::Struct && entry->st ? g.field(*entry->st, qbkey::key("name")) : nullptr;
        if (name && name->type == qb::Type::String && std::find(out.begin(), out.end(), name->str) == out.end()) out.push_back(name->str);
    }
    return out;
}

}  // namespace

// The HUD score bulbs at known runs (notes L-U3; co-op passes p1 + p2):
// "A" = allwaylit_1..k, "H<i>" = halflit_i, "-" = none lit.
int checkScoreBulbs() {
    struct Case {
        int run;
        const char* want;
    };
    const Case cases[] = {{0, "-"},      {1, "H1"},      {2, "A1"},     {5, "A2 H3"},   {7, "A3 H4"},
                          {9, "A4 H5"},  {10, "A5"},     {11, "H1"},    {19, "A4 H5"},  {20, "A5"},
                          {21, "H1"},    {27, "A3 H4"},  {30, "A5"},    {31, "A5"},     {57, "A5"}};
    int bad = 0;
    for (const Case& c : cases) {
        const ScoreBulbs b = scoreBulbs(c.run);
        std::string got;
        int k = 0;
        while (k < 5 && (b.all >> k) & 1) ++k;
        if (k) got = "A" + std::to_string(k);
        for (int i = 0; i < 5; ++i)
            if ((b.half >> i) & 1) got += (got.empty() ? "H" : " H") + std::to_string(i + 1);
        if (got.empty()) got = "-";
        if (got != c.want) ++bad, std::printf("venuetest: score bulbs: run %d: %s, want %s\n", c.run, got.c_str(), c.want);
    }
    std::printf("venuetest: score bulbs: %d of %zu runs as L-U3\n", int(std::size(cases)) - bad, std::size(cases));
    std::fflush(stdout);
    return bad;
}

// stage.md 2.5's lab camera records (<venue>_dreampolice_bot.jsonl: fov,
// the rows before / after the screen offset): each record's offset is read
// back from two components (sin Y = r2'.r0, sin P = r1'.r2), our
// applyScreenOffset turns the pre rows by it, and all nine row components
// must match the post rows (the lab fit: 5e-7; checked within 2e-6, as
// the offset read back carries the records' rounding). The three V1 shots
// (their first tape line, `tick`) must read back the disc's offsets to 3
// decimals. No records: skipped.
int checkScreenOffsetRecords() {
    const char* home = SDL_getenv("HOME");
    if (!home) return 0;
    const std::string dir = std::string(home) + "/.local/share/gd-engine/tapes/gd06/stage/cam/";
    struct V1Shot {
        const char* venue;
        int line;
        float x, y;
    };
    const V1Shot v1[] = {{"z_hof", 873, -1.311f, 0.275f}, {"z_JPPlay", 7728, -0.382f, -0.462f}, {"z_MaxsKC", 4263, 0.000f, -0.922f}};
    auto quatOf = [](const float r[3][3]) {
        // R's columns are the rows r0, r1, r2 (rotate(q, e_i) = r_i).
        const float m00 = r[0][0], m11 = r[1][1], m22 = r[2][2];
        auto M = [&](int i, int j) { return r[j][i]; };  // M(i, j): row i, column j
        venue::Quat q;
        const float tr = m00 + m11 + m22;
        if (tr > 0) {
            const float s = std::sqrt(tr + 1.0f) * 2;
            q = {(M(2, 1) - M(1, 2)) / s, (M(0, 2) - M(2, 0)) / s, (M(1, 0) - M(0, 1)) / s, 0.25f * s};
        } else if (m00 > m11 && m00 > m22) {
            const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2;
            q = {0.25f * s, (M(0, 1) + M(1, 0)) / s, (M(0, 2) + M(2, 0)) / s, (M(2, 1) - M(1, 2)) / s};
        } else if (m11 > m22) {
            const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2;
            q = {(M(0, 1) + M(1, 0)) / s, 0.25f * s, (M(1, 2) + M(2, 1)) / s, (M(0, 2) - M(2, 0)) / s};
        } else {
            const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2;
            q = {(M(0, 2) + M(2, 0)) / s, (M(1, 2) + M(2, 1)) / s, 0.25f * s, (M(1, 0) - M(0, 1)) / s};
        }
        return q;
    };
    auto floatsAfter = [](const std::string& l, const char* key, float* out, int n) {
        size_t at = l.find(std::string("\"") + key + "\":");
        if (at == std::string::npos) return false;
        at = l.find_first_of("-0123456789", at + std::strlen(key) + 3);
        for (int i = 0; i < n; ++i) {
            if (at == std::string::npos) return false;
            char* end = nullptr;
            out[i] = std::strtof(l.c_str() + at, &end);
            at = l.find_first_of("-0123456789", size_t(end - l.c_str()));
        }
        return true;
    };
    int bad = 0, records = 0, venues = 0;
    bool v1Found[3] = {false, false, false};  // a record of that gameplay tick reads back the disc's offset
    double worst = 0;
    for (const char* venueName : {"z_hof", "z_JPPlay", "z_MaxsKC"}) {
        std::ifstream f(dir + venueName + "_dreampolice_bot.jsonl");
        if (!f) continue;
        ++venues;
        std::string l;
        int lineNo = 0;
        while (std::getline(f, l)) {
            ++lineNo;
            float fov = 0, pre[16], post[16], applied = 1;
            if (!floatsAfter(l, "fov", &fov, 1) || !floatsAfter(l, "pre", pre, 16) || !floatsAfter(l, "post", post, 16)) continue;
            floatsAfter(l, "offset_applied", &applied, 1);
            float r[3][3], rp[3][3];
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) r[i][j] = pre[i * 4 + j], rp[i][j] = post[i * 4 + j];
            auto dot = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
            const float h = fov * 3.14159265f / 360.0f;
            const float yaw = std::asin(std::clamp(dot(rp[2], r[0]), -1.0f, 1.0f));
            const float pitch = std::asin(std::clamp(dot(rp[1], r[2]), -1.0f, 1.0f));
            const float x = applied != 0 ? yaw / h : 0, y = applied != 0 ? pitch * venue::CameraDirector::aspect / h : 0;
            // The lab's rows in our camera axes: r0 = -x, r1 = y, r2 = -z
            // (render/venue_camera.cpp applyScreenOffset, issue #196).
            float ro[3][3], rpo[3][3];
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) {
                    const float sg = i == 1 ? 1.0f : -1.0f;
                    ro[i][j] = sg * r[i][j], rpo[i][j] = sg * rp[i][j];
                }
            const venue::Quat q = venue::CameraDirector::applyScreenOffset(quatOf(ro), fov, x, y);
            double err = 0;
            for (int i = 0; i < 3; ++i) {
                venue::Vec3 e{0, 0, 0};
                e[size_t(i)] = 1;
                const venue::Vec3 row = venue::rotate(q, e);
                for (int j = 0; j < 3; ++j) err = std::max(err, double(std::fabs(row[size_t(j)] - rpo[i][j])));
            }
            ++records, worst = std::max(worst, err);
            if (err > 2e-6) {
                if (++bad <= 5) std::printf("venuetest: screenoffset %s line %d: rows differ by %.2g (fov %.1f, offset %.4f, %.4f)\n", venueName, lineNo, err, fov, x, y);
            }
            float tick = -1;
            floatsAfter(l, "tick", &tick, 1);
            for (size_t k = 0; k < std::size(v1); ++k)
                if (v1[k].venue == std::string(venueName) && int(tick) == v1[k].line && std::fabs(x - v1[k].x) <= 5e-4f &&
                    std::fabs(y - v1[k].y) <= 5e-4f)
                    v1Found[k] = true;
        }
    }
    if (!venues) {
        std::printf("venuetest: screenoffset: no lab camera records in %s (skipped)\n", dir.c_str());
        return 0;
    }
    for (size_t k = 0; k < std::size(v1); ++k)
        if (!v1Found[k]) {
            ++bad;
            std::printf("venuetest: screenoffset %s tick %d: no record reads back the disc's offset %.3f, %.3f\n", v1[k].venue, v1[k].line, v1[k].x, v1[k].y);
        }
    std::printf("venuetest: screenoffset: %d of %d lab camera records (%d venues) match stage.md 2.5 (worst %.2g)\n", records - bad, records, venues, worst);
    std::fflush(stdout);
    return bad;
}

int runVenueTest(const std::string& discPath) {
    if (checkScoreBulbs()) return 1;
    if (checkScreenOffsetRecords()) return 1;
    std::string error;
    auto disc = Disc::open(discPath, error);
    if (!disc) {
        std::printf("venuetest: %s\n", error.c_str());
        return 2;
    }
    disc->loadNames();
    Globals g;
    try {
        g.load(*disc);
    } catch (const std::exception& e) {
        std::printf("venuetest: globals: %s\n", e.what());
        return 2;
    }
    const char* songEnv = SDL_getenv("GD06_VENUETEST_SONG");
    // Aerosmith's disc has no slowride (GH3's song); dreampolice is the quickplay
    // set list's first song and carries full camera / light-show notes (73 cuts).
    const std::string song = songEnv ? songEnv : "dreampolice";
    Chart chart;
    try {
        chart = loadChart(*disc, song);
    } catch (const std::exception& e) {
        std::printf("venuetest: %s: %s\n", song.c_str(), e.what());
        return 2;
    }
    double songEnd = 0;
    for (const ChartEvent& e : chart.cameras) songEnd = std::max(songEnd, double(e.time + e.length));
    for (const ChartEvent& e : chart.lightshow) songEnd = std::max(songEnd, double(e.time + e.length));
    songEnd += 2000.0;
    const int frames = SDL_getenv("GD06_VENUETEST_FRAMES") ? std::max(1, std::atoi(SDL_getenv("GD06_VENUETEST_FRAMES"))) : 240;
    const double drawAt = SDL_getenv("GD06_VENUETEST_AT") ? std::atof(SDL_getenv("GD06_VENUETEST_AT")) : 15000.0;
    const char* shots = SDL_getenv("GD06_VENUETEST_SHOTS");

    std::vector<std::string> zones;
    if (const char* z = SDL_getenv("GD06_VENUE")) zones.push_back(z);
    else zones = discVenues(g);
    if (zones.empty()) zones = venue::venueZones(g);

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("venuetest: cannot start video: %s\n", SDL_GetError());
        return 2;
    }
    SDL_Window* window = SDL_CreateWindow("gd06 venue test", 1280, 720, gfx::prepareWindow() | SDL_WINDOW_HIDDEN);
    gfx::Renderer renderer;
    if (!window || !renderer.init(window, error)) {
        std::printf("venuetest: no renderer: %s\n", window ? error.c_str() : SDL_GetError());
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
        return 2;
    }
    const uint32_t songKey = qbkey::key(song);
    int failures = 0;
    std::printf("venuetest: %s, %zu venues, %d frames at 60 and at 240 fps from %.0f ms\n", song.c_str(), zones.size(), frames, drawAt);
    // The most of the band's lit texels allowed to be acne-prone (GD06-119).
    constexpr double kAcneMaxPct = 10.0;
    std::vector<std::pair<std::string, int>> perVenue;  // each venue's failures (card 4: pass/fail per venue)
    std::vector<std::string> skipped;                   // debug-only zones without a scene
    for (const std::string& zone : zones) {
        const int failuresBefore = failures;
        struct Verdict {
            const std::string& zone;
            const int& failures;
            int before;
            std::vector<std::pair<std::string, int>>& out;
            const std::vector<std::string>& skip;
            ~Verdict() {
                if (std::find(skip.begin(), skip.end(), zone) != skip.end()) return;
                const int n = failures - before;
                out.emplace_back(zone, n);
                if (n) std::printf("venuetest %s: FAIL (%d)\n", zone.c_str(), n);
                else std::printf("venuetest %s: PASS (60 and 240 fps)\n", zone.c_str());
            }
        } verdict{zone, failures, failuresBefore, perVenue, skipped};
        auto fail = [&](const std::string& why) {
            std::printf("venuetest %s: FAIL %s\n", zone.c_str(), why.c_str());
            ++failures;
        };
        // 1. The whole song without drawing, at 60 and at 240 fps.
        VenueStage a, b;
        if (!a.start(*disc, g, zone, chart, songKey, kLeadInMs, nullptr, error) ||
            !b.start(*disc, g, zone, chart, songKey, kLeadInMs, nullptr, error)) {
            // z_viewer (debug only, stage.md 1.1: no menu offers it, a new save
            // never unlocks it): its zone pak carries no scene on the disc.
            const std::vector<std::string> playable = venue::venueZones(g);
            if (error.find("no scene") != std::string::npos && std::find(playable.begin(), playable.end(), zone) == playable.end()) {
                std::printf("venuetest %s: not drawable: %s (a debug-only zone)\n", zone.c_str(), error.c_str());
                skipped.push_back(zone);
                continue;
            }
            fail(error);
            continue;
        }
        const std::vector<Sample> sa = simulate(a, songEnd, 60), sb = simulate(b, songEnd, 240);
        size_t agree = 0;
        std::string why;
        if (sa.size() != sb.size()) fail("sample counts differ");
        for (size_t i = 0; i < std::min(sa.size(), sb.size()); ++i) {
            if (sa[i].t != sb[i].t || !same(sa[i], sb[i], why)) {
                fail("at " + std::to_string(int(sa[i].t)) + " ms: " + why + " differs between 60 and 240 fps");
                break;
            }
            ++agree;
        }
        const auto& ha = a.cameras().history();
        if (SDL_getenv("GD06_VENUETEST_LOG"))
            for (const auto& h : ha)
                std::printf("  cut %8.0f..%8.0f %s[%d] %s %s %s\n", h.start, h.end, qbkey::names().get(h.array).c_str(), h.index,
                            qbkey::names().get(h.name).c_str(), qbkey::names().get(h.type).c_str(), qbkey::names().get(h.script).c_str());
        const auto& hb = b.cameras().history();
        bool cutsSame = ha.size() == hb.size();
        for (size_t i = 0; cutsSame && i < ha.size(); ++i)
            cutsSame = ha[i].start == hb[i].start && ha[i].array == hb[i].array && ha[i].index == hb[i].index;
        if (!cutsSame) fail("the camera cuts differ between 60 and 240 fps");
        size_t shotsFound = 0;
        for (const auto& s : ha) shotsFound += s.array != 0;
        if (shotsFound * 2 < ha.size()) fail("most cuts found no camera array");

        // 2. Drawn: `frames` frames at each rate from drawAt.
        VenueStage d;
        if (!d.start(*disc, g, zone, chart, songKey, kLeadInMs, &renderer.device(), error)) {
            fail(error);
            continue;
        }
        size_t drawsMin = ~size_t(0), drawsMax = 0;
        long drawn = 0;
        int shadowLight = -1;
        bool shadowMoved = false;
        long shadowFrames = 0, bothCascades = 0;  // frames with a shadow light; of them, both cascades drawn
        VenueStage::acneProbe = true, VenueStage::acne = {0, 0, 0};  // the band's self-shadowing (GD06-119)
        for (int fps : {60, 240}) {
            VenueStage& st = d;
            double step = -kLeadInMs;
            for (int f = 0; f < frames; ++f) {
                const double t = drawAt + double(f) * 1000.0 / fps;
                while (step + kStepMs <= t) {
                    step += kStepMs;
                    st.update(step, healthAt(step));
                }
                st.advance(t);
                const float black[4] = {0, 0, 0, 1};
                renderer.beginFrame(black);
                st.draw(t);
                renderer.endFrame();
                drawsMin = std::min(drawsMin, st.view()->stats().drawsLastFrame);
                drawsMax = std::max(drawsMax, st.view()->stats().drawsLastFrame);
                ++drawn;
                // The dynamic shadow keeps one light (GD06-103: it followed the light show).
                if (st.shadowLight() >= 0) {
                    if (shadowLight >= 0 && st.shadowLight() != shadowLight) shadowMoved = true;
                    shadowLight = st.shadowLight();
                    // GH3's two cascades (GD06-106): the band in both maps.
                    ++shadowFrames;
                    if (st.shadowCascadeDraws()[0] > 0 && st.shadowCascadeDraws()[1] > 0) ++bothCascades;
                }
            }
            // The 240 fps pass replays the same window: restart the stage.
            if (fps == 60 && !d.start(*disc, g, zone, chart, songKey, kLeadInMs, &renderer.device(), error)) {
                fail(error);
                break;
            }
        }
        if (drawsMin == 0) fail("a frame drew nothing");
        if (shadowMoved) fail("the dynamic shadow changed its light between frames");
        if (d.band() && d.band()->view() && !SDL_getenv("GD06_NO_SHADOWS") && shadowFrames > 0 && bothCascades != shadowFrames)
            fail("the dynamic shadow drew " + std::to_string(bothCascades) + " of " + std::to_string(shadowFrames) +
                 " frames into both cascades");
        VenueStage::acneProbe = false;
        if (const VenueStage::Acne a = VenueStage::acne; a.area > 0) {
            // GD06-119: the band's lit surfaces whose depth changes more than
            // their caster's bias within a texel shadow themselves in stripes.
            // GH3's double_sided bias keeps it to the surfaces almost edge-on
            // to the light; the single_sided 64 x 2^-24 applied to every
            // caster before striped most of them.
            const double now = 100.0 * a.prone / a.area, old = 100.0 * a.proneOld / a.area;
            std::printf("venuetest %s: band shadow acne-prone %.1f %% of its lit texels (%.1f %% with the single-sided bias)\n", zone.c_str(), now, old);
            if (now > kAcneMaxPct) fail("the band shadows itself in stripes: " + std::to_string(now) + " % acne-prone");
        }

        // 3. Screenshots: the middle of the first shots after the intro.
        int saved = 0;
        if (shots) {
            VenueStage s;
            if (s.start(*disc, g, zone, chart, songKey, kLeadInMs, &renderer.device(), error)) {
                double step = -kLeadInMs;
                std::vector<double> times;
                // GD06_VENUETEST_SEQ=<ms>,<count>[,<step ms>]: consecutive frames instead
                // (16.67 ms apart by default), to catch flicker.
                if (const char* seq = SDL_getenv("GD06_VENUETEST_SEQ")) {
                    double from = 0, step = 1000.0 / 60.0;
                    int count = 0;
                    if (std::sscanf(seq, "%lf,%d,%lf", &from, &count, &step) >= 2)
                        for (int i = 0; i < count && i < 600; ++i) times.push_back(from + step * i);
                } else {
                    for (const auto& h : ha)
                        if (h.start >= -kLeadInMs && times.size() < 8) times.push_back(std::min(h.end, h.start + 6000.0) * 0.5 + h.start * 0.5);
                }
                for (double t : times) {
                    while (step + kStepMs <= t) {
                        step += kStepMs;
                        s.update(step, healthAt(step));
                    }
                    if (SDL_getenv("GD06_VENUETEST_SEQ")) s.advance(t);  // as a played frame
                    const float black[4] = {0, 0, 0, 1};
                    renderer.beginFrame(black);
                    s.draw(t);
                    SDL_Surface* px = renderer.readPixels();
                    renderer.endFrame();
                    if (!px) continue;
                    char name[512];
                    std::snprintf(name, sizeof name, "%s/%s_%06d.bmp", shots, zone.c_str(), int(t));
                    if (SDL_SaveBMP(px, name)) ++saved;
                    SDL_DestroySurface(px);
                }
            }
        }
        // GD06-GA-002/004: the band's face/torso luma under venue lights, at the
        // director's close single-performer cuts, vs the real game's ~150-170/255.
        if (SDL_getenv("GD06_VENUETEST_LUMA")) {
            VenueStage s;
            if (s.start(*disc, g, zone, chart, songKey, kLeadInMs, &renderer.device(), error)) {
                struct Acc {
                    double sum = 0, lo = 1e9, hi = -1e9;
                    int n = 0;
                };
                Acc perMember[2];  // 0 guitarist, 1 vocalist
                const uint32_t who[2] = {qbkey::key("guitarist"), qbkey::key("vocalist")};
                double step = -kLeadInMs;
                int shotsSeen = 0;
                for (const auto& h : ha) {
                    if (h.start < -kLeadInMs) continue;
                    const double t = std::min(h.end, h.start + 6000.0) * 0.5 + h.start * 0.5;
                    if (t <= step) continue;
                    while (step + kStepMs <= t) {
                        step += kStepMs;
                        s.update(step, healthAt(step));
                    }
                    s.advance(t);
                    // The member this shot frames (the director's lookat at t).
                    const uint32_t member = s.cameras().lookatMember(), bone = s.cameras().lookatBone();
                    const int idx = member == who[0] ? 0 : member == who[1] ? 1 : -1;
                    if (idx < 0) continue;
                    const float black[4] = {0, 0, 0, 1};
                    renderer.beginFrame(black);
                    s.draw(t);
                    SDL_Surface* px = renderer.readPixels();
                    renderer.endFrame();
                    if (!px) continue;
                    SDL_Surface* rgb = SDL_ConvertSurface(px, SDL_PIXELFORMAT_RGB24);
                    SDL_DestroySurface(px);
                    if (!rgb) continue;
                    double boxFrac = 0;
                    const float luma = framedPerformerLuma(s, t, member, bone, rgb, boxFrac);
                    SDL_DestroySurface(rgb);
                    // Only sizeable close-ups (the performer fills much of the frame),
                    // matching the ground-truth face/torso close-up measurement.
                    if (luma < 0 || boxFrac < 0.33) continue;
                    ++shotsSeen;
                    Acc& a = perMember[idx];
                    a.sum += luma, a.n += 1;
                    a.lo = std::min(a.lo, double(luma)), a.hi = std::max(a.hi, double(luma));
                    if (SDL_getenv("GD06_VENUETEST_LOG"))
                        std::printf("  luma %s cut %.0f ms %s: face/torso %.1f (box %.0f%% of height)\n", zone.c_str(), t,
                                    qbkey::names().get(member).c_str(), luma, boxFrac * 100.0);
                }
                for (int i = 0; i < 2; ++i)
                    if (perMember[i].n)
                        std::printf("venuetest %s: %s lit face/torso luma mean %.1f (%.1f..%.1f over %d close-ups) [real front-lit ~120-150]\n",
                                    zone.c_str(), i == 0 ? "guitarist" : "singer", perMember[i].sum / perMember[i].n, perMember[i].lo,
                                    perMember[i].hi, perMember[i].n);
                if (!shotsSeen) std::printf("venuetest %s: no single-performer close-ups to measure\n", zone.c_str());
            }
        }
        const VenueView::Stats& vs = d.view()->stats();
        const std::string shotText = shots ? ", " + std::to_string(saved) + " screenshots" : std::string();
        std::printf("venuetest %s: %zu meshes, %zu triangles, %zu textures (%zu missing), %zu lights; %zu cuts, %d snapshot changes; "
                    "60/240 fps: %zu checkpoints identical; %ld frames drawn (%zu..%zu draws); %zu bloom-filter meshes%s\n",
                    zone.c_str(), vs.meshes, vs.triangles, vs.textures, vs.missingTextures, d.venue().lights.size(), ha.size(),
                    a.lights().snapshotChanges(), agree, drawn, drawsMin, drawsMax, vs.bloomMeshes,
                    shotText.c_str());
    }
    renderer.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    {
        std::string list;
        int passed = 0;
        for (const auto& [z, n] : perVenue) {
            list += (list.empty() ? "" : ", ") + z + (n ? " FAIL" : " pass");
            passed += n == 0;
        }
        for (const std::string& z : skipped) list += (list.empty() ? "" : ", ") + z + " not drawable (no scene)";
        std::printf("venuetest: %d of %zu venues pass at 60 and 240 fps: %s\n", passed, perVenue.size(), list.c_str());
    }
    if (failures) {
        std::printf("venuetest: %d failures\n", failures);
        return 1;
    }
    std::printf("venuetest: all %zu venues drawn; cameras and lights frame-rate independent\n", zones.size());
    return 0;
}
