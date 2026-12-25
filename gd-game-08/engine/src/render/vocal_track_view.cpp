// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/vocal_track_view.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "game/chart.h"
#include "game/vocal_player.h"
#include "render/canvas.h"
#include "render/draw_order.h"
#include "render/renderer.h"
#include "render/text_layout.h"
#include "scene/milo.h"

namespace {

constexpr float kAheadMs = 3200;   // how far ahead the band shows [I]
constexpr float kNowX = 0.18f;     // the now line, a share of the width [I]

}  // namespace

void VocalTrackView::draw2d(Canvas& c, const VocalTrack& track, const VocalPlayer& judge, const State& s) {
    notesDrawn_ = lyricsDrawn_ = 0;
    const float W = kScreenW * s.scale, x0 = (kScreenW - W) * 0.5f;
    const float top = s.screenTop + 18, h = 150 * s.scale, nowX = x0 + W * kNowX;
    const float pxPerMs = (W * (1 - kNowX)) / kAheadMs;
    // The band.
    c.fillRect(x0, top, W, h, {8, 10, 24, 170});
    c.fillRect(x0, top, W, 2, {120, 140, 200, 200});
    c.fillRect(x0, top + h - 2, W, 2, {120, 140, 200, 200});
    // The pitch range: the notes of the phrases in view, at least an octave [I].
    int lo = 127, hi = 0;
    for (const VocalNote& n : track.notes) {
        if (n.ms + n.durationMs < s.t - 1000) continue;
        if (n.ms > s.t + kAheadMs + 1000) break;
        if (n.unpitched) continue;
        lo = std::min(lo, n.pitch), hi = std::max(hi, n.pitch);
    }
    if (lo > hi) lo = 55, hi = 67;
    const float mid = 0.5f * float(lo + hi);
    const float span = std::max(12.0f, float(hi - lo) + 4.0f);
    auto yOf = [&](float pitch) { return top + h * 0.5f - (pitch - mid) / span * (h - 24); };
    auto xOf = [&](float ms) { return nowX + (ms - s.t) * pxPerMs; };
    // Phrase markers.
    const int cur = judge.phraseAt(s.t);
    for (size_t i = 0; i < track.phrases.size(); ++i) {
        const VocalPhrase& p = track.phrases[i];
        if (p.endMs < s.t - 1000) continue;
        if (p.startMs > s.t + kAheadMs) break;
        const float xs = xOf(p.startMs);
        if (xs >= x0 && xs <= x0 + W) c.fillRect(xs, top + 4, 2, h - 8, {90, 100, 140, 160});
    }
    // The notes: tubes at their pitch; talkies as hollow bars on the centre line.
    for (const VocalNote& n : track.notes) {
        if (n.ms + n.durationMs < s.t - 1000) continue;
        if (n.ms > s.t + kAheadMs) break;
        float xa = std::max(x0, xOf(n.ms)), xb = std::min(x0 + W, xOf(n.ms + std::max(n.durationMs, 60.0f)));
        if (xb <= xa) continue;
        const bool od = n.phrase >= 0 && size_t(n.phrase) < track.phrases.size() && track.phrases[size_t(n.phrase)].overdrive;
        const SDL_Color col = od ? SDL_Color{240, 200, 70, 230} : SDL_Color{70, 190, 255, 230};
        if (n.unpitched) {
            const float y = top + h * 0.5f;
            c.fillRect(xa, y - 7, xb - xa, 2, col);
            c.fillRect(xa, y + 5, xb - xa, 2, col);
        } else {
            const float y = yOf(float(n.pitch));
            c.fillRect(xa, y - 6, xb - xa, 12, col);
        }
        ++notesDrawn_;
    }
    // The now line and the singer's arrow (octave-folded to the target).
    c.fillRect(nowX - 1, top, 3, h, {230, 230, 240, 220});
    if (s.voicePitch >= 0 && s.loudness > 0.01f) {
        float p = s.voicePitch;
        const float target = judge.targetPitch(s.t);
        if (target >= 0) {
            while (p - target > 6) p -= 12;
            while (target - p > 6) p += 12;
        } else {
            while (p > float(hi) + 6) p -= 12;
            while (p < float(lo) - 6) p += 12;
        }
        const float y = std::clamp(yOf(p), top + 6, top + h - 6);
        const bool on = target >= 0 && std::fabs(p - target) < 1.5f;
        const SDL_Color ac = on ? SDL_Color{120, 255, 120, 255} : SDL_Color{255, 255, 255, 230};
        for (int k = 0; k < 8; ++k) c.fillRect(nowX - 16 + float(k) * 2, y - float(8 - k), 2, float(2 * (8 - k)), ac);
    }
    // The phrase meter (the share sung of the phrase so far) [I: its look].
    if (cur >= 0) {
        const float share = judge.sungShare(cur);
        c.fillRect(x0 + 10, top + h - 14, 120, 8, {40, 40, 60, 200});
        c.fillRect(x0 + 10, top + h - 14, 120 * share, 8, {120, 220, 120, 230});
    }
    // Lyrics: the phrase being sung (or the next), then the one after it.
    int first = cur;
    if (first < 0)
        for (size_t i = 0; i < track.phrases.size(); ++i)
            if (track.phrases[i].startMs > s.t) {
                first = int(i);
                break;
            }
    float ly = top + h + 6;
    for (int k = 0; k < 2 && first >= 0 && size_t(first + k) < track.phrases.size(); ++k) {
        const VocalPhrase& ph = track.phrases[size_t(first + k)];
        if (ph.firstNote < 0) continue;
        // Width first, to centre it.
        std::string line;
        for (int i = ph.firstNote; i <= ph.lastNote; ++i) {
            const VocalNote& n = track.notes[size_t(i)];
            if (n.text.empty() || n.text == "+") continue;
            line += n.text + (n.joinNext ? "" : " ");
        }
        const float scale = k == 0 ? 2.0f : 1.5f, g = 8 * scale;
        float x = x0 + W * 0.5f - float(line.size()) * g * 0.5f;
        for (int i = ph.firstNote; i <= ph.lastNote; ++i) {
            const VocalNote& n = track.notes[size_t(i)];
            if (n.text.empty() || n.text == "+") continue;
            const std::string w = n.text + (n.joinNext ? "" : " ");
            const bool sung = k == 0 && n.ms <= s.t;
            const SDL_Color col = k == 0 ? (sung ? SDL_Color{110, 200, 255, 255} : SDL_Color{240, 240, 245, 255}) : SDL_Color{150, 150, 165, 230};
            c.text(x, ly, scale, col, w);
            x += float(w.size()) * g;
            ++lyricsDrawn_;
        }
        ly += g + 6;
    }
    // The phrase rating.
    if (s.lastRating && s.t - s.lastRatingMs < 1200) c.textCentered(nowX + 150, top + 12, 2.5f, {255, 230, 120, 255}, s.lastRating);
}

VocalTrackView::VocalTrackView() = default;
VocalTrackView::~VocalTrackView() = default;

const scene::Object* VocalTrackView::obj(const std::string& name) const { return vox_ ? vox_->find(name) : nullptr; }

void VocalTrackView::release() {
    tubeMesh_.reset(), textDrawer_.reset();
    lib_ = nullptr, cache_ = nullptr, tried_ = false, milo_ = nullptr, vox_ = nullptr, panel_ = nullptr;
    pose_.clear(), panelConfig_.clear();
}

void VocalTrackView::draw(Canvas& c, const VocalTrack& track, const VocalPlayer& judge, const State& s) {
    if (s.milos != lib_ || s.cache != cache_) {  // a new song's library: load again
        release();
        lib_ = s.milos, cache_ = s.cache;
    }
    static const bool legacy = SDL_getenv("GD08_VOCALS_LEGACY") != nullptr;  // the 2D stand-in (before C10)
    if (!tried_ && lib_ && cache_ && !legacy) tried_ = true, load(*lib_);
    if (!vox_) return draw2d(c, track, judge, s);
    drawScene(c, track, judge, s);
}

// The (objects ...) (visibles ...) (xfms ...) arrays of a configuration
// Object: each a DataArray (u32 type 0x10, u16 count, u32 line) of nodes
// (u32 type: 0 int, 1 float, 5 symbol / 0x12 string: u32 length + bytes)
// [C data: every configuration of trackpanel.milo reads to its end so].
std::vector<VocalTrackView::ConfigEntry> VocalTrackView::readConfig(const scene::Object& o) {
    const Bytes& d = o.record;
    auto be32 = [&](size_t p) { return uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | uint32_t(d[p + 3]); };
    struct Node {
        bool isStr = false;
        float f = 0;
        int i = 0;
        std::string s;
    };
    auto array = [&](const char* tag) {
        std::vector<Node> out;
        const size_t n = std::strlen(tag);
        size_t p = 0;
        for (; p + n + 4 <= d.size(); ++p)
            if (be32(p) == n && std::memcmp(&d[p + 4], tag, n) == 0) break;
        p += 4 + n;
        if (p + 10 > d.size() || be32(p) != 0x10) return out;
        const size_t count = size_t(d[p + 4]) << 8 | d[p + 5];
        p += 10;
        for (size_t k = 0; k < count && p + 8 <= d.size(); ++k) {
            const uint32_t type = be32(p), v = be32(p + 4);
            p += 8;
            Node nd;
            if (type == 1) std::memcpy(&nd.f, &v, 4);
            else if (type == 0) nd.i = int(v), nd.f = float(nd.i);
            else {
                if (p + v > d.size()) break;
                nd.isStr = true, nd.s.assign(reinterpret_cast<const char*>(&d[p]), v), p += v;
            }
            out.push_back(nd);
        }
        return out;
    };
    const auto objs = array("objects"), vis = array("visibles"), xf = array("xfms");
    std::vector<ConfigEntry> v;
    for (size_t k = 0; k < objs.size(); ++k) {
        ConfigEntry e;
        e.object = objs[k].s;
        e.visible = k < vis.size() ? vis[k].i != 0 : true;
        for (size_t j = 0; j < 9 && k * 9 + j < xf.size(); ++j) e.xfm[j] = xf[k * 9 + j].f;
        v.push_back(e);
    }
    return v;
}

// set_local_pos / set_local_rot (Euler degrees) / set_local_scale
// [C data; I: the Euler order x then y then z].
scene::Xfm VocalTrackView::configXfm(const ConfigEntry& e) {
    const float k = 3.14159265f / 180.0f;
    const float cx = std::cos(e.xfm[3] * k), sx = std::sin(e.xfm[3] * k), cy = std::cos(e.xfm[4] * k), sy = std::sin(e.xfm[4] * k),
                cz = std::cos(e.xfm[5] * k), sz = std::sin(e.xfm[5] * k);
    // Rows are the local axes (x, y, z) in the parent's frame.
    const float r[9] = {cy * cz, cy * sz, -sy, sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy, cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy};
    scene::Xfm x;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) x.rot[size_t(i * 3 + j)] = r[i * 3 + j] * e.xfm[size_t(6 + i)];
    x.pos = {e.xfm[0], e.xfm[1], e.xfm[2]};
    return x;
}

void VocalTrackView::applyConfig(const scene::Directory& dir, const std::string& name) {
    const scene::Object* o = dir.get(name);
    if (!o) return;
    for (const ConfigEntry& e : readConfig(*o)) {
        const scene::Object* t = dir.find(e.object);
        if (!t) continue;
        pose_.setShowing(t, e.visible);
        pose_.setLocal(t, configXfm(e));
    }
}

bool VocalTrackView::load(scene::MiloLibrary& lib) {
    // ui/track_panel.dta's track/trackpanel.milo holds the vocal track: its
    // VocalTrackDir `vocals`, stored inline (a copy of track/vocals.milo)
    // [C data]; drawn through the panel's Cam.cam like the HUD.
    try {
        scene::Milo& panel = lib.load("track/gen/trackpanel.milo_xbox");
        for (const auto& [owner, d] : panel.root().subdirs)
            if (owner == "vocals" && d && d->cls == "VocalTrackDir") vox_ = d.get();
        panelCam_ = panel.root().get("Cam.cam");
        panel_ = &panel;
        try {
            scene::Milo& shared = lib.load("track/gen/track_shared.milo_xbox");
            auto& linked = panel.root().linked;
            if (std::find(linked.begin(), linked.end(), &shared.root()) == linked.end()) linked.push_back(&shared.root());
        } catch (const std::exception& e) {
            SDL_Log("RB vocals: track_shared.milo: %s", e.what());
        }
    } catch (const std::exception& e) {
        SDL_Log("RB vocals: trackpanel.milo: %s (the 2D stand-in)", e.what());
        vox_ = nullptr;
        return false;
    }
    if (!vox_ || !panelCam_ || !panelCam_->as<scene::Cam>()) {
        SDL_Log("RB vocals: trackpanel.milo has no vocals / Cam.cam (the 2D stand-in)");
        vox_ = nullptr;
        return false;
    }
    cam_ = panelCam_->as<scene::Cam>();
    env_ = vox_->get("track.env") ? vox_->get("track.env")->as<scene::Environ>() : nullptr;
    // The VocalTrackDir's own layout: vocals_top_wide (the vocal track at the
    // top, 16:9, scrolling) [C data; I: RB's code picks it (only the
    // tutorial's script names one: vocals_bottom_*)].
    applyConfig(*vox_, "vocals_top_wide");
    // The parts RB's VocalTrackDir draws itself per note / phrase are
    // hidden as templates (their meshes placed by the view) [I].
    for (const char* n : {"phrase_marker.mesh", "beat_marker.mesh", "downbeat_marker.mesh", "beat_marker_preview.mesh", "downbeat_marker_preview.mesh",
                          "vocal_tambourine_gem.mesh", "vocal_tambourine_gem_preview.mesh", "vocal_tambourine_missed.mesh", "vocal_deploy_mask.mesh",
                          "freestyle_mask.mesh", "debug_score.grp", "vocal_h2h_trim.mesh", "vocal_h2h_background.mesh", "remote_Background.mesh",
                          "spotlight_vocals.mesh", "vocal_track_deploy.mesh", "spotlight_feedback.mesh"})
        if (const scene::Object* o = obj(n)) pose_.setShowing(o, false);
    SDL_Log("RB vocals: trackpanel's vocals (VocalTrackDir, %d objects), env %s", int(vox_->objects.size()), env_ ? "track.env" : "none");
    return true;
}

// The panel's configuration (track_paneldir.dta): N_player_wide with N gem
// tracks; its `vocals` entry places the VocalTrackDir in the panel [C data].
void VocalTrackView::placePanel(const State& s) {
    static const char* force = SDL_getenv("GD08_VOCALS_PANEL");  // development aid: a panel configuration
    // RB's code picks the configuration [I]: the vocals alone take
    // 1_player_wide's place for them (the lane across the top, as with the
    // band; vocal_only_wide's puts it at the bottom, the place of the
    // tutorials' vocals_bottom_* layouts, not the vocals_top_wide used here).
    const std::string want = force && *force ? std::string(force) : std::to_string(std::clamp(s.gemTracks, 1, 3)) + "_player_wide";
    if (want == panelConfig_) return;
    panelConfig_ = want;
    scene::Xfm base;
    if (const scene::Object* o = panel_->root().get(want))
        for (const ConfigEntry& e : readConfig(*o))
            if (e.object == "vocals") base = configXfm(e);
    panelBase_ = base;
    if (SDL_getenv("GD08_VOCALSCENE_LOG"))
        SDL_Log("RB vocals: panel configuration %s: vocals at %.2f %.2f %.2f", want.c_str(), double(base.pos[0]), double(base.pos[1]), double(base.pos[2]));
}

void VocalTrackView::setEnv(gfx::MaterialRenderer& mr) {
    if (frameSet_) return;
    frameSet_ = true;
    gfx::LightEnv le;
    if (env_) le = cache_->lightEnv(*env_, &pose_);
    mr.setFrame(camera_, le, viewW_, viewH_);
}

float VocalTrackView::drawText(gfx::MaterialRenderer& mr, const void* key, const scene::Text& t, const std::string& str, const scene::Xfm& world,
                               const float* tint) {
    const scene::Font* font = t.dir && !t.font.empty() ? t.dir->resolve<scene::Font>(t.font) : nullptr;
    if (!font || str.empty()) return 0;
    setEnv(mr);
    gfx::FontMetrics fm(*font);
    gfx::TextStyle st;
    st.size = t.size, st.leading = t.leading, st.wrapWidth = 0, st.italics = t.italics;
    st.align = t.align, st.capsMode = t.capsMode, st.markup = t.markup, st.color = t.color;
    const gfx::TextLayout layout = gfx::layoutText(&fm, str, st);
    if (!textDrawer_) textDrawer_ = std::make_unique<gfx::TextDrawer>(*cache_);
    textDrawer_->draw(mr, key, *font, layout, gfx::toMat4(world), nullptr, tint);
    return layout.maxWidth() * std::sqrt(world.rot[0] * world.rot[0] + world.rot[1] * world.rot[1] + world.rot[2] * world.rot[2]);
}

void VocalTrackView::drawMember(gfx::MaterialRenderer& mr, const scene::Object* o, const scene::Directory* dir, int depth) {
    if (!o || depth > 8 || !pose_.showing(o)) return;
    if (auto* m = o->as<scene::Mesh>()) {
        setEnv(mr);
        gfx::drawMesh(mr, *cache_, *m, gfx::toMat4(pose_.world(m)), &pose_);
    } else if (auto* g = o->as<scene::Group>()) {
        if (!g->dir) return;
        for (const std::string& n : g->objects) {
            const scene::Object* c = g->dir->resolve(n);
            if (c && c != g) drawMember(mr, c, g->dir, depth + 1);
        }
    } else if (o->as<scene::Text>()) {
        // The texts are the view's (lyrics, phrase feedback): drawn by drawScene.
    } else if (o->as<scene::DirObj>() && dir) {
        for (const auto& [owner, d] : dir->subdirs)
            if (d && owner == o->name) {
                pose_.setDirBase(d.get(), o);
                if (const scene::Object* dg = d->get("draw_order.grp")) drawMember(mr, dg, d.get(), depth + 1);
                else
                    for (const scene::Object* c : gfx::dirDrawList(*d)) drawMember(mr, c, d.get(), depth + 1);
            }
    }
}

void VocalTrackView::drawScene(Canvas& c, const VocalTrack& track, const VocalPlayer& judge, const State& s) {
    notesDrawn_ = lyricsDrawn_ = 0;
    gfx::Renderer& r = c.renderer();
    int vx, vy, vw, vh;
    r.pictureRect(vx, vy, vw, vh);
    viewW_ = vw, viewH_ = vh;
    frameSet_ = false;
    placePanel(s);
    gfx::MaterialRenderer& mr = r.materials();
    // track_paneldir.dta reset: the panel's Cam.cam at the origin [C data].
    // The VocalTrackDir sits at the configuration's place in the panel
    // (a translation on the disc): the camera moves the other way instead.
    scene::Xfm cx = pose_.world(panelCam_);
    cx.pos = {-panelBase_.pos[0], -panelBase_.pos[1], -panelBase_.pos[2]};
    camera_.world = gfx::toMat4(cx);
    camera_.yFov = cam_->yFov, camera_.nearPlane = cam_->nearPlane, camera_.farPlane = cam_->farPlane;
    camera_.ortho = cam_->yFov == 0;
    camera_.aspect = float(viewW_) / float(viewH_);
    // The layout in the VocalTrackDir's frame: the now bar's x, the pitch
    // range pitch_bottom.trans .. pitch_top.trans [C data].
    auto wpos = [&](const char* n, int k, float fallback) {
        const scene::Object* o = obj(n);
        return o ? pose_.world(o).pos[size_t(k)] : fallback;
    };
    nowX_ = wpos("now_bar.grp", 0, -6.4f);
    pitchLoY_ = wpos("pitch_bottom.trans", 2, 1.0f), pitchHiY_ = wpos("pitch_top.trans", 2, 3.0f);
    tubeZ_ = wpos("now_bar.grp", 1, 0.0f) - 0.02f;  // in front of the background [I]
    rightX_ = wpos("fade_right.mesh", 0, 12.0f), leftX_ = wpos("fade_left.mesh", 0, -12.0f);
    // The scroll: the stretch from the now bar to the right fade in kAheadMs [I].
    unitsPerMs_ = (rightX_ - nowX_) / kAheadMs;
    // The pitch range: the notes in view, at least an octave, two semitones
    // of room each side [I: RB's range follows the phrases' notes].
    {
        int lo = 127, hi = 0;
        for (const VocalNote& n : track.notes) {
            if (n.ms + n.durationMs < s.t - 1000) continue;
            if (n.ms > s.t + kAheadMs + 1000) break;
            if (!n.unpitched) lo = std::min(lo, n.pitch), hi = std::max(hi, n.pitch);
        }
        if (lo > hi) lo = 55, hi = 67;
        float a = float(lo) - 2, b = float(hi) + 2;
        if (b - a < 12) a = 0.5f * (a + b) - 6, b = a + 12;
        // Eased toward the new range so the tubes do not jump [I].
        const float k = rangeHi_ - rangeLo_ <= 0 ? 1.0f : 0.08f;
        rangeLo_ += (a - rangeLo_) * k, rangeHi_ += (b - rangeHi_) * k;
    }
    // The pitch arrow at the singer's pitch (octave-folded to the target) on the now bar.
    if (const scene::Object* pa = obj("pitch_arrow.grp")) {
        const bool show = s.voicePitch >= 0 && s.loudness > 0.01f;
        pose_.setShowing(pa, show);
        if (show) {
            float p = s.voicePitch;
            const float target = judge.targetPitch(s.t);
            if (target >= 0) {
                while (p - target > 6) p -= 12;
                while (target - p > 6) p += 12;
            }
            pitchNow_ = p;
            scene::Xfm l = pose_.local(pa);
            const float want = pitchZ(p), now = pose_.world(pa).pos[2];
            l.pos[2] += want - now;
            pose_.setLocal(pa, l);
        }
    }
    for (const scene::Object* o : gfx::dirDrawList(*vox_)) drawMember(mr, o, vox_, 0);
    drawMarkers(mr, track, s);
    drawTubes(mr, track, s);
    drawLyrics(mr, track, judge, s);
    // The phrase's rating (phrase_feedback.txt) for a while after it [I: 1.2 s].
    if (const scene::Text* fb = obj("phrase_feedback.txt") ? obj("phrase_feedback.txt")->as<scene::Text>() : nullptr;
        fb && s.lastRating && s.t - s.lastRatingMs < 1200 && s.t >= s.lastRatingMs) {
        // Upright, at its place and size: its configured turn (-36, -180,
        // -180 degrees) faces it away through this view's Euler order [I].
        scene::Xfm at = pose_.world(fb);
        const float sc = std::sqrt(at.rot[0] * at.rot[0] + at.rot[1] * at.rot[1] + at.rot[2] * at.rot[2]);
        at.rot = {sc, 0, 0, 0, sc, 0, 0, 0, sc};
        drawText(mr, fb, *fb, s.lastRating, at, nullptr);
    }
    if (textDrawer_) textDrawer_->collect();
    if (static const bool log = SDL_getenv("GD08_VOCALSCENE_LOG") != nullptr; log) {
        static float next = -1e30f;
        if (s.t >= next) {
            next = s.t + 5000;
            const gfx::Mat4 vp = camera_.viewProj(false);
            auto scr = [&](float x, float z, float& sx, float& sy) {
                const float y = tubeZ_;
                const float cw = vp.at(3, 0) * x + vp.at(3, 1) * y + vp.at(3, 2) * z + vp.at(3, 3);
                sx = 0.5f + 0.5f * (vp.at(0, 0) * x + vp.at(0, 1) * y + vp.at(0, 2) * z + vp.at(0, 3)) / cw;
                sy = 0.5f - 0.5f * (vp.at(1, 0) * x + vp.at(1, 1) * y + vp.at(1, 2) * z + vp.at(1, 3)) / cw;
            };
            float ax, ay, bx, by;
            scr(nowX_, pitchLoY_, ax, ay), scr(rightX_, pitchHiY_, bx, by);
            SDL_Log("RB vocals %.0f: now x %.2f (screen %.3f) .. right %.2f (%.3f); pitch z %.2f..%.2f (screen y %.3f..%.3f); %d tubes, %d words", double(s.t),
                    double(nowX_), double(ax), double(rightX_), double(bx), double(pitchLoY_), double(pitchHiY_), double(ay), double(by), notesDrawn_, lyricsDrawn_);
        }
    }
}

// The phrase markers: phrase_marker.mesh at each phrase's end in view
// [C data: the mesh; I: RB marks the phrase ends].
void VocalTrackView::drawMarkers(gfx::MaterialRenderer& mr, const VocalTrack& track, const State& s) {
    const scene::Mesh* m = obj("phrase_marker.mesh") ? obj("phrase_marker.mesh")->as<scene::Mesh>() : nullptr;
    if (!m) return;
    scene::Xfm w = pose_.world(m);
    setEnv(mr);
    for (const VocalPhrase& p : track.phrases) {
        const float x = xOf(p.endMs, s.t);
        if (x < nowX_ - 1.0f || x > rightX_) continue;
        w.pos[0] = x;
        gfx::drawMesh(mr, *cache_, *m, gfx::toMat4(w), &pose_);
    }
}

// The tubes: one quad per note from its start to its end at its pitch
// (talkies across the middle), 3d_tube_pitched.mat / 3d_tube_nonpitched_tube.mat,
// Overdrive phrases 3d_tube_spotlight.mat [C data: the materials; I: the shape].
void VocalTrackView::drawTubes(gfx::MaterialRenderer& mr, const VocalTrack& track, const State& s) {
    const scene::Mesh* tmpl = obj("now_bar.mesh") ? obj("now_bar.mesh")->as<scene::Mesh>() : nullptr;
    if (!tmpl) return;
    auto mat = [&](const char* n) { return obj(n) ? obj(n)->as<scene::Mat>() : nullptr; };
    const scene::Mat* mats[3] = {mat("3d_tube_pitched.mat"), mat("3d_tube_nonpitched_tube.mat"), mat("3d_tube_spotlight.mat")};
    verts_.clear(), indices_.clear();
    std::vector<std::pair<int, int>> ranges[3];  // per material: first index, count
    static const float tubeH = SDL_getenv("GD08_TUBE_H") ? float(std::atof(SDL_getenv("GD08_TUBE_H"))) : 0.1f;
    const float half = tubeH * (pitchHiY_ - pitchLoY_) / 1.8f;  // the tube's half height [I]
    const float y = tubeZ_;
    auto quad = [&](int kind, float x0, float x1, float z0, float z1, float u0, float u1) {
        if (verts_.size() / 16 + 4 > 65000) return;
        const uint16_t b = uint16_t(verts_.size() / 16);
        const float q[4][4] = {{x0, z0, u0, 1}, {x1, z0, u1, 1}, {x1, z1, u1, 0}, {x0, z1, u0, 0}};
        static const bool swapUv = SDL_getenv("GD08_TUBE_UV") != nullptr;  // development aid
        for (const auto& v : q) verts_.insert(verts_.end(), {v[0], y, v[1], 0, -1, 0, 1, 1, 1, 1, swapUv ? v[3] : v[2], swapUv ? v[2] : v[3], 1, 0, 0, 1});
        const int first = int(indices_.size());
        for (uint16_t k : {0, 1, 2, 0, 2, 3}) indices_.push_back(uint16_t(b + k));
        ranges[kind].push_back({first, 6});
    };
    const float mid = 0.5f * (pitchLoY_ + pitchHiY_);
    for (size_t i = 0; i < track.notes.size(); ++i) {
        const VocalNote& n = track.notes[i];
        if (n.ms + n.durationMs < s.t - 1500) continue;
        if (n.ms > s.t + kAheadMs) break;
        const float x0 = std::max(leftX_, xOf(n.ms, s.t)), x1 = std::min(rightX_, xOf(n.ms + std::max(n.durationMs, 60.0f), s.t));
        if (x1 <= x0) continue;
        const bool od = n.phrase >= 0 && size_t(n.phrase) < track.phrases.size() && track.phrases[size_t(n.phrase)].overdrive;
        int kind = n.unpitched ? 1 : od ? 2 : 0;
        if (!mats[kind]) kind = 0;
        const float z = n.unpitched ? mid : pitchZ(float(n.pitch));
        // The texture's ends are the tube's round caps (its middle column
        // the body): caps a tube-height long at each end [I].
        const float cap = std::min(2 * half, 0.5f * (x1 - x0));
        quad(kind, x0, x0 + cap, z - half, z + half, 0.0f, 0.5f);
        quad(kind, x0 + cap, x1 - cap, z - half, z + half, 0.5f, 0.5f);
        quad(kind, x1 - cap, x1, z - half, z + half, 0.5f, 1.0f);
        // A slide ("+") joins the previous note's end to this one's start [I].
        if (n.text == "+" && i > 0 && !n.unpitched && !track.notes[i - 1].unpitched) {
            const VocalNote& p = track.notes[i - 1];
            const float px = xOf(p.ms + p.durationMs, s.t), pz = pitchZ(float(p.pitch));
            if (px < x0) quad(kind, std::max(leftX_, px), x0, std::min(pz, z) - half, std::max(pz, z) + half, 0.5f, 0.5f);
        }
        ++notesDrawn_;
    }
    if (indices_.empty()) return;
    if (!tubeMesh_) tubeMesh_ = std::make_unique<gfx::DynamicMesh>(cache_->device());
    const gfx::GpuMesh all = tubeMesh_->upload(verts_, indices_);
    setEnv(mr);
    for (int k = 0; k < 3; ++k)
        for (const auto& [first, count] : ranges[k]) {
            if (!mats[k]) continue;
            gfx::GpuMesh part = all;
            part.firstIndex = first, part.indexCount = count;
            gfx::drawMesh(mr, *cache_, *tmpl, gfx::Mat4::identity(), &pose_, mats[k], nullptr, &part);
        }
}

// The lyrics scroll with their notes (RB2's scrolling style): each word at
// its note's x, word.txt's (unpitched_word.txt's for talkies) font, size and
// height [C data]; the phrase being sung white, its sung words lit, the
// others dimmed [I: the colours].
void VocalTrackView::drawLyrics(gfx::MaterialRenderer& mr, const VocalTrack& track, const VocalPlayer& judge, const State& s) {
    const scene::Text* word = obj("word.txt") ? obj("word.txt")->as<scene::Text>() : nullptr;
    const scene::Text* talky = obj("unpitched_word.txt") ? obj("unpitched_word.txt")->as<scene::Text>() : nullptr;
    if (!word) return;
    const int cur = judge.phraseAt(s.t);
    const scene::Xfm ww = pose_.world(word);
    const scene::Xfm tw = talky ? pose_.world(talky) : ww;
    // A word never overlaps the one before it in its phrase: it starts at its
    // note or after that word and a space [I: RB2 spreads crowded words so].
    float pen = -1e9f;
    int penPhrase = -2;
    for (size_t i = 0; i < track.notes.size(); ++i) {
        const VocalNote& n = track.notes[i];
        if (n.ms + n.durationMs < s.t - 1500) continue;
        if (n.ms > s.t + kAheadMs) break;
        if (n.text.empty() || n.text == "+") continue;
        float x = xOf(n.ms, s.t);
        if (n.phrase != penPhrase) pen = -1e9f, penPhrase = n.phrase;
        x = std::max(x, pen);
        if (x > rightX_) continue;
        std::string w = n.text;
        if (!w.empty() && (w.back() == '#' || w.back() == '^')) w.pop_back();  // the talky / slop marks
        if (w.empty()) continue;
        // A word split over notes keeps its hyphen ("dif-" "ference") [I].
        const bool sung = n.ms <= s.t;
        const bool inCur = n.phrase == cur && cur >= 0;
        static const float kHidden[4] = {0, 0, 0, 0};
        static const float kSung[4] = {0.45f, 0.82f, 1.0f, 1.0f}, kNow[4] = {1, 1, 1, 1}, kLater[4] = {0.7f, 0.7f, 0.72f, 0.9f};
        const float* tint = inCur ? (sung ? kSung : kNow) : sung ? kLater : kNow;
        const bool tk = n.unpitched && talky;
        scene::Xfm at = tk ? tw : ww;
        at.pos[0] = x;
        const float wd = drawText(mr, &n, tk ? *talky : *word, w, at, x < leftX_ ? kHidden : tint);
        pen = x + wd + (n.joinNext ? 0.0f : 0.3f * (tk ? talky : word)->size);
        if (x >= leftX_) ++lyricsDrawn_;
    }
}
