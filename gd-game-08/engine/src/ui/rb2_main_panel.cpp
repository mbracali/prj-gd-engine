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
#include <map>
#include <string>
#include <vector>

#include "game/camera_director.h"
#include "render/ui_view.h"
#include "scene/milo.h"
#include "scene/ui_objects.h"
#include "scene/world_objects.h"
#include "script/tasks.h"
#include "ui/ui_manager.h"
#include "ui/ui_objects.h"

namespace ui {

namespace {

constexpr float kFps = 30.0f;  // RB's k30_fps_ui menus [I: the groups' rate]
// C27: the <item>_in.grp camera move plays faster than that in the
// original: the logo is off the screen 0.25..0.28 s after the press and the
// old items gone by ~0.24 s (main_options_back, a at 3900 ms; at 30 frames
// a second ours took 0.88 s) [I: measured; the MainPanel code is not read]:
// 48 frames a second matches those within a frame. GD08_MAINCAM_RATE_LEGACY=1: 30.
float camFps() {
    static const float f = SDL_getenv("GD08_MAINCAM_RATE_LEGACY") ? kFps : 1.6f * kFps;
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
        if (msg == "push_focus") return stack_.push_back(focus), r = Value::integer(0), true;
        if (msg == "pop_focus") {
            if (!stack_.empty()) stack_.pop_back();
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
        if (SDL_getenv("GD08_UILOG")) SDL_Log("ui: main_panel enters, focus '%s'", focus.c_str());
        item_.clear();
        updateItem(true);
    }

    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        updateItem(false);
    }

    void draw() override {
        if (!view || !showing) return;
        updateItem(false);
        // The sub-panels drawn from this milo: their group shows while they are up.
        PanelObj* fp = ui.focusPanel();
        bool subFocus = false, subUp = false;
        for (ScriptObject* o : ui.madeObjects())
            if (auto* p = dynamic_cast<PanelObj*>(o); p && p != this && p->sharedOwner == this) {
                // C27: a sub-panel leaving (its screen fading out through the
                // fx panel: SOLO QUICKPLAY -> the song list) stays drawn until
                // the switch, as the original's (its bars under the flash).
                const bool up = p->up || ui.exitingEarly(p);
                view->setShowing(p->name() + ".grp", up);
                subFocus = subFocus || (p == fp && up);
                subUp = subUp || up;
                unfold(*p);
            }
        // An open sub-menu's bars stand over the main items below its own:
        // those main buttons hide while it is up, the opened item stays [I].
        const std::string opened = stack_.empty() ? std::string() : stack_.front();
        // C27: the main items stay while the camera pushes in and go as the
        // bars unfold over them (the original: still under the header ~0.35 s
        // after the press, gone by ~0.6 s) [I: measured].
        bool covered = subUp;
        if (subUp && !SDL_getenv("GD08_UNFOLD_LEGACY")) {
            covered = false;
            for (const auto& [sp, t0] : unfoldStart_) covered = covered || ui.nowMs() - t0 >= kUnfoldDelayMs + kUnfoldStaggerMs;
            if (unfoldStart_.empty()) covered = true;  // a sub-panel leaving (exitingEarly): as it was
        }
        if (const auto* g = view->find(name() + ".grp") ? view->find(name() + ".grp")->as<scene::Group>() : nullptr)
            for (const std::string& b : g->objects)
                if (view->find(b) && view->find(b)->as<scene::BandButton>()) view->setShowing(b, !covered || b == opened);
        // The focus the view shows (BandHighlight, the buttons' focus
        // colour): the UI's focus panel's, a sub-panel's when it holds it.
        if (subFocus) {
            fp->applyStates();
        } else {
            applyStates();
        }
        // The camera: the focused item's CamShot at its group's frame.
        const std::string shot = item_.empty() ? std::string() : "camshot_" + item_ + ".shot";
        const auto* cs = shot.empty() ? nullptr : dynamic_cast<const scene::CamShot*>(view->find(shot));
        if (cs && !cs->keyframes.empty() && !SDL_getenv("GD08_MAINCAM_LEGACY")) {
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
    // is not read]. GD08_UNFOLD_LEGACY=1: none, as before.
    static constexpr double kUnfoldDelayMs = 350, kUnfoldStaggerMs = 100, kUnfoldMs = 400;
    std::map<const PanelObj*, double> unfoldStart_;
    void unfold(PanelObj& p) {
        static const bool legacy = SDL_getenv("GD08_UNFOLD_LEGACY") != nullptr;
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
            if (unfoldStart_.erase(&p))
                for (const auto& b : bars) view->setEnterFrame(b.second, -1);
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
        if (SDL_getenv("GD08_UILOG")) SDL_Log("ui: main_panel frames %s (%s, frame %.0f of %.0f)", item_.c_str(), group().c_str(), to, end);
        if (snap || !sameItem) {
            ui.animate(this, group(), to, to, 0, kTaskUISeconds);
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

}  // namespace

std::unique_ptr<ScriptObject> makeRb2MainPanel(UiManager& ui, const std::string& cls, const std::string& name) {
    if (cls == "UIPanel" && name == "song_select_details_panel") return std::make_unique<SongSelectDetailsPanel>(ui, name, cls);
    if (cls != "MainPanel") return nullptr;
    return std::make_unique<MainPanelObj>(ui, name, cls);
}

}  // namespace ui
