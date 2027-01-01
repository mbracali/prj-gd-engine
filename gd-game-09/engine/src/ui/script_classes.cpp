// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The UI's script objects: panel components, UIPanel / PanelDir and GHScreen.
#include <SDL3/SDL.h>

#include <algorithm>
#include <functional>
#include <cmath>
#include <cstdlib>
#include <cctype>
#include <unordered_map>
#include <utility>

#include "data/game_data.h"
#include "game/song_db.h"
#include <vector>

#include "render/rb_prop_anim.h"
#include "render/scene_gpu.h"
#include "scene/milo.h"
#include "scene/ui_objects.h"
#include "script/tasks.h"
#include "ui/natives.h"
#include "ui/sfx_args.h"
#include "ui/ui_host.h"
#include "ui/ui_objects.h"
#include "ui/rb_multifocus.h"
#include "data/bytes.h"
#include "scene/objects.h"
#include "scene/world_objects.h"

std::string formatValues(const std::string& fmt, const std::vector<Value>& args);  // script/script_builtins.cpp

namespace ui {

namespace {

std::string nameOf(const Value& v) { return v.type == Value::Type::Object && v.object ? v.object->name() : v.str(); }

bool isDirection(int b) { return b == kPad_DUp || b == kPad_DDown || b == kPad_DLeft || b == kPad_DRight; }

// (key value...) arrays among a message's arguments ({x animate (period 1) (range 0 10)}).
const Value* option(const std::vector<Value>& args, const char* key) {
    for (const Value& a : args)
        if (a.type == Value::Type::Array && a.array && !a.array->empty() && (*a.array)[0].isText() && (*a.array)[0].s == key)
            return &a;
    return nullptr;
}

float optionNumber(const std::vector<Value>& args, const char* key, size_t idx, float def) {
    const Value* o = option(args, key);
    return o && o->array->size() > idx && (*o->array)[idx].isNumber() ? (*o->array)[idx].number() : def;
}

}  // namespace

// ---------------------------------------------------------------- components

ComponentObj::ComponentObj(PanelObj* p, const scene::Object* o, const std::string& name)
    : ScriptObject(name, o ? o->cls : "Component"), panel(p), object(o), key(name) {
    if (isTextEntry()) initTextEntry();
}

bool ComponentObj::isButton() const { return object && (object->as<scene::BandButton>() || object->cls == "UIButton"); }
bool ComponentObj::isList() const { return object && object->as<scene::UIList>(); }
bool ComponentObj::isSlider() const { return object && object->as<scene::BandSlider>(); }
bool ComponentObj::isCheck() const { return object && object->as<scene::CheckBox>(); }
bool ComponentObj::isTextEntry() const { return object && object->as<scene::BandTextEntry>(); }

scene::UiState ComponentObj::state() const {
    if (panel->isDisabled(key)) return scene::UiState::Disabled;
    if (panel->selecting == key || (isSlider() && sliderSelected)) return scene::UiState::Selecting;
    if (!scope.empty()) {
        auto f = panel->scopeFocus.find(scope);
        return f != panel->scopeFocus.end() && f->second == name() ? scene::UiState::Focused : scene::UiState::Normal;
    }
    return panel->focus == name() ? scene::UiState::Focused : scene::UiState::Normal;
}

void ComponentObj::setState(scene::UiState s) {
    if (s == scene::UiState::Disabled) panel->disable(key, kPad_DDown);
    else if (panel->isDisabled(key)) panel->enable(key);
    if (s == scene::UiState::Focused) {
        if (scope.empty()) panel->setFocus(name(), false);
        else panel->setScopeFocus(scope, name(), false);
    }
    panel->applyStates();
}

void ComponentObj::setText(const std::string& s) {
    if (panel->view) panel->view->setText(key, s);
    if (isTextEntry()) entered = s, updateTextEntry();
}

void ComponentObj::initTextEntry() {
    // The type's (characters ...) and (length n) (ui_objects.dta BandTextEntry types).
    if (!panel || !object) return;
    const DataNode* types = nullptr;
    if (const DataNode* objs = panel->ui.bootTree() ? panel->ui.bootTree()->find("objects") : nullptr)
        if (const DataNode* cls = objs->find("BandTextEntry")) types = cls->find("types");
    std::string type = object->header.type.empty() ? "default" : object->header.type;
    if (const DataNode* t = types ? types->find(type) : nullptr) {
        if (const DataNode* c = t->find("characters"); c && c->children.size() > 1 && c->children[1].isText()) charset = c->children[1].s;
        if (const DataNode* l = t->find("length"); l && l->children.size() > 1) maxLength = l->intAt(1);
    }
    if (charset.empty()) charset = "A";
    updateTextEntry();
}

void ComponentObj::updateTextEntry() {
    if (!panel->view) return;
    const bool canPick = !done && int(entered.size()) < maxLength;
    panel->view->setTextEntry(key, entered, canPick ? std::string(1, charset[size_t(charIndex) % charset.size()]) : "", done);
}

void ComponentObj::refreshList() {
    if (!panel->view || !provider) return;
    if (auto* p = dynamic_cast<ListProvider*>(provider)) {
        std::vector<gfx::UiView::ListRow> rows;
        int selRow = 0;
        p->rows(rows, selected, selRow);
        panel->view->setList(key, std::move(rows), selRow);
    }
}

// BandTextEntry's key message (0x82143880) [C]: backspace removes the last
// character; 0x20..0x7E, upper-cased, adds it when the font has it (here:
// the entry's character set) and the name has room; anything else is
// component_bad_selection.
bool ComponentObj::keyChar(int code) {
    if (!isTextEntry() || done) return false;
    UiManager& ui = panel->ui;
    if (code == 8 && !entered.empty()) {
        entered.pop_back();
        updateTextEntry();
        ui.route("char_removed", {});
        return true;
    }
    if (code >= 0x20 && code < 0x7f) {
        const char c = char(code >= 'a' && code <= 'z' ? code - 0x20 : code);
        if (charset.find(c) != std::string::npos || c == ' ') {
            if (int(entered.size()) < maxLength) {
                entered += c;
                updateTextEntry();
                ui.route("char_added", {});
            }
            return true;
        }
    }
    ui.route("component_bad_selection", {});
    return true;
}

bool ComponentObj::buttonDown(int button, int player) {
    UiManager& ui = panel->ui;
    if (isTextEntry()) {
        // BandTextEntry (0x821433B0) [C]: kPad_X adds the picked character,
        // kPad_Tri removes the last one, up / down pick, Start finishes.
        if (done) return true;
        const Value self = Value::obj(this);
        if (button == kPad_X) {
            if (int(entered.size()) >= maxLength) return ui.route("component_bad_selection", {}), true;
            entered += charset[size_t(charIndex) % charset.size()];
            updateTextEntry();
            ui.route("char_added", {});
            return true;
        }
        if (button == kPad_Tri) {
            if (entered.empty()) return ui.route("component_bad_selection", {}), true;
            entered.pop_back();
            updateTextEntry();
            ui.route("char_removed", {});
            return true;
        }
        if (button == kPad_DUp || button == kPad_DDown) {
            if (int(entered.size()) >= maxLength - 1 + 1) return ui.route("component_bad_selection", {}), true;
            const int n = int(charset.size());
            charIndex = ((charIndex + (button == kPad_DDown ? 1 : -1)) % n + n) % n;
            updateTextEntry();
            ui.route("component_scroll", {self});
            return true;
        }
        if (button == kPad_Start) {
            done = true;
            updateTextEntry();
            ui.route("text_entry", {self, Value::string(entered)});
            return true;
        }
        return false;
    }
    if (isList()) {
        auto* p = dynamic_cast<ListProvider*>(provider);
        const int n = p ? p->numData() : 0;
        // A3-070: a swatch row runs across (resource/swatch.milo's arrows left
        // and right; the original's CHOOSE MAIN COLOR moves on left / right)
        // [I]: left / right step it as up / down. GD09_SWATCHNAV_LEGACY=1: up / down only.
        if (object && object->cls == "BandSwatch" && (button == kPad_DLeft || button == kPad_DRight) && !SDL_getenv("GD09_SWATCHNAV_LEGACY"))
            button = button == kPad_DRight ? kPad_DDown : kPad_DUp;
        // Audit 3 rules 4 §4.2: a list laid out across (challenges.lst,
        // (vertical FALSE)) steps on right and down, back on left and up [M r63].
        // GD09_HLISTNAV_LEGACY=1: up / down only.
        static const bool hnavLegacy = SDL_getenv("GD09_HLISTNAV_LEGACY") != nullptr;
        if (!hnavLegacy && (button == kPad_DLeft || button == kPad_DRight) && panel && panel->view && object && panel->view->listAcross(*object))
            button = button == kPad_DRight ? kPad_DDown : kPad_DUp;
        if (button == kPad_DUp || button == kPad_DDown) {
            if (n <= 0) return true;
            int next = selected + (button == kPad_DDown ? 1 : -1);
            const auto* l = object->as<scene::UIList>();
            // Audit 3 rules6 §6.2 [M: r65 vo3.png]: a spin list (laid out
            // across, arrow_showing kListOnlyFocused: Vocal Options' VOCAL
            // STYLE) runs round: Right on "Scrolling", the last row, shows
            // "Static". Before it stopped at the end (Right did nothing).
            // GD09_SPINWRAP_LEGACY=1: stops.
            static const bool spinWrapLegacy = SDL_getenv("GD09_SPINWRAP_LEGACY") != nullptr;
            const bool spinWrap = !spinWrapLegacy && l->arrowShowing == 1 && panel && panel->view && panel->view->listAcross(*object);
            if (l->circular || spinWrap || (p && p->wrapsNav()) || (object->cls == "BandSwatch" && !SDL_getenv("GD09_SWATCHNAV_LEGACY"))) next = (next % n + n) % n;  // A3-070: the swatches run round
            next = std::clamp(next, 0, n - 1);
            // A3-112: a list's section header rows ("hdr:", the lobby's MY
            // BAND MEMBERS) are stepped over. GD09_CHARROWS_LEGACY=1: landed on.
            if (p && !SDL_getenv("GD09_CHARROWS_LEGACY")) {
                const int dir = button == kPad_DDown ? 1 : -1;
                int k = next;
                // ... and the band list's profile header ("Tester's Bands", not selectable).
                const auto header = [&](int i) {
                    const std::string sym = p->symbol(i);
                    return sym.rfind("hdr:", 0) == 0 || (sym == "profile_header" && !p->active(i));
                };
                while (k >= 0 && k < n && header(k)) k += dir;
                next = k >= 0 && k < n ? k : selected;
            }
            if (next != selected) {
                selected = next;
                refreshList();
                ui.route("component_scroll", {Value::obj(this)});
            }
            return true;
        }
        if (button == kPad_X && state() == scene::UiState::Focused) {
            if (p && selected >= 0 && selected < n && !p->active(selected)) return true;  // an inactive row [I: not chosen]
            return panel->selectStart(this, button, player), true;
        }
        return false;
    }
    if (isSlider()) {
        // RB's scripts give a slider the focus while it is set
        // (options_audio.dta / charcreator.dta: <x>.btn -> set_focus <x>.sld,
        // kPad_X confirms): left / right move a focused one [I: RB's
        // UISlider ButtonDown not read].
        const bool focusedMove = !sliderSelected && (button == kPad_DLeft || button == kPad_DRight) && state() == scene::UiState::Focused;
        if (sliderSelected || focusedMove) {
            if (isDirection(button)) {
                const int d = button == kPad_DUp || button == kPad_DRight ? 1 : -1;
                const int next = std::clamp(current + d, 0, std::max(0, steps - 1));
                if (next != current) {
                    current = next;
                    if (panel->view) panel->view->setSlider(key, current, steps);
                    ui.callScript(panel, "slider_start_msg", {Value::obj(this)});
                    // The scroll message (charcreator.dta's SCROLL_MSG sets
                    // the weight / height from {weight.sld frame}) [C data; I:
                    // RB's UISlider sends it as a list scrolls].
                    ui.route("component_scroll", {Value::obj(this)});
                }
                return true;
            }
            if (button == kPad_X) {
                sliderSelected = false;
                panel->applyStates();
                return true;
            }
            if (button == kPad_Tri) {
                ui.callScript(panel, "slider_select_cancel", {Value::obj(this)});
                sliderSelected = false;
                if (panel->view) panel->view->setSlider(key, current, steps);
                panel->applyStates();
                return true;
            }
            return true;
        }
        if (button == kPad_X && state() == scene::UiState::Focused) {
            sliderSelected = true;
            panel->applyStates();
            ui.route("component_select_start", {Value::obj(this), Value::integer(button), Value::integer(player)});
            return true;
        }
        return false;
    }
    if ((isButton() || isCheck() || (object && object->as<scene::UIPicture>())) && button == kPad_X && state() == scene::UiState::Focused)
        return panel->selectStart(this, button, player), true;
    return false;
}

bool ComponentObj::handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) {
    // RB: milo objects the scripts poke that the port does not animate
    // (EventTrigger trigger, PostProc select, the ending bonus reset,
    // TrackDir practice_reset) [I], logged once.
    // The vocal track's directory (track_paneldir.dta milo_apply, the tutorials) [I: its display options not done].
    if (msg == "set_configuration" || msg == "set_enable_vocals_options" || msg == "get_display_mode") return r = Value::integer(0), true;
    // C27: a UITrigger's trigger plays its anims (EventTrigger::Trigger):
    // fx_panel.dta's choose_movie picks one of fx_widescreen.milo's
    // movie_09 / 15 / 17.trg, each playing its Movie (the flash over the
    // fade through black) [C data]. GD09_FXMOVIES_OFF=1: a stub, as before.
    // C10: play_end_of_anims (endgame_helpers.dta: disable_harmony_grid.trg,
    // the results' vocal grid hidden unless the singer's) is the trigger with
    // its anims straight at their last frames. GD09_ENDOFANIMS_LEGACY=1: unhandled.
    static const bool endLegacy = SDL_getenv("GD09_ENDOFANIMS_LEGACY") != nullptr;
    const bool toEnd = msg == "play_end_of_anims" && !endLegacy;
    if ((msg == "trigger" || toEnd) && object && object->as<scene::UITrigger>() && panel->view && !SDL_getenv("GD09_FXMOVIES_OFF")) {
        for (gfx::UiView::Trigger t : panel->view->triggersOf(name())) {
            if (toEnd) t.startFrame = t.endFrame, t.delay = 0, t.loop = false, t.blockTransition = false, t.blockSeconds = 0;
            panel->ui.animateTrigger(panel, t);
        }
        return r = Value::integer(0), true;
    }
    // A3-012 (rules2 1.1): an EventTrigger of a panel's directory (the
    // tutorial's HideAll.trig): its shows and hides on the panel's objects,
    // then its anims (each to its range, at its rate, after its delay).
    // GD09_EVENTTRIG_LEGACY=1: a stub, as before.
    if ((msg == "trigger" || toEnd) && object && object->as<scene::EventTrigger>() && panel->view && !SDL_getenv("GD09_EVENTTRIG_LEGACY")) {
        const auto* t = object->as<scene::EventTrigger>();
        const scene::Directory* d = object->dir;
        const auto resolve = [&](const std::string& n) -> const scene::Object* {
            const scene::Object* o = d ? d->resolve(n) : nullptr;
            return o ? o : panel->view->find(n);
        };
        for (const std::string& sname : t->shows) panel->view->setShowing(resolve(sname), true);
        for (const auto& [hname, delay] : t->hideDelays) panel->view->setShowing(resolve(hname), false);
        for (const auto& a : t->anims) {
            const scene::Object* anim = a.anim.empty() ? nullptr : resolve(a.anim);
            if (!anim) continue;
            gfx::UiView::Trigger tr;
            tr.anim = anim;
            tr.endFrame = gfx::ScenePose::endFrame(anim);
            if (a.enable) tr.startFrame = a.start, tr.endFrame = a.end, tr.loop = a.type == "loop", tr.dest = a.type == "dest";
            tr.fps = 30.0f * (a.scale != 0 ? std::fabs(a.scale) : 1.0f);
            if (a.enable && a.period > 0 && tr.endFrame != tr.startFrame) tr.fps = std::fabs(tr.endFrame - tr.startFrame) / a.period;
            tr.delay = std::max(0.0f, a.delay);
            tr.rate = int(a.rate);
            if (toEnd) tr.startFrame = tr.endFrame, tr.delay = 0, tr.loop = false;
            panel->ui.animateTrigger(panel, tr);
        }
        return r = Value::integer(0), true;
    }
    // C10: a StarDisplay's set_values <stars> <total> (gfx::UiView::drawStarDisplay).
    if (msg == "set_values" && object && object->cls == "StarDisplay" && panel->view && args.size() >= 2) {
        panel->view->setStarValues(name(), in.evalValue(args[0]).integerValue(), in.evalValue(args[1]).integerValue());
        return r = Value::integer(0), true;
    }
    // C12 (r7 3.2/3.3): an InstrumentDifficultyDisplay's set <prop> <v>,
    // its type's set_song <song> and set_setlist (ui_objects.dta) run here
    // with song_mgr's answers (gfx::UiView::drawIdd). GD09_IDD_LEGACY=1: unhandled.
    if (object && object->cls == "InstrumentDifficultyDisplay" && panel->view && !SDL_getenv("GD09_IDD_LEGACY")) {
        const auto* d = object->as<scene::InstrumentDifficultyDisplay>();
        auto inst = [&]() {
            std::string t = d ? d->instrumentType : std::string();
            if (auto it = iddInst_.find(key.empty() ? name() : key); it != iddInst_.end()) t = it->second;
            return t;
        };
        auto setOne = [&](const std::string& prop, const Value& v) {
            if (prop == "instrument_type") iddInst_[key.empty() ? name() : key] = v.str(), panel->view->setIdd(*object, prop, 0, v.str());
            else panel->view->setIdd(*object, prop, v.isNumber() ? v.integerValue() : (v.truthy() ? 1 : 0));
        };
        if (msg == "set" && args.size() >= 2) {
            const std::string prop = args[0].str();
            if (prop == "difficulty" || prop == "has_part" || prop == "num_vocal_parts" || prop == "show_instrument" || prop == "instrument_type") {
                setOne(prop, in.evalValue(args[1]));
                return r = Value::integer(0), true;
            }
        }
        if (msg == "set_song" && !args.empty()) {
            const Value song = in.evalValue(args[0]);
            const std::string it = inst();
            setOne("difficulty", in.send("song_mgr", "rank_tier_for_song", {song, Value::symbol(it)}, false));
            setOne("has_part", in.send("song_mgr", "part_plays_in_song", {song, Value::symbol(it)}, false));
            setOne("num_vocal_parts", it == "vocals" ? in.send("song_mgr", "num_vocal_parts", {song}, false) : Value::integer(0));
            return r = Value::integer(0), true;
        }
        if (msg == "set_setlist") {
            const std::string it = inst();
            int hi = -1, vp = 0;
            bool has = false;
            const int n = in.send("meta_performer", "num_songs", {}, false).integerValue();
            for (int i = 0; i < n; ++i) {
                const Value song = in.send("meta_performer", "indexed_song", {Value::integer(i)}, false);
                hi = std::max(hi, in.send("song_mgr", "rank_tier_for_song", {song, Value::symbol(it)}, false).integerValue());
                if (in.send("song_mgr", "part_plays_in_song", {song, Value::symbol(it)}, false).truthy()) has = true;
                if (it == "vocals") vp = std::max(vp, in.send("song_mgr", "num_vocal_parts", {song}, false).integerValue());
            }
            if (n <= 0) {
                const Value song = Value::symbol(panel->ui.session().song);
                hi = in.send("song_mgr", "rank_tier_for_song", {song, Value::symbol(it)}, false).integerValue();
                has = in.send("song_mgr", "part_plays_in_song", {song, Value::symbol(it)}, false).truthy();
                if (it == "vocals") vp = in.send("song_mgr", "num_vocal_parts", {song}, false).integerValue();
            }
            setOne("difficulty", Value::integer(std::max(hi, 0)));
            setOne("has_part", Value::integer(has ? 1 : 0));
            setOne("num_vocal_parts", Value::integer(vp));
            return r = Value::integer(0), true;
        }
    }
    // C31: a PlayerDiffIcon's set num_players / diff (gfx::UiView::drawPlayerDiff).
    if (msg == "set" && object && object->cls == "PlayerDiffIcon" && panel->view && args.size() >= 2) {
        panel->view->setPlayerDiff(name(), args[0].str(), args[1].isNumber() ? int(args[1].number()) : 0);
        return r = Value::integer(0), true;
    }
    // A3-119 (rules2 8.4): a requirement list's animate_elements (the rows
    // shake as a locked venue / gig / challenge is confirmed): handled, so
    // the Confirm stays the panel's (the list's own SELECT_MSG opened the
    // locked venue) [I: the rows' shake not drawn]. GD09_REQROWS_LEGACY=1: unhandled.
    if (msg == "animate_elements" && !SDL_getenv("GD09_REQROWS_LEGACY")) return r = Value::integer(0), true;
    if (msg == "trigger" || msg == "select" || msg == "practice_reset" || msg == "sort_draws" || (msg == "set_colors" && !(args.size() == 1 && dynamic_cast<ListProvider*>(args[0].object))) || (msg == "reset" && (!object || object->cls != "BandList"))) {
        panel->ui.logOnce("STUB-quiet " + name() + " " + msg);
        return r = Value::integer(0), true;
    }
    UiManager& ui = panel->ui;
    gfx::UiView* v = panel->view.get();
    const auto argStr = [&](size_t i) { return i < args.size() ? args[i].str() : std::string(); };
    const auto argNum = [&](size_t i, float def = 0) { return i < args.size() && args[i].isNumber() ? args[i].number() : def; };
    r = Value::integer(0);
    // RB's Set (a list of objects, e.g. qp_endgame.milo's players.set): its
    // (objects) property, {set size (objects)} / {set get (objects i)}.
    // Record v0 [C data]: Hmx::Object header, u32 count, count names.
    if ((msg == "size" || msg == "get") && !args.empty() && args[0].type == Value::Type::Array && v && v->milo()) {
        const scene::Object* so = v->milo()->root().find(name());
        const auto* key = args[0].array.get();
        if (so && so->cls == "Set" && !key->empty() && key->front().str() == "objects") {
            std::vector<std::string> names;
            try {
                size_t pos = 4;
                scene::readObjectHeaderAt(so->record, pos);
                ByteReader br(so->record.data() + pos, so->record.size() - pos);
                const uint32_t n = br.u32m();
                for (uint32_t k = 0; k < n && k < 4096; ++k) names.push_back(br.str(br.u32m()));
            } catch (const std::exception&) {
            }
            if (msg == "size") return r = Value::integer(int(names.size())), true;
            // (objects $slot): the index is the array's variable, evaluated.
            const int i = key->size() > 1 ? ui.interp().evalValue(key->at(1)).integerValue() : -1;
            if (i >= 0 && size_t(i) < names.size()) r = Value::obj(panel->component(names[size_t(i)]));
            return true;
        }
    }
    // C37 (GAP-029): RB2's BandHighlight register_focus / unregister_focus
    // (main.dta main_panel enter / exit): the highlight follows the focus;
    // the port's view draws it on the UI's focus already
    // (gfx::UiView::setHighlightFocus, Rb2MainPanel) [I].
    if ((msg == "register_focus" || msg == "unregister_focus") && v && v->milo())
        if (const scene::Object* so = v->milo()->root().find(name()); so && so->cls == "BandHighlight") return true;
    // By the object itself when there is one (a player slot's copy shares
    // its name with the other slots' and the panel's own).
    if (msg == "set_showing") {
        if (v && object) v->setShowing(object, !args.empty() && args[0].truthy());
        else if (v) v->setShowing(name(), !args.empty() && args[0].truthy());
        return true;
    }
    if (msg == "showing") return r = Value::integer(v && (object ? v->showing(object) : v->showing(name())) ? 1 : 0), true;
    // C4: The Beatles' BandLabel setters (song_select.dta refresh_details,
    // seldiff.dta's song.lbl) [C data: the messages; I: the text each
    // gives]: a song node's title (a song's name, else its token localized:
    // random_song "[Mystery Song]"), a song's name by its symbol, the
    // album's name, a plain number. GD09_BANDLABEL_LEGACY=1: unhandled.
    static const bool bandLabelLegacy = SDL_getenv("GD09_BANDLABEL_LEGACY") != nullptr;
    if (!bandLabelLegacy && (msg == "set_from_song_select_node" || msg == "set_song_name" || msg == "set_album_name" || msg == "set_int" ||
                             msg == "set_user_name" || msg == "set_intro_name")) {
        const auto songName = [&](const std::string& id) -> std::string {
            for (const SongInfo& si : ui.host().songs())
                if (si.id == id) return si.name;
            return std::string();
        };
        ScriptObject* node = !args.empty() && args[0].type == Value::Type::Object ? args[0].object : nullptr;
        if (msg == "set_int") return setText(args.empty() ? std::string() : std::to_string(args[0].integerValue())), true;
        if (msg == "set_user_name" || msg == "set_intro_name") {
            // A tag given as text (the lobby's update_names), else the user's
            // own (BandUser player_name; "Player <pad + 1>" without one) [I].
            // C21: a pad number (options.dta SET_UP_GAMERTAG: {gamertag.lbl
            // set_user_name $pad_num}) names that pad's player, "Player <pad
            // + 1>" signed out (the original's Player Settings: "Player 1")
            // [C data: the macro; I: the text]. GD09_USERNAME_PAD_LEGACY=1: the number.
            static const bool padLegacy = SDL_getenv("GD09_USERNAME_PAD_LEGACY") != nullptr;
            if (!node && !padLegacy && !args.empty() && (args[0].type == Value::Type::Int || args[0].type == Value::Type::Float))
                return setText("Player " + std::to_string(std::max(0, args[0].integerValue()) + 1)), true;
            if (!node) return setText(argStr(0)), true;
            std::string n = in.send(node, "get", {Value::symbol("player_name")}, false).str();
            if (n.empty() || n == "0") n = "Player " + std::to_string(in.send(node, "get_pad_num", {}, false).integerValue() + 1);
            return setText(n), true;
        }
        if (msg == "set_song_name") {
            const std::string n = songName(argStr(0));
            return setText(n.empty() ? ui.localize(argStr(0)) : n), true;
        }
        if (!node) return setText(std::string()), true;
        if (msg == "set_album_name") return setText(in.send(node, "get_album_name", {}, false).str()), true;
        const int type = in.send(node, "get_node_type", {}, false).integerValue();
        const std::string tok = in.send(node, "get_token", {}, false).str();
        const std::string n = type == 4 ? songName(tok) : std::string();
        return setText(n.empty() ? ui.localize(tok) : n), true;
    }
    if (msg == "set_text") {
        // A token is localized (UILabel SetTextToken); other text shows as is.
        const std::string s = argStr(0);
        const std::string* loc = ui.locale().find(s);
        setText(args.empty() || !args[0].isText() || !loc ? s : *loc);
        return true;
    }
    if (msg == "set_localized_text" || msg == "set_localized") return setText(argStr(0)), true;
    // UILabel set_token_fmt (store_signin.dta msg.lbl, drum_trainer_base.dta
    // score.lbl): a token's localized format with its arguments, given as
    // one array or as the message's arguments [C data: both forms].
    if (msg == "set_token_fmt") {
        std::vector<Value> a = args;
        if (a.size() == 1 && a[0].type == Value::Type::Array && a[0].array) a = *a[0].array;
        if (a.empty()) return setText(std::string()), true;
        // C13: the token itself as code (options.dta warn_no_signin_screen:
        // set_ok ({warn_no_signin_screen get text_token} {platform_mgr
        // get_name ..})): evaluated (the dialog read "[...]").
        // GD09_TOKENFMT0_LEGACY=1: as before.
        if (a[0].type == Value::Type::Code && !SDL_getenv("GD09_TOKENFMT0_LEGACY")) a[0] = in.evalValue(a[0]);
        const std::string tok = a[0].str();
        const std::string* loc = ui.locale().find(tok);
        std::vector<Value> rest(a.begin() + 1, a.end());
        // C10: an array given by code ({if_else .. (endgame_note_streak
        // {localize_separated_int ..}) ..}) still holds its arguments' code:
        // evaluated here (the streak read "{...} NOTE STREAK"). GD09_TOKENFMT_LEGACY=1: as before.
        static const bool fmtLegacy = SDL_getenv("GD09_TOKENFMT_LEGACY") != nullptr;
        for (Value& x : rest)
            if (!fmtLegacy && x.type == Value::Type::Code) x = in.evalValue(x);
        for (Value& x : rest)
            if (x.isText())
                if (const std::string* l = ui.locale().find(x.str())) x = Value::string(*l);
        return setText(formatValues(loc ? *loc : tok, rest)), true;
    }
    if (msg == "get_text") return r = Value::string(isTextEntry() ? entered : v ? v->text(key) : std::string()), true;
    if (msg == "set_wrap_width") {
        if (v) v->setWrapWidth(key, argNum(0));
        return true;
    }
    if (msg == "jitter_text" || msg == "set_caps") return true;
    // UISlider's frame (charcreator.dta's weight.sld / height.sld: {$char
    // get weight} in, {weight.sld frame} out): the position 0..1, current
    // over steps - 1 [I: RB's UISlider Frame / SetFrame not read].
    if (isSlider() && (msg == "frame" || msg == "set_frame")) {
        if (msg == "frame") return r = Value::real(steps > 1 ? float(current) / float(steps - 1) : 0.0f), true;
        current = std::clamp(int(std::lround(argNum(0) * float(std::max(1, steps - 1)))), 0, std::max(0, steps - 1));
        if (v) v->setSlider(key, current, steps);
        return true;
    }
    // A slot copy's anim (RB2's lobby: slot1/top.tnm) by its scoped key (C26).
    const std::string animKey = scope.empty() ? name() : key;
    if (msg == "set_frame") {
        if (v) v->setFrame(animKey, argNum(0));
        return true;
    }
    if (msg == "frame") return r = Value::real(v ? v->frame(animKey) : 0), true;
    if (msg == "end_frame") return r = Value::real(v ? v->endFrame(animKey) : 0), true;
    // C21: RndAnimatable start_frame (credits_pause_panel hide_hint animates
    // fade_pausehint.anim from its frame back to its start_frame) [C data:
    // the script; I: 0, where every UI anim's keys begin]. GD09_STARTFRAME_LEGACY=1: unhandled.
    if (msg == "start_frame" && !SDL_getenv("GD09_STARTFRAME_LEGACY")) return r = Value::real(0), true;
    if (msg == "animate" && directory) {
        // The milo itself ({lag animate}, options.dta's sync animation): a
        // RndDir's frame is every animatable's of it, its end their last
        // [I: RndDir's SetFrame over its anims], at 30 frames a second.
        if (!v || !v->milo()) return true;
        std::vector<std::pair<std::string, float>> anims;
        float end = 0;
        for (const auto& o : v->milo()->root().objects) {
            const float e = gfx::ScenePose::endFrame(o.get());
            if (e > 0) anims.emplace_back(o->name, e), end = std::max(end, e);
        }
        for (const auto& [n, e] : anims) ui.animate(panel, n, 0, end, end / 30.0f, kTaskUISeconds);
        return true;
    }
    if (msg == "animate") {
        // RndAnimatable Animate (0x821E9D00): (range a b) (period s) (dest d)
        // (units u); without a period, 30 frames a second.
        if (!v) return true;
        // The options' elements are evaluated as they are read (DataArray
        // Float / Int evaluate their node): sel_venue's (dest $frame) is the
        // handler's $frame. Read as is, it was no number, the map went
        // towards the group's last frame and never followed the focus.
        for (Value& a : args)
            if (a.type == Value::Type::Array && a.array) {
                auto copy = std::make_shared<std::vector<Value>>(*a.array);
                for (Value& e : *copy) e = in.evalValue(e);
                a.array = std::move(copy);
            }
        // RB 0x8221C040 [C]: (blend) (range a b) (loop a b: also loops)
        // (dest d: from the current frame) (period p) (delay d) (units u)
        // (name n) (wait).
        const float end = v->endFrame(animKey);
        float from = optionNumber(args, "range", 1, 0), to = optionNumber(args, "range", 2, end);
        const bool loop = option(args, "loop") != nullptr;
        if (loop) from = optionNumber(args, "loop", 1, 0), to = optionNumber(args, "loop", 2, end);
        if (option(args, "dest")) from = v->frame(animKey), to = optionNumber(args, "dest", 1, end);
        const float period = optionNumber(args, "period", 1, -1);
        const int units = int(optionNumber(args, "units", 1, float(kTaskUISeconds)));
        const float seconds = period > 0 ? period : std::fabs(to - from) / 30.0f;
        const float delay = optionNumber(args, "delay", 1, 0);
        const Value* task = option(args, "name");
        std::string taskName;
        if (task && task->array->size() > 1) taskName = (*task->array)[1].str();
        ui.animate(panel, animKey, from, to, seconds, units, taskName, loop, delay);
        return true;
    }
    if (msg == "stop_animation") return ui.stopAnimation(panel, animKey), true;
    // C33b (GAP-041): {<trans> get_local_pos $x $y $z} (matchmaking_player's
    // update_join_icons copies join_icon_0<n>.trans's place onto the join
    // icon) [C data: the script]: the object's local position into the
    // three variables (passed by name). Unhandled before: the icon stood
    // at the group's origin.
    if (msg == "get_local_pos") {
        scene::Xfm x;
        const bool have = v && v->find(name()) && (x = v->pose().local(v->find(name())), true);
        for (size_t i = 0; i < 3 && i < args.size(); ++i) {
            std::string var = args[i].str();
            if (!var.empty() && var[0] == '$') var = var.substr(1);
            if (!var.empty()) in.var(var) = Value::real(have ? x.pos[i] : 0.0f);
        }
        return true;
    }
    if (msg == "set_local_pos" || msg == "set_local_scale") {
        if (v && args.size() >= 3) {
            if (msg == "set_local_pos") v->setLocalPos(name(), argNum(0), argNum(1), argNum(2));
            else v->setLocalScale(name(), argNum(0), argNum(1), argNum(2));
        }
        return true;
    }
    if (msg == "get_state") return r = Value::integer(int(state())), true;
    if (msg == "set_state") return setState(static_cast<scene::UiState>(int(argNum(0)))), true;
    // {$proxy find name} / {$proxy exists name} (RB endgame.dta's
    // players.set entries): a directory object's own inline directory
    // first (player1's player.grp, not player0's), else the panel's.
    if (msg == "find" || msg == "exists") {
        ScriptObject* c = object && object->as<scene::DirObj>() ? panel->scopedComponent(name(), argStr(0)) : nullptr;
        if (!c) c = panel->component(argStr(0));
        return r = msg == "find" ? Value::obj(c) : Value::integer(c ? 1 : 0), true;
    }
    // UIList (0x8237B540)
    if (msg == "set_provider") {
        provider = !args.empty() && args[0].type == Value::Type::Object ? args[0].object : in.findObject(argStr(0));
        if (auto* p = dynamic_cast<ListProvider*>(provider)) p->initData();
        if (auto* p = dynamic_cast<ListProvider*>(provider)) selected = std::clamp(selected, 0, std::max(0, p->numData() - 1));
        refreshList();
        return true;
    }
    if (msg == "selected_pos") return r = Value::integer(selected), true;
    // UIList first_showing / {list get display_num} (song_select.dta
    // refresh_selected_song sizes and moves the scroller from them; C17:
    // display_num read 0, so the scroller drew at scale 0) [C data: the
    // BandList record's display_num].
    if (msg == "first_showing") return r = Value::integer(v ? v->listFirst(name()) : 0), true;
    if (msg == "get" && argStr(0) == "display_num" && object)
        if (const auto* l = object->as<scene::UIList>()) return r = Value::integer(l->displayNum), true;
    // RB's colour lists (charcreator.dta skin.lst / color.lst set_colors
    // {$char get skin_color_palette}): one row per colour of the palette
    // (the meta game's palette provider).
    if (msg == "set_colors") {
        std::vector<Value> a{args[0]};
        return handleNative(in, "set_provider", a, r);
    }
    // UIList store / undo / confirm (charcreator.dta skin.lst): the
    // position kept on store, put back by undo; confirm keeps the current.
    // options_audio.dta: <x>.sld store on opening it, confirm on X, undo
    // $player on Back (back to the stored value, the profile with it: the
    // SCROLL_MSG handler runs again) [I: UISlider Store / Undo not read].
    if (isSlider() && msg == "store") return storedCurrent = current, true;
    if (isSlider() && msg == "confirm") return storedCurrent = current, true;
    if (isSlider() && msg == "undo") {
        if (storedCurrent >= 0 && storedCurrent != current) {
            current = storedCurrent;
            if (v) v->setSlider(key, current, steps);
            ui.route("component_scroll", {Value::obj(this)});
        }
        return true;
    }
    if (msg == "store") return storedSelected = selected, true;
    if (msg == "undo") {
        if (storedSelected >= 0) selected = storedSelected, refreshList();
        return true;
    }
    if (msg == "confirm") return storedSelected = -1, true;
    // RB's BandList rows shown at once (the town list) [I: the list keeps its own].
    if (msg == "num_display") return r = Value::integer(numDisplay_), true;
    if (msg == "set_num_display") return numDisplay_ = args.empty() ? numDisplay_ : args[0].integerValue(), r = Value::integer(0), true;
    if (msg == "selected_sym") {
        auto* p = dynamic_cast<ListProvider*>(provider);
        return r = Value::symbol(p ? p->symbol(selected) : std::string()), true;
    }
    if (msg == "set_selected" || msg == "set_selected_simulate_scroll") {  // RB2's simulate_scroll: the same place [I]
        auto* p = dynamic_cast<ListProvider*>(provider);
        if (!args.empty() && args[0].isNumber()) selected = args[0].integerValue();
        else if (p) selected = std::max(0, p->indexOf(argStr(0)));
        if (p) selected = std::clamp(selected, 0, std::max(0, p->numData() - 1));
        refreshList();
        return true;
    }
    // UIList set_data (<sym> ...) (charcreator.dta attitude.lst): the
    // symbols are the list's rows, shown localized [C data: the uses].
    if (msg == "set_data" && !args.empty() && args[0].type == Value::Type::Array && args[0].array) {
        struct DataList : ListProvider {
            DataList(UiManager& u) : ListProvider("", "UIListData"), ui(u) {}
            UiManager& ui;
            std::vector<std::string> syms;
            int numData() override { return int(syms.size()); }
            std::string symbol(int i) override { return i >= 0 && i < int(syms.size()) ? syms[size_t(i)] : std::string(); }
            void rows(std::vector<gfx::UiView::ListRow>& out, int sel, int& selRow) override {
                out.clear();
                for (const std::string& sy : syms) {
                    gfx::UiView::ListRow row;
                    const std::string* loc = ui.locale().find(sy);
                    row.texts["list.lbl"] = row.texts["name.lbl"] = loc ? *loc : sy;
                    out.push_back(std::move(row));
                }
                selRow = sel;
            }
        };
        auto l = std::make_unique<DataList>(ui);
        for (const Value& e : *args[0].array) l->syms.push_back(e.str());
        provider = l.get();
        dataList = std::move(l);
        selected = std::clamp(selected, 0, std::max(0, int(static_cast<DataList*>(provider)->syms.size()) - 1));
        refreshList();
        return true;
    }
    if (msg == "set_dirty" || msg == "set_first_showing" || msg == "set_data") return refreshList(), true;
    // C15: UIList refresh (song_select.dta refresh_selected_song: {song.lst
    // refresh} when the highlight stays) re-reads the provider's rows: the
    // song list redraws after CHANGE SORTING (audit a2 D3: unhandled, the old
    // sort's rows stayed). GD09_LISTREFRESH_LEGACY=1: unhandled.
    static const bool listRefreshLegacy = SDL_getenv("GD09_LISTREFRESH_LEGACY") != nullptr;
    if (msg == "refresh" && provider && !listRefreshLegacy) {
        if (auto* p = dynamic_cast<ListProvider*>(provider)) selected = std::clamp(selected, 0, std::max(0, p->numData() - 1));
        return refreshList(), true;
    }
    if (msg == "is_scrolling") return r = Value::integer(0), true;
    if (msg == "num_data") {
        auto* p = dynamic_cast<ListProvider*>(provider);
        return r = Value::integer(p ? p->numData() : 0), true;
    }
    // UISlider (0x82375BC0)
    if (msg == "current") return r = Value::integer(current), true;
    if (msg == "set_current") {
        current = std::clamp(int(argNum(0)), 0, std::max(0, steps - 1));
        if (v) v->setSlider(key, current, steps);
        return true;
    }
    if (msg == "set_num_steps") {
        steps = std::max(1, int(argNum(0, 10)));
        current = std::clamp(current, 0, steps - 1);
        if (v) v->setSlider(key, current, steps);
        return true;
    }
    if (msg == "num_steps") return r = Value::integer(steps), true;
    // CheckBox (0x82140E98)
    if (msg == "get_check") return r = Value::integer(checked ? 1 : 0), true;
    if (msg == "set_check" || msg == "toggle") {
        checked = msg == "toggle" ? !checked : (!args.empty() && args[0].truthy());
        if (v) v->setCheck(key, checked);
        return true;
    }
    // BandTextEntry (0x82143B28)
    if (isTextEntry()) {
        if (msg == "is_done") return r = Value::integer(done ? 1 : 0), true;
        if (msg == "resume_input") return done = false, updateTextEntry(), true;
        if (msg == "user_can_scroll") return r = Value::integer(!done && int(entered.size()) < maxLength ? 1 : 0), true;
        if (msg == "no_text_entered") return r = Value::integer(entered.empty() ? 1 : 0), true;
        if (msg == "length") return r = Value::integer(int(entered.size())), true;
    }
    // UIPicture set_tex
    if (msg == "set_tex") {
        if (v) v->setPictureTex(key, argStr(0));
        return true;
    }
    // RB2 song_select.dta init_setlist_mode: {album_art.pic set_hook_tex
    // TRUE}: the picture shows its own tex_file (FALSE: the setlist's render
    // texture, the setlist mode the port has not) [I].
    if (msg == "set_hook_tex") {  // card C20: FALSE shows the setlist's render texture on the album
        if (v) v->setPictureHook(key, args.empty() || args[0].truthy());
        return true;
    }
    // An Sfx under a fader ({practice_snare add_fader music_fader},
    // practice.dta): it plays at the faders' levels (ui/natives.h faderDb).
    if (msg == "add_fader" || msg == "remove_fader") {
        const std::string f = args.empty() ? std::string() : nameOf(args[0]);
        faders.erase(std::remove(faders.begin(), faders.end(), f), faders.end());
        if (msg == "add_fader" && !f.empty()) faders.push_back(f);
        return true;
    }
    // A sound cue in a panel ({sync_click.cue play}) or another sound object.
    if (msg == "play") {
        const SfxArgs a = sfxArgs(in, args, 0);
        float db = a.volume;
        for (const std::string& f : faders) db += faderDb(f);
        if (db <= -96.0f) return true;  // faded out
        return ui.playSfx(name(), db, a.pan, a.transpose), true;
    }
    // A mesh's set_mat (RndMesh SetMat): the character select's locked
    // portraits draw with char_locked.mat (career.dta) [C data]; it was a
    // no-op, and every portrait showed its character (GD02-079).
    if (msg == "set_mat") {
        if (v && object && object->as<scene::Mesh>()) v->setMeshMat(name(), argStr(0));
        return true;
    }
    if (msg == "set_name" || msg == "set_rendered") return true;
    // C10: a directory proxy's {$pxy set_focus {$pxy find difficulty.lbl}} /
    // {$pxy disable {$pxy find no_instrument.lbl}} (endgame_helpers.dta
    // set_results: the slot's difficulty drawn in the focus colour, an empty
    // slot's icon in the disabled one) act on that component inside the
    // proxy's own directory. GD09_PROXYFOCUS_LEGACY=1: unhandled / the proxy itself.
    static const bool proxyLegacy = SDL_getenv("GD09_PROXYFOCUS_LEGACY") != nullptr;
    if (!proxyLegacy && (msg == "set_focus" || msg == "disable" || msg == "enable") && !args.empty() && object && object->as<scene::DirObj>()) {
        const Value a = in.evalValue(args[0]);
        auto* c = a.type == Value::Type::Object ? dynamic_cast<ComponentObj*>(a.object) : nullptr;
        const std::string n = c ? c->name() : a.str();
        if (!n.empty() && n != "0" && panel->scopedComponent(name(), n)) {
            if (msg == "set_focus") panel->setScopeFocus(name(), n, false);
            else if (msg == "disable") panel->disable(name() + "/" + n, kPad_DDown);
            else panel->enable(name() + "/" + n);
            return true;
        }
        if (msg == "set_focus") return true;
    }
    if (msg == "enable") return panel->enable(key), true;
    if (msg == "disable") return panel->disable(key, kPad_DDown), true;
    return false;
}

Value ComponentObj::getProp(Interp& in, const std::string& key) {
    if (key == "showing") return Value::integer(panel->view && (object ? panel->view->showing(object) : panel->view->showing(name())) ? 1 : 0);
    // A label's or button's locale token (RB shop.dta: {$component get text_token}) [C data: the record].
    if (key == "text_token" && object && !props.count(key))
        if (const auto* l = object->as<scene::UILabel>(); l && l->localize) return Value::symbol(l->textToken);
    // C13: a PropAnim's rate (loading.dta show_skip: {!= {show_skip.anim get
    // rate} k30_fps_ui} else it only notifies) [C data: the record's rate].
    // GD09_ANIMRATE_LEGACY=1: unanswered (0).
    if (key == "rate" && object && object->cls == "PropAnim" && !props.count(key) && !SDL_getenv("GD09_ANIMRATE_LEGACY")) {
        std::vector<rbprop::KeySet> sets;
        uint32_t rate = 0;
        if (rbprop::parse(object->record, sets, nullptr, &rate)) return Value::integer(int(rate));
    }
    return ScriptObject::getProp(in, key);
}

void ComponentObj::setProp(Interp& in, const std::string& key, const Value& v) {
    if (key == "showing") {
        if (panel->view && object) panel->view->setShowing(object, v.truthy());
        else if (panel->view) panel->view->setShowing(name(), v.truthy());
        return;
    }
    if (key == "text_token") {
        const std::string s = v.str();
        setText(s.empty() ? std::string() : panel->ui.localize(s));
        // The Beatles' main.dta sets each button's token (setup_buttons) and
        // reads it back on select ({$component get text_token}, find_button):
        // kept as the component's property (getProp then returns it) [C data].
        ScriptObject::setProp(in, key, v);
        return;
    }
    // {<mat> set diffuse_tex <tex>} (tutorial_31 / _33: t1_guitar_1.mat,
    // t1_guitar_3.mat): the material draws with that texture from now on,
    // the texture looked up by name in the panel's milo as the Mat's own
    // (RndMat's diffuse_tex property: an object pointer resolved in the
    // directory) [I: Mat property set].
    if (key == "diffuse_tex") {
        const scene::Mat* mat = object ? object->as<scene::Mat>() : nullptr;
        if (!mat || !panel->view) return;
        const std::string t = nameOf(v);
        const scene::Object* o = t.empty() ? nullptr : panel->view->find(t);
        const scene::Tex* tex = o ? o->as<scene::Tex>() : nullptr;
        if (!t.empty() && !tex) return panel->ui.logOnce("mat set diffuse_tex: no texture " + t);
        panel->view->pose().matState(mat).tex = tex;
        return;
    }
    // C4: a rev-16 label's icon string ({slot_instrument_icon.lbl set icon
    // $icon_char}, matchmaking.dta update_instrument_icons: each lobby slot's
    // instrument; the reference's slots read guitar / drum / mic / guitar,
    // 14_join_band) [C data]: drawn as the label's icon text (UiView::labelString).
    // GD09_SETICON_LEGACY=1: kept as a property only (every slot the milo's guitar).
    if (key == "icon" && object && object->as<scene::UILabel>() && !SDL_getenv("GD09_SETICON_LEGACY")) {
        setText(v.str());
        ScriptObject::setProp(in, key, v);
        return;
    }
    if (key == "color") return;  // .mat set color (not drawn yet)
    // nav_down / nav_right (UIComponent properties, pause.dta set_up_buttons:
    // the last shown pause button's nav_down '', so the list stops at QUIT,
    // A3-015) [C data]. GD09_NAVSET_LEGACY=1: the milo's links only.
    if ((key == "nav_down" || key == "nav_right") && panel && !SDL_getenv("GD09_NAVSET_LEGACY")) {
        (key == "nav_down" ? panel->navDownSet : panel->navRightSet)[name()] = nameOf(v);
        ScriptObject::setProp(in, key, v);
        return;
    }
    // {album_art.pic set tex_file "ui/image/..."} (RB2 song_select.dta
    // refresh_top): the picture's texture file (UIPicture tex_file) [C data].
    if (key == "tex_file" && object && object->as<scene::UIPicture>() && panel->view) {
        panel->view->setPictureTex(this->key, v.str());
        return;
    }
    ScriptObject::setProp(in, key, v);
}

// ---------------------------------------------------------------- panels

PanelObj::PanelObj(UiManager& u, const std::string& name, const std::string& cls) : ScriptObject(name, cls), ui(u) {}

ComponentObj* PanelObj::component(const std::string& name) {
    if (name.empty()) return nullptr;
    if (auto it = components_.find(name); it != components_.end()) return it->second.get();
    const scene::Object* o = view ? view->find(name) : nullptr;
    const bool dir = !o && view && view->milo() && view->milo()->root().name == name;
    if (!o && !anyComponent_ && !dir) return nullptr;
    auto c = std::make_unique<ComponentObj>(this, o, name);
    c->directory = dir;
    ComponentObj* raw = c.get();
    components_[name] = std::move(c);
    return raw;
}

bool PanelObj::helpMouse(float x, float y, bool click) {
    if ((name() != "helpbar" && name() != "helpbar_dialog") || !view || !showing) return false;
    static const struct {
        const char* action;
        const char* icon;
        int button;
    } kItems[] = {{"red_action.lbl", "red1.lbl", kPad_Tri},
                  {"green_action.lbl", "green1.lbl", kPad_X},
                  {"yellow_action.lbl", "yellow1.lbl", kPad_Circle},
                  {"blue_action.lbl", "blue1.lbl", kPad_Square}};
    for (const auto& it : kItems) {
        if (!view->showing(it.action) || view->text(it.action).empty()) continue;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (const gfx::UiView::Hit& h : view->hits())
            if (h.key == it.action || h.key == it.icon)
                x0 = std::min(x0, h.x0), y0 = std::min(y0, h.y0), x1 = std::max(x1, h.x1), y1 = std::max(y1, h.y1);
        constexpr float kPad = 6;
        if (x1 < x0 || x < x0 - kPad || x > x1 + kPad || y < y0 - kPad || y > y1 + kPad) continue;
        // The port's GAMEPADS item (the main menu's yellow action) opens its screen.
        if (click && view->text(it.action) == ui.localize("port_gamepads")) return ui.openGamepads(), true;
        if (click) ui.buttonDown(it.button, 0), ui.buttonUp(it.button, 0);
        return true;
    }
    return false;
}

ComponentObj* PanelObj::scopedComponent(const std::string& scope, const std::string& name) {
    if (scope.empty() || name.empty() || !view) return nullptr;
    const std::string key = scope + "/" + name;
    if (auto it = scoped_.find(key); it != scoped_.end()) return it->second.get();
    const scene::Object* o = view->findIn(scope, name);
    if (!o) return nullptr;
    auto c = std::make_unique<ComponentObj>(this, o, name);
    ComponentObj* raw = c.get();
    raw->scope = scope, raw->key = key;
    view->registerScope(scope);
    if (raw->isTextEntry()) raw->initTextEntry();
    scoped_[key] = std::move(c);
    return raw;
}

namespace {

// <name>.milo_xbox anywhere under ui/ (RB2's ui/<area>/gen/ folders), by the
// file name of `arkPath`; the shallowest path wins (ui/store/gen/store.milo_xbox
// over ui/shop/space/gen/store.milo_xbox). "" when there is none.
std::string uiMiloByName(const GameData& data, const std::string& arkPath) {
    static const GameData* indexed = nullptr;
    static std::unordered_map<std::string, std::string> byName;
    if (indexed != &data) {
        indexed = &data, byName.clear();
        for (const std::string& p : data.paths()) {
            if (p.rfind("ui/", 0) != 0 || p.size() < 10 || p.compare(p.size() - 10, 10, ".milo_xbox") != 0) continue;
            const std::string n = p.substr(p.rfind('/') + 1);
            auto it = byName.find(n);
            if (it == byName.end() || std::count(p.begin(), p.end(), '/') < std::count(it->second.begin(), it->second.end(), '/'))
                byName[n] = p;
        }
    }
    std::string n = arkPath.substr(arkPath.rfind('/') + 1);
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    auto it = byName.find(n);
    return it == byName.end() ? std::string() : it->second;
}

}  // namespace

std::string PanelObj::fileName() {
    const DataNode* f = handler("file");
    if (!f || f->children.size() < 2) return "";
    const DataNode& v = f->children[1];
    // C37 (GAP-052): with $this the panel ([controller_type]: splash.dta
    // first_time_instrument_panel's first_time_<type>.milo read its own
    // property; without $this it read none, the drum page) [I].
    Interp& in = ui.interp();
    const Value saved = in.var("this");
    in.var("this") = Value::obj(this);
    // The Beatles: Rock Band's main_panel names its file by a property,
    // (file [dyn_file]) (dyn_file "main.milo") [C data: ui/main/main.dta]:
    // evaluated as a command is.
    const bool code = v.type == DataNode::Type::Command || v.type == DataNode::Type::Property;
    Value val = code ? in.eval(v) : in.toValue(v);
    in.var("this") = saved;
    return val.str();
}

std::string PanelObj::arkPathOf(const std::string& file) const {
    std::string path = scene::miloArkPath(scene::resolveMiloRelative("ui/panel.milo", file));
    // A file is relative to the script that names it: RB's tutorial
    // panels (tutorial/*.dta) name tutorial/ milos [C data; the port
    // keeps no script file per node, so tutorial/ is tried next].
    // patchcreator/patchcreator.dta's panels (patch_panel, patch_help_panel) name patchcreator/ milos [C data].
    for (const char* dir : {"tutorial/panel.milo", "patchcreator/panel.milo"})
        if (!ui.data().exists(path))
            if (const std::string alt = scene::miloArkPath(scene::resolveMiloRelative(dir, file)); ui.data().exists(alt)) path = alt;
    // Rock Band 2 keeps each screen's scripts and milos in its own ui/<area>/
    // folder (ui/options/gen/mixer_parent.milo_xbox for ui/options/options_audio.dta's
    // mixer_panel) [C data]: the milo of that name under ui/, the shallowest first.
    // A file with a folder (ui/shop/shop.dta's shop_char_panel: "space/store.milo")
    // is that folder under the script's own ui/<area>/ (ui/shop/space/gen/store.milo_xbox)
    // [C data]; by its name alone it was the music store's ui/store/gen/store.milo_xbox
    // (a black screen with that store's template texts behind the Rock Shop).
    // GD09_UIMILO_DIR_LEGACY=1: by the name alone.
    static const bool dirLegacy = SDL_getenv("GD09_UIMILO_DIR_LEGACY") != nullptr;
    if (!ui.data().exists(path) && !dirLegacy)
        if (const size_t slash = file.rfind('/'); slash != std::string::npos && slash > 0 && file.rfind("../", 0) != 0) {
            std::string tail = scene::miloArkPath("x/" + file);  // x/<dir>/gen/<name>.milo_xbox
            tail = tail.substr(1);
            std::transform(tail.begin(), tail.end(), tail.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            for (const std::string& p : ui.data().paths())
                if (p.rfind("ui/", 0) == 0 && p.size() > tail.size() && p.compare(p.size() - tail.size(), tail.size(), tail) == 0) {
                    path = p;
                    break;
                }
        }
    if (!ui.data().exists(path))
        if (const std::string alt = uiMiloByName(ui.data(), path); !alt.empty()) path = alt;
    // Audit 3 batch 4 (tutorial PAUSED menu): RB2's tutorial_pause_real.milo /
    // tutorial_fail_real.milo / tutorial_pause_mic_real.milo are ~2 KB
    // wrappers of tutorial_pause.milo ... (the menu itself) [C data: the
    // sizes and names; I: the wrapper's reference]: the wrapped milo.
    // GD09_REALMILO_LEGACY=1: the wrapper (an empty panel).
    static const bool realLegacy = SDL_getenv("GD09_REALMILO_LEGACY") != nullptr;
    if (const size_t at = path.rfind("_real.milo_xbox"); !realLegacy && at != std::string::npos && at + 15 == path.size())
        if (const std::string inner = path.substr(0, at) + ".milo_xbox"; ui.data().exists(inner)) path = inner;
    return path;
}

std::string PanelObj::staticArkPath() {
    const DataNode* f = handler("file");
    if (!f || f->children.size() < 2 || f->children[1].type == DataNode::Type::Command ||
        f->children[1].type == DataNode::Type::Property)
        return {};
    const std::string file = fileName();
    return file.empty() ? std::string() : arkPathOf(file);
}

bool PanelObj::fileChanged() {
    const DataNode* f = handler("file");
    if (!loaded || !f || f->children.size() < 2 ||
        (f->children[1].type != DataNode::Type::Command && f->children[1].type != DataNode::Type::Property))
        return false;
    if (path.rfind("world/", 0) == 0) return false;  // the venue: the program's (App::worldLoad)
    return fileName() != loadedFile;
}

void PanelObj::load() {
    if (loaded) return;
    loaded = true;
    const std::string file = fileName();
    loadedFile = file;
    if (!file.empty()) {
        path = arkPathOf(file);
        std::string error;
        if (path.rfind("world/", 0) == 0) {
            // The venue (world_panel): the program's (game/world.h).
            ui.host().worldLoad(path);
        } else if (!(view = ui.makeView(path, &error)) && !ui.headless()) {
            ui.logOnce("ui: panel " + name() + ": cannot load " + path + ": " + error);
        }
        if (view) ui.panelViewLoaded(this), ui.portPanelLoaded(this);
        // C21: the anims this panel's script names (credits_pause_panel's
        // fade.anim, fade_pausehint.anim): their environ fades are drawn.
        if (view && typeDef()) {
            std::set<std::string> anims;
            std::function<void(const DataNode&)> walk = [&](const DataNode& n) {
                if (n.isText() && n.s.size() > 5 && n.s.compare(n.s.size() - 5, 5, ".anim") == 0) anims.insert(n.s);
                for (const DataNode& c : n.children) walk(c);
            };
            walk(*typeDef());
            view->setScriptAnims(std::move(anims));
        }
        // RB2: the other panels' groups in this milo (<panel>.grp, see
        // set_loaded_dir_shared) start hidden [I].
        if (view && view->milo())
            for (const auto& o : view->milo()->root().objects) {
                const std::string& n = o->name;
                if (o->cls != "Group" || n.size() < 5 || n.compare(n.size() - 4, 4, ".grp") != 0) continue;
                const std::string panel = n.substr(0, n.size() - 4);
                if (panel == name()) continue;
                if (auto* p = dynamic_cast<PanelObj*>(ui.interp().findObject(panel)); p && p != this) view->setShowing(n, false);
            }
    }
    ui.callScript(this, "load");
    ui.callScript(this, "finish_load");
}

void PanelObj::unload() {
    if (!loaded) return;
    if (up) exit();
    ui.callScript(this, "unload");
    if (path.rfind("world/", 0) == 0) ui.host().worldUnload();
    components_.clear();
    // A player slot's components and focus are the milo's too (GD09-114:
    // kept, they pointed into the freed view and kept the old states).
    scoped_.clear();
    scopeFocus.clear();
    disabled.clear();
    // A3-007: the last focus outlives the panel's unload (the Options and
    // Quickplay submenus keep MANAGE DATA / TUG OF WAR highlighted after a
    // sub-screen with its own milo, as the original [M fa/orig/st
    // op_after_md, nA_tw0]); enter() checks the component still exists.
    // GD09_FOCUSKEEP_LEGACY=1: forgotten on unload.
    static const bool focusKeepLegacy = SDL_getenv("GD09_FOCUSKEEP_LEGACY") != nullptr;
    focus.clear();
    if (focusKeepLegacy) lastFocus.clear();
    view.reset();
    loaded = false;
}

void PanelObj::enter() {
    if (!loaded) load();
    up = true;
    if (path.rfind("world/", 0) == 0) ui.host().worldEnter();  // the venue starts before the panel's script
    // The focus: (focus x) unless the last one is kept (retain_last_focus,
    // default TRUE) and the panel does not reset it (reset_focus).
    const bool retain = handler("retain_last_focus") || props.count("retain_last_focus") ? getProp(ui.interp(), "retain_last_focus").truthy() : true;
    // A3-007: (reset_focus TRUE) (main.dta's sub-screen panels) resets the
    // focus going forward; coming back (Back from MANAGE DATA, from a
    // lobby) the last focus stays, as the original [M fa/orig/st
    // op_after_md, nA_tw0, nA_sd1; I: the rule]. GD09_FOCUSKEEP_LEGACY=1: reset both ways.
    static const bool resetBackLegacy = SDL_getenv("GD09_FOCUSKEEP_LEGACY") != nullptr;
    const bool reset = getProp(ui.interp(), "reset_focus").truthy() && (resetBackLegacy || !ui.transitionBack());
    std::string f = (retain && !reset && !lastFocus.empty()) ? lastFocus : getProp(ui.interp(), "focus").str();
    if (f == "0") f.clear();
    if (!f.empty() && !component(f)) f.clear();
    // No (focus ...) at all: the first component that takes the focus
    // (PanelDir Enter [I]; the credits list is then focused, white).
    // RB2's main.milo holds several panels' buttons, each panel's in its
    // group <panel>.grp (main_panel.grp: quickplay.btn tour.btn ...) [C data]:
    // the first is the top of that group's navigation, the button no other
    // button of the group goes down / right to [I].
    if (f.empty() && !handler("focus") && view)
        if (const auto* g = view->find(name() + ".grp") ? view->find(name() + ".grp")->as<scene::Group>() : nullptr) {
            std::vector<const scene::UIComponent*> mine;
            for (const std::string& n : g->objects)
                if (const scene::Object* o = view->find(n); o && o->as<scene::BandButton>() && !isDisabled(n)) mine.push_back(o->as<scene::UIComponent>());
            for (const scene::UIComponent* c : mine) {
                bool reached = false;
                for (const scene::UIComponent* o : mine) reached = reached || o->navDown == c->name || o->navRight == c->name;
                if (!reached) {
                    f = c->name;
                    break;
                }
            }
            if (f.empty() && !mine.empty()) f = mine.front()->name;
        }
    if (f.empty() && !handler("focus") && view && view->milo())
        for (const scene::UIComponent* c : view->milo()->root().all<scene::UIComponent>())
            if ((c->as<scene::BandButton>() || c->as<scene::UIList>() || c->as<scene::BandSlider>() || c->as<scene::BandTextEntry>()) &&
                !isDisabled(c->name)) {
                f = c->name;
                break;
            }
    // C10: a panel with nothing else to focus focuses its first label (the
    // Beatles' PanelDir takes the first component of its directory: the
    // results' heading.lbl draws in its focused.color, yellow, as the
    // original's title; a white title before) [I: from the reference
    // capture, title 253 248 11]. GD09_LABELFOCUS_LEGACY=1: none.
    static const bool labelFocusLegacy = SDL_getenv("GD09_LABELFOCUS_LEGACY") != nullptr;
    if (f.empty() && !labelFocusLegacy && !handler("focus") && view && view->milo())
        for (const scene::UIComponent* c : view->milo()->root().all<scene::UIComponent>())
            if (c->as<scene::BandLabel>() && !isDisabled(c->name)) {
                f = c->name;
                break;
            }
    focus = f;
    selecting.clear();
    // ui_enter triggers play their anims from the start, then the
    // direction's: UIPanel Enter (0x82373EB8 -> 0x823737F0) sends ui_enter
    // and ui_enter_forward or ui_enter_back [C]. meta_bricks' light comes
    // back on with ui_enter_back (meta_light_on.mnm) after its ui_exit_back
    // turned it off; without it the menus got darker at every return.
    if (view)
        for (const char* ev : {"ui_enter", ui.transitionBack() ? "ui_enter_back" : "ui_enter_forward"})
            for (const gfx::UiView::Trigger& t : view->triggers(ev)) ui.animateTrigger(this, t);
    applyStates();
    ui.callScript(this, "enter");
    applyStates();
    // The panel's own FOCUS_MSG for the focus it enters with [I: UIPanel
    // Enter sets the focus (0x82376140)]: audio_settings_panel's
    // update_help_display shows its help bar this way.
    if (!focus.empty() && handler("component_focus"))
        ui.callScript(this, "component_focus", {Value::obj(component(focus)), Value::obj(nullptr), Value::obj(this)});
}

void PanelObj::exit() {
    if (!up) return;
    up = false;
    lastFocus = focus;
    ui.callScript(this, "exit");
    // A panel's pending tasks end with it [I]: highscore_panel's 7 s
    // {ui goto_screen complete_screen} must not fire after the player has
    // moved on (screens keep theirs: post_show_screen's postshow_loop).
    ui.interp().tasks().killFor(this);
}

void PanelObj::poll(double /*dtMs*/) {
    pollSelect();
    if (handler("poll")) ui.callScript(this, "poll");
}

bool PanelObj::repeatTiming(float& holdMs, float& repeatMs) const {
    const DataNode* j = handler("joypad");
    if (!j) return false;
    if (const DataNode* h = j->find("hold_ms")) holdMs = h->floatAt(1);
    if (const DataNode* r = j->find("repeat_ms")) repeatMs = r->floatAt(1);
    return true;
}

void PanelObj::applyStates() {
    if (!view) return;
    view->clearStates();
    view->setFocus(focus);
    for (const auto& [sc, f] : scopeFocus) view->setScopeFocus(sc, f);
    for (const std::string& d : disabled) view->setState(d, scene::UiState::Disabled);
    if (!selecting.empty()) view->setState(selecting, scene::UiState::Selecting);
    if (!selectLook.empty() && selectLook != focus) selectLook.clear();  // the focus moved on
    if (!selectLook.empty()) view->setState(selectLook, scene::UiState::Selecting);
    for (auto& [n, c] : components_)
        if (c->isSlider() && c->sliderSelected) view->setState(n, scene::UiState::Selecting);
}

void PanelObj::setFocus(const std::string& name, bool notify) {
    if (name == focus) return;
    const std::string old = focus;
    focus = name;
    applyStates();
    if (notify) {
        ComponentObj* n = component(name);
        ComponentObj* o = component(old);
        ui.route("component_focus", {Value::obj(n), Value::obj(o), Value::obj(this)});
    }
}

void PanelObj::setScopeFocus(const std::string& scope, const std::string& name, bool notify) {
    if (scope.empty()) return setFocus(name, notify);
    std::string& f = scopeFocus[scope];
    if (f == name) return;
    const std::string old = f;
    f = name;
    applyStates();
    if (notify) ui.route("component_focus", {Value::obj(scopedComponent(scope, name)), Value::obj(scopedComponent(scope, old)), Value::obj(this)});
}

ComponentObj* PanelObj::componentByKey(const std::string& key) {
    const size_t slash = key.find('/');
    return slash == std::string::npos ? component(key) : scopedComponent(key.substr(0, slash), key.substr(slash + 1));
}

// Audit 3 batch 5 (A3-022): main.dta's update_leaderboard_buttons is
// main_panel's ({$this disable lb_tow.btn}), but the buttons are drawn and
// navigated by the sub-panel sharing its milo (main_leaderboard_panel,
// set_loaded_dir_shared); the owner's enable / disable reaches its sub-panels
// so offline TUG OF WAR / SCORE DUEL are greyed and skipped as in the
// original (fa/sbs/nA_leaderboards_orig_top_ours_bottom.jpg col 2) [I].
// GD09_SHAREDDISABLE_LEGACY=1: the owner's only.
static void forSharers(UiManager& ui, PanelObj* owner, const std::function<void(PanelObj*)>& fn) {
    static const bool legacy = SDL_getenv("GD09_SHAREDDISABLE_LEGACY") != nullptr;
    if (legacy) return;
    for (ScriptObject* o : ui.madeObjects())
        if (auto* p = dynamic_cast<PanelObj*>(o); p && p != owner && p->sharedOwner == owner) fn(p);
}

void PanelObj::enable(const std::string& name) {
    disabled.erase(name);
    applyStates();
    forSharers(ui, this, [&](PanelObj* p) {
        if (p->disabled.erase(name) && p->up) p->applyStates();
    });
}

void PanelObj::disable(const std::string& name, int navButton) {
    forSharers(ui, this, [&](PanelObj* p) {
        if (p->component(name)) p->disable(name, navButton);
    });
    // PanelDir disable (0x82374500): the focus moves on first (a slot's
    // component: its slot's focus).
    if (const size_t slash = name.find('/'); slash != std::string::npos) {
        const std::string sc = name.substr(0, slash), n = name.substr(slash + 1);
        if (scopeFocus[sc] == n) navigate(navButton == 0 ? kPad_DDown : navButton, sc);
        if (scopeFocus[sc] == n) scopeFocus[sc].clear();
        disabled.insert(name);
        applyStates();
        return;
    }
    if (focus == name) navigate(navButton == 0 ? kPad_DDown : navButton);
    if (focus == name) focus.clear();
    disabled.insert(name);
    applyStates();
}

bool PanelObj::navigable() {
    if (!view) return drawsSomething();  // the port's own panels move their own focus
    ComponentObj* f = focused();
    if (!f) return false;
    if (f->isTextEntry() || f->isList()) return true;
    const auto* c = view->find(focus) ? view->find(focus)->as<scene::UIComponent>() : nullptr;
    if (c && (!c->navDown.empty() || !c->navRight.empty())) return true;
    for (const scene::UIComponent* o : view->milo()->root().all<scene::UIComponent>())
        if (o->navDown == focus || o->navRight == focus) return true;
    return false;
}

void PanelObj::navigate(int button) { navigate(button, ""); }

void PanelObj::navigate(int button, const std::string& scope) {
    // 0x82374160 / 0x82373A08 [C]: down / right follow nav_down / nav_right,
    // up / left the component that names this one; disabled ones are skipped.
    // A slot directory's components navigate among themselves, its focus.
    std::string& focus = scope.empty() ? this->focus : scopeFocus[scope];
    if (!view || focus.empty()) return;
    const auto findC = [&](const std::string& n) -> const scene::UIComponent* {
        const scene::Object* o = scope.empty() ? view->find(n) : view->findIn(scope, n);
        return o ? o->as<scene::UIComponent>() : nullptr;
    };
    const auto& setMap = [&](bool down) -> const std::map<std::string, std::string>& { return down ? navDownSet : navRightSet; };
    const auto navOf = [&](const std::string& n, bool down) -> std::string {
        if (scope.empty())
            if (auto it = setMap(down).find(n); it != setMap(down).end()) return it->second;
        const auto* c = findC(n);
        return c ? (down ? c->navDown : c->navRight) : std::string();
    };
    const auto inverse = [&](const std::string& n, bool down) -> std::string {
        if (!scope.empty()) {
            for (const char* cls : {"BandButton", "BandList", "UIList", "BandSlider", "UIButton", "CheckBox", "BandTextEntry", "UIPicture"})
                for (const scene::Object* o : view->byClassIn(scope, cls))
                    if (const auto* c = o->as<scene::UIComponent>(); c && (down ? c->navDown : c->navRight) == n) return c->name;
            return {};
        }
        for (const auto& [from, to] : setMap(down))
            if (to == n) return from;
        for (const scene::UIComponent* c : view->milo()->root().all<scene::UIComponent>())
            if ((down ? c->navDown : c->navRight) == n && !setMap(down).count(c->name)) return c->name;
        return {};
    };
    const auto disabledName = [&](const std::string& n) { return isDisabled(gfx::UiView::scopedKey(scope, n)); };
    std::string cur = focus;
    for (int guard = 0; guard < 64; ++guard) {
        std::string next;
        switch (button) {
        case kPad_DDown: next = navOf(cur, true); break;
        case kPad_DRight: next = navOf(cur, false); break;
        case kPad_DUp: next = inverse(cur, true); break;
        case kPad_DLeft: next = inverse(cur, false); break;
        default: return;
        }
        if (next.empty() || next == focus) return;
        cur = next;
        if (!disabledName(cur)) break;  // 0x82374160: state 2 only, hidden components count
    }
    if (cur != focus && !disabledName(cur)) setScopeFocus(scope, cur, true);
}

// ui_objects.dta (UIComponent (select_frames 30)), read by RB 0x82270BD0
// and counted down per poll (0x82270768) [C]: 30 frames at 60 Hz.
constexpr double kSelectMs = 500;

void PanelObj::selectStart(ComponentObj* c, int button, int player) {
    // UIComponent select (0x8236F058): Selecting, component_select_start
    // now, component_select after select_frames (30 frames, ui_objects.dta).
    selecting = c->key;
    selectEndMs = ui.nowMs() + kSelectMs;
    selectPlayer = player;
    if (view) view->setSelectProgress(selecting, 0);
    applyStates();
    ui.route("component_select_start", {Value::obj(c), Value::integer(button), Value::integer(player)});
    // C27: Rock Band 2's BandButtons act on the press: measured in the
    // original (docs/spec/gd09_menu_motion.md), the main menu's camera push,
    // the Quickplay sub-menu's fade (its flash from +160 ms), a dialog's
    // panel falling (+75 ms) and the part select's difficulty list (+175 ms)
    // all start within the first frame after the input, with no selecting
    // look in between (SOLO QUICKPLAY stays focused-yellow through the
    // fade); the song list's rows keep the select frames (the list unchanged
    // to +444 ms) [I: measured; the original's BandButton code is not read].
    // GD09_SELECT_LEGACY=1: every component waits select_frames, as before.
    static const bool legacy = SDL_getenv("GD09_SELECT_LEGACY") != nullptr;
    if (!legacy && c->object && c->object->as<scene::BandButton>() && selecting == c->key) {
        // The selecting look stays for the select frames (the original's
        // PRESS START turns yellow on the press and is still yellow as it
        // fades out with the logo, +83..+584 ms, while the screen change's
        // logo fade starts at +83) [I: measured].
        const std::string key = c->key;
        selectEndMs = ui.nowMs();
        pollSelect();
        if (!SDL_getenv("GD09_SELECT_LOOK_LEGACY") && selecting.empty()) {
            selectLook = key, selectLookEndMs = ui.nowMs() + kSelectMs;
            applyStates();
        }
    }
}

void PanelObj::pollSelect() {
    if (!selectLook.empty() && ui.nowMs() >= selectLookEndMs) {
        selectLook.clear();
        applyStates();
    }
    if (!selectLook.empty() && view) view->setSelectProgress(selectLook, float(1.0 - (selectLookEndMs - ui.nowMs()) / kSelectMs));
    if (!selecting.empty() && view) view->setSelectProgress(selecting, float(1.0 - (selectEndMs - ui.nowMs()) / kSelectMs));
    if (selecting.empty() || ui.nowMs() < selectEndMs) return;
    const std::string name = selecting;
    selecting.clear();
    applyStates();
    // The Beatles: Rock Band's SELECT_MSG is (component_select ($component
    // $user)) (system/run/config/macros.dta) [C data]: ui.dta's menu sound,
    // main.dta's can_exit / try_submenu / on_select take the user (the
    // player's config, which answers as a user). Without it main.dta's
    // handlers stopped on $user and the main menu's items opened nothing.
    if (up && ui.current() && ui.current()->hasPanel(this)) {
        const Value user = ui.interp().send("game", "get_player_config", {Value::integer(std::clamp(selectPlayer, 0, 3))}, false);
        ui.route("component_select", {Value::obj(componentByKey(name)), user.type == Value::Type::Object ? user : Value::integer(0)});
    }
    // RB2 (macros.dta SELECT_DONE_MSG: component_select_done) [C data]: its
    // scripts act on some selections once the selecting is done (pause.dta
    // confirm_quit_screen: RESTART's yes). The port sends it right after
    // component_select [I: RB2's frame counts are not read]. RB2's GamePanel
    // is the one with on_button_held.
    const ScriptObject* g = ui.interp().findObject("game");
    if (g && g->handler("on_button_held") && !g->handler("on_pause") && up && ui.current() && ui.current()->hasPanel(this))
        ui.route("component_select_done", {Value::obj(componentByKey(name))});
}

bool PanelObj::buttonDown(int button, int player) {
    if (!selecting.empty()) return true;  // one selection at a time
    if (ComponentObj* c = focused(); c && !isDisabled(c->name()) && c->buttonDown(button, player)) return true;
    if (isDirection(button)) {
        const std::string before = focus;
        navigate(button);
        return focus != before;
    }
    return false;
}

bool PanelObj::buttonUp(int, int) { return false; }

// gd01's UiSystem::mouse on GH2's 3D panels: the hits are the projected
// bounds of what the view drew last frame (gfx::UiView::hits), topmost first.
bool PanelObj::mouse(float x, float y, bool click) {
    if (!view || !view->milo() || !showing) return false;
    if (!selecting.empty()) return true;  // a selection is under way
    for (const auto& [n, c] : components_)
        if (c->isSlider() && c->sliderSelected) {  // a slider being moved keeps the focus; a click sets it
            if (click) ui.buttonDown(kPad_X, 0), ui.buttonUp(kPad_X, 0);
            return true;
        }
    const auto press = [&](int b) {
        ui.buttonDown(b, 0);
        ui.buttonUp(b, 0);
    };
    // Reachable by the pad: the focus, or a component in the navigation.
    const auto navigable = [&](const std::string& n) {
        if (n == focus) return true;
        const auto* me = view->find(n) ? view->find(n)->as<scene::UIComponent>() : nullptr;
        if (me && (!me->navDown.empty() || !me->navRight.empty())) return true;
        for (const scene::UIComponent* o : view->milo()->root().all<scene::UIComponent>())
            if (o->navDown == n || o->navRight == n) return true;
        return false;
    };
    const auto interactive = [](const ComponentObj* c) {
        return c->object && (c->isButton() || c->isList() || c->isSlider() || c->isCheck() || c->isTextEntry() ||
                             c->object->as<scene::UIPicture>());
    };
    // The text boxes are a line tall, more than the glyphs, so stacked
    // entries overlap: of the ones under the pointer, the nearest centre wins.
    std::vector<std::pair<float, const gfx::UiView::Hit*>> under;
    for (const gfx::UiView::Hit& h : view->hits()) {
        constexpr float kPad = 4;
        if (x < h.x0 - kPad || x > h.x1 + kPad || y < h.y0 - kPad || y > h.y1 + kPad) continue;
        const float dx = (x - (h.x0 + h.x1) * 0.5f) / std::max(1.0f, h.x1 - h.x0), dy = (y - (h.y0 + h.y1) * 0.5f) / std::max(1.0f, h.y1 - h.y0);
        under.push_back({dx * dx + dy * dy, &h});
    }
    std::stable_sort(under.begin(), under.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [d, h] : under) {
        const size_t hash = h->key.find('#');
        const std::string name = h->key.substr(0, hash);
        if (!view->find(name)) continue;
        ComponentObj* c = component(name);
        if (!c || !interactive(c) || isDisabled(name) || !view->showing(name) || !navigable(name)) continue;
        if (c->isList() && hash != std::string::npos) {
            // A list keeps its selection in one place: a hover would scroll
            // it, so it takes clicks only (and the wheel), gd01's rule. The
            // click moves the selection to the row (as the pad would), then selects.
            if (!click) return true;
            if (focus != name) setFocus(name, true), ui.updateHelpbar();
            const int row = std::atoi(h->key.c_str() + hash + 1);
            for (int guard = 0; guard < 64; ++guard) {
                const int at = view->listRow(name);
                if (at < 0 || at == row) break;
                ui.routeButton(row > at ? kPad_DDown : kPad_DUp, 0);
                if (view->listRow(name) == at) break;  // it did not move (an end, or a header)
            }
            press(kPad_X);
            return true;
        }
        // RB2's difficulty screen (card C8): a player's slot keeps its own
        // focus in its directory (slot<N>); the pad's presses act on it, so
        // the pointer moves that focus (the slot's FOCUS_MSG sets the
        // difficulty, seldiff.dta diff_select). Before, the click selected
        // the slot's old focus: EASY clicked, MEDIUM played.
        std::string slotScope;
        for (auto& sl : ui.playerSlots())
            if (slotScope.empty() && &sl->panel() == this && !sl->scope().empty() && sl->playerNum() == 0 && scopedComponent(sl->scope(), name))
                slotScope = sl->scope();
        if (!slotScope.empty()) {
            if (scopeFocus[slotScope] != name) setScopeFocus(slotScope, name, true), ui.updateHelpbar();
        } else if (focus != name) {
            setFocus(name, true);
            if (!ui.panelSetsHelpbarOnFocus(this)) ui.updateHelpbar();  // C29 (GAP-049)
        }
        if (click) press(kPad_X);
        return true;
    }
    // [I] A screen with nothing to choose from (the endgame pages, "press a
    // button" screens): a click continues, as select does (gd01's rule).
    if (!click) return false;
    for (const scene::UIComponent* o : view->milo()->root().all<scene::UIComponent>()) {
        const bool choice = o->as<scene::BandButton>() || o->cls == "UIButton" || o->as<scene::UIList>() ||
                            o->as<scene::BandSlider>() || o->as<scene::CheckBox>() || o->as<scene::BandTextEntry>();
        if (choice && view->showing(o->name) && !isDisabled(o->name)) return false;
    }
    press(kPad_X);
    return true;
}

void PanelObj::draw() {
    if (showing && path.rfind("world/", 0) == 0) ui.host().worldDraw();
    if (!view || !showing || sharedOwner) return;  // RB2's sub-panels: their owner draws the milo
    view->setUiFocus(ui.focusPanel() == this);  // BandHighlight's state
    ui.drawView(*view);
}

bool PanelObj::handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) {
    if (beatlesPanelNative(*this, in, msg, args, r)) return true;  // C10: the story panels' natives
    // {$panel iterate <Class> $var body...} (RB's ObjectDir iterate): the
    // body once per object of the class in the panel's milo, $var the
    // component [C data: ui/main.dta, seldiff.dta].
    // {$panel set_frame f} (RB's helpbar, meta.dta): a RndDir's SetFrame,
    // every animatable of the panel's milo at frame f [I].
    if (msg == "set_frame" && !args.empty()) {
        if (view && view->milo())
            for (const auto& o : view->milo()->root().objects)
                if (gfx::ScenePose::endFrame(o.get()) > 0) view->setFrame(o->name, args[0].number());
        return r = Value::integer(0), true;
    }
    // {$panel button_down <button> <player>}: the panel's BUTTON_DOWN_MSG
    // (Interp::send ran it first), then UIPanel's native ButtonDown, the
    // focused component [I: Hmx::Object::Handle falls through to the class].
    // The title's splash_panel turns Start into kPad_X this way (ui/main.dta):
    // a pad's or a guitar's Start went nowhere (GD09-056).
    if (msg == "button_down" && args.size() >= 4) {
        // Rock Band 2's order ($player_num $player $raw_button $action
        // $pad_num): ui/main/main.dta's splash_panel turns Start into
        // {$this button_down ... kAction_Confirm ...}: the action's button [I].
        const int action = UiManager::buttonArgAction(args);
        int raw = UiManager::buttonArgRaw(args);
        // RB2's $raw_button back to the port's codes (UiManager::buttonArgs swaps kPad_Tri / kPad_Circle).
        if (!SDL_getenv("GD09_RAWBUTTON_LEGACY") && in.findObject("profile_mgr")) raw = raw == kPad_Tri ? kPad_Circle : raw == kPad_Circle ? kPad_Tri : raw;
        const int button = action == 1 ? kPad_X : action == 2 ? kPad_Tri : raw;
        buttonDown(button, UiManager::buttonArgPlayer(args));
        return r = Value::integer(0), true;
    }
    if (msg == "button_down" && !args.empty()) {
        buttonDown(int(args[0].number()), args.size() > 1 ? int(args[1].number()) : 0);
        return r = Value::integer(0), true;
    }
    if ((msg == "add_sink" || msg == "remove_sink") && !args.empty() && !SDL_getenv("GD09_PANELSINK_LEGACY")) {
        const Value v = in.evalValue(args[0]);
        const std::string n = v.type == Value::Type::Object && v.object ? v.object->name() : v.str();
        sinks.erase(std::remove(sinks.begin(), sinks.end(), n), sinks.end());
        if (msg == "add_sink" && !n.empty()) sinks.push_back(n);
        return r = Value::integer(0), true;
    }
    // RB's practice mode (M7, GD09-009): its vocal mode is not there yet.
    if (msg == "set_in_vocal_mode" && className() == "PracticePanel") return in.onStub(name(), msg, Value::integer(0)), r = Value::integer(0), true;
    // RB's MetaPanel: {$this meta_music} (meta.dta) [C data].
    if (msg == "meta_music" && className() == "MetaPanel") return r = Value::obj(in.findObject("meta_music")), true;
    if (msg == "iterate" && args.size() >= 2) {
        r = Value::integer(0);
        if (!view || !view->milo()) return true;
        std::string var = args[1].str();
        if (!var.empty() && var[0] == '$') var = var.substr(1);
        const Value saved = in.var(var);
        // A class's objects, its derived classes' too (RB's iterate is
        // IsA: shop_instrument.dta's UIList over the BandLists).
        std::vector<scene::Object*> objs = view->milo()->root().byClass(args[0].str());
        if (args[0].str() == "UIList")
            for (const char* sub : {"BandList", "BandSwatch"})
                for (scene::Object* o : view->milo()->root().byClass(sub)) objs.push_back(o);
        if (args[0].str() == "EventTrigger" && !SDL_getenv("GD09_FXMOVIES_OFF"))  // C27: UITrigger is an EventTrigger (fx_panel.dta choose_movie) [C data]
            for (scene::Object* o : view->milo()->root().byClass("UITrigger")) objs.push_back(o);
        if (args[0].str() == "UISlider")  // RB2's options_audio.milo: BandSlider (options_audio.dta iterates UISlider) [C data]
            for (scene::Object* o : view->milo()->root().byClass("BandSlider")) objs.push_back(o);
        for (scene::Object* o : objs) {
            ComponentObj* c = component(o->name);
            if (!c) continue;
            in.var(var) = Value::obj(c);
            for (size_t k = 2; k < args.size(); ++k) r = in.evalValue(args[k]);
        }
        in.var(var) = saved;
        return true;
    }
    // RB's panels: wait for session_mgr's next local player (ui/rb_natives.cpp).
    if (msg == "wait_for_session_ready") return ui.setSessionWaiter(this), r = Value::integer(0), true;
    const auto argStr = [&](size_t i) { return i < args.size() ? nameOf(args[i]) : std::string(); };
    r = Value::integer(0);
    if (msg == "is_up") return r = Value::integer(up ? 1 : 0), true;
    if (msg == "load") return load(), true;
    if (msg == "unload") return unload(), true;
    if (msg == "enter") return enter(), true;
    if (msg == "exit") return exit(), true;
    // The world panel's directory is the venue's `world` (finish_load names it so).
    ScriptObject* world = path.rfind("world/", 0) == 0 ? ui.host().worldScript() : nullptr;
    if (msg == "loaded_dir") return r = Value::obj(world ? world : this), true;
    if (msg == "set_name") return true;  // {{$this loaded_dir} set_name world main}
    // Rock Band 2's sub-panels that draw from another panel's milo
    // (ui/main/main.dta: main_quickplay_panel's finish_load {$this
    // set_loaded_dir_shared {main_panel loaded_dir}}) [C data]. The milo holds
    // a group per panel (main.milo: main_quickplay_panel.grp, options_panel.grp
    // ...) holding its buttons [C data]. The sub-panel takes the owner's
    // view: its components, focus and navigation are that milo's objects
    // (solo.btn ...), the owner draws it. The group shows while the panel
    // is up (ui/rb2_main_panel.cpp) [I: the original's MainPanel is not read].
    // training.dta's training_menu_panel says set_loaded_dir {main_panel
    // loaded_dir} (main.milo holds training_menu_panel.grp) [C data]: the
    // same sharing [I: the original's difference between the two not read].
    if (msg == "set_loaded_dir_shared" || msg == "set_loaded_dir" || msg == "unset_loaded_dir") {
        const bool set = msg != "unset_loaded_dir";
        auto* owner = set ? (!args.empty() && args[0].type == Value::Type::Object ? dynamic_cast<PanelObj*>(args[0].object) : nullptr)
                          : sharedOwner;
        if (owner && !owner->loaded) owner->load();
        if (set && owner && owner->view) view = owner->view;
        if (!set && sharedOwner) components_.clear(), view.reset();
        sharedOwner = set ? owner : nullptr;
        return true;
    }
    if (msg == "paused") return r = Value::integer(paused ? 1 : 0), true;
    if (msg == "set_paused") return paused = !args.empty() && args[0].truthy(), true;
    if (msg == "set_showing") return showing = !args.empty() && args[0].truthy(), true;
    if (msg == "showing") return r = Value::integer(showing ? 1 : 0), true;
    if (msg == "set_focus") {
        const std::string n = argStr(0);
        // Audit 3 batch 5 (A3-010): a script's set_focus sends FOCUS_MSG as a
        // button's focus move does (options_vocal.dta: SELECT_MSG focuses
        // vocalhudtype.lst and its FOCUS_MSG sets CANCEL / CONFIRM SETTING;
        // the original shows that helpbar in the edit state) [I: measured,
        // fa/orig/st/nA_O3.png]. GD09_SETFOCUSMSG_LEGACY=1: silent.
        static const bool focusMsgLegacy = SDL_getenv("GD09_SETFOCUSMSG_LEGACY") != nullptr;
        if (n.empty() || component(n)) setFocus(n, !focusMsgLegacy && !n.empty() && loaded);
        else if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: %s set_focus %s: no such component (loaded %d)", name().c_str(), n.c_str(), int(loaded));
        return true;
    }
    if (msg == "focus_name") return r = Value::symbol(focus), true;
    if (msg == "find" || msg == "find_self") return r = Value::obj(component(argStr(0))), true;
    // C10: {$this exists instarank.lbl} (endgame.dta ENDGAME_PANEL_COMMON_ENTER:
    // the leaderboard line hidden when ranking is off). GD09_RESULTS_LEGACY=1: unhandled.
    if (msg == "exists" && !SDL_getenv("GD09_RESULTS_LEGACY")) return r = Value::integer(component(argStr(0)) ? 1 : 0), true;
    if (msg == "enable") return enable(argStr(0)), true;
    if (msg == "disable") return disable(argStr(0), args.size() > 1 && args[1].isNumber() ? args[1].integerValue() : kPad_DDown), true;
    if (msg == "foreach_player") return r = ui.foreachPlayer(args), true;
    // The world panel passes the rest to its directory, the venue (world_panel
    // enter: {handle ($this single_player)}).
    if (world) {
        r = in.send(world, msg, args, false);
        return !r.isUnhandled();
    }
    return false;
}

Value PanelObj::getProp(Interp& in, const std::string& key) { return ScriptObject::getProp(in, key); }

// ---------------------------------------------------------------- screens

ScreenObj::ScreenObj(UiManager& u, const std::string& name, const std::string& cls) : ScriptObject(name, cls), ui(u) {}

std::vector<PanelObj*> ScreenObj::panels() const {
    std::vector<PanelObj*> out;
    const DataNode* p = handler("panels");
    if (!p) return out;
    for (size_t k = 1; k < p->children.size(); ++k) {
        const DataNode& n = p->children[k];
        if (!n.isText()) continue;
        if (PanelObj* panel = ui.panel(n.s)) out.push_back(panel);
        else ui.logOnce("ui: screen " + name() + ": no panel " + n.s);
    }
    return out;
}

PanelObj* ScreenObj::focusPanel() const {
    if (focusOverride) return focusOverride;
    const DataNode* f = handler("focus");
    if (f && f->children.size() > 1 && f->children[1].isText()) return ui.panel(f->children[1].s);
    // RB's screens with (player_panels (panel <p>) ...): every player's
    // focus is in <p> (one local player for now) [I] (GD09-005: the
    // per-slot player panels of the band screens).
    if (const DataNode* pp = handler("player_panels"))
        if (const DataNode* panel = pp->find("panel"); panel && panel->children.size() > 1 && panel->children[1].isText())
            return ui.panel(panel->children[1].s);
    // RB2's dialog screens without a (focus) (main.dta
    // main_leaderboard_offline_screen: (panels dialog_panel), a SELECT_MSG)
    // take their one dialog's buttons [I: UIScreen's default focus not
    // read; only that shape, C12].
    if (const DataNode* ps = handler("panels"); ps && ps->children.size() == 2 && ps->children[1].isText() && ps->children[1].s == "dialog_panel")
        return ui.panel("dialog_panel");
    return nullptr;
}

bool ScreenObj::flag(const std::string& key, bool def) const {
    if (auto it = props.find(key); it != props.end()) return it->second.truthy();
    const DataNode* h = handler(key);
    if (!h || h->children.size() < 2) return def;
    const DataNode& v = h->children[1];
    if (v.type == DataNode::Type::Int) return v.i != 0;
    if (v.isText()) return v.s != "FALSE" && v.s != "0";
    return def;
}

bool ScreenObj::hasPanel(const PanelObj* p) const {
    const auto ps = panels();
    return std::find(ps.begin(), ps.end(), p) != ps.end();
}

bool ScreenObj::inBackChain(const ScreenObj* s) const {
    const ScreenObj* cur = back;
    for (int guard = 0; cur && guard < 64; ++guard) {
        if (cur == s) return true;
        if (!cur->flag("allow_back", true)) return false;
        cur = cur->back;
    }
    return false;
}

ScreenObj* ScreenObj::backTarget() {
    if (handler("back")) {
        const Value b = ui.interp().evalValue(getProp(ui.interp(), "back"));  // ($lose_confirm_screen_return_to)
        if (b.isText() || b.type == Value::Type::Object) return ui.screen(nameOf(b));
        return nullptr;
    }
    return back;
}

bool ScreenObj::nativeButtonDown(int button, int player) {
    // RB's UIScreen button_down (0x8225AEE8) [C]: when the screen allows the
    // player (allow_player), kPad_Tri with a (back <screen>) runs {ui
    // goto_screen <back> ... TRUE}. There is no history: a screen without
    // (back ...) does nothing on kPad_Tri (game_screen, the loading screens;
    // GH2's GHScreen went back to the screen it came from, which made the red
    // fret before a song's first note reload the song: GD09-024).
    if (button != kPad_Tri) return false;
    // Audit 3 E (A3-038): the (back ...) is evaluated only after the focus
    // panel passed on the button: song_select_screen's back turns the
    // setlist mode off, which ran before the panel's undo saw the press.
    // GD09_BACKEVAL_LEGACY=1: evaluated first.
    static const bool evalLegacy = SDL_getenv("GD09_BACKEVAL_LEGACY") != nullptr;
    ScreenObj* target = nullptr;
    if (evalLegacy) {
        target = backTarget();
        if (!target) return false;
    } else if (!handler("back") && !back) {
        return false;
    }
    if (PanelObj* fp = focusPanel(); fp && fp->claimsBack()) return false;  // the port's pop-up: back closes it
    if (PanelObj* fp = focusPanel()) {
        Value r = ui.callScript(fp, "button_down", ui.buttonArgs(button, player));
        if (!r.isUnhandled()) return true;
    }
    if (!evalLegacy && !(target = backTarget())) return false;
    ui.gotoScreen(target->name(), true);
    ui.route("screen_back", {});
    return true;
}

bool ScreenObj::handleNative(Interp&, const std::string& msg, std::vector<Value>& args, Value& r) {
    r = Value::integer(0);
    if (msg == "backwards_anim") return ui.setBackwardsAnim(), true;
    // The Beatles' difficulty screen (seldiff.dta update_helpbar,
    // is_part_locked): the local players may select, the guitar parts are
    // not locked [I].
    if (msg == "locals_can_select") return r = Value::integer(1), true;
    if (msg == "guitar_parts_locked") return r = Value::integer(0), true;
    // RB2's {{ui current_screen} focus_panel} (tour.dta tour_band_create_panel) [C data] (C26).
    if (msg == "focus_panel") return r = Value::obj(ui.current() == this ? ui.focusPanel() : nullptr), true;
    // Audit 3 batch 5 (A3-021): {<screen> register_user_confirm $player}
    // (UiManager::finishTransition sends the confirm again on the pop back).
    if (msg == "register_user_confirm") {
        int player = 0;
        if (!args.empty() && args[0].isNumber()) player = args[0].integerValue();
        else if (!args.empty() && args[0].type == Value::Type::Object && args[0].object) {
            const std::string& n = args[0].object->name();
            size_t k = n.find_last_not_of("0123456789");
            if (k != std::string::npos && k + 1 < n.size()) player = std::atoi(n.c_str() + k + 1);
        }
        return ui.registerUserConfirm(this, player), true;
    }
    // saveload.dta's autoload / autosave asks: the port saves rb_profile.json itself [I] (C26).
    if (name() == "save_screen" && (msg == "is_reason_to_autoload" || msg == "is_reason_to_autosave")) return r = Value::integer(0), true;
    // RB's reenter_screen (UIScreen 0x8225ACB0; global.dta game_restart:
    // lose / pause RESTART): every panel of the screen exits, then every one
    // enters again, in place (the game panel reloading its song), with the
    // screen up or pushed below the current one [C: the two passes; I: they
    // are Exit and Enter]. The port's lose / win screens replace the game
    // screen (UiManager::syncScreen): there it is gone to again [I].
    if (msg == "reenter_screen") {
        const auto& below = ui.pushedScreens();
        if (ui.current() != this && std::find(below.begin(), below.end(), this) == below.end()) return ui.gotoScreen(name()), true;
        for (PanelObj* p : panels())
            if (p->up) p->exit();
        for (PanelObj* p : panels())
            if (!p->up) p->enter();
        return true;
    }
    if (msg == "reset_ambient" || msg == "turn_off_ambient" || msg == "wait_for_sfx") return true;
    if (msg == "enable" || msg == "disable") {
        if (!args.empty() && args[0].type == Value::Type::Object)
            if (auto* c = dynamic_cast<ComponentObj*>(args[0].object)) {
                if (msg == "enable") c->panel->enable(c->name());
                else c->panel->disable(c->name(), args.size() > 1 && args[1].isNumber() ? args[1].integerValue() : kPad_DDown);
            }
        return true;
    }
    if (msg == "set_focus_panel") {
        // UIScreen::SetFocusPanel: the panel buttons go to (endgame_encore_screen's).
        if (!args.empty())
            if (auto* p = dynamic_cast<PanelObj*>(args[0].type == Value::Type::Object ? args[0].object : ui.panel(args[0].str()))) focusOverride = p;
        return true;
    }
    if (msg == "focus_name") {
        PanelObj* p = focusPanel();
        return r = Value::symbol(p ? p->focus : std::string()), true;
    }
    if (msg == "is_up") return r = Value::integer(ui.current() == this ? 1 : 0), true;
    // RB's MultiFocusScreen: update <slot> / export_all <msg> to the player slots (ui/rb_multifocus.h).
    if (msg == "update" && !args.empty() && args[0].type == Value::Type::Object) {
        if (auto* sl = dynamic_cast<PlayerSlotObj*>(args[0].object)) sl->dispatch("update"), ui.checkSlotsReady();
        return true;
    }
    if (msg == "export_all") {
        const std::string m = args.empty() ? std::string() : args[0].str();
        for (size_t k = 0; k < ui.playerSlots().size(); ++k) ui.playerSlots()[k]->dispatch(m);
        return true;
    }
    // MultiFocusScreen's all_ready (RB 0x8282DE20) [C]: every slot's
    // is_ready, then the screen's own (is_ready) handler (none: ready).
    if (msg == "all_ready" && !ui.playerSlots().empty()) {
        for (auto& sl : ui.playerSlots())
            if (!sl->ready()) return r = Value::integer(0), true;
        const Value own = handler("is_ready") ? ui.callScript(this, "is_ready") : Value::integer(1);
        return r = Value::integer(own.isUnhandled() || own.truthy() ? 1 : 0), true;
    }
    // get_panel_from_slot_num (RB 0x8282DAB8): the slot object of that number.
    if (msg == "get_panel_from_slot_num" && !ui.playerSlots().empty()) {
        const int n = args.empty() ? -1 : args[0].integerValue();
        return r = n >= 0 && size_t(n) < ui.playerSlots().size() ? Value::obj(ui.playerSlots()[size_t(n)].get()) : Value::integer(0), true;
    }
    if (msg == "get_player_num_from_slot_num") return r = ui.interp().send("gamecfg", msg, args), true;
    // RB's UIScreen has_panel <panel>: whether the panel is one of the screen's [C data: main.dta].
    if (msg == "has_panel") {
        const std::string want = args.empty() ? std::string() : args[0].type == Value::Type::Object && args[0].object ? args[0].object->name() : args[0].str();
        bool has = false;
        for (PanelObj* p : panels()) has = has || p->name() == want;
        return r = Value::integer(has ? 1 : 0), true;
    }
    if (msg == "foreach_player") return r = ui.foreachPlayer(args), true;
    // Other messages go on to the focus panel: its natives (credits_screen's
    // {$this num_lines}), then its script (sel_guitar_new_screen's {$this
    // choose_skins}) [I: UIScreen::Handle's forwarding].
    if (PanelObj* fp = focusPanel()) {
        if (fp->handleNative(ui.interp(), msg, args, r)) return true;
        if (fp->handler(msg)) return r = ui.callScript(fp, msg, args), true;
    }
    return false;
}

}  // namespace ui
