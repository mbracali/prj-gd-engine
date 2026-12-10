// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/stagetest.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "data/disc.h"
#include "data/json.h"
#include "data/qbkey.h"
#include "game/chart.h"
#include "game/match.h"
#include "game/song_db.h"
#include "game/tuning.h"
#include "render/band.h"
#include "render/venue_camera.h"
#include "render/venue_lights.h"
#include "render/venue_stage.h"
#include "script/globals.h"
#include "script/random.h"
#include "ui/song_screen.h"

namespace fs = std::filesystem;

namespace {

constexpr double kStepMs = 1000.0 / 60.0;  // the game's 60 Hz step (ui/song_screen.cpp)

// stage.md 4.3: the venue, its song, the five moments (song ms).
struct Case {
    const char* zone;
    const char* song;
    double moments[5];
};
const Case kCases[] = {
    {"z_Nipmuc", "dreampolice", {3539, 8689, 3627, 31426, 60000}},
    {"z_MaxsKC", "Movinout", {6395, 11525, 23796, 39241, 60000}},
    {"z_Fenway", "CompleteControl", {4756, 11345, 25710, 14255, 60000}},
    {"z_nine_lives", "NobodysFault", {5266, 11915, 8270, 30614, 60000}},
    {"z_JPPlay", "HardToHandle", {5172, 10753, 34827, 14523, 60000}},
    {"z_hof", "catscratchfever", {2819, 6510, 11009, 11594, 60000}},
};

std::string nameOf(uint32_t k) { return k ? qbkey::names().get(k) : std::string(); }

Json vec(const float* v, int n) {
    Json a = Json::array();
    for (int i = 0; i < n; ++i) a.a.push_back(Json::number(double(v[i])));
    return a;
}

const char* perfName(venue::Performance p) { return p == venue::Performance::Poor ? "poor" : p == venue::Performance::Good ? "good" : "medium"; }

// One stage tape line (stage.md 4.1) at song time `ms`, after the frame's advance.
Json tapeLine(const VenueStage& st, const ScriptRandom& gen, double ms, long frame, const std::vector<size_t>& sample) {
    Json line = Json::object();
    line.set("frame", Json::number(double(frame)));
    line.set("song_ms", Json::number(ms));
    uint32_t x = 0, a = 0, c = 0;
    gen.state(x, a, c);
    Json rng = Json::array();
    for (uint32_t w : {x, a, c}) rng.a.push_back(Json::number(double(w)));
    line.set("rng_a", rng);
    // cam
    {
        const venue::CameraDirector& cd = st.cameras();
        const venue::CameraDirector::Shot& s = cd.shot();
        const venue::CamPose p = st.camera(ms);
        Json cam = Json::object();
        cam.set("table", Json::string(nameOf(s.array)));
        cam.set("index", Json::number(s.index));
        cam.set("name", Json::string(nameOf(s.name)));
        cam.set("type", Json::string(nameOf(s.type)));
        cam.set("start_ms", Json::number(s.start));
        cam.set("len_ms", Json::number(s.end - s.start));
        cam.set("pos", vec(p.pos.data(), 3));
        cam.set("quat", vec(p.rot.data(), 4));
        cam.set("fov", Json::number(double(p.fov)));
        cam.set("lock", Json::string(nameOf(cd.lockTo())));
        cam.set("dof", Json::string(nameOf(s.dof)));
        line.set("cam", cam);
    }
    // light
    {
        const venue::LightShow& ls = st.lights();
        const venue::LightShow::Debug d = ls.debug();
        Json light = Json::object();
        light.set("mood", Json::string(nameOf(d.mood)));
        light.set("perf", Json::string(perfName(d.perf)));
        light.set("snap", Json::string(nameOf(d.snapshot)));
        light.set("remembered", Json::string(nameOf(d.remembered)));
        light.set("counter", Json::number(double(d.counter)));
        light.set("blend_s", Json::number(d.blendS));
        if (d.override) {
            const float rgb[3] = {d.overrideColor[0] * 255, d.overrideColor[1] * 255, d.overrideColor[2] * 255};
            light.set("override", vec(rgb, 3));
        } else {
            light.set("override", Json::string("off"));
        }
        std::vector<venue::LightState> all;
        ls.evaluate(ms, all);
        Json lights = Json::array();
        for (size_t i : sample) {
            if (i >= all.size()) continue;
            const venue::LightState& l = all[i];
            const float v[4] = {l.color[0] * 255, l.color[1] * 255, l.color[2] * 255, l.intensity};
            lights.a.push_back(vec(v, 4));
        }
        light.set("lights", lights);
        line.set("light", light);
    }
    // band
    if (const Band* band = st.band()) {
        Json b = Json::object();
        for (const Band::Entry& e : band->members()) {
            if (!e.model) continue;
            const band::Member& m = e.model->member;
            Json mem = Json::object();
            mem.set("profile", Json::string(m.profileName));
            mem.set("body", Json::string(nameOf(m.body)));
            mem.set("stance", Json::string(nameOf(e.anim.stance())));
            mem.set("anim", Json::string(nameOf(e.anim.bodyClip())));
            double t = 0;
            float blend = 0;
            if (e.anim.bodyState(ms, t, blend)) mem.set("anim_t", Json::number(t)), mem.set("blend", Json::number(double(blend)));
            const float root[3] = {e.root.m[3], e.root.m[7], e.root.m[11]};
            mem.set("root", vec(root, 3));
            // The four bones (stage.md 4.1: head, chest, l_hand, r_hand): the
            // skeleton's own names, the first one it has.
            Json bones = Json::object();
            const std::pair<const char*, std::vector<const char*>> want[] = {
                {"head", {"bone_head"}},
                {"chest", {"bone_chest"}},
                {"l_hand", {"bone_palm_l", "bone_hand_l", "bone_wrist_l"}},
                {"r_hand", {"bone_palm_r", "bone_hand_r", "bone_wrist_r"}}};
            for (const auto& [key, names] : want)
                for (const char* n : names) {
                    venue::Vec3 p;
                    if (band->bonePos(m.object, qbkey::key(n), p)) {
                        bones.set(key, vec(p.data(), 3));
                        break;
                    }
                }
            mem.set("bones", bones);
            b.set(nameOf(m.object), mem);
        }
        line.set("band", b);
    }
    return line;
}

// Compares `got` to `want` (stage.md 4.1: every key but frame, dt, draws);
// numbers within 1e-4 x max(1, |value|) (the 32-bit floats printed with 9
// digits; venuetest's tolerance). Keys `want` has and `got` lacks are listed
// apart (`missing`: what our tape does not produce yet).
void compare(const Json& want, const Json& got, const std::string& path, std::vector<std::string>& diffs, std::vector<std::string>& missing) {
    if (want.type == Json::Type::Object) {
        for (const auto& [k, v] : want.o) {
            if (path.empty() && (k == "frame" || k == "dt" || k == "draws" || k == "rng_b")) continue;
            const std::string p = path.empty() ? k : path + "." + k;
            if (!got.has(k)) {
                missing.push_back(p);
                continue;
            }
            compare(v, got[k], p, diffs, missing);
        }
        return;
    }
    if (want.type == Json::Type::Array) {
        if (got.type != Json::Type::Array || got.a.size() != want.a.size()) {
            diffs.push_back(path + ": " + std::to_string(want.a.size()) + " entries, ours " + std::to_string(got.a.size()));
            return;
        }
        for (size_t i = 0; i < want.a.size(); ++i) compare(want.a[i], got.a[i], path + "[" + std::to_string(i) + "]", diffs, missing);
        return;
    }
    if (want.type == Json::Type::Number) {
        const double w = want.n, g = got.num(1e300);
        if (!(std::fabs(w - g) <= 1e-4 * std::max(1.0, std::fabs(w)))) {
            char b[160];
            std::snprintf(b, sizeof b, "%s: %.9g, ours %.9g", path.c_str(), w, g);
            diffs.push_back(b);
        }
        return;
    }
    if (want.type == Json::Type::String) {
        std::string a = want.s, b = got.type == Json::Type::String ? got.s : got.dump();
        for (char& ch : a) ch = char(std::tolower(static_cast<unsigned char>(ch)));
        for (char& ch : b) ch = char(std::tolower(static_cast<unsigned char>(ch)));
        if (a != b) diffs.push_back(path + ": " + want.s + ", ours " + (got.type == Json::Type::String ? got.s : got.dump()));
    }
}

struct Ctx {
    std::unique_ptr<Disc> disc;
    Globals g;
    SongDb songs;
    Tuning tuning;
};

// Plays `cs` at `fps` and returns the tape lines at `at` (song ms, ascending).
bool play(Ctx& cx, const Case& cs, int fps, const std::vector<double>& at, std::vector<Json>& out, std::string& err) {
    const SongInfo* song = nullptr;
    auto lower = [](std::string x) {
        for (char& ch : x) ch = char(std::tolower(static_cast<unsigned char>(ch)));
        return x;
    };
    for (const SongInfo& s : cx.songs.songs())
        if (lower(s.name) == lower(cs.song)) song = &s;
    if (!song) return err = std::string("no song ") + cs.song, false;
    Chart chart;
    try {
        chart = loadChart(*cx.disc, song->name);
    } catch (const std::exception& e) {
        return err = e.what(), false;
    }
    // Generator A from its start seed (the stage tape's line 0 has the lab's words).
    ScriptRandom gen;
    venue::CameraDirector::sharedGen = &gen;
    const char* tr = SDL_getenv("GD06_STAGETEST_TRANSITION");
    const IntroTransition it = introTransition(cx.g, qbkey::key(tr ? tr : "Intro"));
    VenueStage st;
    st.setIntroCameras(it.cameras);
    if (!st.start(*cx.disc, cx.g, cs.zone, chart, qbkey::key(song->name), it.ms, nullptr, err, 0)) {
        venue::CameraDirector::sharedGen = nullptr;
        return false;
    }
    // The 360's timing (the lab's): gem and input offsets -66 (notes Round 23).
    const double gemOff = platformGemOffset(&cx.g, cx.tuning, song->gemOffset, false);
    st.setGemOffset(gemOff);
    MatchSetup ms;
    ms.mode = GameMode::Solo;
    ms.players = 1;
    ms.difficulty = {3, 3};
    ms.autoplay = {true, true};
    ms.hopoScale = song->hammerOnMeasureScale > 0 ? song->hammerOnMeasureScale : cx.tuning.defaultHammerOnMeasureScale;
    ms.useCoopTracks = song->useCoopNotetracks;
    ms.inputOffsetMs = float(cx.tuning.xenonInputOffset + song->inputOffset);
    ms.gemOffsetMs = gemOff;
    ms.random = &gen;
    const double lead = gemLeadMs(&cx.g, 3, false, 0, 0.0);
    ms.travelMs = {lead, lead};
    Match match;
    if (!match.start(chart, cx.tuning, &cx.g, ms, 0, err)) {
        venue::CameraDirector::sharedGen = nullptr;
        return false;
    }
    match.player(0).clearEvents();
    std::vector<size_t> sample = st.lights().snapshotLights(qbkey::key("poor01"), 4);
    const double t0 = -it.ms;
    const double endMs = at.empty() ? 0 : at.back();
    // The frame grid at `fps`, with each sample time a frame of its own.
    std::vector<std::pair<double, bool>> frames;
    for (long f = 0;; ++f) {
        const double t = t0 + double(f) * 1000.0 / fps;
        if (t > endMs) break;
        frames.push_back({t, false});
    }
    for (double t : at) frames.push_back({t, true});
    std::stable_sort(frames.begin(), frames.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    long n = 0, frame = 0;
    bool sp = false;
    for (const auto& [t, sampleFrame] : frames) {
        while (t0 + double(n + 1) * kStepMs <= t) {
            ++n;
            const double step = t0 + double(n) * kStepMs;
            match.frame(step, kStepMs, {});
            Player& pl = match.player(0);
            for (const PlayerEvent& ev : pl.events())
                if (ev.note >= 0 && (ev.kind == PlayerEvent::Kind::Hit || ev.kind == PlayerEvent::Kind::Miss))
                    st.playerNote(step, ev.kind == PlayerEvent::Kind::Hit,
                                  size_t(ev.note) < match.track(0).notes.size() ? uint8_t(match.track(0).notes[size_t(ev.note)].frets) : 0);
            pl.clearEvents();
            const bool on = pl.stats().starPowerActive;
            if (on && !sp) st.starPowerAnim(0, step);
            sp = on;
            st.update(step, pl.stats().health, on);
        }
        st.advance(t);
        (void)st.camera(t);
        ++frame;
        if (sampleFrame) out.push_back(tapeLine(st, gen, t, frame, sample));
    }
    venue::CameraDirector::sharedGen = nullptr;
    return out.size() == at.size() || (err = "song ended before the last moment", false);
}

// The lab tape's lines at the moments: the first line whose song_ms >= each.
std::vector<Json> labLines(const std::string& path, const double* moments) {
    std::vector<Json> out(5);
    std::ifstream in(path);
    if (!in) return {};
    std::string l;
    std::array<bool, 5> found{};
    while (std::getline(in, l)) {
        if (l.empty()) continue;
        Json j;
        try {
            j = Json::parse(l);
        } catch (const std::exception&) {
            continue;
        }
        const double t = j["song_ms"].num(-1e18);
        for (int k = 0; k < 5; ++k)
            if (!found[size_t(k)] && t >= moments[k]) out[size_t(k)] = j, found[size_t(k)] = true;
        if (std::all_of(found.begin(), found.end(), [](bool b) { return b; })) break;
    }
    return out;
}

}  // namespace

int runStageTest(const std::string& discPath) {
    Ctx cx;
    std::string error;
    cx.disc = Disc::open(discPath, error);
    if (!cx.disc) {
        std::printf("stagetest: %s\n", error.c_str());
        return 2;
    }
    cx.disc->loadNames();
    try {
        cx.g.load(*cx.disc);
    } catch (const std::exception& e) {
        std::printf("stagetest: globals: %s\n", e.what());
        return 2;
    }
    if (!cx.songs.load(cx.g) || !cx.tuning.load(cx.g)) {
        std::printf("stagetest: the song list or the tuning cannot be read\n");
        return 2;
    }
    const char* outEnv = SDL_getenv("GD06_STAGETEST_OUT");
    const fs::path outDir = outEnv ? outEnv : "stagetest";
    std::error_code ec;
    fs::create_directories(outDir, ec);
    const char* home = SDL_getenv("HOME");
    const std::string labDir = std::string(home ? home : ".") + "/.local/share/gd-engine/tapes/gd06/stage/";
    const char* only = SDL_getenv("GD06_STAGETEST_VENUE");
    int failures = 0, venues = 0, labCompared = 0;
    for (const Case& cs : kCases) {
        if (only && std::string(only) != cs.zone) continue;
        ++venues;
        const std::string base = std::string(cs.zone) + "_" + cs.song + "_bot";
        const std::vector<Json> lab = labLines(labDir + base + "_1.jsonl", cs.moments);
        // Sample times: the lab line's song_ms when there is a lab tape, else the moment itself.
        std::vector<std::pair<double, int>> times;
        for (int k = 0; k < 5; ++k) times.push_back({lab.empty() ? cs.moments[k] : lab[size_t(k)]["song_ms"].num(cs.moments[k]), k});
        std::sort(times.begin(), times.end());
        std::vector<double> at;
        for (const auto& [t, k] : times) at.push_back(t);
        std::map<int, std::vector<Json>> got;
        bool ok = true;
        for (int fps : {60, 240}) {
            std::string err;
            std::vector<Json> lines;
            if (!play(cx, cs, fps, at, lines, err)) {
                std::printf("stagetest %s %s: FAIL at %d fps: %s\n", cs.zone, cs.song, fps, err.c_str());
                ++failures, ok = false;
                break;
            }
            std::ofstream f(outDir / (base + "_" + std::to_string(fps) + ".jsonl"));
            // In moment order (M1..M5), each line tagged with its moment.
            std::vector<Json> byMoment(5);
            for (size_t i = 0; i < times.size(); ++i) byMoment[size_t(times[i].second)] = lines[i];
            for (int k = 0; k < 5; ++k) {
                byMoment[size_t(k)].set("moment", Json::string("M" + std::to_string(k + 1)));
                f << byMoment[size_t(k)].dump() << "\n";
            }
            got[fps] = byMoment;
        }
        if (!ok) continue;
        // 60 against 240 fps.
        int selfBad = 0;
        for (int k = 0; k < 5; ++k) {
            std::vector<std::string> diffs, missing;
            compare(got[60][size_t(k)], got[240][size_t(k)], "", diffs, missing);
            if (!diffs.empty()) {
                ++selfBad;
                std::printf("stagetest %s M%d (%.0f ms): 60 vs 240 fps differ: %s%s\n", cs.zone, k + 1, cs.moments[k], diffs.front().c_str(),
                            diffs.size() > 1 ? (" (+" + std::to_string(diffs.size() - 1) + " more)").c_str() : "");
            }
        }
        failures += selfBad;
        // Against the lab's tape.
        std::string labWord = "no lab tape yet";
        if (!lab.empty()) {
            ++labCompared;
            int labBad = 0;
            for (int k = 0; k < 5; ++k) {
                std::vector<std::string> diffs, missing;
                compare(lab[size_t(k)], got[60][size_t(k)], "", diffs, missing);
                if (!missing.empty())
                    std::printf("stagetest %s M%d: not in our tape yet: %s%s\n", cs.zone, k + 1, missing.front().c_str(),
                                missing.size() > 1 ? (" (+" + std::to_string(missing.size() - 1) + " more)").c_str() : "");
                if (!diffs.empty()) {
                    ++labBad;
                    std::printf("stagetest %s M%d (%.0f ms): differs from the lab: %zu values, first %s\n", cs.zone, k + 1, cs.moments[k],
                                diffs.size(), diffs.front().c_str());
                }
            }
            failures += labBad;
            labWord = std::to_string(5 - labBad) + " of 5 moments as the lab";
        }
        std::printf("stagetest %s %s: 60 vs 240 fps: %d of 5 moments agree; %s\n", cs.zone, cs.song, 5 - selfBad, labWord.c_str());
        std::fflush(stdout);
    }
    std::printf("stagetest: %d venues, %d with a lab tape, %d failures; tapes in %s\n", venues, labCompared, failures, outDir.string().c_str());
    return failures ? 1 : 0;
}
