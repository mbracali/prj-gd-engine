// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "render/camera.h"
#include "render/enhanced_lights.h"
#include "render/particles.h"
#include "render/scene_gpu.h"
#include "render/spotlight_view.h"

class World;
class CrowdView;
class BandView;
namespace scene {
class ScreenMask;
class BandLabel;
class TexRenderer;
class Tex;
class Mat;
}
namespace gfx {
class Renderer;
}

// Draws a venue (game/world.h) the way GH2's RndDir::DrawShowing does
// [I: GH2's draw list, from later Harmonix code: the directory's drawables
// and its sub-directories', less those a Group draws, sorted by draw_order,
// each Group drawing its members in order with its Environ selected while it
// draws]: meshes with their Mats (MatAnim / pose state, next passes, skinned
// ones from their bones, MeshAnim vertices), particle systems (render/
// particles.h, run on the world clock), proxy directories at their
// transforms, and the Environs' ambient, lights and fog as EnvAnim /
// LightAnim / the lighting preset leave them (ScenePose). Spotlight beams,
// flares, the crowd and the band are the next phases'.
//
// The camera is a CamShot keyframe (the director picks them in the next
// phase): its transform (the shot's parent ignored for now), field of view
// (y, radians), near and far.
class VenueView {
public:
    VenueView(World& world, gfx::SceneCache& cache);
    ~VenueView();

    // The camera from `shot`'s keyframe `k`.
    void setShot(const scene::CamShot* shot, size_t k = 0);
    const scene::CamShot* shot() const { return shot_; }
    void setCamera(const gfx::Camera& c) { camera_ = c; }
    // The walks' crowd probe (GD09-071): draw() then draws only the
    // audience (the WorldCrowds in the draw list's order), nothing else.
    void setOnlyCrowd(bool on) { onlyCrowd_ = on; }
    const gfx::Camera& camera() const { return camera_; }

    // Runs the particle systems to the world clock (call once a frame, after
    // World::update).
    void update();
    // Draws into the bound target: `viewW` x `viewH` pixels (the camera's
    // aspect follows it); `hdr` when drawing into the post-process's HDR
    // buffer (render/post_fx.h).
    void draw(gfx::Renderer& r, int viewW, int viewH, bool hdr);
    // RB2's CamShot postproc_overrides (video_0N: overlay01.mask, the
    // multiply vignette, and overlay_film_grain.mask, the subtracted dust):
    // drawn over the post-processed picture, under the track and HUD.
    void drawPostOverrides(gfx::Renderer& r, const scene::CamShot* shot);
    // RB2's venue text (BandLabels: the song intro's name cards), drawn at
    // their place in the list by the app's UI styles (gfx::UiView::
    // drawVenueLabel): the label, its world transform, `hdr`. Unset: not drawn.
    using LabelDrawer = std::function<void(gfx::MaterialRenderer&, const scene::BandLabel&, const scene::Xfm&, bool)>;
    void setLabelDrawer(LabelDrawer d) { labelDrawer_ = std::move(d); }
    // gd09 (spec 2.4): which of the world's top-level directories draw now
    // (the current venue / minivenue / scene); unset: all of them.
    using PartFilter = std::function<bool(const scene::Directory*)>;
    void setPartFilter(PartFilter f) { partFilter_ = std::move(f); }
    int labelsDrawn() const { return labels_; }

    int meshesDrawn() const { return meshes_; }
    // The spotlights, flares and their beams (render/spotlight_view.h), drawn after the list.
    const gfx::SpotlightView& spotlights() const { return *spotlights_; }
    int particlesDrawn() const { return particles_; }
    size_t roots() const { return roots_.size(); }
    // SpotlightDrawer proxies found in the venue and how many of them are
    // still in the draw list (RB: none, GD09-069).
    int spotlightDrawerProxies() const { return sdProxies_; }
    int spotlightDrawerProxiesListed() const { return sdProxiesListed_; }
    // The walks' particle probe: the systems of the milos whose path contains
    // `part` (e.g. "sparks_fountain_blue_win"): particles started since the
    // load, alive now, drawn in the last frame.
    struct PartProbe {
        long long started = 0;
        int alive = 0, drawn = 0, systems = 0;
    };
    PartProbe particleProbe(const std::string& part) const;
    const CrowdView& crowdView() const { return *crowdView_; }
    BandView& bandView() { return *bandView_; }
    // The venue's TexRenderers that draw a band member into a texture
    // (RB2's video_03: rendered_screen_rect.rndtex, the member on the
    // screens): renders of a member last frame and that texture's lit
    // pixels (alpha or colour over 8 of 255), for the walks' checks.
    int texRenderers() const { return int(texRenders_.size()); }
    int texRenderMembers() const { return texRenderMembers_; }
    int texRenderPixels() const { return texRenderPixels_; }
    // Samples (one each 30 frames) whose texture had over 1% of its pixels lit.
    int texRenderLitSamples() const { return texRenderLitSamples_; }
    // The Enhanced Options' venue extras (render/enhanced_lights.h): the
    // settings, and the band members' feet this frame (set before draw).
    using EnhancedLook = gfx::EnhancedLights::Settings;
    void setEnhancedLook(const EnhancedLook& look) { look_ = look; }
    void setBandFeet(std::vector<gfx::Vec3> feet) { feet_ = std::move(feet); }
    void setTimeSec(float t) { timeSec_ = t; }
    const gfx::EnhancedLights* enhancedLights() const { return lights_.get(); }

private:
    struct Root {
        const scene::Object* object;
        const scene::Environ* env;  // the directory's environ
    };
    void build();
    // RndTexRenderer::DrawShowing for the venue's own TexRenderers (not the
    // characters' skins: render/char_skin.h): `draw` (a PropAnim may set
    // it: World::texRendererDraw) through `cam` into the output texture;
    // the materials naming that texture sample the target.
    void drawTexRenderers(gfx::MaterialRenderer& mr);
    struct TexRender {
        const scene::TexRenderer* renderer = nullptr;
        const scene::Tex* out = nullptr;
        gfx::TargetId id;
        int w = 0, h = 0;
        std::vector<const scene::Mat*> mats;  // the materials sampling `out`
        // r67 A3: a rig (not a band member) rendered through its own camera
        // (ownCam; camBase: the proxy DirObj whose transform carries it).
        const scene::Object* drawn = nullptr;
        const scene::Cam* ownCam = nullptr;
        const scene::Object* camBase = nullptr;
    };
    std::unordered_set<const scene::Object*> texOnly_;  // r67 A1
    bool inTexPass_ = false;
    std::vector<TexRender> texRenders_;
    // C32: the venue's Movies (RndMovie: an .xbv, DXT1 frames, into a Tex
    // the materials name; RB2's video venues: countdown.mov, the timecode on
    // the leader's colour bars; verse_chorus_transition.mov / transitionA..D
    // .mov, the section flashes), each frame its anim's frame.
    struct VenueMovie {
        const scene::Object* movie = nullptr;
        std::vector<std::unique_ptr<scene::Tex>> frames;
        std::vector<const scene::Mat*> mats;
    };
    std::vector<VenueMovie> movies_;
    void buildMovies();
    void applyMovies();
    int texRenderMembers_ = 0, texRenderPixels_ = 0, texRenderLitSamples_ = 0;
    uint64_t texRenderFrames_ = 0;
    void drawObject(gfx::MaterialRenderer& mr, const scene::Object* o, const scene::Environ* env, const scene::Xfm* base, int depth);
    void drawMesh(gfx::MaterialRenderer& mr, const scene::Mesh& m, const scene::Xfm* base);
    void drawScreenMask(gfx::MaterialRenderer& mr, const scene::ScreenMask& m);
    void drawScreenMaskPass(gfx::MaterialRenderer& mr, const scene::ScreenMask& m, const scene::Mat* mat);
    // Objects some shot lists in its postproc_overrides (drawn after the post, not in the list).
    std::set<const scene::Object*> postListed_;
    void selectEnv(gfx::MaterialRenderer& mr, const scene::Environ* env, const float* at = nullptr);
    scene::Xfm worldOf(const scene::Object* o, const scene::Xfm* base) const;

    World& world_;
    gfx::SceneCache& cache_;
    gfx::Camera camera_;
    const scene::CamShot* shot_ = nullptr;
    std::vector<Root> roots_;
    PartFilter partFilter_;
    int sdProxies_ = 0, sdProxiesListed_ = 0;
    // A proxy's milo: its own draw list (drawn at the proxy's transform).
    std::unordered_map<const scene::Object*, std::vector<Root>> proxyRoots_;
    gfx::ParticleSet particleSet_;
    std::unordered_map<const scene::ParticleSys*, size_t> systemIndex_;
    std::vector<std::string> systemMilo_;  // per system: its milo's path
    std::vector<int> systemDrawn_;         // per system: particles drawn in the last frame
    std::unique_ptr<gfx::ParticleRenderer> particleRenderer_;
    std::unique_ptr<gfx::DynamicMesh> dynamic_;
    std::unique_ptr<gfx::DynamicMesh> maskMesh_;  // the venue's ScreenMasks (RB2's music-video venues)
    std::unique_ptr<gfx::SpotlightView> spotlights_;
    std::unique_ptr<CrowdView> crowdView_;
    std::unique_ptr<BandView> bandView_;
    std::unique_ptr<gfx::EnhancedLights> lights_;
    EnhancedLook look_;
    std::vector<gfx::Vec3> feet_;
    float timeSec_ = 0;
    bool filling_ = false;  // drawing the band with More Lights' fill
    bool onlyCrowd_ = false;
    const scene::Environ* currentEnv_ = nullptr;
    bool envSet_ = false;
    bool currentAtSet_ = false;  // selected at a position (fake spots)
    std::array<float, 3> currentAt_{};
    bool hdr_ = false;
    int viewW_ = 1280, viewH_ = 720;
    int meshes_ = 0, particles_ = 0;
    int labels_ = 0;
    LabelDrawer labelDrawer_;
    int rootLogFrame_ = 0;  // GD09_ROOTLOG (C14 debug)
    const scene::Environ* lastBandEnv_ = nullptr;  // C14: the environ the last band member drew with
};

// Where a band slot stands before the band exists (M9): guitarist0 /
// guitarist1 / singer / keyboard / bassist / drummer -> the venue's
// waypoint with that slot's start flag (kStartGuitarist0 1, kStartGuitarist1Mp
// 2, kStartSinger 4, kStartKeyboardist 8, kStartBassist 16, kStartDrummer 32,
// kStartGuitarist0Mp 512; macros.dta [C data]), as {waypoint_find} places
// them (chars set_singleplayer: guitarist0 start_at); other objects: their
// world transform. False when nothing is found.
bool venueObjectXfm(const World& world, const std::string& name, bool multiplayer, scene::Xfm& out, const std::string& subpart = "");

// A CamShot keyframe as a static camera (the director's full rules are the
// next phase's, PLAN.md section 3): the keyframe transform under its parent
// (translation only unless use_parent_rotation) and its path TransAnim at
// `frame`; with targets, turned to look at their mean (a bone subpart aims
// 40 units above the slot) [I: no screen offset, no filter, no shake].
gfx::Camera shotCamera(const World& world, const scene::CamShot& shot, size_t keyframe, float frame = 0);

// gd09 --view world/<v>/gen/<v>.milo_xbox (or --view <venue>): the venue
// viewer. The chain loads as in the game, the world starts (start,
// single_player, intro_start) and its clock runs at 120 beats a minute.
// Left / Right: the previous / next camera shot (Up / Down its keyframes);
// P: the next lighting preset; 1-5: hit_p0_fret1..5; K kick_drum, B
// bass_hit, E venue_effect, G excitement_great, O excitement_okay, X
// excitement_bad. GD09_VIEW_CAM=<n> starts at shot n, GD09_VIEW_SHOT=<name>
// at that shot, GD09_VIEW_CATEGORY=<category> at its first shot;
// GD09_VIEW_PRESET=<name>|none the first lighting preset (default
// INTRO's); GD09_VIEW_TIME=<s> runs the clock that far first;
// GD09_SCREENSHOT=<file.bmp> saves a frame and quits.
int runVenueView(const std::string& dataPath, const std::string& venueOrMilo);
// True when `path` names a venue (a venue name or a world milo).
bool isVenuePath(const std::string& path);
