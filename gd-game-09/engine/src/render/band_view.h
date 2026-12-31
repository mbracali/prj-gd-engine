// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <functional>
#include <map>
#include <set>
#include <memory>
#include <vector>

#include "render/camera.h"
#include "render/particles.h"
#include "render/scene_gpu.h"

class World;
namespace gfx {
class CharSkin;
}
namespace chr {
class Character;
class Skeleton;
}

// Draws the band's characters (game/band.h) where their venue slots sit in
// the draw list (render/venue_view.h): Character::DrawShowing 0x82153090 =
// the LOD picked from the character's screen size, then RndDir::DrawShowing
// of the character directory (its drawables not inside a Group, by
// draw_order; Groups draw their members; hidden objects skipped, so only
// the current LOD group shows), with the slot's Environ. Skinned meshes take
// their bones' world transforms from the character's skeleton (bone offset
// x bone world); what the world animates on the character's objects (the
// kit's TransAnims, MeshAnims, Mat anims) comes from the world's pose. The
// shadow group is not drawn in the colour pass (GH2 draws it into the shadow
// buffer, which the renderer does not have yet).
class BandView {
public:
    BandView(World& world, gfx::SceneCache& cache);
    explicit BandView(gfx::SceneCache& cache);  // without a venue (the character viewer)
    ~BandView();
    BandView(const BandView&) = delete;
    BandView& operator=(const BandView&) = delete;

    // The member standing in venue object `slot`, if any: drawn, true.
    // `selectEnv` selects an Environ (the slot's, else `fallback`) at a
    // position (the character's root: its fake spots, C63).
    // The environ draw() selects for a band slot's member (null: not a member), shown or not (C14).
    const scene::Environ* environFor(const scene::Object* slot, const scene::Environ* fallback) const;
    bool draw(gfx::MaterialRenderer& mr, const scene::Object* slot, const scene::Environ* fallback, const gfx::Camera& camera,
              bool hdr, const std::function<void(const scene::Environ*, const float*)>& selectEnv);
    // One character on its own (the --view character viewer).
    void drawCharacter(gfx::MaterialRenderer& mr, chr::Character& c, const gfx::Camera& camera, bool hdr);
    // gd09 crowd (C11): one character drawn at many placements with the same
    // pose. The character's root must be the identity; `place` is the
    // placement's world transform. `first`: the LOD's meshes are gathered and
    // the CPU skins made (once per frame), later calls reuse them.
    void drawCharacterAt(gfx::MaterialRenderer& mr, chr::Character& c, const scene::Xfm& place, bool hdr, bool first);
    // Character::DrawShadow (0x82151B98): the shadow group's meshes, every
    // bone flattened along `dir` onto the plane 1.5 above the character
    // (0x8222EE58): the light's y axis, a parallel projection.
    void drawShadow(gfx::MaterialRenderer& mr, chr::Character& c, const std::array<float, 3>& dir, bool hdr);

    // The meshes Character::DrawShowing draws now (its LOD, showing flags,
    // no shadow group), in draw order; `pose`: the world's showing.
    static std::vector<const scene::Mesh*> meshesToDraw(const chr::Character& c, const gfx::ScenePose* pose);

    int meshesDrawn() const { return meshes_; }
    // The characters' skins rendered at run time (render/char_skin.h).
    gfx::CharSkin& skin() { return *skin_; }
    // Materials also write alpha (the crowd's card textures, render/crowd_view.h).
    bool forceAlphaWrite = false;
    // gd09 crowd (C11): a placement's palette colour, applied where the
    // diffuse's alpha is 0 (two-colour from the alpha: colour = tint,
    // colour2 = white); null: none.
    const float* crowdTint = nullptr;
    // A ScenePose for the materials' animations (the crowd's lighter flame); null: the world's.
    const gfx::ScenePose* matPose = nullptr;
    void resetStats() { meshes_ = 0, fxParticles_ = 0; }
    // Particles the members' started effects drew last frame (cheat_headflames...).
    int fxParticles() const { return fxParticles_; }

private:
    void drawMesh(gfx::MaterialRenderer& mr, chr::Character& c, const scene::Mesh& m);
    // Rock Band's many-bone meshes, skinned on the CPU (drawMesh).
    struct CpuSkin {
        bool cpu = false;
        uint64_t uid = 0;  // the mesh's (scene::Object::uid): a freed mesh's address can come back (C61)
        std::vector<float> packed, work;
        std::vector<uint16_t> indices;
        std::unique_ptr<gfx::DynamicMesh> mesh;
        std::set<size_t> logged, oob;  // GD09_SKINLOG
    };
    std::map<const scene::Mesh*, CpuSkin> cpuSkin_;
    const scene::Xfm* instance_ = nullptr;  // drawCharacterAt's placement
    bool reuseSkin_ = false;
    std::map<const scene::Mesh*, gfx::GpuMesh> instSkin_;
    std::vector<const scene::Mesh*> instMeshes_;
    bool cpuSkinned(const scene::Mesh& geom);
    gfx::GpuMesh skinOnCpu(const scene::Mesh& geom, chr::Skeleton& sk);
    scene::Xfm flattened(scene::Xfm x) const;
    // The member's started effects (game/band.h Member::fx): the proxied milo's
    // particle systems at the object's transform under its parent bone.
    void drawFx(gfx::MaterialRenderer& mr, chr::Character& c, const void* member, const gfx::Camera& camera);
    struct FxState {
        gfx::ParticleSet parts;
        gfx::ScenePose pose;
        double start = -1, elapsed = 0, last = 0;
    };
    std::map<const void*, FxState> fx_;
    std::unique_ptr<gfx::ParticleRenderer> particles_;
    int fxParticles_ = 0;

    bool flatten_ = false;  // drawShadow: bones pushed onto z = flatZ_ along flatDir_
    std::array<float, 3> flatDir_{};
    float flatZ_ = 0;
    World* world_ = nullptr;
    gfx::SceneCache& cache_;
    std::unique_ptr<gfx::DynamicMesh> dynamic_;
    std::unique_ptr<gfx::CharSkin> skin_;
    bool hdr_ = false;
    int meshes_ = 0;
};

// The screen size GH2 compares with a LOD's screen_size (0x8214FCD0 /
// 0x8214FC60): the sphere's radius over its distance, scaled by the
// camera's projection [I: the camera fields].
float screenSize(const gfx::Camera& camera, const std::array<float, 4>& sphere);

// gd09 --view char/<c> (or a character milo): the character viewer. The
// character loads as in a venue (guitarists with guitar_sg, the drummer with
// the arena kit) in its bind pose; GD09_VIEW_CLIP=<clip> plays a clip of its
// main driver (GD09_VIEW_DRIVER=<driver> another), looping, on a 120 beats a
// minute clock (GD09_VIEW_FRAME=<frame> holds one frame); Left / Right turn
// the camera, Up / Down zoom; GD09_VIEW_YAW=<degrees>, GD09_VIEW_DIST,
// GD09_VIEW_HEIGHT place it; GD09_SCREENSHOT=<file.bmp> saves a frame.
int runCharView(const std::string& dataPath, const std::string& character);
// True when `path` names a character ("char/alterna1" or its milo).
bool isCharPath(const std::string& path);
