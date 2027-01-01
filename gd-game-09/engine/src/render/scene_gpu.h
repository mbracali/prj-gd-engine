// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "render/material.h"
#include "scene/objects.h"
#include "scene/world_objects.h"

// Milo scenes on the GPU, shared by the scene viewer, the track and the HUD:
// - SceneCache uploads textures and meshes once and maps Mat objects to the
//   renderer's materials;
// - ScenePose holds what GH2's animation objects change (local transforms,
//   material colour / alpha / texture transform / texture, showing), set by
//   playing TransAnim / MatAnim / AnimFilter / Group objects at a frame, the
//   way the game's SetFrame calls do;
// - drawMesh draws a mesh with its material and the material's next passes.
namespace gfx {

Mat4 toMat4(const scene::Xfm& x);
const scene::Trans* transOf(const scene::Object* o);
const scene::Draw* drawOf(const scene::Object* o);

class ScenePose {
public:
    // An inline proxied directory placed by the object that holds it (RB's
    // qp_endgame.milo player0..3: tour_endgame_player.milo under a PanelDir
    // object's transform): its objects without a parent hang from `owner`.
    void setDirBase(const scene::Directory* d, const scene::Object* owner) { dirBase_[d] = owner; }
    // A directory's own transform (a RenderDir's RndTransformable, read from
    // its record): the objects parented to the directory hang from it.
    void setDirXfm(const scene::Directory* d, const scene::Xfm& x) { dirXfm_[d] = x; }
    void clearDirXfm(const scene::Directory* d) { dirXfm_.erase(d); }
    struct MatState {
        bool hasColor = false, hasAlpha = false, hasXfm = false;
        float rgb[3] = {1, 1, 1};
        float alpha = 1;
        scene::Xfm texXfm;
        const scene::Tex* tex = nullptr;
        // A texture drawn at run time (a TexRenderer's render target), and
        // whether its rows run bottom up (a GL target).
        TextureId texId{};
        bool flipV = false;
        // A PropAnim's emissive_map / emissive_multiplier (Rock Band's track).
        bool hasEmissive = false, hasEmissiveMap = false;
        float emissiveMultiplier = 1;
        const scene::Tex* emissiveTex = nullptr;
        // gd09 C16 (r9 2.2): a PropAnim's blend symbol; an empty diffuse_tex clears the texture.
        bool hasBlend = false, texCleared = false;
        int blend = 0;
    };

    void clear();
    // Drops every state kept for these objects (an unloaded milo's: a new
    // object at a freed one's address must not inherit it).
    void forget(const std::unordered_set<const scene::Object*>& objects);
    // Plays `anim` at `frame`: TransAnim (its Trans), MatAnim (its Mat),
    // AnimFilter (the filtered anim at the filtered frame), Group (every
    // member, as RndGroup::SetFrame does), MeshAnim, LightAnim (its Light's
    // colour), EnvAnim (its Environ's ambient and fog), and ParticleSys /
    // ParticleSysAnim (their frame is kept, animFrame). Other classes are
    // ignored.
    void setFrame(const scene::Object* anim, float frame);
    // The last frame of an anim object's keys (0 when it has none).
    static float endFrame(const scene::Object* anim);

    void setLocal(const scene::Object* o, const scene::Xfm& x) { local_[o] = x; }
    // gd09 C16 (r9 2.2): a PropAnim `mat` key on a Mesh: it draws with that Mat from then on.
    void setMeshMat(const scene::Object* mesh, const scene::Mat* m) { meshMats_[mesh] = m; }
    const scene::Mat* meshMat(const scene::Object* mesh) const {
        auto it = meshMats_.find(mesh);
        return it == meshMats_.end() ? nullptr : it->second;
    }
    void resetLocal(const scene::Object* o) { local_.erase(o); }
    scene::Xfm local(const scene::Object* o) const;
    // The camera being drawn: the transforms' billboard constraints face it.
    void setCamera(const scene::Xfm& c) { camera_ = c, hasCamera_ = true; }
    // What hangs from a Cam follows the camera set above (the venue's shot:
    // RB2's band lights under chars' default.cam); off: from the Cam's own
    // transform (the HUD's, whose set camera is its Cam moved to the origin).
    void setCamParentsFollow(bool on) { camParentsFollow_ = on; }
    // r67 A2: the Cams of render-to-texture rigs (big_club_06's crows_flying
    // Cam.cam, bandname_render.cam): what hangs from them keeps the Cam's own
    // world transform even while the Cam parents follow the view (only the
    // band's light rig follows the shot).
    void setOwnCams(std::unordered_set<const scene::Object*> cams) { ownCams_ = std::move(cams); }
    // Local transforms composed up the parent chain (parents resolved in the
    // object's directory; a directory itself counts as the identity).
    scene::Xfm world(const scene::Object* o) const { return world(o, local(o)); }
    // The world transform with `local` in place of the object's local one.
    scene::Xfm world(const scene::Object* o, const scene::Xfm& local) const;

    const MatState* mat(const scene::Mat* m) const;
    MatState& matState(const scene::Mat* m) { return mats_[m]; }

    // What EnvAnim / LightAnim (and the venue's lighting presets) change in
    // an Environ or a Light; lightEnv() reads them.
    struct EnvState {
        bool hasAmbient = false, hasFogColor = false, hasFogRange = false, hasFogEnable = false;
        std::array<float, 4> ambient{}, fogColor{};
        float fogStart = 0, fogEnd = 0;
        bool fogEnable = false;
        // RB2 colour adjust levels set by a PropAnim (in_lo / in_hi / out_lo / out_hi).
        bool hasLevels = false;
        std::array<float, 4> inLo{}, inHi{}, outLo{}, outHi{};
        // gd09 C22 (r14 2): hue / saturation / lightness / contrast /
        // brightness keys; with any of the nine keyed the whole transform is
        // rebuilt from them (scene::buildColorXfm).
        bool hasHsl = false;
        float hue = 0, saturation = 0, lightness = 0, contrast = 0, brightness = 0;
        // C21: a PropAnim's ambient_alpha (a panel's group fade).
        bool hasAmbientAlpha = false;
        float ambientAlpha = 1;
    };
    struct LightState {
        bool hasColor = false, hasRange = false;
        std::array<float, 4> color{};
        float range = 0;
        // gd09 C22 (r14 6): PropAnim intensity (times the colour [I]),
        // top / bottom radius and projected texture keys.
        bool hasIntensity = false, hasTopRadius = false, hasBotRadius = false, hasTexture = false;
        float intensity = 1, topRadius = 0, botRadius = 0;
        std::string texture;
    };
    const EnvState* env(const scene::Environ* e) const;
    EnvState& envState(const scene::Environ* e) { return envs_[e]; }
    const LightState* light(const scene::Light* l) const;
    LightState& lightState(const scene::Light* l) { return lights_[l]; }

    // A Tex drawn at run time (a TexRenderer's target, rows bottom up):
    // what a projected light naming it samples (C39, GAP-008).
    void setTexTarget(const scene::Tex* t, TextureId id) { texTargets_[t] = id; }
    TextureId texTarget(const scene::Tex* t) const {
        auto it = texTargets_.find(t);
        return it == texTargets_.end() ? TextureId{} : it->second;
    }

    void setShowing(const scene::Object* o, bool showing) { showing_[o] = showing; }
    bool showing(const scene::Object* o) const;

    // MeshAnim objects played on a mesh: the anim and its frame (the vertex
    // positions are built by the caller, meshAnimVertices).
    struct MeshAnimState {
        const scene::MeshAnim* anim = nullptr;
        float frame = 0;
    };
    const MeshAnimState* meshAnim(const scene::Mesh* m) const;

    // The last frame a setFrame gave a ParticleSys (RndAnimatable::SetFrame:
    // frame-driven systems run on it) or a ParticleSysAnim, or nullptr. The
    // running systems (render/particles.h) read them.
    const float* animFrame(const scene::Object* o) const;
    // gd09 C22 (r14 5): a PropAnim `frame` key on a ParticleSys.
    void setKeyedFrame(const scene::Object* o, float frame) { keyedFrames_[o] = frame; }
    const float* keyedFrame(const scene::Object* o) const {
        auto it = keyedFrames_.find(o);
        return it == keyedFrames_.end() ? nullptr : &it->second;
    }

private:
    std::map<const scene::Directory*, const scene::Object*> dirBase_;
    std::map<const scene::Directory*, scene::Xfm> dirXfm_;
    std::unordered_map<const scene::Object*, const scene::Mat*> meshMats_;
    void transAnim(const scene::TransAnim& a, float frame);
    void matAnim(const scene::MatAnim& a, float frame);

    scene::Xfm camera_;
    bool hasCamera_ = false;
    bool camParentsFollow_ = false;
    std::unordered_set<const scene::Object*> ownCams_;
    std::unordered_map<const scene::Object*, scene::Xfm> local_;
    std::unordered_map<const scene::Mat*, MatState> mats_;
    std::unordered_map<const scene::Object*, bool> showing_;
    std::unordered_map<const scene::Mesh*, MeshAnimState> meshAnims_;
    std::unordered_map<const scene::Object*, float> animFrames_;
    std::unordered_map<const scene::Object*, float> keyedFrames_;
    std::unordered_map<const scene::Environ*, EnvState> envs_;
    std::unordered_map<const scene::Light*, LightState> lights_;
    std::unordered_map<const scene::Tex*, TextureId> texTargets_;
};

// A mesh's vertices (packVertices' layout) with the positions of a MeshAnim
// at `frame` (linear between its point keys).
std::vector<float> meshAnimVertices(const scene::Mesh& geometry, const scene::MeshAnim& anim, float frame);

class SceneCache {
public:
    explicit SceneCache(RenderDevice& device) : device_(device) {}
    ~SceneCache();
    SceneCache(const SceneCache&) = delete;
    SceneCache& operator=(const SceneCache&) = delete;

    TextureId texture(const scene::Tex* tex);
    // A CubeTex's six faces as a cube texture (environment maps).
    TextureId cubeTexture(const scene::CubeTex* cube);
    TextureId texture(const scene::Object* owner, const std::string& name);
    // The mesh's geometry (its geometry owner's when it has none), or
    // nullptr when there is nothing to draw.
    const GpuMesh* mesh(const scene::Mesh* m);
    // A Mat as the renderer's material, with the pose's overrides.
    Material material(const scene::Mat& mat, const ScenePose* pose = nullptr);
    // An Environ with its lights (lights placed by the pose). `at`: the
    // drawn object's select position (a character's root, at the feet),
    // where RB evaluates the environ's fake spots (type 2) [C, spec
    // gd09_venue_light.md A]; none without it.
    LightEnv lightEnv(const scene::Environ& e, const ScenePose* pose = nullptr, const float* at = nullptr);

    RenderDevice& device() { return device_; }
    int skippedTextures() const { return skippedTextures_; }
    // Enhanced Options > Sharper Text and Sprites: textures made from now on
    // are upscaled with a sharper filter (render/image_enhance.h); how many were.
    void setEnhance(bool on) { enhance_ = on; }
    bool enhancing() const { return enhance_; }
    int enhancedTextures() const { return enhancedTextures_; }
    size_t textureCount() const { return textures_.size(); }
    // Textures and meshes sent to the GPU so far (GD09-073: none should be
    // made while a song plays: each is a stall on the frame that first
    // draws it; App::warmWorld makes the world's during the load).
    int uploads() const { return uploads_; }
    // C50: a venue's cache (VenueView). The practice space's projected floor
    // spots light the UI caches' rooms by default; a venue's stay off
    // (no venue capture checks them yet) unless GD09_PROJ_FLOORSPOTS=1.
    void markVenue() { venue_ = true; }

private:
    RenderDevice& device_;
    int uploads_ = 0;
    bool venue_ = false;
    // Whether `o` is a new object at an address seen before: the milo that held
    // the old one was freed, and its geometry or texture must not be drawn for it.
    bool stale(const scene::Object* o);
    std::unordered_map<const scene::Object*, uint64_t> owners_;
    std::map<const scene::Tex*, TextureId> textures_;
    std::map<const scene::CubeTex*, TextureId> cubes_;
    std::map<const scene::Mesh*, std::unique_ptr<GpuMesh>> meshes_;
    std::vector<BufferId> buffers_;
    int skippedTextures_ = 0;
    bool enhance_ = false;
    int enhancedTextures_ = 0;
};

// The texture-coordinate transform GH2 derives from a Mat's tex_xfm for its
// tex_gen (the shader's gTexCoord; scene_gpu.cpp).
scene::Xfm texCoordXfm(const scene::Xfm& texXfm, int texGen);

// GH2's vertex layout plus per-vertex tangents (xyz, handedness) from the
// uv layout, for normal maps: 16 floats per vertex.
std::vector<float> packVertices(const scene::Mesh& m);

// The mesh whose vertices and faces `m` draws: its geom_owner. RB reads a
// mesh's vertices and faces through the owner even when the mesh stores its
// own (RB 0x82205658, 0x82206000, 0x822B06F0: owner +0x10c, then its vertices
// +0xe0 / faces +0xf8; RndMesh::Load 0x821A02F8 sets the owner to the mesh
// itself when none is named) [C]. The smasher plate's
// square_smasher_plate.mesh keeps 471 vertices of its own (a taller hood)
// but draws black_smasher.mesh's 237 (GD09-111).
// GD09_GEOMOWNER_LEGACY=1: the owner only when the mesh has no vertices.
const scene::Mesh* meshGeometry(const scene::Mesh* m);

// Draws `mesh` (rigid) at `world` with `mat` (default: the mesh's own) and
// every material its next_pass chain names. `tint` multiplies the colour
// and alpha (1 1 1 1: none). `geometry` replaces the mesh's cached
// geometry (meshes built or animated per frame).
void drawMesh(MaterialRenderer& r, SceneCache& cache, const scene::Mesh& mesh, const Mat4& world, const ScenePose* pose,
              const scene::Mat* mat = nullptr, const float* tint = nullptr, const GpuMesh* geometry = nullptr);

// A vertex buffer refilled every frame (built tails, animated vertices):
// GH2's 64-byte vertex layout with tangents, 16-bit indices.
class DynamicMesh {
public:
    explicit DynamicMesh(RenderDevice& device) : device_(device) {}
    ~DynamicMesh();
    DynamicMesh(const DynamicMesh&) = delete;
    DynamicMesh& operator=(const DynamicMesh&) = delete;
    // Uploads `verts` (16 floats each) and `indices`; returns the mesh
    // covering all of them (valid until the next upload).
    GpuMesh upload(const std::vector<float>& verts, const std::vector<uint16_t>& indices);

private:
    RenderDevice& device_;
    BufferId vb_, ib_;
    size_t vbSize_ = 0, ibSize_ = 0;
};

}  // namespace gfx
