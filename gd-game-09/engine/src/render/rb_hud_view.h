// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "render/rb_track_view.h"
#include "render/scene_gpu.h"
#include "scene/ui_styles.h"

class GameData;
class TempoMap;
namespace scene {
class Milo;
class MiloLibrary;
class Object;
class Directory;
class Environ;
class EventTrigger;
class Text;
class Font;
}  // namespace scene
namespace gfx {
class Renderer;
class MaterialRenderer;
class SceneCache;
class TextDrawer;
struct TextLayout;
}  // namespace gfx

// Rock Band's in-song HUD (GD09-058), drawn from the game's own track
// panel: ui/track_panel.dta's coop_track_panel is track/trackpanel.milo, a
// TrackPanelDir whose draw_order.grp holds, besides the gem tracks
// (RbTrackView), the HUD's inline RndDirs [C data]:
//   star_power_0N   band_power_meter.milo: a track's Overdrive meter
//   streak_meter_0N streak_meter.milo: the multiplier dial (multiplier.txt,
//                   the wipe filling toward the next multiplier)
//   scoreboard      the band's score (score.txt) and stars
//   crowd_meter     BandCrowdMeterDir: the band (rock) meter, an icon per
//                   instrument
//   star_meter_multiplier  the band's Overdrive multiplier (not shown with
//                   one participant)
//   player_feedback_0N  solo percentage / rating pop-ups, bass super streak
//   failed_feedback_0N  FAILED / SAVED
//   ending_bonus    the Big Rock Ending
// Their places per player count are the panel's track_configuration objects
// (1_player_wide, 2_player_wide, 3_player_wide, vocal_only_wide: objects,
// visibles, xfms; track_paneldir.dta update) [C data], seen through the
// panel's Cam.cam (track_paneldir.dta reset: at the origin in widescreen)
// [C data]. Each element is driven as its RndDir type's script does
// (track/gen/<type>.dta: the triggers, the frames, the texts) from the
// players' state, which the TrackPanel's poll sends (RB 0x82803750 [C]:
// each scoreboard's set_score / set_num_stars from the band, the panel's
// set_multiplier); the per-track senders are not traced [I].
class RbHudView {
public:
    // One gem track's player.
    struct Track {
        std::string part;  // guitar, bass, drum
        std::string name;  // the player's name (player_intro, player_feedback)
        float introAtMs = -1e30f;  // the track's play_intro (gem_track.dta)
        float labelAtMs = -1e30f;  // card C42: its player_intro's intro when not the track's (a band's: the panel's)
        int streak = 0;
        int streakMultiplier = 1;  // the streak's own (1..4, bass 6)
        int totalMultiplier = 1;   // with the band's Overdrive multiplier
        int maxMultiplier = 4;
        float energy = 0;          // Overdrive 0..1
        bool deploying = false;
        float rating = 0.5f;       // the player's crowd rating 0..1
        bool failed = false;
        bool soloActive = false;
        int soloPercent = 0;
        // Audit 3 D1: the last solo's result (scoring.dta award token,
        // bonus points; soloResults counts the solos ended).
        int soloResults = 0;
        std::string soloToken;
        int soloPoints = 0;
    };
    struct State {
        std::vector<Track> tracks;  // in the panel's gem track order
        bool vocals = false;
        float vocalRating = 0.5f;  // C45: the vocalist's crowd meter icon
        bool vocalFailed = false;
        int bandScore = 0;
        float stars = 0;
        float crowd = 0.5f;         // the band's rating 0..1
        int excitement = 2;         // 0..4 (kExcitementPeak 4)
        int bandMultiplier = 1;
        int participants = 1;
        bool won = false, lost = false;
        bool coda = false;
        int codaScore = 0;
        int codaResult = 0;  // audit 3 A5: 1 banked, -1 blown, 0 pending
        // Card C48: the Unison bonus (ending_bonus's unison_start / _succeed /
        // _end.trig): the unison phrase in play (its start tick, -1 none),
        // its result (0 pending, 1 every gem player completed it, -1 one
        // broke it) and the gem players' parts (the icons).
        int unisonId = -1;
        int unisonResult = 0;
        std::vector<std::string> unisonParts;
        // The song's tempo: the triggers' anims at k1_fpb / k480_fpb count
        // beats (render/anim_rate.h); none: 120 beats a minute.
        const TempoMap* tempo = nullptr;
        // C30 (GAP-022): mtv_overlay, the song's title card (track/mtv_overlay.dta
        // setup_text: song_mgr song_name / song_artist, master.anim or
        // cover.anim by is_master; intro_end plays fade.anim when the mode's
        // show_mtv_overlay) [C data].
        std::string songName, songArtist;
        bool songMaster = true;
        bool mtvOverlay = true;
        bool paused = false;  // C15: the game paused (pause_screen up)
    };
    // An element's box on the 1280 x 720 picture: from the milo data
    // (its shown meshes through the panel camera).
    struct Box {
        std::string name;
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        bool valid = false;
        // An element's own meshes (strict: the pixels must match), or one
        // of its nested directories ("crowd_meter/guitar": an instrument's
        // arrow, a scoreboard star), whose textures leave clear edges, so
        // only its pixels inside the box are checked.
        bool strict = true;
        // The element's glows (additive meshes: the Overdrive meter's
        // player_meter_sun*.mesh while be_ready.trig's sunburst plays) with
        // its meshes: a glow's texture fades to nothing towards its quad's
        // edges, so its pixels may reach this far but need not
        // (GD09-087). The strict box above leaves them out.
        float ox0 = 0, oy0 = 0, ox1 = 0, oy1 = 0;
    };

    RbHudView();
    ~RbHudView();
    // Throws std::runtime_error.
    void load(const GameData& data, scene::MiloLibrary& library);
    bool loaded() const { return panel_ != nullptr; }
    // A new song: the panel's reset (reset_all.trig, every element's reset).
    // `introAtMs`: when the panel's intro (on_extend: intro.trig) plays.
    // `tempo`: the new song's (the reset runs the panel's reset anims at
    // their beat rates; the view keeps no pointer into an older song, whose
    // chart a retry frees: GD09-086).
    void reset(float introAtMs, const TempoMap* tempo);
    float introAt() const { return introAtMs_; }
    // Draws the HUD over the picture (its own camera; depth cleared).
    void draw(gfx::Renderer& r, gfx::SceneCache& cache, const State& state, float nowMs);
    // Draws only element `name` without its nested directories, or only
    // the nested "element/sub" (the walks' pixel probe), state unchanged.
    void drawOnly(gfx::Renderer& r, gfx::SceneCache& cache, const std::string& name);
    // The elements a solo / band player sees now and their boxes from data.
    std::vector<Box> expectedBoxes() const;
    const std::string& configuration() const { return config_; }
    // Where each gem track draws in the current configuration (x, y, w, h
    // of the picture): the one-player track's picture scaled and moved so
    // its now bar sits on that track's Overdrive meter (star_power_0N's
    // place in the configuration) [I: RB draws the tracks through one
    // camera with x_offset / side_angle; the TrackDir's camera code is not
    // read]. Empty with one track.
    const std::vector<std::array<float, 4>>& trackRects() const { return trackRects_; }
    // The one-player configuration's track camera and speed (1_player_wide:
    // pitch, fov, y_pos, z_pos, fade_start, fade_length; the panel's
    // view_time_easy / _expert), the type's defaults for what it leaves out
    // [C data: track_paneldir.dta]. The band's tracks are this picture moved
    // onto their meters (trackRects).
    // Card C42: `tracks` gem tracks read N_player_wide's own camera and
    // side-by-side fields (3_player_wide: pitch -40, fov 19, y -129.7,
    // z 29.7, fade 89.9 + 92, x_offset 24, side_angle 9) [C data].
    RbTrackView::Config trackConfig(int tracks = 1) const;
    // The last draw's directories (the elements and their nested ones) and
    // the pairs in them drawn out of draw order (render/draw_order.h): the
    // walks' check, 0 as RB's RndDir draws (GD09-070).
    int drawOrderInversions() const { return orderInversions_; }
    int drawOrderDirs() const { return orderDirs_; }
    // What the elements show (the walks compare these with the players).
    struct Shown {
        std::string score, multiplier;  // score.txt, streak_meter_01's multiplier.txt ("" hidden)
        float energyFrame = -1, crowdFrame = -1, wipeFrame = -1;
    };
    Shown shown(int track = 0) const;

private:
    struct Elem {
        std::string name;
        const scene::Object* owner = nullptr;  // the panel's RndDir object
        scene::Directory* dir = nullptr;       // its inline directory
    };
    const TempoMap* tempo_ = nullptr;  // the song's, for the beat rates
    bool countOrder_ = false;
    int orderInversions_ = 0, orderDirs_ = 0;
    struct Task {
        const scene::Object* anim = nullptr;
        float from = 0, to = 0, scale = 1;
        float t0 = 0;
        int type = 0;  // 0 range, 1 loop, 2 a hide later
        int rate = 0;  // the entry's RndAnimatable rate (render/anim_rate.h)
    };
    const scene::Object* panelObj(const std::string& name) const;
    scene::Directory* subdir(const std::string& name) const;
    const scene::Object* in(const std::string& elem, const std::string& name) const;
    void applyConfiguration(const std::string& name);
    bool trigger(const scene::Directory* d, const std::string& name, float nowMs);
    void trigger(const scene::EventTrigger& t, float nowMs);
    void animate(const scene::Object* anim, float from, float to, int type, float scale, float startMs, int rate = 0);
    void setFrame(const scene::Object* anim, float frame);
    bool applyPropAnim(const scene::Object& anim, float frame);

public:
    // Card C48: a PropAnim's keys at `frame` onto `pose` (a Mat's colour,
    // alpha, diffuse_tex, tex_xfm; an object's showing, position, scale,
    // rotation; a label's color_normal into `labelColors`, an Environ's
    // fade_max into `envFade`); `panelObj` finds a directory's holder.
    static bool applyPropAnimTo(const scene::Object& anim, float frame, gfx::ScenePose& pose, std::map<const scene::Object*, std::array<float, 3>>* labelColors,
                                std::map<const scene::Environ*, float>* envFade, const std::function<const scene::Object*(const std::string&)>& panelObj);
    // Card C48: a BandLabel laid out as drawLabel does (its type's template
    // font, size, fit), for another view to draw (VocalTrackView's nested
    // player_intro / player_feedback): false without a font.
    struct LabelLayout {
        const scene::Font* font = nullptr;
        std::shared_ptr<gfx::TextLayout> layout;
        scene::Xfm fit;  // the fit scale, before the label's world
        std::array<float, 3> rgb{1, 1, 1};
    };
    bool layoutLabel(const scene::Object& label, const std::string& text, LabelLayout& out);

private:
    void runTasks(float nowMs);
    void setText(const std::string& elem, const std::string& text, const std::string& value);
    void drive(const State& s, float nowMs);
    void setEnv(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Environ* env);
    void drawElem(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Object* o);
    void drawDir(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Directory& d, const scene::Environ* env, int depth);
    void drawObject(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Object* o, const scene::Environ* env, int depth);
    void begin(gfx::Renderer& r, gfx::SceneCache& cache);
    void setCamera();

    scene::Milo* panel_ = nullptr;
    const scene::Object* cam_ = nullptr;
    std::string config_;
    std::vector<std::string> configured_;  // the objects the configuration placed
    gfx::ScenePose pose_;
    gfx::Camera camera_;
    const scene::Environ* currentEnv_ = nullptr;
    bool frameSet_ = false;
    int viewW_ = 1280, viewH_ = 720;
    std::vector<Task> tasks_;
    std::map<const scene::Object*, float> animFrame_;
    std::map<const scene::Object*, std::string> texts_;  // set_text overrides
    std::map<const scene::Object*, std::array<float, 3>> labelColors_;  // PropAnim color_normal (card C16)
    // C30: an Environ's fade_max keyed by a PropAnim (mtv_overlay's
    // fade.anim: ui.env.fade_max 0 -> 1 -> 0; scoreboard's gold_stars.anim
    // 0 -> 1), the alpha the labels drawn in that environ take [C data: the
    // keys; I: fade_max as the labels' alpha, from the original's title
    // card ramping in and out over those frames].
    std::map<const scene::Environ*, float> envFade_;
    bool mtvPlayed_ = false;
    std::unique_ptr<gfx::TextDrawer> textDrawer_;
    // The crowd meter icons' particles (card C22: crowd_meter_icon's
    // star_power.part, deploy.trig's sparkler while the player's Overdrive
    // runs): their running copies, by definition.
    gfx::ParticleSet hudParts_;
    std::map<const scene::ParticleSys*, gfx::ParticleSystem*> hudSys_;
    std::unique_ptr<gfx::ParticleRenderer> hudParticles_;
    gfx::SceneCache* cache_ = nullptr;
    std::vector<std::string> hiddenElems_;  // not drawn here (the tracks, vocals ...)
    float lastMs_ = -1e30f, introAtMs_ = -1e30f;
    bool introPlayed_ = false;
    bool pausedNow_ = false;  // C15: State::paused of the frame drawn
    // What each element was last sent (its script's own fields).
    struct TrackSeen {
        int mult = 1, total = 0;
        int state = -1;  // 0 none (filling), 1 ready, 2 deploying
        float energy = -1;
        bool failed = false, solo = false, intro = false, introHidden = false;
        int soloResults = 0, soloPercent = -1;
        bool deploying = false, iconFailed = false;  // crowd_meter's icon deploy / stop_deploy, state sent
        int iconState = 0;  // 0 normal, 1 failing, 2 failed (card C16)
    };
    std::array<TrackSeen, 3> seen_{};
    int crowdDeployed_ = 0;  // crowd_meter.dta [deployed]: the members deploying
    // C45: the vocalist's icon state; the crowd icons' keyed x (the row spread).
    int vocalIconState_ = -1;
    int unisonSeen_ = -1, unisonResultSeen_ = 0;  // card C48
    int unisonPendingId_ = -1;                     // card C49: the start one beat late
    float unisonDueMs_ = -1e30f, unisonResultDueMs_ = -1e30f;
    std::map<const scene::Object*, std::array<float, 3>> unisonIconX_;
    // Card C49: fitted to the original (b4 song 33.0: the box 180 px wide
    // centred at (640, 232), the icons 48 px apart at y ~268); at C48's
    // (0, 20, 2.17) the banner (drawn since C49) was 320 px wide.
    // Second pass: box 550..732 x 217..245 against 550..732 x 220..248 and the
    // icons at x 592 / 640 / 690, y 268 against 595 / 645 / 697, 272 (33 px a unit).
    float kUnisonIconStep = 1.48f, kUnisonIconDx = -0.15f;
    static constexpr float kUnisonPos[3] = {0, 35.6f, 3.95f};
    std::map<const scene::Object*, float> iconBaseX_;
    static constexpr float kIconStep = 1.18f;  // 35 px (step 1.0 measured 30 px)
    int fxCrowdTriggers_ = 0;  // crowd meter deploy / state triggers fired (the walks)

public:
    int crowdMeterTriggers() const { return fxCrowdTriggers_; }

private:
    std::string scoreShown_;
    int bandMultShown_ = 0;
    bool wonSeen_ = false, lostSeen_ = false, codaSeen_ = false;
    int codaResultSeen_ = 0;
    std::vector<std::string> endHidden_;  // audit 3 B1 / C: hidden at the song's end
    int excitementSeen_ = -1;
    int starsSeen_ = -1;
    // scoreboard.dta's [current_star], [sweep_pct], [gold] (card C16).
    int currentStar_ = 0;
    float sweepPct_ = 0;
    bool gold_ = false;
    std::vector<const scene::Object*> starList() const;
    scene::Directory* starDir(const scene::Object* star) const;
    std::vector<std::array<float, 4>> trackRects_;
    std::array<float, 3> refMeter_{640, 653, 516};  // 1_player_wide's meter: centre x, y, width (px)
    bool meterBox(int index, float& cx, float& cy, float& w) const;
    // BandLabels: their type's template text (ui/ui_objects.dta) and the locale.
    const GameData* data_ = nullptr;
    scene::MiloLibrary* lib_ = nullptr;
    scene::UiStyles styles_;
    scene::Locale locale_;
    std::map<std::string, scene::Milo*> resources_;
    std::array<std::string, 3> introSet_{};
    // Each text's quads as last laid out (world space), for expectedBoxes.
    std::map<const scene::Object*, std::vector<std::array<float, 3>>> textQuads_;
    void keepQuads(const scene::Object* o, const gfx::TextLayout& layout, const scene::Xfm& world);
    void drawLabel(gfx::MaterialRenderer& mr, gfx::SceneCache& cache, const scene::Object& o, const scene::Environ* env);
    std::string onlyElem_, onlySub_;  // drawOnly
    bool suppress_ = false;
};
