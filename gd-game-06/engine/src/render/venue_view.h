// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "data/venue.h"
#include "render/device.h"
#include "render/gh3_shader.h"
#include "render/venue_camera.h"
#include "render/venue_lights.h"

class Disc;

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
    void shutdown();
    // Draws into the bound target and viewport (depth tested; the caller's
    // frame cleared depth). `lights`: LightShow::evaluate's values.
    void draw(const venue::CamPose& cam, const std::vector<venue::LightState>& lights, const venue::LightShow& show);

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
    void drawRaytraced(const venue::CamPose& cam, const venue::LightShow& show, gfx::TextureId depth);
    bool hasRaytraced() const { return !rays_.empty(); }
    // The projectortype stageonly housings' light pools: GH3's
    // _Projector_StageOnly on the quad where the beam's frustum meets the
    // pools' plane (1 cm over the stage floor), shadowed by the band's
    // dynamic shadow map.
    void drawProjectors(const venue::CamPose& cam, const venue::LightShow& show);
    // A viewport texture override (CreateViewportTextureOverride: the crowd's
    // renders on the cards); an empty id removes it.
    // Moving level objects (render/particles.h nodeMotion): a node's world
    // transform change, applied as the mesh's g_World.
    void setNodeMotion(std::function<bool(uint32_t node, gfx::Mat4& delta)> f) { motion_ = std::move(f); }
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
    static void cameraGlobals(const venue::CamPose& cam, bool clipZeroToOne, double seconds, gh3shader::Globals& g,
                              gfx::Mat4* viewProj = nullptr, float aspect = 16.0f / 9.0f, bool flipY = false,
                              gfx::Mat4* viewOut = nullptr);

    struct Stats {
        size_t meshes = 0, triangles = 0, hiddenSectors = 0, hiddenMeshes = 0, missingTextures = 0, textures = 0;
        size_t drawsLastFrame = 0;
        size_t gh3Meshes = 0, fallbackMeshes = 0;  // drawn with GH3's shaders / the approximation
        size_t housings = 0;
        size_t bloomMeshes = 0;  // meshes whose material writes stencil 1 (simple_bloom's materialfilter reads them)
        size_t raytraced = 0;  // `volume` beam draws (all frames)
        size_t projected = 0;  // projector pool draws (all frames)
    };
    const Stats& stats() const { return stats_; }

private:
    enum class Mode : uint8_t { Opaque, Blend, Add, Subtract, AddOne };
    struct Item {
        uint32_t first = 0, count = 0;
        gfx::TextureId diffuse, lightmap;
        Mode mode = Mode::Opaque;
        float alphaRef = 0, drawOrder = 0;
        bool twoSided = false, noDepthWrite = false;  // +0xcc & 8 (cull none), & 0x20 (no z write) [C 823DC180]
        uint32_t blendMode = 0, matFlags = 0;          // +0xd8, +0xcc (gh3shader::materialState)
        int8_t stencil = -1;      // the material's stencil reference (+0xdc; -1: none, +0xcc & 0x80) [C 823DC180]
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
        bool meshLog = false;     // GD06_MESHLOG's mesh (development aid)
        uint32_t sector = 0;      // its sector's name (GD06_BLOOMLOG, development aid)
        venue::Vec3 center{};
        venue::Vec3 sphereCenter{};  // the mesh's bounding sphere (scene data), placed
        float radius = 0;            // its radius (the technique rule's view depth)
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
    std::vector<uint32_t> groups_;  // light group keys
    struct Mat {
        gh3shader::MaterialConstants consts;
        gfx::TextureId tex[16];
        uint16_t clamp = 0;  // slots whose u and v clamp (+0xea + slot bits 0, 1) [C 823DC510]
    };
    std::vector<Mat> mats_;
    std::unordered_map<uint32_t, gfx::TextureId> overrides_;
    std::vector<int> cones_;  // nodes of the ConeImpostor housings
    std::vector<int> rays_;   // nodes of the `volume` housings (raytraced)
    std::vector<int> projectors_;  // nodes of the projectortype stageonly housings
    gfx::TextureId smoke_;    // the beams' smoke texture
    struct Flare {
        gfx::QueryId a, b;   // all pixels / depth-tested pixels of the occlusion quad
        bool issued = false;
        float scale = 1;     // the visible share, a frame late
    };
    std::unordered_map<const Item*, Flare> flares_;
    void drawFlare(const Item& it, gfx::DrawCall gc, const venue::Vec3& centre, const venue::CamPose& cam);
    gh3shader::DynamicShadow shadow_;
    gfx::BufferId coneVb_, coneIb_, rayVb_, rayIb_;
    uint32_t rayCount_ = 0;
    gfx::BufferId projVb_, projIb_;
    float poolY_ = 0.01f;  // the pools' plane: the last $stage node's first sub-mesh sphere centre y + 1 cm (research r9 Q3)
    gh3shader::Programs gh3_;
    std::function<bool(uint32_t, gfx::Mat4&)> motion_;
    std::function<int(uint32_t)> visible_;
    double seconds_ = 0;
    Stats stats_;
public:
    // The song time in seconds for g_Time (set before draw).
    void setTime(double seconds) { seconds_ = seconds; }
};
