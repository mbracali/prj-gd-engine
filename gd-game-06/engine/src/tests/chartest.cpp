// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/chartest.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "data/band.h"
#include "data/disc.h"
#include "data/pak.h"
#include "data/qb.h"
#include "data/qbkey.h"
#include "data/venue.h"
#include "game/chart.h"
#include "render/band.h"
#include "render/band_anim.h"
#include "render/band_view.h"
#include "render/renderer.h"
#include "render/venue_stage.h"
#include "script/globals.h"

namespace {

constexpr uint32_t K(const char* s) { return qbkey::key(s); }
constexpr double kStepMs = 1000.0 / 60.0;
constexpr double kLeadInMs = 3000.0;
constexpr double kCheckMs = 250.0;

float healthAt(double stepMs) { return 1.0f + 0.95f * float(std::sin(stepMs / 1000.0 * 2 * 3.14159265358979 / 47.0)); }

bool finite(const bandanim::Mat34& m) {
    for (float v : m.m)
        if (!std::isfinite(v)) return false;
    return true;
}

std::string nameOf(uint32_t k) { return qbkey::names().get(k); }

std::string label(const band::Member& m) {
    std::string s = m.profileName + " " + nameOf(m.body);
    if (m.instrument) s += " + " + nameOf(m.instrument);
    return s;
}

// The bind pose's world matrices times the inverse binds: the identity [C data: docs/formats.md].
float bindError(const bandanim::Rig& rig) {
    std::vector<bandanim::Mat34> world(rig.size());
    float worst = 0;
    for (size_t b = 0; b < rig.size(); ++b) {
        const bandanim::Mat34 l = bandanim::matOf(rig.bind[b]);
        world[b] = rig.parent[b] >= 0 ? bandanim::mmul(world[size_t(rig.parent[b])], l) : l;
        const bandanim::Mat34 id = bandanim::mmul(world[b], rig.invBind[b]);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 4; ++j) worst = std::max(worst, std::fabs(id.m[i * 4 + j] - (i == j ? 1.0f : 0.0f)));
    }
    return worst;
}

// Skins every vertex of `m` with `skin`: false on a NaN; the bounds.
bool skinBounds(const band::Model& m, const std::vector<bandanim::Mat34>& skin, float lo[3], float hi[3]) {
    for (int i = 0; i < 3; ++i) lo[i] = 1e30f, hi[i] = -1e30f;
    for (const band::Part& p : m.parts)
        for (const scene::Mesh& mesh : p.scene.meshes)
            for (size_t k = 0; k < mesh.positions.size(); ++k) {
                bandanim::Vec out{};
                const auto& bi = mesh.blendIndices[k];
                const auto& bw = mesh.blendWeights[k];
                for (int j = 0; j < 3; ++j) {
                    if (bw[size_t(j)] <= 0 || bi[size_t(j)] >= skin.size()) continue;
                    const bandanim::Vec v = bandanim::xform(skin[bi[size_t(j)]], {mesh.positions[k][0], mesh.positions[k][1], mesh.positions[k][2]});
                    out.x += v.x * bw[size_t(j)], out.y += v.y * bw[size_t(j)], out.z += v.z * bw[size_t(j)];
                }
                const float c[3] = {out.x, out.y, out.z};
                for (int i = 0; i < 3; ++i) {
                    if (!std::isfinite(c[i])) return false;
                    lo[i] = std::min(lo[i], c[i]), hi[i] = std::max(hi[i], c[i]);
                }
            }
    return true;
}

// A grid of screenshots (6 x 2 cells of 320 x 360, the middle of each frame).
struct Grid {
    Grid(std::string d, std::string p) : dir(std::move(d)), prefix(std::move(p)) {}
    Grid(const Grid&) = delete;
    Grid& operator=(const Grid&) = delete;
    std::string dir, prefix;
    SDL_Surface* surf = nullptr;
    int cells = 0, files = 0;
    std::string legend;
    void add(SDL_Surface* frame, const std::string& name) {
        if (dir.empty() || !frame) return;
        if (!surf) surf = SDL_CreateSurface(1920, 720, SDL_PIXELFORMAT_ARGB8888);
        if (!surf) return;
        const int cw = 320, ch = 360;
        SDL_Rect src{frame->w / 4, 0, frame->w / 2, frame->h};
        SDL_Rect dst{(cells % 6) * cw, (cells / 6) * ch, cw, ch};
        SDL_BlitSurfaceScaled(frame, &src, surf, &dst, SDL_SCALEMODE_LINEAR);
        legend += "  " + std::to_string(cells) + ": " + name + "\n";
        if (++cells == 12) flush();
    }
    void flush() {
        if (!surf || !cells) return;
        char path[600];
        std::snprintf(path, sizeof path, "%s/%s_%02d.bmp", dir.c_str(), prefix.c_str(), files++);
        SDL_SaveBMP(surf, path);
        std::printf("chartest grid %s:\n%s", path, legend.c_str());
        legend.clear();
        SDL_FillSurfaceRect(surf, nullptr, 0);
        cells = 0;
    }
    ~Grid() {
        flush();
        if (surf) SDL_DestroySurface(surf);
    }
};

// One frame of a lone model through a camera 3.4 m in front of it (it faces +z).
SDL_Surface* portrait(gfx::Renderer& r, const band::Model& model, const std::vector<bandanim::Mat34>& skin, float height) {
    BandView view;
    std::string err;
    const int id = view.add(r.device(), model, err);
    if (id < 0) return nullptr;
    venue::Venue empty;
    venue::LightShow show;
    std::vector<venue::LightState> none;
    BandView::Instance in;
    in.member = id;
    in.skin = &skin;
    venue::CamPose cam;
    const float h = std::max(0.6f, height);
    cam.pos = {0, h * 0.5f, 2.2f * h + 0.6f};
    cam.rot = {0, 1, 0, 0};  // looking down -z
    cam.fov = 40;
    if (const char* z = SDL_getenv("GD06_CHARTEST_ZOOM")) {  // development aid: a closer look at the hands
        cam.fov = 40.0f / std::max(1.0f, float(std::atof(z)));
        cam.pos[1] = h * 0.62f;
        if (const char* yaw = SDL_getenv("GD06_CHARTEST_YAW")) {
            const float a = float(std::atof(yaw)) * 3.14159265f / 180.0f, d = 2.2f * h + 0.6f;
            cam.pos[0] = d * std::sin(a), cam.pos[2] = d * std::cos(a);
            cam.rot = {0, std::cos(a * 0.5f), 0, -std::sin(a * 0.5f)};
        }
        // GD06_CHARTEST_X / _Y: the camera moved sideways / up (metres), e.g. onto the fret hand.
        if (const char* x = SDL_getenv("GD06_CHARTEST_X")) cam.pos[0] += float(std::atof(x));
        if (const char* y = SDL_getenv("GD06_CHARTEST_Y")) cam.pos[1] += float(std::atof(y));
    }
    const float grey[4] = {0.18f, 0.18f, 0.2f, 1};
    r.beginFrame(grey);
    view.draw(cam, {in}, empty, none, show);
    SDL_Surface* px = r.readPixels();
    r.endFrame();
    view.shutdown();
    return px;
}

struct BodyResult {
    bool ok = true;
    std::string why;
};

// Guitarist / bassist bodies whose handle_star_power anim (play_special_anim
// Stance_A Starpower) played, and those without one (GD06-097).
int g_stanceTrees = 0;
std::vector<std::string> g_stanceTreeBad;
int g_spAnims = 0;
std::vector<std::string> g_spMissing;

// Loads, checks, animates (and draws) one member.
BodyResult testMember(const Disc& disc, const Globals& g, band::Library& lib, const Chart& chart, const band::Member& m, int frames,
                      gfx::Renderer* r, Grid* grid, int& missingTex, int& missingClips, size_t& verts,
                      const std::vector<const qb::Struct*>* performance = nullptr, double t0 = 20000.0) {
    BodyResult res;
    std::string err;
    auto model = band::loadModel(disc, g, lib, m, chart.song, err);
    if (!model) return {false, err};
    const size_t bones = model->skeleton->bones.size();
    for (const band::Part& p : model->parts) {
        for (const scene::Mesh& mesh : p.scene.meshes) {
            verts += mesh.positions.size();
            if (mesh.blendIndices.size() != mesh.positions.size()) return {false, p.pak + ": a mesh without bone indices"};
            for (size_t k = 0; k < mesh.positions.size(); ++k)
                for (int j = 0; j < 3; ++j)
                    if (mesh.blendWeights[k][size_t(j)] > 0 && mesh.blendIndices[k][size_t(j)] >= bones)
                        return {false, p.pak + ": bone " + std::to_string(mesh.blendIndices[k][size_t(j)]) + " is not in the skeleton (" +
                                           std::to_string(bones) + " bones)"};
        }
        for (const scene::Material& mat : p.scene.materials)
            for (uint32_t t : mat.textures)
                if (!model->textures.count(t)) {
                    ++missingTex;
                    if (std::getenv("GD06_CHARTEST_VERBOSE"))
                        std::printf("  %s: material %08x texture %s missing\n", label(m).c_str(), mat.key, nameOf(t).c_str());
                }
    }
    bandanim::Animator a;
    bandanim::Animator::Setup s;
    s.model = model.get();
    s.g = &g;
    s.chart = &chart;
    s.seed = m.body ^ m.instrument;
    s.startMs = -kLeadInMs;
    if (performance) s.performance = *performance;
    if (!a.init(s, err)) return {false, err};
    const float be = bindError(a.rig());
    if (be > 1e-3f) return {false, "bind pose x inverse bind is off by " + std::to_string(be)};
    std::vector<bandanim::Mat34> world, skin;
    float lo[3], hi[3];
    // The accessory bones as the band gets them (render/band_ragdoll.h), so
    // the portraits show the hair / chains hanging after `frames` steps.
    static std::shared_ptr<const Pak> globalPak;
    std::unique_ptr<AccessorySim> acc = Band::accessorySim(disc, g, m, a.rig(), globalPak);
    for (int f = 0; f < frames; ++f) {
        const double t = t0 + double(f) * kStepMs;
        a.advance(t);
        a.evaluate(t, world, skin);
        if (acc) {
            acc->apply(t, world, [&a](double ts, std::vector<bandanim::Mat34>& w) {
                std::vector<bandanim::Mat34> sk;
                a.evaluate(ts, w, sk);
            }, {0, -9.8f, 0});
            for (size_t b = 0; b < world.size() && b < a.rig().invBind.size(); ++b) skin[b] = bandanim::mmul(world[b], a.rig().invBind[b]);
        }
        for (const auto& mt : skin)
            if (!finite(mt)) return {false, "a NaN in the skinning matrices at " + std::to_string(int(t)) + " ms"};
        if (f % 30 == 0 && !skinBounds(*model, skin, lo, hi)) return {false, "a NaN in the skinned vertices"};
    }
    // The accessories sampled every millisecond for 0.5 s (frames that fall
    // anywhere between the 60 Hz steps): no 1 ms move may be far over the
    // mean, else they hold a step then jump (the stutter of GD06-104).
    if (acc) {
        const double t1 = t0 + double(frames) * kStepMs;
        std::vector<bandanim::Vec> prev;
        double sum = 0, worst = 0;
        int n = 0;
        for (int ms = 0; ms <= 500; ++ms) {
            const double t = t1 + ms;
            a.advance(t);
            a.evaluate(t, world, skin);
            acc->apply(t, world, [&a](double ts, std::vector<bandanim::Mat34>& w) {
                std::vector<bandanim::Mat34> sk;
                a.evaluate(ts, w, sk);
            }, {0, -9.8f, 0});
            std::vector<bandanim::Vec> cur;
            for (size_t b = 0; b < world.size(); ++b)
                if (acc->isDynamic(int(b))) cur.push_back(bandanim::xform(world[b], {0.1f, 0, 0}));
            if (!prev.empty())
                for (size_t i = 0; i < cur.size(); ++i) {
                    const float dx = cur[i].x - prev[i].x, dy = cur[i].y - prev[i].y, dz = cur[i].z - prev[i].z;
                    const double d = std::sqrt(double(dx * dx + dy * dy + dz * dz));
                    sum += d, worst = std::max(worst, d), ++n;
                }
            prev = std::move(cur);
        }
        const double mean = n ? sum / n : 0;
        if (std::getenv("GD06_CHARTEST_VERBOSE")) std::printf("  %s: accessories per ms: mean %.5f m, worst %.5f m\n", label(m).c_str(), mean, worst);
        // [I] 12x the mean: a held 60 Hz step gives ~17x and more at the step times
        // (21..66x before GD06-104), the interpolated steps 3..10x.
        if (mean > 1e-5 && worst > 12.0 * mean)
            return {false, "the accessories jump between frames (worst 1 ms move " + std::to_string(worst / mean) + "x the mean)"};
    }
    if (!skinBounds(*model, skin, lo, hi)) return {false, "a NaN in the skinned vertices"};
    const float height = hi[1] - lo[1];
    if (a.stats().bodyAnims == 0) res = {false, "no body animation played"};
    // handle_star_power: play_special_anim stance = Stance_A Anim = Starpower
    // on the player's member, the same for every character: each playable
    // body's anim set has the clip (the band's own bassist plays no Star
    // Power; the debug_only BoneMan bodies have none) [C script]. Only where
    // the anim set names it: BradW_animations and TomH_animations have no
    // Stance_A.Starpower, so hero_play_tempo_anim_cfunc finds nothing and
    // play_special_anim goes back to guitarist_idle [C data, C script play_special_anim].
    const qb::Value* debugOnly = m.profile ? m.profile->find(K("debug_only")) : nullptr;
    auto hasStarpower = [&g, &m] {
        const qb::Value* set = m.profile ? m.profile->find(K("anim_set")) : nullptr;
        const qb::Value* sv = set ? g.find(set->key) : nullptr;
        const qb::Value* stance = sv && sv->type == qb::Type::Struct && sv->st ? sv->st->find(K("Stance_A")) : nullptr;
        return stance && stance->type == qb::Type::Struct && stance->st && stance->st->find(K("Starpower"));
    };
    if (m.role == band::Role::Guitarist && !(debugOnly && debugOnly->number() == 1) && hasStarpower()) {
        const int before = a.stats().bodyAnims;
        a.playSpecial(K("Stance_A"), K("Starpower"), t0 + double(frames) * kStepMs, 0.0f, 0);
        if (a.stats().bodyAnims > before) ++g_spAnims;
        else g_spMissing.push_back(label(m));
    }
    // C10-03 (stage.md R3-1): the female singer's Stance_A -> Stance_B transition is a
    // tree (<performance>.<tempo>); Band_ChangeStance waits for the end of the idle, then the
    // transition clip must play (a clip whose name has "Trans").
    if (m.role == band::Role::Vocalist) {
        const qb::Value* set = m.profile ? m.profile->find(K("anim_set")) : nullptr;
        if (set && set->key == K("singer_female_animations")) {
            bandanim::Animator b;
            bandanim::Animator::Setup bs = s;
            bs.stance = K("Stance_A");
            bs.performance.clear();  // only the stance change below
            bs.startMs = t0;
            std::string e2;
            bool played = false;
            if (b.init(bs, e2)) {
                b.changeStance(K("Stance_B"), false, t0);
                for (double t = t0; t < t0 + 60000 && !played; t += kStepMs) {
                    b.advance(t);
                    if (b.bodyClip() && nameOf(b.bodyClip()).find("Trans") != std::string::npos) played = true;
                }
            }
            if (played) ++g_stanceTrees;
            else g_stanceTreeBad.push_back(label(m));
        }
    }
    // A body stands between 0.4 and 3.5 m tall (Lou's wings, the drum kit) [I].
    if (!(height > 0.4f && height < 3.5f)) res = {false, "skinned height " + std::to_string(height) + " m"};
    missingClips += int(a.missing().size());
    if (std::getenv("GD06_CHARTEST_VERBOSE"))
        for (uint32_t k : a.missing()) std::printf("  %s: clip %s missing\n", label(m).c_str(), nameOf(k).c_str());
    if (r && grid) {
        if (SDL_Surface* px = portrait(*r, *model, skin, hi[1])) {
            grid->add(px, label(m) + (res.ok ? "" : "  [FAIL " + res.why + "]"));
            SDL_DestroySurface(px);
        }
    }
    return res;
}

// The band's bone positions (world) at the stage's last evaluate, for comparisons.
std::vector<float> bandPose(VenueStage& st, double t) {
    std::vector<float> out;
    Band* b = st.band();
    if (!b) return out;
    b->evaluate(t);
    for (const Band::Entry& e : b->members()) {
        for (const auto& m : e.world) {
            const bandanim::Vec p = bandanim::xform(e.root, {m.m[3], m.m[7], m.m[11]});
            out.push_back(p.x), out.push_back(p.y), out.push_back(p.z);
        }
    }
    return out;
}

struct Sample {
    double t = 0;
    std::vector<float> pose;
    venue::CamPose cam;
};

// The stage played from the lead-in to `endMs` at `fps` (as ui/song_screen.cpp does), sampled every kCheckMs.
// Shots the original frames with their member off screen (stage.md 2.5:
// z_hof STAGE_High01's screenoffset -1.311 at FOV 37 turns the chest 24.3
// degrees off centre, half the FOV being 18.5; lab-confirmed): their
// checkpoints must be off screen, counted apart.
bool expectedOffScreen(const std::string& zone, const std::string& shot) { return zone == "z_hof" && shot == "STAGE_High01"; }

std::vector<Sample> simulate(VenueStage& st, double endMs, int fps, int& offScreen, int& framed, std::string& offWhat,
                             const std::string& zone, int& expectedOff, int& expectedOn) {
    std::vector<Sample> out;
    const double t0 = -kLeadInMs;
    const int perCheck = int(std::lround(kCheckMs * fps / 1000.0));
    long n = 0;
    for (long f = 0;; ++f) {
        const bool check = f % perCheck == 0;
        const double t = check ? t0 + double(f / perCheck) * kCheckMs : t0 + double(f) * 1000.0 / fps;
        if (t > endMs) break;
        while (t0 + double(n + 1) * kStepMs <= t) {
            ++n;
            const double step = t0 + double(n) * kStepMs;
            st.update(step, healthAt(step));
        }
        st.advance(t);
        if (!check) continue;
        Sample s;
        s.t = t;
        s.cam = st.camera(t);
        s.pose = bandPose(st, t);
        // The member the shot frames must be on screen.
        const uint32_t who = st.cameras().lookatMember(), bone = st.cameras().lookatBone();
        if (who && t >= 0 && st.band()) {
            ++framed;
            venue::Vec3 p;
            bool on = st.band()->bonePos(who, bone ? bone : K("bone_chest"), p);
            if (on) {
                const venue::CamPose& c = s.cam;
                const venue::Vec3 fwd = venue::rotate(c.rot, {0, 0, 1}), up = venue::rotate(c.rot, {0, 1, 0}),
                                  right = venue::rotate(c.rot, {-1, 0, 0});
                const float d[3] = {p[0] - c.pos[0], p[1] - c.pos[1], p[2] - c.pos[2]};
                const float z = d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2];
                const float x = d[0] * right[0] + d[1] * right[1] + d[2] * right[2];
                const float y = d[0] * up[0] + d[1] * up[1] + d[2] * up[2];
                const float th = std::tan(c.fov * 0.5f * 3.14159265f / 180.0f), tv = th / (16.0f / 9.0f);
                on = z > 0.05f && std::fabs(x / z / th) <= 1.0f && std::fabs(y / z / tv) <= 1.0f;
            }
            if (expectedOffScreen(zone, nameOf(st.cameras().shot().name))) {
                ++(on ? expectedOn : expectedOff);
            } else if (!on) {
                if (!offScreen) offWhat = nameOf(who) + " at " + std::to_string(int(t)) + " ms (" + nameOf(st.cameras().shot().name) + ")";
                ++offScreen;
            }
        }
        out.push_back(std::move(s));
    }
    return out;
}

// The song's <song>_performance entries (as render/band.cpp reads them);
// `files` keeps the decoded qb alive.
std::vector<const qb::Struct*> performanceOf(const Disc& disc, const std::string& song, std::vector<qb::File>& files) {
    std::vector<const qb::Struct*> perf;
    const std::string songPak = "DATA/COMPRESSED/SONGS/" + song + "_song.pak.xen";
    if (!disc.exists(songPak)) return perf;
    try {
        const auto pakShared = Pak::shared(disc, songPak);
        for (const PakEntry& e : pakShared->entries()) {
            if (e.type != K(".qb")) continue;
            auto [p, size] = pakShared->data(e);
            files.push_back(qb::decode(p, size));
        }
    } catch (const std::exception&) {
    }
    for (const qb::File& f : files)
        if (const qb::Value* pv = f.find(qbkey::key(song + "_performance")); pv && pv->type == qb::Type::Array && pv->arr)
            for (const qb::Value& e : pv->arr->values)
                if (e.type == qb::Type::Struct && e.st) perf.push_back(e.st.get());
    return perf;
}

// The song whose band names `profileName` as its vocalist2 (create_band: the
// second vocalist takes the rhythm slot), else "" [C script create_band; data
// aerosmith_band_walkthiswayDMC.vocalist2 = 'Aero_Singer_walk'].
std::string vocalist2Song(const Globals& g, const std::string& profileName) {
    auto lower = [](std::string x) {
        for (char& c : x) c = char(std::tolower(static_cast<unsigned char>(c)));
        return x;
    };
    const qb::Value* props = g.find(K("gh3_songlist_props"));
    if (!props || props->type != qb::Type::Struct || !props->st) return "";
    for (const qb::Item& it : g.expand(*props->st)) {
        if (it.value.type != qb::Type::Struct || !it.value.st) continue;
        const qb::Value* b = it.value.st->find(K("band"));
        const qb::Value* bv = b && (b->type == qb::Type::Key || b->type == qb::Type::KeyPtr) ? g.find(b->key) : nullptr;
        const qb::Value* v2 = bv && bv->type == qb::Type::Struct && bv->st ? bv->st->find(K("vocalist2")) : nullptr;
        if (v2 && v2->type == qb::Type::String && lower(v2->str) == lower(profileName)) {
            const qb::Value* name = it.value.st->find(K("name"));
            if (name && name->type == qb::Type::String) return lower(name->str);
        }
    }
    return "";
}

// GD06-GA-007: the vocalist's per-song animation coverage. For a few Aerosmith
// songs it loads the band's singer and reports the clip-pool size and how many
// of the singer's own band_playanim / facial performance clips resolve in the
// pool vs are missing, plus the animator's null-clip lookups over the song.
// The fix (data/band.cpp loads gh3_songlist_props.<song>.singer_anim_pak for the
// vocalist) is measured by running this with and without GD06_SINGER_ANIM_LEGACY.
int singerAnimReport(const Disc& disc, const Globals& g, band::Library& lib) {
    auto keyOf = [](const qb::Value* v) -> uint32_t {
        return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0;
    };
    auto structOf = [](const qb::Value* v) -> const qb::Struct* {
        return v && v->type == qb::Type::Struct && v->st ? v->st.get() : nullptr;
    };
    const bool legacy = SDL_getenv("GD06_SINGER_ANIM_LEGACY") != nullptr;
    std::printf("chartest: singer anim coverage (%s)\n", legacy ? "GD06_SINGER_ANIM_LEGACY (old pool)" : "singer_anim_pak loaded");
    std::vector<std::string> songs = {"makeit", "sweetemotion", "walkthisway"};
    if (const char* s = SDL_getenv("GD06_CHARTEST_SONG")) songs = {s};
    int fail = 0;
    for (const std::string& song : songs) {
        Chart chart;
        try {
            chart = loadChart(disc, song);
        } catch (const std::exception& e) {
            std::printf("  %s: no chart: %s\n", song.c_str(), e.what());
            continue;
        }
        std::vector<qb::File> songFiles;
        const std::vector<const qb::Struct*> perf = performanceOf(disc, song, songFiles);
        const std::vector<band::Member> chosen = band::chooseBand(g, "", qbkey::key(song));
        const band::Member* vm = nullptr;
        for (const band::Member& m : chosen)
            if (m.role == band::Role::Vocalist) vm = &m;
        if (!vm) {
            std::printf("  %s: no vocalist in the band\n", song.c_str());
            continue;
        }
        std::string err;
        auto model = band::loadModel(disc, g, lib, *vm, song, err);
        if (!model) {
            std::printf("  %s: vocalist model: %s\n", song.c_str(), err.c_str());
            ++fail;
            continue;
        }
        if (std::getenv("GD06_DEBUG_PERF")) {
            std::set<std::string> seen;
            for (const qb::Struct* p : perf) {
                const qb::Struct* params = structOf(p->find(K("params")));
                const uint32_t nm = params ? keyOf(params->find(K("name"))) : 0;
                const uint32_t scr = keyOf(p->find(K("scr")));
                const uint32_t anim = params ? keyOf(params->find(K("anim"))) : 0;
                std::string line = "name=" + nameOf(nm) + " scr=" + nameOf(scr) + " anim=" + nameOf(anim) +
                                   (model->clip(anim) ? " [in pool]" : anim ? " [MISSING]" : "");
                if (seen.insert(line).second) std::printf("    perf %s\n", line.c_str());
            }
        }
        // The distinct clips the singer's band_playanim / facial events ask for,
        // and how many are in the loaded pool.
        std::set<uint32_t> ref, resolved, absent;
        for (const qb::Struct* p : perf) {
            const qb::Struct* params = structOf(p->find(K("params")));
            if (!params || keyOf(params->find(K("name"))) != vm->object) continue;
            const uint32_t scr = keyOf(p->find(K("scr")));
            // The singer's performance clips are the exact clips of Band_PlaySimpleAnim
            // (the per-song mocap) and Band_PlayFacialAnim (lip-sync); Band_PlayAnim
            // names a tempo-anim category resolved through the anim set, not a clip.
            if (scr != K("band_playsimpleanim") && scr != K("band_playfacialanim")) continue;
            const uint32_t anim = keyOf(params->find(K("anim")));
            if (!anim) continue;
            ref.insert(anim);
            (model->clip(anim) ? resolved : absent).insert(anim);
        }
        // Drive the animator over the whole song with the performance timeline, so
        // tempo_anim picks are exercised too, and count the null clip lookups.
        bandanim::Animator a;
        bandanim::Animator::Setup s;
        s.model = model.get();
        s.g = &g;
        s.chart = &chart;
        s.performance = perf;
        s.seed = vm->body ^ vm->instrument;
        s.startMs = -kLeadInMs;
        if (!a.init(s, err)) {
            std::printf("  %s: animator: %s\n", song.c_str(), err.c_str());
            ++fail;
            continue;
        }
        double songEnd = 0;
        for (const ChartEvent& e : chart.cameras) songEnd = std::max(songEnd, double(e.time + e.length));
        for (double t = -kLeadInMs; t <= songEnd; t += kStepMs) a.advance(t);
        std::printf(
            "  %s: vocalist clip pool %zu; singer performance clips %zu distinct (%zu resolved, %zu missing); "
            "animator null-clip lookups %zu (perf events %d, body anims %d)\n",
            song.c_str(), model->clips.size(), ref.size(), resolved.size(), absent.size(), a.missing().size(), a.stats().perfEvents,
            a.stats().bodyAnims);
        if (!legacy && !absent.empty()) {
            std::printf("  %s: FAIL %zu singer performance clips still missing after the fix\n", song.c_str(), absent.size());
            if (std::getenv("GD06_CHARTEST_VERBOSE"))
                for (uint32_t k : absent) std::printf("    missing %s\n", nameOf(k).c_str());
            ++fail;
        }
    }
    return fail;
}

// stage.md 1.5: the profiles on the disc that no band and no select screen
// uses during a song (BoneMan_Axel is debug_only and stays in the sweep).
bool neverOnStage(const std::string& profile) {
    std::string p = profile;
    for (char& c : p) c = char(std::tolower(static_cast<unsigned char>(c)));
    return p == "singer_bret" || p == "singer_bret_alt" || p == "singer_alt" || p == "singer_female_alt";
}

uint64_t hashPose(const std::vector<float>& p) {
    uint64_t h = 1469598103934665603ull;
    for (float v : p) {
        const int64_t q = std::llround(double(v) * 1000.0);
        for (int i = 0; i < 8; ++i) h = (h ^ uint64_t((q >> (8 * i)) & 0xFF)) * 1099511628211ull;
    }
    return h;
}

// Card 6: the band on stage for every song of the disc in each of the six
// venues, one player, against stage.md 1.4-1.6 written out here on its own
// (the expected profile per slot from the song's band struct, the Aerosmith
// bodies per venue from the 1.6 table) and the waypoints in the venue.
int lineupReport(const Disc& disc, const Globals& g) {
    auto lower = [](std::string x) {
        for (char& c : x) c = char(std::tolower(static_cast<unsigned char>(c)));
        return x;
    };
    auto keyOf = [](const qb::Value* v) -> uint32_t { return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0; };
    auto strOf = [&](const qb::Value* v) -> std::string {
        if (!v) return "";
        if (v->type == qb::Type::String) return v->str;
        return keyOf(v) ? qbkey::names().get(v->key) : "";
    };
    const qb::Value* props = g.find(K("gh3_songlist_props"));
    if (!props || props->type != qb::Type::Struct || !props->st) return 1;
    // stage.md 1.1: the six selectable venues; 1.6: the style / venue name.
    struct V {
        const char* zone;
        int style;
        const char* suffix;
    };
    const V venues[6] = {{"z_hof", 1, nullptr},       {"z_nine_lives", 5, "Nine_Lives"}, {"z_JPPlay", 6, "JPPlay"},
                         {"z_Nipmuc", 2, "Nipmuc"}, {"z_MaxsKC", 3, "MaxKC"},           {"z_Fenway", 4, "Orpheum"}};
    std::map<std::string, std::unique_ptr<venue::Venue>> loaded;
    for (const V& v : venues) {
        try {
            loaded[v.zone] = venue::load(disc, v.zone);
        } catch (const std::exception& e) {
            std::printf("chartest lineup: %s: %s\n", v.zone, e.what());
        }
    }
    int songs = 0, checked = 0, bad = 0;
    for (const qb::Item& it : g.expand(*props->st)) {
        if (it.value.type != qb::Type::Struct || !it.value.st) continue;
        const qb::Struct& ss = *it.value.st;
        const std::string song = strOf(ss.find(K("name")));
        if (song.empty()) continue;
        ++songs;
        // 1.4: the song's band, else default_band; the player keeps the
        // guitarist with default_band / dmc_band (or allow_player_selected_guitarist).
        const uint32_t bandKey = keyOf(ss.find(K("band")));
        const qb::Value* bv = g.find(bandKey ? bandKey : K("default_band"));
        if (!bv || bv->type != qb::Type::Struct || !bv->st) bv = g.find(K("default_band"));
        const qb::Struct& band = *bv->st;
        const bool keeps = !bandKey || bandKey == K("default_band") || bandKey == K("dmc_band") || band.find(K("allow_player_selected_guitarist"));
        const uint32_t singer = keyOf(ss.find(K("singer")));
        // object -> expected profile (lower case); "" = nobody.
        std::map<std::string, std::string> want;
        want["guitarist"] = keeps ? "axel" : lower(strOf(band.find(K("Guitarist"))));
        want["drummer"] = lower(strOf(band.find(K("Drummer"))));
        want["bassist"] = lower(strOf(band.find(K("Bassist"))));
        want["vocalist"] = singer == K("none") ? "" : lower(strOf(band.find(K(singer == K("female") ? "vocalist_female" : "vocalist_male"))));
        const std::string v2 = lower(strOf(band.find(K("vocalist2"))));
        want["vocalist2"] = singer == K("none") ? "" : v2;
        want["rhythm"] = v2.empty() ? lower(strOf(band.find(K("Rhythm")))) : "";
        for (const V& v : venues) {
            ++checked;
            std::string why;
            const std::vector<band::Member> got = band::chooseBand(g, v.zone, it.name ? it.name : qbkey::key(song));
            std::map<std::string, const band::Member*> by;
            for (const band::Member& m : got) by[lower(qbkey::names().get(m.object))] = &m;
            for (const auto& [obj, prof] : want) {
                auto f = by.find(obj);
                const std::string have = f == by.end() ? "" : lower(f->second->profileName);
                if (have != prof) why += " " + obj + " " + (have.empty() ? "-" : have) + " (want " + (prof.empty() ? "-" : prof) + ")";
            }
            for (const auto& [obj, m] : by)
                if (!want.count(obj)) why += " unexpected " + obj;
            // 1.6: the Aerosmith bodies of this venue.
            for (const band::Member& m : got) {
                const std::string prof = lower(m.profileName), body = qbkey::names().get(m.body);
                std::string expect;
                char b[96];
                if ((prof == "joep" || prof == "joepragdoll" || prof == "joepsweetemotion") && m.object == K("guitarist")) {
                    std::snprintf(b, sizeof b, "Guitarist_JoeP_Outfit1_Style%d", v.style);
                    expect = b;
                } else if (prof == "joepproject") {
                    expect = "Guitarist_JoeP_Outfit1_Style1";
                } else if (prof == "joepshakinmycage") {
                    expect = "Guitarist_JoeP_Outfit2_Style1";
                } else if (prof == "aero_tomh" && v.suffix) {
                    std::snprintf(b, sizeof b, "Guitarist_TomH_Outfit1_Style%d", v.style), expect = b;
                } else if (prof == "aero_bradw" && v.suffix) {
                    std::snprintf(b, sizeof b, "Guitarist_BradW_Outfit1_Style%d", v.style), expect = b;
                } else if (prof.rfind("aero_singer", 0) == 0 && prof != "aero_singer_walk" && v.suffix) {
                    expect = std::string("Aero_Singer_") + v.suffix;
                } else if (prof == "aero_drummer" && v.suffix) {
                    expect = std::string("Aero_Drummer_") + v.suffix;
                }
                if (!expect.empty() && lower(body) != lower(expect) && qbkey::key(expect) != m.body)
                    why += " " + qbkey::names().get(m.object) + " body " + body + " (want " + expect + ")";
                // get_start_node_id: the member's waypoint is in the venue.
                if (auto lv = loaded.find(v.zone); lv != loaded.end() && lv->second) {
                    const std::string wp = m.waypoint.empty() ? lower(qbkey::names().get(m.object)) : m.waypoint;
                    if (!lv->second->node(lv->second->key("_TRG_Waypoint_" + wp + "_start"))) why += " no waypoint " + wp;
                }
            }
            if (!why.empty()) {
                if (bad < 40) std::printf("chartest lineup: FAIL %s in %s:%s\n", song.c_str(), v.zone, why.c_str());
                ++bad;
            }
        }
    }
    std::printf("chartest lineup: %d songs x 6 venues = %d lineups, %d differ from stage.md 1.4-1.6\n", songs, checked, bad);
    return bad;
}

}  // namespace

int runCharTest(const std::string& discPath) {
    std::string error;
    auto disc = Disc::open(discPath, error);
    if (!disc) {
        std::printf("chartest: %s\n", error.c_str());
        return 2;
    }
    disc->loadNames();
    Globals g;
    try {
        g.load(*disc);
    } catch (const std::exception& e) {
        std::printf("chartest: globals: %s\n", e.what());
        return 2;
    }
    const char* songEnv = SDL_getenv("GD06_CHARTEST_SONG");
    // Aerosmith's disc has no slowride (GH3's song); dreampolice is the quickplay
    // set list's first song and carries full note / performance data.
    const std::string song = songEnv ? songEnv : "dreampolice";
    Chart chart;
    try {
        chart = loadChart(*disc, song);
    } catch (const std::exception& e) {
        std::printf("chartest: %s: %s\n", song.c_str(), e.what());
        return 2;
    }
    const int frames = SDL_getenv("GD06_CHARTEST_FRAMES") ? std::max(1, std::atoi(SDL_getenv("GD06_CHARTEST_FRAMES"))) : 120;
    const char* shots = SDL_getenv("GD06_CHARTEST_SHOTS");
    const bool only = SDL_getenv("GD06_CHARTEST_ONLY") != nullptr;  // development aid: bodies whose label contains it
    const std::string onlyText = only ? SDL_getenv("GD06_CHARTEST_ONLY") : "";

    // The portraits have no venue lights: a brighter fill (render/band_view.cpp).
    SDL_setenv_unsafe("GD06_BAND_FILL", "0.85", 0);
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("chartest: cannot start video: %s\n", SDL_GetError());
        return 2;
    }
    SDL_Window* window = SDL_CreateWindow("gd06 character test", 1280, 720, gfx::prepareWindow() | SDL_WINDOW_HIDDEN);
    gfx::Renderer renderer;
    if (!window || !renderer.init(window, error)) {
        std::printf("chartest: no renderer: %s\n", window ? error.c_str() : SDL_GetError());
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
        return 2;
    }
    int failures = 0;
    auto fail = [&](const std::string& what) {
        std::printf("chartest: FAIL %s\n", what.c_str());
        ++failures;
    };

    // 1. Every body and instrument.
    band::Library lib;
    try {
        lib.load(*disc);
    } catch (const std::exception& e) {
        std::printf("chartest: %s\n", e.what());
        return 2;
    }
    // GD06-GA-007: the vocalist's per-song singer_anim_pak coverage. On its own
    // with GD06_CHARTEST_SINGER=1 (fast; skips the full body / venue sweep).
    const int lineupFail = lineupReport(*disc, g);
    if (SDL_getenv("GD06_CHARTEST_LINEUP")) {
        renderer.shutdown();
        SDL_DestroyWindow(window);
        SDL_Quit();
        return lineupFail ? 1 : 0;
    }
    const int singerFail = singerAnimReport(*disc, g, lib) + (lineupFail ? 1 : 0);
    if (SDL_getenv("GD06_CHARTEST_SINGER")) {
        if (singerFail) std::printf("chartest: %d singer-anim checks FAILED\n", singerFail);
        else std::printf("chartest: singer anim coverage OK\n");
        renderer.shutdown();
        SDL_DestroyWindow(window);
        SDL_Quit();
        return singerFail ? 1 : 0;
    }
    int loaded = 0, notOnDisc = 0, notOnStage = 0, missingTex = 0, missingClips = 0;
    size_t verts = 0;
    {
        Grid bodies{shots ? shots : "", "bodies"};
        const std::vector<band::Member> all = band::everyBody(g);
        for (const band::Member& m : all) {
            if (only && label(m).find(onlyText) == std::string::npos) continue;
            // Only the pairings that occur in the game: the profiles no band and
            // no select screen puts on stage are left out (Singer_Bret /
            // Singer_Bret_Alt also lack their skeleton GH3_Singer_BretMichaels)
            // [stage.md 1.5 "Profiles on the disc that no band and no select screen uses", 5].
            if (neverOnStage(m.profileName)) {
                std::printf("chartest: %s: never on stage (stage.md 1.5), not tested\n", label(m).c_str());
                ++notOnStage;
                continue;
            }
            BodyResult r = testMember(*disc, g, lib, chart, m, frames, &renderer, &bodies, missingTex, missingClips, verts);
            // A second vocalist (Aero_Singer_walk: Steven Tyler in Walk This Way
            // (Run DMC)) moves only by its song's performance: its anims_pak
            // (Rhythm_anims) has none of singer_StevenT_animations' idles; the
            // song's Band_PlaySimpleAnim name = vocalist2 events play its clips
            // [C data: musician_body Aero_Singer_Walk, walkthiswayrundmc_performance].
            if (!r.ok && r.why == "no body animation played")
                if (const std::string v2 = vocalist2Song(g, m.profileName); !v2.empty()) {
                    try {
                        const Chart c2 = loadChart(*disc, v2);
                        std::vector<qb::File> files;
                        const std::vector<const qb::Struct*> perf = performanceOf(*disc, v2, files);
                        double first = -1;
                        for (const qb::Struct* e : perf) {
                            const qb::Value* params = e->find(K("params"));
                            const qb::Value* nm = params && params->type == qb::Type::Struct && params->st ? params->st->find(K("name")) : nullptr;
                            const qb::Value* tv = e->find(K("time"));
                            if (nm && nm->key == K("vocalist2") && tv && (first < 0 || tv->number() < first)) first = tv->number();
                        }
                        band::Member m2 = m;
                        m2.object = K("vocalist2");
                        int tex2 = 0, clips2 = 0;
                        size_t verts2 = 0;
                        r = testMember(*disc, g, lib, c2, m2, frames, nullptr, nullptr, tex2, clips2, verts2, &perf, std::max(0.0, first) + 100.0);
                        std::printf("chartest: %s: animated by %s's performance (vocalist2, from %.0f ms): %s\n", label(m).c_str(), v2.c_str(),
                                    first, r.ok ? "ok" : r.why.c_str());
                    } catch (const std::exception& e) {
                        r.why += std::string(" (") + v2 + ": " + e.what() + ")";
                    }
                }
            // A desc whose pak the disc does not carry (debug-only profiles) [C data].
            if (!r.ok && r.why.find("is not on the disc") != std::string::npos) {
                std::printf("chartest: %s: %s\n", label(m).c_str(), r.why.c_str());
                ++notOnDisc;
                continue;
            }
            // The debug_only profiles (BoneMan_*) borrow anim sets whose clips their paks lack [C data].
            const qb::Value* dbg = m.profile ? m.profile->find(K("debug_only")) : nullptr;
            if (!r.ok && dbg && dbg->number() == 1 && r.why == "no body animation played") {
                std::printf("chartest: %s (debug_only): %s\n", label(m).c_str(), r.why.c_str());
                ++loaded;
                continue;
            }
            if (!r.ok) fail(label(m) + ": " + r.why);
            else ++loaded;
        }
        std::printf("chartest: %zu bodies: %d loaded, skinned and animated, %d not on the disc, %d never on stage\n", all.size(), loaded, notOnDisc,
                    notOnStage);
        std::printf("chartest: %d playable guitarist bodies play the Star Power anim (handle_star_power)\n", g_spAnims);
        std::printf("chartest: %d female singers play the Stance_A -> B transition tree (C10-03)\n", g_stanceTrees);
        for (const std::string& who : g_stanceTreeBad) fail(who + ": the Stance_A -> B transition tree played no clip (C10-03)");
        for (const std::string& who : g_spMissing) fail(who + ": no Starpower anim in Stance_A (handle_star_power)");
    }
    int instLoaded = 0, instMissing = 0;
    {
        Grid inst{shots ? shots : "", "instruments"};
        const std::vector<band::Member> all = band::everyInstrument(g);
        for (const band::Member& m : all) {
            if (only && label(m).find(onlyText) == std::string::npos) continue;
            const BodyResult r = testMember(*disc, g, lib, chart, m, std::min(frames, 30), &renderer, &inst, missingTex, missingClips, verts);
            if (!r.ok && r.why.find("is not on the disc") != std::string::npos) {
                std::printf("chartest: %s: %s\n", label(m).c_str(), r.why.c_str());
                ++instMissing;
                continue;
            }
            if (!r.ok) fail(label(m) + ": " + r.why);
            else ++instLoaded;
        }
        std::printf("chartest: %zu instruments: %d loaded, skinned and animated, %d not on the disc\n", all.size(), instLoaded, instMissing);
    }
    if (missingTex) fail(std::to_string(missingTex) + " material textures missing");
    std::printf("chartest: %zu vertices skinned; %d clip names asked for and absent (GD06_CHARTEST_VERBOSE=1 lists them)\n", verts, missingClips);

    // 2. The band of every venue: 60 vs 240 fps, the framed member on screen; 3. golden poses.
    std::vector<std::string> zones;
    if (const char* z = SDL_getenv("GD06_VENUE")) zones.push_back(z);
    else if (!only) zones = venue::venueZones(g);
    double songEnd = 0;
    for (const ChartEvent& e : chart.cameras) songEnd = std::max(songEnd, double(e.time + e.length));
    songEnd += 2000.0;
    const uint32_t songKey = qbkey::key(song);
    const char* goldenPath = SDL_getenv("GD06_CHARTEST_GOLDEN");
    std::map<std::string, std::string> golden, goldenNow;
    bool haveGolden = false;
    if (goldenPath) {
        std::ifstream in(goldenPath);
        std::string zone, hash;
        while (in >> zone >> hash) golden[zone] = hash, haveGolden = true;
    }
    int bandVenues = 0, goldenMatched = 0;
    for (const std::string& zone : zones) {
        VenueStage a, b;
        if (!a.start(*disc, g, zone, chart, songKey, kLeadInMs, nullptr, error) ||
            !b.start(*disc, g, zone, chart, songKey, kLeadInMs, nullptr, error)) {
            fail(zone + ": " + error);
            continue;
        }
        if (!a.band() || !b.band()) {
            fail(zone + ": no band");
            continue;
        }
        size_t placed = 0;
        for (const Band::Entry& e : a.band()->members()) placed += e.placed;
        if (placed != a.band()->members().size()) fail(zone + ": " + std::to_string(a.band()->members().size() - placed) + " members without a waypoint");
        int offA = 0, framedA = 0, offB = 0, framedB = 0;
        std::string offWhat, offWhatB;
        int expOffA = 0, expOnA = 0, expOffB = 0, expOnB = 0;
        const std::vector<Sample> sa = simulate(a, songEnd, 60, offA, framedA, offWhat, zone, expOffA, expOnA);
        const std::vector<Sample> sb = simulate(b, songEnd, 240, offB, framedB, offWhatB, zone, expOffB, expOnB);
        size_t agree = 0;
        bool differ = sa.size() != sb.size();
        for (size_t i = 0; !differ && i < sa.size(); ++i) {
            const Sample &x = sa[i], &y = sb[i];
            bool same = x.t == y.t && x.pose.size() == y.pose.size();
            for (size_t k = 0; same && k < x.pose.size(); ++k) same = std::fabs(x.pose[k] - y.pose[k]) <= 1e-4f;
            if (!same) {
                fail(zone + ": the band's pose at " + std::to_string(int(x.t)) + " ms differs between 60 and 240 fps");
                differ = true;
                break;
            }
            ++agree;
        }
        if (expOffA || expOnA)
            std::printf("chartest %s: %d checkpoints off screen as the original (STAGE_High01, stage.md 2.5)\n", zone.c_str(), expOffA);
        if (expOnA) fail(zone + ": " + std::to_string(expOnA) + " checkpoints framed in STAGE_High01, which the original leaves off screen (stage.md 2.5)");
        if (offA) fail(zone + ": " + std::to_string(offA) + " of " + std::to_string(framedA) + " framed checkpoints lose their member, first " + offWhat);
        // Golden: the poses at 5, 30 and 60 s of song time.
        std::vector<float> all;
        for (const Sample& s : sa)
            if (s.t == 5000 || s.t == 30000 || s.t == 60000) all.insert(all.end(), s.pose.begin(), s.pose.end());
        char hash[32];
        std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(hashPose(all)));
        goldenNow[zone] = hash;
        if (haveGolden) {
            auto it = golden.find(zone);
            if (it == golden.end()) fail(zone + ": not in the golden file");
            else if (it->second != hash) fail(zone + ": golden poses differ (" + it->second + " -> " + hash + ")");
            else ++goldenMatched;
        }
        std::string members;
        for (const Band::Entry& e : a.band()->members())
            members += std::string(members.empty() ? "" : ", ") + band::roleName(e.model->member.role) + " " + e.model->member.profileName;
        const auto& st = a.band()->members().front().anim.stats();
        std::printf("chartest %s: %s; 60/240 fps: %zu checkpoints identical; %d framed checkpoints, %d off screen; guitarist: %d body anims, "
                    "%d strums, %d frets, %d chords\n",
                    zone.c_str(), members.c_str(), agree, framedA, offA, st.bodyAnims, st.strums, st.frets, st.chords);
        ++bandVenues;

        // 4. Screenshots: the band in the middle of the first shots.
        if (shots) {
            VenueStage s;
            if (s.start(*disc, g, zone, chart, songKey, kLeadInMs, &renderer.device(), error)) {
                double step = -kLeadInMs;
                std::vector<double> times;
                if (const char* at = SDL_getenv("GD06_CHARTEST_AT")) {  // development aid: "<ms>,<ms>,..."
                    for (const char* p = at; *p;) {
                        char* end = nullptr;
                        const double v = std::strtod(p, &end);
                        if (end == p) break;
                        times.push_back(v);
                        p = *end == ',' ? end + 1 : end;
                    }
                } else {
                    for (const auto& h : a.cameras().history())
                        if (h.start >= 0 && times.size() < 6) times.push_back(h.start + std::min(h.end - h.start, 6000.0) * 0.5);
                }
                Grid grid{shots, "band_" + zone};
                for (double t : times) {
                    while (step + kStepMs <= t) {
                        step += kStepMs;
                        s.update(step, healthAt(step));
                    }
                    s.advance(t);
                    const float black[4] = {0, 0, 0, 1};
                    renderer.beginFrame(black);
                    s.draw(t);
                    SDL_Surface* px = renderer.readPixels();
                    renderer.endFrame();
                    if (!px) continue;
                    char name[600];
                    std::snprintf(name, sizeof name, "%s/band_%s_%06d.bmp", shots, zone.c_str(), int(t));
                    SDL_SaveBMP(px, name);
                    SDL_DestroySurface(px);
                }
            }
        }
    }
    if (goldenPath && !haveGolden) {
        std::ofstream out(goldenPath);
        for (const auto& [z, h] : goldenNow) out << z << " " << h << "\n";
        std::printf("chartest: golden poses written to %s\n", goldenPath);
    } else if (haveGolden) {
        std::printf("chartest: golden poses: %d of %zu venues match\n", goldenMatched, zones.size());
    }
    failures += singerFail;
    renderer.shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    if (failures) {
        std::printf("chartest: %d failures\n", failures);
        return 1;
    }
    std::printf("chartest: %d bodies and %d instruments skinned and animated; the band in %d venues frame-rate independent and on screen\n",
                loaded, instLoaded, bandVenues);
    return 0;
}
