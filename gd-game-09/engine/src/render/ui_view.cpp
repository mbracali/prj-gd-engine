// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/ui_view.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <functional>
#include <set>

#include "data/bytes.h"
#include "data/game_data.h"
#include "render/draw_order.h"
#include "render/particles.h"
#include "render/rb_prop_anim.h"
#include "render/ui_cloth.h"
#include "scene/bitmap.h"
#include "scene/milo.h"
#include "scene/ui_objects.h"

namespace gfx {

namespace {

constexpr float kUiFovDeg = 34.516f, kUiCamY = -768, kUiNear = 1, kUiFar = 1000;

scene::Xfm scaleXfm(float sx, float sy, float sz) {
    scene::Xfm x;
    x.rot = {sx, 0, 0, 0, sy, 0, 0, 0, sz};
    return x;
}

scene::Xfm moveXfm(float x, float y, float z) {
    scene::Xfm m;
    m.pos = {x, y, z};
    return m;
}

const char* stateKey(scene::UiState s) {
    switch (s) {
    case scene::UiState::Focused: return "focused";
    case scene::UiState::Disabled: return "disabled";
    case scene::UiState::Selecting: return "selecting";
    default: return "normal";
    }
}

// (key a b c) -> {a, b, c}.
bool rgbOf(const ::DataNode* n, float out[3]) {
    if (!n || n->children.size() < 4) return false;
    for (int k = 0; k < 3; ++k) {
        const ::DataNode& c = n->children[size_t(k + 1)];
        if (c.type != ::DataNode::Type::Int && c.type != ::DataNode::Type::Float) return false;
        out[k] = c.type == ::DataNode::Type::Float ? c.f : float(c.i);
    }
    return true;
}

}  // namespace

// A label's laid-out text, kept until its string changes.
struct UiView::LabelText {
    std::string str;
    const scene::Font* font = nullptr;
    TextLayout layout;
    std::array<float, 2> fit{1, 1};
};

UiView::UiView(const GameData& data, scene::MiloLibrary& library, const scene::UiStyles& styles, const scene::Locale& locale,
               SceneCache& cache)
    : data_(data), lib_(library), styles_(styles), locale_(locale), cache_(cache), texts_(cache) {}

UiView::~UiView() {
    if (renderTarget_.id) cache_.device().destroyTarget(renderTarget_);
    for (auto& [o, t] : rdTargets_) cache_.device().destroyTarget(t);
}

namespace {
using scene::recordNames;
// A RenderDir record's RndTransformable (rev 9: local then world 3x4
// matrices, both with unit rows): the first such block in the record [I:
// found by its shape; the RenderDir class is not decoded].
bool renderDirXfm(const Bytes& r, scene::Xfm& out) {
    auto f = [&](size_t p) {
        const uint32_t b = uint32_t(r[p]) << 24 | uint32_t(r[p + 1]) << 16 | uint32_t(r[p + 2]) << 8 | r[p + 3];
        float v;
        std::memcpy(&v, &b, 4);
        return v;
    };
    for (size_t i = 0; i + 4 + 96 <= r.size(); ++i) {
        if (r[i] != 0 || r[i + 1] != 0 || r[i + 2] != 0 || r[i + 3] != 9) continue;
        bool ok = true;
        float m[24];
        for (int k = 0; k < 24 && ok; ++k) {
            m[k] = f(i + 4 + size_t(k) * 4);
            ok = std::isfinite(m[k]) && std::fabs(m[k]) < 1e6f;
        }
        for (int mat = 0; mat < 2 && ok; ++mat)
            for (int row = 0; row < 3 && ok; ++row) {
                const float* q = m + mat * 12 + row * 3;
                const float l = q[0] * q[0] + q[1] * q[1] + q[2] * q[2];
                ok = std::fabs(l - 1.0f) < 0.02f;
            }
        if (!ok) continue;
        for (size_t k = 0; k < 9; ++k) out.rot[k] = m[k];
        out.pos = {m[9], m[10], m[11]};
        return true;
    }
    return false;
}

// kFitEllipsis (fit_type 3: system/run/config macros.dta kFitWrap 0,
// kFitStretched 1, kFitJust 2, kFitEllipsis 3; ui_objects.dta's UILabel
// "preserve_trunc_text ... after truncation with kFitEllipsis") [C data]:
// the text keeps its size; one wider than the label's width is cut and ends
// in "..." [I: cut at a character, the dots inside the width]. RB2's song
// list names (list_song_select_browser.milo song.lbl: fit 3, width 310)
// were scaled to the width ("Alive" stretched across the row).
constexpr uint32_t kFitEllipsis = 3;
TextLayout ellipsisLayout(const FontMetrics& fm, const std::string& str, const TextStyle& st, float width) {
    TextLayout l = layoutText(&fm, str, st);
    if (!(width > 0) || l.maxWidth() <= width) return l;
    // Character starts (UTF-8 lead bytes), cut from the end.
    std::vector<size_t> starts;
    for (size_t i = 0; i < str.size(); ++i)
        if ((static_cast<unsigned char>(str[i]) & 0xC0) != 0x80) starts.push_back(i);
    for (size_t n = starts.size(); n-- > 1;) {
        std::string s = str.substr(0, starts[n]);
        while (!s.empty() && s.back() == ' ') s.pop_back();
        TextLayout t = layoutText(&fm, s + "...", st);
        if (t.maxWidth() <= width) return t;
    }
    return layoutText(&fm, "...", st);
}
}  // namespace

int UiView::clothPolls() const { return cloth_ ? cloth_->polls() : 0; }

bool UiView::drawRenderDir3d(MaterialRenderer& r) {
    const scene::Directory& outer = milo_->root();
    // The RenderDir's own pollables (the cloth: CharTransCopy, CharHair),
    // once a frame before it draws [C data; the 60 Hz step: rig.cpp].
    if (!clothChecked_) {
        clothChecked_ = true;
        cloth_ = UiCloth::make(outer, cache_.device());
        // The RenderDir's own RndTransformable (its record keeps RndDir rev
        // 10's transform after the ObjectDir part) [C data]: what its
        // objects parented to the directory hang from.
        scene::Xfm dx;
        if (outer.self && renderDirXfm(outer.self->record, dx)) {
            pose_.setDirXfm(&outer, dx);
            if (SDL_getenv("GD09_CLOTHLOG")) SDL_Log("renderdir %s (%s): xfm pos %.1f %.1f %.1f rot %.2f %.2f %.2f", outer.name.c_str(), milo_->path().c_str(), double(dx.pos[0]), double(dx.pos[1]), double(dx.pos[2]), double(dx.rot[0]), double(dx.rot[4]), double(dx.rot[8]));
        } else if (SDL_getenv("GD09_CLOTHLOG")) SDL_Log("renderdir %s (%s): no xfm", outer.name.c_str(), milo_->path().c_str());
    }
    if (cloth_) {
        const double now = double(SDL_GetTicksNS()) / 1e6;
        const double dt = clothLastMs_ < 0 ? 0 : std::clamp(now - clothLastMs_, 0.0, 100.0);
        clothLastMs_ = now;
        cloth_->poll(pose_, dt / 1000.0);
    }
    const scene::Cam* outerCam = nullptr;
    const scene::Environ* outerEnv = nullptr;
    if (outer.self)
        for (const std::string& n : recordNames(outer.self->record)) {
            if (!outerCam) outerCam = outer.find<scene::Cam>(n);
            if (!outerEnv) outerEnv = outer.find<scene::Environ>(n);
        }
    if (!outerCam) return false;
    if (static int logged = 0; SDL_getenv("GD09_CLOTHLOG") && logged++ % 120 == 0) {
        const scene::Xfm cw = pose_.world(outerCam);
        const scene::Trans* ct = transOf(outerCam);
        SDL_Log("renderdir %s: cam %s parent '%s' world %.1f %.1f %.1f fwd %.2f %.2f %.2f fov %.3f", milo_->path().c_str(), outerCam->name.c_str(), ct ? ct->parent.c_str() : "-",
                double(cw.pos[0]), double(cw.pos[1]), double(cw.pos[2]), double(cw.rot[3]), double(cw.rot[4]), double(cw.rot[5]), double(outerCam->yFov));
        if (const scene::Object* pb = outer.find("popup_bg.mesh")) {
            const scene::Xfm pw = pose_.world(pb);
            const scene::Trans* pt = transOf(pb);
            SDL_Log("renderdir %s: popup_bg parent '%s' world %.1f %.1f %.1f", milo_->path().c_str(), pt ? pt->parent.c_str() : "-", double(pw.pos[0]), double(pw.pos[1]), double(pw.pos[2]));
        }
    }
    RenderDevice& dev = cache_.device();
    const TargetId prev = dev.currentTarget();
    int vx, vy, vw, vh;
    dev.currentViewport(vx, vy, vw, vh);
    const LightEnv screenEnv = r.lightEnv();
    const size_t firstHit = hits_.size();
    texRenderedObjs_.clear();
    for (const auto& o : outer.objects) {
        if (o->cls != "TexRenderer") continue;
        const scene::Directory* panel = nullptr;
        const scene::Tex* out = nullptr;
        const scene::Cam* groupCam = nullptr;
        const scene::Object* group = nullptr;
        for (const std::string& n : recordNames(o->record)) {
            if (const scene::Tex* t = outer.find<scene::Tex>(n)) out = t;
            for (const auto& [owner, sub] : outer.subdirs)
                if (sub && (sub->name == n || owner == n)) panel = sub.get();
            if (const scene::Object* x = outer.find(n); x && !x->as<scene::Tex>()) {
                if (const auto* c = x->as<scene::Cam>()) groupCam = groupCam ? groupCam : c;
                else if (!group && !x->as<scene::DirObj>()) group = x;
            }
        }
        // C26: a TexRenderer of the RenderDir's own objects (RB2's rocker
        // maker, charcreator_gender.milo / charcreator_maker.milo:
        // TexRenderer.rndtex draws draw.grp through Cam.cam into
        // cloth_texture.tex, which the swaying popup_bg.mesh shows) [C data]:
        // the group drawn into its texture, not in the RenderDir's own pass.
        // Audit 3 rules 4 §5 (A3-115): tour_world_details.milo (a copy of the
        // maker popup) names no camera in its TexRenderer: event_details.grp
        // goes into cloth_texture.tex through the RenderDir's own Cam.cam, the
        // camera the maker's TexRenderer names [I: rules4 [Q] which camera].
        // GD09_RNDTEXCAM_LEGACY=1: not drawn.
        static const bool rndCamLegacy = SDL_getenv("GD09_RNDTEXCAM_LEGACY") != nullptr;
        const bool noCam = !panel && group && !groupCam && !rndCamLegacy;
        if (noCam) groupCam = outerCam;
        if (!panel && group && groupCam && out && out->width > 0 && out->height > 0) {
            TargetId& t = rdTargets_[o.get()];
            if (!t.id) {
                std::string error;
                t = dev.createTarget(TargetDesc{out->width, out->height, true, TargetFormat::RGBA8}, error);
                if (!t.id) continue;
            }
            texRenderedObjs_.insert(group);
            if (SDL_getenv("GD09_CLOTHLOG") && cloth_ && cloth_->polls() % 60 == 1)
                SDL_Log("texrenderer %s: %s (showing %d) through %s into %s %dx%d", o->name.c_str(), group->name.c_str(), pose_.showing(group) ? 1 : 0, groupCam->name.c_str(),
                        out->name.c_str(), out->width, out->height);
            dev.setTarget(t);
            dev.setViewport(0, 0, out->width, out->height);
            const float clear[4] = {0, 0, 0, 0};
            dev.clear(clear, true);
            Camera ic = defaultCamera();
            ic.world = toMat4(pose_.world(groupCam));
            ic.yFov = groupCam->yFov, ic.nearPlane = groupCam->nearPlane, ic.farPlane = groupCam->farPlane;
            // Audit 3 rules 5 §1 (A3-115): through Cam.cam the popup's frame
            // filled 41 % of cloth_texture.tex's width and the VIEW SETLIST
            // popup drew 214 px wide (x 290..504) against the original's 340
            // (x 262..602, fa/orig/nC/g06): the content is 1.556x larger in
            // the original's texture [M], the frame centred on the cloth. A
            // TexRenderer naming no camera: the RenderDir's camera, its view
            // narrowed by 1.556 and moved across and up onto the group's origin
            // (SETLIST y 169..197 against 176..205, the frame bottom 534
            // against 549, the frame width 337 against 340) [M: fitted to g06; I: which camera the original uses is not
            // read]. GD09_RNDTEXFIT_LEGACY=1: Cam.cam as it stands.
            static const bool fitLegacy = SDL_getenv("GD09_RNDTEXFIT_LEGACY") != nullptr;
            // Audit 3 rules6 §2.1 [T]: a TexRenderer whose camera field is
            // empty renders through a DEFAULT camera: at the world origin, no
            // rotation (looking down +y, +z up), near 1, far 1000, y FOV
            // 0.6024 rad, aspect = the output texture's, no off-centre shift
            // (tour_world_details' event_details.grp sits 1000 in front of
            // it). It replaces batch 7's fit above. GD09_RNDTEXDEFCAM_LEGACY=1:
            // batch 7's fitted Cam.cam.
            static const bool defCamLegacy = SDL_getenv("GD09_RNDTEXDEFCAM_LEGACY") != nullptr;
            if (noCam && !fitLegacy && !defCamLegacy) {
                ic.world = Mat4::identity();
                ic.yFov = 0.6024f, ic.nearPlane = 1.0f, ic.farPlane = 1000.0f;
            } else if (noCam && !fitLegacy) {
                const float zoom = SDL_getenv("GD09_RNDTEXZOOM") ? float(std::atof(SDL_getenv("GD09_RNDTEXZOOM"))) : 1.556f;
                ic.yFov = 2.0f * std::atan(std::tan(ic.yFov * 0.5f) / std::max(0.1f, zoom));
                const scene::Xfm gw = pose_.world(group);
                scene::Xfm cw = pose_.world(groupCam);
                cw.pos[0] = gw.pos[0], cw.pos[2] = gw.pos[2];
                ic.world = toMat4(cw);
            }
            ic.aspect = float(out->width) / float(out->height);
            r.setFrame(ic, screenEnv, out->width, out->height);
            viewProj_ = ic.viewProj(false);
            r.forceAlphaWrite = true;
            // The group the milo hides (draw.grp: showing off, so that only
            // the texture shows it) draws into the texture [I: RB's
            // TexRenderer draws its target whatever its showing].
            const bool wasShowing = pose_.showing(group);
            pose_.setShowing(group, true);
            drawingInto_ = group;
            drawObject(r, *group, 0);
            drawingInto_ = nullptr;
            pose_.setShowing(group, wasShowing);
            r.forceAlphaWrite = false;
            for (const auto& m : outer.objects)
                if (auto* mat = m->as<scene::Mat>(); mat && mat->diffuseTex == out->name) {
                    ScenePose::MatState& st = pose_.matState(mat);
                    st.texId = dev.targetTexture(t);
                    st.flipV = true;
                }
            continue;
        }
        if (!panel || !out || out->width <= 0 || out->height <= 0) continue;
        texRendered_.insert(panel);
        const bool hidden = hiddenScopes_.count(panel->name) > 0;
        for (const auto& m : outer.objects)
            if (const auto* mesh = m->as<scene::Mesh>())
                if (const scene::Mat* mat = findMat(*mesh, mesh->mat); mat && mat->diffuseTex == out->name) pose_.setShowing(mesh, !hidden);
        if (hidden) continue;
        TargetId& t = rdTargets_[o.get()];
        if (!t.id) {
            std::string error;
            t = dev.createTarget(TargetDesc{out->width, out->height, true, TargetFormat::RGBA8}, error);
            if (!t.id) continue;
        }
        dev.setTarget(t);
        dev.setViewport(0, 0, out->width, out->height);
        const float clear[4] = {0, 0, 0, 0};
        dev.clear(clear, true);
        Camera ic = defaultCamera();
        LightEnv env = screenEnv;
        if (const auto* own = panel->self ? panel->self->as<scene::DirObj>() : nullptr) {
            if (own->hasPanel)
                if (const scene::Cam* c = panel->find<scene::Cam>(own->panel.cam)) {
                    ic.world = toMat4(pose_.world(c));
                    ic.yFov = c->yFov, ic.nearPlane = c->nearPlane, ic.farPlane = c->farPlane;
                }
            if (own->hasRnd)
                if (const scene::Environ* e = panel->find<scene::Environ>(own->rnd.environment)) env = cache_.lightEnv(*e, &pose_);
        }
        ic.aspect = float(out->width) / float(out->height);
        r.setFrame(ic, env, out->width, out->height);
        viewProj_ = ic.viewProj(false);
        r.forceAlphaWrite = true;
        drawRoots(r, *panel);
        r.forceAlphaWrite = false;
        for (const auto& m : outer.objects)
            if (auto* mat = m->as<scene::Mat>(); mat && mat->diffuseTex == out->name) {
                ScenePose::MatState& st = pose_.matState(mat);
                st.texId = dev.targetTexture(t);
                st.flipV = true;
            }
    }
    dev.setTarget(prev);
    dev.setViewport(vx, vy, vw, vh);
    dev.clear(nullptr, true);
    Camera oc;
    oc.world = toMat4(pose_.world(outerCam));
    oc.yFov = outerCam->yFov, oc.nearPlane = outerCam->nearPlane, oc.farPlane = outerCam->farPlane;
    r.setFrame(oc, outerEnv ? cache_.lightEnv(*outerEnv, &pose_) : screenEnv, vw, vh);
    viewProj_ = oc.viewProj(false);
    const size_t texHits = hits_.size();
    drawRoots(r, outer);
    // The texture's hits (the list's rows) to where the cloth shows them:
    // its texture over the cloth mesh's screen bounds [I: the sway's bend
    // is left out].
    if (cloth_ && clothX1_ > clothX0_)
        for (size_t i = firstHit; i < texHits; ++i) {
            Hit& h = hits_[i];
            const float sx = (clothX1_ - clothX0_) / 1280.0f, sy = (clothY1_ - clothY0_) / 720.0f;
            h.x0 = clothX0_ + h.x0 * sx, h.x1 = clothX0_ + h.x1 * sx, h.y0 = clothY0_ + h.y0 * sy, h.y1 = clothY0_ + h.y1 * sy;
        }
    return true;
}

// A panel's own TexRenderers (RndTexRenderer: draw, cam, output_texture,
// in its record's order [C data: song_select_details.milo's three]): the
// drawn object through the camera into the texture, which the materials
// naming that texture then show (store_details_render.mat on the details
// card). A renderer naming an inline panel (store_shortcut_render: the
// shortcut list) draws it through that panel's own camera. The drawn
// objects draw only into their textures [I: as RB's song list RenderDir].
void UiView::drawPanelTexRenderers(MaterialRenderer& r) {
    texRenderedObjs_.clear();
    if (!milo_ || milo_->root().cls == "RenderDir") return;
    const scene::Directory& root = milo_->root();
    // C26: a PanelDir's cloth (tour_band_sel.milo, tour_name_band.milo:
    // CharHair over popup_bg.mesh's bones) [C data] sways as a RenderDir's
    // does (drawRenderDir3d); unskinned, its bones' bind pose filled the screen.
    // A cloth panel: a CharHair, a TexRenderer and the cloth's bones (bone_01.mesh ...).
    bool clothPanel = false, hair = false, texRnd = false;
    for (const auto& o : root.objects) hair = hair || o->cls == "CharHair", texRnd = texRnd || o->cls == "TexRenderer";
    clothPanel = hair && texRnd && root.find("bone_01.mesh");
    if (!clothChecked_) {
        clothChecked_ = true;
        if (clothPanel) cloth_ = UiCloth::make(root, cache_.device());
    }
    if (cloth_) {
        const double now = double(SDL_GetTicksNS()) / 1e6;
        const double dt = clothLastMs_ < 0 ? 0 : std::clamp(now - clothLastMs_, 0.0, 100.0);
        clothLastMs_ = now;
        cloth_->poll(pose_, dt / 1000.0);
    }
    // RB2's UIPicture (rev 1: tex_file, then the panel's mesh that shows it,
    // before the UIComponent [C data: song_select_details.milo's
    // album_art.pic, "image/blank_album_art_keep.png", "album.mesh"]): the
    // picture's texture on that mesh's material (set tex_file changes it).
    for (const auto& o : root.objects) {
        if (!o->as<scene::UIPicture>() || o->record.size() < 12) continue;
        const Bytes& rec = o->record;
        auto u32 = [&](size_t p) { return uint32_t(rec[p]) << 24 | uint32_t(rec[p + 1]) << 16 | uint32_t(rec[p + 2]) << 8 | rec[p + 3]; };
        // C4: The Beatles' UIPicture is rev 2, the same two strings first
        // (album_art.pic: "../image/blank_album_art_keep.png", "album.mesh")
        // [C data]; read as rev 1 (its mesh showed no texture: a black square
        // on the song list). GD09_PICTURE2_LEGACY=1: rev 1 only.
        static const bool pic2Legacy = SDL_getenv("GD09_PICTURE2_LEGACY") != nullptr;
        if (u32(0) != 1 && (pic2Legacy || u32(0) != 2)) continue;
        size_t p = 4;
        auto str = [&](std::string& out) {
            if (p + 4 > rec.size()) return false;
            const uint32_t n = u32(p);
            if (n > 256 || p + 4 + n > rec.size()) return false;
            out.assign(reinterpret_cast<const char*>(rec.data() + p + 4), n);
            p += 4 + n;
            return true;
        };
        std::string file, meshName;
        if (!str(file) || !str(meshName)) continue;
        if (auto it = findKeyed(pictureHook_, *o); it != pictureHook_.end() && !it->second) continue;  // set_hook_tex FALSE (card C20)
        if (auto it = findKeyed(pictureTex_, *o); it != pictureTex_.end()) file = it->second;
        const scene::Mesh* mesh = root.find<scene::Mesh>(meshName);
        const scene::Mat* mat = mesh ? findMat(*mesh, mesh->mat) : nullptr;
        if (!mat) continue;
        if (const scene::Tex* tex = textureFile(file)) pose_.matState(mat).tex = tex;
        else problem(o->name + ": no texture file " + file);
        // C4: The Beatles' picture mesh is hidden in the milo
        // (song_select_details.milo's album.mesh) and shows as its picture
        // does [I: UIPicture draws its hooked mesh]; the art was never drawn.
        // GD09_PICTURE2_LEGACY=1: the mesh's own showing.
        if (!pic2Legacy && u32(0) == 2 && !pose_.showing(mesh) && pose_.showing(o.get())) pose_.setShowing(mesh, true);
    }
    struct Job {
        const scene::Object* rnd = nullptr;
        const scene::Object* what = nullptr;
        const scene::Cam* cam = nullptr;
        const scene::Tex* out = nullptr;
    };
    std::vector<Job> jobs;
    for (const auto& o : root.objects) {
        if (o->cls != "TexRenderer") continue;
        Job j;
        j.rnd = o.get();
        for (const std::string& n : recordNames(o->record)) {
            const scene::Object* x = root.find(n);
            if (!x) continue;
            if (const auto* t = x->as<scene::Tex>()) {
                // C39: a 0x0 Tex without a file (main.milo's projection.tex,
                // type 0x22) is a target sized at run time (rtSize).
                if (!j.out && t->bitmap.empty() && ((t->width > 0 && t->height > 0) || t->file.empty())) j.out = t;
            } else if (const auto* c = x->as<scene::Cam>()) {
                if (!j.cam) j.cam = c;
            } else if (!j.what) {
                j.what = x;
            }
        }
        // An inline panel: its own camera.
        if (j.what && !j.cam && j.what->as<scene::DirObj>())
            for (const auto& [owner, sub] : root.subdirs)
                if (sub && owner == j.what->name) {
                    if (const auto* own = sub->self ? sub->self->as<scene::DirObj>() : nullptr; own && own->hasPanel) j.cam = sub->find<scene::Cam>(own->panel.cam);
                    // Else the panel's one camera (song_select_shortcut's shortcut.cam) [I].
                    for (size_t k = 0; !j.cam && k < sub->objects.size(); ++k) j.cam = sub->objects[k]->as<scene::Cam>();
                }
        if (SDL_getenv("GD09_RNDTEX_LOG")) {
            std::string names;
            for (const std::string& n : recordNames(o->record)) names += n + ",";
            SDL_Log("rndtex %s: [%s] what %s cam %s out %s", o->name.c_str(), names.c_str(), j.what ? j.what->name.c_str() : "-", j.cam ? j.cam->name.c_str() : "-", j.out ? j.out->name.c_str() : "-");
            for (const auto& x : root.objects)
                if (const auto* l = x->as<scene::Light>(); l && l->type == 3) SDL_Log("rndtex: light %s type 3 texture '%s' range %.0f", l->name.c_str(), l->texture.c_str(), double(l->range));
        }
        if (j.what && j.cam && j.out) jobs.push_back(j), texRenderedObjs_.insert(j.what);
    }
    if (jobs.empty()) return;
    RenderDevice& dev = cache_.device();
    const TargetId prev = dev.currentTarget();
    int vx, vy, vw, vh;
    dev.currentViewport(vx, vy, vw, vh);
    const Camera savedCam = r.camera();
    const LightEnv savedEnv = r.lightEnv();
    const int savedW = r.viewportW(), savedH = r.viewportH();
    const TextureId savedDepth = r.sceneDepth();
    const Mat4 savedVp = viewProj_;
    const size_t firstHit = hits_.size(), firstProbe = textProbes_.size();
    std::vector<Hit> mapped;
    // C26: a cloth panel's TexRenderer group (tour_band_sel.milo's
    // tour_band_sel.grp, tour_name_band.milo's tour_name_band.grp: the milo
    // hides it, so that only the cloth's texture shows it) [C data] draws
    // into its texture whatever its showing [I: RB's TexRenderer].
    // C39 (GAP-008): a target the data leaves at 0x0 is drawn at 256 x 256
    // [I: a size of ours; the projector's soft colour needs no more].
    auto rtSize = [](const scene::Tex* t, int& w, int& h) {
        w = t->width > 0 ? t->width : 256;
        h = t->height > 0 ? t->height : 256;
    };
    for (const Job& j : jobs) {
        // A hidden mesh drawn through its geometry owner (projection.rndtex
        // draws background_projection_target.mesh, showing 0, 0 vertices) is
        // drawn into the texture all the same [I].
        const auto* whatMesh = j.what->as<scene::Mesh>();
        const bool runtimeTarget = whatMesh && whatMesh->verts.empty() && !whatMesh->geomOwner.empty() && whatMesh->geomOwner != whatMesh->name;
        // A hidden player slot (setScopeShowing): no texture, its meshes hidden.
        const bool hidden = hiddenScopes_.count(j.what->name) > 0;
        for (const auto& m : root.objects)
            if (const auto* mesh = m->as<scene::Mesh>())
                if (const scene::Mat* mat = findMat(*mesh, mesh->mat); mat && mat->diffuseTex == j.out->name && hidden) pose_.setShowing(mesh, false);
        if (hidden) continue;
        const size_t jobHit = hits_.size();
        TargetId& t = rdTargets_[j.rnd];
        if (!t.id) {
            std::string error;
            int tw, th;
            rtSize(j.out, tw, th);
            t = dev.createTarget(TargetDesc{tw, th, true, TargetFormat::RGBA8}, error);
            if (!t.id) {
                problem(j.rnd->name + ": " + error);
                continue;
            }
        }
        int outW, outH;
        rtSize(j.out, outW, outH);
        dev.setTarget(t);
        dev.setViewport(0, 0, outW, outH);
        const float clear[4] = {0, 0, 0, 0};
        dev.clear(clear, true);
        Camera ic = defaultCamera();
        ic.world = toMat4(pose_.world(j.cam));
        ic.yFov = j.cam->yFov, ic.nearPlane = j.cam->nearPlane, ic.farPlane = j.cam->farPlane;
        ic.aspect = float(outW) / float(outH);
        r.setFrame(ic, savedEnv, outW, outH);
        viewProj_ = ic.viewProj(false);
        r.forceAlphaWrite = true;
        drawingInto_ = j.what;
        const bool wasShowing = pose_.showing(j.what);
        if (clothPanel || runtimeTarget) pose_.setShowing(j.what, true);
        drawObject(r, *j.what, 0);
        if (clothPanel || runtimeTarget) pose_.setShowing(j.what, wasShowing);
        pose_.setTexTarget(j.out, dev.targetTexture(t));
        drawingInto_ = nullptr;
        r.forceAlphaWrite = false;
        // The materials showing the texture: their own diffuse_tex, or one a
        // script set ({album.mat set diffuse_tex song_setlist_render.tex},
        // RB2 song_select.dta init_setlist_mode, card C20); a material set
        // to another texture since lets go of the target.
        for (const auto& m : root.objects)
            if (auto* mat = m->as<scene::Mat>()) {
                const ScenePose::MatState* cur = pose_.mat(mat);
                const bool scripted = cur && cur->tex == j.out;
                if ((mat->diffuseTex == j.out->name && (!cur || !cur->tex)) || scripted) {
                    ScenePose::MatState& st = pose_.matState(mat);
                    st.texId = dev.targetTexture(t);
                    st.flipV = true;
                } else if (cur && cur->texId.id == dev.targetTexture(t).id) {
                    ScenePose::MatState& st = pose_.matState(mat);
                    st.texId = {}, st.flipV = false;
                }
            }
        // The clicks drawn into the texture (seldiff's slot buttons) to
        // where it shows: the texture's picture over the screen bounds of
        // the shown meshes drawing it [I: their UVs span the texture; a
        // banner's sway is left out].
        float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
        for (const auto& m : root.objects)
            if (const auto* mesh = m->as<scene::Mesh>(); mesh && !mesh->verts.empty() && pose_.showing(mesh))
                if (const scene::Mat* mat = findMat(*mesh, mesh->mat); mat && mat->diffuseTex == j.out->name) {
                    const Mat4 w = toMat4(pose_.world(mesh));
                    for (const scene::MeshVertex& v : mesh->verts) {
                        const Vec3 p = w.transformPoint({v.pos[0], v.pos[1], v.pos[2]});
                        const Mat4& q = savedVp;
                        const float cw = q.at(3, 0) * p.x + q.at(3, 1) * p.y + q.at(3, 2) * p.z + q.at(3, 3);
                        if (cw <= 1e-4f) continue;
                        const float sx = ((q.at(0, 0) * p.x + q.at(0, 1) * p.y + q.at(0, 2) * p.z + q.at(0, 3)) / cw + 1) * 640.0f;
                        const float sy = (1 - (q.at(1, 0) * p.x + q.at(1, 1) * p.y + q.at(1, 2) * p.z + q.at(1, 3)) / cw) * 360.0f;
                        bx0 = std::min(bx0, sx), bx1 = std::max(bx1, sx), by0 = std::min(by0, sy), by1 = std::max(by1, sy);
                    }
                }
        if (bx1 > bx0 && by1 > by0)
            for (size_t i = jobHit; i < hits_.size(); ++i) {
                Hit h = hits_[i];
                const float sx = (bx1 - bx0) / 1280.0f, sy = (by1 - by0) / 720.0f;
                h.x0 = bx0 + h.x0 * sx, h.x1 = bx0 + h.x1 * sx, h.y0 = by0 + h.y0 * sy, h.y1 = by0 + h.y1 * sy;
                mapped.push_back(h);
            }
    }
    dev.setTarget(prev);
    dev.setViewport(vx, vy, vw, vh);
    r.setFrame(savedCam, savedEnv, savedW, savedH, savedDepth);
    viewProj_ = savedVp;
    // What drew into a texture is no screen text; its clicks where it shows.
    hits_.resize(firstHit);
    hits_.insert(hits_.end(), mapped.begin(), mapped.end());
    // C26: a cloth panel's texts (its whole content) stay probed, as a
    // RenderDir's banner's do (indirect: into a texture).
    if (clothPanel)
        for (size_t i = firstProbe; i < textProbes_.size(); ++i) textProbes_[i].indirect = true;
    else
        textProbes_.resize(firstProbe);
}

void UiView::drawRoots(MaterialRenderer& r, const scene::Directory& root) {
    std::set<std::string> held;
    addDrawChildren(root, held);
    std::vector<const scene::Object*> roots;
    for (const auto& o : root.objects)
        if (!held.count(o->name) && (drawOf(o.get()) || o->as<scene::Text>())) roots.push_back(o.get());
    gfx::sortDraws(roots);
    for (const scene::Object* o : roots) drawObject(r, *o, 0);
}

void UiView::problem(const std::string& what) {
    if (std::find(problems_.begin(), problems_.end(), what) == problems_.end()) {
        problems_.push_back(what);
        static const bool log = SDL_getenv("GD09_UILOG") != nullptr;
        if (log) SDL_Log("ui view: %s", what.c_str());
    }
}

scene::Milo* UiView::resource(const std::string& rel) {
    if (rel.empty()) return nullptr;
    const std::string path = scene::UiStyles::resourcePath(data_, rel);
    if (!data_.exists(path)) {
        problem("missing resource " + path);
        return nullptr;
    }
    try {
        scene::Milo& m = lib_.load(path);
        linkSubdirs(m, 0);
        return &m;
    } catch (const std::exception& e) {
        problem(path + ": " + e.what());
        return nullptr;
    }
}

std::vector<scene::Milo*> UiView::linkSubdirs(scene::Milo& milo, int depth) {
    std::vector<scene::Milo*> out;
    const auto* own = milo.root().self ? milo.root().self->as<scene::DirObj>() : nullptr;
    if (!own || depth > 4) return out;
    for (const std::string& sub : own->objectDir.subdirs) {
        const std::string p = scene::findMiloRelative(data_, milo.path(), sub);
        if (!data_.exists(p)) {
            problem("missing subdirectory " + p);
            continue;
        }
        try {
            scene::Milo& m = lib_.load(p);
            auto& linked = milo.root().linked;
            if (std::find(linked.begin(), linked.end(), &m.root()) == linked.end()) {
                linked.push_back(&m.root());
                linkSubdirs(m, depth + 1);
            }
            out.push_back(&m);
        } catch (const std::exception& e) {
            problem(p + ": " + e.what());
        }
    }
    // The inline proxied directories' own subdirectories (pat_rock_3.milo's
    // waves_skulls_03 names waves_skulls_2_common.milo, which holds the
    // skulls' textures; seldiff's slots name seldiffpart_common.milo).
    std::function<void(scene::Directory&, int)> inlineSubs = [&](scene::Directory& d, int level) {
        if (level > 4) return;
        for (auto& [owner, sub] : d.subdirs) {
            if (!sub) continue;
            if (const auto* so = sub->self ? sub->self->as<scene::DirObj>() : nullptr)
                for (const std::string& name : so->objectDir.subdirs) {
                    const std::string p = scene::findMiloRelative(data_, milo.path(), name);
                    if (!data_.exists(p)) continue;
                    try {
                        scene::Milo& m = lib_.load(p);
                        if (std::find(sub->linked.begin(), sub->linked.end(), &m.root()) == sub->linked.end()) sub->linked.push_back(&m.root());
                    } catch (const std::exception& e) {
                        problem(p + ": " + e.what());
                    }
                }
            inlineSubs(*sub, level + 1);
        }
    };
    if (depth == 0) inlineSubs(milo.root(), 0);
    return out;
}

const scene::Tex* UiView::textureFile(const std::string& rel) {
    if (rel.empty()) return nullptr;
    if (auto it = miloTexFiles_.find(rel); it != miloTexFiles_.end()) return it->second;
    if (auto it = texFiles_.find(rel); it != texFiles_.end()) return it->second.get();
    // "milo:<milo path>#<tex>": a Tex object of a milo (audit 3 rules 5 §2:
    // ui/tour/tour_default_logo.milo's Tex.tex, the shared default band logo),
    // the milo loaded once and kept by the library.
    if (rel.rfind("milo:", 0) == 0) {
        const size_t hash = rel.find('#');
        const std::string path = rel.substr(5, hash == std::string::npos ? std::string::npos : hash - 5);
        const std::string name = hash == std::string::npos ? std::string("Tex.tex") : rel.substr(hash + 1);
        const scene::Tex* t = nullptr;
        try {
            t = lib_.load(scene::UiStyles::resourcePath(data_, path)).root().find<scene::Tex>(name);
        } catch (const std::exception& e) {
            problem(path + ": " + e.what());
        }
        if (!t) problem(rel + ": no such texture");
        texFiles_[rel] = nullptr;
        miloTexFiles_[rel] = t;
        return t;
    }
    // "image/og/x.bmp" -> "ui/image/og/gen/x.bmp_xbox" (og -> ng as for milos).
    // RB2's scripts also name them from the disc's root (song_select.dta:
    // "ui/image/song_select_random_keep.png") [C data].
    std::string p = rel.rfind("ui/", 0) == 0 ? rel : scene::resolveMiloRelative("ui/x.milo", rel);
    const size_t slash = p.rfind('/');
    p = p.substr(0, slash + 1) + "gen/" + p.substr(slash + 1) + "_xbox";
    std::string q = p;
    for (size_t i = q.find("/og/"); i != std::string::npos; i = q.find("/og/", i + 4)) q.replace(i, 4, "/ng/");
    const std::string path = data_.exists(p) ? p : q;
    std::unique_ptr<scene::Tex> tex;
    if (data_.exists(path)) {
        try {
            const Bytes b = data_.read(path);
            ByteReader r(b);
            tex = std::make_unique<scene::Tex>();
            tex->name = tex->file = rel;
            {
                milo_order::Scope loose(false);  // loose bitmap files are little-endian [C data]
                tex->bitmap = scene::readBitmap(r);
            }
            tex->width = tex->bitmap.width, tex->height = tex->bitmap.height;
            tex->decoded = true;
        } catch (const std::exception& e) {
            problem(path + ": " + e.what());
            tex.reset();
        }
    } else {
        problem("missing texture " + path);
    }
    const scene::Tex* t = tex.get();
    texFiles_[rel] = std::move(tex);
    return t;
}

void UiView::load(const std::string& path) {
    milo_ = &lib_.load(path);
    pose_.clear();
    hasPanelDirXfm_ = false, loadedDirXfm_ = false, placedInView_ = false;
    cloth_.reset(), clothChecked_ = false, clothLastMs_ = -1;
    // C17: every panel's directory keeps RndDir rev 10's transform, not only
    // a RenderDir's: options_audio.milo's root "main" stands at x 65, its
    // options_audio.grp (parent "main", local 0, saved world x 65) with it
    // [C data]. Without it the audio settings' labels and sliders stood
    // about 100 px left of the reference's (the frame, another panel's,
    // where the reference's is). GD09_PANEL_DIRXFM_LEGACY=1: as before.
    if (static const bool legacy = SDL_getenv("GD09_PANEL_DIRXFM_LEGACY") != nullptr; !legacy)
        if (const scene::Directory& root = milo_->root(); root.self) {
            scene::Xfm dx;
            // C4: a panel drawn through the default UI camera (no Cam of its
            // own) dropped its directory transform. C12 (r7 1.3): that only
            // held for main.milo because it is PLACED in a background view
            // (place_in_view copies the view's world over the dir's local, so
            // the dir's own saved transform is replaced). Every panel keeps
            // its transform here; UiManager::drawPanels drops it while the
            // panel is drawn placed (setPlacedInView). main_popup z 137 then
            // stands 207 px higher, the sign-in dialog (z 22.56) 34 px [C].
            // GD09_CAMLESSDIRXFM_LEGACY=1: C4's camera-less rule.
            const auto* own = root.self->as<scene::DirObj>();
            const scene::Object* pc = own && own->hasPanel && !own->panel.cam.empty() ? milo_->find(own->panel.cam) : nullptr;
            const bool camless = !(pc && pc->as<scene::Cam>());
            static const bool camlessLegacy = SDL_getenv("GD09_CAMLESSDIRXFM_LEGACY") != nullptr;
            static const bool c4 = camlessLegacy || SDL_getenv("GD09_PLACEDDIRXFM_LEGACY") != nullptr;
            if (c4 && camless && root.cls == "PanelDir") {
                // nothing: the default camera, the objects' locals
            } else if (renderDirXfm(root.self->record, dx)) {
                pose_.setDirXfm(&root, dx), panelDirXfm_ = dx, hasPanelDirXfm_ = true, loadedDirXfm_ = true;
            }
        }
    // The character select's door stands closed until a character swings it
    // (0x8228F250); the scripts hand it over at TRANSITION_COMPLETE, so it must
    // not show the milo's open pose before that (GD02-147).
    if (find("cs_door.mesh")) setLocalEuler("cs_door.mesh", 1.5707964f, 0, 0);
    labels_.clear();
    keyed_.clear();
    subdirs_ = linkSubdirs(*milo_, 0);
    texMovies_.clear(), texMoviesScanned_ = false;
    movies_.clear(), moviesScanned_ = false;
    particles_.clear();
    // The panel has entered: its ui_enter triggers' animations at their end.
    for (const Trigger& t : triggers("ui_enter")) pose_.setFrame(t.anim, t.endFrame);
}

// C12 (r7 1.1): background.dta's place_in_view replaces a placed panel's
// directory transform with the view's world (drawn through the backdrop's
// camera seen from the view), so its own saved transform is left out while
// it is placed and comes back when it is not.
void UiView::setPlacedInView(bool on) {
    if (on == placedInView_ || !milo_ || !loadedDirXfm_) {
        placedInView_ = on;
        return;
    }
    placedInView_ = on;
    if (on) {
        pose_.clearDirXfm(&milo_->root()), hasPanelDirXfm_ = false;
    } else {
        pose_.setDirXfm(&milo_->root(), panelDirXfm_), hasPanelDirXfm_ = true;
    }
}

std::vector<UiView::Trigger> UiView::triggers(const std::string& event) const {
    std::vector<Trigger> out;
    if (!milo_) return out;
    std::vector<scene::Milo*> all{milo_};
    all.insert(all.end(), subdirs_.begin(), subdirs_.end());
    for (scene::Milo* m : all)
        for (scene::UITrigger* t : m->root().all<scene::UITrigger>())
            if (t->event == event && !t->anim.empty()) appendTrigger(*t, out);
    return out;
}

// C27: one UITrigger's anims, by name (EventTrigger trigger from a script:
// fx_panel.dta's choose_movie, {$movie trigger}) [C data].
std::vector<UiView::Trigger> UiView::triggersOf(const std::string& name) const {
    std::vector<Trigger> out;
    if (const scene::Object* o = find(name))
        if (const auto* t = o->as<scene::UITrigger>()) appendTrigger(*t, out);
    return out;
}

void UiView::appendTrigger(const scene::UITrigger& tr0, std::vector<Trigger>& out) const {
    const scene::UITrigger* t = &tr0;
    {
        {
            // Every anim of the trigger (dialog.milo's popup.trg: the panel's
            // popup.tnm, then popup_text.tnm and four fades), to its range's
            // end when it has one [C data].
            if (t->anims.empty()) {
                const scene::Object* a = t->dir ? t->dir->resolve(t->anim) : nullptr;
                if (!a) a = find(t->anim);
                if (a) {
                    Trigger tr;
                    tr.anim = a, tr.blockTransition = t->blockTransition, tr.endFrame = ScenePose::endFrame(a);
                    tr.blockSeconds = t->blockTransition ? tr.endFrame / 30.0f : 0;
                    out.push_back(tr);
                }
                return;
            }
            float block = 0;
            // C38 (GAP-002): each anim's end at its own speed (splash.milo's
            // exit-animation.trg: logo_fade.mnm 0..30 at scale 2.1 ends at
            // +476 ms, where the original's title cuts to black; it held
            // 1 s) [I: the original's frames]. GD09_BLOCK_LEGACY=1: 30 fps.
            static const bool blockLegacy = SDL_getenv("GD09_BLOCK_LEGACY") != nullptr;
            if (t->blockTransition)
                for (const scene::UITrigger::Anim& an : t->anims) {
                    const scene::Object* a = t->dir ? t->dir->resolve(an.name) : nullptr;
                    if (!a) a = find(an.name);
                    if (!a) continue;
                    float fps = 30.0f;
                    if (!blockLegacy && an.enable) {
                        const float f = an.period != 0 ? std::abs(an.end - an.start) / an.period : (an.rate == 1 ? 480.0f : 30.0f) * an.scale;
                        if (f > 0) fps = f;
                    }
                    // C39: a CamShot the trigger plays (splash.milo's exit.shot
                    // 3..63) blocks to its range's end too: the original's title
                    // stays up while its camera flies through the art (black by
                    // ~+800 ms, the side art going from +600 ms) and the next
                    // screen comes at ~+1.8 s [I: the original's frames; the
                    // port cut to black at +476 ms]. GD09_SHOTBLOCK_LEGACY=1: not.
                    static const bool shotBlockLegacy = SDL_getenv("GD09_SHOTBLOCK_LEGACY") != nullptr;
                    if (!blockLegacy && !shotBlockLegacy && an.enable && a->as<scene::CamShot>() && an.end > an.start)
                        block = std::max(block, (an.end - an.start) / fps);
                    block = std::max(block, ScenePose::endFrame(a) / fps);
                    static const bool blockLog = SDL_getenv("GD09_BLOCKLOG") != nullptr;
                    if (blockLog) SDL_Log("block %s: %s %s %.1f..%.1f scale %.2f rate %d period %.2f end %.1f fps %.1f -> %.3f", tr0.name.c_str(), an.name.c_str(), a->cls.c_str(), double(an.start), double(an.end), double(an.scale), int(an.rate), double(an.period), double(ScenePose::endFrame(a)), double(fps), double(block));
                }
            for (const scene::UITrigger::Anim& an : t->anims) {
                const scene::Object* a = t->dir ? t->dir->resolve(an.name) : nullptr;
                if (!a) a = find(an.name);
                if (!a) continue;
                if (!an.enable) {
                    // An anim without its own range (enable FALSE): RB's
                    // EventTrigger (0x8220E3A0) plays it through
                    // RndAnimatable::Animate(blend, wait, delay) (0x8221BCE8)
                    // [C]: the anim's own range at its own rate, looping as
                    // the anim says (vtable slot 0). Only AnimFilters so far
                    // (loading.milo's loading_text.filt: the guitarist's
                    // windmill, 0..15 looping; GD09-105) [I: AnimFilter's
                    // Loop is its type Loop]; the other 450 such anims of the
                    // menus stay skipped as before. GD09_LOADICON_LEGACY=1:
                    // skipped too.
                    static const bool legacy = SDL_getenv("GD09_LOADICON_LEGACY") != nullptr;
                    const auto* f = a->as<scene::AnimFilter>();
                    // C11: a PropAnim too (background.milo's match_slot0N.trg:
                    // match_curvesN.anim, the lobby slot's orange beam), its
                    // range 0 to its last key (gd09 PropAnims leave the
                    // record's frame range 0) at 30 fps [I: RndAnimatable end
                    // frame = the last key]. GD09_TRGPROPANIM_LEGACY=1: skipped.
                    static const bool propLegacy = SDL_getenv("GD09_TRGPROPANIM_LEGACY") != nullptr;
                    if (!legacy && !f && !propLegacy && a->cls == "PropAnim") {
                        std::vector<rbprop::KeySet> sets;
                        float end = 0;
                        rbprop::parse(a->record, sets, &end);
                        if (!(end > 0))
                            for (const auto& k : sets)
                                for (const auto& kk : k.keys) end = std::max(end, kk.frame);
                        if (end > 0) {
                            Trigger tr;
                            tr.anim = a;
                            tr.blockTransition = t->blockTransition;
                            tr.startFrame = 0, tr.endFrame = end;
                            tr.fps = 30.0f * (an.scale != 0 ? std::fabs(an.scale) : 1.0f);
                            tr.delay = an.delay;
                            tr.wait = an.wait;
                            tr.blockSeconds = block;
                            out.push_back(tr);
                        }
                        continue;
                    }
                    if (legacy || !f) continue;
                    Trigger tr;
                    tr.anim = a;
                    tr.blockTransition = t->blockTransition;
                    tr.startFrame = 0, tr.endFrame = ScenePose::endFrame(a);
                    tr.loop = f->type == 1;
                    tr.rate = int(f->animatable.rate);
                    tr.fps = f->animatable.rate == 1 ? 480.0f : 30.0f;
                    tr.delay = an.delay;
                    tr.wait = an.wait;
                    tr.blockSeconds = block;
                    out.push_back(tr);
                    continue;
                }
                // RndAnimatable::Animate (RB 0x8221BE38) [C]: start and end as
                // the record gives them (start: the current frame for dest);
                // fps = |end - start| / period, or the rate's fps (30 for
                // every rate but k480_fpb, 0x82884D14) x scale; loop for type
                // loop. A range of 0..0 sets frame 0 (main.milo's multi.tnm).
                Trigger tr;
                tr.anim = a;
                tr.blockTransition = t->blockTransition;
                tr.startFrame = an.start, tr.endFrame = an.end;
                tr.dest = an.type == "dest";
                tr.loop = an.type == "loop";
                tr.rate = int(an.rate);
                const float rateFps = an.rate == 1 ? 480.0f : 30.0f;
                tr.fps = an.period != 0 ? std::abs(tr.endFrame - tr.startFrame) / an.period : rateFps * an.scale;
                tr.delay = an.delay;
                tr.wait = an.wait;
                tr.blockSeconds = block;
                out.push_back(tr);
            }
        }
    }
}

scene::Object* UiView::find(const std::string& name) const {
    if (!milo_ || name.empty()) return nullptr;
    if (scene::Object* o = milo_->find(name)) return o;
    // A scoped key ("slot1/top.tnm", gfx::UiView::scopedKey): the object of
    // that inline directory (RB2's lobby slots animate their own top.tnm; C26).
    if (const size_t slash = name.find('/'); slash != std::string::npos && slash > 0)
        if (scene::Object* o = findIn(name.substr(0, slash), name.substr(slash + 1))) return o;
    for (scene::Milo* m : subdirs_)
        if (scene::Object* o = m->find(name)) return o;
    return nullptr;
}

std::string UiView::postProcName() const {
    if (!milo_ || !milo_->root().self) return {};
    // C31: the WorldMapDir's own PostProc (tour_world_map.milo: FroFilm_worldmap01.pp).
    if (const auto* own = milo_->root().self->as<scene::DirObj>(); own && own->hasWorldMap && !own->worldMapPostProc.empty() && !SDL_getenv("GD09_WORLDMAP_PP_OFF"))
        return own->worldMapPostProc;
    const scene::ObjectHeader& h = milo_->root().self->header;
    if (!h.hasProps) return {};
    // The property array: key, value (main.milo: postprocess, shell_main_menu.pp), or (key value) pairs.
    const auto& c = h.props.children;
    for (size_t i = 0; i < c.size(); ++i) {
        if (c[i].children.size() > 1 && c[i].children[0].str == "postprocess") return c[i].children[1].str;
        if (c[i].children.empty() && c[i].str == "postprocess" && i + 1 < c.size()) return c[i + 1].str;
    }
    return {};
}

std::string UiView::cameraName() const {
    const auto* own = milo_ && milo_->root().self ? milo_->root().self->as<scene::DirObj>() : nullptr;
    if (own && own->hasPanel)
        if (const scene::Object* c = find(own->panel.cam); c && c->as<scene::Cam>()) return c->name;
    return "ui (default.dta)";
}

Camera UiView::defaultCamera() {
    Camera cam;
    const float rows[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, pos[3] = {0, kUiCamY, 0};
    cam.world = Mat4::fromRnd(rows, pos);
    cam.yFov = kUiFovDeg * 3.14159265f / 180.0f, cam.nearPlane = kUiNear, cam.farPlane = kUiFar;
    return cam;
}

Camera UiView::camera() const {
    if (hasCamOverride_) return camOverride_;
    const auto* own = milo_ && milo_->root().self ? milo_->root().self->as<scene::DirObj>() : nullptr;
    // A RenderDir (RB's song list): the inline PanelDir its TexRenderer
    // draws into a texture (draw()) takes that panel's own camera.
    if (milo_ && milo_->root().cls == "RenderDir")
        for (const auto& [owner, sub] : milo_->root().subdirs)
            if (sub && sub->cls == "PanelDir" && sub->self)
                if (const auto* inner = sub->self->as<scene::DirObj>(); inner && inner->hasPanel && !inner->panel.cam.empty()) {
                    own = inner;
                    if (SDL_getenv("GD09_UILOG")) {
                        static bool once = false;
                        if (!once) once = true, SDL_Log("ui: RenderDir %s draws its panel with %s", milo_->root().name.c_str(), inner->panel.cam.c_str());
                    }
                    break;
                }
    const scene::Cam* c = own && own->hasPanel ? (find(own->panel.cam) ? find(own->panel.cam)->as<scene::Cam>() : nullptr) : nullptr;
    if (!c) return defaultCamera();
    Camera cam;
    cam.world = toMat4(pose_.world(c));
    cam.yFov = c->yFov, cam.nearPlane = c->nearPlane, cam.farPlane = c->farPlane;
    return cam;
}

namespace {
Vec3 gUiAmbient{1, 1, 1};  // config/default.dta (ui (env (ambient 1 1 1))) [C data]
}  // namespace

void UiView::setDefaultAmbient(float r, float g, float b) { gUiAmbient = {r, g, b}; }

LightEnv UiView::defaultEnvironment() {
    LightEnv env;
    env.envAmbient = gUiAmbient;
    return env;
}

LightEnv UiView::environment() {
    const auto* own = milo_ && milo_->root().self ? milo_->root().self->as<scene::DirObj>() : nullptr;
    if (own && own->hasRnd)
        if (const scene::Object* e = find(own->rnd.environment); e && e->as<scene::Environ>())
            return cache_.lightEnv(*e->as<scene::Environ>(), &pose_);
    return defaultEnvironment();
}

void UiView::setText(const std::string& component, const std::string& text) {
    // An empty string is a real (blank) text: set_localized_text "".
    overrides_[component] = text;
}

void UiView::setWrapWidth(const std::string& component, float width) {
    wrapWidths_[component] = width;
    labels_.clear();
}

std::string UiView::labelString(const scene::UILabel& l) const {
    if (auto it = findKeyed(overrides_, l); it != overrides_.end()) return it->second;
    if (l.localize) return l.textToken.empty() ? std::string() : locale_.text(l.textToken);
    // The Beatles: Rock Band (UILabel rev 16): a label with no token or
    // text shows its icon string (helpbar.milo's <slot>_icon_fret.lbl: "r",
    // "g" in the buttons_envon font, the help bar's B / A icons) [C data;
    // I: drawn as the label's text]. GD09_LABELICON_LEGACY=1: not drawn.
    static const bool iconLegacy = SDL_getenv("GD09_LABELICON_LEGACY") != nullptr;
    if (l.text.empty() && !l.icon.empty() && !iconLegacy) return l.icon;
    return l.text;
}

std::string UiView::text(const scene::Object* o) const {
    const auto* l = o ? o->as<scene::UILabel>() : nullptr;
    return l ? labelString(*l) : std::string();
}

std::string UiView::text(const std::string& component) const {
    const scene::Object* o = find(component);
    if (const auto* l = o ? o->as<scene::UILabel>() : nullptr) return labelString(*l);
    auto it = overrides_.find(component);
    return it == overrides_.end() ? std::string() : it->second;
}

// RB2's PropAnim (rev 9, render/rb_prop_anim.h) in a panel: a Trans's
// position (vector3 keys, linear between them; main.milo's
// Griffin_<item>.anim move new_griffin.grp in each <item>_in.grp
// [C data]), an object's showing, a Mat's alpha / color. Played on its own
// or as a member of a played Group (ScenePose plays the other members).
static bool labelPropAlphaLegacy() {
    static const bool legacy = SDL_getenv("GD09_LABELALPHA_LEGACY") != nullptr;
    return legacy;
}

namespace {
// GD09_ENVALPHA_LEGACY=1: an environ's ambient alpha is not drawn (before C21).
bool envAlphaLegacy() {
    static const bool v = SDL_getenv("GD09_ENVALPHA_LEGACY") != nullptr;
    return v;
}
}  // namespace

// C21: a group's environ fades the group's objects by its ambient alpha when
// a PropAnim that its panel's script plays keys that alpha: the animated
// value once applied, else the stored one (credits_pause.milo's
// fade_hint.env / fade.env 0: hidden until faded in, fade_text.env 1;
// fade.anim / fade_pausehint.anim played by credits_pause_panel's
// show_self / hide_self / show_hint) [C data]. Environs faded by anims the
// panel's native code or its UITriggers play (the help bar's start_fade.anim
// on text_highlight.env, stored 0; main_popup_bg.milo's enter.trg / exit.trg
// fade text.anim on art.env) stay at 1: those players are not reproduced
// to the frame here (the help bar's texts and the Player Settings popup
// went missing) [I].
float UiView::envAlphaOf(const scene::Environ& e) {
    if (envAlphaLegacy()) return 1;
    auto it = alphaKeyedEnvs_.find(&e);
    if (it == alphaKeyedEnvs_.end()) {
        bool keyed = false;
        if (e.dir && !scriptAnims_.empty())
            for (const auto& ob : e.dir->objects) {
                if (ob->cls != "PropAnim" || !scriptAnims_.count(ob->name)) continue;
                std::vector<rbprop::KeySet> sets;
                rbprop::parse(ob->record, sets);
                for (const rbprop::KeySet& k : sets) keyed = keyed || (k.prop == "ambient_alpha" && k.target == e.name);
            }
        it = alphaKeyedEnvs_.emplace(&e, keyed).first;
        if (SDL_getenv("GD09_ENVALPHA_LOG")) SDL_Log("envalpha %s (dir %s): %s, stored %.2f", e.name.c_str(), e.dir ? e.dir->name.c_str() : "-", keyed ? "faded" : "not faded", double(e.ambientColor[3]));
    }
    if (!it->second) return 1;
    if (const ScenePose::EnvState* st = pose_.env(&e); st && st->hasAmbientAlpha) return st->ambientAlpha;
    return std::clamp(e.ambientColor[3], 0.0f, 1.0f);
}

void UiView::applyPropAnim(const scene::Object& anim, float frame, int depth) {
    if (depth > 4) return;
    if (const auto* g = anim.as<scene::Group>()) {
        for (const std::string& m : g->objects)
            if (const scene::Object* x = anim.dir ? anim.dir->resolve(m) : nullptr; x && x != &anim && (x->cls == "PropAnim" || x->as<scene::Group>()))
                applyPropAnim(*x, frame, depth + 1);
        return;
    }
    if (anim.cls != "PropAnim" || !anim.dir) return;
    std::vector<rbprop::KeySet> sets;
    rbprop::parse(anim.record, sets);
    for (const rbprop::KeySet& k : sets) {
        if (k.keys.empty()) continue;
        const scene::Object* obj = anim.dir->resolve(k.target);
        if (!obj) continue;
        // The value at `frame`: the keys' linear blend (held before the first, after the last).
        std::array<float, 4> v = k.keys[0].v;
        for (size_t j = 0; j < k.keys.size(); ++j) {
            if (frame >= k.keys[j].frame) v = k.keys[j].v;
            if (j + 1 < k.keys.size() && frame > k.keys[j].frame && frame < k.keys[j + 1].frame) {
                const float t = (frame - k.keys[j].frame) / (k.keys[j + 1].frame - k.keys[j].frame);
                if (k.type == 0 || k.type == 1 || k.type == 5)
                    for (size_t c = 0; c < 4; ++c) v[c] = k.keys[j].v[c] + (k.keys[j + 1].v[c] - k.keys[j].v[c]) * t;
                break;
            }
        }
        // C12 (r7 2.2): a PropAnim keying a CamShot's frame (the loading tip
        // screens' PropAnim.anim drives CamShot.shot 0 -> 60 -> 0 under a
        // UITrigger at scale 0.01): the shot at that frame frames the panel
        // [C data]. GD09_PROPSHOT_LEGACY=1: ignored.
        static const bool propShotLegacy = SDL_getenv("GD09_PROPSHOT_LEGACY") != nullptr;
        if (!propShotLegacy && k.type == 0 && k.prop == "frame" && obj->as<scene::CamShot>()) {
            const std::string sn = obj->name;
            frames_[sn] = v[0];
            animatedShot_ = sn;
            continue;
        }
        if (k.type == 5 && k.prop == "position" && transOf(obj)) {
            scene::Xfm x = pose_.local(obj);
            x.pos = {v[0], v[1], v[2]};
            pose_.setLocal(obj, x);
        } else if (k.type == 3 && k.prop == "showing") {
            pose_.setShowing(obj, v[0] != 0);
        } else if (k.type == 0 && k.prop == "alpha" && obj->as<scene::UILabel>() && !labelPropAlphaLegacy()) {
            // C4: a label's alpha (matchmaking.milo's start_fade.anim /
            // no_fail_fade.anim: PRESS START TO CONTINUE and NO-FAIL MODE at
            // 0 on frame 0, 1 on frame 30, faded in by start_fade_in.trg as a
            // player is ready) [C data]. Per object: a slot copy's label is its
            // own. GD09_LABELALPHA_LEGACY=1: not applied (the banners always show).
            propAlpha_[obj] = std::clamp(v[0], 0.0f, 1.0f);
        } else if (const auto* envo = obj->as<scene::Environ>(); envo && k.type == 1 && k.prop == "ambient_color" && !SDL_getenv("GD09_PROPENV_LEGACY")) {
            // C12 (r7 2.2): the loading tip screens' color.anim keys
            // Environ.env ambient_color (teal -> green -> teal), the sky's
            // group environ [C data]. GD09_PROPENV_LEGACY=1: ignored.
            ScenePose::EnvState& es = pose_.envState(envo);
            es.hasAmbient = true, es.ambient = {v[0], v[1], v[2], 1.0f};
        } else if (const auto* enva = obj->as<scene::Environ>(); enva && k.type == 0 && k.prop == "ambient_alpha" && !envAlphaLegacy()) {
            // C21: an environ's ambient_alpha (credits_pause.milo's fade.anim
            // and fade_pausehint.anim: fade.env / fade_text.env / fade_hint.env
            // 0 on frame 0 up to 1, the pause menu and its hint faded in and
            // out) [C data]; drawn as its groups' alpha (envAlphaOf).
            ScenePose::EnvState& es = pose_.envState(enva);
            es.hasAmbientAlpha = true, es.ambientAlpha = std::clamp(v[0], 0.0f, 1.0f);
            if (SDL_getenv("GD09_ENVALPHA_LOG")) SDL_Log("envalpha %s (dir %s) <- %s frame %.1f: %.2f", enva->name.c_str(), enva->dir ? enva->dir->name.c_str() : "-", anim.name.c_str(), double(frame), double(v[0]));
        } else if (const auto* mat = obj->as<scene::Mat>()) {
            ScenePose::MatState& st = pose_.matState(mat);
            if (k.type == 0 && k.prop == "alpha") st.hasAlpha = true, st.alpha = std::clamp(v[0], 0.0f, 1.0f);
            else if (k.type == 1 && k.prop == "color") st.hasColor = true, st.rgb[0] = v[0], st.rgb[1] = v[1], st.rgb[2] = v[2];
        }
    }
}

void UiView::setFrame(const std::string& object, float frame) {
    const scene::Object* o = find(object);
    if (!o) return;
    frames_[object] = frame;
    pose_.setFrame(o, frame);
    if (o->as<scene::CamShot>()) animatedShot_ = object;
    applyPropAnim(*o, frame, 0);
    // An RB2 TransAnim the decoder leaves empty (one with an editor note:
    // seldiff.milo's pos_slot_00..03.tnm, "Used to reposition based on game
    // mode / 4 player = frame 0 / solo = frame 1 / hth = frame 2") [C data]:
    // its animated object's name, then u32 rotation keys (20 bytes each),
    // u32 position keys (x y z frame), read from the record; the position
    // sampled linearly [I: the record read by its shape].
    if (const auto* ta = o->as<scene::TransAnim>(); ta && ta->trans.empty() && ta->transKeys.empty() && o->dir) {
        const Bytes& rec = o->record;
        auto u32 = [&](size_t p) { return uint32_t(rec[p]) << 24 | uint32_t(rec[p + 1]) << 16 | uint32_t(rec[p + 2]) << 8 | rec[p + 3]; };
        auto f32 = [&](size_t p) {
            const uint32_t b = u32(p);
            float v;
            std::memcpy(&v, &b, 4);
            return v;
        };
        for (size_t i = 0; i + 8 < rec.size(); ++i) {
            const uint32_t n = u32(i);
            if (n < 3 || n > 64 || i + 4 + n + 8 > rec.size()) continue;
            const std::string name(reinterpret_cast<const char*>(rec.data() + i + 4), n);
            const scene::Object* target = o->dir->resolve(name);
            if (!target || target == o || !transOf(target)) continue;
            size_t p = i + 4 + n;
            const uint32_t rot = u32(p);
            if (rot > 256 || p + 8 + size_t(rot) * 20 > rec.size()) continue;
            p += 4 + size_t(rot) * 20;
            const uint32_t keys = u32(p);
            if (keys == 0 || keys > 256 || p + 4 + size_t(keys) * 16 > rec.size()) continue;
            p += 4;
            std::vector<std::array<float, 4>> k;
            for (uint32_t j = 0; j < keys; ++j) k.push_back({f32(p + j * 16), f32(p + j * 16 + 4), f32(p + j * 16 + 8), f32(p + j * 16 + 12)});
            std::array<float, 3> pos{k[0][0], k[0][1], k[0][2]};
            for (size_t j = 0; j < k.size(); ++j) {
                if (frame >= k[j][3]) pos = {k[j][0], k[j][1], k[j][2]};
                if (j + 1 < k.size() && frame > k[j][3] && frame < k[j + 1][3]) {
                    const float t = (frame - k[j][3]) / (k[j + 1][3] - k[j][3]);
                    for (size_t c = 0; c < 3; ++c) pos[c] = k[j][c] + (k[j + 1][c] - k[j][c]) * t;
                    break;
                }
            }
            scene::Xfm x = pose_.local(target);
            x.pos = pos;
            pose_.setLocal(target, x);
            break;
        }
    }
}

namespace {
// ScenePose's end frame, with what it leaves out: an RB2 PropAnim's frame
// range end (its record) and a CamShot's keyframes (each one's blend and
// duration) [C data: main.milo's <item>_in.grp hold camshot_<item>.shot
// (32.4 frames) and PropAnims (25 / 35) only, so they ended at frame 0].
float animEnd(const scene::Object* o, int depth) {
    if (!o || depth > 4) return 0;
    float f = ScenePose::endFrame(o);
    if (o->cls == "PropAnim") {
        std::vector<rbprop::KeySet> sets;
        float end = 0;
        rbprop::parse(o->record, sets, &end);
        for (const rbprop::KeySet& k : sets)
            if (!k.keys.empty()) end = std::max(end, k.keys.back().frame);
        f = std::max(f, end);
    } else if (const auto* cs = o->as<scene::CamShot>()) {
        float t = 0;
        for (const auto& k : cs->keyframes) t += k.blend + k.duration;
        f = std::max(f, t);
    } else if (const auto* g = o->as<scene::Group>()) {
        for (const std::string& n : g->objects)
            if (const scene::Object* m = g->dir ? g->dir->resolve(n) : nullptr; m && m != o) f = std::max(f, animEnd(m, depth + 1));
    }
    return f;
}
}  // namespace

float UiView::endFrame(const std::string& object) const { return animEnd(find(object), 0); }

float UiView::frame(const std::string& object) const {
    auto it = frames_.find(object);
    return it == frames_.end() ? 0.0f : it->second;
}

namespace {
const scene::Directory* subdirNamed(const scene::Directory& d, const std::string& name, int depth) {
    if (depth > 4) return nullptr;
    for (const auto& [owner, sub] : d.subdirs) {
        if (!sub) continue;
        if (sub->name == name || owner == name) return sub.get();
        if (const scene::Directory* x = subdirNamed(*sub, name, depth + 1)) return x;
    }
    return nullptr;
}
}  // namespace

scene::Object* UiView::findIn(const std::string& scope, const std::string& name) const {
    if (!milo_) return nullptr;
    const scene::Directory* d = subdirNamed(milo_->root(), scope, 0);
    return d ? d->find(name) : nullptr;
}

void UiView::registerScope(const std::string& scope) {
    if (!milo_) return;
    if (const scene::Directory* d = subdirNamed(milo_->root(), scope, 0)) scopeDirs_[d] = scope;
}

bool UiView::hasScope(const std::string& scope) const { return milo_ && subdirNamed(milo_->root(), scope, 0); }

std::string UiView::keyOf(const scene::Object& o) const {
    auto it = scopeDirs_.find(o.dir);
    return it == scopeDirs_.end() ? o.name : scopedKey(it->second, o.name);
}

scene::UiState UiView::stateOf(const scene::Object& o) const {
    if (auto it = findKeyed(states_, o); it != states_.end()) return it->second;
    if (auto sd = scopeDirs_.find(o.dir); sd != scopeDirs_.end()) {
        auto f = scopeFocus_.find(sd->second);
        return f != scopeFocus_.end() && f->second == o.name ? scene::UiState::Focused : scene::UiState::Normal;
    }
    return o.name == focus_ ? scene::UiState::Focused : scene::UiState::Normal;
}

std::vector<scene::Object*> UiView::byClassIn(const std::string& scope, const std::string& cls) const {
    std::vector<scene::Object*> out;
    if (!milo_) return out;
    if (const scene::Directory* d = subdirNamed(milo_->root(), scope, 0))
        for (const auto& o : d->objects)
            if (o->cls == cls) out.push_back(o.get());
    return out;
}

void UiView::setShowing(const std::string& object, bool showing) {
    if (const scene::Object* o = find(object)) pose_.setShowing(o, showing);
}

bool UiView::showing(const std::string& object) const {
    const scene::Object* o = find(object);
    return o && pose_.showing(o);
}

void UiView::setLocalPos(const std::string& object, float x, float y, float z) {
    const scene::Object* o = find(object);
    if (!o) return;
    scene::Xfm l = pose_.local(o);
    l.pos = {x, y, z};
    pose_.setLocal(o, l);
}

void UiView::setLocalEuler(const std::string& object, float x, float y, float z) {
    const scene::Object* o = find(object);
    if (!o) return;
    const float cx = std::cos(x), sx = std::sin(x), cy = std::cos(y), sy = std::sin(y), cz = std::cos(z), sz = std::sin(z);
    scene::Xfm l = pose_.local(o);
    l.rot = {cz * cy - sz * sx * sy, sz * cy + cz * sx * sy, -cx * sy,  //
             -sz * cx,               cz * cx,                sx,        //
             cz * sy + sz * sx * cy, sz * sy - cz * sx * cy, cx * cy};
    pose_.setLocal(o, l);
}

void UiView::setLocalScale(const std::string& object, float x, float y, float z) {
    const scene::Object* o = find(object);
    if (!o) return;
    scene::Xfm l = pose_.local(o);
    // Keep the rotation's directions, replace the scale of each axis (rows).
    const float s[3] = {x, y, z};
    for (int r = 0; r < 3; ++r) {
        float len = std::sqrt(l.rot[size_t(r * 3)] * l.rot[size_t(r * 3)] + l.rot[size_t(r * 3 + 1)] * l.rot[size_t(r * 3 + 1)] +
                              l.rot[size_t(r * 3 + 2)] * l.rot[size_t(r * 3 + 2)]);
        if (len <= 0) {
            l.rot[size_t(r * 3 + r)] = s[r];
            continue;
        }
        for (int c = 0; c < 3; ++c) l.rot[size_t(r * 3 + c)] *= s[r] / len;
    }
    pose_.setLocal(o, l);
}

void UiView::setState(const std::string& component, scene::UiState state) { states_[component] = state; }

scene::UiState UiView::state(const std::string& component) const {
    auto it = states_.find(component);
    if (it != states_.end()) return it->second;
    return component == focus_ ? scene::UiState::Focused : scene::UiState::Normal;
}

void UiView::setSlider(const std::string& component, int current, int steps) { sliders_[component] = {current, steps}; }

void UiView::setPictureTex(const std::string& component, const std::string& file) { pictureTex_[component] = file; }

void UiView::setTexFile(const std::string& texName, const std::string& file) {
    const scene::Tex* tex = textureFile(file);
    if (!tex || !milo_) return;
    const auto apply = [&](scene::Object& o) {
        if (auto* m = o.as<scene::Mat>(); m && m->diffuseTex == texName) pose_.matState(m).tex = tex;
    };
    milo_->root().forEach(apply);
    for (scene::Milo* m : subdirs_) m->root().forEach(apply);
}

bool UiView::worldXfm(const std::string& object, scene::Xfm& out) const {
    const scene::Object* o = find(object);
    if (!o) return false;
    out = pose_.world(o);
    return true;
}

LightEnv UiView::environment(const std::string& environName) {
    if (const scene::Object* e = find(environName); e && e->as<scene::Environ>()) return cache_.lightEnv(*e->as<scene::Environ>(), &pose_);
    return environment();
}

void UiView::setList(const std::string& component, std::vector<ListRow> rows, int selectedRow) {
    ListState& s = lists_[component];
    s.rows = std::move(rows);
    s.selected = selectedRow;
}

void UiView::setTextEntry(const std::string& component, const std::string& entered, const std::string& picking, bool done) {
    entries_[component] = {entered, picking, done};
}

const scene::Mat* UiView::findMat(const scene::Object& owner, const std::string& name) const {
    if (name.empty()) return nullptr;
    if (owner.dir)
        if (const scene::Mat* m = owner.dir->resolve<scene::Mat>(name)) return m;
    const scene::Object* o = find(name);
    return o ? o->as<scene::Mat>() : nullptr;
}

void UiView::applyTexMovies() {
    texMovieMats_ = 0;
    if (!texMovieSource_ || !milo_) return;
    if (!texMoviesScanned_) {
        texMoviesScanned_ = true;
        std::vector<const scene::Object*> movies;
        std::vector<const scene::Mat*> mats;
        const auto collect = [&](scene::Object& o) {
            if (o.cls == "TexMovie") movies.push_back(&o);
            else if (const auto* m = o.as<scene::Mat>()) mats.push_back(m);
        };
        milo_->root().forEach(collect);
        for (scene::Milo* m : subdirs_) m->root().forEach(collect);
        for (const scene::Object* o : movies) {
            TexMovieUse u;
            std::string tex;
            for (const std::string& n : recordNames(o->record)) {
                const auto ends = [&](const char* x) { const size_t k = std::strlen(x); return n.size() > k && n.compare(n.size() - k, k, x) == 0; };
                if (u.type.empty() && !ends(".tex") && !ends(".bik")) u.type = n;
                else if (tex.empty() && ends(".tex")) tex = n;
                else if (u.file.empty() && ends(".bik")) u.file = n.substr(n.find_last_of('/') + 1);
            }
            if (tex.empty()) continue;
            for (const scene::Mat* m : mats)
                if (m->diffuseTex == tex) u.mats.push_back(m);
            if (!u.mats.empty()) texMovies_.push_back(std::move(u));
        }
    }
    for (const TexMovieUse& u : texMovies_) {
        const uint32_t id = texMovieSource_(u.type, u.file);
        for (const scene::Mat* m : u.mats) {
            ScenePose::MatState& st = pose_.matState(m);
            st.texId = TextureId{id};
            st.flipV = false;
            if (id) ++texMovieMats_;
        }
    }
}

void UiView::applyMovies() {
    if (!milo_) return;
    if (!moviesScanned_) {
        moviesScanned_ = true;
        static const bool off = SDL_getenv("GD09_FXMOVIES_OFF") != nullptr;  // C27: GD09_FXMOVIES_OFF=1, as before
        std::vector<const scene::Object*> movies;
        std::vector<const scene::Mat*> mats;
        const auto collect = [&](scene::Object& o) {
            if (o.cls == "Movie") movies.push_back(&o);
            else if (const auto* m = o.as<scene::Mat>()) mats.push_back(m);
        };
        milo_->root().forEach(collect);
        for (scene::Milo* m : subdirs_) m->root().forEach(collect);
        for (const scene::Object* o : off ? std::vector<const scene::Object*>{} : movies) {
            std::string file, tex;
            for (const std::string& n : recordNames(o->record)) {
                const auto ends = [&](const char* x) { const size_t k = std::strlen(x); return n.size() > k && n.compare(n.size() - k, k, x) == 0; };
                if (file.empty() && ends(".xbv")) file = n;
                else if (tex.empty() && ends(".tex")) tex = n;
            }
            if (file.empty() || tex.empty()) continue;
            MovieUse u;
            u.name = o->name;
            for (const scene::Mat* m : mats)
                if (m->diffuseTex == tex) u.mats.push_back(m);
            if (u.mats.empty()) continue;
            const std::string path = scene::findMiloRelative(data_, milo_->path(), file);
            try {
                const Bytes b = data_.read(path);
                if (b.size() < 32) throw std::runtime_error("short");
                const auto u32 = [&](size_t at) { return uint32_t(b[at]) | uint32_t(b[at + 1]) << 8 | uint32_t(b[at + 2]) << 16 | uint32_t(b[at + 3]) << 24; };
                const int w = int(u32(0)), h = int(u32(4));
                const uint32_t n = u32(8), fs = u32(12);
                if (w <= 0 || h <= 0 || n == 0 || fs != uint32_t(w * h / 2) || b.size() < size_t(n) * fs) throw std::runtime_error("not a DXT1 xbv");
                const size_t base = b.size() - size_t(n) * fs;
                for (uint32_t f = 0; f < n; ++f) {
                    auto t = std::make_unique<scene::Tex>();
                    t->name = t->file = file + "#" + std::to_string(f);
                    t->width = w, t->height = h, t->bpp = 4;
                    t->bitmap.width = w, t->bitmap.height = h, t->bitmap.bpp = 4;
                    t->bitmap.format = scene::Bitmap::Format::DXT1;
                    t->bitmap.data.assign(b.begin() + std::ptrdiff_t(base + size_t(f) * fs), b.begin() + std::ptrdiff_t(base + size_t(f + 1) * fs));
                    t->bitmap.levels.push_back({w, h, 0, fs});
                    t->decoded = true;
                    u.frames.push_back(std::move(t));
                }
            } catch (const std::exception& e) {
                problem(path + ": " + e.what());
                continue;
            }
            movies_.push_back(std::move(u));
        }
    }
    for (const MovieUse& u : movies_) {
        const int f = std::clamp(int(frame(u.name)), 0, int(u.frames.size()) - 1);
        for (const scene::Mat* m : u.mats) pose_.matState(m).tex = u.frames[size_t(f)].get();
    }
}

void UiView::draw(MaterialRenderer& r) {
    textsDrawn_ = meshesDrawn_ = 0;
    spotQueue_.clear(), flareQueue_.clear();
    masks_.clear();
    hits_.clear();
    textProbes_.clear();
    if (!milo_) return;
    applyTexMovies();
    applyMovies();
    viewProj_ = camera().viewProj(false);
    // C17: a panel drawn through a CamShot (RB2's main menu: camshot_<item>
    // moves quickplay.cam) carries what hangs from its Cam with it: main.milo's
    // griffon.lit / griffon01.lit hang from quickplay.cam [C data]; left at
    // the Cam's saved place they lit the sub-menus' griffin bluer still
    // (top tenth of 1000,60-1280,300: 64,64,207 before, 64,63,162 with it;
    // the reference's 108,106,116 - still open). GD09_UICAM_PARENTS_LEGACY=1: as before.
    if (hasCamOverride_ && !SDL_getenv("GD09_UICAM_PARENTS_LEGACY")) {
        scene::Xfm cam;
        for (size_t i = 0; i < 9; ++i) cam.rot[i] = camOverride_.world.m[i / 3 * 4 + i % 3];
        cam.pos = {camOverride_.world.m[12], camOverride_.world.m[13], camOverride_.world.m[14]};
        pose_.setCamera(cam);
        pose_.setCamParentsFollow(true);
    } else {
        pose_.setCamParentsFollow(false);
    }
    const scene::Directory* drawRoot = &milo_->root();
    rendered_ = Rendered{};
    // A RenderDir is drawn as the original draws it (drawRenderDir3d: its
    // TexRenderers' panels into their textures, its own scene through its
    // camera: seldiff_solo's koi banner and the slots' cards). One whose
    // record names its inline panel as the one that takes the input
    // (qp_selsong's qp_sel_song, the list) is drawn flat below [I]: through
    // its banner camera (cloth.cam at lower3rd.trg's frame 3) the cloth's
    // top rows sit under the title bar, and its sway (CharHair) and the
    // list's scrolling there are not done (GD09-022).
    if (drawRoot->cls == "RenderDir") {
        bool cloth = false;
        if (drawRoot->self)
            for (const std::string& n : recordNames(drawRoot->self->record))
                for (const auto& [owner, sub] : drawRoot->subdirs)
                    if (sub && sub->cls == "PanelDir" && (sub->name == n || owner == n)) cloth = true;
        // The cloth (GD09-022, wave 04) is drawn as the others now: its
        // texture on the swaying banner through cloth.cam. Development aid:
        // GD09_SONGLIST_FLAT=1 shows the texture flat as wave 03 did.
        if (const char* e = SDL_getenv("GD09_SONGLIST_FLAT"); !e || *e != '1') cloth = false;
        if (!cloth && drawRenderDir3d(r)) {
            for (TextProbe& p : textProbes_) p.indirect = true;  // into a texture on a 3D banner
            texts_.collect();
            return;
        }
    }
    // RB's RenderDir panels (qp_selsong.milo): a TexRenderer draws the
    // inline PanelDir holding the list (through its meta.cam) into
    // cloth_texture_wide.tex, 480 x 552 [C data], which the RenderDir's
    // cloth banner shows through cloth.cam, swaying (CharHair). The port
    // draws the texture flat where the banner hangs, under the title bar
    // [I] (GD09-022: the banner's mesh, camera moves and sway).
    const scene::Directory* inner = nullptr;
    if (drawRoot->cls == "RenderDir")
        for (const auto& [owner, sub] : drawRoot->subdirs)
            if (sub && sub->cls == "PanelDir") {
                inner = sub.get();
                break;
            }
    const scene::Tex* outTex = nullptr;
    if (inner)
        for (const auto& o : drawRoot->objects)
            if (const auto* t = o->as<scene::Tex>(); t && t->bitmap.empty() && t->width > 0 && t->height > 0) outTex = t;
    if (inner && !outTex) drawRoot = inner;  // no output texture: the panel itself, on the screen
    RenderDevice& dev = cache_.device();
    TargetId prevTarget{};
    int vx = 0, vy = 0, vw = 0, vh = 0;
    if (inner && outTex) {
        texRendered_.insert(inner);
        if (!renderTarget_.id) {
            std::string error;
            renderTarget_ = dev.createTarget(TargetDesc{outTex->width, outTex->height, true, TargetFormat::RGBA8}, error);
            if (!renderTarget_.id) problem("RenderDir " + drawRoot->name + ": " + error);
        }
        if (renderTarget_.id) {
            prevTarget = dev.currentTarget();
            dev.currentViewport(vx, vy, vw, vh);
            dev.setTarget(renderTarget_);
            dev.setViewport(0, 0, outTex->width, outTex->height);
            const float clear[4] = {0, 0, 0, 0};
            dev.clear(clear, true);
            Camera ic = camera();
            ic.aspect = float(outTex->width) / float(outTex->height);
            LightEnv env = environment();
            if (const auto* own = inner->self ? inner->self->as<scene::DirObj>() : nullptr; own && own->hasRnd)
                if (const scene::Environ* e = inner->find<scene::Environ>(own->rnd.environment)) env = cache_.lightEnv(*e, &pose_);
            r.setFrame(ic, env, outTex->width, outTex->height);
            r.forceAlphaWrite = true;
            viewProj_ = ic.viewProj(false);
            // Where it shows: from under the title bar to above the help
            // bar, centred, at the texture's aspect [I].
            constexpr float kTop = 150, kH = 500;
            const float w = kH * float(outTex->width) / float(outTex->height);
            rendered_.texture = dev.targetTexture(renderTarget_);
            rendered_.x0 = (1280 - w) / 2, rendered_.x1 = rendered_.x0 + w, rendered_.y0 = kTop, rendered_.y1 = kTop + kH;
        }
        drawRoot = inner;
    }
    if (drawRoot == &milo_->root()) drawPanelTexRenderers(r);
    const scene::Directory& root = *drawRoot;
    // The drawables no group of the panel holds, by draw order.
    std::set<std::string> held;
    addDrawChildren(root, held);
    std::vector<const scene::Object*> roots;
    for (const auto& o : root.objects)
        if (!held.count(o->name) && (drawOf(o.get()) || o->as<scene::Text>())) roots.push_back(o.get());
    // C61: a world room (a WorldDir panel: the practice space) draws its
    // Groups before its Meshes (draw_order.h). GD09_GROUPSFIRST_LEGACY=1: the file's order.
    static const bool groupsFirstLegacy = SDL_getenv("GD09_GROUPSFIRST_LEGACY") != nullptr;
    gfx::sortDraws(roots, !groupsFirstLegacy && root.self && root.self->cls == "WorldDir");
    // C29 (GAP-004): a screen overlay of the panel (a root mesh of its draw
    // order whose textured material neither tests nor writes the depth and
    // blends by its alpha: splash.milo's vinette.mesh) draws over that
    // order's other drawables. The title's vignette went first, under the
    // art: its edges 3x the original's (left 22 against 7) and PRESS START
    // bright white (p97 239 against 135) [I: measured; RB's draw order is
    // not read]. GD09_OVERLAY_LEGACY=1: as sorted.
    static const bool overlayLegacy = SDL_getenv("GD09_OVERLAY_LEGACY") != nullptr;
    if (!overlayLegacy) {
        auto overlay = [&](const scene::Object* o) {
            const auto* m = o->as<scene::Mesh>();
            if (!m || m->faces.empty()) return false;
            const scene::Mat* mat = findMat(*m, m->mat);
            const bool ov = mat && mat->zMode == 0 && !mat->alphaWrite && mat->blend == 3 && !mat->diffuseTex.empty();
            return ov;
        };
        for (size_t i = 0; i < roots.size();) {
            size_t j = i;
            const float ord = drawOf(roots[i]) ? drawOf(roots[i])->order : 0.0f;
            while (j < roots.size() && (drawOf(roots[j]) ? drawOf(roots[j])->order : 0.0f) == ord) ++j;
            std::stable_partition(roots.begin() + long(i), roots.begin() + long(j), [&](const scene::Object* o) { return !overlay(o); });
            i = j;
        }
    }
    if (!drawOnly_.empty()) {
        roots.clear();
        for (const std::string& n : drawOnly_)
            if (const scene::Object* o = find(n)) roots.push_back(o);
    } else if (!drawExclude_.empty()) {
        roots.erase(std::remove_if(roots.begin(), roots.end(), [&](const scene::Object* o) { return drawExclude_.count(o->name) > 0; }), roots.end());
    }
    const size_t firstHit = hits_.size();
    for (const scene::Object* o : roots) drawObject(r, *o, 0);
    if (rendered_.texture.id) {
        r.forceAlphaWrite = false;
        dev.setTarget(prevTarget);
        dev.setViewport(vx, vy, vw, vh);
        // The hits from the texture's picture to its place on the screen.
        for (size_t i = firstHit; i < hits_.size(); ++i) {
            Hit& h = hits_[i];
            const float sx = (rendered_.x1 - rendered_.x0) / 1280.0f, sy = (rendered_.y1 - rendered_.y0) / 720.0f;
            h.x0 = rendered_.x0 + h.x0 * sx, h.x1 = rendered_.x0 + h.x1 * sx, h.y0 = rendered_.y0 + h.y0 * sy, h.y1 = rendered_.y0 + h.y1 * sy;
        }
    }
    // The subdirectories' screen masks (metacam's meta_edge.mask darkens the transitions).
    for (scene::Milo* m : subdirs_)
        for (scene::ScreenMask* sm : m->root().all<scene::ScreenMask>())
            if (pose_.showing(sm)) addMask(*sm);
    if (overlay) overlay(r);
    for (TextProbe& p : textProbes_) {
        p.viewProj = viewProj_;
        if (rendered_.texture.id) p.rect[0] = rendered_.x0, p.rect[1] = rendered_.y0, p.rect[2] = rendered_.x1, p.rect[3] = rendered_.y1;
    }
    texts_.collect();
}

void UiView::clothBounds(const scene::Mesh& mesh) {
    const std::vector<float>* v = cloth_ ? cloth_->vertices(mesh) : nullptr;
    if (!v) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    const Mat4& m = viewProj_;
    for (size_t i = 0; i + 2 < v->size(); i += 16) {
        const float px = (*v)[i], py = (*v)[i + 1], pz = (*v)[i + 2];
        const float cx = m.at(0, 0) * px + m.at(0, 1) * py + m.at(0, 2) * pz + m.at(0, 3);
        const float cy = m.at(1, 0) * px + m.at(1, 1) * py + m.at(1, 2) * pz + m.at(1, 3);
        const float cw = m.at(3, 0) * px + m.at(3, 1) * py + m.at(3, 2) * pz + m.at(3, 3);
        if (cw <= 1e-4f) continue;
        const float sx = (cx / cw + 1) * 640.0f, sy = (1 - cy / cw) * 360.0f;
        x0 = std::min(x0, sx), x1 = std::max(x1, sx), y0 = std::min(y0, sy), y1 = std::max(y1, sy);
    }
    if (x1 > x0 && y1 > y0) clothX0_ = x0, clothY0_ = y0, clothX1_ = x1, clothY1_ = y1;
    if (SDL_getenv("GD09_CLOTHLOG") && cloth_->polls() % 60 == 1) {
        float zmin = 1e9f, zmax = -1e9f;
        for (size_t i = 0; i + 2 < v->size(); i += 16) zmin = std::min(zmin, (*v)[i + 2]), zmax = std::max(zmax, (*v)[i + 2]);
        SDL_Log("cloth %s: screen %.0f..%.0f x %.0f..%.0f, z %.1f..%.1f", mesh.name.c_str(), double(x0), double(x1), double(y0), double(y1), double(zmin), double(zmax));
    }
}

void UiView::addHit(const std::string& key, const float lo[3], const float hi[3], const Mat4& world) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int c = 0; c < 8; ++c) {
        const Vec3 p = world.transformPoint({c & 1 ? hi[0] : lo[0], c & 2 ? hi[1] : lo[1], c & 4 ? hi[2] : lo[2]});
        const Mat4& m = viewProj_;
        const float cx = m.at(0, 0) * p.x + m.at(0, 1) * p.y + m.at(0, 2) * p.z + m.at(0, 3);
        const float cy = m.at(1, 0) * p.x + m.at(1, 1) * p.y + m.at(1, 2) * p.z + m.at(1, 3);
        const float cw = m.at(3, 0) * p.x + m.at(3, 1) * p.y + m.at(3, 2) * p.z + m.at(3, 3);
        if (cw <= 1e-4f) return;  // behind the camera
        const float sx = (cx / cw + 1) * 640.0f, sy = (1 - cy / cw) * 360.0f;
        x0 = std::min(x0, sx), x1 = std::max(x1, sx), y0 = std::min(y0, sy), y1 = std::max(y1, sy);
    }
    if (x1 > x0 && y1 > y0) hits_.push_back({key, x0, y0, x1, y1});
}

void UiView::addLayoutHit(const std::string& key, const TextLayout& layout, const Mat4& world) {
    if (layout.verts.empty()) return;
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    for (const scene::MeshVertex& v : layout.verts)
        for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v.pos[k]), hi[k] = std::max(hi[k], v.pos[k]);
    addHit(key, lo, hi, world);
}

void UiView::addMask(const scene::ScreenMask& m) {
    MaskDraw d;
    d.rgba = m.color;
    if (const scene::Mat* mat = findMat(m, m.mat)) {
        float rgb[3] = {mat->color[0], mat->color[1], mat->color[2]};
        float a = mat->color[3];
        if (const ScenePose::MatState* s = pose_.mat(mat)) {
            if (s->hasColor) rgb[0] = s->rgb[0], rgb[1] = s->rgb[1], rgb[2] = s->rgb[2];
            if (s->hasAlpha) a = s->alpha;
        }
        for (int k = 0; k < 3; ++k) d.rgba[size_t(k)] *= rgb[k];
        d.rgba[3] *= a;
        d.blend = mat->blend;
        // RndScreenMask draws its quad with the mat: a texture's alpha shapes it
        // (unlockvenue<n>.milo's matte.mask: black through light_gw.tex).
        if (!mat->diffuseTex.empty()) d.texture = cache_.texture(mat, mat->diffuseTex).id;
    }
    d.rect = m.screenRect;
    if (d.rgba[3] > 0.001f) masks_.push_back(d);
}

void UiView::drawObject(MaterialRenderer& r, const scene::Object& o, int depth) {
    if (depth > 16) return;
    if (!texRenderedObjs_.empty() && drawingInto_ != &o && texRenderedObjs_.count(&o)) return;  // drawn into its texture
    // A proxy something draws through (the store's guitar.pxy) draws with
    // its group, whatever its own showing (store.milo's is off) [I: GH2's
    // GuitarDisplayPanel shows it as it loads the guitar].
    if (o.as<scene::UIProxy>())
        if (auto it = objectDraws.find(o.name); it != objectDraws.end() && it->second) return it->second(r);
    // A3-012 (rules2 1.1): the tutorial panels draw their named groups
    // whatever the groups' own showing (hidden in tutorial.milo, so the main
    // panel does not draw them itself); what they hold keeps its own.
    if (!pose_.showing(&o) && !(depth == 0 && !drawOnly_.empty())) return;
    // An object holding an inline proxied directory (qp_endgame.milo's
    // player0..3) draws that directory's objects under its own transform;
    // one a TexRenderer draws into its texture (the song list, the slots)
    // is drawn there only.
    if (o.as<scene::DirObj>()) {
        if (!o.dir) return;
        for (const auto& [owner, sub] : o.dir->subdirs)
            if (sub && owner == o.name) {
                if (texRendered_.count(sub.get())) return;
                pose_.setDirBase(sub.get(), &o);
                // A RndDir with an environ draws its objects in it (RndDir's
                // `environ`, SyncProperty RB 0x821B3438) [C]: loading.milo's
                // four band icons (load_icon_*: intruments.env, a warm white
                // point light) were drawn in ornate_leader.grp's dim one.
                const auto* own = o.as<scene::DirObj>();
                const scene::Environ* env = nullptr;
                if (own->hasRnd && !own->rnd.environment.empty()) {
                    env = sub->find<scene::Environ>(own->rnd.environment);
                    if (!env) env = o.dir->resolve<scene::Environ>(own->rnd.environment);
                }
                const LightEnv saved = env ? r.lightEnv() : LightEnv{};
                if (env) r.setLightEnv(cache_.lightEnv(*env, &pose_));
                drawRoots(r, *sub);
                if (env) r.setLightEnv(saved);
                return;
            }
        return;
    }
    if (const auto* g = o.as<scene::Group>()) {
        // A group's environ lights its objects (RndGroup draws with its
        // environ selected; main.milo's buttons.grp: main_buttons.env, whose
        // lights give the buttons' metal words their look; without it the
        // panel's logo.env point light, near the words' plane, left their
        // first letters dark).
        const scene::Environ* env = nullptr;
        if (!g->environment.empty() && o.dir) env = o.dir->resolve<scene::Environ>(g->environment);
        const LightEnv saved = env ? r.lightEnv() : LightEnv{};
        if (env) r.setLightEnv(cache_.lightEnv(*env, &pose_));
        const float savedAlpha = envAlpha_;
        if (env) envAlpha_ *= envAlphaOf(*env);
        if (envAlpha_ > 0.0f)
            for (const std::string& name : g->objects)
                if (const scene::Object* c = o.dir ? o.dir->resolve(name) : find(name); c && c != &o) drawObject(r, *c, depth + 1);
        envAlpha_ = savedAlpha;
        if (env) r.setLightEnv(saved);
        return;
    }
    if (o.as<scene::ParticleSys>()) return drawParticles(r, o);
    // C59 (docs/spec/gd09_render_misc.md D.3): a spotlight's draw queues it
    // into the drawer when its sphere is in view (the colour test is the
    // drawer pass's, render/spotlight_view.cpp); its can, beam and extras
    // are drawn by drawSpotlights. An RndFlare likewise.
    if (const auto* sp = o.as<scene::Spotlight>()) {
        const bool in = sp->decoded && sphereInView(o, sp->draw.sphere);
        if (in) spotQueue_.push_back(sp);
        if (static const bool lg = SDL_getenv("GD09_SPOTS_DUMP") != nullptr; lg) {
            static std::set<std::string> seen;
            if (seen.insert(sp->name + (in ? "+" : "-")).second) SDL_Log("ui spot %s reached: decoded %d in view %d", sp->name.c_str(), int(sp->decoded), int(in));
        }
        return;
    }
    if (const auto* fl = o.as<scene::Flare>()) {
        if (fl->decoded) flareQueue_.push_back(fl);
        return;
    }
    if (const auto* m = o.as<scene::Mesh>()) {
        if (!cache_.mesh(m)) return;
        // GD09_HIDEMESH=<substring>: meshes so named not drawn (C50 debug).
        // C54: a comma-separated list of substrings.
        if (static const char* hideMesh = SDL_getenv("GD09_HIDEMESH"); hideMesh) {
            static const std::vector<std::string> parts = [] {
                std::vector<std::string> v;
                std::string s = SDL_getenv("GD09_HIDEMESH");
                for (size_t a = 0; a <= s.size();) {
                    const size_t b = std::min(s.find(',', a), s.size());
                    if (b > a) v.push_back(s.substr(a, b - a));
                    a = b + 1;
                }
                return v;
            }();
            for (const std::string& h : parts)
                if (m->name.find(h) != std::string::npos) return;
        }
        // GD09_MESHGEO=<name>: that mesh's vertices against its lights, once (C50 debug).
        if (static const char* geo = SDL_getenv("GD09_MESHGEO"); geo && m->name == geo) {
            static bool done = false;
            // C52: GD09_MESHGEO_EACH=1 logs again whenever the light set changes.
            static float lastSig = -1;
            float sig = float(r.lightEnv().lightCount) + r.lightEnv().envAmbient.x * 7 + r.lightEnv().ambient.x * 13 + float(r.lightEnv().directional) * 17 +
                        float(r.lightEnv().fog) * 19 + float(r.lightEnv().projectedCount) * 23 + float(r.lightEnv().shadowMap.id) * 0.37f +
                        float(r.lightEnv().colorAdjust) * 29 + r.lightEnv().colorAdjustRows[0][0] * 31 + r.lightEnv().colorAdjustRows[1][3] * 37 + float(r.lightEnv().fade) * 41 +
                        float(r.lightEnv().spot[0].id) * 0.043f;
            for (int i = 0; i < r.lightEnv().lightCount; ++i)
                sig += r.lightEnv().lights[i].vec.x * 0.001f * float(i + 1) + r.lightEnv().lights[i].color.x * 3.1f * float(i + 2) + r.lightEnv().lights[i].range * 0.01f;
            if (SDL_getenv("GD09_MESHGEO_EACH") && std::fabs(sig - lastSig) > 1e-4f) done = false;
            lastSig = sig;
            if (!done) {
                done = true;
                const LightEnv& le = r.lightEnv();
                SDL_Log("meshgeo %s: env ambient %.3f envAmbient %.3f %.3f %.3f directional %d fog %d projected %d shadow %u count %d cadj %d rows %.2f %.2f fade %d spot0 %u", m->name.c_str(), double(le.ambient.x), double(le.envAmbient.x),
                        double(le.envAmbient.y), double(le.envAmbient.z), int(le.directional), int(le.fog), le.projectedCount, le.shadowMap.id, le.lightCount, int(le.colorAdjust), double(le.colorAdjustRows[0][0]), double(le.colorAdjustRows[0][3]), int(le.fade), le.spot[0].id);
                const scene::Xfm w = pose_.world(m);
                float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
                for (const auto& v : m->verts)
                    for (int k = 0; k < 3; ++k) {
                        const float p = w.pos[size_t(k)] + w.rot[size_t(0 * 3 + k)] * v.pos[0] + w.rot[size_t(1 * 3 + k)] * v.pos[1] + w.rot[size_t(2 * 3 + k)] * v.pos[2];
                        lo[k] = std::min(lo[k], p), hi[k] = std::max(hi[k], p);
                    }
                if (const scene::Mat* gm = findMat(*m, m->mat))
                    SDL_Log("meshgeo %s: mat %s wrap %d ppl %d tex '%s' normal '%s' texgen %d blend %d prelit %d", m->name.c_str(), gm->name.c_str(), gm->texWrap, int(gm->perPixelLit),
                            gm->diffuseTex.c_str(), gm->normalMap.c_str(), gm->texGen, gm->blend, int(gm->prelit)),
                    SDL_Log("meshgeo %s: texXfm rot %.3f %.3f %.3f / %.3f %.3f %.3f / %.3f %.3f %.3f pos %.3f %.3f %.3f", m->name.c_str(), double(gm->texXfm.rot[0]), double(gm->texXfm.rot[1]),
                            double(gm->texXfm.rot[2]), double(gm->texXfm.rot[3]), double(gm->texXfm.rot[4]), double(gm->texXfm.rot[5]), double(gm->texXfm.rot[6]), double(gm->texXfm.rot[7]),
                            double(gm->texXfm.rot[8]), double(gm->texXfm.pos[0]), double(gm->texXfm.pos[1]), double(gm->texXfm.pos[2]));
                SDL_Log("meshgeo %s: %zu verts, bbox %.1f %.1f %.1f .. %.1f %.1f %.1f", m->name.c_str(), m->verts.size(), double(lo[0]), double(lo[1]), double(lo[2]), double(hi[0]), double(hi[1]), double(hi[2]));
                for (int i = 0; i < le.lightCount; ++i) {
                    const Light& L = le.lights[i];
                    if (L.directional) continue;
                    int inRange = 0, facing = 0, back = 0;
                    float best = 0;
                    for (const auto& v : m->verts) {
                        float p[3], n[3];
                        for (int k = 0; k < 3; ++k) {
                            p[k] = w.pos[size_t(k)] + w.rot[size_t(0 * 3 + k)] * v.pos[0] + w.rot[size_t(1 * 3 + k)] * v.pos[1] + w.rot[size_t(2 * 3 + k)] * v.pos[2];
                            n[k] = w.rot[size_t(0 * 3 + k)] * v.normal[0] + w.rot[size_t(1 * 3 + k)] * v.normal[1] + w.rot[size_t(2 * 3 + k)] * v.normal[2];
                        }
                        const float d[3] = {L.vec.x - p[0], L.vec.y - p[1], L.vec.z - p[2]};
                        const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                        const float nl = (n[0] * d[0] + n[1] * d[1] + n[2] * d[2]) / std::max(len, 1e-4f) / std::max(1e-4f, std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]));
                        if (len >= L.range) continue;
                        if (SDL_getenv("GD09_MESHGEO_VERTS"))
                            SDL_Log("meshgeo   light %d vert %.1f %.1f %.1f n %.2f %.2f %.2f dist %.0f nl %.2f uv %.2f %.2f", i, double(p[0]), double(p[1]), double(p[2]), double(n[0]), double(n[1]),
                                    double(n[2]), double(len), double(nl), double(v.uv[0]), double(v.uv[1]));
                        ++inRange;
                        if (nl > 0) ++facing; else ++back;
                        best = std::max(best, nl * (L.range - len) / std::max(1.0f, L.range - L.falloffStart));
                    }
                    SDL_Log("meshgeo %s: light %d at %.1f %.1f %.1f range %.0f colour %.2f %.2f %.2f: %d verts in range, %d facing, %d back, best %.2f", m->name.c_str(), i, double(L.vec.x),
                            double(L.vec.y), double(L.vec.z), double(L.range), double(L.color.x), double(L.color.y), double(L.color.z), inRange, facing, back, double(best));
                }
            }
        }
        // GD09_MESHENVLOG=1: each mesh's light set, once (C50 debug).
        if (static const bool meshEnvLog = SDL_getenv("GD09_MESHENVLOG") != nullptr; meshEnvLog) {
            static std::set<std::pair<const scene::Mesh*, int>> seen;
            const LightEnv& le = r.lightEnv();
            if (seen.insert({m, int(le.envAmbient.x * 1e4f) * 16 + le.projectedCount}).second) {
                const scene::Xfm w = pose_.world(m);
                SDL_Log("meshenv %s: ambient %.4f, %d lights (%d projected), light0 %.1f %.1f %.1f, pos %.1f %.1f %.1f", m->name.c_str(), double(le.envAmbient.x), le.lightCount, le.projectedCount,
                        double(le.lights[0].vec.x), double(le.lights[0].vec.y), double(le.lights[0].vec.z), double(w.pos[0]), double(w.pos[1]), double(w.pos[2]));
            }
        }
        const auto mm = meshMat_.find(m->name);
        if (cloth_ && !m->bones.empty())
            if (const GpuMesh* g = cloth_->skinned(*m, pose_)) {
                drawMesh(r, cache_, *m, toMat4(scene::Xfm{}), &pose_, findMat(*m, mm != meshMat_.end() ? mm->second : m->mat), nullptr, g);
                ++meshesDrawn_;
                clothBounds(*m);
                return;
            }
        const float envTint[4] = {1, 1, 1, envAlpha_};
        drawMesh(r, cache_, *m, toMat4(pose_.world(m)), &pose_, findMat(*m, mm != meshMat_.end() ? mm->second : m->mat), envAlpha_ < 1.0f ? envTint : nullptr);
        ++meshesDrawn_;
        return;
    }
    if (const auto* t = o.as<scene::Text>()) return drawText(r, *t);
    if (const auto* l = o.as<scene::BandLabel>()) {
        // LOADING (loading.milo's loading.lbl) is graded as the band icons
        // beside it (owner, 11-12, from the original; D49, replaces D44's
        // flat white): its focus colour (custom_colors 0xfdfdfd, white as the
        // icons' materials) lit as the icons are lit: intruments.env's
        // instruments.lit (warm 1 1 0.68, range 500, falloff from 200;
        // parented to ornate_leader.grp, the label's group) where the four
        // icons stand relative to it, so the word takes the light the icons
        // take; with loading.tnm's sweep light loading.lit (range 35, keys 0
        // / 25 / 50 across the word, from the label's own ornate_leader.env)
        // [C data: the lights, colours and the sweep; I: that RB lights the
        // word so]. Lit at its own place the word stayed grey (p97 44).
        if (l->bigEndian && l->name == "loading.lbl" && l->textStyle == "custom_colors" && l->dir && l->dir->find<scene::TransAnim>("loading.tnm")) {
            std::array<float, 3> c{};
            const scene::Environ* icons = l->dir->resolve<scene::Environ>("intruments.env");
            if (icons && styles_.textStyleColor(l->textStyle, l->customColors, scene::UiState::Focused, c)) {
                LightEnv le = cache_.lightEnv(*icons, &pose_);
                // The icons' middle (load_icon_*) and the word's place.
                float mid[3] = {0, 0, 0};
                int n = 0;
                // C29 (GAP-021): RB2's icons are load_icon_0..3 (the proxied
                // load_icon_guitar / _vox / _drum / _bass.milo, loaded by
                // useProxyFiles); the RB1-era names found none, so the word
                // stayed in the far light (p97 ~30 against the original's ~200).
                for (int i = 0; i < 4; ++i)
                    if (const scene::Object* o = l->dir->resolve("load_icon_" + std::to_string(i)); o && o->as<scene::DirObj>()) {
                        const scene::Xfm w = pose_.world(o);
                        for (int k = 0; k < 3; ++k) mid[k] += w.pos[size_t(k)];
                        ++n;
                    }
                const scene::Xfm lw = componentWorld(*l);
                for (int i = 0; n && i < le.lightCount; ++i)
                    if (!le.lights[i].directional && !le.directional) {
                        le.lights[i].vec.x += lw.pos[0] - mid[0] / float(n);
                        le.lights[i].vec.y += lw.pos[1] - mid[1] / float(n);
                        le.lights[i].vec.z += lw.pos[2] - mid[2] / float(n);
                    }
                if (const scene::Environ* own = l->dir->resolve<scene::Environ>("ornate_leader.env")) {
                    scene::Environ sweep = *own;
                    sweep.lights.clear();
                    if (l->dir->resolve<scene::Light>("loading.lit")) sweep.lights.push_back("loading.lit");
                    const LightEnv se = cache_.lightEnv(sweep, &pose_);
                    for (int i = 0; i < se.lightCount && le.lightCount < 4; ++i) le.lights[le.lightCount++] = se.lights[i];
                }
                const LightEnv saved = r.lightEnv();
                r.setLightEnv(le);
                drawLabel(r, *l, &l->band, c.data());
                r.setLightEnv(saved);
                return;
            }
        }
        // Rock Band: the text style's preset colour (BandTextComp) [C].
        std::array<float, 3> c{};
        if (l->bigEndian && styles_.textStyleColor(l->textStyle, l->customColors, stateOf(*l) == scene::UiState::Disabled ? scene::UiState::Disabled : scene::UiState::Normal, c))
            return drawLabel(r, *l, &l->band, c.data());
        return drawLabel(r, *l, &l->band, l->color.data());
    }
    if (const auto* b = o.as<scene::BandButton>()) {
        // C27: a sub-menu bar still turned away (unfolding) is not seen.
        if (scene::Xfm turn; !enterFrames_.empty())
            if (bool away = false; enterTurn(o, turn, away) && away) return;
        // RB's BandButton: its type's resource meshes per state (border,
        // inlay), then its text_mesh (a modelled word in the same resource,
        // e.g. button_main.milo's solo.mesh), then the label text (the
        // "null" font on the main menu) [C data: ui_objects.dtb BandButton
        // types; how the text mesh takes the state: I].
        drawStyleMeshes(r, o);
        if (!b->textMesh.empty()) {
            const scene::UiStyle style = styles_.style(b->cls, b->header.type);
            if (scene::Milo* res = resource(style.resourceFile.empty() ? style.classResourceFile : style.resourceFile))
                if (const scene::Mesh* m = res->find<scene::Mesh>(b->textMesh)) drawMeshAt(r, *m, nullptr, componentWorld(o));
        }
        // The type's text_env lights the label (ui_objects.dta
        // BAND_BUTTON_MAIN_SUBMENU: "Environ.env", ambient 0.45 and Light.lit)
        // [C data] (C17, GD09_TEXT_ENV=0: the panel's).
        static const bool textEnvOn = !SDL_getenv("GD09_TEXT_ENV") || std::string(SDL_getenv("GD09_TEXT_ENV")) != "0";
        if (textEnvOn) {
            const scene::UiStyle style = styles_.style(b->cls, b->header.type);
            if (const ::DataNode* te = style.node ? style.node->find("text_env") : nullptr; te && te->children.size() > 1 && te->children[1].isText())
                if (scene::Milo* res = resource(style.resourceFile.empty() ? style.classResourceFile : style.resourceFile))
                    if (const scene::Environ* e = res->find<scene::Environ>(te->textAt(1))) {
                        const LightEnv saved = r.lightEnv();
                        // The resource's lights stand in the resource's space:
                        // each button's copy has them where the button is [I].
                        LightEnv le = cache_.lightEnv(*e, &pose_);
                        // Research aid (rules5 §5, A3-005), off by default:
                        // GD09_DISABLEDLIGHT=1 lights every state's text with
                        // the whole Environ.env, its light at the focused
                        // button. Measured (DRUM TRAINER, brightest 0.5 %):
                        // ambient only 55/54/50, full env at each button
                        // 146/143/109, at the focused one 89/87/72; the
                        // original 67/65/58. Neither matches: left as before.
                        static const bool dlLegacy = SDL_getenv("GD09_DISABLEDLIGHT") == nullptr;
                        scene::Xfm cw = componentWorld(o);
                        // Audit 3 rules 5 §5: the type's resource (one
                        // Environ.env, one Light.lit) is shared by the
                        // panel's buttons of the type; its light stands at
                        // the focused one (where focus_anim_loop runs), so
                        // a greyed row two below takes a little of it
                        // [I: fits trsub.jpg's 0.07 share].
                        if (!dlLegacy && stateOf(o) != scene::UiState::Focused)
                            if (const scene::Object* fo = find(focus_); fo && fo != &o && fo->cls == o.cls && fo->header.type == o.header.type) cw = componentWorld(*fo);
                        // Audit 3 rules6 §3 [T]: each button has its own
                        // Light.lit (button_submenu_nozbuffer.milo, under
                        // highlight.mesh) and a label is lit only by its own
                        // button's light, in every state: in the label's
                        // local frame (before its scale) at (321.6, -20.5,
                        // -11.3) when not focused (normal or disabled), at
                        // (55.9, -22.8, -11.2) when focused; Lambert N.L, no
                        // distance falloff (the record's range equals its
                        // falloff start: the game applies none). Disabled
                        // DRUM TRAINER then rises 61 -> 71 (R) left to right
                        // as in the original. GD09_LABELLIGHT_LEGACY=1: as
                        // before (ambient only unless focused, the record's
                        // place).
                        static const bool labelLightLegacy = SDL_getenv("GD09_LABELLIGHT_LEGACY") != nullptr;
                        // The focused row keeps the record's place: at the
                        // traced focused place (55.9, -22.8, -11.2) TUTORIALS'
                        // brightest columns went 201/218/215/168 against the
                        // original's 163/209/225/211 (the record's place:
                        // 149/177/221/216) [M: r65 train.png; I: the focus
                        // animation moves the light]. GD09_LABELLIGHT_FOCUSED=1:
                        // the traced place for the focused row too.
                        static const bool focTraced = SDL_getenv("GD09_LABELLIGHT_FOCUSED") != nullptr;
                        const bool ownLight = dlLegacy && !labelLightLegacy && (focTraced || stateOf(o) != scene::UiState::Focused);
                        for (int i = 0; i < le.lightCount; ++i) {
                            Light& L = le.lights[i];
                            const bool dirLight = le.directional || L.directional;
                            scene::Xfm lx;
                            if (ownLight && !dirLight) {
                                const bool foc = stateOf(o) == scene::UiState::Focused;
                                lx.pos = foc ? std::array<float, 3>{55.9f, -22.8f, -11.2f} : std::array<float, 3>{321.6f, -20.5f, -11.3f};
                                const scene::Xfm wx = scene::compose(lx, cw);
                                L.vec = {wx.pos[0], wx.pos[1], wx.pos[2]};
                                L.range = 0, L.falloffStart = 0;
                                if (SDL_getenv("GD09_LABELLIGHTLOG")) {
                                    static int n = 0;
                                    if (n++ % 200 < 8)
                                        SDL_Log("labellight %s state %d label %.1f %.1f %.1f light %.1f %.1f %.1f colour %.3f %.3f %.3f amb %.3f", o.name.c_str(), int(stateOf(o)),
                                                double(cw.pos[0]), double(cw.pos[1]), double(cw.pos[2]), double(L.vec.x), double(L.vec.y), double(L.vec.z), double(L.color.x),
                                                double(L.color.y), double(L.color.z), double(le.envAmbient.x));
                                }
                            } else if (dirLight) {
                                // a direction: turned only
                                const float v[3] = {L.vec.x, L.vec.y, L.vec.z};
                                float w[3];
                                for (int k = 0; k < 3; ++k) w[k] = v[0] * cw.rot[size_t(k)] + v[1] * cw.rot[size_t(3 + k)] + v[2] * cw.rot[size_t(6 + k)];
                                L.vec = normalize(Vec3{w[0], w[1], w[2]});
                            } else {
                                lx.pos = {L.vec.x, L.vec.y, L.vec.z};
                                const scene::Xfm wx = scene::compose(lx, cw);
                                L.vec = {wx.pos[0], wx.pos[1], wx.pos[2]};
                            }
                        }
                        // The type's focus_anim_loop (loop.anim) runs on the
                        // focused button only; its light lights only that one
                        // [I: the reference's disabled DRUM TRAINER at about
                        // the ambient, 128 x 0.45: 53 measured, 58 expected].
                        if (dlLegacy && labelLightLegacy && stateOf(o) != scene::UiState::Focused) le.lightCount = 0;
                        r.setLightEnv(le);
                        drawLabel(r, *b, &b->band, nullptr);
                        r.setLightEnv(saved);
                        return;
                    }
        }
        return drawLabel(r, *b, &b->band, nullptr);
    }
    // RB labels (UILabel rev 8) carry their own text fields [C].
    if (const auto* u = o.as<scene::UILabel>()) return drawLabel(r, *u, u->bigEndian && u->labelRev >= 8 ? &u->style : nullptr, nullptr);
    if (o.as<scene::UIList>()) return drawList(r, o);
    if (o.as<scene::BandTextEntry>()) return drawTextEntry(r, o);
    if (const auto* sm = o.as<scene::ScreenMask>()) {
        const size_t before = masks_.size();
        addMask(*sm);
        if (maskNow && masks_.size() > before) {
            const MaskDraw d = masks_.back();
            masks_.pop_back();
            maskNow(d);
        }
        return;
    }
    if (o.cls == "BandHighlight") return drawHighlight(r, o);
    if (o.as<scene::UIProxy>() || o.as<scene::BandPlacer>()) {
        if (auto it = objectDraws.find(o.name); it != objectDraws.end() && it->second) it->second(r);
        return;
    }
    if (o.as<scene::UIPicture>() || o.as<scene::CheckBox>() || o.as<scene::BandSlider>()) return drawStyleMeshes(r, o);
    if (o.as<scene::PlayerDiffIcon>()) return drawPlayerDiff(r, o);
    if (o.as<scene::StarDisplay>()) return drawStarDisplay(r, o);
    if (o.as<scene::InstrumentDifficultyDisplay>()) return drawIdd(r, o);
}

// C12 (r7 3.2-3.4): The Beatles' InstrumentDifficultyDisplay. Its type
// (ui_objects.dta default: resource/instrument_difficulty_display.milo,
// difficulty_anim difficulty.anim, vocal_part.mesh with vocal_part1..3.mat,
// instrument.lbl, no_part.lbl, anim_speed 3) [C data]. After a property
// change the target frame is has_part ? difficulty + 1 : 0 and the step
// |current - target|; each draw moves the frame toward the target by
// seconds x anim_speed x step (so 1/3 s, linear), plays difficulty.anim
// there (diff_meter.mat alpha 0 at frames 0-1; difficulty.mesh x by tier;
// red at frame 7), and draws the resource whole under the component, the
// vocal part mesh (num_vocal_parts > 0, vocal_part<N>.mat), no_part.lbl
// (no part) and instrument.lbl (show_instrument) as its copies [C].
// GD09_IDD_LEGACY=1: not drawn.
UiView::IddState& UiView::iddState(const scene::Object& c) {
    IddState& st = idd_[c.name];
    if (!st.init) {
        st.init = true;
        if (const auto* d = c.as<scene::InstrumentDifficultyDisplay>()) {
            st.inst = d->instrumentType, st.difficulty = d->difficulty, st.vocalParts = d->numVocalParts;
            st.hasPart = d->hasPart, st.showInstrument = d->showInstrument;
        }
        st.target = st.cur = st.hasPart ? float(st.difficulty + 1) : 0.0f;
    }
    return st;
}

void UiView::setIdd(const scene::Object& c, const std::string& prop, int value, const std::string& text) {
    IddState& st = iddState(c);
    if (prop == "difficulty") st.difficulty = value;
    else if (prop == "has_part") st.hasPart = value != 0;
    else if (prop == "num_vocal_parts") st.vocalParts = value;
    else if (prop == "show_instrument") st.showInstrument = value != 0;
    else if (prop == "instrument_type") st.inst = text;
    st.target = st.hasPart ? float(st.difficulty + 1) : 0.0f;
    st.step = std::fabs(st.cur - st.target);
}

void UiView::drawIdd(MaterialRenderer& r, const scene::Object& c) {
    static const bool legacy = SDL_getenv("GD09_IDD_LEGACY") != nullptr;
    if (legacy) return;
    const scene::UiStyle style = styles_.style(c.cls, c.header.type);
    scene::Milo* res = resource(style.resourceFile.empty() ? style.classResourceFile : style.resourceFile);
    if (!res) return;
    const auto text = [&](const char* key, const char* def) {
        if (style.node)
            if (const ::DataNode* n = style.node->find(key); n && n->children.size() > 1 && n->children[1].isText()) return n->children[1].s;
        return std::string(def);
    };
    float speed = 3;
    if (style.node)
        if (const ::DataNode* n = style.node->find("anim_speed"); n && n->children.size() > 1) speed = n->floatAt(1);
    IddState& st = iddState(c);
    const uint64_t now = SDL_GetTicksNS();
    const float dt = st.lastNs ? std::min(0.1f, float(double(now - st.lastNs) / 1e9)) : 0.0f;
    st.lastNs = now;
    if (st.cur != st.target) {
        const float mv = dt * speed * st.step;
        st.cur = st.cur < st.target ? std::min(st.target, st.cur + mv) : std::max(st.target, st.cur - mv);
    }
    if (const scene::Object* anim = res->find(text("difficulty_anim", "difficulty.anim"))) applyPropAnim(*anim, st.cur, 0);
    const scene::Xfm cw = componentWorld(c);
    ScenePose rp;
    const scene::Object* vmesh = res->find(text("vocal_part_mesh", "vocal_part.mesh"));
    const auto* ilbl = res->find<scene::BandLabel>(text("instrument_label", "instrument.lbl"));
    const auto* nlbl = res->find<scene::BandLabel>(text("no_part_label", "no_part.lbl"));
    // The resource whole, its originals of the copies hidden.
    for (const scene::Object* o : {vmesh, static_cast<const scene::Object*>(ilbl), static_cast<const scene::Object*>(nlbl)})
        if (o) pose_.setShowing(o, false);
    {
        std::set<std::string> held;
        addDrawChildren(res->root(), held);
        std::vector<const scene::Object*> roots;
        for (const auto& o : res->root().objects)
            if (!held.count(o->name) && drawOf(o.get()) && o.get() != vmesh && o.get() != ilbl && o.get() != nlbl) roots.push_back(o.get());
        gfx::sortDraws(roots);
        std::vector<const scene::Object*> flat;
        std::function<void(const scene::Object*, int)> walk = [&](const scene::Object* o, int depth) {
            if (depth > 6 || !pose_.showing(o)) return;
            if (const auto* g = o->as<scene::Group>()) {
                for (const std::string& m : g->objects)
                    if (const scene::Object* x = res->find(m)) walk(x, depth + 1);
                return;
            }
            if (o->as<scene::Mesh>() && o != vmesh) flat.push_back(o);
        };
        for (const scene::Object* o : roots) walk(o, 0);
        // The resource's own parent chain, with the anim's locals.
        auto resWorld = [&](const scene::Object* o) {
            scene::Xfm x = pose_.local(o);
            for (int d = 0; d < 8; ++d) {
                const scene::Trans* t = transOf(o);
                const scene::Object* p = t && !t->parent.empty() ? res->find(t->parent) : nullptr;
                if (!p || p == o || !transOf(p)) break;
                x = scene::compose(x, pose_.local(p)), o = p;
            }
            return scene::compose(x, cw);
        };
        static const bool iddLog = SDL_getenv("GD09_UILOG") != nullptr;
        static std::set<const scene::Object*> logged;
        for (const scene::Object* o : flat) {
            const auto* m = o->as<scene::Mesh>();
            if (iddLog && logged.insert(o).second) {
                std::string b;
                for (const auto& bn : m->bones) b += " " + bn.name;
                const scene::Xfm w = resWorld(o);
                int bad = 0;
                for (const auto& v : m->verts)
                    for (int k = 0; k < 4; ++k) bad += v.color[k] > 0 && v.bones[k] != k ? 1 : 0;
                SDL_Log("ui: idd %s mesh %s bones%s (%d weights off order) at %.2f %.2f %.2f; instrument.lbl align %x fit %u w %.1f", c.name.c_str(), m->name.c_str(), b.c_str(), bad, double(w.pos[0]), double(w.pos[1]), double(w.pos[2]), ilbl ? ilbl->band.alignment : 0u, ilbl ? ilbl->band.fitText : 0u, ilbl ? double(ilbl->band.width) : 0.0); if (ilbl && logged.insert(ilbl).second) { const scene::Xfm lw = rp.world(ilbl); SDL_Log("ui: idd instrument.lbl local %.2f %.2f %.2f parent %s", double(lw.pos[0]), double(lw.pos[1]), double(lw.pos[2]), transOf(ilbl) ? transOf(ilbl)->parent.c_str() : "-"); }
            }
            // diff_meter.mesh is skinned to diff_meter_b2.mesh (its left
            // end) and difficulty.mesh (its right end, moved by the anim):
            // the fill stretches to the tier [C data: its bones].
            static const bool skinLegacy = SDL_getenv("GD09_IDDSKIN_LEGACY") != nullptr;
            if (!m->bones.empty() && !skinLegacy && cache_.mesh(m)) {
                // Skinned on the CPU in world space (any bone order).
                std::vector<scene::Xfm> xf(m->bones.size());
                for (size_t bi = 0; bi < m->bones.size(); ++bi) {
                    const scene::Object* bo = res->find(m->bones[bi].name);
                    xf[bi] = scene::compose(m->bones[bi].offset, bo ? resWorld(bo) : resWorld(o));
                }
                std::vector<float> out = packVertices(*m);
                const size_t n = std::min(m->verts.size(), out.size() / 16);
                for (size_t vi = 0; vi < n; ++vi) {
                    const scene::MeshVertex& v = m->verts[vi];
                    float w[4] = {v.color[0], v.color[1], v.color[2], v.color[3]};
                    for (int k = 0; k < 4; ++k)
                        if (v.bones[k] >= xf.size()) w[k] = 0;
                    float sum = w[0] + w[1] + w[2] + w[3];
                    float p[3] = {0, 0, 0};
                    for (int k = 0; k < 4; ++k) {
                        if (w[k] <= 0) continue;
                        const scene::Xfm& x = xf[v.bones[k]];
                        for (int cc = 0; cc < 3; ++cc)
                            p[cc] += w[k] / sum * (v.pos[0] * x.rot[size_t(cc)] + v.pos[1] * x.rot[size_t(3 + cc)] + v.pos[2] * x.rot[size_t(6 + cc)] + x.pos[size_t(cc)]);
                    }
                    float* q = &out[vi * 16];
                    if (sum > 1e-6f) q[0] = p[0], q[1] = p[1], q[2] = p[2];
                    q[6] = q[7] = q[8] = q[9] = 1;
                }
                std::vector<uint16_t> idx;
                idx.reserve(m->faces.size() * 3);
                for (const auto& f : m->faces) idx.insert(idx.end(), {f[0], f[1], f[2]});
                auto& dm = iddMeshes_[c.name + "/" + m->name];
                if (!dm) dm = std::make_unique<DynamicMesh>(cache_.device());
                GpuMesh g = dm->upload(out, idx);
                g.skinned = false;
                drawMesh(r, cache_, *m, Mat4::identity(), &pose_, findMat(*m, m->mat), nullptr, &g);
                ++meshesDrawn_;
            } else {
                drawMeshAt(r, *m, nullptr, resWorld(o));
            }
        }
    }
    static const bool iddLog2 = SDL_getenv("GD09_UILOG") != nullptr;
    if (iddLog2 && (st.lastLogged != st.target || st.lastVp != st.vocalParts)) {
        st.lastLogged = st.target, st.lastVp = st.vocalParts;
        SDL_Log("ui: idd %s inst %s difficulty %d has_part %d vocal_parts %d -> frame %.0f", c.name.c_str(), st.inst.c_str(), st.difficulty, int(st.hasPart), st.vocalParts, double(st.target));
    }
    if (vmesh && st.vocalParts > 0)
        if (const auto* m = vmesh->as<scene::Mesh>()) {
            const std::string mat = text(("vocal_part" + std::to_string(std::clamp(st.vocalParts, 1, 3)) + "_mat").c_str(), "");
            drawMeshAt(r, *m, mat.empty() ? nullptr : res->find<scene::Mat>(mat), scene::compose(SDL_getenv("GD09_IDDCOPYXFM_LEGACY") ? rp.world(vmesh) : rp.local(vmesh), cw));
        }
    if (nlbl && !st.hasPart) drawVenueLabel(r, *nlbl, nlbl->localize ? locale_.text(nlbl->textToken) : nlbl->text, scene::compose(SDL_getenv("GD09_IDDCOPYXFM_LEGACY") ? rp.world(nlbl) : rp.local(nlbl), cw), false);
    // [I] The copies take their own local under the component (the
    // resource's Group.grp left out: "each copy gets the component's world
    // transform"). GD09_IDDCOPYXFM_LEGACY=1: the resource's parent chain.
    static const bool copyLegacy = SDL_getenv("GD09_IDDCOPYXFM_LEGACY") != nullptr;
    auto copyWorld = [&](const scene::Object* o) { return copyLegacy ? scene::compose(rp.world(o), cw) : scene::compose(rp.local(o), cw); };
    if (ilbl && st.showInstrument && !st.inst.empty()) drawVenueLabel(r, *ilbl, st.inst, copyWorld(ilbl), false);
}

// C10: The Beatles' StarDisplay: its type's resource (ui_objects.dta
// (resource_file "resource/star_display.milo") (resource_stars_label
// "stars.lbl") (resource_star_icon_label "star_icon.lbl")
// (resource_stars_fraction_label "stars_fraction.lbl")) [C data]. Up to
// five stars: stars.lbl in its icon font with the locale's <n>_star
// (5_star "*****", 3_star "***__");
// more, or force_fraction_mode: stars_fraction.lbl's story_stars_fmt
// "%i/%i" and star_icon.lbl [C data: the tokens; I: the layout rule].
// The icon font has '*' but no '_': only the earned stars show.
// GD09_STARDISPLAY_LEGACY=1: not drawn.
void UiView::drawStarDisplay(MaterialRenderer& r, const scene::Object& c) {
    static const bool legacy = SDL_getenv("GD09_STARDISPLAY_LEGACY") != nullptr;
    const auto* sd = c.as<scene::StarDisplay>();
    if (legacy || !sd) return;
    const scene::UiStyle style = styles_.style(c.cls, c.header.type);
    scene::Milo* res = resource(style.resourceFile.empty() ? style.classResourceFile : style.resourceFile);
    if (!res) return;
    std::array<int, 2> v{sd->stars, sd->totalStars};
    if (auto it = starValues_.find(c.name); it != starValues_.end()) v = it->second;
    const auto text = [&](const char* key, const char* def) {
        if (style.node)
            if (const ::DataNode* n = style.node->find(key); n && n->children.size() > 1 && n->children[1].isText()) return n->children[1].s;
        return std::string(def);
    };
    ScenePose rp;
    const scene::Xfm cw = componentWorld(c);
    const int total = std::max(0, v[1]), stars = std::clamp(v[0], 0, std::max(0, v[1]));
    if (!sd->forceFraction && total <= 5) {
        if (const auto* l = res->find<scene::BandLabel>(text("resource_stars_label", "stars.lbl"))) {
            // The locale's <n>_star token (5_star "*****"); none for 0.
            const std::string tok = std::to_string(stars) + "_star";
            const std::string str = locale_.find(tok) ? locale_.text(tok) : std::string(size_t(stars), '*');
            drawVenueLabel(r, *l, str, scene::compose(rp.world(l), cw), false);
        }
        return;
    }
    if (const auto* l = res->find<scene::BandLabel>(text("resource_stars_fraction_label", "stars_fraction.lbl")))
    {
        std::string f = locale_.text("story_stars_fmt");
        for (const int n : {stars, total})
            if (const size_t k = f.find_first_of('%'); k != std::string::npos && k + 1 < f.size()) f.replace(k, 2, std::to_string(n));
        drawVenueLabel(r, *l, f, scene::compose(rp.world(l), cw), false);
    }
    if (const auto* l = res->find<scene::BandLabel>(text("resource_star_icon_label", "star_icon.lbl")))
        drawVenueLabel(r, *l, "*", scene::compose(rp.world(l), cw), false);
}

// C31 (GAP-040): RB2's PlayerDiffIcon (the band hub's bottom bar: "E" and
// four member icons, reference 19) [C data: ui_objects.dta's type: the
// resource (resource/challenge_diff_icons.milo), player_meshes 01..04.mesh,
// player_mat player.mat for the band's members, no_player_mat
// player_none.mat for the rest, diff_labels easy / medium / hard /
// expert.lbl, the one of {set diff <d>} shown; the scripts' {set
// num_players} {set diff} (tour.dta update_header)]. The resource's own
// transforms under the component; its other pieces (challenge_bg.mesh,
// players.lbl) are not drawn [I: the reference shows neither].
void UiView::drawPlayerDiff(MaterialRenderer& r, const scene::Object& c) {
    std::array<int, 2> st{0, -1};
    if (auto it = playerDiffs_.find(c.name); it != playerDiffs_.end()) st = it->second;
    drawPlayerDiffAt(r, c, componentWorld(c), st);
}

void UiView::drawPlayerDiffAt(MaterialRenderer& r, const scene::Object& c, const scene::Xfm& cw, const std::array<int, 2>& st) {
    const scene::UiStyle style = styles_.style(c.cls, c.header.type);
    scene::Milo* res = resource(style.resourceFile.empty() ? style.classResourceFile : style.resourceFile);
    if (!res || !style.node) return;
    ScenePose rp;
    auto names = [&](const char* key) {
        std::vector<std::string> v;
        if (const ::DataNode* n = style.node->find(key))
            for (size_t i = 1; i < n->children.size(); ++i)
                if (n->children[i].isText()) v.push_back(n->children[i].s);
        return v;
    };
    const std::vector<std::string> meshes = names("player_meshes"), mats = names("player_mat"), none = names("no_player_mat"), labels = names("diff_labels");
    const scene::Mat* on = mats.empty() ? nullptr : res->find<scene::Mat>(mats[0]);
    const scene::Mat* off = none.empty() ? nullptr : res->find<scene::Mat>(none[0]);
    for (size_t i = 0; i < meshes.size(); ++i) {
        const scene::Mesh* m = res->find<scene::Mesh>(meshes[i]);
        if (!m || !cache_.mesh(m)) continue;
        drawMesh(r, cache_, *m, toMat4(scene::compose(rp.world(m), cw)), nullptr, int(i) < st[0] ? on : off);
        ++meshesDrawn_;
    }
    if (st[1] >= 0 && size_t(st[1]) < labels.size())
        if (const auto* l = res->find<scene::BandLabel>(labels[size_t(st[1])]))
            drawVenueLabel(r, *l, l->localize ? locale_.text(l->textToken) : l->text, scene::compose(rp.world(l), cw), false);
}

// RB's BandHighlight (main_solomode.milo's highlight.hlit): its type's
// resource (resource/highlight.milo) under its panel's focused component:
// on a focus change it takes that component as its parent and slides there
// in anim_duration (0x822FF428 / 0x822FEE60 / 0x822FF4F8); each poll it is
// disabled unless its panel holds the UI's focus, then normal [C]. The
// state picks the bar's material by name, normal.mat (orange) or
// disabled.mat (white) [I: the resource's meshes name normal.mat; the
// slide is not drawn]. Only the resource's shown meshes draw: the bar is
// highlight_sub.mesh (its own textured material, inside the button's rim);
// highlight.mesh, the normal.mat frame, is hidden in the resource [C:
// resource/highlight.milo, its Draw showing flag].
void UiView::drawHighlight(MaterialRenderer& r, const scene::Object& o) {
    const scene::Object* target = nullptr;
    std::string focus = highlightFocus_.empty() ? focus_ : highlightFocus_;
    if (auto sd = scopeDirs_.find(o.dir); sd != scopeDirs_.end()) {
        auto f = scopeFocus_.find(sd->second);
        focus = f != scopeFocus_.end() ? f->second : std::string();
    }
    if (!focus.empty() && o.dir) target = o.dir->resolve(focus);
    if (!target || target == &o || !transOf(target)) return;
    const scene::UiStyle style = styles_.style(o.cls, o.header.type);
    scene::Milo* res = resource(style.resourceFile.empty() ? style.classResourceFile : style.resourceFile);
    if (!res) return;
    scene::Xfm world = componentWorld(o);
    const scene::Xfm at = componentWorld(*target);
    world.pos = at.pos;
    // The highlight itself goes there too (RB2's main.milo: main_highlight.grp
    // hangs from BandHighlight.hlit and carries buttons.lit / waves01.lit,
    // waves.env's lights for main_buttons.grp [C data]): the focused item
    // and its neighbours are lit from the highlight's place.
    if (const scene::Trans* ht = transOf(&o)) {
        scene::Xfm local = pose_.local(&o);
        const scene::Object* parent = !ht->parent.empty() && o.dir ? o.dir->resolve(ht->parent) : nullptr;
        if (parent && parent != &o && transOf(parent)) {
            const Vec3 q = toMat4(pose_.world(parent)).inverseAffine().transformPoint({at.pos[0], at.pos[1], at.pos[2]});
            local.pos = {q.x, q.y, q.z};
        } else {
            local.pos = at.pos;
        }
        pose_.setLocal(&o, local);
    }
    const scene::Mat* bar = res->find<scene::Mat>(uiFocus_ ? "normal.mat" : "disabled.mat");
    // RB2's main_highlight (ui_objects.dta BandHighlight type: (text_edge
    // "right.mesh")) [C data]: the bar's end piece stands at the right end
    // of the focused button's text, so the bar runs under the word and ends
    // with it; the resource places it at x 308 (where its helptext.lbl
    // starts), whatever the word. The word's end: its laid-out width (fit,
    // focus scale) from the button's place, middle-left aligned (the main
    // buttons' 0x21) [I: the end piece's left edge at the text's end].
    std::string edgeMesh;
    float edgeX = 0;
    bool hasEdge = false;
    if (const ::DataNode* te = style.node ? style.node->find("text_edge") : nullptr; te && te->children.size() > 1 && te->children[1].isText())
        if (const auto* lbl = target->as<scene::UILabel>(); lbl && (lbl->style.alignment & 0x0F) == 1)
            if (auto it = labels_.find(lbl); it != labels_.end() && it->second && it->second->font) {
                float w = it->second->layout.maxWidth() * it->second->fit[0];
                const scene::UiState ts = stateOf(*target);
                if (milo_ && milo_->root().self && (ts == scene::UiState::Focused || ts == scene::UiState::Selecting))
                    w *= styles_.focusScale(*milo_->root().self);
                const Vec3 p = toMat4(componentWorld(*target)).transformPoint({w, 0, 0});
                const Vec3 q = toMat4(world).inverseAffine().transformPoint(p);
                edgeMesh = te->children[1].s, edgeX = q.x, hasEdge = true;
            }
    // (mirror_mats "left.mat" "right.mat") (RB2's main_highlight type) [C
    // data]: those materials take the focused component's text colour in
    // its state (the main items' custom_colors focused 0x07b8bc: yellow) [I:
    // what "mirror" does, from the reference's yellow bar under QUICKPLAY].
    if (const ::DataNode* mm = style.node ? style.node->find("mirror_mats") : nullptr)
        if (const auto* lbl = target->as<scene::UILabel>()) {
            std::array<float, 3> c{};
            const scene::Object* panelSelf = milo_ ? milo_->root().self.get() : nullptr;
            const scene::UiState ts = stateOf(*target);
            bool have = lbl->bigEndian && styles_.textStyleColor(lbl->textStyle, lbl->customColors, ts, c);
            if (!have && panelSelf && target->as<scene::BandButton>()) c = styles_.buttonColor(*panelSelf, ts), have = true;
            if (have)
                for (size_t k = 1; k < mm->children.size(); ++k)
                    if (mm->children[k].isText())
                        if (const scene::Mat* mat = res->find<scene::Mat>(mm->children[k].s)) {
                            ScenePose::MatState& st = pose_.matState(mat);
                            st.hasColor = true;
                            st.rgb[0] = c[0], st.rgb[1] = c[1], st.rgb[2] = c[2];
                        }
        }
    for (const auto& obj : res->root().objects)
        if (const auto* m = obj ? obj->as<scene::Mesh>() : nullptr) {
            // The mesh's own place in the resource (the bar stands upright
            // through its rotation), up its parents there.
            scene::Xfm local;
            int depth = 0;
            for (const scene::Object* p = m; p && depth < 8; ++depth) {
                const scene::Trans* t = transOf(p);
                if (!t) break;
                local = scene::compose(local, t->local);
                const scene::Object* up = t->parent.empty() ? nullptr : res->find(t->parent);
                p = up != p ? up : nullptr;
            }
            if (!m->draw.showing) continue;  // highlight.mesh (normal.mat's frame) is hidden in the resource
            if (hasEdge && m->name == edgeMesh) local.pos[0] = edgeX;
            drawMeshAt(r, *m, m->mat == "normal.mat" ? bar : nullptr, scene::compose(local, world));
        }
}

void UiView::drawText(MaterialRenderer& r, const scene::Text& t) {
    const scene::Font* font = t.dir && !t.font.empty() ? t.dir->resolve<scene::Font>(t.font) : nullptr;
    if (!font) return;
    // A plain Text component's string can be replaced too (set_text on a .txt).
    std::string str = t.text;
    if (auto it = findKeyed(overrides_, t); it != overrides_.end()) str = it->second;
    if (str.empty()) return;
    auto& lt = labels_[&t];
    if (!lt || lt->str != str) {
        if (!lt) lt = std::make_unique<LabelText>();
        lt->str = str;
        FontMetrics fm(*font);
        TextStyle st;
        st.size = t.size, st.leading = t.leading, st.wrapWidth = t.wrapWidth, st.italics = t.italics;
        st.align = t.align, st.capsMode = t.capsMode, st.markup = t.markup, st.color = t.color;
        lt->layout = layoutText(&fm, str, st);
        lt->font = font;
    }
    texts_.probeName = t.name;
    texts_.draw(r, &t, *font, lt->layout, toMat4(pose_.world(&t)));
    ++textsDrawn_;
}

namespace {

// A panel's spotlights for gfx::SpotlightView (C59): those the panel's
// draw queued, its pose, its objects, its targets.
class PanelSpots : public SpotSource {
public:
    explicit PanelSpots(UiView& v) : v_(v) {}
    const ScenePose& pose() const override { return v_.pose(); }
    void spotlights(std::vector<const scene::Spotlight*>& out) const override { out = v_.spotQueue(); }
    void flares(std::vector<const scene::Flare*>& out) const override { out = v_.flareQueue(); }
    const scene::Mat* findMat(const std::string& n) const override {
        const scene::Object* o = v_.find(n);
        return o ? o->as<scene::Mat>() : nullptr;
    }
    const scene::Mesh* findMesh(const std::string& n) const override {
        const scene::Object* o = v_.find(n);
        return o ? o->as<scene::Mesh>() : nullptr;
    }
    const scene::Spotlight* findSpotlight(const std::string& n) const override {
        const scene::Object* o = v_.find(n);
        return o ? o->as<scene::Spotlight>() : nullptr;
    }
    bool targetXfm(const std::string& name, const std::string&, scene::Xfm& out) const override { return v_.worldXfm(name, out); }

private:
    UiView& v_;
};

}  // namespace

// The drawable's sphere (its record's, under its world transform) against
// the panel camera's frustum; radius 0: no sphere, never culled [C: D.3].
bool UiView::sphereInView(const scene::Object& o, const std::array<float, 4>& sphere) const {
    static const bool noCull = SDL_getenv("GD09_UI_SPOT_NOCULL") != nullptr;
    if (noCull || sphere[3] <= 0) return true;
    const scene::Xfm w = pose_.world(&o);
    const Vec3 c{w.pos[0] + sphere[0] * w.rot[0] + sphere[1] * w.rot[3] + sphere[2] * w.rot[6],
                 w.pos[1] + sphere[0] * w.rot[1] + sphere[1] * w.rot[4] + sphere[2] * w.rot[7],
                 w.pos[2] + sphere[0] * w.rot[2] + sphere[1] * w.rot[5] + sphere[2] * w.rot[8]};
    float scale = 1;
    for (int k = 0; k < 3; ++k)
        scale = std::max(scale, std::sqrt(w.rot[size_t(k * 3)] * w.rot[size_t(k * 3)] + w.rot[size_t(k * 3 + 1)] * w.rot[size_t(k * 3 + 1)] +
                                          w.rot[size_t(k * 3 + 2)] * w.rot[size_t(k * 3 + 2)]));
    const float rad = sphere[3] * scale;
    const Mat4 m = camera().viewProj(false);
    auto row = [&](int r, float out[4]) {
        for (int k = 0; k < 4; ++k) out[k] = m.at(r, k);
    };
    float r0[4], r1[4], r2[4], r3[4];
    row(0, r0), row(1, r1), row(2, r2), row(3, r3);
    const float planes[6][4] = {{r3[0] + r0[0], r3[1] + r0[1], r3[2] + r0[2], r3[3] + r0[3]}, {r3[0] - r0[0], r3[1] - r0[1], r3[2] - r0[2], r3[3] - r0[3]},
                                {r3[0] + r1[0], r3[1] + r1[1], r3[2] + r1[2], r3[3] + r1[3]}, {r3[0] - r1[0], r3[1] - r1[1], r3[2] - r1[2], r3[3] - r1[3]},
                                {r3[0] + r2[0], r3[1] + r2[1], r3[2] + r2[2], r3[3] + r2[3]}, {r3[0] - r2[0], r3[1] - r2[1], r3[2] - r2[2], r3[3] - r2[3]}};
    for (const auto& p : planes) {
        const float n = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
        if (n <= 0) continue;
        if ((p[0] * c.x + p[1] * c.y + p[2] * c.z + p[3]) / n < -rad) return false;
    }
    return true;
}

const SpotlightView::Fog* UiView::drawSpotlights(MaterialRenderer& r, int viewW, int viewH, TargetId worldTarget, TextureId worldDepth) {
    static const bool legacy = SDL_getenv("GD09_UI_BEAMS_LEGACY") != nullptr;
    beamPasses_ = beamVolumes_ = 0;
    if (legacy || !milo_) return nullptr;
    if (!spotInit_) {
        spotInit_ = true;
        // The panel's SpotlightDrawer (one in practice_space.milo) and its proxy.
        auto look = [&](scene::Object& o) {
            if (spotDrawer_ || o.cls != "SpotlightDrawer" || !o.dir) return;
            DrawerParams dp;
            if (!readDrawerParams(o.record, dp)) return;
            spotDrawer_ = &o;
            spotView_ = std::make_unique<SpotlightView>(cache_, std::make_unique<PanelSpots>(*this));
            spotView_->setDrawer(&o, dp.proxy.empty() ? nullptr : o.dir->resolve(dp.proxy));
            // Audit 3 rules 4 §1.3: the selected drawer is the last loaded
            // drawer milo (a venue's, or the default once a UI drawer
            // unloads), which in the normal flow never runs the pass for the
            // practice space, store or tour map: no beam volumes or sheets in
            // a panel [M r63: 0 volume draws]. GD09_PANELBEAMS_LEGACY=1: the
            // panel drawer's beams as before.
            static const bool beamsLegacy = SDL_getenv("GD09_PANELBEAMS_LEGACY") != nullptr;
            spotView_->setNoBeams(!beamsLegacy);
        };
        milo_->root().forEach(look);
        for (scene::Milo* m : subdirs_) m->root().forEach(look);
        if (SDL_getenv("GD09_UILOG") || SDL_getenv("GD09_SPOTS_LOG"))
            SDL_Log("ui: panel %s spotlight drawer %s proxy %s", milo_->root().name.c_str(), spotDrawer_ ? spotDrawer_->name.c_str() : "none",
                    spotView_ && spotView_->drawerProxy() ? spotView_->drawerProxy()->name.c_str() : "none");
    }
    if (static const bool lg = SDL_getenv("GD09_SPOTS_LOG") != nullptr; lg && spotView_) {
        static int n = 0;
        if (n++ % 60 == 0) {
            std::string q;
            for (const scene::Spotlight* s : spotQueue_) q += " " + s->name;
            SDL_Log("ui spots: drawer showing %d queued %d:%s", int(spotDrawer_ && pose_.showing(spotDrawer_)), int(spotQueue_.size()), q.c_str());
        }
    }
    // D.1 (4): the pass runs only with a spotlight queued and the drawer showing.
    if (!spotView_ || spotQueue_.empty() || !pose_.showing(spotDrawer_) || !worldTarget || !worldDepth) return nullptr;
    const Camera cam = camera();
    const LightEnv env = environment();
    // The density map: the proxy through the panel's (the shot's) camera.
    if (const scene::Object* proxy = spotView_->drawerProxy(); proxy && spotView_->beginDensity(viewW, viewH)) {
        r.setFrame(cam, env, std::max(1, viewW / 4), std::max(1, viewH / 4));
        drawObject(r, *proxy, 0);
        spotView_->endDensity(worldTarget, viewW, viewH);
    }
    r.setFrame(cam, env, viewW, viewH);
    spotView_->draw(r, cam, viewW, viewH, false, worldTarget, worldDepth);
    beamVolumes_ = spotView_->rbBeamsDrawn();
    beamPasses_ = spotView_->fog().on ? 1 : 0;
    if (static const bool lg = SDL_getenv("GD09_SPOTS_LOG") != nullptr; lg) {
        static int n = 0;
        if (n++ % 60 == 0) SDL_Log("ui spots: %d lit, %d beam volumes, fog %d", spotView_->spotsDrawn(), beamVolumes_, beamPasses_);
    }
    return spotView_->fog().on ? &spotView_->fog() : nullptr;
}

// C27: a particle system of the panel (seldiff_border.milo's doves) runs
// as the venue's do (render/particles.h): on its animation frame when
// something sets it, else - a frame-driven system nothing animates - on
// the clock (seconds x 30) [I: the original's doves fly from the screen's
// first frame with no anim of theirs started; ParticleSys rev 37]. It is
// drawn through the panel's camera in its group's light.
// GD09_UI_PARTICLES_OFF=1: none, as before.
void UiView::drawParticles(MaterialRenderer& r, const scene::Object& o) {
    static const bool off = SDL_getenv("GD09_UI_PARTICLES_OFF") != nullptr;
    const auto* ps = o.as<scene::ParticleSys>();
    if (off || !ps) return;
    auto& set = particles_[&o];
    const float clock = float(double(SDL_GetTicksNS()) * 1e-9 * 30.0);
    // C35 (GAP-020): the doves start with the screen. A system not drawn for
    // more than a few frames (its screen left) starts over when drawn again,
    // as the panel's copy is made anew on entering [I: the original's doves
    // first cross ~1.95 s after the difficulty screen appears, every time].
    // C37 (GAP-020): the system's own clock from its start, not the wall
    // clock's (whether the doves were in view on entering depended on the
    // time of day), and kept over the panel's short gaps (the part select's
    // GUITAR press to the difficulty list): the original's doves cross 3.5 to
    // 6 s after the screen comes in and do not come back after the press [I:
    // measured]. GD09_DOVES_LEGACY=1: as C35.
    static const bool dovesLegacy = SDL_getenv("GD09_DOVES_LEGACY") != nullptr;
    float& last = particlesDrawn_[&o];
    float& start = particlesStart_[&o];
    if (set && clock - last > (dovesLegacy ? 6.0f : 60.0f)) set.reset();
    last = clock;
    if (!set) {
        set = std::make_unique<ParticleSet>(&o, uint32_t(particles_.size()) * 7919u), start = clock;
        // Card C49 (docs/spec/gd09_render_misc.md B.3 / B.5): the first step
        // after the load runs over the whole clock (seconds x 30 since boot,
        // uncapped): the pool fills on the first frame drawn, the three doves
        // born together instead of trickling in at the mean rate (ours
        // entered 2.76 s after the press against the original's 2.37 - 2.50).
        // GD09_DOVES_C37=1: the first step's dt 0, as before.
        static const bool firstLegacy = SDL_getenv("GD09_DOVES_C37") != nullptr;
        if (!firstLegacy) set->setFirstDt(clock);
    }
    const float local = dovesLegacy ? clock : clock - start;
    set->sync(pose_);
    if (!pose_.animFrame(ps)) set->setFrame(local);
    set->update(pose_, scene::Xfm{}, local);
    if (static const bool lg = SDL_getenv("GD09_UIPARTLOG") != nullptr; lg) {  // card C49: the doves' transform and camera
        static std::map<const scene::Object*, int> n;
        if (n[&o]++ % 30 == 0) {
            const scene::Xfm w = pose_.world(ps);
            const Mat4& cw = camera().world;
            SDL_Log("UIPART %s t %.1f count %d world rows %.3f %.3f %.3f / %.3f %.3f %.3f / %.3f %.3f %.3f pos %.1f %.1f %.1f cam pos %.1f %.1f %.1f yfov %.4f aspect %.3f",
                    ps->name.c_str(), double(local), set->count(), double(w.rot[0]), double(w.rot[1]), double(w.rot[2]), double(w.rot[3]), double(w.rot[4]), double(w.rot[5]),
                    double(w.rot[6]), double(w.rot[7]), double(w.rot[8]), double(w.pos[0]), double(w.pos[1]), double(w.pos[2]), double(cw.at(0, 3)), double(cw.at(1, 3)),
                    double(cw.at(2, 3)), double(camera().yFov), double(camera().aspect));
        }
    }
    if (!particleRenderer_) particleRenderer_ = std::make_unique<ParticleRenderer>(cache_.device());
    if (static const bool lg = SDL_getenv("GD09_UIPARTLOG") != nullptr; lg) {  // C54: the environment it is drawn in
        static std::map<const scene::Object*, std::string> lastEnv;
        char b[200];
        SDL_snprintf(b, sizeof b, "ambient %.3f %.3f %.3f lights %d proj %d", double(r.lightEnv().envAmbient.x), double(r.lightEnv().envAmbient.y), double(r.lightEnv().envAmbient.z),
                     r.lightEnv().lightCount, r.lightEnv().projectedCount);
        if (lastEnv[&o] != b) lastEnv[&o] = b, SDL_Log("UIPART %s env: %s", ps->name.c_str(), b);
    }
    // C54 debug: GD09_UIPART_NODRAW=<substring> updates such systems but does not draw them.
    if (static const char* noDraw = SDL_getenv("GD09_UIPART_NODRAW"); noDraw && ps->name.find(noDraw) != std::string::npos) return;
    set->draw(*particleRenderer_, r, cache_, camera(), Mat4::identity(), &pose_);
}

const scene::TransAnim* UiView::enterAnim(const scene::Object& o) const {
    if (!o.as<scene::BandButton>()) return nullptr;
    const ::DataNode* a = styles_.typeProperty(o.cls, o.header.type, "enter_anim");
    if (!a || a->children.size() < 2 || !a->children[1].isText()) return nullptr;
    const scene::UiStyle style = styles_.style(o.cls, o.header.type);
    scene::Milo* res = const_cast<UiView*>(this)->resource(style.resourceFile.empty() ? style.classResourceFile : style.resourceFile);
    return res ? res->find<scene::TransAnim>(a->textAt(1)) : nullptr;
}

float UiView::enterAnimEnd(const scene::Object& o) const {
    const scene::TransAnim* ta = enterAnim(o);
    return ta ? ScenePose::endFrame(ta) : 0.0f;
}

bool UiView::enterTurn(const scene::Object& o, scene::Xfm& turn, bool& away) const {
    const auto it = enterFrames_.find(o.name);
    if (it == enterFrames_.end()) return false;
    const scene::TransAnim* ta = enterAnim(o);
    if (!ta || ta->rotKeys.empty()) return false;
    scene::Quat q{0, 0, 0, 1};
    if (!scene::sampleRotation(ta->rotKeys, it->second, ta->rotSlerp, q)) return false;
    // The bone turns about its own origin: song_list_top_BONE.mesh under
    // song_list_bot_BONE.mesh (local z -3 under Group.grp) [C data]; the
    // button's meshes and text are drawn at the button's place, so the turn
    // is about that point in the button's space.
    std::array<float, 3> pivot{};
    if (ta->dir)
        if (const scene::Object* bone = ta->dir->resolve(ta->trans))
            if (const scene::Trans* bt = transOf(bone); bt && !bt->parent.empty())
                if (const scene::Object* parent = ta->dir->resolve(bt->parent); parent && transOf(parent)) pivot = transOf(parent)->local.pos;
    scene::Xfm rot;
    scene::quatToRot(q, rot.rot);
    scene::Xfm to, back;
    to.pos = {-pivot[0], -pivot[1], -pivot[2]};
    back.pos = pivot;
    turn = scene::compose(scene::compose(to, rot), back);
    away = std::fabs(q[3]) < 0.7071f;  // turned more than 90 degrees: its back to the camera
    return true;
}

float UiView::labelWidth(const std::string& name) const {
    const scene::Object* o = find(name);
    auto it = o ? labels_.find(o) : labels_.end();
    if (it == labels_.end() || !it->second || !it->second->font) return 0;
    const float w = it->second->layout.maxWidth() * it->second->fit[0];
    // The label's own scale (its local rotation rows) into its parent's units.
    const scene::Xfm l = pose_.local(o);
    return w * std::sqrt(l.rot[0] * l.rot[0] + l.rot[1] * l.rot[1] + l.rot[2] * l.rot[2]);
}

scene::Xfm UiView::componentWorld(const scene::Object& o) const {
    scene::Xfm world = pose_.local(&o);
    // C27: a sub-menu bar unfolding (its type's enter_anim) turns before its place.
    if (!enterFrames_.empty()) {
        scene::Xfm turn;
        bool away = false;
        if (enterTurn(o, turn, away)) world = scene::compose(turn, world);
    }
    const scene::Trans* t = transOf(&o);
    if (t && !t->parent.empty() && o.dir) {
        if (const scene::Object* p = o.dir->resolve(t->parent); p && p != &o && transOf(p)) world = scene::compose(world, pose_.world(p));
        else if (!p && hasPanelDirXfm_ && o.dir == &milo_->root() && t->parent == o.dir->name) world = scene::compose(world, panelDirXfm_);
    }
    // BandButton selecting (RB 0x822D4848) [C]: its type's selecting_anim
    // (button_main.milo's selecting.tnm) sampled at endFrame x (select_frames
    // - left) / select_frames, its translation added to the button's.
    if (o.as<scene::BandButton>() && stateOf(o) == scene::UiState::Selecting)
        if (const ::DataNode* a = styles_.typeProperty(o.cls, o.header.type, "selecting_anim"); a && a->children.size() > 1 && a->children[1].isText()) {
            const scene::UiStyle style = styles_.style(o.cls, o.header.type);
            if (scene::Milo* res = const_cast<UiView*>(this)->resource(style.resourceFile.empty() ? style.classResourceFile : style.resourceFile))
                if (const auto* ta = res->find<scene::TransAnim>(a->textAt(1))) {
                    const auto it = selectProgress_.find(o.name);
                    const float t01 = it != selectProgress_.end() ? std::clamp(it->second, 0.0f, 1.0f) : 0.0f;
                    std::array<float, 3> p{};
                    if (scene::sampleLinear(ta->transKeys, t01 * ScenePose::endFrame(ta), p))
                        for (size_t k = 0; k < 3; ++k) world.pos[k] += p[k];
                }
        }
    return world;
}

UiView::LabelText* UiView::layoutLabel(const scene::UILabel& l, const scene::BandText* band, const std::string& str) {
    auto& lt = labels_[&l];
    if (!lt || lt->str != str) {
        if (!lt) lt = std::make_unique<LabelText>();
        lt->str = str;
        lt->font = nullptr;
        // The template Text of the component's type (ui_styles.h).
        const scene::UiStyle style = styles_.style(l.cls, l.header.type);
        scene::Milo* res = resource(style.resourceFile);
        const scene::Text* tmpl = res && !style.textTemplate.empty() ? res->find<scene::Text>(style.textTemplate) : nullptr;
        // The Beatles: Rock Band's label types are fonts (ui_fonts.dta: each
        // a resource_file only, a UILabelDir milo holding one Text,
        // "<type>.txt") [C data]: that Text, else the milo's first Text.
        if (!tmpl && res && style.textTemplate.empty()) {
            tmpl = res->find<scene::Text>(l.header.type + ".txt");
            if (!tmpl)
                for (const auto& o : res->root().objects)
                    if (const auto* t = o->as<scene::Text>(); t && t->decoded) {
                        tmpl = t;
                        break;
                    }
        }
        if (!tmpl) {
            problem(l.name + ": no template text for type '" + l.header.type + "'");
            return nullptr;
        }
        const scene::Font* font = tmpl->dir ? tmpl->dir->resolve<scene::Font>(tmpl->font) : nullptr;
        if (SDL_getenv("GD09_WRAPLOG"))
            SDL_Log("label %s type %s template %s font %s size %.2f leading %.2f trans x row %.3f %.3f %.3f y row %.3f %.3f %.3f pos %.1f %.1f %.1f", l.name.c_str(), l.header.type.c_str(),
                    tmpl->name.c_str(), tmpl->font.c_str(), double(tmpl->size), double(tmpl->leading), double(tmpl->trans.local.rot[0]), double(tmpl->trans.local.rot[1]),
                    double(tmpl->trans.local.rot[2]), double(tmpl->trans.local.rot[3]), double(tmpl->trans.local.rot[4]), double(tmpl->trans.local.rot[5]),
                    double(tmpl->trans.local.pos[0]), double(tmpl->trans.local.pos[1]), double(tmpl->trans.local.pos[2]));
        if (!font) {
            problem(l.name + ": template " + tmpl->name + " has no font");
            return nullptr;
        }
        FontMetrics fm(*font);
        TextStyle st;
        // RB labels carry their own markup flag (UILabel rev 8) [C].
        st.italics = tmpl->italics, st.markup = tmpl->markup || (l.bigEndian && l.markup);
        if (band) {
            st.size = band->textSize, st.leading = band->leading, st.wrapWidth = band->wrapWidth;
            // kFitJust in a box two lines high or more (dialog.milo's
            // msg.lbl) wraps at its width, then shrinks to the box; in a
            // one-line box (the slots' PLAYER 1) it stays one line [I]. Two
            // whole lines must fit (C17: options_console.milo's title,
            // size 33 in a 60 high box, is one line in the reference; at
            // 1.8 lines it wrapped "AUDIO/VIDEO / SETTINGS").
            if (band->fitText == 2 && band->width > 0 && band->height >= 2.0f * band->textSize * std::max(band->leading, 0.5f)) {
                st.wrapWidth = band->width;
                // C46 (GAP-051): the original breaks a little short of the
                // box: the A/V dialog (msg.lbl, 400 wide, size 16) puts
                // "Rock Band | 2 uses" (line 378 units; with " 2" 392), the
                // calibration notice (538 wide, size 19) stops at "...note"
                // (499; with " and" 534): a limit of 0.945 .. 0.98 of the box
                // fits both [I: the original's frames, c38/av_cmp.png,
                // audit2/sbs/boot_calib.png]. GD09_WRAP_LEGACY=1: the full box.
                static const bool wrapLegacy = SDL_getenv("GD09_WRAP_LEGACY") != nullptr;
                if (!wrapLegacy) st.wrapWidth = band->width * 0.96f;
                // C61: a text that fits the box on one line stays one line:
                // the 0.96 limit wrapped the rocker maker's "ROCKER MAKER"
                // (one line 240 of a 245 box) and "MODIFY BODY" (190 of
                // 195), each one line in the original (round5/tour
                // 10_after_gender.png) [I: the original's frames].
                // GD09_ONELINE_LEGACY=1: wrapped at the limit.
                static const bool oneLineLegacy = SDL_getenv("GD09_ONELINE_LEGACY") != nullptr;
                if (!wrapLegacy && !oneLineLegacy && str.find('\n') == std::string::npos) {
                    TextStyle one = st;
                    one.wrapWidth = band->width;
                    if (layoutText(&fm, str, one).lines.size() <= 1) st.wrapWidth = band->width;
                }
            } else if (band->fitText == 0 && band->width > 0 && st.wrapWidth >= band->width) {
                // Audit 3 batch 5 (A3-093, A3-120 page): wrapping labels
                // (fit 0) also break short of their box: the tour hint pages'
                // venue.lbl (545 wide, size 22) keeps "...band" (487 units)
                // but moves "least)" (line 537) and "and" (527) on; the
                // welcome page's block is 742 px against our 809 (a limit
                // of 0.90 .. 0.956 of the box; 0.95, by C46's 0.945 .. 0.98 for
                // the fit-2 boxes) [I: measured,
                // fa/sbs/nD_orig_gig2_done_offer.jpg, fa/sbs/nC_tour_p2.jpg].
                // A text that fits the whole box on one line stays one line.
                // GD09_WRAP0_LEGACY=1: the full box.
                static const bool wrap0Legacy = SDL_getenv("GD09_WRAP0_LEGACY") != nullptr;
                if (!wrap0Legacy) {
                    TextStyle one = st;
                    one.size = band->textSize, one.leading = band->leading;
                    one.overrideKerning = true, one.kerning = fm.kerning() + band->kerning;
                    if (layoutText(&fm, str, one).lines.size() > 1) st.wrapWidth = band->width * 0.95f;
                }
            }
            st.align = band->alignment, st.capsMode = band->allCaps ? 2 : 0;
            // C13: caps_mode 1 is lower case (TextStyle's 1; the story
            // select's slot_number.lbl draws the locale's "A)" as "a)",
            // xref2 34) [C data: the label's caps_mode; I: the value's
            // meaning, from the reference]. GD09_LOWERCAPS_LEGACY=1: off.
            static const bool lowerLegacy = SDL_getenv("GD09_LOWERCAPS_LEGACY") != nullptr;
            if (!lowerLegacy && l.capsMode == 1) st.capsMode = 1;
            // RB's UILabel update (RB 0x8226E0A0) raises the font's kerning
            // (+0x1044) by the label's while it lays the text out, then puts
            // it back: the label's kerning adds to the font's [C].
            st.overrideKerning = true, st.kerning = fm.kerning() + band->kerning;
        } else {
            st.size = tmpl->size, st.leading = tmpl->leading, st.wrapWidth = tmpl->wrapWidth;
            st.align = tmpl->align, st.capsMode = tmpl->capsMode;
        }
        if (auto w = wrapWidths_.find(l.name); w != wrapWidths_.end()) st.wrapWidth = w->second;
        const bool ellipsis = band && band->fitText == kFitEllipsis;
        lt->layout = ellipsis ? ellipsisLayout(fm, str, st, band->width) : layoutText(&fm, str, st);
        if (band && SDL_getenv("GD09_WRAPLOG") && st.wrapWidth > 0 && lt->layout.lines.size() > 1) {
            std::string ls;
            for (const auto& ln : lt->layout.lines) ls += " | " + std::to_string(int(ln.width)) + " '" + lt->layout.text.substr(ln.begin, std::min<size_t>(ln.end - ln.begin, 18)) + "'";
            const scene::Xfm cw = componentWorld(l);
            SDL_Log("wrap %s: wrap %.1f size %.1f kern %.3f box %.1f x %.1f fit %u:%s (world x row %.3f %.3f %.3f pos %.1f %.1f %.1f)", l.name.c_str(), double(st.wrapWidth), double(st.size), double(st.kerning),
                    double(band->width), double(band->height), band->fitText, ls.c_str(), double(cw.rot[0]), double(cw.rot[1]), double(cw.rot[2]), double(cw.pos[0]), double(cw.pos[1]), double(cw.pos[2]));
        }
        if (band) {
            jitterText(lt->layout, band->jitterSeed, band->deltaX, band->deltaZ, band->deltaRot);
            lt->fit = ellipsis ? std::array<float, 2>{1, 1} : fitScale(lt->layout, st, band->fitText, band->width, band->height);
            if (SDL_getenv("GD09_FITLOG") && lt->fit[0] < 1) {
                float top, bottom;
                lt->layout.extent(st, top, bottom);
                SDL_Log("fit %s: fit %.3f %.3f size %.1f leading %.2f box %.1f x %.1f layout w %.1f extent %.1f lineH %.1f lines %d", l.name.c_str(), double(lt->fit[0]), double(lt->fit[1]),
                        double(st.size), double(st.leading), double(band->width), double(band->height), double(lt->layout.maxWidth()), double(bottom - top), double(lt->layout.lineHeight), int(lt->layout.lines.size()));
            }
        }
        lt->font = font;
    }
    return lt->font ? lt.get() : nullptr;
}

void UiView::drawVenueLabel(MaterialRenderer& r, const scene::BandLabel& l, const std::string& str, const scene::Xfm& world, bool hdr) {
    if (str.empty()) return;
    LabelText* lt = layoutLabel(l, &l.band, str);
    if (!lt) return;
    const Mat4 wm = toMat4(scene::compose(scaleXfm(lt->fit[0], 1, lt->fit[1]), world));
    // The text style's preset colour (BandTextComp, ui/color_presets.dta) as
    // a panel's label [C], else the label's colour.
    std::array<float, 3> c{l.color[0], l.color[1], l.color[2]};
    if (l.bigEndian) styles_.textStyleColor(l.textStyle, l.customColors, scene::UiState::Normal, c);
    const float rgb[3] = {c[0], c[1], c[2]};
    static const bool labelLog = SDL_getenv("GD09_LABELLOG") != nullptr;
    if (labelLog) {
        static std::set<const void*> seen;
        if (seen.insert(&l).second)
            SDL_Log("venue label %s style '%s' colour %.2f %.2f %.2f custom %08x", l.name.c_str(), l.textStyle.c_str(), double(c[0]), double(c[1]), double(c[2]), l.customColors[0]);
    }
    texts_.hdr = hdr;
    texts_.draw(r, &l, *lt->font, lt->layout, wm, rgb);
    texts_.hdr = false;
}

void UiView::drawLabel(MaterialRenderer& r, const scene::UILabel& l, const scene::BandText* band, const float* labelColor) {
    // The string: an override, the localized token, or the label's own text.
    const std::string str = labelString(l);
    if (str.empty()) return;
    LabelText* lt = layoutLabel(l, band, str);
    if (!lt) return;
    if (!lt->font) return;

    // The component's world; a focused button grows by its panel's focus_scale.
    scene::Xfm local = pose_.local(&l);
    float color[3] = {1, 1, 1};
    const float* matColor = labelColor;
    const scene::Object* panel = milo_->root().self.get();
    if (const auto* b = l.as<scene::BandButton>(); b && panel) {
        const scene::UiState st = stateOf(l);
        // Rock Band: the text style's preset colour for the state
        // (BandTextComp 0x822FFDF0, ui/color_presets.dta) [C].
        std::array<float, 3> c{};
        if (!(l.bigEndian && styles_.textStyleColor(l.textStyle, l.customColors, st, c))) c = styles_.buttonColor(*panel, st);
        color[0] = c[0], color[1] = c[1], color[2] = c[2];
        matColor = color;
        if (st == scene::UiState::Focused || st == scene::UiState::Selecting) {
            const float s = styles_.focusScale(*panel);
            local = scene::compose(scaleXfm(s, 1, s), local);
        }
    }
    scene::Xfm world = local;
    {
        // The parent chain above the component (pose_.world from its parent).
        const scene::Trans* t = transOf(&l);
        if (t && !t->parent.empty() && l.dir) {
            if (const scene::Object* p = l.dir->resolve(t->parent); p && p != &l && transOf(p)) world = scene::compose(local, pose_.world(p));
            else if (!p && hasPanelDirXfm_ && l.dir == &milo_->root() && t->parent == l.dir->name) world = scene::compose(local, panelDirXfm_);  // C17: see load()
        }
    }
    // The Beatles: Rock Band (UILabel rev 16): the label type's resource
    // directory (UILabelDir) names a UIColor per state and a highlight Font
    // [C data]; the state's colour is the text's (the label's own UIColor
    // name in place of the normal one), a focused label draws with the
    // highlight font (main.milo's buttons: BureauGrotWide-Medium(58)_main,
    // subtracting default.color 0.867 from the backdrop; focused, its
    // _highlight font adding focused.color 0.94 0.94 0) [I: the state ->
    // field order; the reference's main menu: STORY's core b00400 on the
    // backdrop's fa552d, -0.29 -0.31; QUICKPLAY's f8b018 on d04018].
    // GD09_LABELCOLOR_LEGACY=1: as before.
    const scene::Font* drawFont = lt->font;
    float stateColor[3];
    static const bool labelColorLegacy = SDL_getenv("GD09_LABELCOLOR_LEGACY") != nullptr;
    if (!labelColorLegacy && l.labelRev >= 16) {
        const scene::UiStyle style = styles_.style(l.cls, l.header.type);
        if (scene::Milo* res = resource(style.resourceFile)) {
            const auto* ld = res->root().self ? res->root().self->as<scene::DirObj>() : nullptr;
            if (ld && ld->hasLabelDir) {
                const scene::UiState st = stateOf(l);
                const size_t idx = st == scene::UiState::Focused ? 2 : st == scene::UiState::Disabled ? 3 : st == scene::UiState::Selecting ? 4 : 1;
                std::string cname = ld->labelColors[idx];
                if (idx == 1 && !l.colorName.empty()) cname = l.colorName;
                if (cname.empty()) cname = !l.colorName.empty() ? l.colorName : ld->labelColors[0];
                const scene::UIColor* uc = cname.empty() ? nullptr : res->root().resolve<scene::UIColor>(cname);
                if (!uc && !cname.empty() && l.dir) uc = l.dir->resolve<scene::UIColor>(cname);
                if (uc && uc->decoded) {
                    for (int k = 0; k < 3; ++k) stateColor[k] = uc->color[size_t(k)];
                    matColor = stateColor;
                }
                if (st == scene::UiState::Focused && !ld->labelHighlightFont.empty())
                    if (const scene::Font* hf = res->root().resolve<scene::Font>(ld->labelHighlightFont)) drawFont = hf;
                // The focus PropAnim's Text scale at its end (focus.anim: 1 -> 1.1
                // over 2 frames) [C data; I: played to its end at once].
                if (st == scene::UiState::Focused && !ld->labelFocusAnim.empty())
                    if (const scene::Object* fa = res->root().resolve(ld->labelFocusAnim)) {
                        std::vector<rbprop::KeySet> sets;
                        rbprop::parse(fa->record, sets);
                        for (const rbprop::KeySet& k : sets)
                            if (k.type == 5 && k.prop == "scale" && !k.keys.empty()) {
                                const auto& v = k.keys.back().v;
                                world = scene::compose(scaleXfm(v[0], v[1], v[2]), world);
                            }
                    }
                static const bool colorLog = SDL_getenv("GD09_LABELLOG") != nullptr;
                if (colorLog) {
                    static std::set<std::string> seen;
                    if (seen.insert(l.name + std::to_string(int(st))).second)
                        SDL_Log("label %s state %d colour %s %s (%.2f %.2f %.2f; own '%s', dir colours %s/%s/%s/%s) font %s", l.name.c_str(), int(st), cname.c_str(), uc ? "found" : "missing", double(stateColor[0]), double(stateColor[1]), double(stateColor[2]), l.colorName.c_str(), ld->labelColors[0].c_str(), ld->labelColors[1].c_str(), ld->labelColors[2].c_str(), ld->labelColors[3].c_str(), drawFont ? drawFont->name.c_str() : "-");
                }
            }
        }
    }
    world = scene::compose(scaleXfm(lt->fit[0], 1, lt->fit[1]), world);
    const Mat4 wm = toMat4(world);
    texts_.probeName = l.name;
    setProbeStyle(band, *lt);
    const auto la = labelAlpha_.find(l.name);
    const auto pa = propAlpha_.find(&l);
    float alpha = la == labelAlpha_.end() ? 1.0f : std::max(0.0f, la->second);
    if (pa != propAlpha_.end()) alpha *= pa->second;
    alpha *= envAlpha_;  // C21: its group's environ alpha
    // C15: a Beatles button's own alpha (UILabel rev 16's f32 before the
    // colour name: 1.0 on the main menu's and seldiff's buttons, 0.5 on
    // story_hub.milo's five) [C data]. The original's hub rows, STORY too,
    // are drawn at half over the green tunnel (xref2 37: STORY 117 147 21
    // = half of ours 236 241 34 plus half the backdrop 1 58 15; CHAPTER
    // CHALLENGES 111 141 121 against 226 232 227): audit a2 D14 "rows not
    // greyed" [I: the field is the alpha]. GD09_BTNALPHA_LEGACY=1: ignored.
    static const bool btnAlphaLegacy = SDL_getenv("GD09_BTNALPHA_LEGACY") != nullptr;
    const bool ownAlpha = !btnAlphaLegacy && l.labelRev >= 16 && l.as<scene::BandButton>() && l.alpha > 0.0f && l.alpha < 1.0f;
    if (ownAlpha) alpha *= l.alpha;
    if (alpha <= 0.0f) return;
    const bool tinted = la != labelAlpha_.end() || pa != propAlpha_.end() || ownAlpha || envAlpha_ < 1.0f;
    const float tint[4] = {1, 1, 1, alpha};
    if (const auto lc = labelColor_.find(l.name); lc != labelColor_.end()) matColor = lc->second.data();
    // C11: a Beatles panel label's text takes no light: the training
    // popup's lights left its lowest row (disabled DRUM TRAINER, 0.275 grey)
    // near-black, where the reference draws the plain grey and PRACTICE MODE
    // its 0.867 [I: from the reference's colours]. GD09_LABELLIT_LEGACY=1:
    // lit.
    static const bool litLegacy = SDL_getenv("GD09_LABELLIT_LEGACY") != nullptr;
    texts_.unlit = !litLegacy && l.labelRev >= 16;
    texts_.draw(r, &l, *drawFont, lt->layout, wm, matColor, tinted ? tint : nullptr);
    texts_.unlit = false;
    // Buttons, and RB's labels too (the help bar's actions take clicks).
    if (l.as<scene::BandButton>() || l.cls == "UIButton" || l.bigEndian) addLayoutHit(l.name, lt->layout, wm);
    ++textsDrawn_;
}

// The label's text fields for the next text probe (the songlist_text walk).
void UiView::setProbeStyle(const scene::BandText* band, const LabelText& lt) {
    TextProbe& p = texts_.probeStyle;
    p = TextProbe{};
    if (!texts_.probes || !band) return;
    p.hasStyle = true, p.text = lt.str, p.font = lt.font;
    p.dataSize = band->textSize, p.leading = band->leading, p.boxW = band->width, p.boxH = band->height, p.kerning = band->kerning;
    p.fitType = band->fitText, p.align = band->alignment, p.capsMode = band->allCaps ? 2 : 0;
    p.fitX = lt.fit[0], p.fitZ = lt.fit[1];
}

float UiView::templateWidth(const scene::Text& tmpl, const std::string& str) {
    const scene::Font* font = tmpl.dir ? tmpl.dir->resolve<scene::Font>(tmpl.font) : nullptr;
    if (!font || str.empty()) return 0;
    FontMetrics fm(*font);
    TextStyle st;
    st.size = tmpl.size, st.leading = tmpl.leading, st.wrapWidth = tmpl.wrapWidth, st.italics = tmpl.italics;
    st.align = tmpl.align, st.capsMode = tmpl.capsMode, st.markup = tmpl.markup, st.color = tmpl.color;
    return layoutText(&fm, str, st).maxWidth();
}

float UiView::drawTemplate(MaterialRenderer& r, const std::string& key, const scene::Text& tmpl, const std::string& str,
                           const scene::Xfm& world, const float* rgb, float alpha, int align, const scene::BandText* style) {
    const scene::Font* font = tmpl.dir ? tmpl.dir->resolve<scene::Font>(tmpl.font) : nullptr;
    if (!font || str.empty()) return 0;
    auto& lt = keyed_[key];
    if (!lt || lt->str != str || lt->font != font) {
        if (!lt) lt = std::make_unique<LabelText>();
        lt->str = str;
        lt->font = font;
        FontMetrics fm(*font);
        TextStyle st;
        st.size = tmpl.size, st.leading = tmpl.leading, st.wrapWidth = tmpl.wrapWidth, st.italics = tmpl.italics;
        st.align = align >= 0 ? align : tmpl.align, st.capsMode = tmpl.capsMode, st.markup = tmpl.markup || rowMarkup_, st.color = tmpl.color;
        // An RB label's own text fields (UILabel rev 8: text_size, alignment,
        // leading, kerning, fit_type, width, height) [C].
        if (style) {
            st.size = style->textSize, st.leading = style->leading, st.wrapWidth = style->wrapWidth;
            st.align = align >= 0 ? align : int(style->alignment), st.capsMode = style->allCaps ? 2 : tmpl.capsMode;
            // C13: a label's caps_mode 1 (lower case), as layoutLabel. GD09_LOWERCAPS_LEGACY=1: off.
            if (style->capsMode == 1 && !SDL_getenv("GD09_LOWERCAPS_LEGACY")) st.capsMode = 1;
            st.overrideKerning = true, st.kerning = fm.kerning() + style->kerning;  // RB 0x8226E0A0: added to the font's [C]
        }
        const bool ellipsis = style && style->fitText == kFitEllipsis;
        lt->layout = ellipsis ? ellipsisLayout(fm, str, st, style->width) : layoutText(&fm, str, st);
        lt->fit = style && !ellipsis ? fitScale(lt->layout, st, style->fitText, style->width, style->height) : std::array<float, 2>{1, 1};
    }
    const float tint[4] = {1, 1, 1, alpha};
    const Mat4 wm = toMat4(scene::compose(scaleXfm(lt->fit[0], 1, lt->fit[1]), world));
    texts_.probeName = key;
    setProbeStyle(style, *lt);
    texts_.draw(r, lt.get(), *font, lt->layout, wm, rgb, alpha < 1 ? tint : nullptr);
    addLayoutHit(key, lt->layout, wm);
    ++textsDrawn_;
    return lt->layout.maxWidth();
}

float UiView::templateWidth(const std::string& key, const scene::Text& tmpl, const std::string& str) {
    const scene::Font* font = tmpl.dir ? tmpl.dir->resolve<scene::Font>(tmpl.font) : nullptr;
    if (!font || str.empty()) return 0;
    auto& lt = keyed_[key];
    if (!lt || lt->str != str || lt->font != font) {
        if (!lt) lt = std::make_unique<LabelText>();
        lt->str = str;
        lt->font = font;
        FontMetrics fm(*font);
        TextStyle st;
        st.size = tmpl.size, st.leading = tmpl.leading, st.wrapWidth = tmpl.wrapWidth, st.italics = tmpl.italics;
        st.align = tmpl.align, st.capsMode = tmpl.capsMode, st.markup = tmpl.markup, st.color = tmpl.color;
        lt->layout = layoutText(&fm, str, st);
    }
    return lt->layout.maxWidth();
}

void UiView::drawMeshAt(MaterialRenderer& r, const scene::Mesh& mesh, const scene::Mat* mat, const scene::Xfm& world) {
    if (!cache_.mesh(&mesh)) return;
    const scene::Mat* use = mat ? mat : findMat(mesh, mesh.mat);
    if (rowAlpha_ < 0.999f && use) {  // rules5 §4.2: a fading list row
        auto& ms = pose_.matState(use);
        const auto saved = ms;
        ms.alpha = (saved.hasAlpha ? saved.alpha : use->color[3]) * rowAlpha_, ms.hasAlpha = true;
        drawMesh(r, cache_, mesh, toMat4(world), &pose_, use);
        ms = saved;
    } else {
        drawMesh(r, cache_, mesh, toMat4(world), &pose_, use);
    }
    ++meshesDrawn_;
}

void UiView::drawStyleMeshes(MaterialRenderer& r, const scene::Object& c) {
    const scene::UiStyle style = styles_.style(c.cls, c.header.type);
    std::string file = style.resourceFile.empty() ? style.classResourceFile : style.resourceFile;
    scene::Milo* res = resource(file);
    if (!res || !style.node) return;
    const scene::UiState st = stateOf(c);
    const auto chk = findKeyed(checks_, c);
    const bool checked = chk != checks_.end() && chk->second;
    // (mesh "x.mesh") with (mat_on ...) / (mat_off ...) for a check box;
    // (meshes ("x.mesh" (normal "x.mat") (focused ...) ...) ...) for a slider.
    std::vector<std::pair<std::string, std::string>> meshes;
    if (!style.mesh.empty()) {
        std::string mat;
        const char* key = c.as<scene::CheckBox>() && checked ? "mat_on" : "mat_off";
        if (const ::DataNode* m = style.node->find(key); m && m->children.size() > 1 && m->children[1].isText()) mat = m->textAt(1);
        meshes.push_back({style.mesh, mat});
    }
    if (const ::DataNode* list = style.node->find("meshes"))
        for (size_t i = 1; i < list->children.size(); ++i) {
            const ::DataNode& e = list->children[i];
            if (!e.isList() || e.children.empty() || !e.children[0].isText()) continue;
            std::string mat;
            const ::DataNode* n = e.find(stateKey(st));
            if (!n) n = e.find("normal");
            if (n && n->children.size() > 1 && n->children[1].isText()) mat = n->textAt(1);
            meshes.push_back({e.children[0].s, mat});
        }
    const scene::Xfm cw = componentWorld(c);
    // A picture's tex_file replaces its mesh's texture (UIPicture set_tex).
    std::string texRel = style.texFile;
    if (auto it = pictureTex_.find(c.name); it != pictureTex_.end()) texRel = it->second;
    const scene::Tex* tex = c.as<scene::UIPicture>() ? textureFile(texRel) : nullptr;
    // A slider's pod: its TransAnim (the type's resource "<x>_slider.tnm")
    // at current / (steps - 1) of its range.
    ScenePose podPose;
    bool keyedPod = false;
    std::array<float, 3> podShift{};  // RB2: the pod's move when its TransAnim has no keys
    const auto* slider = c.as<scene::BandSlider>();
    if (slider) {
        auto it = findKeyed(sliders_, c);
        const float frac = it != sliders_.end() && it->second.second > 1 ? float(it->second.first) / float(it->second.second - 1) : 0.0f;
        for (scene::TransAnim* ta : res->root().all<scene::TransAnim>()) {
            podPose.setFrame(ta, frac * ScenePose::endFrame(ta));
            keyedPod = keyedPod || ScenePose::endFrame(ta) > 0;
        }
        // RB2's slider_audio.milo: pod.tnm reads with no keys and no target
        // (its TransAnim revision is not decoded yet), so the pod would stay
        // at its rest place (the left end). The pod then moves along the
        // bar's x by frac of the travel: from its rest place to the same
        // place mirrored about the bar's middle [I: symmetric ends].
        if (!keyedPod) {
            const auto xRange = [](const scene::Mesh* m, float& lo, float& hi) {
                lo = 1e9f, hi = -1e9f;
                for (const scene::MeshVertex& v : m->verts) lo = std::min(lo, v.pos[0]), hi = std::max(hi, v.pos[0]);
                return m && !m->verts.empty();
            };
            const scene::Mesh* bar = res->find<scene::Mesh>("slider.mesh");
            const scene::Mesh* pod = res->find<scene::Mesh>("pod.mesh");
            float bl = 0, bh = 0, pl = 0, ph = 0;
            if (bar && pod && xRange(bar, bl, bh) && xRange(pod, pl, ph)) {
                // In the slider's space (row vectors: p * rot + pos).
                const auto at = [](const scene::Xfm& x, float lx, int k) { return lx * x.rot[size_t(k)] + x.pos[size_t(k)]; };
                const scene::Xfm bw = podPose.world(bar), pw = podPose.world(pod);
                for (int k = 0; k < 3; ++k)
                    podShift[size_t(k)] = frac * 2.0f * (at(bw, (bl + bh) * 0.5f, k) - at(pw, (pl + ph) * 0.5f, k));
            }
        }
    }
    // The type's resource draws its state meshes in the environ of its
    // outermost group that holds them (RndGroup draws with its environ
    // selected): button_submenu_nozbuffer.milo's Group.grp (normal.mesh,
    // highlight.mesh, draw.grp) names Environ01.env, ambient 0.62 and no
    // lights [C data]. In the panel's own environ (the griffin's lights)
    // the sub-menu bars drew bright red and the focused one white (C17;
    // the reference: quickplay's BAND QUICKPLAY bar 81,50,17).
    const scene::Environ* typeEnv = nullptr;
    if (!SDL_getenv("GD09_NO_TYPE_ENV") && !meshes.empty()) {
        std::vector<scene::Group*> groups = res->root().all<scene::Group>();
        auto holds = [](const scene::Group* g, const std::string& n) { return std::find(g->objects.begin(), g->objects.end(), n) != g->objects.end(); };
        for (const scene::Group* g : groups) {
            if (g->environment.empty() || !holds(g, meshes.front().first)) continue;
            const bool nested = std::any_of(groups.begin(), groups.end(), [&](const scene::Group* o) { return o != g && holds(o, g->name); });
            if (nested) continue;
            typeEnv = res->find<scene::Environ>(g->environment);
            if (typeEnv) break;
        }
    }
    const LightEnv savedTypeEnv = r.lightEnv();
    if (typeEnv) {
        LightEnv le = cache_.lightEnv(*typeEnv, &pose_);
        r.setLightEnv(le);
    }
    struct RestoreEnv {
        MaterialRenderer& r;
        const LightEnv& e;
        bool on;
        ~RestoreEnv() { if (on) r.setLightEnv(e); }
    } restoreTypeEnv{r, savedTypeEnv, typeEnv != nullptr};
    // A slider draws its resource's group, not only the type's state meshes:
    // slider_audio.milo's slider.grp holds slider_bg.mesh (the chain the
    // bar lies in), slider.mesh and pod.mesh [C data]; without slider_bg the
    // audio settings' bars were a thin line (C17: the reference's a chain
    // about 8 px high). GD09_SLIDER_BG_LEGACY=1: the state meshes only.
    if (slider && !meshes.empty() && !SDL_getenv("GD09_SLIDER_BG_LEGACY"))
        for (const scene::Group* g : res->root().all<scene::Group>()) {
            if (std::find(g->objects.begin(), g->objects.end(), meshes.front().first) == g->objects.end()) continue;
            for (const std::string& n : g->objects) {
                if (std::any_of(meshes.begin(), meshes.end(), [&](const auto& e) { return e.first == n; })) continue;
                const scene::Mesh* m = res->find<scene::Mesh>(n);
                if (!m || !m->draw.showing || !cache_.mesh(m)) continue;
                drawMesh(r, cache_, *m, toMat4(scene::compose(podPose.world(m), cw)), nullptr, findMat(*m, m->mat));
                ++meshesDrawn_;
            }
            break;
        }
    for (const auto& [name, matName] : meshes) {
        const scene::Mesh* m = res->find<scene::Mesh>(name);
        if (!m || !cache_.mesh(m)) continue;
        const scene::Mat* mat = matName.empty() ? findMat(*m, m->mat) : findMat(*m, matName);
        ScenePose texPose;
        if (tex && mat) texPose.matState(mat).tex = tex;
        // A check box's / picture's mesh takes the component's place (the
        // component carries the same facing rotation the resource mesh has,
        // e.g. the video settings' lefty boxes) [I]; a slider's pod moves by
        // its TransAnim under the slider, through its resource parents
        // (slider_audio.milo: slider.grp turns the XY quads to face the
        // camera; the audio sliders have no turn of their own) [C data].
        scene::Xfm shift;
        if (name == "pod.mesh") shift.pos = podShift;
        const scene::Xfm world = slider ? scene::compose(scene::compose(podPose.world(m), shift), cw) : cw;
        drawMesh(r, cache_, *m, toMat4(world), tex ? &texPose : nullptr, mat);
        if (!m->verts.empty()) {
            float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
            for (const scene::MeshVertex& v : m->verts)
                for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v.pos[k]), hi[k] = std::max(hi[k], v.pos[k]);
            addHit(c.name, lo, hi, toMat4(world));
        }
        ++meshesDrawn_;
    }
    // A slider's label: its text_token in the type's template text, placed
    // by the template's own transform under the slider.
    if (!slider || slider->textToken.empty() || style.textTemplate.empty()) return;
    const scene::Text* tmpl = res->find<scene::Text>(style.textTemplate);
    if (!tmpl) return;
    drawTemplate(r, c.name + "#label", *tmpl, locale_.text(slider->textToken), scene::compose(tmpl->trans.local, cw));
}

bool UiView::listAcross(const scene::Object& o) const {
    const scene::UiStyle style = styles_.style(o.cls, o.header.type);
    if (!style.node) return false;
    if (const ::DataNode* v = style.node->find("vertical"); v && v->children.size() > 1) {
        const ::DataNode& c = v->children[1];
        return (c.type == ::DataNode::Type::Int && c.i == 0) || (c.isText() && c.s == "FALSE");
    }
    return false;
}

void UiView::drawList(MaterialRenderer& r, const scene::Object& o) {
    const auto* list = o.as<scene::UIList>();
    auto ls = findKeyed(lists_, o);
    if (!list || ls == lists_.end() || ls->second.rows.empty()) {
        problem(o.name + ": a list with no rows (no provider set)");
        return;
    }
    const scene::UiStyle style = styles_.style(o.cls, o.header.type);
    scene::Milo* res = resource(style.resourceFile.empty() ? style.classResourceFile : style.resourceFile);
    if (!res || !style.node) {
        problem(o.name + ": list type '" + o.header.type + "' has no resource");
        return;
    }
    if (static const bool resLog = SDL_getenv("GD09_LISTRES_LOG") != nullptr; resLog) {
        static std::set<const scene::Milo*> logged;
        if (logged.insert(res).second) {
            std::string names;
            for (const auto& ob : res->root().objects) {
                names += " " + ob->name + "(" + ob->cls;
                if (const auto* t = ob->as<scene::Tex>()) names += " " + std::to_string(t->width) + "x" + std::to_string(t->height) + " '" + t->file + "' bm" + std::to_string(t->bitmap.empty() ? 0 : 1);
                if (const auto* mt = ob->as<scene::Mat>()) names += " tex '" + mt->diffuseTex + "'";
                if (const auto* me = ob->as<scene::Mesh>()) names += " mat '" + me->mat + "' show " + std::to_string(me->draw.showing ? 1 : 0);
                names += ")";
            }
            SDL_Log("list resource of %s:%s", o.name.c_str(), names.c_str());
        }
    }
    // (element ((text "header.txt") (text "list.txt") (mesh "stars_gold.mesh") ...)):
    // per element its kind, name and colour column.
    struct Element {
        bool mesh = false;
        std::string name;
        const ::DataNode* colors = nullptr;  // RB2: the element's own (colors (normal (normal r g b) ...) (highlight ...) (disabled ...))
        bool pdiff = false;  // C31: (object PlayerDiffIcon "playerdiff.pdiff"): the row's "<num_players> <diff>"
    };
    std::vector<Element> elements;
    const ::DataNode* elNode = style.node->find("element");
    const bool rb2Elements = elNode && elNode->children.size() > 1 && elNode->children[1].isList() && elNode->children[1].find("object");
    if (const ::DataNode* el = elNode; !rb2Elements && el && el->children.size() > 1 && el->children[1].isList())
        for (const ::DataNode& e : el->children[1].children)
            if (e.isList() && e.children.size() > 1 && e.children[0].isText() && e.children[1].isText())
                elements.push_back({e.children[0].s == "mesh", e.children[1].s});
    // Rock Band 2's form (ui_objects.dta LIST_TYPES song_select): (element
    // (<id> (object mesh|text "<name>") (colors ...) (dummy ...)) ...) [C data].
    if (const ::DataNode* el = style.node->find("element"); el && elements.empty())
        for (size_t k = 1; k < el->children.size(); ++k) {
            const ::DataNode& e = el->children[k];
            const ::DataNode* ob = e.isList() ? e.find("object") : nullptr;
            if (!ob || ob->children.size() < 3 || !ob->children[1].isText() || !ob->children[2].isText()) continue;
            elements.push_back({ob->children[1].s == "mesh", ob->children[2].s, e.find("colors"), ob->children[1].s == "PlayerDiffIcon"});
        }
    // The Beatles: Rock Band's list types name a resource only
    // (ui_objects.dta BandList types: (song_select (resource_file
    // "resource/list_song_select_browser.milo"))): the resource is a
    // UIListDir whose UIListLabels each name a BandLabel (song.lbl,
    // group.lbl ...) [C data]; those labels are the row's text elements, and
    // the rows are the UIListDir's element spacing apart (the f32 21 bytes
    // before its record's end: 24 in the song list, 18 in most) [I: the
    // field's place, from all 30 list resources]. GD09_LISTDIR_LEGACY=1: none.
    static const bool listDirLegacy = SDL_getenv("GD09_LISTDIR_LEGACY") != nullptr;
    if (elements.empty() && !listDirLegacy && res->root().cls == "UIListDir") {
        for (const auto& ob : res->root().objects)
            if (ob->as<scene::UILabel>()) elements.push_back({false, ob->name});
        if (list->spacing == 0 && res->root().self && res->root().self->record.size() >= 40) {
            const auto& rec = res->root().self->record;
            const size_t at = rec.size() - 21;
            const uint32_t u = (uint32_t(rec[at]) << 24) | (uint32_t(rec[at + 1]) << 16) | (uint32_t(rec[at + 2]) << 8) | uint32_t(rec[at + 3]);
            float f;
            std::memcpy(&f, &u, 4);
            if (std::isfinite(f) && f > 0 && f < 500) const_cast<scene::UIList*>(list)->spacing = f;  // once, from the resource
        }
    }
    const ::DataNode* colors = style.node->find("colors");
    const ::DataNode* colorList = colors && colors->children.size() > 1 && colors->children[1].isList() ? &colors->children[1] : nullptr;
    bool vertical = true;
    if (const ::DataNode* v = style.node->find("vertical"); v && v->children.size() > 1) {
        const ::DataNode& c = v->children[1];
        vertical = !((c.type == ::DataNode::Type::Int && c.i == 0) || (c.isText() && c.s == "FALSE"));
    }
    // A3-070: a BandSwatch of the default type (ui_objects.dta: its
    // resource_file only, resource/swatch.milo: color.mesh, highlight.mesh,
    // back.mesh / next.mesh) lays its swatches out across like the skin type
    // (vertical FALSE), each the row's colour on color.mesh [I: the skin
    // type's elements; the original's popup: 5 swatches in a row].
    // GD09_SWATCH_LEGACY=1: not drawn (no elements).
    const bool swatch = o.cls == "BandSwatch" && elements.empty() && !SDL_getenv("GD09_SWATCH_LEGACY");
    if (swatch) elements.push_back({true, "color.mesh"}), vertical = false;
    const scene::UiState st = stateOf(o);
    const scene::Xfm lw = componentWorld(o);
    ListState& s = ls->second;
    const int shown = list->displayNum > 0 ? list->displayNum : int(s.rows.size());
    if (SDL_getenv("GD09_LISTLOG")) {
        static std::set<std::string> seen;
        if (seen.insert(o.name).second)
            SDL_Log("list %s: rows %d shown %d window %d max %d min %.1f pastmin %d pastmax %d circular %d paginate %d state %d selected %d highlight %d type %s spacing %.2f fade %d scroll %.2f", o.name.c_str(), int(s.rows.size()), shown,
                    int(list->windowOn), list->maxSlot, double(list->minSlot), int(list->scrollPastMinDisplay), int(list->scrollPastMaxDisplay), int(list->circular),
                    int(list->paginate), int(st), s.selected, int(list->highlightOn), o.header.type.c_str(), double(list->spacing), list->fadeOffset, double(list->scrollTime));
    }
    // A list with more rows than its display_num shows display_num of them
    // from `first`, moved to keep the selected row in view (RB's song list:
    // display_num 7 of 60-odd rows; it only ever drew the first 7 and the
    // highlight left the list) [I: the window moves by the rows it must].
    if (list->windowOn && list->maxSlot >= 0 && list->maxSlot < shown && int(s.rows.size()) > shown) {
        // C29: the list's scroll window (scene::UIList::maxSlot): the
        // selected row moves down to slot maxSlot and up to slot minSlot,
        // the list scrolls past them; going down it scrolls on to the end
        // (the last row stays in slot maxSlot, blank slots below it, as the
        // original's song list) [I: the original's captures].
        const int maxSlot = list->maxSlot;
        const int minSlot = std::clamp(int(list->minSlot), 0, maxSlot);
        if (s.selected >= 0) {
            if (s.selected - s.first > maxSlot) s.first = s.selected - maxSlot;
            if (s.selected - s.first < minSlot) s.first = s.selected - minSlot;
        }
        s.first = std::clamp(s.first, 0, std::max(0, int(s.rows.size()) - 1 - maxSlot));
    } else if (static const bool upLegacy = SDL_getenv("GD09_LISTUPSLOT_LEGACY") != nullptr;
               !upLegacy && list->windowOn && list->maxSlot < 0 && shown >= 3 && int(s.rows.size()) > shown) {
        // Audit 3 rules6 §4.3 (A3-046) [M: r65 mg_scroll.jpg / mg_up.jpg]:
        // Modify Game's list (the window flag on, no slot set: modifiers.lst)
        // shows 3 rows; going down the focus walks to the bottom slot and
        // the list scrolls, going up from the end the focus moves to the
        // middle slot and stays there while the list scrolls (5 ups from
        // the last LOCKED row: BREAKNECK / SELECT VENUE (focused) /
        // PERFORMANCE). Before: up stopped in the top slot.
        // GD09_LISTUPSLOT_LEGACY=1: as before.
        const int maxSlot = shown - 1, minSlot = 1;
        if (s.selected >= 0) {
            if (s.selected - s.first > maxSlot) s.first = s.selected - maxSlot;
            if (s.selected - s.first < minSlot) s.first = s.selected - minSlot;
        }
        s.first = std::clamp(s.first, 0, int(s.rows.size()) - shown);
    } else if (int(s.rows.size()) > shown) {
        if (s.selected >= 0 && s.selected < s.first) s.first = s.selected;
        if (s.selected >= s.first + shown) s.first = s.selected - shown + 1;
        s.first = std::clamp(s.first, 0, int(s.rows.size()) - shown);
    } else {
        s.first = 0;
    }
    // A3-070: the swatch row keeps the selected colour in the middle and runs
    // round (the original's popup for Negative Union: the palette's last
    // colour and its first left of the framed second one, fa/orig/nC/s05) [I:
    // measured]: drawn from a copy of the rows turned round the selection.
    struct RowsBack {
        ListState& s;
        std::vector<ListRow> rows;
        int selected, first;
        bool on = false;
        ~RowsBack() {
            if (on) s.rows.swap(rows), s.selected = selected, s.first = first;
        }
    } rowsBack{s, {}, s.selected, s.first};
    if (swatch && int(s.rows.size()) > shown && s.selected >= 0 && s.selected < int(s.rows.size())) {
        const int n = int(s.rows.size());
        std::vector<ListRow> turned;
        for (int k = 0; k < shown; ++k) turned.push_back(s.rows[size_t(((s.selected + k - shown / 2) % n + n) % n)]);
        for (ListRow& t : turned) t.slot = -1;
        rowsBack.rows.swap(s.rows);
        s.rows = std::move(turned);
        rowsBack.on = true;
        s.selected = shown / 2, s.first = 0;
    }
    // Audit 3 rules 4 §4 (A3-095): a horizontal list that scrolls past both
    // ends (challenges.lst: display_num 7, spacing 90, scroll 0.15 s) keeps
    // the selected row in its middle slot and scrolls the rows under it, one
    // row a step over scroll_time; the first row has empty slots on its left,
    // the last on its right [M r63 c3 / c456]. GD09_HLIST_LEGACY=1: from the left.
    static const bool hlistLegacy = SDL_getenv("GD09_HLIST_LEGACY") != nullptr;
    const bool centred = !hlistLegacy && !vertical && !swatch && list->scrollPastMinDisplay && list->scrollPastMaxDisplay && shown > 1;
    int rowLo = s.first, rowHi = std::min(int(s.rows.size()), s.first + shown);
    if (centred) {
        const double now = double(SDL_GetTicksNS()) / 1e6;
        if (s.shownPos < 0 || s.lastMs < 0) s.shownPos = float(std::max(0, s.selected));
        else {
            const float step = float(std::clamp(now - s.lastMs, 0.0, 100.0) / 1000.0 / std::max(0.01f, list->scrollTime));
            const float target = float(std::max(0, s.selected));
            s.shownPos = s.shownPos < target ? std::min(target, s.shownPos + step) : std::max(target, s.shownPos - step);
            // more than a row behind (a jump): no slow crawl across
            if (std::fabs(target - s.shownPos) > 1.0f) s.shownPos = target + (s.shownPos < target ? -1.0f : 1.0f);
        }
        s.lastMs = now;
        s.first = 0;
        const int half = shown / 2;
        rowLo = std::max(0, int(std::floor(s.shownPos)) - half - 1);
        rowHi = std::min(int(s.rows.size()), int(std::ceil(s.shownPos)) + half + 2);
    }
    auto slotOf = [&](int row) { return s.rows[size_t(row)].slot > -1 ? s.rows[size_t(row)].slot : float(row); };
    const float firstSlot = s.first > 0 ? slotOf(s.first) : 0.0f;
    // Each shown row's place: its slot x spacing, plus the gaps of the shown
    // rows above it (RB's UIList layout, 0x82271C58 [C]); the highlight
    // takes its row's place (0x82271F80: the selected position x spacing +
    // the gaps above it) [C].
    auto offOf = [&](int row) {
        if (centred) return (float(row) - s.shownPos + float(shown / 2)) * list->spacing;
        float gaps = 0;
        for (int r = s.first; r < row; ++r) gaps += s.rows[size_t(r)].gap;
        return (slotOf(row) - firstSlot) * list->spacing + gaps;
    };
    listHighlights_[o.name] = ListHighlight{};
    // The selected row's highlight: (highlight "highlight.mesh" (colors
    // (normal r g b) (selecting ...) (disabled ...))) [C data], the mesh at
    // its own place in the row, tinted by the list's state.
    // Audit 3 rules 5: a list whose record turns the highlight off draws no
    // bar (the profile's member / stand-in lists, VIEW SETLIST's songs).
    // GD09_LISTHIGHLIGHT_LEGACY=1: always drawn.
    static const bool hlLegacy = SDL_getenv("GD09_LISTHIGHLIGHT_LEGACY") != nullptr;
    if (const ::DataNode* hl = style.node->find("highlight"); hl && hl->children.size() > 1 && hl->children[1].isText() &&
                                                               s.selected >= rowLo && s.selected < rowHi && (list->highlightOn || hlLegacy))
        if (const scene::Mesh* hm = res->find<scene::Mesh>(hl->children[1].s)) {
            float tint[4] = {1, 1, 1, 1};
            if (const ::DataNode* hc = hl->find("colors")) {
                const ::DataNode* c = hc->find(st == scene::UiState::Selecting ? "selecting" : st == scene::UiState::Disabled ? "disabled" : "normal");
                if (c && c->children.size() >= 4)
                    for (int k = 0; k < 3; ++k) tint[k] = c->floatAt(size_t(k + 1));
            }
            const float off = centred ? float(shown / 2) * list->spacing : offOf(s.selected);  // centred: the middle slot
            const scene::Xfm at = scene::compose(hm->trans.local, scene::compose(vertical ? moveXfm(0, 0, -off) : moveXfm(off, 0, 0), lw));
            if (!hm->verts.empty()) {
                ListHighlight& h = listHighlights_[o.name];
                h.drawn = true, h.selected = s.selected, h.lo = 1e30f, h.hi = -1e30f;
                const Mat4 m = toMat4(at);
                for (const scene::MeshVertex& v : hm->verts) {
                    const Vec3 p = m.transformPoint({v.pos[0], v.pos[1], v.pos[2]});
                    const float along = vertical ? p.z : p.x;
                    h.lo = std::min(h.lo, along), h.hi = std::max(h.hi, along);
                }
            }
            if (cache_.mesh(hm)) {
                drawMesh(r, cache_, *hm, toMat4(at), &pose_, findMat(*hm, hm->mat), tint);
                ++meshesDrawn_;
            }
            // The type's back_arrow / next_arrow (list_song_select_browser.milo
            // back.mesh / next.mesh) at the highlight's row: back while a row
            // is above the selected one, next while one is below (C17: the
            // reference's white marks above and below the highlight; on
            // (Random Song) only the one below) [C data: the meshes; I: when].
            for (const char* key : {"back_arrow", "next_arrow"}) {
                const ::DataNode* a = style.node->find(key);
                if (!a || a->children.size() < 2 || !a->children[1].isText()) continue;
                const bool back = key[0] == 'b';
                if (back ? s.selected <= 0 : s.selected >= int(s.rows.size()) - 1) continue;
                const scene::Mesh* am = res->find<scene::Mesh>(a->children[1].s);
                if (!am || !cache_.mesh(am) || !am->draw.showing) continue;
                const scene::Xfm aw = scene::compose(am->trans.local, scene::compose(vertical ? moveXfm(0, 0, -off) : moveXfm(off, 0, 0), lw));
                drawMesh(r, cache_, *am, toMat4(aw), &pose_, findMat(*am, am->mat), nullptr);
                ++meshesDrawn_;
            }
        }
    // Audit 3 rules 5 §8.3 (A3-010): a list with no highlight mesh whose
    // record says arrow_showing kListOnlyFocused (the spin lists: Vocal
    // Options' vocalhudtype.lst, list_spin.milo's back.mesh / next.mesh)
    // shows both arrowheads while it has the focus; circular, so both
    // whatever the row [C data]. GD09_SPINARROWS_LEGACY=1: none.
    const bool spinEdit = [&] {
        const ::DataNode* hl = style.node->find("highlight");
        return list->arrowShowing == 1 && (!hl || hl->children.size() < 2 || (hl->children[1].isText() && hl->children[1].s.empty())) &&
               (st == scene::UiState::Focused || st == scene::UiState::Selecting);
    }();
    if (const ::DataNode* hl = style.node->find("highlight");
        list->arrowShowing == 1 && !SDL_getenv("GD09_SPINARROWS_LEGACY") && (!hl || hl->children.size() < 2 || (hl->children[1].isText() && hl->children[1].s.empty())) &&
        (st == scene::UiState::Focused || st == scene::UiState::Selecting))
        for (const char* key : {"back_arrow", "next_arrow"}) {
            const ::DataNode* a = style.node->find(key);
            if (!a || a->children.size() < 2 || !a->children[1].isText()) continue;
            const scene::Mesh* am = res->find<scene::Mesh>(a->children[1].s);
            if (!am || !cache_.mesh(am)) continue;
            // Audit 3 rules6 §6.2 [M: r65 vo2.png]: the arrowheads stand at
            // x 675..691 and 859..877, ours were at 680..698 / 851..867: the
            // record's arrow_offset (vocalhudtype.lst 5) moves each one out
            // along the list by that much [I: the name; fits both sides].
            // GD09_ARROWOFFSET_LEGACY=1: where the resource places them.
            static const bool aoLegacy = SDL_getenv("GD09_ARROWOFFSET_LEGACY") != nullptr;
            const float ao = aoLegacy ? 0.0f : (key[0] == 'b' ? -list->arrowOffset : list->arrowOffset);
            drawMesh(r, cache_, *am, toMat4(scene::compose(am->trans.local, scene::compose(moveXfm(ao, 0, 0), lw))), &pose_, findMat(*am, am->mat), nullptr);
            ++meshesDrawn_;
        }
    // C21: The Beatles' circular lists (Player Settings' INSTRUMENT ICON and
    // LYRIC STYLE, BandList type spin: list_spin.milo, a UIListDir whose
    // UIListArrows back_arrow / new_arrow name back.mesh / next.mesh) show
    // both arrowheads always, focused or not and with one row (the
    // original's < NORMAL >, < SCROLLING > beside the focused LEFTY MODE)
    // [C data: the records, circular 1; M: a2/xref3 m_menu4]. GD09_LISTARROWS_LEGACY=1: none.
    static const bool listArrowsLegacy = SDL_getenv("GD09_LISTARROWS_LEGACY") != nullptr;
    if (!listArrowsLegacy && list->circular && !swatch && res->root().cls == "UIListDir" && !style.node->find("back_arrow") &&
        std::any_of(res->root().objects.begin(), res->root().objects.end(), [](const auto& ob) { return ob->cls == "UIListArrow"; }))
        for (const char* an : {"back.mesh", "next.mesh"})
            if (const scene::Mesh* am = res->find<scene::Mesh>(an); am && cache_.mesh(am)) {
                drawMesh(r, cache_, *am, toMat4(scene::compose(am->trans.local, lw)), &pose_, findMat(*am, am->mat), nullptr);
                ++meshesDrawn_;
            }
    // A3-070: the default BandSwatch's arrows (back.mesh / next.mesh) where the
    // resource places them, around the shown swatches [I: the original's popup].
    if (swatch)
        for (const char* an : {"back.mesh", "next.mesh"})
            if (const scene::Mesh* am = res->find<scene::Mesh>(an); am && am->draw.showing && cache_.mesh(am)) {
                const float off = an[0] == 'n' ? float(std::max(0, std::min(shown, int(s.rows.size())) - 1)) * list->spacing : 0.0f;
                drawMesh(r, cache_, *am, toMat4(scene::compose(am->trans.local, scene::compose(moveXfm(off, 0, 0), lw))), &pose_, findMat(*am, am->mat));
                ++meshesDrawn_;
            }
    // A3-070: the default BandSwatch's highlight.mesh (the white frame) at the selected swatch [I].
    if (swatch && s.selected >= s.first && s.selected < int(s.rows.size()) && s.selected < s.first + shown)
        if (const scene::Mesh* hm = res->find<scene::Mesh>("highlight.mesh"); hm && cache_.mesh(hm)) {
            const scene::Xfm at = scene::compose(hm->trans.local, scene::compose(moveXfm(offOf(s.selected), 0, 0), lw));
            drawMesh(r, cache_, *hm, toMat4(at), &pose_, findMat(*hm, hm->mat));
            ++meshesDrawn_;
        }
    for (int row = rowLo; row < rowHi; ++row) {
        const ListRow& lr = s.rows[size_t(row)];
        const float off = offOf(row);
        if (centred && (off < -0.75f * list->spacing || off > (float(shown) - 0.25f) * list->spacing)) continue;
        const scene::Xfm rowWorld = scene::compose(vertical ? moveXfm(0, 0, -off) : moveXfm(off, 0, 0), lw);
        const char* kind = lr.disabled ? "disabled" : (row == s.selected && (list->highlightOn || hlLegacy)) ? "highlight" : "normal";
        // Audit 3 rules 5 §4.2: fade_offset N fades the N slots nearest each
        // end of the shown window: k slots in from the edge (k = 0 at the
        // edge, fractional while scrolling) draws at alpha (k + 1) / N
        // [I: fits r63 x/c3..c6: 0.5 and 0.75 against the measured 95 and 115
        // label levels]. GD09_LISTFADE_LEGACY=1: no fade.
        static const bool fadeLegacy = SDL_getenv("GD09_LISTFADE_LEGACY") != nullptr;
        rowAlpha_ = 1;
        if (list->fadeOffset > 0 && !fadeLegacy && list->spacing > 0) {
            const float slotPos = off / list->spacing;
            const float k = std::min(slotPos, float(shown - 1) - slotPos);
            rowAlpha_ = std::clamp((k + 1) / float(list->fadeOffset), 0.0f, 1.0f);
        }
        for (size_t e = 0; e < elements.size(); ++e) {
            float rgb[3] = {1, 1, 1};
            bool hasRgb = false;
            const ::DataNode* own = elements[e].colors;
            if (own || (colorList && e < colorList->children.size())) {
                const ::DataNode& col = own ? *own : colorList->children[e];
                const ::DataNode* k = col.find(kind);
                // C31 (GAP-046): RB2's element colours are (normal|highlight
                // (normal ...) (focused ...) (disabled ...) (selecting ...)):
                // a row its provider makes inactive takes the inner
                // "disabled" (list_event's 0.3 grey: the original's locked
                // "Simple Mystery Setlist") [C data: ui_objects.dta].
                const bool innerDisabled = !k && lr.disabled && !SDL_getenv("GD09_LISTDISABLED_LEGACY");
                if (!k) k = col.find(innerDisabled && row == s.selected && (list->highlightOn || hlLegacy) ? "highlight" : "normal");
                if (k) {
                    const ::DataNode* sc = innerDisabled ? k->find("disabled") : nullptr;
                    // Audit 3 rules6 §6.2 [M: r65 vo2.png]: a spin list
                    // being edited (it has the focus, the arrows shown)
                    // draws its value white (228), not yellow: the type's
                    // highlight "selected" colour (1 1 1) [I: which state].
                    // GD09_SPINWHITE_LEGACY=1: the focused (yellow) colour.
                    static const bool spinWhiteLegacy = SDL_getenv("GD09_SPINWHITE_LEGACY") != nullptr;
                    if (!sc && spinEdit && !spinWhiteLegacy && !lr.disabled) sc = k->find("selected");
                    if (!sc) sc = k->find(stateKey(st));
                    if (!sc) sc = k->find("normal");
                    hasRgb = rgbOf(sc, rgb);
                }
            }
            if (elements[e].pdiff) {
                // C31 (GAP-046): a played gig's band icon and difficulty
                // letter (list_event.milo's playerdiff.pdiff, reference 28: "X"
                // and the four members left of Eye of the Tiger).
                auto it = lr.texts.find(elements[e].name);
                const scene::Object* pd = it == lr.texts.end() ? nullptr : res->find(elements[e].name);
                std::array<int, 2> pst{0, -1};
                if (pd && transOf(pd) && std::sscanf(it->second.c_str(), "%d %d", &pst[0], &pst[1]) == 2)
                    drawPlayerDiffAt(r, *pd, scene::compose(transOf(pd)->local, rowWorld), pst);
                continue;
            }
            if (elements[e].mesh) {
                auto it = lr.mats.find(elements[e].name);
                if (it == lr.mats.end() || it->second.empty()) continue;
                const scene::Mesh* m = res->find<scene::Mesh>(elements[e].name);
                if (!m) continue;
                if (auto ti = lr.tints.find(elements[e].name); ti != lr.tints.end() && cache_.mesh(m)) {
                    // The swatch's colour in place of its material's (resource/swatch.milo's color.mat is red).
                    const scene::Mat* sm = findMat(*m, it->second == "*" ? m->mat : it->second);
                    if (sm) {
                        auto& st = pose_.matState(sm);
                        const auto saved = st;
                        st.hasColor = true, st.rgb[0] = ti->second[0], st.rgb[1] = ti->second[1], st.rgb[2] = ti->second[2];
                        drawMesh(r, cache_, *m, toMat4(scene::compose(m->trans.local, rowWorld)), &pose_, sm);
                        st = saved;
                    }
                    ++meshesDrawn_;
                    continue;
                }
                const scene::Mat* em = findMat(*m, it->second == "*" ? m->mat : it->second);
                if (auto tf = lr.texFiles.find(elements[e].name); tf != lr.texFiles.end() && em) {
                    // The row's own texture file on the element's material (the challenge tiles' cover art).
                    if (const scene::Tex* tx = textureFile(tf->second)) {
                        auto& ms = pose_.matState(em);
                        const auto saved = ms;
                        ms.tex = tx;
                        drawMeshAt(r, *m, em, scene::compose(m->trans.local, rowWorld));
                        ms = saved;
                        continue;
                    }
                }
                drawMeshAt(r, *m, em, scene::compose(m->trans.local, rowWorld));  // "*": the mesh's own
                continue;
            }
            auto it = lr.texts.find(elements[e].name);
            // C26: a list type with one text element of another name
            // (rocker_maker: rocker_maker.lbl, the hometown / attitude
            // spinners) shows the row's list.lbl there.
            if (it == lr.texts.end()) {
                int textElements = 0;
                for (const auto& el : elements) textElements += el.mesh ? 0 : 1;
                if (textElements == 1) it = lr.texts.find("list.lbl");
            }
            if (it == lr.texts.end() || it->second.empty()) continue;
            const scene::Text* tmpl = res->find<scene::Text>(elements[e].name);
            scene::Xfm at = tmpl ? tmpl->trans.local : scene::Xfm{};
            const scene::BandText* style = nullptr;
            // RB's list elements are labels (list_song.milo's list.lbl): the
            // label's own type gives the template Text (and its font) [C data].
            if (!tmpl)
                if (const auto* lbl = res->find<scene::UILabel>(elements[e].name)) {
                    const scene::UiStyle ls = styles_.style(lbl->cls, lbl->header.type);
                    if (scene::Milo* lres = resource(ls.resourceFile.empty() ? ls.classResourceFile : ls.resourceFile)) {
                        tmpl = ls.textTemplate.empty() ? nullptr : lres->find<scene::Text>(ls.textTemplate);
                        // The Beatles: the label's type is a font, its
                        // resource's "<type>.txt" the template (as layoutLabel).
                        if (!tmpl && lbl->labelRev >= 16 && !listDirLegacy) {
                            tmpl = lres->find<scene::Text>(lbl->header.type + ".txt");
                            if (!tmpl)
                                for (const auto& ob : lres->root().objects)
                                    if (const auto* t = ob->as<scene::Text>(); t && t->decoded) {
                                        tmpl = t;
                                        break;
                                    }
                        }
                    }
                    // The Beatles: the row's colour: the selected row the
                    // resource's highlight_focused.color, the others the
                    // label's own UIColor (list_song_select_browser.milo's
                    // UIListLabels name them per state) [C data: the
                    // colours; I: which state each row takes].
                    if (!hasRgb && lbl->labelRev >= 16 && !listDirLegacy) {
                        std::string cn = row == s.selected ? std::string("highlight_focused.color") : lbl->colorName;
                        // C14: where that names no colour of the resource, the
                        // UIListLabel naming this label gives it: its record names
                        // eight UIColors, <prefix>_active_ and _highlight_ x normal /
                        // focused / disabled / selecting (list_tutorial_level.milo's
                        // name_*; list_credits.milo's slot_centered_* ...) [C data:
                        // the records' names; I: the selected row takes highlight,
                        // the others active, by the list's state; picked by name,
                        // the records do not list them in one order]. Before: none
                        // (the selected tutorial level white; the credits' centered
                        // rows unseen). GD09_LISTLABELCOLOR_LEGACY=1: as before.
                        static const bool llcLegacy = SDL_getenv("GD09_LISTLABELCOLOR_LEGACY") != nullptr;
                        if (!llcLegacy && !res->root().resolve<scene::UIColor>(cn))
                            for (const auto& ob : res->root().objects) {
                                if (ob->cls != "UIListLabel") continue;
                                const auto& rec = ob->record;
                                std::vector<std::string> names;
                                for (size_t p = 0; p + 4 <= rec.size();) {
                                    const uint32_t len = uint32_t(rec[p]) << 24 | uint32_t(rec[p + 1]) << 16 | uint32_t(rec[p + 2]) << 8 | uint32_t(rec[p + 3]);
                                    if (len >= 4 && len < 128 && p + 4 + len <= rec.size()) {
                                        const std::string n(reinterpret_cast<const char*>(&rec[p + 4]), len);
                                        if (std::all_of(n.begin(), n.end(), [](char c) { return std::isprint(static_cast<unsigned char>(c)) != 0; })) {
                                            names.push_back(n);
                                            p += 4 + len;
                                            continue;
                                        }
                                    }
                                    ++p;
                                }
                                if (std::find(names.begin(), names.end(), elements[e].name) == names.end()) continue;
                                std::vector<std::string> colors;
                                for (const auto& n : names)
                                    if (n.size() > 6 && n.compare(n.size() - 6, 6, ".color") == 0) colors.push_back(n);
                                const int si = st == scene::UiState::Focused ? 1 : st == scene::UiState::Disabled ? 2 : st == scene::UiState::Selecting ? 3 : 0;
                                static const char* const kStates[4] = {"normal", "focused", "disabled", "selecting"};
                                const std::string want = std::string(row == s.selected ? "highlight_" : "active_") + kStates[si] + ".color";
                                for (const auto& c : colors)
                                    if (c.size() >= want.size() && c.compare(c.size() - want.size(), want.size(), want) == 0) cn = c;
                                if (SDL_getenv("GD09_LISTLOG")) {
                                    static std::set<std::string> seenC;
                                    if (seenC.insert(o.name + cn).second) SDL_Log("list %s row %d %s: colour %s (state %d)", o.name.c_str(), row, elements[e].name.c_str(), cn.c_str(), si);
                                }
                                break;
                            }
                        if (const scene::UIColor* uc = cn.empty() ? nullptr : res->root().resolve<scene::UIColor>(cn); uc && uc->decoded) {
                            for (int k = 0; k < 3; ++k) rgb[k] = uc->color[size_t(k)];
                            hasRgb = true;
                        }
                    }
                    at = lbl->trans.local;
                    // C13: the label's place in its list resource includes
                    // its parent groups' (list_saveselect_players.milo:
                    // gamertag.lbl at x 145 under profile.grp under
                    // Group.grp at x -230.8, world -85.6) [C data: the
                    // records]; the local alone put both SELECT A STORY
                    // lists about 265 px right (xref2 34).
                    // GD09_ROWPARENTS_LEGACY=1: the local only.
                    static const bool rowParentsLegacy = SDL_getenv("GD09_ROWPARENTS_LEGACY") != nullptr;
                    if (!rowParentsLegacy && lbl->labelRev >= 16 && !listDirLegacy) {
                        const scene::Object* par = lbl->trans.parent.empty() ? nullptr : res->root().resolve(lbl->trans.parent);
                        for (int guard = 0; par && par != lbl && guard < 8; ++guard) {
                            const scene::Trans* pt = transOf(par);
                            if (!pt) break;
                            at = scene::compose(at, pt->local);
                            par = pt->parent.empty() || pt->parent == res->root().name ? nullptr : res->root().resolve(pt->parent);
                        }
                    }
                    style = &lbl->style;
                    rowMarkup_ = lbl->markup;
                    if (SDL_getenv("GD09_ROWMARKUPLOG") && it->second.find('<') != std::string::npos)
                        SDL_Log("row markup %s/%s: label markup %d tmpl %d", o.name.c_str(), elements[e].name.c_str(), int(lbl->markup), tmpl ? int(tmpl->markup) : -1);
                }
            if (!tmpl) continue;
            // A heading row's heading (list_song.milo's heading.lbl, 17 units
            // under list.lbl) in its own slot sits where the songs' names
            // do: lower, it ran into the first song [I].
            if (lr.header && elements[e].name == "heading.lbl")
                if (const scene::Object* first = res->find(elements[0].name)) {
                    if (const auto* fl = first->as<scene::UILabel>()) at.pos[2] = fl->trans.local.pos[2];
                    else if (const auto* ft = first->as<scene::Text>()) at.pos[2] = ft->trans.local.pos[2];
                }
            drawTemplate(r, o.name + "#" + std::to_string(row) + "#" + elements[e].name, *tmpl, it->second,
                         scene::compose(at, rowWorld), hasRgb ? rgb : nullptr, rowAlpha_, -1, style);
            rowMarkup_ = false;
        }
    }
    rowAlpha_ = 1;
}

void UiView::drawTextEntry(MaterialRenderer& r, const scene::Object& o) {
    auto es = findKeyed(entries_, o);
    if (es == entries_.end()) return;
    const scene::UiStyle style = styles_.style(o.cls, o.header.type);
    scene::Milo* res = resource(style.resourceFile.empty() ? style.classResourceFile : style.resourceFile);
    if (!res || !style.node) return;
    std::string tmplName;
    if (const ::DataNode* t = style.node->find("text"); t && t->children.size() > 1 && t->children[1].isText()) tmplName = t->children[1].s;
    const scene::Text* tmpl = tmplName.empty() ? nullptr : res->find<scene::Text>(tmplName);
    if (!tmpl) return;
    // The component's two Texts copy the template's font and style at the
    // component's place, aligned middle left (0x21, BandTextEntry Update
    // 0x82144558) whatever the template's (entry_profile.txt is centred,
    // 0x22), so the name grows left to right; the entered text in
    // entered_color, the character being picked in dynamic_color
    // (0x82141F78), moved by the entered text's width (0x821424B0) [C].
    const scene::Xfm cw = componentWorld(o);
    const EntryState& e = es->second;
    const auto* te = o.as<scene::BandTextEntry>();
    const float entered[3] = {te->enteredColor[0], te->enteredColor[1], te->enteredColor[2]};
    const float dynamic[3] = {te->dynamicColor[0], te->dynamicColor[1], te->dynamicColor[2]};
    constexpr int kMiddleLeft = 0x21;
    const float w = e.entered.empty() ? 0.0f : drawTemplate(r, o.name + "#entered", *tmpl, e.entered, cw, entered, 1, kMiddleLeft);
    if (e.done || e.picking.empty()) return;
    // The character being picked, after the text, between the up / down
    // arrows. GH2 moves the picked Text and both arrows by the entered
    // text's width (0x821424B0); the arrows keep their own x and are put
    // arrow_offset above (char_back) / below (char_next) the picked Text's
    // extent, scaled by text_scale about its middle (0x82142218), the
    // picked Text itself scaled by text_scale (0x82142120) [C].
    scene::Xfm scaled;  // text_scale on the picked Text (0x82142120)
    for (float& v : scaled.rot) v *= te->textScale;
    const scene::Xfm at = scene::compose(scaled, scene::compose(moveXfm(w, 0, 0), cw));
    drawTemplate(r, o.name + "#picking", *tmpl, e.picking, at, dynamic, 1, kMiddleLeft);
    float top = 0, bottom = 0;
    if (const auto it = keyed_.find(o.name + "#picking"); it != keyed_.end() && it->second) {
        TextStyle st;
        st.size = tmpl->size, st.leading = tmpl->leading;
        it->second->layout.extent(st, top, bottom);
        const float mid = (top + bottom) * 0.5f;
        // The bottom's "- mid" is GH2's (0x82142218): one line at the
        // template's place gives arrows symmetric about the entry's middle.
        top = (top - mid) * te->textScale + mid, bottom = (bottom - mid) * te->textScale - mid;
    }
    for (const char* arrow : {"char_back.mesh", "char_next.mesh"})
        if (const scene::Mesh* m = res->find<scene::Mesh>(arrow)) {
            scene::Xfm local = m->trans.local;
            local.pos[2] = arrow[5] == 'b' ? top + te->arrowOffset : bottom - te->arrowOffset;
            drawMeshAt(r, *m, nullptr, scene::compose(local, scene::compose(moveXfm(w, 0, 0), cw)));
        }
}

}  // namespace gfx
