// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Modified by YOUR NAME on 2026-11-07: new file, the online lobby's character preview.
#include "net/lobby_preview.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "char/character.h"
#include "data/dta.h"
#include "data/game_data.h"
#include "render/band_view.h"
#include "render/camera.h"
#include "render/canvas.h"
#include "render/renderer.h"
#include "render/scene_gpu.h"
#include "scene/milo.h"
#include "ui/char_select.h"

namespace {

constexpr size_t kMaxLoaded = 8;  // looks held at once; past it everything is let go together

// guitars.dtb: a guitar's skin -> its outfit milo and material (as game/band.cpp's
// guitarOutfit: the first skin when none is named, guitar_sg for an unknown guitar).
void guitarOutfit(const GameData& data, const std::string& guitar, const std::string& skin, std::string& outfit, std::string& mat) {
    outfit = "guitar_sg", mat.clear();
    try {
        const DataNode root = parseDtb(data.read("config/gen/guitars.dtb"));
        for (const DataNode& g : root.children) {
            if (!g.isList() || g.children.empty() || !g.children[0].isText() || g.children[0].s != guitar) continue;
            const DataNode* skins = g.find("skins");
            if (!skins) return;
            const DataNode* chosen = nullptr;
            for (size_t k = 1; k < skins->children.size(); ++k) {
                const DataNode& s = skins->children[k];
                if (!s.isList() || s.children.empty()) continue;
                if (!chosen) chosen = &s;
                if (!skin.empty() && s.children[0].isText() && s.children[0].s == skin) chosen = &s;
            }
            if (!chosen) return;
            if (const DataNode* o = chosen->find("outfit")) outfit = o->textAt(1);
            if (const DataNode* m = chosen->find("mat")) mat = m->textAt(1);
            return;
        }
    } catch (const std::exception& e) {
        SDL_Log("lobby preview: guitars.dtb: %s", e.what());
    }
    if (!guitar.empty() && data.exists("char/ng/guitars/gen/" + guitar + ".milo_xbox")) outfit = guitar;
}

}  // namespace

LobbyPreview::LobbyPreview(const GameData& data) : data_(data) {
    const char* off = SDL_getenv("GD02_NOPREVIEW");
    disabled_ = off && *off && *off != '0';
}

LobbyPreview::~LobbyPreview() = default;

void LobbyPreview::reset() {
    // The scene cache keys its GPU textures by the loaded objects' addresses:
    // the characters, the cache and the view go together.
    view_.reset();
    loaded_.clear();
    fits_.clear();
    cache_.reset();
}

void LobbyPreview::ensure(Canvas& canvas) {
    if (!cache_) cache_ = std::make_unique<gfx::SceneCache>(canvas.renderer().device());
    if (!view_) view_ = std::make_unique<BandView>(*cache_);
    if (!clips_) clips_ = std::make_unique<chr::ClipLibrary>(data_);
}

LobbyPreview::Loaded& LobbyPreview::load(Canvas& canvas, const online::Look& look) {
    const std::string key = look.outfit + "/" + look.guitar + "/" + look.skin;
    if (const auto it = loaded_.find(key); it != loaded_.end()) return it->second;
    if (loaded_.size() >= kMaxLoaded) reset();
    ensure(canvas);
    Loaded& slot = loaded_[key];
    try {
        const std::string path =
            scene::findMiloRelative(data_, "char/x/x.milo_xbox", "../" + look.outfit + "/og/" + look.outfit + ".milo");
        if (path.empty() || !data_.exists(path)) throw std::runtime_error("sem o personagem " + look.outfit);
        std::string guitarMilo, mat;
        guitarOutfit(data_, look.guitar, look.skin, guitarMilo, mat);
        std::map<std::string, std::string> outfits;
        outfits["guitar.outfit"] = "char/ng/guitars/gen/" + guitarMilo + ".milo_xbox";
        slot.character = std::make_unique<chr::Character>(data_, path, *clips_, outfits);
        if (!mat.empty())
            if (auto* gm = slot.character->dir().get("guitar.mesh"))
                if (auto* mesh = gm->as<scene::Mesh>(); mesh && slot.character->dir().get(mat)) mesh->mat = mat;
    } catch (const std::exception& e) {
        slot.character.reset();
        slot.error = e.what();
        SDL_Log("lobby preview: %s: %s", key.c_str(), e.what());
    }
    return slot;
}

bool LobbyPreview::draw(Canvas& canvas, const online::Look& look, float x, float y, float w, float h) {
    if (disabled_ || look.outfit.empty() || w < 8 || h < 8) return false;
    try {
        Loaded& l = load(canvas, look);
        if (!l.character) return false;
        canvas.flush();
        gfx::Renderer& r = canvas.renderer();
        int vx, vy, vw, vh;
        r.pictureRect(vx, vy, vw, vh);
        const float sx = float(vw) / kScreenW, sy = float(vh) / kScreenH;
        const int px = vx + int(x * sx), py = vy + int(y * sy), pw = std::max(1, int(w * sx)), ph = std::max(1, int(h * sy));
        r.device().clear(nullptr, true);
        r.device().setViewport(px, py, pw, ph);
        // The camera on a slow arc in front of the character, looking at its chest.
        const double seconds = double(SDL_GetTicks()) / 1000.0;
        const float yaw = (180.0f + 28.0f * float(std::sin(seconds * 0.9))) * 3.14159265f / 180.0f;
        const float dist = 125.0f, height = 40.0f;
        gfx::Camera cam = gfx::Camera::lookAt({std::sin(yaw) * dist, -std::cos(yaw) * dist, height}, {0, 0, height});
        cam.nearPlane = 1, cam.farPlane = 5000, cam.yFov = 0.8f;
        cam.aspect = float(pw) / float(ph);
        gfx::LightEnv env;
        env.ambient = {1, 1, 1};
        env.envAmbient = {0.35f, 0.35f, 0.38f};
        env.lightCount = 1;
        env.lights[0].vec = gfx::Vec3{std::sin(yaw) * 0.5f, -std::cos(yaw) * 0.8f, 0.6f};
        env.lights[0].color = {0.9f, 0.9f, 0.85f};
        r.materials().setFrame(cam, env, pw, ph);
        view_->resetStats();
        view_->drawCharacter(r.materials(), *l.character, cam, false);
        r.device().setViewport(vx, vy, vw, vh);
        return true;
    } catch (const std::exception& e) {
        SDL_Log("lobby preview: %s (the preview is off)", e.what());
        disabled_ = true;
        return false;
    }
}

bool LobbyPreview::drawGuitar(Canvas& canvas, const online::Look& look, float x, float y, float w, float h) {
    if (disabled_ || w < 8 || h < 8) return false;
    try {
        ensure(canvas);
        std::string outfit, mat;
        guitarOutfit(data_, look.guitar.empty() ? "sg" : look.guitar, look.skin, outfit, mat);
        const std::string path = "char/ng/guitars/gen/" + outfit + ".milo_xbox";
        if (!data_.exists(path)) return false;
        scene::Milo& milo = clips_->milos().load(path);
        const scene::Directory& d = milo.root();
        const scene::Mat* skinMat = mat.empty() || !d.get(mat) ? nullptr : d.get(mat)->as<scene::Mat>();
        const std::vector<const scene::Mesh*> meshes = ui::chars::displayMeshes(d);
        if (meshes.empty()) return false;
        gfx::ScenePose pose;
        // The bounding sphere of what is drawn, found once per guitar.
        const std::string key = path + "/" + mat;
        auto it = fits_.find(key);
        if (it == fits_.end()) {
            float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
            for (const scene::Mesh* m : meshes) {
                const gfx::Mat4 world = gfx::toMat4(pose.world(m));
                for (const scene::MeshVertex& v : m->verts) {
                    const gfx::Vec3 p = world.transformPoint({v.pos[0], v.pos[1], v.pos[2]});
                    const float q[3] = {p.x, p.y, p.z};
                    for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], q[k]), hi[k] = std::max(hi[k], q[k]);
                }
            }
            Fit f;
            if (lo[0] <= hi[0])
                for (int k = 0; k < 3; ++k) f.lo[k] = lo[k], f.hi[k] = hi[k];
            it = fits_.emplace(key, f).first;
        }
        const Fit& f = it->second;

        canvas.flush();
        gfx::Renderer& r = canvas.renderer();
        int vx, vy, vw, vh;
        r.pictureRect(vx, vy, vw, vh);
        const float sx = float(vw) / kScreenW, sy = float(vh) / kScreenH;
        const int px = vx + int(x * sx), py = vy + int(y * sy), pw = std::max(1, int(w * sx)), ph = std::max(1, int(h * sy));
        r.device().clear(nullptr, true);
        r.device().setViewport(px, py, pw, ph);
        // The camera swings a little either side of the guitar's broad side (the
        // face of its longest horizontal axis), a little above it, and stands at
        // the distance that fits the box as the camera sees it, whatever the
        // guitar's shape and the rectangle's.
        const float c3[3] = {(f.lo[0] + f.hi[0]) * 0.5f, (f.lo[1] + f.hi[1]) * 0.5f, (f.lo[2] + f.hi[2]) * 0.5f};
        const float half[3] = {(f.hi[0] - f.lo[0]) * 0.5f, (f.hi[1] - f.lo[1]) * 0.5f, (f.hi[2] - f.lo[2]) * 0.5f};
        const double seconds = double(SDL_GetTicks()) / 1000.0;
        const float base = half[0] >= half[1] ? 0.0f : 1.5707963f;  // looking at the broad side
        const float a = base + 0.55f * float(std::sin(seconds * 0.8)), elev = 0.28f;
        const float yFov = 0.8f, aspect = float(pw) / float(ph);
        const float tv = std::tan(yFov * 0.5f), th = tv * aspect;
        // The view's right and up for this angle.
        const float fx = -std::sin(a) * std::cos(elev), fy = std::cos(a) * std::cos(elev), fz = -std::sin(elev);  // forward
        float rx = fy, ry = -fx, rz = 0;  // forward x Z
        const float rl = std::max(1e-4f, std::sqrt(rx * rx + ry * ry));
        rx /= rl, ry /= rl;
        const float ux = ry * fz - rz * fy, uy = rz * fx - rx * fz, uz = rx * fy - ry * fx;  // right x forward
        // The box's corners, measured on the view's axes from its centre.
        float reachR = 0, reachU = 0, reachD = 0;
        for (int i = 0; i < 8; ++i) {
            const float px = (i & 1 ? 1 : -1) * half[0], py = (i & 2 ? 1 : -1) * half[1], pz = (i & 4 ? 1 : -1) * half[2];
            reachR = std::max(reachR, std::fabs(px * rx + py * ry + pz * rz));
            reachU = std::max(reachU, std::fabs(px * ux + py * uy + pz * uz));
            reachD = std::max(reachD, std::fabs(px * fx + py * fy + pz * fz));
        }
        const float dist = std::max(reachU / tv, reachR / th) * 1.06f + reachD;
        const gfx::Vec3 target{c3[0], c3[1], c3[2]};
        const gfx::Vec3 eye{c3[0] - fx * dist, c3[1] - fy * dist, c3[2] - fz * dist};
        gfx::Camera cam = gfx::Camera::lookAt(eye, target);
        cam.nearPlane = 1, cam.farPlane = 5000, cam.yFov = yFov, cam.aspect = aspect;
        gfx::LightEnv env;
        env.ambient = {1, 1, 1};
        env.envAmbient = {0.4f, 0.4f, 0.43f};
        env.lightCount = 1;
        env.lights[0].vec = gfx::Vec3{-fx * 0.6f, -fy * 0.8f, 0.6f};
        env.lights[0].color = {0.9f, 0.9f, 0.85f};
        r.materials().setFrame(cam, env, pw, ph);
        for (const scene::Mesh* m : meshes) {
            const scene::Object* mo = m->mat.empty() ? nullptr : d.get(m->mat);
            const scene::Mat* mt = m->name == "guitar.mesh" && skinMat ? skinMat : mo ? mo->as<scene::Mat>() : nullptr;
            gfx::drawMesh(r.materials(), *cache_, *m, gfx::toMat4(pose.world(m)), &pose, mt);
        }
        r.device().setViewport(vx, vy, vw, vh);
        return true;
    } catch (const std::exception& e) {
        SDL_Log("lobby preview: guitar: %s", e.what());
        return false;
    }
}
