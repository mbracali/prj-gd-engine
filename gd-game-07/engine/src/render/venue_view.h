// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "data/venue.h"
#include "render/device.h"
#include "render/gh3_shader.h"
#include "render/light_flares.h"
#include "render/venue_camera.h"
#include "render/venue_lights.h"

class Disc;
class Particles;

// Draws a venue (data/venue.h) in 3D: every visible sector of its scenes,
// textured, lit by its lights as the light show sets them, through a
// camera pose (render/venue_camera.h). Each material draws with its GH3
// template's own shaders (the material library's Xenos microcode
// translated to GLSL, render/gh3_shader.h); a template that cannot be
// translated falls back to one approximate program (docs/venues.md
// "Shading"): diffuse x lightmap x (vertex colour + the zone's dynamic
// lights). Blend modes and alpha test come from the material's flags.
class VenueView {
public:
    VenueView();
    ~VenueView();
    // Uploads the geometry and the zone's textures; meshes using a texture
    // of `hide` (the crowd's cards) draw only while setOverride gives that
    // texture a replacement. False and `error` on failure.
    bool init(gfx::RenderDevice& dev, const Disc& disc, const venue::Venue& v, const std::vector<uint32_t>& hide, std::string& error);
    // The same in parts (no-stutter rule): prepare (any thread, before) reads
    // and decodes; initStep (the render thread, once a frame) uploads the
    // textures and compiles the programs a slice at a time (hitch::slice),
    // then builds the geometry. More until Done or Failed (`error`).
    void prepare(const Disc& disc, const venue::Venue& v);
    enum class InitStep { More, Done, Failed };
    InitStep initStep(gfx::RenderDevice& dev, const Disc& disc, const venue::Venue& v, const std::vector<uint32_t>& hide, std::string& error);
    void shutdown();
    // Draws into the bound target and viewport (depth tested; the caller's
    // frame cleared depth). `lights`: LightShow::evaluate's values.
    void draw(const venue::CamPose& cam, const std::vector<venue::LightState>& lights, const venue::LightShow& show) { drawPass(cam, lights, show, 0); }
    // The `rendermethod = $pushback` nodes (z_soundcheck's logo banner, its
    // projection light and the viewport planes): the original keeps them out
    // of the main pass and draws them in a pass of their own after the scene
    // and the light volumes, so draw() skips them and the caller draws them
    // here, after drawVolumes2D / drawRaytraced [C 8238CE38, 8242AB78, 82431B38].
    // The screen-space light flares (render/light_flares.h) are drawn here
    // first, after the scene and the light volumes [I: the pass's place in
    // the frame]; GD07_FLARES_LEGACY=1: none, as before.
    void drawPushback(const venue::CamPose& cam, const std::vector<venue::LightState>& lights, const venue::LightShow& show) {
        drawLightFlares(cam, show);
        if (hasPushback_) drawPass(cam, lights, show, 1);
    }
    // The `rendermethod = $godrayonly` nodes (z_soundcheck's GodrayObj, a
    // pre-baked god-ray beam): the original replaces their main pass with pass
    // 16 only [C 8242AB78], a late pass with the light volumes. draw() skips
    // them and the caller draws them here, with the beams [C 82431B38].
    void drawGodray(const venue::CamPose& cam, const std::vector<venue::LightState>& lights, const venue::LightShow& show) {
        if (hasGodray_) drawPass(cam, lights, show, 3);
    }
    // The `rendermethod = $spotlightreceiver` nodes (z_soundcheck's drum riser,
    // mic riser floor and tent floor — the stage dressing): the original adds
    // pass 14 [C 8242AB78: mask |= 0x4000], drawn after the scene and the light
    // volumes, so the dressing is re-drawn over the raytraced beams (the 360's
    // beams "sit behind the dressing"). draw() draws them normally in the main
    // pass; the caller draws them again here, after drawRaytraced [C 82431B38].
    void drawSpotlight(const venue::CamPose& cam, const std::vector<venue::LightState>& lights, const venue::LightShow& show) {
        if (hasSpotlight_) drawPass(cam, lights, show, 4);
    }
    // The `rendermethod = $godray` nodes: adds pass 15 [C 8242AB78: mask |= 0x8000],
    // drawn again with the beams. Same shape as spotlightreceiver (main pass and
    // this extra pass). z_soundcheck has none; z_cathedral / z_credits do.
    void drawGodrayExtra(const venue::CamPose& cam, const std::vector<venue::LightState>& lights, const venue::LightShow& show) {
        if (hasGodrayExtra_) drawPass(cam, lights, show, 5);
    }
    // Menu-only (gd07 World Tour): re-draw the amp/speaker-cone meshes (z_soundcheck's
    // Z_SoundCheck_G_RE_GeoSpeakerCone_*) opaque, once more, AFTER the volumetric passes, so the 2D
    // haze and the beams sit behind the amps instead of washing over them [owner 2026-12-01]. Same
    // shape as drawSpotlight (the node stays in the main pass and is drawn once more, late); the set
    // is name-matched at load (ampNodes_), so gameplay — which never calls this — is unaffected.
    void drawAmps(const venue::CamPose& cam, const std::vector<venue::LightState>& lights, const venue::LightShow& show) {
        menuView_ = true;  // only the menu scene calls this: its view draws the script-created particle nodes (drawIntroFx)
        if (hasAmps_) drawPass(cam, lights, show, 6);
    }
    // The bloom's material filter (gh4's bloom2 with materialfilter = 1): the
    // meshes whose material carries +0xac & 0x80 are also queued in pass 19
    // [C 8242AB78: mask |= 0x80000], which the bloom draws again, on their
    // own and with their own materials, into its cleared colour buffer [C
    // 8250F158: clear 0xF (colour only), scene pass 0x13]. Drawn into the
    // bound target against the depth already there (no depth write).
    void drawGlow(const venue::CamPose& cam, const std::vector<venue::LightState>& lights, const venue::LightShow& show) {
        if (hasGlow_) drawPass(cam, lights, show, 2);
        if (glowSubset != 2) drawIntroFx(cam, true);  // the `bloom` particles over the scene's depth (#258)
    }
    bool hasGlow() const { return hasGlow_; }

    static gfx::ProgramDesc programDesc();
    // The dynamic shadow for this frame (the band from the shadow light, GH3's
    // two cascades): opaque meshes draw with their templates'
    // DynamicShadowReciever technique. Off: none.
    void setShadow(const gh3shader::DynamicShadow& s) { shadow_ = s; }
    // One map for both cascades (the menus' backdrop).
    void setShadow(gfx::TextureId depth, const gfx::Mat4& lightViewProj, int size, float intensity) {
        shadow_ = gh3shader::DynamicShadow::single(depth, lightViewProj, size, intensity);
    }
    // The light housings' volumes (lightvolumetype ConeImpostor: the
    // _Cone_Impostor template on a camera-facing quad along the beam), drawn
    // after the band (additive, depth tested).
    void drawVolumes(const venue::CamPose& cam, const venue::LightShow& show);
    // The `volume` housings: GH3's _Raytrace_cone_volume over a closed
    // 20-segment cone, ray-cast against the scene's depth (a copy). An
    // empty texture: not drawn.
    // intensity3d: the volume3d cones' scale (< 0: as intensity).
    void drawRaytraced(const venue::CamPose& cam, const venue::LightShow& show, gfx::TextureId depth, float intensity = 1.0f, float intensity3d = -1.0f);
    bool hasRaytraced() const { return !rays_.empty(); }
    // gh4's 2D light volumes (lightvolumetype volume2dsoftedge / volume2d, and
    // for now volume3d): the _LightVolume2D templates (sys_lightvolume2d's
    // falloff, pattern and smoke textures) on a camera-facing trapezoid from
    // the lens to range, softened against the scene's depth (`depth`; empty:
    // no soft edge). `intensity` scales each volume's additive density (1 as
    // the songs draw them; the frontend passes less so z_soundcheck's wash
    // stays a soft haze behind the logo banner instead of saturating it).
    void drawVolumes2D(const venue::CamPose& cam, const venue::LightShow& show, gfx::TextureId depth, float intensity = 1.0f);
    // The projectortype stageonly housings: GH3's _Projector_StageOnly on the
    // quad where the beam's frustum meets the stage plane (y 0), shadowed by
    // the band's dynamic shadow map.
    void drawProjectors(const venue::CamPose& cam, const venue::LightShow& show);
    // Card 53: the stageonly projectors' shadows (docs/spec/gd07_self_shadows.md, "Card 52 (GPU-trace
    // correction)"). Each shadowed one (projectorshadow) this frame renders the casters
    // (`drawCasters`, with the light's engine constants, into the bound target) as a 256 x 256 mask
    // (480 x 480 when shadowquality > 0.75) from the housing along its beam (perspective, full cone
    // 2 atan(endradius / range), near 0.2, far 50), no depth compare: 0 under a caster, 1 elsewhere;
    // blurred H then V (taps 0 / 0.0046 / 0.296 / 0.399 at 0 / 1.2 / 3.0 / 5.0 texels). drawProjectors
    // then reads it in its pool's shadow slots: the pool's light missing where the band stands.
    // Call before draw (it binds its own targets, then the one bound before).
    // GD07_PROJ_SHADOW_LEGACY=1: none (the pools unshadowed).
    void renderProjectorMasks(const venue::CamPose& cam, double ms, const venue::LightShow& show, const std::function<void(const gh3shader::Globals&)>& drawCasters);
    // The light at `at` for lit particles (every created light, any group):
    // gh3shader::spriteLight of its light set; rgb 1 when the venue has none.
    void lightAt(const std::vector<venue::LightState>& lights, const venue::LightShow& show, const venue::Vec3& at, float rgb[3]) const;
    // A viewport texture override (CreateViewportTextureOverride: the crowd's
    // renders on the cards); an empty id removes it.
    // Moving level objects (render/particles.h nodeMotion): a node's world
    // transform change, applied as the mesh's g_World.
    void setNodeMotion(std::function<bool(uint32_t node, gfx::Mat4& delta)> f) { motion_ = std::move(f); }
    // The point of a texture under a screen point (1280 x 720): the nearest
    // small mesh using the texture under it, its texcoords there; false: none.
    bool pickTexture(uint32_t texKey, const venue::CamPose& cam, float sx, float sy, float& u, float& v) const;
    // Script visibility of nodes (hide / Unhide: the crowd's lighters): 1
    // shown, 0 hidden, -1 as created.
    void setNodeVisibility(std::function<int(uint32_t node)> f) { visible_ = std::move(f); }
    void setOverride(uint32_t texture, gfx::TextureId id);
    // Engine constants of a camera (view and projection matrices, time) as
    // GH3's shaders read them (also the band's, render/band_view.cpp).
    // `flipY`: upside down, for a render target sampled as a texture
    // (Direct3D's v runs down, OpenGL's target rows up).
    // Enhanced TAA: this frame's projection jitter in NDC (VenueStage sets it; 0 otherwise).
    static inline float jitterX = 0, jitterY = 0;
    // A lens shift in NDC x (the picture moved sideways, the camera not):
    // the Enhanced menu's backdrop (VenueStage::setLensShift; 0 otherwise).
    static inline float lensShiftX = 0;
    // drawGlow's part (ScreenFx Params::glowOwnDepth, card 37): 0 every flagged mesh over the
    // scene's depth and tag; 1 the pushback ones only (the same); 2 the others only, into
    // ScreenFx's own colour + depth, no tag test.
    static inline int glowSubset = 0;
    static void cameraGlobals(const venue::CamPose& cam, bool clipZeroToOne, double seconds, gh3shader::Globals& g,
                              gfx::Mat4* viewProj = nullptr, float aspect = 16.0f / 9.0f, bool flipY = false,
                              gfx::Mat4* viewOut = nullptr);

    struct Stats {
        size_t meshes = 0, triangles = 0, hiddenSectors = 0, hiddenMeshes = 0, missingTextures = 0, textures = 0;
        size_t drawsLastFrame = 0;
        size_t gh3Meshes = 0, fallbackMeshes = 0;  // drawn with GH3's shaders / the approximation
        size_t housings = 0;
        size_t raytraced = 0;  // `volume` beam draws (all frames)
        size_t projected = 0;  // projector pool draws (all frames)
    };
    const Stats& stats() const { return stats_; }

private:
    // `pass`: 0 the main pass, 1 the pushback pass (pass 20), 2 the bloom's material filter (pass 19).
    void drawPass(const venue::CamPose& cam, const std::vector<venue::LightState>& lights, const venue::LightShow& show, int pass);
    enum class Mode : uint8_t { Opaque, Blend, Add, Subtract, AddOne };
    struct Item {
        uint32_t first = 0, count = 0;
        gfx::TextureId diffuse, lightmap;
        Mode mode = Mode::Opaque;
        float alphaRef = 0, drawOrder = 0;
        bool twoSided = false, noDepthWrite = false;  // +0xcc & 8 (cull none), & 0x20 (no z write) [C 823DC180]
        uint32_t blendMode = 0, matFlags = 0;          // +0xd8, +0xcc (gh3shader::materialState)
        int8_t stencil = -1;      // the material's stencil reference (+0xdc; -1: none, +0xcc & 0x80) [C 823DC180]
        bool glow = false;        // +0xdc (gh4: the material's +0xac) & 0x80: also in the bloom's pass 19 [C 8242AB78]
        bool unlit = false;
        const gh3shader::Program* gh3 = nullptr;  // the template's program (null: the approximation)
        int mat = -1;             // index into mats_
        int group = 0;            // index into groups_
        int node = -1;            // the node making it visible (-1: always)
        float lodDist = 0;        // the node's lod_dist2 (0: none)
        uint32_t card = 0;        // a crowd card texture: drawn with its override only
        int housing = -1;         // a light housing's node: model space, drawn at the housing's live transform
        bool flare = false;       // the Flare template
        uint32_t shaderKey = 0;   // the material's template
        venue::Vec3 center{};
        float radius = 0;
    };
    gfx::RenderDevice* dev_ = nullptr;
    const venue::Venue* v_ = nullptr;
    struct Tex {
        gfx::TextureId id;
        uint8_t usage = 0;  // the image header's class: 0 colour, 1 normal map, 3, 4 cube [I]
        bool cube = false;
    };
    std::unordered_map<uint32_t, Tex> textures_;
    gfx::ProgramId program_;
    gfx::BufferId vb_, ib_;
    std::vector<Item> items_;
    bool hasPushback_ = false;  // any item of a `rendermethod = $pushback` node
    bool hasGodray_ = false;    // any item of a `rendermethod = $godrayonly` node
    bool hasSpotlight_ = false; // any item of a `rendermethod = $spotlightreceiver` node
    bool hasGodrayExtra_ = false;  // any item of a `rendermethod = $godray` node
    bool hasGlow_ = false;      // any item in the bloom's pass 19 (Item::glow)
    bool hasAmps_ = false;      // any node name-matched into ampNodes_ (menu amp re-draw, drawAmps)
    std::vector<uint32_t> groups_;  // light group keys (a node's lightgroup)
    // The node's further groups (lightgroup2..4, 0: none), one per groups_
    // entry: a light serves the object when it serves any of them [C 823C9FD8].
    std::vector<std::array<uint32_t, 3>> groupsMore_;
    struct Mat {
        gh3shader::MaterialConstants consts;
        gfx::TextureId tex[16];
        uint32_t texKey[16] = {};  // the material's texture keys (viewport overrides)
        uint16_t clamp = 0;  // slots whose u and v clamp (+0xea + slot bits 0, 1) [C 823DC510]
    };
    std::vector<Mat> mats_;
    std::unordered_map<uint32_t, gfx::TextureId> overrides_;
    std::vector<int> cones_;  // nodes of the ConeImpostor housings
    std::vector<int> rays_;   // nodes of the `volume` housings (raytraced)
    std::vector<int> projectors_;  // nodes of the projectortype stageonly housings
    // Card 53: the projector shadow masks.
    std::unordered_map<int, int> projShadowSize_;  // node -> its mask's size (projectorshadow on)
    bool projectorFrame(int ni, double ms, const venue::LightShow& show, venue::HousingState& h) const;
    static gfx::Mat4 projectorShadowMatrix(const venue::HousingState& h);  // world -> the mask's D3D clip
    static gfx::ProgramDesc projMaskProgramDesc();
    struct ProjMask {
        gfx::TextureId tex;
        gfx::Mat4 vp;
        int size = 256;
    };
    std::unordered_map<int, ProjMask> projMaskOf_;  // this frame's masks, by node
    struct ProjTargets {
        gfx::TargetId caster, blurH;
        std::vector<gfx::TargetId> masks;
    };
    ProjTargets projTargets_[2];  // 256, 480
    gfx::ProgramId projMaskProg_;
    gfx::BufferId projQuad_;
    bool projMaskFailed_ = false;
    std::vector<int> vol2d_;       // nodes of the 2D light volume housings (gh4)
    std::unordered_set<int> ampNodes_;  // nodes re-drawn over the volumetrics by drawAmps (menu)
    gfx::TextureId lvFalloff_, lvPattern_;  // sys_lightvolume2d's textures s0, s1
    std::unordered_map<uint32_t, gfx::TextureId> lvNodePatterns_;  // #258 r4: the nodes' own volume2dpatterntexture (zone .img)
    gfx::BufferId vol2dVb_, vol2dIb_;
    gfx::TextureId smoke_;    // the beams' smoke texture
    gfx::TextureId spotEffect_;  // card 53: the stageonly projectors' pool falloff (global_gfx.tex 0x064b9ba8)
    gfx::ProgramId vol3dProg_;  // card 50: the volume3d cones' chord program (drawRaytraced)
    static gfx::ProgramDesc vol3dProgramDesc();
    struct Flare {
        gfx::QueryId a, b;   // all pixels / depth-tested pixels of the occlusion quad
        bool issued = false;
        float scale = 1;     // the visible share, a frame late
    };
    std::unordered_map<const Item*, Flare> flares_;
    LightFlares lightFlares_;          // the screen-space flares over the light volumes' lights
    gfx::TextureId flareDepth_;        // this frame's scene depth copy (drawVolumes2D's)
    void drawLightFlares(const venue::CamPose& cam, const venue::LightShow& show);
    std::array<float, 3> flareLogColor_{};  // GD07_FLARE_LOG: the last flare's c0 (development aid)
    void drawFlare(const Item& it, gfx::DrawCall gc, const venue::Vec3& centre, const venue::CamPose& cam);
    gh3shader::DynamicShadow shadow_;
    gfx::BufferId coneVb_, coneIb_, rayVb_, rayIb_;
    uint32_t rayCount_ = 0;
    gfx::BufferId projVb_, projIb_;
    gh3shader::Programs gh3_;
    struct Prepared;
    std::unique_ptr<Prepared> prep_;  // prepare's result until initStep has built the view
    size_t zoneTextureCount_ = 0;     // the zone's and global_ad_tex's textures (the log's count)
    InitStep build(gfx::RenderDevice& dev, const venue::Venue& v, const std::vector<uint32_t>& hide, std::string& error);
    std::function<bool(uint32_t, gfx::Mat4&)> motion_;
    struct PickMesh {
        int node = -1;
        std::vector<uint32_t> textures;
        std::vector<std::array<float, 3>> pos;  // triangles (world, before the node's motion)
        std::vector<std::array<float, 2>> uv;
    };
    std::vector<PickMesh> pick_;
    std::function<int(uint32_t)> visible_;
    // Issue #258 (spec gd07_menu_intro_flare round 2): the menu's particleobject nodes a script
    // creates (not createdatstart): z_soundcheck_FrontDragons' Kill / Create {prefix} at the end of
    // Z_soundCheck_GHBoard_GH4logoMove, about +2.1 s after CONTINUE, a short warm-white burst at
    // (-26.8, 2.7, -1.2). Each node's system starts when setNodeVisibility turns it to 1; drawn
    // before the beams (drawVolumes) and, the `bloom` ones, again into the bloom's glow buffer
    // (drawGlow), so the blurred glow sits over the rays and under the UI. The menu's view only
    // (menuView_: drawAmps). GD07_INTRO_RAY_LEGACY=1: none (and drawVolumes2D ignores Kill).
    std::unique_ptr<Particles> introFx_;
    std::vector<uint32_t> introFxNodes_;
    std::unordered_map<uint32_t, int> introFxSeen_;  // each node's visibility last frame
    bool introFxPrimed_ = false, introFxFailed_ = false, introFxAttached_ = false, menuView_ = false;
    const Disc* disc_ = nullptr;
    void drawIntroFx(const venue::CamPose& cam, bool glow);
    double seconds_ = 0;
    Stats stats_;
public:
    // The song time in seconds for g_Time (set before draw).
    void setTime(double seconds) { seconds_ = seconds; }
};
