// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The native panel classes of GH2's front end (MetaPanel, HelpBarPanel,
// SelSongPanel, SliderPanel, EndGamePanel, FadePanel, LagPanel,
// StatsProvider...) and the `new` class registry.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>

#include "data/dta.h"
#include "data/game_data.h"
#include "render/canvas.h"
#include "ui/rb_meta.h"
#include "scene/milo.h"
#include "scene/ui_objects.h"
#include "scene/ui_styles.h"
#include "script/tasks.h"
#include "ui/char_select.h"
#include "ui/custom_songs_panel.h"
#include "ui/enhanced_panel.h"
#include "ui/gamepad_panel.h"
#include "ui/multi_select.h"
#include "ui/natives.h"
#include "ui/store.h"
#include "ui/ui_host.h"
#include "ui/ui_objects.h"

namespace ui {

namespace {

// MetaPanel `meta`: the menus' frame (no milo of its own), play_movie and
// is_any_button.
class MetaPanelObj : public PanelObj {
public:
    MetaPanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "MetaPanel") {}
    void enter() override {
        PanelObj::enter();
        // MetaPanel Load / Enter with autostart: the menus' music loop [I: gd01's FUN_0020dcd8].
        ui.host().menuMusic(true);
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "play_movie") {
            // MetaPanel::Handle 0x822A1850 -> 0x822A1630 (videos/%s) [C]: modal.
            ui.host().playMovie(args.empty() ? std::string() : args[0].str());
            return true;
        }
        if (msg == "set_tool_movie") return true;
        if (msg == "is_any_button") {
            // Any button but the sticks' directions (16..23) [C].
            const int b = args.empty() ? -1 : args[0].integerValue();
            return r = Value::integer(b >= 0 && b < 16 ? 1 : 0), true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
};

// RB's MoviePanel (ui/main.dta: intro_movie_panel, movie_panel,
// attract_movie_panel ...): (videos <key>) names a list in videos.dtb,
// (loop) and (audio) say how it plays, movie_done runs at the end [C data].
// The panel (0x82855908) keeps the list's files; it picks one at load with
// (preload TRUE), else at enter (0x82855A58): a random one not among the
// recently played, which are forgotten down to half the list once all have
// played (0x828557E8) [C]. A non-looping one plays modally through the Bink
// player on enter, then sends movie_done; a looping one (movie_panel's
// rb_video*.bik) plays behind the menus' panels in its place in the
// screen's draw order.
class MoviePanelObj : public PanelObj {
public:
    MoviePanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "MoviePanel") {}
    void load() override {
        PanelObj::load();
        if (looping() && flagProp("preload")) pick();
    }
    void enter() override {
        PanelObj::enter();
        if (looping()) {
            if (!flagProp("preload") || current_.empty()) pick();
            return;
        }
        // The non-looping ones (the intro, the attract mode's five song
        // videos) pick by the same rule, then play modally.
        const std::string file = choose();
        if (file.empty()) return;
        ui.host().playMovie(file);
        if (handler("movie_done")) ui.interp().send(this, "movie_done", {});
        else ui.logOnce("MoviePanel " + name() + ": no movie_done");
    }
    void unload() override {
        if (looping()) ui.host().menuMovie(""), current_.clear();
        PanelObj::unload();
    }
    void draw() override {
        if (looping()) ui.host().drawMenuMovie();
    }
    bool drawsSomething() const override { return false; }

private:
    const DataNode* prop(const char* key) const { return typeDef() ? typeDef()->find(key) : nullptr; }
    bool flagProp(const char* key) const {
        const DataNode* n = prop(key);
        if (!n || n->children.size() < 2) return false;
        const DataNode& v = n->children[1];
        return v.type == DataNode::Type::Int ? v.i != 0 : v.isText() && v.s == "TRUE";
    }
    bool looping() const { return flagProp("loop"); }
    void pick() {
        current_ = choose();
        if (!current_.empty()) ui.host().menuMovie(current_);
    }
    std::string choose() {
        const DataNode* videos = prop("videos");
        if (!videos || videos->children.size() < 2) return {};
        std::string key;
        if (videos->children[1].isText()) key = videos->children[1].s;
        // C13: (videos {story get_chaptervideo}) (story_chaptermovie_panel):
        // the expression's value. GD09_CHAPTERVIDEO_LEGACY=1: unread.
        else if (videos->children[1].type == DataNode::Type::Command && !SDL_getenv("GD09_CHAPTERVIDEO_LEGACY")) {
            try {
                key = ui.interp().eval(videos->children[1]).str();
            } catch (const std::exception& e) {
                SDL_Log("MoviePanel %s: videos: %s", name().c_str(), e.what());
            }
        }
        if (key.empty()) return {};
        const std::vector<std::string> files = videoFiles(key);
        if (files.empty()) return {};
        std::string f;
        for (int guard = 0; guard < 64; ++guard) {
            f = files[size_t(SDL_rand(Sint32(files.size())))];
            if (std::find(recent_.begin(), recent_.end(), f) == recent_.end()) break;
        }
        recent_.push_back(f);
        if (recent_.size() >= files.size())
            while (recent_.size() > files.size() / 2) recent_.erase(recent_.begin());
        return f;
    }
    std::vector<std::string> videoFiles(const std::string& key) {
        std::vector<std::string> out;
        try {
            const DataNode root = parseDtb(ui.data().read("config/gen/videos.dtb"));
            if (const DataNode* e = root.find(key))
                if (const DataNode* f = e->find("files"))
                    for (size_t i = 1; i < f->children.size(); ++i)
                        if (f->children[i].isText()) out.push_back(f->children[i].s);
        } catch (const std::exception& ex) {
            ui.logOnce(std::string("videos.dtb: ") + ex.what());
        }
        return out;
    }
    std::vector<std::string> recent_;
    std::string current_;
};

// HelpBarPanel `helpbar` (helpbar.milo, 0x8229A8C0): the buttons and their
// labels along the bottom; fret icons from help_bar_starting.mesh going
// right (button_spacing, then the label and text_spacing), the strum icon
// from help_bar_strumbar.mesh (strumbar_spacing).
class HelpBarPanelObj : public PanelObj {
public:
    HelpBarPanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "HelpBarPanel") {}

    void load() override {
        PanelObj::load();
        // RB2's: its milo's slots; headless (no view), its meta.dta definition's (switch_frames 240).
        rb2_ = view ? view->find("cancel.grp") && view->find("confirm_text.lbl") : typeDef() && typeDef()->find("switch_frames");
        if (!view) return;
        if (rb2_) return applyConfig();
        // GH2 draws the icon and label templates only as copies at each
        // item (0x8229A630), and the background box (help_box_left / mid /
        // right) only around the items (0x822998D0, 0x82299698) [C].
        for (const char* t : {"help_bar.mesh", "help_bar_strum.mesh", "help_bar_starting.mesh", "help_bar_strumbar.mesh", "help_bar.txt",
                              "help_box_left.mesh", "help_box_mid.mesh", "help_box_right.mesh"})
            view->setShowing(t, false);
        view->overlay = [this](gfx::MaterialRenderer& r) { drawItems(r); };
        yellowIcon();
    }

    void setDisplay(const Value& v) {
        items_.clear();
        if (v.type != Value::Type::Array || !v.array) return;
        for (const Value& e : *v.array)
            if (e.type == Value::Type::Array && e.array && e.array->size() >= 2) items_.push_back({(*e.array)[0].str(), (*e.array)[1].str()});
    }

    // Rock Band 2's help bar (helpbar.milo: one group per slot, cancel.grp
    // and option2.grp in left.grp, confirm.grp and options.grp in right.grp,
    // state_confirm.grp in center.grp; each with <slot>_text.lbl and its
    // button icon <slot>_icon_fret / _drum / _vocal.lbl in button_icon
    // ('r' / 'g' ...) [C data]). set_config ((cancel helpbar_back) (confirm
    // helpbar_confirm)) shows those slots with the tokens' text, the others
    // hidden; a screen's (helpbar ...) gives its config (UiManager::updateHelpbar).
    // [I]: the fret icons (the drum / vocal ones follow the player's
    // controller); a config without a slot ((min_height 0), the song) hides
    // the bar; the slots' in / update animations and the bar's height
    // animation are not played (their milo pose).
    // C33b (GAP-041): a centred slot's button icon stands left of its text,
    // not on it (the band lobby's "PRESS START TO CONTINUE": the original's
    // play icon at x 348..395, the text from 408; the port drew the icon at
    // the slot's shared place, x 598..645, on the text). The icon (right
    // aligned) goes to the text's left end less the slots' icon gap [I:
    // the gap, from the reference: 13 px]. GD09_HBCENTRE_LEGACY=1: the
    // shared place.
    void draw() override {
        // C37 (GAP-056): the slots with a second token show it in turn, every
        // switch_frames (meta.dta helpbar: 240, 60 a second) [C data; I: the
        // original's song list footer reads NEXT CATEGORY / CHOOSE SONG, then
        // HOLD FOR CATEGORY MENU / HOLD TO MAKE A SETLIST, ~4.2 s each with
        // its fade; the port cuts]. GD09_HBALT_LEGACY=1: the first only.
        static const bool altLegacy = SDL_getenv("GD09_HBALT_LEGACY") != nullptr;
        if (rb2_ && view && !alts_.empty() && !altLegacy) {
            const DataNode* sf = typeDef() ? typeDef()->find("switch_frames") : nullptr;
            const double frames = sf && sf->children.size() > 1 ? std::max(1.0, double(sf->floatAt(1))) : 240.0;
            const double at = double(SDL_GetTicksNS() - altStartNs_) / 1e9 * 60.0;
            const long long turn = (long long)(at / frames);
            const bool alt = turn % 2 == 1;
            // C38 (GAP-056): the text fades out over the last 8 frames of a
            // turn and in over the first 8 of the next (the original's right
            // footer: 57 > 48 > 33 > 15 > 4, then 17 > 26 > 33 > 37, ~135 ms
            // each way; the icons stay) [I: the original's frames].
            // GD09_HBFADE_LEGACY=1: a cut.
            static const bool fadeLegacy = SDL_getenv("GD09_HBFADE_LEGACY") != nullptr;
            constexpr double kFadeFrames = 8;
            const double into = at - double(turn) * frames;
            const float fade = fadeLegacy ? 1.0f : float(std::clamp(std::min(turn > 0 ? into / kFadeFrames : 1.0, (frames - into) / kFadeFrames), 0.0, 1.0));
            for (const auto& [slot, token] : config_)
                if (alts_.count(slot)) view->setLabelAlpha(view->find(slot + "_text.lbl") ? slot + "_text.lbl" : slot + ".lbl", fade);
            if (alt != altShown_) {
                altShown_ = alt;
                for (const auto& [slot, token] : config_) {
                    auto a = alts_.find(slot);
                    if (a == alts_.end()) continue;
                    const std::string label = view->find(slot + "_text.lbl") ? slot + "_text.lbl" : slot + ".lbl";
                    view->setText(label, ui.localize(alt ? a->second : token));
                }
            }
        }
        static const bool legacy = SDL_getenv("GD09_HBCENTRE_LEGACY") != nullptr;
        if (rb2_ && view && !legacy)
            for (const auto& [slot, token] : config_) {
                // (start: start.lbl / start_icon.lbl [C data: helpbar.milo])
                const std::string textName = view->find(slot + "_text.lbl") ? slot + "_text.lbl" : slot + ".lbl";
                const scene::Object* text = view->find(textName);
                const scene::Object* icon = view->find(slot + "_icon_fret.lbl");
                if (!icon) icon = view->find(slot + "_icon.lbl");
                const auto* tl = text ? text->as<scene::BandLabel>() : nullptr;
                const auto* il = icon ? icon->as<scene::BandLabel>() : nullptr;
                if (!tl || !il) continue;
                const uint32_t h = tl->style.alignment & 0xF;
                if (h == 1 || h == 4) continue;  // left / right: applyConfig's gap
                const float w = view->labelWidth(textName);
                if (w <= 0) continue;
                scene::Xfm x = view->pose().local(icon);
                x.pos[0] = view->pose().local(text).pos[0] - w * 0.5f - il->style.textSize * kCentreIconGap;
                view->pose().setLocal(icon, x);
                for (const char* dev : {"_icon_drum.lbl", "_icon_vocal.lbl"})  // C40: the controller's icon in the same place
                    if (const scene::Object* d = view->find(slot + dev)) {
                        scene::Xfm dx = view->pose().local(d);
                        dx.pos[0] = x.pos[0];
                        view->pose().setLocal(d, dx);
                    }
            }
        PanelObj::draw();
    }

    bool rb2() const { return rb2_; }
    bool hasSlots() const { return !config_.empty(); }
    const std::vector<std::pair<std::string, std::string>>& config() const { return config_; }
    void setConfig(const Value& v) {
        const auto oldConfig = config_;
        const auto oldAlts = alts_;
        if (view)  // C38: a slot that no longer turns draws whole again
            for (const auto& [slot, token] : oldAlts) view->setLabelAlpha(view->find(slot + "_text.lbl") ? slot + "_text.lbl" : slot + ".lbl", 1);
        config_.clear();
        alts_.clear();
        if (v.type == Value::Type::Array && v.array)
            for (const Value& item : *v.array) {
                // An entry may be code too ({if_else {...} (confirm a b) (confirm a)}).
                const Value e = item.type == Value::Type::Code ? ui.interp().evalValue(item) : item;
                if (e.type != Value::Type::Array || !e.array || e.array->size() < 2) continue;
                const std::string slot = (*e.array)[0].str();
                // The token may be code (song_select.dta: (cancel {if_else
                // {is_leader_local} helpbar_back ...})); '' leaves the slot out.
                const std::string token = ui.interp().evalValue((*e.array)[1]).str();
                if (!token.empty() && std::find(std::begin(kSlots), std::end(kSlots), slot) != std::end(kSlots)) {
                    config_.push_back({slot, token});
                    // C37 (GAP-056): a second token (song_select.dta (option
                    // helpbar_next_heading helpbar_next_heading_hold), (confirm
                    // leader_hb_choosesong helpbar_start_setlist_hold)) the slot
                    // alternates with.
                    if (e.array->size() >= 3)
                        if (const std::string alt = ui.interp().evalValue((*e.array)[2]).str(); !alt.empty() && alt != "0") alts_[slot] = alt;
                }
            }
        // The same config again (update_helpbar on every move) keeps the turn's clock.
        if (config_ != oldConfig || alts_ != oldAlts || altStartNs_ == 0) altStartNs_ = SDL_GetTicksNS();
        if (SDL_getenv("GD09_UILOG")) {
            std::string t;
            for (const auto& [slot, token] : config_) t += (t.empty() ? "" : ",") + slot + "=" + ui.localize(token);
            SDL_Log("ui: helpbar set_config: %s", t.c_str());
        }
        applyConfig();
    }

    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "set_config" && rb2_) {
            setConfig(args.empty() ? Value::list() : args[0]);
            r = Value::integer(0);
            return true;
        }
        if (msg == "set_display") {
            setDisplay(args.empty() ? Value::list() : args[0]);
            r = Value::integer(0);
            return true;
        }
        // RB2's {helpbar <slot> <token>} (tour_band_sel.dta refresh_helpbar:
        // {helpbar confirm helpbar_select}): that slot's text, set or added
        // ('' takes it out) [C data: the message; I: the native] (C26).
        // C10: the Beatles' {helpbar set_widget <slot> [<token>]} (endgame.dta
        // update_helpbar: confirm endgame_hb_finishsong = CONTINUE) is the same;
        // no token takes the slot out. GD09_SETWIDGET_LEGACY=1: unhandled.
        static const bool widgetLegacy = SDL_getenv("GD09_SETWIDGET_LEGACY") != nullptr;
        const bool widget = rb2_ && !widgetLegacy && msg == "set_widget" && !args.empty();
        const std::string slotName = widget ? args[0].str() : msg;
        if (rb2_ && std::find(std::begin(kSlots), std::end(kSlots), slotName) != std::end(kSlots)) {
            const size_t ti = widget ? 1 : 0;
            std::string token = args.size() > ti ? in.evalValue(args[ti]).str() : std::string();
            if (token == "0") token.clear();
            const std::string& msg = slotName;
            auto it = std::find_if(config_.begin(), config_.end(), [&](const auto& e) { return e.first == msg; });
            if (token.empty()) {
                if (it != config_.end()) config_.erase(it);
            } else if (it != config_.end()) {
                it->second = token;
            } else {
                config_.push_back({msg, token});
            }
            applyConfig();
            r = Value::integer(0);
            return true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }

    // The items act as their buttons (gd01's help bar): select, back, Start,
    // up / down (the strum bar's upper half up, its lower half down) and the
    // main menu's GAMEPADS; each label's rectangle grown left over its icon.
    bool helpMouse(float x, float y, bool click) override {
        if (!view || !showing) return false;
        for (const gfx::UiView::Hit& h : view->hits()) {
            if (h.key.rfind("hb", 0) != 0) continue;
            const size_t k = size_t(std::atoi(h.key.c_str() + 2));
            if (k >= shown_.size()) continue;
            const std::string& kind = shown_[k].first;
            const float icon = kind == "strum" ? (h.y1 - h.y0) * 3.2f : (h.y1 - h.y0) * 1.8f;
            if (x < h.x0 - icon || x > h.x1 + 6 || y < h.y0 - 8 || y > h.y1 + 8) continue;
            if (!click) return true;
            const int b = kind == "fret1" ? kPad_X : kind == "fret2" ? kPad_Tri : kind == "start" ? kPad_Start
                          : kind == "strum" ? (y < (h.y0 + h.y1) * 0.5f ? kPad_DUp : kPad_DDown) : -1;
            if (kind == "fret3" && ui.currentScreen() == "main_screen") ui.openGamepads();
            else if (b >= 0) ui.buttonDown(b, 0), ui.buttonUp(b, 0);
            return true;
        }
        return false;
    }

private:
    static constexpr const char* kSlots[] = {"cancel", "confirm", "option", "option1", "option2", "view_modify", "state_confirm", "waiting", "start"};
    bool rb2_ = false, posed_ = false;
    static constexpr float kHeightFrame = 100, kIconGap = 1.05f, kCentreIconGap = 0.25f;
    std::vector<std::pair<std::string, std::string>> config_;
    std::map<std::string, std::string> alts_;  // C37 (GAP-056): slot -> its second token
    bool altShown_ = false;
    uint64_t altStartNs_ = 0;
    void applyConfig() {
        if (!view || !rb2_) return;
        if (!posed_) {
            posed_ = true;
            // aspect_ratio.grp (left.tnm / right.tnm: left.grp x 30 at frame 0,
            // -75 at frame 1; right.grp -45, 60 [C data]) at frame 1: the 16:9
            // layout, the slots out at the screen's edges [I: frame 1 is 16:9,
            // from the reference: CONFIRM's icon lands on the original's x
            // 1148..1172 of 1280].
            for (const char* a : {"left.tnm", "right.tnm"}) view->setFrame(a, 1);
            // height.grp (helpbar_height.tnm moves all.grp, the *_height.tnm the
            // slots; keys at frames 0 / 100 / 200 [C data]; frame 0 puts the bar
            // below the screen, (min_height 0)) at 100 [I: the reference's bar
            // line at y 655 of 720, 652 at frame 100].
            const char* hf = SDL_getenv("GD09_HB_HEIGHT");
            (void)hf;
            // A slot's text and its button icon share one place and one
            // alignment (confirm: right, cancel: left) [C data]; RB's code puts
            // the text beside the icon [I: the gap, from the reference capture].
            for (const char* slot : kSlots) {
                const std::string s = slot;
                const scene::Object* text = view->find(s + "_text.lbl");
                const scene::Object* icon = view->find(s + "_icon_fret.lbl");
                if (!icon) icon = view->find(s + "_icon.lbl");
                const auto* tl = text ? text->as<scene::BandLabel>() : nullptr;
                const auto* il = icon ? icon->as<scene::BandLabel>() : nullptr;
                if (!tl || !il) continue;
                const uint32_t h = tl->style.alignment & 0xF;
                const float d = il->style.textSize * kIconGap;
                // C29 (GAP-018): view_modify's text (CHANGE SORTING, CHANGE
                // CAMERA ANGLE) stands where the data puts it, already right
                // of its stick icon: shifted it sat 38 px off (text x 636
                // against the original's 598; unshifted 599..726, the
                // original 598..726). GD09_HBGAP_LEGACY=1: shifted.
                static const bool gapLegacy = SDL_getenv("GD09_HBGAP_LEGACY") != nullptr;
                if (!gapLegacy && s == "view_modify") continue;
                scene::Xfm x = view->pose().local(text);
                if (h == 4) x.pos[0] -= d;
                else if (h == 1) x.pos[0] += d;
                else continue;
                view->pose().setLocal(text, x);
                textGap_[s] = {x.pos[0], h == 4 ? -1.0f : 1.0f, il->style.textSize};
            }
        }
        for (const char* slot : kSlots) {
            const std::string s = slot;
            view->setShowing(s + ".grp", false);
            for (const char* dev : {"_icon_drum.lbl", "_icon_vocal.lbl"})
                if (view->find(s + dev)) view->setShowing(s + dev, false);
        }
        // start / waiting: their own "press start" and waiting messages, shown only when set.
        for (const char* o : {"start_in.grp", "start_update.grp", "waiting_in.grp"})
            if (view->find(o)) view->setShowing(o, false);
        // Two rows on a side (option over confirm, option2 over cancel: the
        // song list's NEXT CATEGORY / CHOOSE SONG) take the bar's taller frame
        // 200, one row frame 100 [I: from the reference captures, bar line at
        // y 628 / 655 of 720].
        const auto has = [&](const char* slot) {
            return std::any_of(config_.begin(), config_.end(), [&](const auto& c) { return c.first == slot; });
        };
        // A3-025: option1 over confirm too (calibration's SET LAG MANUALLY over
        // CONTINUE, the original's two rows; one row drew the two texts on
        // each other). GD09_HB_OPTION1_LEGACY=1: one row.
        static const bool opt1Legacy = SDL_getenv("GD09_HB_OPTION1_LEGACY") != nullptr;
        const bool twoRows = (has("option") && has("confirm")) || (has("option2") && has("cancel")) || (!opt1Legacy && has("option1") && has("confirm"));
        const char* hf = SDL_getenv("GD09_HB_HEIGHT");
        for (const char* a : {"helpbar_height.tnm", "left_height.tnm", "right_height.tnm", "center_height.tnm"})
            view->setFrame(a, hf ? float(std::atof(hf)) : twoRows ? 200.0f : kHeightFrame);
        altShown_ = false;
        // C40: the button icon follows player 1's controller: the drums'
        // pad icons (<slot>_icon_drum.lbl, the original's drums results:
        // CONTINUE with a green circle), the mic's, else the frets' (the
        // guitar results: a green bar) [C: the original's captures].
        // GD09_HBICON_LEGACY=1: the fret icons always.
        static const bool iconLegacy = SDL_getenv("GD09_HBICON_LEGACY") != nullptr;
        const int ct = iconLegacy ? 1 : ui.host().controllerType(0);
        // The Beatles: Rock Band (card C3): a plain gamepad shows the
        // buttons' icons (<slot>_icon_vocal.lbl's "B" / "A": the original's
        // main menu with a pad, xref 07_main_menu; the guitar's bars in
        // 07_main_menu_guitar) [C: the original's captures].
        const char* dev = ct == 0 ? "_icon_drum.lbl" : ct == 2 || (!iconLegacy && ui.host().padIsGamepad(0)) ? "_icon_vocal.lbl" : nullptr;
        for (const auto& [slot, token] : config_) {
            view->setShowing(slot + ".grp", true);
            if (dev && view->find(slot + dev) && view->find(slot + "_icon_fret.lbl")) {
                view->setShowing(slot + dev, true);
                view->setShowing(slot + "_icon_fret.lbl", false);
            } else if (view->find(slot + "_icon_fret.lbl")) {
                view->setShowing(slot + "_icon_fret.lbl", true);
            }
            const std::string label = view->find(slot + "_text.lbl") ? slot + "_text.lbl" : slot + ".lbl";
            view->setText(label, ui.localize(token));
            // C46: the text keeps its gap from the icon shown: the drums' and
            // the mic's icons are size 17 against the frets' 19, so the text
            // sits 2.1 units (3 px) nearer (the original's drums results:
            // CONTINUE at x ~1072..1146 by its green circle, the guitar's at
            // 1070..1143 by its bar). GD09_HBGAP_ICON_LEGACY=1: the frets' gap.
            static const bool gapIconLegacy = SDL_getenv("GD09_HBGAP_ICON_LEGACY") != nullptr;
            auto g = textGap_.find(slot);
            if (!gapIconLegacy && g != textGap_.end()) {
                const scene::Object* shownIcon = dev ? view->find(slot + dev) : nullptr;
                const auto* sl = shownIcon && view->find(slot + "_icon_fret.lbl") ? shownIcon->as<scene::BandLabel>() : nullptr;
                const float size = sl ? sl->style.textSize : g->second.iconSize;
                if (const scene::Object* t = view->find(slot + "_text.lbl")) {
                    scene::Xfm x = view->pose().local(t);
                    x.pos[0] = g->second.x + g->second.sign * (size - g->second.iconSize) * kIconGap;
                    view->pose().setLocal(t, x);
                }
            }
        }
    }
    struct TextGap {
        float x = 0, sign = 0, iconSize = 0;  // the text's x by the frets' icon, its side, that icon's size
    };
    std::map<std::string, TextGap> textGap_;

    // [I] Port: the Universal Access Buttons (universal_mechanisms.md 1.1.3,
    // gd01's addAccessButtons). Where the screen's own help bar leaves one
    // out, the pills a mouse or touch user needs are added in GH2's style and
    // order (fret1, fret2, Start, then the strum bar): SELECT (green) when
    // something can be chosen, BACK (red) when the screen goes back, UP / DOWN
    // when the focus can move, START on a text entry (it accepts the name). A
    // screen whose help bar is empty (progress messages) stays empty.
    std::vector<std::pair<std::string, std::string>> shown() {
        std::vector<std::pair<std::string, std::string>> out = items_;
        ScreenObj* screen = ui.screen(ui.currentScreen());
        if (out.empty() || !screen) return out;
        auto has = [&](const char* e) { return std::any_of(out.begin(), out.end(), [&](const auto& i) { return i.first == e; }); };
        auto strumAt = [&] { return std::find_if(out.begin(), out.end(), [](const auto& e) { return e.first == "strum"; }); };
        PanelObj* fp = ui.focusPanel();
        ComponentObj* focus = fp ? fp->focused() : nullptr;
        const bool entry = focus && focus->isTextEntry();
        const bool navigable = fp && fp->navigable();
        if (!has("fret1") && fp && (focus || !fp->view) && fp->drawsSomething()) out.insert(out.begin(), {"fret1", "help_select"});
        if (!has("fret2") && screen->backTarget()) {
            auto at = std::find_if(out.begin(), out.end(), [](const auto& e) { return e.first != "fret1"; });
            out.insert(at, {"fret2", "help_back"});
        }
        if (!has("start") && entry) out.insert(strumAt(), {"start", "gd_uab_start"});
        if (!has("strum") && navigable) out.push_back({"strum", "help_updown"});
        return out;
    }

    // GH2's help items use only fret1 (green), fret2 (red) and strum; the
    // disc's hb_fret3.tex is an unused placeholder without alpha (a yellow
    // shape on black with white bars). A fret3 item (none of GH2's screens
    // has one now) gets the green icon recoloured yellow instead, as gd01 does.
    void yellowIcon() {
        scene::Object* green = view->find("hb_fret1.tex");
        scene::Object* yellow = view->find("hb_fret3.tex");
        auto* src = green ? green->as<scene::Tex>() : nullptr;
        auto* dst = yellow ? yellow->as<scene::Tex>() : nullptr;
        std::vector<uint8_t> px;
        if (!src || !dst || !scene::decodeBitmapRgba(src->bitmap, 0, px)) return;
        for (size_t i = 0; i + 3 < px.size(); i += 4) {
            const uint8_t g = px[i + 1], b = px[i + 2];  // green -> yellow
            px[i] = uint8_t(std::min(255.0f, g * 1.4f)), px[i + 1] = uint8_t(std::min(255.0f, g * 1.25f)), px[i + 2] = uint8_t(b * 0.25f);
        }
        scene::Bitmap bmp;
        bmp.format = scene::Bitmap::Format::RGBA8;
        bmp.bpp = 32;
        bmp.width = src->bitmap.levels[0].width, bmp.height = src->bitmap.levels[0].height;
        bmp.levels.push_back({bmp.width, bmp.height, 0, px.size()});
        bmp.data.assign(px.begin(), px.end());
        dst->bitmap = std::move(bmp);
    }

    float prop(const char* key, float def) {
        const Value v = getProp(ui.interp(), key);
        return v.isNumber() ? v.number() : def;
    }

    void drawItems(gfx::MaterialRenderer& r) {
        shown_ = shown();
        if (!view || shown_.empty()) return;
        const auto* start = view->find("help_bar_starting.mesh");
        const auto* strumStart = view->find("help_bar_strumbar.mesh");
        const auto* icon = view->find("help_bar.mesh") ? view->find("help_bar.mesh")->as<scene::Mesh>() : nullptr;
        const auto* strumIcon = view->find("help_bar_strum.mesh") ? view->find("help_bar_strum.mesh")->as<scene::Mesh>() : nullptr;
        const auto* text = view->find("help_bar.txt") ? view->find("help_bar.txt")->as<scene::Text>() : nullptr;
        if (!start || !icon || !text) return;
        const float buttonSpacing = prop("button_spacing", 35), textSpacing = prop("text_spacing", 30), strumSpacing = prop("strumbar_spacing", 70);
        // The items are laid out in the help bar's own space (helpbar.view,
        // parented to the metacam's camera), so they keep together and keep
        // their place on screen while a transition moves the camera. Before,
        // the pen moved along the world's x while the camera turned, and the
        // labels drifted against their icons by a few pixels on every screen
        // change (gd-backlog GD02-075) [I: GH2 positions the items from the
        // start meshes' places, 0x82299CD8 / 0x8229A8C0].
        const gfx::ScenePose& pose = view->pose();
        const auto parentWorld = [&](const scene::Object* o) {
            const scene::Trans* t = gfx::transOf(o);
            const scene::Object* parent = t && !t->parent.empty() && o->dir ? o->dir->resolve(t->parent) : nullptr;
            return parent && parent != o ? pose.world(parent) : scene::Xfm{};
        };
        const scene::Xfm space = parentWorld(start);
        scene::Xfm pen = pose.local(start);
        scene::Xfm strumPen = strumStart ? pose.local(strumStart) : pen;
        const scene::Xfm textLocal = pose.local(text);
        // The background (0x82299420, 0x82298E00, 0x82298E90) [C]: each item
        // starts with help_box_left at its icon; help_box_mid is stretched
        // under the icon's spacing and under the label's width (mesh width
        // from its first and third vertices); help_box_right closes it at the
        // label's end.
        const auto boxMesh = [&](const char* n) -> const scene::Mesh* {
            const auto* o = view->find(n);
            return o ? o->as<scene::Mesh>() : nullptr;
        };
        const scene::Mesh* boxMid = boxMesh("help_box_mid.mesh");
        const scene::Mesh* boxLeft = boxMesh("help_box_left.mesh");
        const scene::Mesh* boxRight = boxMesh("help_box_right.mesh");
        const auto box = [&](const scene::Mesh* m, const std::array<float, 3>& pos, float width) {
            if (!m) return;
            scene::Xfm at = pose.local(m);
            at.pos = pos;
            if (width > 0 && m->verts.size() > 2) {
                const float mw = m->verts[2].pos[0] - m->verts[0].pos[0];
                if (mw != 0)
                    for (int i = 0; i < 3; ++i) at.rot[size_t(i)] *= width / mw;
            }
            view->drawMeshAt(r, *m, nullptr, scene::compose(at, space));
        };
        int k = 0;
        for (const auto& [kind, token] : shown_) {
            scene::Xfm& p = kind == "strum" ? strumPen : pen;
            const bool button = kind == "fret1" || kind == "fret2" || kind == "fret3" || kind == "start";
            if (button || kind == "strum") {
                const scene::Mesh* m = kind == "strum" && strumIcon ? strumIcon : icon;
                const scene::Mat* mat = nullptr;
                if (m->dir) mat = m->dir->resolve<scene::Mat>("hb_" + kind + ".mat");
                // GH2 places a Copy of the icon mesh (its own rotation and
                // scale: help_bar_strum.mesh is 2 wide, 64 units) at the pen
                // (0x82299950 / 0x8229A818) [C]; drawn at the pen's own
                // transform, the strum bar was squeezed to half its width.
                scene::Xfm at = pose.local(m);
                at.pos = p.pos;
                const float spacing = kind == "strum" ? strumSpacing : buttonSpacing;
                box(boxMid, p.pos, spacing);
                box(boxLeft, p.pos, 0);
                view->drawMeshAt(r, *m, mat, scene::compose(at, space));
                p.pos[0] += spacing;
            }
            // The label: the template's orientation at the pen.
            scene::Xfm at = textLocal;
            at.pos = p.pos;
            const std::string label = ui.localize(token);
            const float boxW = view->templateWidth("hb" + std::to_string(k), *text, label);
            box(boxMid, p.pos, boxW);
            box(boxRight, {p.pos[0] + boxW, p.pos[1], p.pos[2]}, 0);
            const float w = view->drawTemplate(r, "hb" + std::to_string(k++), *text, label, scene::compose(at, space));
            p.pos[0] += w + textSpacing;
        }
    }

    std::vector<std::pair<std::string, std::string>> items_;
    std::vector<std::pair<std::string, std::string>> shown_;  // with the access buttons, as last drawn
};

// SelSongPanel (sel_song_panel): the song list's panel.
class SelSongPanelObj : public PanelObj {
public:
    SelSongPanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "SelSongPanel") {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "cache_song" || msg == "clear_cache") return r = Value::integer(0), true;
        return PanelObj::handleNative(in, msg, args, r);
    }
};

// SliderPanel: slider_selected (a slider is being changed).
class SliderPanelObj : public PanelObj {
public:
    SliderPanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "SliderPanel") {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "slider_selected") {
            bool any = false;
            for (const auto& [n, c] : components_) any = any || (c->isSlider() && c->sliderSelected);
            r = Value::integer(any ? 1 : 0);
            return true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
};

// EndGamePanel: the newspaper's headline (generate_headline 0x82291428).
class EndGamePanelObj : public PanelObj {
public:
    EndGamePanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "EndGamePanel") {}
    void enter() override {
        PanelObj::enter();
        // The newspaper photo: the picture GamePanel picked as the song
        // loaded (0x822CC730) becomes winner_photo<i>.tex (0x822CC9B0).
        const auto& photos = ui.session().winnerPhotos;
        if (view)
            for (size_t i = 0; i < photos.size(); ++i) view->setTexFile("winner_photo" + std::to_string(i) + ".tex", photos[i]);
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "generate_headline") {
            const std::string token = args.empty() ? "" : args[0].str();
            r = Value::string(generateHeadline(ui, token, std::vector<Value>(args.begin() + (args.empty() ? 0 : 1), args.end())));
            return true;
        }
        if (msg == "get_versus_spread") {
            // 0 close, 1 clear, 2 crushing [I: thresholds].
            const float a = args.size() > 0 ? args[0].number() : 0, b = args.size() > 1 ? args[1].number() : 0;
            const float hi = std::max(a, b), lo = std::min(a, b);
            const float f = hi > 0 ? (hi - lo) / hi : 0;
            r = Value::integer(f < 0.1f ? 0 : f < 0.3f ? 1 : 2);
            return true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
};

// FadePanel (fade_panel, fade.milo): start_fade fades the picture to black.
class FadePanelObj : public PanelObj {
public:
    FadePanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "FadePanel") {}
    void enter() override {
        fadeStart_ = -1;
        PanelObj::enter();
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "start_fade") {
            fadeStart_ = ui.nowMs();
            fadeLen_ = std::max(0.01f, args.empty() ? 1.0f : args[0].number()) * 1000.0f;
            r = Value::integer(0);
            return true;
        }
        if (msg == "fade_synth") return r = Value::integer(0), true;
        return PanelObj::handleNative(in, msg, args, r);
    }
    void draw() override {
        if (fadeStart_ >= 0) {
            const float a = float(std::clamp((ui.nowMs() - fadeStart_) / fadeLen_, 0.0, 1.0));
            ui.canvas().fillRect(0, 0, kScreenW, kScreenH, {0, 0, 0, Uint8(a * 255)});
            ui.canvas().flush();
        }
        PanelObj::draw();
    }

private:
    double fadeStart_ = -1, fadeLen_ = 1000;
};

// LagPanel (lag.milo): calculate_lag from the strums against the clicks.
class LagPanelObj : public PanelObj {
public:
    LagPanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "LagPanel") {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "calculate_lag") {
            // ($window $min_hits $hits $seconds): per click the nearest strum;
            // the mean offset (ms) of those within the window of the median [I].
            const float window = args.size() > 0 ? args[0].number() : 50;
            const int minHits = args.size() > 1 ? args[1].integerValue() : 7;
            std::vector<double> hits, clicks, d;
            if (args.size() > 2 && args[2].array)
                for (const Value& v : *args[2].array) hits.push_back(v.number());
            if (args.size() > 3 && args[3].array)
                for (const Value& v : *args[3].array) clicks.push_back(v.number());
            for (double c : clicks) {
                double best = 1e9;
                for (double h : hits)
                    if (std::fabs(h - c) < std::fabs(best)) best = h - c;
                if (std::fabs(best) < 0.4) d.push_back(best * 1000);
            }
            float lag = 1e6f;
            if (!d.empty()) {
                std::vector<double> s = d;
                std::sort(s.begin(), s.end());
                const double med = s[s.size() / 2];
                double sum = 0;
                int n = 0;
                for (double x : d)
                    if (std::fabs(x - med) <= window) sum += x, ++n;
                if (n >= minHits) lag = float(sum / n);
            }
            r = Value::real(lag);
            return true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
};

// TutorialPanel (`tutorial`, handler 0x0013ff68, enter 0x0013f9f8, poll
// 0x0013fb00) [C]:
// - play_vo <event>: config/sound.dta (tutorial (streaming_vo (volume dB)
//   (dir d) (events (<event> <file>...)))) -> d/<file>.mogg, the event's
//   files in turn (0x00140888). The VO player (0x0014cab0..0x0014cdc8):
//   play_vo is dropped only while the current stream is playing
//   (0x001407f0 -> 0x0014cc38, the stream's IsPlaying); otherwise the
//   current one (still loading, or paused) is stopped and replaced
//   (0x0014cb60 -> 0x0014caf8). The panel's poll (0x0013fb00 -> 0x00140910
//   -> 0x0014cc80), when neither panel nor VO is paused, starts a stream
//   that is ready and frees one that has played out. is_vo_playing is
//   "a stream exists" (0x0014cc70): loading, playing or paused. A stream is
//   ready on the poll after its request [I: the disc read's time].
//   reset_vo stops it.
// - start_tuning_mode <callback> / end_tuning_mode / is_tuning: the tuner
//   (0x0014cf88 .. 0x0014d6d8) reads player 0's guitar each poll: each fret
//   held lights t1_fret<n>.view (frame 1, else 0); a strum with one fret
//   held counts it (0x0014d468): sound s101<fret x 3 + min(count, 3)>
//   (the fret's other two stopped), fret_played <n> to the callback, and
//   at the third the fret is tuned (t1_fretcheck<n>.view shown, play_vo
//   tuning_hit_vo); a strum with two or more is miss_gtr. Every fret
//   counted three times ends the tuning (the frets' views back to 0).
// - is_missing_guitar: the port's controllers always play as a guitar, so
//   never [I: as game is_missing_controller].
// - start_hopo_train <mode> <callback> / end_hopo_train / is_hopo_training
//   (0x0013fe88, the trainer at +0xf8: start 0x0014dd80, poll 0x0014e550,
//   called from the panel's poll while on) [C]: tutorial_33's pull-offs
//   off the track. The sequence is green, red, yellow for kHammerOnTutorial
//   (1), yellow, red, green otherwise (kPullOffTutorial 2). Each poll the
//   held frets light t1_fret<n>.view (0x0014dfb0) and the highest held one
//   is the note. A strum on a held fret starts a try at its note; then,
//   within 1000 ms of the last note, a pull-off (the highest held fret
//   dropping below the note; mode 1: a hammer-on above it) plays the next
//   note, and in mode 2 a fret above the note ends the try. Each note
//   (0x0014e480 -> 0x0014e0b8) sends fret_played <n> to the callback, stops
//   the trainer's sounds and plays s2060<n>; while the try is good and the
//   note is the sequence's next, t1_fretcheck<n>.view shows (0x0014e300),
//   else the try is spoiled. A try's end fades the shown checks out
//   (t1_fret_check<n>.mnm frame + 4 per poll to 100, then hidden,
//   0x0014e370 / 0x0014e3a8). The whole sequence played counts a try:
//   hopo_hit to the callback; three (the sequence's length) end the
//   training with the frets' views back to 0. end_hopo_train stops the
//   sounds (0x0014dd28).
class TutorialPanelObj : public PanelObj {
public:
    TutorialPanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "TutorialPanel") {}
    void enter() override {
        PanelObj::enter();
        tuning_ = false, callback_ = nullptr;
        counts_ = {};
        hopo_ = false, hopoCb_ = nullptr;
        vo_ = Vo::None;
        loadVo();
    }
    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        if (paused) return;
        voPoll();
        if (hopo_) hopoPoll(dtMs);
        if (!tuning_) return;
        const unsigned frets = ui.host().playerFrets(0);
        const int strums = ui.host().playerStrums(0);
        int held = 0, fret = -1;
        for (int f = 0; f < 5; ++f) {
            const bool on = (frets >> f) & 1u;
            setFrame("t1_fret" + std::to_string(f + 1) + ".view", on ? 1.0f : 0.0f);
            if (on) ++held, fret = f;
        }
        if (strums != lastStrums_) {
            if (held == 1) hit(fret);
            else if (held >= 2) ui.playSfx("miss_gtr");
        }
        lastStrums_ = strums;
        if (std::all_of(counts_.begin(), counts_.end(), [](int c) { return c >= 3; })) {
            for (int f = 0; f < 5; ++f) setFrame("t1_fret" + std::to_string(f + 1) + ".view", 0);
            tuning_ = false;
        }
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "play_vo") return playVo(args.empty() ? std::string() : args[0].str()), true;
        // set_paused (tut_pause_screen's pause / resume): the voice-over
        // holds with the lesson [I: VoiceMgr paused with its panel].
        if (msg == "set_paused") {
            PanelObj::handleNative(in, msg, args, r);
            ui.host().pauseVoice(paused);
            return true;
        }
        if (msg == "is_vo_playing") return r = Value::integer(vo_ != Vo::None ? 1 : 0), true;
        if (msg == "reset_vo") return ui.host().stopVoice(), vo_ = Vo::None, true;
        if (msg == "start_tuning_mode") {
            if (!tuning_) lastStrums_ = ui.host().playerStrums(0);
            callback_ = !args.empty() && args[0].type == Value::Type::Object ? args[0].object : args.empty() ? nullptr : in.findObject(args[0].str());
            return tuning_ = true, true;
        }
        if (msg == "end_tuning_mode") return tuning_ = false, callback_ = nullptr, true;
        if (msg == "is_tuning") return r = Value::integer(tuning_ ? 1 : 0), true;
        if (msg == "start_hopo_train") {
            const int mode = args.empty() ? 0 : args[0].integerValue();
            ScriptObject* cb = args.size() > 1 ? (args[1].type == Value::Type::Object ? args[1].object : in.findObject(args[1].str())) : nullptr;
            if (!hopo_) hopoStart(mode);
            hopoCb_ = cb;
            return hopo_ = true, true;
        }
        if (msg == "end_hopo_train") {
            if (hopo_) hopoStopSounds();
            hopoCb_ = nullptr;
            return hopo_ = false, true;
        }
        if (msg == "is_hopo_training") return r = Value::integer(hopo_ ? 1 : 0), true;
        if (msg == "is_missing_guitar") return true;
        return PanelObj::handleNative(in, msg, args, r);
    }

private:
    void loadVo() {
        events_.clear();
        const DataNode* snd = ui.bootTree() ? ui.bootTree()->find("sound") : nullptr;
        const DataNode* t = snd ? snd->find("tutorial") : nullptr;
        const DataNode* vo = t ? t->find("streaming_vo") : nullptr;
        if (!vo) return;
        if (const DataNode* v = vo->find("volume"); v && v->children.size() > 1) volumeDb_ = v->floatAt(1);
        if (const DataNode* d = vo->find("dir"); d && d->children.size() > 1) dir_ = d->textAt(1);
        if (const DataNode* ev = vo->find("events"))
            for (size_t k = 1; k < ev->children.size(); ++k) {
                const DataNode& e = ev->children[k];
                if (!e.isList() || e.children.size() < 2 || !e.children[0].isText()) continue;
                Event& out = events_[e.children[0].s];
                for (size_t i = 1; i < e.children.size(); ++i)
                    if (e.children[i].isText()) out.files.push_back(e.children[i].s);
            }
    }
    void playVo(const std::string& name) {
        if (vo_ == Vo::Playing && !paused && ui.host().voicePlaying()) {
            ui.session().voiceDropped.push_back(name);
            return ui.logOnce("tutorial: dropping voice over " + name);
        }
        auto it = events_.find(name);
        if (it == events_.end() || it->second.files.empty()) return ui.logOnce("tutorial: no voice-over " + name);
        Event& e = it->second;
        e.next = (e.next + 1) % int(e.files.size());
        std::string file = e.files[size_t(e.next)];
        std::transform(file.begin(), file.end(), file.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (vo_ != Vo::None) ui.logOnce("tutorial: voice over " + voName_ + " replaced before it played by " + name);
        ui.host().stopVoice();
        vo_ = Vo::Loading, voName_ = name, voPath_ = dir_ + "/" + file + ".mogg";
        // The file layer puts the language in every path's /eng/ (0x82276048) [C].
        if (const size_t at = voPath_.find("/eng/"); at != std::string::npos) voPath_.replace(at + 1, 3, ui.interp().language);
    }
    // 0x0014cc80: a loading stream starts, a finished one is freed.
    void voPoll() {
        if (vo_ == Vo::Loading) {
            vo_ = ui.host().playVoice(voPath_, volumeDb_) ? Vo::Playing : Vo::None;
            if (vo_ == Vo::Playing) ui.session().voiceEvents.push_back(voName_);
        } else if (vo_ == Vo::Playing && !ui.host().voicePlaying()) {
            vo_ = Vo::None;
        }
    }
    void hit(int fret) {
        int& c = counts_[size_t(fret)];
        ++c;
        for (int l = 1; l <= 3; ++l) ui.host().stopSfx(sound(fret, l));
        ui.playSfx(sound(fret, std::min(c, 3)));
        if (callback_) ui.interp().send(callback_, "fret_played", {Value::integer(fret + 1)});
        if (c == 3) {
            if (PanelObj* p = ui.panel("tut_script"); p && p->view) p->view->setShowing("t1_fretcheck" + std::to_string(fret + 1) + ".view", true);
            playVo("tuning_hit_vo");
        }
        c = std::min(c, 3);
    }
    // The hopo trainer (0x0014dd80 / 0x0014e550, see above).
    void hopoStart(int mode) {
        hopoDone_ = 0;
        hopoMode_ = mode;
        hopoSeq_ = mode == 1 ? std::vector<int>{0, 1, 2} : std::vector<int>{2, 1, 0};
        hopoStrums_ = ui.host().playerStrums(0);
    }
    void hopoPoll(double dtMs) {
        const unsigned frets = ui.host().playerFrets(0);
        const int strums = ui.host().playerStrums(0);
        int top = -1;
        for (int f = 0; f < 5; ++f) {
            const bool on = (frets >> f) & 1u;
            setFrame("t1_fret" + std::to_string(f + 1) + ".view", on ? 1.0f : 0.0f);
            if (on) top = f;
        }
        hopoTimerMs_ += dtMs;
        if (strums != hopoStrums_) {
            if (hopoValid_) hopoFadeShown();
            if (top < 0) {
                hopoTrying_ = hopoValid_ = false;
            } else {
                hopoNext_ = 0, hopoValid_ = hopoTrying_ = true;
                hopoNote(top);
            }
            hopoTimerMs_ = 0;
        } else if (hopoTrying_) {
            if (hopoTimerMs_ > 1000) {
                hopoTrying_ = false;
                hopoSpoil();
            } else if (hopoMode_ == 1) {
                if (hopoNote_ < top) hopoNote(top);
            } else if (top >= 0 && top < hopoNote_) {
                hopoNote(top);
            } else if (hopoNote_ < top) {
                hopoTrying_ = false;
                hopoSpoil();
            }
        }
        hopoStrums_ = strums;
        // The checks fading out: + 4 frames per PS2 poll (60 Hz) [I: the poll rate].
        for (int f = 0; f < 5; ++f) {
            if (!hopoFading_[size_t(f)]) continue;
            const std::string mnm = "t1_fret_check" + std::to_string(f + 1) + ".mnm";
            const float frame = frameOf(mnm) + float(4.0 * dtMs / (1000.0 / 60.0));
            if (frame > 100) {
                hopoFading_[size_t(f)] = false;
                showCheck(f, false);
                setFrame(mnm, 0);
            } else {
                setFrame(mnm, frame);
            }
        }
        if (hopoValid_ && hopoNext_ == int(hopoSeq_.size())) {
            ++hopoDone_;
            hopoFadeShown();
            hopoValid_ = false;
            if (hopoCb_) ui.interp().send(hopoCb_, "hopo_hit", {});
        }
        if (hopoDone_ == int(hopoSeq_.size())) {
            for (int f = 0; f < 5; ++f) setFrame("t1_fret" + std::to_string(f + 1) + ".view", 0);
            hopo_ = false;
        }
    }
    void hopoNote(int fret) {
        hopoNote_ = fret;
        if (hopoCb_) ui.interp().send(hopoCb_, "fret_played", {Value::integer(fret + 1)});
        hopoStopSounds();
        ui.playSfx("s2060" + std::to_string(fret + 1));
        hopoTimerMs_ = 0;
        if (hopoValid_ && hopoNext_ < int(hopoSeq_.size()) && fret == hopoSeq_[size_t(hopoNext_)]) {
            setFrame("t1_fret_check" + std::to_string(fret + 1) + ".mnm", 0);
            showCheck(fret, true);
            hopoFading_[size_t(fret)] = false;
            ++hopoNext_;
        } else {
            hopoSpoil();
        }
    }
    void hopoSpoil() {
        hopoValid_ = false;
        hopoFadeShown();
    }
    void hopoFadeShown() {
        PanelObj* p = ui.panel("tut_script");
        for (int f = 0; f < 5; ++f)
            if (p && p->view && p->view->showing("t1_fretcheck" + std::to_string(f + 1) + ".view")) hopoFading_[size_t(f)] = true;
    }
    void hopoStopSounds() {
        for (int f = 1; f <= 5; ++f) ui.host().stopSfx("s2060" + std::to_string(f));
    }
    void showCheck(int fret, bool on) {
        if (PanelObj* p = ui.panel("tut_script"); p && p->view) p->view->setShowing("t1_fretcheck" + std::to_string(fret + 1) + ".view", on);
    }
    float frameOf(const std::string& obj) {
        PanelObj* p = ui.panel("tut_script");
        return p && p->view ? p->view->frame(obj) : 0.0f;
    }
    static std::string sound(int fret, int level) {
        char b[16];
        std::snprintf(b, sizeof b, "s101%02d", fret * 3 + level);
        return b;
    }
    void setFrame(const std::string& view, float frame) {
        if (PanelObj* p = ui.panel("tut_script"); p && p->view) p->view->setFrame(view, frame);
    }
    struct Event {
        std::vector<std::string> files;
        int next = -1;
    };
    std::map<std::string, Event> events_;
    std::string dir_;
    enum class Vo { None, Loading, Playing } vo_ = Vo::None;  // the VO player's stream (+0x3c)
    std::string voName_, voPath_;
    float volumeDb_ = 0;
    bool tuning_ = false;
    ScriptObject* callback_ = nullptr;
    std::array<int, 5> counts_{};
    int lastStrums_ = 0;
    // The hopo trainer: on (panel +0xf0), mode, sequence, callback (+0x1f4),
    // a try going (+0x68) and still good (+0x6c), its note (+0x70), next
    // sequence step (+0x74), tries done (+0x78), the time since the last
    // note (+0x88), the checks fading (+0xc4).
    bool hopo_ = false, hopoTrying_ = false, hopoValid_ = false;
    int hopoMode_ = 0, hopoNote_ = -1, hopoNext_ = 0, hopoDone_ = 0, hopoStrums_ = 0;
    std::vector<int> hopoSeq_;
    ScriptObject* hopoCb_ = nullptr;
    double hopoTimerMs_ = 0;
    std::array<bool, 5> hopoFading_{};
};

// StatsProvider: the endgame stats' practice sections list (none in
// quickplay).
class StatsProviderObj : public ListProvider {
public:
    using ListProvider::ListProvider;
    int numData() override { return 0; }
    std::string symbol(int) override { return {}; }
    void rows(std::vector<gfx::UiView::ListRow>& out, int, int& sel) override { out.clear(), sel = 0; }
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>&, Value& r) override {
        if (msg == "num_data") return r = Value::integer(0), true;
        return false;
    }
};

// CreditsPanel (credits.milo, 0x8229BDF8 / 0x8229BE88): config/credits.dta
// scrolls up through credits.lst, a row every scroll_time (1 s), over the
// credits music. Rows: ("A") center.txt, ("A" "B") title.txt + name.txt,
// ("A" "B" "C") centername.txt (0x8229B590) [C].
class CreditsPanelObj : public PanelObj {
public:
    CreditsPanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "CreditsPanel") {}
    void load() override {
        PanelObj::load();
        lines_.clear();
        try {
            // Audit 3 batch 5 (A3-032): Rock Band 2's credits are the
            // language's ui/<lang>/locale_credits.dta ("ROCK BAND 2 CREDITS",
            // Project Lead Kasson Crooker ...: the original's scroll);
            // config/credits.dta is the older Rock Band list [C data: both
            // files; I: which one the panel reads, from the original's text].
            // GD09_CREDITSFILE_LEGACY=1: config/credits.dta.
            static const bool fileLegacy = SDL_getenv("GD09_CREDITSFILE_LEGACY") != nullptr;
            // C14: The Beatles keep it under ui/locale/eng/gen/ (the RB2 path
            // was missing: no file, so config/credits.dtb, also missing, and
            // an empty scroll). GD09_CREDITSPATH_LEGACY=1: the RB2 path only.
            static const bool pathLegacy = SDL_getenv("GD09_CREDITSPATH_LEGACY") != nullptr;
            const char* locCredits = !pathLegacy && ui.data().exists("ui/locale/eng/gen/locale_credits.dtb") ? "ui/locale/eng/gen/locale_credits.dtb" : "ui/eng/gen/locale_credits.dtb";
            const DataNode root = scene::loadPlainDta(ui.data(), !fileLegacy && ui.data().exists(locCredits) ? locCredits : "config/gen/credits.dtb");
            for (const DataNode& l : root.children) {
                std::vector<std::string> v;
                for (const DataNode& c : l.children) v.push_back(c.isText() ? c.s : std::string());
                lines_.push_back(v);
            }
            if (SDL_getenv("GD09_UILOG")) {
                size_t firstText = 0;
                while (firstText < lines_.size() && (lines_[firstText].size() < 2)) ++firstText;
                SDL_Log("credits: %zu rows, the first with text %zu", lines_.size(), firstText);
            }
        } catch (const std::exception& e) {
            ui.logOnce(std::string("credits: ") + e.what());
        }
    }
    void enter() override {
        PanelObj::enter();
        pos_ = 0;
        ui.host().creditsMusic(true);
        if (ComponentObj* l = component("credits.lst")) l->selected = 0;
        update();
    }
    void exit() override {
        ui.host().creditsMusic(false);
        PanelObj::exit();
    }
    // [I] Port (universal_mechanisms.md 1.1.1): the original credits only
    // leave with back (red); here green, select, Start (Enter), a click or a
    // tap leave them too, as back does (the next poll, outside the routing).
    // C21: not Start: credits_screen's BUTTON_DOWN_MSG pauses on it (RESUME /
    // SKIP CREDITS) [C data]. GD09_CREDITSPAUSE_LEGACY=1: Start leaves too.
    bool buttonDown(int button, int player) override {
        if (button == kPad_X || button == kPad_Circle || (button == kPad_Start && pauseLegacy())) return leave_ = true;
        return PanelObj::buttonDown(button, player);
    }
    bool mouse(float x, float y, bool click) override {
        (void)x, (void)y;
        if (click) leave_ = true;
        return click;
    }
    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        if (!up) return;
        if (leave_) {
            leave_ = false;
            ui.buttonDown(kPad_Tri, 0);
            ui.buttonUp(kPad_Tri, 0);
            return;
        }
        if (paused_) return;  // C21: credits_screen's handle_pause
        const int before = int(pos_);
        // Audit 3 batch 5 (A3-032): the original scrolls 53 px/s at 720p,
        // ours a 45 px row a second (45.0 px/s): a row every 45/53 s [I:
        // measured, fa/nA/scroll.py over orig/nA_cred2]. Needs research: the
        // credits list's scroll rate in the data. GD09_CREDITSPEED_LEGACY=1: 1 s.
        static const double rowMs = SDL_getenv("GD09_CREDITSPEED_LEGACY") ? 1000.0 : 1000.0 * 45.0 / 53.0;
        pos_ = std::min(pos_ + float(dtMs / rowMs), float(std::max<size_t>(1, lines_.size()) - 1));
        if (ComponentObj* l = component("credits.lst"); l && int(pos_) != before) {
            l->selected = int(pos_);
            ui.route("component_scroll", {Value::obj(l)});
        }
        update();
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "num_lines") return r = Value::integer(int(lines_.size())), true;
        // C21: {credits_panel pause_panel TRUE|FALSE} (credits_screen's
        // handle_pause / handle_unpause) holds the scroll [C data: the
        // script; I: what it holds].
        if (msg == "pause_panel" && !pauseLegacy()) return paused_ = !args.empty() && args[0].truthy(), true;
        return PanelObj::handleNative(in, msg, args, r);
    }

private:
    void update() {
        if (!view) return;
        std::vector<gfx::UiView::ListRow> rows;
        // C21: the whole window, display_num (30) rows and the one coming in:
        // credits.lst's 30 slots of 25.5 reach above the screen, the visible
        // ones are its lower half, so the 32 empty rows before the title fill
        // the screen at the start and the title comes in from the bottom at
        // once (the original's at 3 s) [C data: display_num, the spacing; M:
        // xref4 x_credits_3s / 10s]. With 17 rows only the top slots (off
        // screen) were filled and the title first showed at about 22 s.
        // GD09_CREDITSROWS_LEGACY=1: 17 rows.
        static const int window = SDL_getenv("GD09_CREDITSROWS_LEGACY") ? 17 : 31;
        const int first = int(pos_);
        for (int i = first; i < int(lines_.size()) && i < first + window; ++i) {
            gfx::UiView::ListRow r;
            r.slot = float(i) - pos_;
            const auto& l = lines_[size_t(i)];
            // Rock Band's rows (config/credits.dtb): (heading t) (heading2 t)
            // (title_name title name) (centered t) (blank) (), drawn with
            // ui/resource list_credits.milo's heading / heading2 / left /
            // right / center labels [C data; I: which label each type uses].
            const std::string type = l.empty() ? std::string() : l[0];
            if (type == "heading") r.texts["heading.lbl"] = l.size() > 1 ? l[1] : "";
            else if (type == "heading2") r.texts["heading2.lbl"] = l.size() > 1 ? l[1] : "";
            else if (type == "title_name") r.texts["left.lbl"] = l.size() > 1 ? l[1] : "", r.texts["right.lbl"] = l.size() > 2 ? l[2] : "";
            else if (type != "blank" && l.size() > 1) r.texts["center.lbl"] = l[1];
            // GH2's (gd-game-02) positional rows.
            if (l.size() == 1) r.texts["center.txt"] = l[0];
            if (l.size() == 2) r.texts["title.txt"] = l[0], r.texts["name.txt"] = l[1];
            if (l.size() == 3) r.texts["centername.txt"] = l[1];
            rows.push_back(std::move(r));
        }
        view->setList("credits.lst", std::move(rows), -1);
    }
    static bool pauseLegacy() {
        static const bool v = SDL_getenv("GD09_CREDITSPAUSE_LEGACY") != nullptr;
        return v;
    }
    std::vector<std::vector<std::string>> lines_;
    float pos_ = 0;
    bool leave_ = false, paused_ = false;
};

// Screens: GHScreen and its relatives.
class GenericScreen : public ScreenObj {
public:
    using ScreenObj::ScreenObj;
};

// C35 (GAP-001): RB2's first boot (a fresh save). The original, after the
// title's Start (docs/spec/gd09_menu_motion.md "Boot dialogs"; captures
// cache_to_main, settings_to_main, howto_to_main, calib_to_main): "Searching
// for Rock Band 2 Song Cache...", "No Rock Band 2 Song Cache was found ...
// CHOOSE STORAGE DEVICE / CONTINUE WITHOUT ROCK BAND 2 SONG CACHE", the
// audio/video settings ("No Rock Band 2 audio/video settings found ...
// CREATE AUDIO/VIDEO SETTINGS / CONTINUE WITHOUT SAVING"), then "How to
// navigate using your Guitar Controller" (first_time_instrument_screen) and
// the calibration notice (first_time_screen). The dialogs are save_screen's
// update_* handlers over saveload_dialog_panel and splash.dta's
// MAYBE_SHOW_NEXT_FIRST_TIME_SCREEN [C data]; the SaveScreen state machine
// that sequences them is not in the data [I]: here search (1.5 s) > not
// found (choice) > write (1 s, when "create" is chosen) for the song cache,
// then the same for the audio/video settings, then saveload_all_complete.
// Adapted for PC: there is no storage device to choose - CHOOSE STORAGE
// DEVICE creates the data in the port's save folder, CONTINUE WITHOUT goes
// on; the flow runs once (a "first_run_done" file next to the save).
// GD09_FIRST_RUN=0: never; =1: even under a walk test (which skips it).
class SaveScreenObj : public ScreenObj {
public:
    using ScreenObj::ScreenObj;
    static bool& showFlag(int i) {  // drum, guitar, vocals, calibrate (this session's first run)
        static bool f[4] = {false, false, false, false};
        return f[i];
    }
    std::string markerPath() const {
        const std::string& save = ui.savePath();
        const size_t slash = save.find_last_of('/');
        return (slash == std::string::npos ? std::string(".") : save.substr(0, slash)) + "/first_run_done";
    }
    bool firstRun() const {
        const char* env = SDL_getenv("GD09_FIRST_RUN");
        if ((env && env[0] == '0') || ui.headless() || ui.savePath().empty()) return false;
        if (FILE* f = std::fopen(markerPath().c_str(), "rb")) return std::fclose(f), false;
        return true;
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "is_reason_to_autoload") {
            active_ = firstRun();
            SDL_Log("ui: first boot %s (%s)", active_ ? "yes: the song cache / audio-video settings dialogs" : "no", markerPath().c_str());
            if (active_) {
                const int kind = ui.host().controllerType(0);  // kControllerDrum 0, Guitar 1, Vocals 2
                for (int i = 0; i < 4; ++i) showFlag(i) = false;
                showFlag(kind == 0 ? 0 : kind == 2 ? 2 : 1) = true;
                showFlag(3) = true;
                state_ = State::None;
            }
            return r = Value::integer(active_ ? 1 : 0), true;
        }
        static const char* const kKinds[4] = {"drum", "guitar", "vocals", "calibrate"};
        for (int i = 0; i < 4; ++i) {
            if (msg == std::string("show_first_time_") + kKinds[i]) return r = Value::integer(showFlag(i) ? 1 : 0), true;
            if (msg == std::string("clear_first_time_") + kKinds[i]) return showFlag(i) = false, r = Value::integer(0), true;
        }
        if (msg == "port_poll") return step(), r = Value::integer(0), true;
        // saveload.dta's set_username / setup_3btn: no gamertag or user lock on PC.
        if (msg == "get_dialog_title") return r = Value::string(""), true;
        if (msg == "lock_to_current_user" || msg == "restore_user_lock") return r = Value::integer(0), true;
        return ScreenObj::handleNative(in, msg, args, r);
    }
    void nativeEntered() override {
        if (!active_ || state_ != State::None) return;
        polled_ = false;
        go(State::CacheSearch);
    }
    bool routeNative(const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (!active_ || msg != "component_select" || args.empty()) return false;
        const std::string c = args[0].type == Value::Type::Object && args[0].object ? args[0].object->name() : args[0].str();
        const bool opt1 = c == "option1.btn";
        if (state_ == State::CacheNotFound) go(opt1 ? State::CacheWrite : State::OptionsSearch);
        else if (state_ == State::OptionsNotFound) go(opt1 ? State::OptionsWrite : State::Done);
        else return false;
        r = Value::integer(1);
        return true;
    }

private:
    enum class State { None, CacheSearch, CacheNotFound, CacheWrite, OptionsSearch, OptionsNotFound, OptionsWrite, Done };
    bool active_ = false;
    State state_ = State::None;
    double since_ = 0;
    bool polled_ = false;
    void go(State s) {
        state_ = s, since_ = ui.nowMs();
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: first boot step %d at %.0f ms", int(s), ui.nowMs());
        switch (s) {
            case State::CacheSearch: ui.callScript(this, "update_song_cache_search"); break;
            case State::CacheNotFound: ui.callScript(this, "update_song_cache_not_found"); break;
            case State::CacheWrite: ui.callScript(this, "update_song_cache_write"); break;
            case State::OptionsSearch: ui.callScript(this, "update_global_options_search"); break;
            case State::OptionsNotFound: ui.callScript(this, "update_global_options_not_found"); break;
            case State::OptionsWrite: ui.callScript(this, "update_global_options_write"); break;
            case State::Done: {
                if (FILE* f = std::fopen(markerPath().c_str(), "wb")) std::fputs("1\n", f), std::fclose(f);
                active_ = false;
                if (ScriptObject* a = ui.interp().findObject("first_time_autoload_screen")) ui.callScript(a, "save_load_all_complete_msg");
                ui.callScript(this, "on_done");
                break;
            }
            default: break;
        }
    }
    void step() {
        if (!active_) return;
        if (!polled_) polled_ = true, since_ = ui.nowMs();  // the search counts from the screen up
        const double t = ui.nowMs() - since_;
        if (state_ == State::CacheSearch && t >= 1500) go(State::CacheNotFound);
        else if (state_ == State::CacheWrite && t >= 1000) go(State::OptionsSearch);
        else if (state_ == State::OptionsSearch && t >= 1500) go(State::OptionsNotFound);
        else if (state_ == State::OptionsWrite && t >= 1000) go(State::Done);
    }
};

}  // namespace

bool rb2Helpbar(UiManager& ui, const Value* config, bool* hasSlots) {
    auto* h = dynamic_cast<HelpBarPanelObj*>(ui.panel("helpbar"));
    if (!h || !h->rb2()) return false;
    if (config) h->setConfig(*config);
    if (hasSlots) *hasSlots = h->hasSlots();
    return true;
}

std::string rb2HelpbarText(UiManager& ui) {
    auto* h = dynamic_cast<HelpBarPanelObj*>(ui.panel("helpbar"));
    if (!h || !h->rb2()) return {};
    std::string out;
    for (const auto& [slot, token] : h->config()) out += (out.empty() ? "" : ",") + slot + "=" + ui.localize(token);
    return out;
}

void setHelpbarDisplay(UiManager& ui, const Value& display) {
    if (auto* h = dynamic_cast<HelpBarPanelObj*>(ui.panel("helpbar"))) h->setDisplay(display);
}

std::string generateHeadline(UiManager& ui, const std::string& token, const std::vector<Value>& slots) {
    std::string s = ui.localize(token);
    const auto slot = [&](const std::string& key) -> std::string {
        for (const Value& v : slots)
            if (v.type == Value::Type::Array && v.array && v.array->size() >= 2 && (*v.array)[0].str() == key)
                return ui.interp().evalValue((*v.array)[1]).str();  // ({localize {random_elem ...}}) evaluated here
        return {};
    };
    const std::pair<const char*, std::string> keys[] = {
        {"{GH_ADJ}", slot("adj")}, {"{GH_NOUN}", slot("noun")}, {"{GH_VERB}", slot("verb")}, {"{GH_VERB_PAST}", slot("verb_past")},
        {"{GH_WIN_PHRASE}", slot("win_phrase")}, {"{GH_NUM}", slot("num")}, {"{GH_VS_VERB}", slot("vs_verb")},
        {"{GH_VS_NOUN}", slot("vs_noun")}, {"{GH_VENUE}", ui.localize(ui.session().venue)},
        {"{GH_BAND}", ui.career().profiles[0].inUse ? ui.career().profiles[0].name : std::string()}};
    for (const auto& [k, v] : keys)
        for (size_t p = s.find(k); p != std::string::npos; p = s.find(k, p + v.size())) s.replace(p, std::strlen(k), v);
    return s;
}

const std::vector<std::string>& knownClasses() {
    static const std::vector<std::string> k = {
        "GHScreen", "UIScreen", "MultiSelectScreen", "TrackBudgetScreen", "GHPanel", "UIPanel", "MetaPanel", "HelpBarPanel",
        "SelSongPanel", "SliderPanel", "EndGamePanel", "FadePanel", "GamePanel", "HudPanel", "TrackPanel", "TrackMaskPanel",
        "MidiLoaderPanel", "LagPanel", "CreditsPanel", "StatsProvider", "MultiSelectPanel", "GuitarDisplayPanel", "CharsysPanel",
        "GuitarSelectPanel", "StorePanel", "MultiCharSelPanel", "MultiSelectListPanel", "TutorialPanel", "GamepadPanel", "EnhancedPanel", "CustomSongsPanel",
        // Rock Band's panel classes (ui/*.dta {new ...}) [C data]; the ones
        // with no class of their own yet are plain panels, logged (GD09-005).
        "MultiFocusScreen", "MoviePanel", "DialogPanel", "SessionPanel", "PreloadPanel", "LoadingPanel", "CharSelectPanel",
        "CharLoadingPanel", "H2HEndGamePanel", "WorldMapPanel", "BandCreatePanel", "BandProfilePanel", "NextSongPanel",
        "GameTimePanel", "CharProfilePanel", "AudioLatencyPanel", "TutorialBackgroundPanel", "TutorialTVScreenPanel",
        "TutorialTVOverlayPanel", "DrumTutorialPanel", "GuitarTutorialPanel", "VocalsTutorialPanel", "DrumTrainerPanel",
        "PracticeBackgroundPanel", "PracticePanel", "CharPanel", "PatchSelectPanel", "OutfitGroupPanel", "OutfitConfigPanel",
        "OutfitPanel", "CharCreatorPanel", "PatchPanel", "BandLineupPanel",
        // Rock Band 2's classes (ui/**/*.dta {new ...}) [C data]: BandScreen is its
        // screen class (343 screens); the others with no class of their own yet are
        // plain screens / panels, logged with GD09_UILOG.
        "BandScreen", "AutoloadScreen", "SigninScreen", "SaveScreen", "MatchmakingScreen", "EventDialogPanel",
        "NetworkBusyPanel", "ContentLoadingPanel", "PassiveMessagesPanel", "MainPanel", "SessionFindingPanel",
        "SongSyncPanel", "HeldButtonPanel", "TourChallengeTierPanel", "TourChallengePanel", "TourChallengeDetailsPanel",
        "TexLoadPanel", "BandSelectPanel", "TourChallengeCompletePanel", "BotbPanel", "BotbNewsFeedPanel",
        "CalibrationPanel", "StoreUnloadPanel", "StoreUIPanel", "StoreMainPanel", "StoreHeldButtonPanel", "JukeboxPanel",
        // The Beatles: Rock Band's classes (ui/**/*.dta {new ...}) [C data]: plain
        // panels until they have classes of their own, so their screens open
        // (QUICKPLAY's matchmaking_screen is a MicInputPanel's).
        "MicInputPanel", "SongSelectPanel", "AccomplishmentPanel", "CalibrationWelcomePanel", "DrumTrainerLoopPanel",
        "FreestylePanel", "RetryAudioPanel", "StoryChapterChallengeSelectPanel", "StoryChapterListPanel",
        "StoryChapterSetCompletePanel", "StoryChapterSongSelectPanel", "StoryMediaPanel", "StoryMemorabiliaPanel",
        "StoryMusicPanel", "StoryPrizePanel", "SyncGameStartPanel", "VoiceoverPanel"};
    return k;
}

// C15: The Beatles' SongSelectPanel natives the song list's help bar asks
// (song_select.dta update_helpbar: get_prefer_bass_leaderboard /
// get_prefer_harmony_leaderboard pick SHOW BASS SCORES or SHOW GUITAR SCORES
// ...; toggle_leaderboard_scoretype flips it on kAction_ShellOption) [C data:
// the messages; I: a flag per player kind, the mini leaderboard itself is not
// drawn]. They were unhandled. GD09_SONGSELPANEL_LEGACY=1: a plain panel.
class SongSelectPanelObj : public PanelObj {
public:
    SongSelectPanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "SongSelectPanel") {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "get_prefer_bass_leaderboard") return r = Value::integer(bass_ ? 1 : 0), true;
        if (msg == "get_prefer_harmony_leaderboard") return r = Value::integer(harmony_ ? 1 : 0), true;
        if (msg == "toggle_leaderboard_scoretype") {
            if (ui.host().controllerType(0) == 2) harmony_ = !harmony_;
            else bass_ = !bass_;
            return r = Value::integer(0), true;
        }
        if (msg == "new_leaderboard_selection") return r = Value::integer(0), true;
        return PanelObj::handleNative(in, msg, args, r);
    }

private:
    bool bass_ = false, harmony_ = false;
};

std::unique_ptr<ScriptObject> makeClassObject(UiManager& ui, const std::string& cls, const std::string& name) {
    if (auto m = makeMultiClass(ui, cls, name)) return m;
    if (auto rb = makeRbMetaClass(ui, cls, name)) return rb;  // Rock Band's meta panels (ui/rb_meta.cpp)
    if (auto m = makeRb2MainPanel(ui, cls, name)) return m;  // Rock Band 2's main menu (ui/rb2_main_panel.cpp)
    if (cls == "GHScreen" || cls == "UIScreen" || cls == "TrackBudgetScreen" || cls == "MultiFocusScreen" || cls == "BandScreen" ||
        cls == "AutoloadScreen" || cls == "SigninScreen" || cls == "SaveScreen" || cls == "MatchmakingScreen") {
        if (cls == "SaveScreen") return std::make_unique<SaveScreenObj>(ui, name, cls);  // C35 (GAP-001)
        return std::make_unique<GenericScreen>(ui, name, cls);
    }
    if (auto g = makeGameClass(ui, cls, name)) return g;
    if (auto c = chars::makeClass(ui, cls, name)) return c;
    if (auto c = store::makeClass(ui, cls, name)) return c;
    if (cls == "MetaPanel") return std::make_unique<MetaPanelObj>(ui, name);
    if (cls == "MoviePanel") return std::make_unique<MoviePanelObj>(ui, name);
    // RB's PreloadPanel (ui/loading.dta): the song's files are read from the
    // disc as the song loads, so the preload always succeeds [I].
    if (cls == "PreloadPanel") {
        struct PreloadPanelObj : PanelObj {
            using PanelObj::PanelObj;
            bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
                if (msg == "clear_cache") return r = Value::integer(0), true;  // nothing cached
                return PanelObj::handleNative(in, msg, args, r);
            }
        };
        auto p = std::make_unique<PreloadPanelObj>(ui, name, cls);
        p->props["preload_ok"] = Value::integer(1);
        return p;
    }
    if (cls == "HelpBarPanel") return std::make_unique<HelpBarPanelObj>(ui, name);
    if (cls == "SelSongPanel") return std::make_unique<SelSongPanelObj>(ui, name);
    if (cls == "SliderPanel") return std::make_unique<SliderPanelObj>(ui, name);
    if (cls == "EndGamePanel") return std::make_unique<EndGamePanelObj>(ui, name);
    if (cls == "FadePanel") return std::make_unique<FadePanelObj>(ui, name);
    if (cls == "LagPanel") return std::make_unique<LagPanelObj>(ui, name);
    if (cls == "TutorialPanel") return std::make_unique<TutorialPanelObj>(ui, name);
    if (cls == "CreditsPanel") return std::make_unique<CreditsPanelObj>(ui, name);
    if (cls == "StatsProvider") return std::make_unique<StatsProviderObj>(name, cls);
    if (cls == "GamepadPanel") return makeGamepadPanel(ui, name);
    if (cls == "EnhancedPanel") return makeEnhancedPanel(ui, name);
    if (cls == "CustomSongsPanel") return makeCustomSongsPanel(ui, name);
    if (cls == "SongSelectPanel" && !SDL_getenv("GD09_SONGSELPANEL_LEGACY")) return std::make_unique<SongSelectPanelObj>(ui, name);
    // GHPanel / UIPanel, and the classes of screens outside quickplay
    // (multiplayer, tutorials: later milestones) as plain panels.
    if (std::find(knownClasses().begin(), knownClasses().end(), cls) != knownClasses().end())
        return std::make_unique<PanelObj>(ui, name, cls);
    return nullptr;
}

void registerUiClasses(UiManager& ui, Interp& interp) {
    for (const std::string& cls : knownClasses())
        interp.registerClass(cls, [&ui, cls](Interp&, const std::string& name, const DataNode&) {
            auto o = makeClassObject(ui, cls, name);
            if (o) ui.madeObjects().push_back(o.get());
            return o;
        });
}

}  // namespace ui
