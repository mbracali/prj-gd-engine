// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "render/scene_gpu.h"

class Canvas;
class VocalPlayer;
class RbHudView;
struct TempoMap;
struct VocalTrack;
namespace scene {
class Milo;
class MiloLibrary;
class Object;
class Directory;
class Environ;
class Cam;
class Mesh;
class Mat;
class Text;
class Font;
class Group;
class EventTrigger;
}  // namespace scene
namespace gfx {
class MaterialRenderer;
class SceneCache;
class TextDrawer;
class ParticleSet;
class ParticleRenderer;
}  // namespace gfx

// Rock Band 2's vocal track (card C10), drawn from the game's own scene:
// track/vocals.milo, a VocalTrackDir (trackpanel.milo's `vocals` proxies
// it) [C data]. Its Cam.cam (parallel), track.env, the static parts in the
// directory's draw list (Background.mesh, the now bar, the pitch arrow's
// group, the brackets, the meters' inline directories band_power_vox__meter
// / streak_meter_vox_*), then what the VocalTrackDir's code builds each
// frame, here from the chart (PART VOCALS) [C data]:
//  - the tubes: quads in the scroller's frame at their pitch, materials
//    3d_tube_pitched.mat / 3d_tube_nonpitched_tube.mat / 3d_tube_spotlight.mat
//    (Overdrive) [C data: names; I: the tube's cross-section and height,
//    the Line objects pitched.line / unpitched.line are not decoded];
//  - the phrase markers: phrase_marker.mesh at each phrase's start;
//  - the pitch arrow (pitch_arrow.grp) at the singer's pitch, on the now bar;
//  - the lyrics: word.txt's Font, the current phrase's words lit as they are
//    sung (its colour from 3d_tube_pitched.mat [I]), the next phrase after;
//  - the phrase's rating: phrase_feedback.txt (AWFUL .. AWESOME).
// The pitch range is pitch_bottom.trans .. pitch_top.trans (their y in the
// scroller's frame); the scroll speed and the now bar's x from the scene
// [C data]; the range's notes (the visible phrases' lowest / highest pitch,
// at least an octave) [I]. Without the milo (no library yet) the old 2D
// stand-in is drawn.
class VocalTrackView {
public:
    struct State {
        float t = 0;            // song ms (the drawing clock)
        float voicePitch = -1;  // the detected pitch (MIDI), -1 none
        float loudness = 0;
        const char* lastRating = nullptr;  // the latest phrase rating shown
        float lastRatingMs = -1e9f;
        float screenTop = 0;    // the band's top (players' track layout)
        float scale = 1;        // 1 full width
        // The scene's sources (the song's milo library and GPU cache): the
        // view loads vocals.milo from them on its first draw.
        scene::MiloLibrary* milos = nullptr;
        gfx::SceneCache* cache = nullptr;
        bool overdriveActive = false;
        float overdrive = 0;  // the vocalist's meter 0..1
        int gemTracks = 0;    // the instruments' tracks beside the vocals (the panel's configuration)
        // Card C42: the track's play_intro (play_intro.trig: intro.tnm swings
        // vocals.grp in, track_flash_all_on.mnm) [C data]; before it the
        // track is retracted, not drawn (the original shows no HUD during
        // the band intro) [captures b4]. Unset: out.
        float introAtMs = -1e30f;
        bool danger = false;  // the vocalist in danger (indv_player_warning.trig: vocal_warning.mnm)
        // Card C48: the panel's labels' layout (player_intro's "Player N",
        // player_feedback's percentage box), the song's tempo (the triggers'
        // beat rates), the player's name, and the tambourine section's hit
        // share (player_feedback's solo percentage) 0..100, -1 outside one.
        RbHudView* hud = nullptr;
        const TempoMap* tempo = nullptr;
        std::string playerName = "Player 4";
        float labelAtMs = -1e30f;  // the panel's intro (the band's labels pop with it)
        int tambourinePercent = -1;
        bool singing = false;  // the pitch is on the target (the tube's hit glow)
        // Card C6, the Beatles' harmonies: the vocal parts drawn (parts[0]
        // the lead, then harmony 1 and 2). partCount 0: `track` alone.
        const VocalTrack* parts[3] = {nullptr, nullptr, nullptr};
        int partCount = 0;
    };
    VocalTrackView();
    ~VocalTrackView();
    void draw(Canvas& c, const VocalTrack& track, const VocalPlayer& judge, const State& s);
    int notesDrawn() const { return notesDrawn_; }  // the walk's counter
    int lyricsDrawn() const { return lyricsDrawn_; }
    // Drops the GPU buffers and the scene (before the song's library and
    // GPU cache go).
    void release();
    bool sceneLoaded() const { return milo_ != nullptr; }

private:
    void draw2d(Canvas& c, const VocalTrack& track, const VocalPlayer& judge, const State& s);
    bool load(scene::MiloLibrary& lib);
    void drawScene(Canvas& c, const VocalTrack& track, const VocalPlayer& judge, const State& s);
    void drawMember(gfx::MaterialRenderer& mr, const scene::Object* o, const scene::Directory* dir, int depth);
    float drawText(gfx::MaterialRenderer& mr, const void* key, const scene::Text& t, const std::string& str, const scene::Xfm& world,
                  const float* tint);
    void setEnv(gfx::MaterialRenderer& mr);
    const scene::Object* obj(const std::string& name) const;
    // A track_configuration / vocals_configuration Object's (objects,
    // visibles, xfms) arrays [C data: track_paneldir.dta save_objects].
    struct ConfigEntry {
        std::string object;
        bool visible = true;
        std::array<float, 9> xfm{};  // pos xyz, rot xyz (degrees), scale xyz
    };
    static std::vector<ConfigEntry> readConfig(const scene::Object& o);
    static scene::Xfm configXfm(const ConfigEntry& e);
    void applyConfig(const scene::Directory& dir, const std::string& name);
    void placePanel(const State& s);
    void drawTubes(gfx::MaterialRenderer& mr, const VocalTrack& track, const State& s);
    void drawMarkers(gfx::MaterialRenderer& mr, const VocalTrack& track, const State& s);
    void drawLyrics(gfx::MaterialRenderer& mr, const VocalTrack& track, const VocalPlayer& judge, const State& s);
    void drawTambourine(gfx::MaterialRenderer& mr, const VocalTrack& track, const VocalPlayer& judge, const State& s);
    // Card C6: the Beatles' VocalTrackDir (track/vocals.milo of TBRB): its
    // tube_style (tubes_default: per part back / front / phoneme mats and a
    // colour), font_style (font_agenda_semibold: lead / harmony word and
    // phoneme Texts), lyric rows (lyrics.grp / lyrics_harmony.grp, shown by
    // num_lyric_lines.anim frame 1 or 2), track_left / track_right.trans
    // [C data]. GD09_BEATLESVOX_LEGACY=1: the RB2 path.
    bool beatles_ = false;
    float linesFrame_ = -1;
    struct TubeStyle {
        const scene::Mat* back = nullptr;
        const scene::Mat* front = nullptr;
        const scene::Mat* phoneme = nullptr;
        std::array<float, 4> color{1, 1, 1, 1};
    };
    std::array<TubeStyle, 3> tubeStyle_;
    float tubeSize_ = 0.07f;
    const scene::Text* leadText_ = nullptr;
    const scene::Text* leadPhonemeText_ = nullptr;
    const scene::Text* harmText_ = nullptr;
    const scene::Text* harmPhonemeText_ = nullptr;
    void loadBeatles();
    void drawTubesB(gfx::MaterialRenderer& mr, const State& s);
    void drawLyricsB(gfx::MaterialRenderer& mr, const State& s);
    void drawLyricRow(gfx::MaterialRenderer& mr, const State& s, const std::vector<std::pair<const VocalTrack*, int>>& src, const scene::Text* word,
                      const scene::Text* talky);
    // Card C48: the VocalTrackDir's EventTriggers and anims (TransAnim,
    // MatAnim, PropAnim through RbHudView::applyPropAnimTo), as RbHudView
    // plays the panel's: tasks run each frame on pose_.
    struct Task {
        const scene::Object* anim = nullptr;
        float from = 0, to = 0, scale = 1, t0 = 0;
        int type = 0;  // 0 range, 1 loop, 2 a hide later
        int rate = 0;
    };
    std::vector<Task> tasks_;
    std::map<const scene::Object*, float> animFrame_;
    std::map<const scene::Object*, std::string> texts_;  // the labels' / texts' strings
    std::map<const scene::Object*, std::array<float, 3>> labelColors_;
    const TempoMap* tempo_ = nullptr;
    RbHudView* hud_ = nullptr;
    float lastMs_ = -1e30f;
    bool trigger(const scene::Directory* d, const std::string& name, float nowMs);
    void trigger(const scene::EventTrigger& t, float nowMs);
    void animate(const scene::Object* anim, float from, float to, int type, float scale, float startMs, int rate = 0);
    void setFrame(const scene::Object* anim, float frame);
    void runTasks(float nowMs);
    scene::Directory* sub(const std::string& name) const;  // a nested directory of the VocalTrackDir
    void drive(const VocalTrack& track, const VocalPlayer& judge, const State& s);
    void drawLabel(gfx::MaterialRenderer& mr, const scene::Object& o);
    bool introShown_ = false, introHidden_ = false, soloSeen_ = false;
    // Card C49: the singing effects' states (scoring.trig / scoring_stop.trig,
    // spotlight_start / _stop, deploy / stop_deploy) and the Overdrive phrase
    // whose result was shown.
    int scoringSeen_ = -1, spotSeen_ = -1, deploySeen_ = -1, spotPhrase_ = -1;
    float pitchErr_ = 1e9f;
    float tubeWidth_ = -1;  // pitched.line's width, read on first use  // the singer's pitch minus the target (semitones), 1e9 none
    void driveSinging(const VocalTrack& track, const VocalPlayer& judge, const State& s);
    // Card C49: the pitch arrow's trail, pitched_effect.grp's systems
    // (pitch_fuse*.part) driven by Pitch_fuse.anim and pitch_fuse_colors.anim.
    std::unique_ptr<gfx::ParticleSet> fuse_;
    std::unique_ptr<gfx::ParticleRenderer> fusePr_;
    float fuseFrame_ = -1;
    void drawFuse(gfx::MaterialRenderer& mr, const State& s);
    void applyParticleAnim(const scene::Object* anim, float frame);
    float feedbackSeenMs_ = -1e30f;
    // The left edge's fade (card C48): the lane drawn into its own target
    // then onto the picture through an alpha ramp by x.
    gfx::TargetId fadeT0_, fadeT1_;
    gfx::RenderDevice* fadeDev_ = nullptr;
    int fadeW_ = 0, fadeH_ = 0;
    bool fadeFlipV_ = true;  // the target texture stored bottom-up
    // The ramp: alpha 0 at x0, 1 at x1 (1280 x 720 pixels) [captures b4: the
    // top rail over a dark venue, song 25 / 30 / 45 / 66: 6 % at x 25, 55 % at
    // 75, 95 % at 115, full from ~125; 20 .. 125 drew 3 - 5 % under it].
    // Card C49: re-measured with the rail's whole cross-section (rows 29 ..
    // 37 over the rows above and below) on b4 song 25 / 30 / 45 / 70 against
    // ours drawn the same way: the original's ramp runs ~(x - 29) / 101 and
    // 16 .. 120 drew ~(x - 17) / 104, 12 px early; GD09_VOXFADE_X=x0,x1 overrides.
    float fadeX0_ = 28, fadeX1_ = 130;
    // Card C42: the panel's anims the view plays (intro.tnm, the flash, the
    // warning): the frame each was set to, and the warning's state.
    float introFrame_ = -1;
    int warningSeen_ = -1;
    float warningAtMs_ = -1e30f;
    int tambSeen_ = -1;
    float pitchZ(float p) const {
        return pitchLoY_ + (pitchHiY_ - pitchLoY_) * std::clamp((p - rangeLo_) / std::max(1.0f, rangeHi_ - rangeLo_), 0.0f, 1.0f);
    }
    float rangeLo_ = 55, rangeHi_ = 67, pitchNow_ = -1;
    float xOf(float ms, float now) const { return nowX_ + (ms - now) * unitsPerMs_; }

    int notesDrawn_ = 0, lyricsDrawn_ = 0;
    scene::MiloLibrary* lib_ = nullptr;
    gfx::SceneCache* cache_ = nullptr;
    bool tried_ = false;
    scene::Milo* milo_ = nullptr;
    scene::Milo* panel_ = nullptr;           // track/trackpanel.milo
    const scene::Directory* vox_ = nullptr;  // its inline `vocals` VocalTrackDir
    const scene::Object* panelCam_ = nullptr;
    std::string panelConfig_;
    scene::Xfm panelBase_;                // the panel's configuration applied
    const scene::Cam* cam_ = nullptr;
    const scene::Environ* env_ = nullptr;
    gfx::ScenePose pose_;
    gfx::Camera camera_;
    int viewW_ = 1280, viewH_ = 720;
    bool frameSet_ = false;
    // The layout in the scroller's frame [C data: the scene's transforms].
    float nowX_ = 0, pitchLoY_ = 0, pitchHiY_ = 10, tubeZ_ = 0, unitsPerMs_ = 0.01f, leftX_ = -50, rightX_ = 50;
    std::unique_ptr<gfx::DynamicMesh> tubeMesh_;
    std::unique_ptr<gfx::TextDrawer> textDrawer_;
    std::vector<float> verts_;
    std::vector<uint16_t> indices_;
};
