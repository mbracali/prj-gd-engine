// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "render/camera.h"
#include "render/device.h"
#include "render/scene_gpu.h"

class BandView;
class World;
namespace scene {
class Object;
class Spotlight;
class Flare;
class Mat;
class Mesh;
struct Xfm;
}

namespace gfx {

// A SpotlightDrawer's parameters (rev 4, Load RB 0x82299660 into the
// drawer's +0x28 block) [C]: total (+0x28), base_intensity (+0x3c),
// smoke_intensity (+0x40), an unnamed f32 (+0x44: 250 in every venue, the
// volume passes' gFogRange.y), color (+0x2c); then a texture and the proxy
// (the stage fog / smoke group, +0x5c). False when the record is not rev 4.
struct DrawerParams {
    float total = 1, base = 1, smoke = 1, range = 250;
    std::array<float, 4> color{1, 1, 1, 1};
    std::string proxy;
};
bool readDrawerParams(const std::vector<unsigned char>& rec, DrawerParams& out);

// What a lighting preset left on a spotlight (the venue's World::SpotState).
struct SpotOverride {
    float intensity = 0;
    std::array<float, 4> color{};
    std::array<float, 4> rotation{};
    std::string target, subpart;
    bool flare = false;
};

// C59: where a SpotlightView's spotlights come from. The venue (World: its
// every spotlight, the presets' states, the venue's targets and drawer
// states) or a UI panel (render/ui_view.h: the spotlights its draw list
// reached this frame, showing and in view, its pose, its objects; no
// presets). docs/spec/gd09_render_misc.md D.3.
class SpotSource {
public:
    virtual ~SpotSource() = default;
    virtual const ScenePose& pose() const = 0;
    // This frame's spotlights and RndFlares.
    virtual void spotlights(std::vector<const scene::Spotlight*>& out) const = 0;
    virtual void flares(std::vector<const scene::Flare*>& out) const = 0;
    // A Mat / Mesh / Spotlight by name where the object's own directory has none.
    virtual const scene::Mat* findMat(const std::string& name) const = 0;
    virtual const scene::Mesh* findMesh(const std::string& name) const = 0;
    virtual const scene::Spotlight* findSpotlight(const std::string& name) const = 0;
    virtual bool spotState(const scene::Spotlight*, SpotOverride&) const { return false; }
    // A target's world transform (its subpart's, when it has one).
    virtual bool targetXfm(const std::string& name, const std::string& subpart, scene::Xfm& out) const = 0;
    // The drawer's total / base / smoke as presets left them; false: the record's.
    virtual bool drawerState(const scene::Object*, float&, float&, float&) const { return false; }
};

// GH2's Spotlights and RndFlares (docs/venues.md "Spotlights"), drawn after
// the venue's draw list. Spotlight::DrawShowing (0x822328E8) queues a lit
// spotlight (intensity x colour > 0, showing) into the SpotlightDrawer
// (0x822312C8; the DX drawer, ctor 0x8225F778, draws the queue in
// 0x82260B40: beams 0x822601D0, then the rest). No SpotlightDrawer object
// is on the disc, so its defaults hold (0x8222F7B0). Per spotlight, with
// the preset's state (World::spots: intensity, colour, rotation, target,
// flare) over the object's own:
//
// - the light can (light_can mesh at the spotlight, light_can_offset along
//   the beam), lit by the lighting directory's Environ;
// - the floor spot (spot_material): a disc of radius spot_scale where the
//   beam meets the floor plane z = spot_height [I];
// - the beam (beam.material; every beam on the disc is a sheet, is_cone 0):
//   a camera-facing strip from `offset` to `offset + length` along the beam
//   (the light's -z [I: from the presets' rotations]), top_radius at the
//   light, bottom_radius at the end, its sides fading over
//   top_side_border .. bottom_side_border of the width and its end over
//   bottom_border of the length [I: the borders' meaning from their names],
//   tilted by angle_offset (degrees), colour x intensity x brighten, added;
// - the lens (lens_material, lens_size at lens_offset), brighter as the
//   beam faces the camera [I];
// - the flare (flare_material; RndFlare draw 0x8220D6A8 for both the
//   spotlight's flare and RndFlare objects): a screen-space square of
//   size x the picture's width (lerped from size.x to size.y as it faces
//   the camera), faded by distance over range (full at range.x, gone at
//   range.y; equal values: no fade), and by its visibility: when tested
//   (a spotlight's stored visibility_test byte is 0; RndFlares always),
//   the scene's depth at the flare decides, and the flare steps 1/steps
//   of the way towards visible or hidden each frame. The test samples the
//   HDR buffer's depth (render/post_fx.h) on the GPU into a small
//   ping-pong texture, which the flare pass reads (no readback).
class SpotlightView {
public:
    SpotlightView(World& world, SceneCache& cache);
    // C59: a UI panel's (or any other source's) spotlights.
    SpotlightView(SceneCache& cache, std::unique_ptr<SpotSource> source);
    ~SpotlightView();
    SpotlightView(const SpotlightView&) = delete;
    SpotlightView& operator=(const SpotlightView&) = delete;

    // Draws into the bound target (`hdr`: the post-process's HDR buffer,
    // whose depth the flares test; `worldTarget` / `worldDepth` from
    // PostFx, empty without post-processing).
    void draw(MaterialRenderer& mr, const Camera& camera, int viewW, int viewH, bool hdr, TargetId worldTarget, TextureId worldDepth);

    // The band's characters, for target_shadow's shadows.
    void setBandView(BandView* v) { bandView_ = v; }
    int shadowsDrawn() const { return shadowsDrawn_; }
    int shadowsTotal() const { return shadowsTotal_; }  // since the venue's load

    int beamsDrawn() const { return beams_; }
    // Audit 3 rules 4 §1.3: a UI panel's spotlights draw no beam volumes or
    // beam sheets (the selected drawer is not the panel's in the normal flow).
    void setNoBeams(bool v) { noBeams_ = v; }

    // Rock Band's beams (NgSpotlightDrawer, GD09-093, D91): the venue's
    // SpotlightDrawer and its proxy; VenueView draws the proxy into the
    // density map between beginDensity and endDensity (0x822A9E58: through
    // the drawer's camera, a copy of the shot's, into a quarter-size
    // texture), then draw() runs the volume passes (0x822ABC28) into the
    // half-size beam buffer and fog() hands PostFx the composite's inputs
    // (0x822A8E78 / 0x822AB5B8). Off without post-processing or with
    // GD09_BEAMS_LEGACY=1 (GH2's beam sheets, the port before).
    void setDrawer(const scene::Object* drawer, const scene::Object* proxy);
    const scene::Object* drawerProxy() const { return proxy_; }
    bool rbBeams() const;
    bool beginDensity(int viewW, int viewH);
    void endDensity(TargetId worldTarget, int viewW, int viewH);
    struct Fog {
        bool on = false;
        TextureId beams, density;
        float c82x = 0, c82y = 0, c91x = 0;  // gFogDensity.xy, gFogRange.x
    };
    const Fog& fog() const { return fog_; }
    int rbBeamsDrawn() const { return rbBeamsDrawn_; }
    // GD09_BEAM_PROBE=1: each frame's beam buffer and density map read back:
    // the pixels the composite adds at least 1/255 to (-1: not measured).
    long long beamPixels() const { return beamPixels_; }
    int flaresDrawn() const { return flares_; }
    int spotsDrawn() const { return spots_; }

    // The programs this draws with (--shadertest).
    static std::vector<ProgramDesc> allPrograms();

private:
    bool noBeams_ = false;
    BandView* bandView_ = nullptr;
    int shadowsDrawn_ = 0, shadowsTotal_ = 0;
    std::unordered_map<const scene::Spotlight*, Vec3> damped_;  // damping_constant's eased aim
    uint64_t lastDrawNs_ = 0;
    struct Flare {
        Vec3 pos;
        float size = 0.1f;   // fraction of the picture's width
        float rgba[4] = {1, 1, 1, 1};
        TextureId tex;
        bool test = false;
        int steps = 1;
        int slot = 0;        // its texel in the visibility texture
    };
    void drawFlares(const Camera& camera, int viewW, int viewH, bool hdr, TargetId worldTarget, TextureId worldDepth);
    void drawBeams(const Camera& camera, int viewW, int viewH, bool hdr, TargetId worldTarget, TextureId worldDepth);
    static constexpr float kBeamGain = 1.0f;  // FogPixel's 1024 x 0.2 on the 360's fixed-point buffer: effective gain [I]
    int slotOf(const void* key);
    struct RbBeam {
        Vec3 pos, dir;
        Vec3 ex{1, 0, 0};  // gd09 C19: the light's local x (the beam mesh's first face centre)
        float length = 0, rTop = 0, rBottom = 0;
        float color[3] = {0, 0, 0};  // gFogColor: colour x intensity x 8 x brighten
        TextureId xsection;
    };
    void drawRbBeams(const Camera& camera, int viewW, int viewH, TextureId worldDepth);
    void probeBeams();
    const scene::Object* drawer_ = nullptr;
    const scene::Object* proxy_ = nullptr;
    DrawerParams drawerParams_;
    std::vector<RbBeam> rbList_;
    ProgramId rbBeamProgram_;
    ProgramId coneBeamProgram_, beamBlurProgram_;  // gd09 C18: the cone variant and the beam buffer's 5-tap blur
    TargetId rbBeamTarget_, densityTarget_;
    TargetId rbBlurTarget_;  // gd09 C18: the blur's partner buffer
    void drawConeBeams(const Camera& camera, int viewW, int viewH, TextureId worldDepth, TextureId density);
    void blurBeamBuffer();
    int rbW_ = 0, rbH_ = 0, densW_ = 0, densH_ = 0;
    BufferId rbVb_;
    size_t rbVbSize_ = 0;
    TextureId white_;
    TextureId black_;  // gd09 C16: black8x8_keep.bmp, the density map without a proxy
    Fog fog_;
    int rbBeamsDrawn_ = 0;
    bool densityDrawn_ = false;
    long long beamPixels_ = -1;

    void init();
    World* world_ = nullptr;  // the venue's (band shadows); none for a panel
    std::unique_ptr<SpotSource> src_;
    SceneCache& cache_;
    RenderDevice& device_;
    DynamicMesh mesh_;
    std::vector<Flare> flareList_;
    std::unordered_map<const void*, int> slots_;
    ProgramId visProgram_, flareProgram_, beamProgram_, beamCompProgram_;
    TargetId beamTarget_;
    int beamW_ = 0, beamH_ = 0;
    std::vector<float> beamPx_;  // this frame's beam sheets, 12 floats a vertex (beamLayout)
    size_t beamVbSize_ = 0;
    TargetId vis_[2];
    int visCurrent_ = 0;
    bool visCleared_ = false;
    BufferId triangle_, flareVb_, beamVb_;
    size_t flareVbSize_ = 0;
    int beams_ = 0, flares_ = 0, spots_ = 0;
};

}  // namespace gfx
