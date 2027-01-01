// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Rock Band 2's main menu panel (MainPanel, ui/main/main.dta's main_panel
// over ui/main/gen/main.milo_xbox).
//
// What the disc's data gives [C data]:
// - main.milo's PanelDir draws through quickplay.cam; the milo holds one
//   CamShot per main item (camshot_quickplay.shot, camshot_tour.shot,
//   camshot_training.shot, camshot_options.shot, camshot_extras.shot,
//   camshot_store.shot), each in a group <item>_in.grp with that item's
//   Griffin_<item>.anim, motd_<item>.anim and tiger_eyebrows_<item>.anim;
//   cameras.grp holds the six <item>_in.grp.
// - the sub-menus are groups <item>_submenu*.grp holding a sub-panel's
//   group (main_quickplay_panel.grp: solo.btn band_coop.btn score_duel.btn
//   tug_of_war.btn); the sub-panels draw from main_panel's milo
//   (MAIN_SUBSCREEN_PANEL_HANDLER: set_loaded_dir_shared).
// - main.dta calls main_panel push_focus / pop_focus / is_focused_component
//   / is_playing_anim / anim_frames_left (MAIN_SCREEN_HANDLERS).
//
// What is inferred [I] (the original's MainPanel code is not read):
// - the main item of a button by its name (quickplay.btn -> quickplay,
//   tutorial.btn -> training, community.btn -> extras ...): the milo's
//   button labels are QUICKPLAY, TOUR, TRAINING, OPTIONS, EXTRAS, MUSIC STORE;
// - focusing a main item plays its <item>_in.grp from 0 to its end at 30
//   frames a second, and the panel's camera is that group's CamShot at the
//   group's frame (CameraDirector::evaluate); before any focus, the first;
// - push_focus / pop_focus keep a stack of the main focus (the item stays
//   framed while its sub-menu is open);
// - a sub-panel's group shows while that sub-panel is up (entered), so a
//   sub-menu shows only once it is opened; the main buttons it covers
//   (all but the opened one) hide meanwhile.
#include "ui/rb_meta.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "data/dta.h"
#include "data/game_data.h"
#include "game/camera_director.h"
#include "render/ui_view.h"
#include "scene/milo.h"
#include "scene/ui_objects.h"
#include "scene/world_objects.h"
#include "script/tasks.h"
#include "ui/ui_manager.h"
#include "ui/natives.h"
#include "ui/ui_objects.h"

namespace ui {

std::string rbSongVenue(UiManager& ui, const std::string& id);  // rb2_song_select.cpp (C4)
std::string rbSongRecorded(UiManager& ui, const std::string& id);  // rb2_song_select.cpp (C13)

namespace {

constexpr float kFps = 30.0f;  // RB's k30_fps_ui menus [I: the groups' rate]
// C27: the <item>_in.grp camera move plays faster than that in the
// original: the logo is off the screen 0.25..0.28 s after the press and the
// old items gone by ~0.24 s (main_options_back, a at 3900 ms; at 30 frames
// a second ours took 0.88 s) [I: measured; the MainPanel code is not read]:
// 48 frames a second matches those within a frame. GD09_MAINCAM_RATE_LEGACY=1: 30.
float camFps() {
    static const float f = SDL_getenv("GD09_MAINCAM_RATE_LEGACY") ? kFps : 1.6f * kFps;
    return f;
}

// The main item a main_panel button frames [I: by name, see above].
std::string itemOf(const std::string& button) {
    static const std::pair<const char*, const char*> kItems[] = {{"quickplay.btn", "quickplay"}, {"tour.btn", "tour"},
                                                                 {"tutorial.btn", "training"},   {"options.btn", "options"},
                                                                 {"community.btn", "extras"},    {"store.btn", "store"}};
    for (const auto& [b, i] : kItems)
        if (button == b) return i;
    return {};
}

class ViewShotScene : public ShotScene {
public:
    explicit ViewShotScene(const gfx::UiView& v) : v_(v) {}
    bool targetPoint(const scene::CamTarget& t, std::array<float, 3>& out) const override {
        scene::Xfm x;
        if (!parentXfm(t, x)) return false;
        out = x.pos;
        return true;
    }
    bool parentXfm(const scene::CamTarget& t, scene::Xfm& out) const override { return !t.object.empty() && v_.worldXfm(t.object, out); }
    const scene::TransAnim* path(const std::string& name) const override { return dynamic_cast<const scene::TransAnim*>(v_.find(name)); }

private:
    const gfx::UiView& v_;
};

class MainPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;

    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "push_focus") return stack_.push_back(focus), foldStartMs_ = -1, foldPanel_ = nullptr, r = Value::integer(0), true;
        if (msg == "pop_focus") {
            if (!stack_.empty()) stack_.pop_back();
            if (stack_.empty()) {  // C35 (GAP-010): Back from the sub-menu (foldBars)
                foldStartMs_ = ui.nowMs();
                PanelObj* fp = ui.focusPanel();
                foldPanel_ = fp && fp != this && fp->sharedOwner == this ? fp : nullptr;
            }
            return r = Value::integer(0), true;
        }
        if (msg == "is_focused_component") {
            std::string n;
            if (!args.empty()) {
                const Value v = in.evalValue(args[0]);
                n = v.type == Value::Type::Object && v.object ? v.object->name() : v.str();
            }
            // The sub-panels share this PanelDir, which has one focused
            // component: the UI's focus panel's when it is one of them [I].
            PanelObj* fp = ui.focusPanel();
            const std::string& f = fp && fp->sharedOwner == this && fp->up ? fp->focus : focus;
            return r = Value::integer(!n.empty() && n == f ? 1 : 0), true;
        }
        if (msg == "is_playing_anim") return r = Value::integer(framesLeft() > 0 ? 1 : 0), true;
        if (msg == "anim_frames_left") return r = Value::real(framesLeft()), true;
        return PanelObj::handleNative(in, msg, args, r);
    }

    void enter() override {
        PanelObj::enter();
        // C15: main_panel's (reset_focus TRUE) puts the focus back on
        // QUICKPLAY whenever it enters again; coming back (Back from a
        // sub-menu's screens: training_menu_screen > tutorials > back) the
        // item left keeps it, the one framed by push_focus first [I: the
        // original's main menu keeps the item; the MainPanel code is not read].
        const std::string keep = !stack_.empty() ? stack_.front() : ui.transitionBack() ? lastItem_ : std::string();
        if (!keep.empty() && !itemOf(keep).empty() && keep != focus && component(keep)) {
            focus = keep;
            applyStates();
        }
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: main_panel enters, focus '%s'", focus.c_str());
        item_.clear();
        updateItem(true);
    }

    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        updateItem(false);
        stepBack();
    }

    void draw() override {
        if (!view || !showing) return;
        updateItem(false);
        stepBack();
        // The sub-panels drawn from this milo: their group shows while they are up.
        PanelObj* fp = ui.focusPanel();
        bool subFocus = false, subUp = false;
        for (ScriptObject* o : ui.madeObjects())
            if (auto* p = dynamic_cast<PanelObj*>(o); p && p != this && p->sharedOwner == this) {
                // C27: a sub-panel leaving (its screen fading out through the
                // fx panel: SOLO QUICKPLAY -> the song list) stays drawn until
                // the switch, as the original's (its bars under the flash).
                // C35 (GAP-010): Back - the sub-menu left stays drawn while its bars
                // fold away (foldBars); the focus is the opened header's at once.
                static const bool foldLegacy = SDL_getenv("GD09_BACKFOLD_LEGACY") != nullptr;
                const bool folding = !foldLegacy && p == foldPanel_ && foldStartMs_ >= 0 && stack_.empty() &&
                                     ui.nowMs() - foldStartMs_ < kFoldDelayMs + kFoldMs + 40;
                const bool up = p->up || ui.exitingEarly(p) || folding;
                const bool folded = folding && foldBars(*p);
                view->setShowing(p->name() + ".grp", up && !folded);
                subFocus = subFocus || (p == fp && up && !folding);
                subUp = subUp || (up && !folded);
                if (!folding) unfold(*p);
            }
        // An open sub-menu's bars stand over the main items below its own:
        // those main buttons hide while it is up, the opened item stays [I].
        const std::string opened = stack_.empty() ? std::string() : stack_.front();
        // C27: the main items stay while the camera pushes in and go as the
        // bars unfold over them (the original: still under the header ~0.35 s
        // after the press, gone by ~0.6 s) [I: measured].
        bool covered = subUp;
        if (subUp && !SDL_getenv("GD09_UNFOLD_LEGACY")) {
            covered = false;
            for (const auto& [sp, t0] : unfoldStart_) covered = covered || ui.nowMs() - t0 >= kUnfoldDelayMs + kUnfoldStaggerMs;
            if (unfoldStart_.empty()) covered = true;  // a sub-panel leaving (exitingEarly): as it was
        }
        if (const auto* g = view->find(name() + ".grp") ? view->find(name() + ".grp")->as<scene::Group>() : nullptr)
            for (const std::string& b : g->objects)
                // C29: the item just closed (Back: pop_focus empties the
                // stack a frame before its sub-panel leaves) stays: its
                // header vanished for one frame.
                if (view->find(b) && view->find(b)->as<scene::BandButton>()) view->setShowing(b, !covered || b == opened || (opened.empty() && b == lastItem_));
        // The focus the view shows (BandHighlight, the buttons' focus
        // colour): the UI's focus panel's, a sub-panel's when it holds it.
        // C29 (GAP-007): main.milo's BandHighlight stays on the opened main
        // item while a sub-menu holds the focus (the original: the grey bar
        // around the QUICKPLAY header, its end piece at the word's end); it
        // followed the sub-menu's focus (SOLO QUICKPLAY), 22 px lower, its
        // end piece at that word's end. GD09_MAINHL_LEGACY=1: as before.
        static const bool hlLegacy = SDL_getenv("GD09_MAINHL_LEGACY") != nullptr;
        view->setHighlightFocus(subFocus && !hlLegacy ? (opened.empty() ? focus : opened) : std::string());
        if (subFocus) {
            fp->applyStates();
        } else {
            applyStates();
        }
        // The camera: the focused item's CamShot at its group's frame.
        const std::string shot = item_.empty() ? std::string() : "camshot_" + item_ + ".shot";
        const auto* cs = shot.empty() ? nullptr : dynamic_cast<const scene::CamShot*>(view->find(shot));
        if (cs && !cs->keyframes.empty() && !SDL_getenv("GD09_MAINCAM_LEGACY")) {
            const ViewShotScene scene(*view);
            view->setCameraOverride(CameraDirector::evaluate(scene, *cs, view->frame(group())));
        } else {
            view->clearCameraOverride();
        }
        view->setUiFocus(fp == this || subFocus);
        ui.drawView(*view);
    }

private:
    // C27: a sub-menu's bars unfold one after another as it opens: each
    // BandButton's type enter_anim (button_submenu.milo's enter_anim.tnm,
    // 0..34.5: the bar turns down from upside down, overshoots, settles)
    // [C data]; when each starts and how fast it plays are measured from the
    // original (main_options_back, a at 3900 ms: the first bar shows at
    // +462 ms and is whole by +562, the second shows at +562 and is whole
    // by +661: ~0.1 s apart) [I: measured, the original's BandButton enter
    // is not read]. GD09_UNFOLD_LEGACY=1: none, as before.
    // C29 (GAP-011): measured again against main_to_quickplay_to_list (a at
    // 915 ms, +110 ms input latency): the original's rows turn orange at
    // +471 / +561 / +650..728 / ~+750; ours with a 350 ms delay at +602 /
    // +697 / +802 (the delay counts from the sub-panel's first frame up,
    // ~130 ms after the press here).
    static constexpr double kUnfoldDelayMs = 220, kUnfoldStaggerMs = 100, kUnfoldMs = 400;
    std::map<const PanelObj*, double> unfoldStart_;
    void unfold(PanelObj& p) {
        static const bool legacy = SDL_getenv("GD09_UNFOLD_LEGACY") != nullptr;
        const auto* g = view->find(p.name() + ".grp") ? view->find(p.name() + ".grp")->as<scene::Group>() : nullptr;
        if (legacy || !g) return;
        std::vector<std::pair<float, std::string>> bars;  // (height on the screen, button), top first
        for (const std::string& n : g->objects)
            if (const scene::Object* o = view->find(n); o && o->as<scene::BandButton>() && view->enterAnimEnd(*o) > 0) {
                scene::Xfm x;
                bars.push_back({view->worldXfm(n, x) ? -x.pos[2] : 0.0f, n});
            }
        if (bars.empty()) return;
        if (!p.up) {
            unfoldStart_.erase(&p);
            for (const auto& b : bars) view->setEnterFrame(b.second, -1);  // C35: also after a fold
            return;
        }
        const double now = ui.nowMs();
        const double start = unfoldStart_.emplace(&p, now).first->second;
        std::sort(bars.begin(), bars.end());
        for (size_t k = 0; k < bars.size(); ++k) {
            const scene::Object* o = view->find(bars[k].second);
            const float end = view->enterAnimEnd(*o);
            const double t = (now - start - kUnfoldDelayMs - double(k) * kUnfoldStaggerMs) / kUnfoldMs;
            if (t >= 1) {
                view->setEnterFrame(bars[k].second, -1);
                continue;
            }
            view->setEnterFrame(bars[k].second, float(std::clamp(t, 0.0, 1.0)) * end);
        }
    }
    // C35 (GAP-010): Back from a sub-menu. The original (main_options_back, b
    // at 9547 ms, first reaction +131 ms): the header bar and word turn
    // yellow at once (the main focus back on the opened item), the bars
    // under it fold up into the header from ~+263 to ~+333 ms (each turned
    // back about its bone, squeezed to a line), then the main column shows
    // (~+382). Ours: the bars folded with their enter_anim played backwards
    // from kFoldDelayMs after pop_focus over kFoldMs, then hidden (from half its length: kFoldFrom); the
    // header's highlight is the main panel's from pop_focus [I: measured;
    // the original's BandButton exit is not read]. GD09_BACKFOLD_LEGACY=1: as before.
    static constexpr double kFoldDelayMs = 130, kFoldMs = 110;
    // The fold plays enter_anim back from this share of its length (its later part is the
    // overshoot settling, which barely moves) [I].
    static constexpr float kFoldFrom = 0.3f;
    double foldStartMs_ = -1;
    const PanelObj* foldPanel_ = nullptr;  // the sub-panel up at Back
    // Sets the bars' fold; true once they are folded away.
    bool foldBars(PanelObj& p) {
        const auto* g = view->find(p.name() + ".grp") ? view->find(p.name() + ".grp")->as<scene::Group>() : nullptr;
        if (!g) return false;
        const double t = (ui.nowMs() - foldStartMs_ - kFoldDelayMs) / kFoldMs;
        for (const std::string& n : g->objects)
            if (const scene::Object* o = view->find(n); o && o->as<scene::BandButton>() && view->enterAnimEnd(*o) > 0) {
                if (t <= 0) view->setEnterFrame(n, -1);
                else view->setEnterFrame(n, float(1.0 - std::clamp(t, 0.0, 1.0)) * kFoldFrom * view->enterAnimEnd(*o));
            }
        unfoldStart_.erase(&p);
        return t >= 1;
    }
    // C29 (GAP-010): Back from a sub-menu (pop_focus). Played backwards at
    // the forward rate, <item>_in.grp's camera first held still ~0.4 s
    // (camshot_<item>.shot's last blend, 25 frames with ease 5, barely moves
    // at its end) and the tiger was back at ~+0.55 s; the original's camera
    // moves at once (main_options_back, b at 9547 ms: the OPTIONS header
    // leaves its place from +222 ms and is gone by +305, the tiger is back
    // by +455). The back move mirrors the forward one in time: after t it
    // has covered the share of the way back that the forward move covers
    // after t (the camera's distance along the shot), the group's other
    // anims (griffin, tiger brows) at the same frame [I: measured; the
    // original's MainPanel is not read]. GD09_MAINBACK_LEGACY=1: as before.
    struct Back {
        bool active = false;
        double startMs = 0;
        float from = 0;
        std::vector<float> share;  // the camera's share of the way at frame k / 4
    } back_;
    bool startBack() {
        const auto* cs = dynamic_cast<const scene::CamShot*>(view->find("camshot_" + item_ + ".shot"));
        const float end = view->endFrame(group());
        const float from = view->frame(group());
        if (!cs || cs->keyframes.empty() || end <= 0 || from <= 0) return false;
        const ViewShotScene sc(*view);
        const gfx::Vec3 p0 = CameraDirector::evaluate(sc, *cs, 0).position();
        const gfx::Vec3 p1 = CameraDirector::evaluate(sc, *cs, end).position();
        const float total = std::sqrt((p1.x - p0.x) * (p1.x - p0.x) + (p1.y - p0.y) * (p1.y - p0.y) + (p1.z - p0.z) * (p1.z - p0.z));
        if (total < 1e-3f) return false;
        back_.share.clear();
        float best = 0;
        for (int k = 0; k <= int(end * 4); ++k) {
            const gfx::Vec3 p = CameraDirector::evaluate(sc, *cs, float(k) / 4).position();
            const float d = std::sqrt((p.x - p0.x) * (p.x - p0.x) + (p.y - p0.y) * (p.y - p0.y) + (p.z - p0.z) * (p.z - p0.z)) / total;
            best = std::max(best, std::min(d, 1.0f));  // kept monotonic
            back_.share.push_back(best);
        }
        back_.active = true, back_.startMs = ui.nowMs(), back_.from = from;
        stepBack();
        return true;
    }
    float shareAt(float frame) const {
        const float x = std::clamp(frame * 4, 0.0f, float(back_.share.size() - 1));
        const size_t i = size_t(x);
        const float f = x - float(i);
        return i + 1 < back_.share.size() ? back_.share[i] * (1 - f) + back_.share[i + 1] * f : back_.share.back();
    }
    void stepBack() {
        if (!back_.active || !view) return;
        // 0.92: the tiger back ~40 ms earlier than the original's otherwise.
        const float elapsed = float((ui.nowMs() - back_.startMs) / 1000.0) * camFps() * 0.92f;
        const float end = float(back_.share.size() - 1) / 4;
        // Where the camera stands: from's share, less the forward share after `elapsed`.
        const float want = shareAt(back_.from) * (1 - shareAt(elapsed));
        float frame = 0;
        if (elapsed < end && want > 0) {
            size_t i = 0;
            while (i + 1 < back_.share.size() && back_.share[i + 1] < want) ++i;
            const float a = back_.share[i], b = i + 1 < back_.share.size() ? back_.share[i + 1] : a;
            frame = (float(i) + (b > a ? (want - a) / (b - a) : 0)) / 4;
        } else {
            back_.active = false;
        }
        ui.animate(this, group(), frame, frame, 0, kTaskUISeconds);
    }
    std::string group() const { return item_ + "_in.grp"; }
    // main.dta's BUTTON_DOWN_MSG swallows presses while 15 or more frames of
    // the camera move are left. C15: the move now lasts (camshot_<item>.shot,
    // 32 frames; the Griffin / motd / tiger PropAnims 25..35), which would
    // drop a second press within ~0.7 s; the port keeps every press, as
    // before C15 when the groups ended at frame 0 [I: owner's navigation].
    float framesLeft() const { return 0; }
    // The main item now framed: the bottom of the focus stack, else the
    // focus. C17: camshot_<item>.shot's first keyframe is the main menu's
    // view (the tiger and the logo, as the reference capture of the main
    // menu) and its last the item's sub-menu (the griffin over the bars, as
    // the quickplay menu's capture): on the main menu the camera stands at
    // the group's frame 0; opening the item's sub-menu (push_focus) plays
    // <item>_in.grp to its end, and Back (pop_focus) plays it back to 0
    // [I: the group's name, "in", and the two captures; the MainPanel code
    // is not read].
    void updateItem(bool snap) {
        if (!view) return;
        const std::string at = stack_.empty() ? focus : stack_.front();
        const std::string want = itemOf(at);
        if (!want.empty()) lastItem_ = at;
        if (want.empty()) return;
        const bool in = !stack_.empty();
        if (want == item_ && in == in_ && !snap) return;
        const bool sameItem = want == item_;
        item_ = want, in_ = in;
        const float end = view->endFrame(group());
        const float to = in ? end : 0.0f;
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: main_panel frames %s (%s, frame %.0f of %.0f)", item_.c_str(), group().c_str(), to, end);
        back_.active = false;
        if (snap || !sameItem) {
            ui.animate(this, group(), to, to, 0, kTaskUISeconds);
        } else if (!in && !SDL_getenv("GD09_MAINBACK_LEGACY") && startBack()) {
            // C29 (GAP-010): see startBack.
        } else {
            const float from = view->frame(group());
            ui.animate(this, group(), from, to, std::fabs(to - from) / camFps(), kTaskUISeconds);
        }
    }

    std::vector<std::string> stack_;
    std::string item_;
    bool in_ = false;  // the item's sub-menu is open (C17)
    std::string lastItem_;  // the main item button last framed (C15: kept coming back)
};

// RB2's song list details card (ui/gen/song_select.dta
// song_select_details_panel over song_select_details.milo): its shortcut
// list (song_select_shortcut drawn into store_shortcut_render.tex on the
// shortcut_top / bot panels) opens with shortcut_on.grp and closes with
// shortcut_off.grp (shortcut_enter / shortcut_exit) [C data]. The milo's
// saved pose has it open over the card; the panel enters closed, at
// shortcut_off.grp's end [I: the original's enter is not in the data].
class SongSelectDetailsPanel : public PanelObj {
public:
    using PanelObj::PanelObj;
    void enter() override {
        PanelObj::enter();
        if (!view) return;
        const float end = view->endFrame("shortcut_off.grp");
        ui.animate(this, "shortcut_off.grp", end, end, 0, kTaskUISeconds);
    }
};

// C29 (GAP-021): RB2's loading panel (ui/gen/loading.dta over loading.milo):
// its band icons load_icon_0..3 (PanelDirs proxying load_icon_guitar /
// _vox / _drum / _bass.milo) stand for the users' slots; the original
// shows the icon of each slot's user only (one guitarist: the running
// guitarist alone, x ~590..680) [I: measured; the LoadingPanel code is not
// read]. A slot's user's instrument picks the directory proxying its icon.
class Rb2LoadingPanel : public PanelObj {
public:
    using PanelObj::PanelObj;
    void enter() override {
        PanelObj::enter();
        showIcons();
    }
    void draw() override {
        showIcons();
        PanelObj::draw();
    }

private:
    void showIcons() {
        if (!view || SDL_getenv("GD09_LOADICONS_ALL")) return;
        static const std::map<std::string, int> kDir = {{"guitar", 0}, {"vocals", 1}, {"drum", 2}, {"bass", 3}};
        bool show[4] = {false, false, false, false};
        const Session& s = ui.session();
        for (int slot = 0; slot < 4; ++slot) {
            const int p = s.playerInSlot(slot);
            if (p < 0 || !s.joined(p)) continue;
            const Value cfg = ui.interp().send("game", "get_player_config", {Value::integer(p)}, false);
            const Value track = cfg.type == Value::Type::Object && cfg.object ? ui.interp().send(cfg.object, "get_track_sym", {}, false) : Value();
            const auto it = kDir.find(track.str());
            show[it != kDir.end() ? it->second : slot] = true;
        }
        for (int i = 0; i < 4; ++i) view->setShowing("load_icon_" + std::to_string(i), show[i]);
    }
};

// C4: The Beatles' loading panel (ui/loading/loading.dta: LoadingPanel
// loading_panel, (file [loading_screen_file]) with (loading_screen_file
// {$this choose_loading_screen})) [C data]. config/gen/loading_screens.dta
// names the milos (loading_screens (loading_screen_tips
// "loading_tips_keep.milo") ...) and two contexts: tip_loading_screen_context
// (the tips; some only for a venue: (venue dreamscape)) and
// audio_loading_screen_context (the chapter cards, with (new_ar_console))
// [C data]. Each entry weighs (weight 100) (STD_WEIGHT). The pick: quickplay
// and the other modes the tips, story the audio cards; the entries whose
// (venue) is the song's or that name none; one at random by weight [I: the
// rule; the reference's quickplay loading is a tip screen, 19a_loading_tip].
// Before this, choose_loading_screen was unhandled: no file, a black screen.
// GD09_LOADINGSCREEN_LEGACY=1: unhandled. GD09_LOADINGSCREEN=<name> forces one
// (loading_screen_tips ...) for the comparisons.

class BeatlesLoadingPanel : public PanelObj {
public:
    using PanelObj::PanelObj;
    static bool legacy() {
        static const bool l = SDL_getenv("GD09_LOADINGSCREEN_LEGACY") != nullptr;
        return l;
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (!legacy()) {
            if (msg == "choose_loading_screen") return r = Value::string(choose(in)), true;
            if (msg == "set_volume_offset_symbol" || msg == "initialize") return r = Value::integer(0), true;
            if (msg == "exists") {
                const std::string n = args.empty() ? std::string() : args[0].str();
                return r = Value::integer(view && !n.empty() && view->find(n) ? 1 : 0), true;
            }
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
    // Card C6: the tip screens' tip.lbl shows a tip: config/gen/tips.dtb
    // (proj9.dta (tips #include tips.dta)): (<token> (weight n) filters), the
    // filters (instrument ...), (diff ...), (mode_property <prop> <value>)
    // against player 1's part, difficulty and the mode; one at random by
    // weight [C data: the list and its filters; I: the pick, the label
    // filled on enter (the native's random context is not read)].
    // GD09_LOADINGTIP_LEGACY=1: tip.lbl as the milo has it (blank).
    void enter() override {
        PanelObj::enter();
        // C12 [I]: the tip screens draw the tip in its type's focused colour
        // (yellow) and LOADING in its default one (white) in the reference
        // (xref 19a, xref2 64); the C10 first-label focus gave LOADING the
        // yellow. The tip label takes the focus. GD09_LOADTIPFOCUS_LEGACY=1: as C10.
        if (!legacy() && !SDL_getenv("GD09_LOADTIPFOCUS_LEGACY") && view && view->find("tip.lbl") && focus != "tip.lbl") {
            focus = "tip.lbl";
            applyStates();
        }
        // C13 [I]: on the audio screens no label has the focus: each draws
        // in its own colour (xref2 60-63: the prompt white, or yellow where
        // its record names loading.color as at Abbey Road; LOADING orange;
        // the date white). The C10 first-label focus had made the date
        // yellow. GD09_LOADNOFOCUS_LEGACY=1: as C10.
        if (!legacy() && !SDL_getenv("GD09_LOADNOFOCUS_LEGACY") && view && !view->find("tip.lbl") && view->find("skip_to_continue.lbl") && !focus.empty()) {
            focus.clear();
            applyStates();
        }
        if (!legacy() && audio_) enterAudio();
        if (legacy() || SDL_getenv("GD09_LOADINGTIP_LEGACY")) return;
        ComponentObj* tip = view && view->find("tip.lbl") ? component("tip.lbl") : nullptr;
        if (!tip) return;
        std::string tok = pickTip(ui.interp());
        if (const char* t = SDL_getenv("GD09_LOADTIP"); t && *t) tok = t;  // development aid (C14): this tip token
        if (tok.empty()) return;
        tip->setProp(ui.interp(), "text_token", Value::symbol(tok));
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: loading tip %s", tok.c_str());
    }

    void unload() override {
        chosen_.clear(), audio_ = false;
        PanelObj::unload();
    }

private:
    // C13: the audio screens (loading_audio_<venue>_keep.milo: the venue's
    // art, date.lbl, LOADING, skip_to_continue.lbl and show_skip.anim).
    // date.lbl: the song's (date_recorded "1967-10-02") in the locale's
    // date_format_long_month "%M %e, %Y": "October 2nd, 1967" (xref2 63)
    // [C data: the token and the field; I: %e as the day with its English
    // ordinal]. Only Abbey Road's audio_1 saves date.lbl showing; the other
    // venues keep it hidden (their label's showing flag is 0), so it is
    // filled on every one. The wait: setLoadAudioBlock with the panel's
    // max_audio_block_time (10000 ms). GD09_LOADDATE_LEGACY=1: no date;
    // GD09_LOADWAIT_LEGACY=1: no wait and no skip prompt.
    void enterAudio() {
        if (!SDL_getenv("GD09_LOADDATE_LEGACY") && view && view->find("date.lbl"))
            if (ComponentObj* d = component("date.lbl"))
                if (const std::string t = longDate(rbSongRecorded(ui, ui.session().song)); !t.empty())
                    ui.interp().send(d, "set_localized_text", {Value::string(t)}, false);
        if (SDL_getenv("GD09_LOADWAIT_LEGACY")) return;
        double block = 10000;
        if (const DataNode* n = typeDef() ? typeDef()->find("max_audio_block_time") : nullptr;
            n && n->children.size() > 1 && (n->children[1].type == DataNode::Type::Int || n->children[1].type == DataNode::Type::Float))
            block = double(n->floatAt(1));
        ui.setLoadAudioBlock(block);
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: loading audio screen, block %.0f ms", block);
    }
    std::string longDate(const std::string& ymd) {
        int y = 0, m = 0, d = 0;
        if (std::sscanf(ymd.c_str(), "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1) return {};
        static const char* const kMonths[] = {"january", "february", "march",     "april",   "may",      "june",
                                              "july",    "august",   "september", "october", "november", "december"};
        const char* suf = (d % 100 >= 11 && d % 100 <= 13) ? "th" : d % 10 == 1 ? "st" : d % 10 == 2 ? "nd" : d % 10 == 3 ? "rd" : "th";
        std::string f = ui.localize("date_format_long_month");
        if (f.empty() || f == "date_format_long_month") f = "%M %e, %Y";
        std::string out;
        for (size_t i = 0; i < f.size(); ++i) {
            if (f[i] != '%' || i + 1 >= f.size()) {
                out += f[i];
                continue;
            }
            const char c = f[++i];
            if (c == 'M') out += ui.localize(std::string("month_") + kMonths[m - 1]);
            else if (c == 'e') out += std::to_string(d) + suf;
            else if (c == 'Y') out += std::to_string(y);
            else if (c == 'd') out += (d < 10 ? "0" : "") + std::to_string(d);
            else if (c == 'm') out += (m < 10 ? "0" : "") + std::to_string(m);
            else out += c;
        }
        return out;
    }
    std::string pickTip(Interp& in) {
        DataNode root;
        try {
            root = parseDtb(ui.data().read("config/gen/tips.dtb"));
            resolveConditionals(root, {"HX_XBOX", "_SHIP"});
        } catch (const std::exception& e) {
            SDL_Log("ui: tips.dtb: %s", e.what());
            return {};
        }
        const Session::PlayerCfg& pc = ui.session().players[0];
        static const char* const kTracks[] = {"drum", "bass", "guitar", "vocals"};
        static const char* const kDiffs[] = {"easy", "medium", "hard", "expert"};
        const std::string inst = kTracks[std::clamp(pc.trackType, 0, 3)], diff = kDiffs[std::clamp(pc.difficulty, 0, 3)];
        auto listHas = [](const DataNode& f, const std::string& v) {
            for (size_t k = 1; k < f.children.size(); ++k)
                if (f.children[k].isText() && f.children[k].s == v) return true;
            return false;
        };
        std::vector<std::pair<std::string, int>> pool;
        int total = 0;
        for (const DataNode& e : root.children) {
            if (!e.isList() || e.children.empty() || !e.children[0].isText()) continue;
            int weight = 100;
            if (const DataNode* w = e.find("weight"); w && w->children.size() > 1) weight = w->intAt(1);
            if (const DataNode* f = e.find("instrument"); f && !listHas(*f, inst)) continue;
            if (const DataNode* f = e.find("diff"); f && !listHas(*f, diff)) continue;
            if (const DataNode* f = e.find("mode_property"); f && f->children.size() > 2) {
                const bool want = f->children[2].isText() ? f->textAt(2) == "TRUE" : f->intAt(2) != 0;
                const bool have = in.send("gamemode", "get", {Value::symbol(f->textAt(1))}, false).truthy();
                if (want != have) continue;
            }
            if (weight <= 0) continue;
            pool.emplace_back(e.children[0].s, weight);
            total += weight;
        }
        if (pool.empty() || total <= 0) return {};
        if (const char* force = SDL_getenv("GD09_LOADINGTIP"); force && *force) return force;  // development aid
        int pick = int(SDL_rand(total));
        for (const auto& [k, w] : pool) {
            if (pick < w) return k;
            pick -= w;
        }
        return pool.back().first;
    }
    std::string choose(Interp& in) {
        if (!chosen_.empty()) return chosen_;
        DataNode root;
        try {
            root = parseDtb(ui.data().read("config/gen/loading_screens.dtb"));
            resolveConditionals(root, {"HX_XBOX", "_SHIP"});
        } catch (const std::exception& e) {
            SDL_Log("ui: loading_screens.dtb: %s", e.what());
            return {};
        }
        const DataNode* files = root.find("loading_screens");
        if (!files) return {};
        auto fileOf = [&](const std::string& key) -> std::string {
            const DataNode* f = files->find(key);
            return f && f->children.size() > 1 ? f->textAt(1) : std::string();
        };
        if (const char* force = SDL_getenv("GD09_LOADINGSCREEN"); force && *force) {
            audio_ = std::string(force).find("tips") == std::string::npos;
            return chosen_ = fileOf(force);
        }
        const bool story = in.send("gamemode", "in_mode", {Value::symbol("story")}, false).truthy();
        // C13 [I: the native's pick is not read]: the loading cheat's
        // "normal" mode mixes text tips and voice-over (audio) tips
        // (cheats_funcs.dta: random text tip / random generic audio / song
        // specific audio). The references: quickplay showed the venue's
        // audio screen five times out of six (xref2 60-63, r8 6: Twist And
        // Shout's Cavern art; xref 19a a tip), story a text tip (xref2 64).
        // Quickplay picks audio at those odds (5 in 6); story a text tip. GD09_LOADMODE=audio|tip forces one;
        // GD09_LOADCTX_LEGACY=1: C4's rule (story audio, quickplay tip).
        bool audio = story;
        if (!SDL_getenv("GD09_LOADCTX_LEGACY")) {
            audio = !story && SDL_rand(6) != 0;
            if (const char* m = SDL_getenv("GD09_LOADMODE"); m && *m) audio = std::string(m) == "audio";
        }
        audio_ = audio;
        const DataNode* ctx = root.find(audio ? "audio_loading_screen_context" : "tip_loading_screen_context");
        if (!ctx) return {};
        const std::string venue = rbSongVenue(ui, ui.session().song);
        std::vector<std::pair<std::string, int>> pool;
        int total = 0;
        for (size_t i = 1; i < ctx->children.size(); ++i) {
            const DataNode& e = ctx->children[i];
            if (!e.isList() || e.children.empty() || !e.children[0].isText()) continue;
            int weight = 100;  // STD_WEIGHT ((weight 100))
            if (const DataNode* w = e.find("weight"); w && w->children.size() > 1) weight = w->intAt(1);
            if (const DataNode* v = e.find("venue"); v && v->children.size() > 1 && v->textAt(1) != venue) continue;
            if (const DataNode* c = e.find("new_ar_console"); c && c->children.size() > 1 && c->textAt(1) == "TRUE") continue;  // [I] the older console
            if (weight <= 0) continue;
            pool.emplace_back(e.children[0].s, weight);
            total += weight;
        }
        if (pool.empty()) return {};
        int pick = int(SDL_rand(total));
        std::string key = pool.back().first;
        for (const auto& [k, w] : pool) {
            if (pick < w) {
                key = k;
                break;
            }
            pick -= w;
        }
        chosen_ = fileOf(key);
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: loading_panel chose %s (%s, venue %s, %zu candidates)", chosen_.c_str(), key.c_str(), venue.c_str(), pool.size());
        return chosen_;
    }
    std::string chosen_;
    bool audio_ = false;  // C13: an audio_loading_screen_context screen
};

}  // namespace

std::unique_ptr<ScriptObject> makeRb2MainPanel(UiManager& ui, const std::string& cls, const std::string& name) {
    if (cls == "UIPanel" && name == "song_select_details_panel") return std::make_unique<SongSelectDetailsPanel>(ui, name, cls);
    if (cls == "UIPanel" && name == "loading_panel") return std::make_unique<Rb2LoadingPanel>(ui, name, cls);
    if (cls == "LoadingPanel") return std::make_unique<BeatlesLoadingPanel>(ui, name, cls);
    if (cls != "MainPanel") return nullptr;
    return std::make_unique<MainPanelObj>(ui, name, cls);
}

}  // namespace ui
