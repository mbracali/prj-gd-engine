// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "ui/ui_manager.h"
#include "ui/rb_multifocus.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include "ui/port_draw.h"
#include <cstring>
#include <ctime>
#include <functional>
#include <map>
#include <unordered_set>

#include "data/game_data.h"
#include "game/camera_director.h"
#include "input/input.h"
#include "render/canvas.h"
#include "render/post_fx.h"
#include "render/renderer.h"
#include "render/scene_gpu.h"
#include "render/ui_view.h"
#include "scene/milo.h"
#include "scene/ui_objects.h"
#include "scene/ui_styles.h"
#include "scene/world_objects.h"
#include "script/tasks.h"
#include "ui/campaign.h"
#include "ui/char_select.h"
#include "ui/natives.h"
#include "ui/screen_text.h"
#include "ui/ui_host.h"
#include "ui/ui_objects.h"

namespace ui {

// The game's language (0x82271390): the console's, one of eng fre deu ita
// esl (0x82275468; anything else eng) [C]. The port takes the system's first
// preferred language in its place [I]; GD09_LANGUAGE=eng|fre|deu|ita|esl forces it.
std::string systemLanguage() {
    const auto& known = scene::Locale::languages();
    if (const char* l = SDL_getenv("GD09_LANGUAGE"); l && std::find(known.begin(), known.end(), l) != known.end()) return l;
    int count = 0;
    std::string lang = "eng";
    if (SDL_Locale** locales = SDL_GetPreferredLocales(&count)) {
        if (count > 0 && locales[0] && locales[0]->language) {
            const std::string code = locales[0]->language;
            if (code == "fr") lang = "fre";
            else if (code == "de") lang = "deu";
            else if (code == "it") lang = "ita";
            else if (code == "es") lang = "esl";
        }
        SDL_free(locales);
    }
    return lang;
}

namespace {

bool isDirection(int b) { return b == kPad_DUp || b == kPad_DDown || b == kPad_DLeft || b == kPad_DRight; }

// The UI manager object ({ui goto_screen x}, handler 0x8236B8B0) with the
// (ui ...) list's handlers (the menu sounds).
class UiObj : public ScriptObject {
public:
    explicit UiObj(UiManager& ui) : ScriptObject("ui", "UIManager"), ui_(ui) {}
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>& args, Value& r) override {
        const auto argStr = [&](size_t i) { return i < args.size() ? args[i].str() : std::string(); };
        r = Value::integer(0);
        // {ui goto_screen <screen> <force> <back>}: the third argument plays
        // the backward transition (RB's scripts: {ui goto_screen x FALSE TRUE}).
        if (msg == "goto_screen") return ui_.gotoScreen(argStr(0), args.size() > 2 && args[2].truthy()), true;
        if (msg == "reset_screen") return ui_.resetScreen(argStr(0)), true;
        // RB: {ui sync_screen <screen> <depth>}: the band's screen change, local here [I: the network sync].
        if (msg == "sync_screen") return ui_.syncScreen(argStr(0), args.size() > 1 ? int(args[1].integerValue()) : 0), true;
        if (msg == "push_screen") return ui_.pushScreen(argStr(0)), true;
        if (msg == "pop_screen") return ui_.popScreen(argStr(0)), true;
        if (msg == "current_screen") return r = Value::obj(ui_.current()), true;
        if (msg == "focus_panel") return r = Value::obj(ui_.focusPanel()), true;
        if (msg == "in_transition") return r = Value::integer(ui_.inTransition() ? 1 : 0), true;
        if (msg == "set_virtual_dpad" || msg == "use_joypad") return true;
        if (msg == "music_start") return true;  // the in-game music start (beatmatch); nothing for the UI
        return false;
    }

private:
    UiManager& ui_;
};

}  // namespace

UiManager::UiManager(const GameData& data, Canvas& canvas, UiHost& host, Input& input)
    : data_(data), canvas_(canvas), host_(host), input_(input), session_(std::make_unique<Session>()) {}

UiManager::~UiManager() {
    // Objects the interpreter owns refer to this manager; drop them first.
    interp_.resolver = nullptr;
    interp_.tasks().clear();
}

void UiManager::logOnce(const std::string& what) {
    if (logged_.insert(what).second) SDL_Log("%s", what.c_str());
}

std::string UiManager::localize(const std::string& token) const {
    if (token == "port_gamepads") return "GAMEPADS";  // the port's main-menu help item
    if (token == "gd_uab_start") return "START";      // the help bar's START access button (universal_mechanisms.md 1.1.3)
    return locale_ ? locale_->text(token) : token;
}

int UiManager::macroInt(const std::string& name, int def) const {
    auto it = macros_.find(name);
    if (it == macros_.end() || it->second.children.empty()) return def;
    const DataNode& v = it->second.children[0];
    return v.type == DataNode::Type::Int ? v.i : v.type == DataNode::Type::Float ? int(v.f) : def;
}

const std::string& UiManager::savePath() const { return save_->path(); }

std::unique_ptr<gfx::UiView> UiManager::makeView(const std::string& path, std::string* error) {
    if (!data_.exists(path)) {
        if (error) *error = "missing";
        return nullptr;
    }
    if (headless_) {
        // Still parse it (the --uitest checks the components).
        try {
            library_->load(path);
        } catch (const std::exception& e) {
            if (error) *error = e.what();
        }
        return nullptr;
    }
    try {
        auto v = std::make_unique<gfx::UiView>(data_, *library_, *styles_, *locale_, *cache_);
        v->setTexMovieSource([this](const std::string& type, const std::string& file) { return texMovieTexture(type, file); });
        v->load(path);
        return v;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return nullptr;
    }
}

// RB2's TexMovie types (ui_objects.dta (TexMovie (types (shell (change_file
// {if_else {exists game} {random_elem ("videos/shell1.bik" ...)}
// kDataUnhandled}))))): the type's change_file picks the video once (one
// for the session [I: when RB2 picks again]); unhandled, the TexMovie's own
// file (shell_movie.tmov: shell1.bik).
uint32_t UiManager::texMovieTexture(const std::string& type, const std::string& file) {
    auto it = texMovieFiles_.find(type);
    if (it == texMovieFiles_.end()) {
        std::string pick = file;
        const DataNode* objs = boot_ ? boot_->find("objects") : nullptr;
        const DataNode* cls = objs ? objs->find("TexMovie") : nullptr;
        const DataNode* types = cls ? cls->find("types") : nullptr;
        const DataNode* t = types ? types->find(type) : nullptr;
        if (const DataNode* cf = t ? t->find("change_file") : nullptr; cf && cf->children.size() > 1) {
            const Value v = interp().eval(cf->children[1]);
            if (v.isText() && !v.isUnhandled()) pick = v.s.substr(v.s.find_last_of('/') + 1);
        }
        SDL_Log("ui: TexMovie %s plays %s", type.c_str(), pick.c_str());
        it = texMovieFiles_.emplace(type, pick).first;
    }
    return host_.texMovie(it->second);
}

ScreenText& UiManager::screenText() { return *text_; }

bool UiManager::init(std::string& error, bool headless) {
    headless_ = headless;
    try {
        library_ = std::make_unique<scene::MiloLibrary>(data_);
        styles_ = std::make_unique<scene::UiStyles>();
        styles_->load(data_);
        locale_ = std::make_unique<scene::Locale>();
        locale_->load(data_, systemLanguage());
        if (!headless_) {
            cache_ = std::make_unique<gfx::SceneCache>(canvas_.renderer().device());
            text_ = std::make_unique<ScreenText>(data_, *library_, *cache_);
        }
    } catch (const std::exception& e) {
        error = std::string("UI resources: ") + e.what();
        return false;
    }
    interp_.locale = locale_->strings();
    interp_.language = systemLanguage();
    interp_.seed(uint32_t(std::time(nullptr)));
    if (const char* l = SDL_getenv("GD09_UILOG")) interp_.logReport = *l && *l != '0';
    save_ = std::make_unique<SaveFile>(SDL_getenv("GD09_SAVE_DIR") ? std::string(SDL_getenv("GD09_SAVE_DIR")) : std::string());
    for (int i = 0; i < Career::kHighScores; ++i) career_.dummyNames[size_t(i)] = localize("highscore_dummy_" + std::to_string(i));

    registerUiClasses(*this, interp_);
    installNatives(*this, interp_, natives_);
    auto uiObj = std::make_unique<UiObj>(*this);
    interp_.registerObject(uiObj.get());
    ScriptObject* uiRaw = uiObj.get();
    natives_.push_back(std::move(uiObj));
    interp_.resolver = [this](const std::string& name) { return resolve(name); };

    try {
        loader_ = std::make_unique<ScriptLoader>(data_);
        // The root script: RB / RB2 config/band.dta, The Beatles: Rock Band
        // config/proj9.dta [C data: the archive list].
        rootScript_ = data_.exists("config/gen/band.dtb") || !data_.exists("config/gen/proj9.dtb") ? "config/band.dta" : "config/proj9.dta";
        boot_ = &interp_.keep(loader_->load(rootScript_));
    } catch (const std::exception& e) {
        error = rootScript_ + ": " + e.what();
        return false;
    }
    macros_ = loader_->macros;
    modes_ = boot_->find("modes");
    // The UI's environ ambient (ui (env (ambient r g b))) [C data], see
    // gfx::UiView::setDefaultAmbient.
    for (const DataNode& n : boot_->children)
        if (n.isList() && n.children.size() > 1 && n.children[0].isText() && n.textAt(0) == "ui")
            if (const DataNode* env = n.find("env"))
                if (const DataNode* a = env->find("ambient"); a && a->children.size() > 3)
                    gfx::UiView::setDefaultAmbient(a->floatAt(1), a->floatAt(2), a->floatAt(3));
    // $syscfg: the system config (config/gh2.dta and its includes), read
    // by {find $syscfg ...} (modes.dta practice's pre_processed_audio,
    // cheats_funcs.dta) [C data].
    interp_.var("syscfg") = interp_.toValue(*boot_);
    // The players' and their matchers' handlers: gh2.dta (player (handlers
    // ...)) (Player, 0x822C9720) and (beatmatch (player_matcher_handlers
    // ...)) (PlayerMatcher, 0x822E44B0) [C].
    {
        const DataNode* player = boot_->find("player");
        const DataNode* ph = player ? player->find("handlers") : nullptr;
        const DataNode* beat = boot_->find("beatmatch");
        const DataNode* mh = beat ? beat->find("player_matcher_handlers") : nullptr;
        for (int p = 0; p < 2; ++p) {
            if (ScriptObject* o = interp_.findObject("player" + std::to_string(p)); o && ph) o->addHandlers(*ph, 1);
            if (ScriptObject* o = interp_.findObject("player_matcher" + std::to_string(p)); o && mh) o->addHandlers(*mh, 1);
        }
    }
    if (const DataNode* j = boot_->find("joypad")) {
        if (const DataNode* h = j->find("hold_ms")) holdMs_ = h->floatAt(1);
        if (const DataNode* r = j->find("repeat_ms")) repeatMs_ = r->floatAt(1);
    }
    const DataNode* uiList = boot_->find("ui");
    if (uiList) uiRaw->addHandlers(*uiList, 1);
    interp_.run(*boot_);
    for (const char* sub : {"system", "ui"}) {
        const DataNode* list = boot_->find(sub);
        const DataNode* init = list ? list->find("init") : nullptr;
        // RB's (system ...) has no (init ...); only (ui (init ...)) is required [C data].
        if (!init) {
            if (std::string(sub) == "system") continue;
            error = rootScript_ + ": no (" + sub + " (init ...))";
            return false;
        }
        interp_.runList(*list, 1);
        interp_.runList(*init, 1);
    }
    runPortScripts();
    // The long cheats: ((<buttons>) {script}) each, the buttons kPad_*
    // through config/long_cheats.dta's G_GREEN.. macros (HX_XBOX).
    if (const DataNode* lc = boot_->find("long_cheats"))
        for (size_t k = 1; k < lc->children.size(); ++k) {
            const DataNode& c = lc->children[k];
            if (!c.isList() || c.children.size() < 2 || !c.children[0].isList()) continue;
            LongCheat cheat;
            for (const DataNode& b : c.children[0].children)
                cheat.buttons.push_back(b.type == DataNode::Type::Int ? b.i : b.isText() ? macroInt(b.s, -1) : -1);
            cheat.script = &c.children[1];
            if (!cheat.buttons.empty()) longCheats_.push_back(std::move(cheat));
        }
    // The port's band in every save (Career::kGlitches): GH2's default look,
    // main.dta's reset_player_settings (punk1) with its first guitar.
    {
        Session::PlayerCfg cfg;
        chars::validate(*this, cfg);
        career_.glitchesLook = {cfg.character, cfg.outfit, cfg.guitar, cfg.skin};
        career_.clear();
        if (interp_.findObject("profile_mgr")) readSavedOptions();  // RB2 (C12): the saved options (lefty) again after the clear
        campaign::unlockGlitches(*this);  // everything unlocked (a fresh save's default: not marked)
        career_.needsSave = false;
    }
    if (firstScreen_.empty()) firstScreen_ = interp_.var("first_screen").str();
    lastWall_ = double(SDL_GetTicksNS()) / 1e6;
    return true;
}

void UiManager::start(bool noSplashes, const std::string& screen) {
    if (!screen.empty()) firstScreen_ = screen;
    lastWall_ = double(SDL_GetTicksNS()) / 1e6;
    if (!noSplashes && !headless_) {
        // App init (0x82120208): ui/pub_splash.milo, activision_splash.milo,
        // harmonix_splash.milo, each a still picture while the game loads [C].
        // Audit 3 F1 (A3-001): Rock Band 2's cards, ui/splash/startup_esrb,
        // startup_mtv, startup_harmonix, startup_ea, each a still on black
        // held min_splash_time (ui.dta: 3 s) [C data; measured 0.75-4.0,
        // 4.0-7.5, 7.5-11.0, 11.0-14.25 s]. GD09_SPLASH_LEGACY=1: none (GH2's list).
        if (!SDL_getenv("GD09_SPLASH_LEGACY") && interp_.findObject("profile_mgr"))
            for (const char* s : {"ui/splash/gen/startup_esrb.milo_xbox", "ui/splash/gen/startup_mtv.milo_xbox", "ui/splash/gen/startup_harmonix.milo_xbox",
                                  "ui/splash/gen/startup_ea.milo_xbox"})
                if (auto v = makeView(s)) splashViews_.push_back(std::move(v));
        // The Beatles: Rock Band's cards: ui/startup/gen/startup_*_keep [C data:
        // the archive list]; the order is a TEMPORARY approximation [I], to be
        // checked against the original (a Xenia capture).
        if (splashViews_.empty() && !SDL_getenv("GD09_SPLASH_LEGACY") && interp_.findObject("profile_mgr"))
            // C10: the order the original shows them (xref 01_boot_mtvgames,
            // _applecorps, _harmonix, _ea) [M]. GD09_SPLASHDT_LEGACY=1: Apple first.
            for (const char* s : SDL_getenv("GD09_SPLASHDT_LEGACY")
                                     ? std::vector<const char*>{"ui/startup/gen/startup_applelogo_keep.milo_xbox", "ui/startup/gen/startup_mtv_keep.milo_xbox",
                                                                "ui/startup/gen/startup_harmonix_keep.milo_xbox", "ui/startup/gen/startup_ea_keep.milo_xbox"}
                                     : std::vector<const char*>{"ui/startup/gen/startup_mtv_keep.milo_xbox", "ui/startup/gen/startup_applelogo_keep.milo_xbox",
                                                                "ui/startup/gen/startup_harmonix_keep.milo_xbox", "ui/startup/gen/startup_ea_keep.milo_xbox"})
                if (data_.exists(s))
                    if (auto v = makeView(s)) splashViews_.push_back(std::move(v));
        if (splashViews_.empty())
            for (const char* s : {"ui/gen/pub_splash.milo_xbox", "ui/gen/activision_splash.milo_xbox", "ui/gen/harmonix_splash.milo_xbox"})
                if (auto v = makeView(s)) splashViews_.push_back(std::move(v));
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: %d boot cards", int(splashViews_.size()));
        if (!splashViews_.empty()) {
            splash_ = 0, splashMs_ = 0;
            return;
        }
    } else if (SDL_getenv("GD09_UILOG")) {
        SDL_Log("ui: no boot cards (%s)", noSplashes ? "skipped" : "headless");
    }
    gotoScreen(firstScreen_);
}

extern const char* const kPortScreens;

void UiManager::runPortScripts() {
    // The port's own screens (ui/port_screens.cpp): the Gamepads screen,
    // and (port_patches ...) handlers added to the game's screens.
    try {
        const DataNode& tree = interp_.keep(loader_->preprocessTree(parseDtaText(kPortScreens), "ui/port.dta"));
        interp_.run(tree);
        if (const DataNode* patches = tree.find("port_patches"))
            for (size_t k = 1; k < patches->children.size(); ++k) {
                const DataNode& p = patches->children[k];
                if (!p.isList() || p.children.empty() || !p.children[0].isText()) continue;
                if (ScriptObject* o = interp_.findObject(p.children[0].s)) o->addHandlers(p, 1);
            }
    } catch (const std::exception& e) {
        SDL_Log("ui: the port's screens: %s", e.what());
    }
}

void UiManager::portPanelLoaded(PanelObj* p) {
    // Audio Settings' poster (game_settings.milo) stands 40 units higher
    // than Video Settings' (its mesh at z 20, not -20) and is taller: its top
    // and top tape (z 223) were above the 16:9 picture's top (z ~216). The
    // port lowers the poster, its tape, title and sliders by 24 units (the
    // walls stay) so all of it shows [I: the original's framing not
    // compared with a capture].
    if (p->name() == "audio_settings_panel" && p->view && p->view->milo()) {
        scene::Directory& root = p->view->milo()->root();
        if (!root.get("vs_poster.mesh") || audioPosterLowered_.count(&root)) return;
        audioPosterLowered_.insert(&root);
        for (const auto& o : root.objects) {
            if (o->name.rfind("vs_wall", 0) == 0) continue;
            if (auto* t = const_cast<scene::Trans*>(gfx::transOf(o.get())); t && t->parent.empty()) t->local.pos[2] -= 24;
        }
        return;
    }
    // Options gets Enhanced Options (the port's own entry; [I] not in GH2)
    // after Video Settings, as a copy of its button. GH2's six buttons keep
    // their order and their staggered x; the seven share the six's column
    // down to a row below Credits, each scaled to the closer rows. The rows
    // keep options.milo's own gaps (audio 42, video 12.5, data -20, memory
    // card -52, bonus -84, credits -109 [C data]: Credits sits 25 below
    // Bonus Videos, not 32); Enhanced Options takes a copy of the video ->
    // data gap.
    // Rock Band 2's options_panel draws from main_panel's milo (main.milo's
    // options_panel.grp, set_loaded_dir_shared [C data]): its rows are
    // patched when main_panel loads (C14; options_panel has no view of its own).
    if ((p->name() != "options_panel" && p->name() != "main_panel") || !p->view || !p->view->milo()) return;
    scene::Directory& root = p->view->milo()->root();
    if (p->name() == "main_panel" && !root.get("options_panel.grp")) return;
    if (root.get("port_enhanced.btn")) return;
    // Rock Band's options (ui/options.dta: audio, gameplay, calibrate_av,
    // characterdata) [C data]: Enhanced Options goes under the last row as a
    // copy of it, one row's gap further, the navigation wrapped through it [I].
    if (root.get("characterdata.btn")) {
        // The four rows sorted top to bottom (z, the milo's up); the new one a
        // row's gap under the lowest.
        std::vector<scene::BandButton*> rows;
        // Rock Band 2's (ui/options/options.dta: gameplay, console, characterdata,
        // calibrate_av) [C data] has console.btn where Rock Band 1 had audio.btn.
        for (const char* n : {"audio.btn", "console.btn", "gameplay.btn", "characterdata.btn", "calibrate_av.btn"})
            if (auto* o = root.get(n) ? root.get(n)->as<scene::BandButton>() : nullptr) rows.push_back(o);
        std::sort(rows.begin(), rows.end(), [](const scene::BandButton* x, const scene::BandButton* y) { return x->trans.local.pos[2] > y->trans.local.pos[2]; });
        scene::BandButton* last = rows.back();
        scene::BandButton* prev = rows.size() > 1 ? rows[rows.size() - 2] : nullptr;
        auto b = std::make_unique<scene::BandButton>(*last);
        b->name = "port_enhanced.btn";
        b->localize = false, b->text = "ENHANCED OPTIONS", b->textToken.clear();
        // The rows rest where their TransAnims end (audio.tnm ...
        // calibrate_system.tnm slide them in [C data]): the step between the
        // last two rows' resting places, the copy under the last row's group.
        auto rest = [&](const scene::BandButton* x) {
            std::array<float, 3> p{x->trans.local.pos[0], x->trans.local.pos[1], x->trans.local.pos[2]};
            for (const auto& o : root.objects)
                if (const auto* ta = o->as<scene::TransAnim>(); ta && ta->trans == x->name && !ta->transKeys.empty())
                    p = ta->transKeys.back().v;
            // Each row hangs from its own group (calibrate_system.grp ...),
            // offset up a little each [C data].
            if (const auto* g = root.get(x->trans.parent) ? root.get(x->trans.parent)->as<scene::Group>() : nullptr)
                for (size_t k = 0; k < 3; ++k) p[k] += g->trans.local.pos[k];
            return p;
        };
        if (prev) {
            const auto pl = rest(last), pp = rest(prev);
            const auto* g = root.get(last->trans.parent) ? root.get(last->trans.parent)->as<scene::Group>() : nullptr;
            for (size_t k = 0; k < 3; ++k) b->trans.local.pos[k] = pl[k] + (pl[k] - pp[k]) - (g ? g->trans.local.pos[k] : 0.0f);
        }
        b->navDown = last->navDown;
        last->navDown = b->name;
        b->uid = scene::Object::nextUid();
        // Each row's background is its own mesh parented to the button and
        // drawn by main_qpmode.grp (submenu03.mesh under calibrate_av.btn
        // [C data: options.milo]): the copy gets a copy of the last row's.
        const scene::Mesh* lastBg = nullptr;
        for (const auto& o : root.objects)
            if (const auto* m = o->as<scene::Mesh>(); m && m->trans.parent == last->name) lastBg = m;
        // C14: Rock Band 2's groups list the rows themselves (main_qpmode.grp
        // draws calibrate_av.btn), so the copy joins every group its model is
        // in, right after it; else it is never drawn [I].
        for (const auto& o : root.objects)
            if (auto* g = o->as<scene::Group>())
                if (auto it = std::find(g->objects.begin(), g->objects.end(), last->name); it != g->objects.end() &&
                    std::find(g->objects.begin(), g->objects.end(), b->name) == g->objects.end())
                    g->objects.insert(it + 1, b->name);
        if (interp_.logReport || SDL_getenv("GD09_UILOG")) {
            std::string groups;
            for (const auto& o : root.objects)
                if (auto* g = o->as<scene::Group>(); g && std::find(g->objects.begin(), g->objects.end(), b->name) != g->objects.end())
                    groups += " " + g->name;
            SDL_Log("ui: options: Enhanced Options under %s at %.1f %.1f %.1f (parent '%s', groups:%s)", last->name.c_str(),
                    b->trans.local.pos[0], b->trans.local.pos[1], b->trans.local.pos[2], b->trans.parent.c_str(), groups.c_str());
        }
        root.add(std::move(b));
        if (lastBg) {
            auto bg = std::make_unique<scene::Mesh>(*lastBg);
            bg->name = "port_enhanced_bg.mesh";
            bg->trans.parent = "port_enhanced.btn";
            bg->uid = scene::Object::nextUid();
            for (const auto& o : root.objects)
                if (auto* g = o->as<scene::Group>(); g && std::find(g->objects.begin(), g->objects.end(), lastBg->name) != g->objects.end())
                    g->objects.insert(std::find(g->objects.begin(), g->objects.end(), lastBg->name), bg->name);
            root.add(std::move(bg));
        }
        return;
    }
    auto button = [&](const char* name) { return root.get(name) ? root.get(name)->as<scene::BandButton>() : nullptr; };
    scene::BandButton* video = button("video_settings.btn");
    scene::BandButton* audio = button("op_audio.btn");
    scene::BandButton* credit = button("op_credit.btn");
    scene::BandButton* data = button("op_data.btn");
    if (!video || !audio || !credit || !data) return;
    auto b = std::make_unique<scene::BandButton>(*data);  // Manage Band's, the flattest tilt
    b->name = "port_enhanced.btn";
    b->localize = false, b->text = "Enhanced Options", b->textToken.clear();
    b->band.width = 250;
    b->trans.local.pos[0] = 30;
    b->navDown = video->navDown;
    video->navDown = b->name;
    const float enhancedGap = video->trans.local.pos[2] - data->trans.local.pos[2];
    root.add(std::move(b));
    const char* const order[] = {"op_audio.btn", "video_settings.btn", "port_enhanced.btn", "op_data.btn",
                                 "memory_card.btn",  "op_bonus.btn", "op_credit.btn"};
    // Each row's distance below Audio Settings in GH2's layout.
    std::vector<std::pair<scene::BandButton*, float>> rows;
    float at = 0, prev = audio->trans.local.pos[2];
    for (const char* n : order) {
        scene::BandButton* bb = button(n);
        if (!bb) continue;
        if (bb != audio) {
            const bool port = std::string(n) == "port_enhanced.btn";
            at += port ? enhancedGap : prev - bb->trans.local.pos[2];
            if (!port) prev = bb->trans.local.pos[2];
        }
        rows.push_back({bb, at});
    }
    const float top = audio->trans.local.pos[2] + 4, bottom = credit->trans.local.pos[2] - 26;
    const float fit = at > 0 ? (top - bottom) / at : 1;
    const float step = (top - bottom) / 6, scale = 0.8f * std::min(1.0f, step / 31.5f);  // GH2's rows are 31.5 apart
    for (auto& [bb, d] : rows) {
        bb->trans.local.pos[2] = top - d * fit;
        bb->band.width *= scale, bb->band.height *= scale, bb->band.textSize *= scale;
    }
}

void UiManager::defer(std::function<void()> fn) { deferred_.push_back(std::move(fn)); }

int UiManager::rbLevel(const std::string& key) const {
    auto it = career_.rbOptions.find(key);
    return std::clamp(it == career_.rbOptions.end() ? 11 : it->second, 0, 11);
}

float UiManager::rbGain(const std::string& key) const {
    const int level = rbLevel(key);
    return level <= 0 ? 0.0f : std::pow(10.0f, float(level - 11) * 2.0f / 20.0f);
}

int UiManager::rbSyncMs() const {
    auto sync = career_.rbOptions.find("song_to_taskmgr_ms");
    return sync == career_.rbOptions.end() ? career_.options.syncOffsetMs : sync->second;
}

void UiManager::applyOptions() {
    const Career::Options& o = career_.options;
    const auto v = [](int idx) { return float(std::clamp(idx, 0, 11)) / 11.0f; };
    // RB2's profile options (profile_mgr, rbOptions; ui/rb_natives.cpp) when
    // its scripts are the ones running: the levels 0..11, each step about
    // 2 dB below the next [I], 0 silent; the sound effects' index as GH's.
    if (interp_.findObject("profile_mgr")) {
        host_.applyOptions(rbGain("background_volume"), rbGain("foreground_volume"), v(rbLevel("fx_volume")), o.lefty[0], o.lefty[1], rbSyncMs());
        host_.applyStemVolumes(rbGain("crowd_volume"), rbGain("vocal_cue_volume"));
        return;
    }
    host_.applyOptions(v(o.bandVolumeIdx), v(o.guitarVolumeIdx), v(o.fxVolumeIdx), o.lefty[0], o.lefty[1], o.syncOffsetMs);
}

// ---------------------------------------------------------------- objects

ScreenObj* UiManager::screen(const std::string& name) const { return dynamic_cast<ScreenObj*>(interp_.findObject(name)); }

PanelObj* UiManager::panel(const std::string& name) const { return dynamic_cast<PanelObj*>(interp_.findObject(name)); }

PanelObj* UiManager::focusPanel() const { return current_ ? current_->focusPanel() : nullptr; }

ScriptObject* UiManager::resolve(const std::string& name) {
    // A component of the panel whose code runs ($this), then of the current
    // screen's panels (focus panel first), then of any loaded panel.
    if (name.empty()) return nullptr;
    const Value self = interp_.var("this");
    PanelObj* thisPanel = nullptr;
    if (self.type == Value::Type::Object) {
        thisPanel = dynamic_cast<PanelObj*>(self.object);
        if (!thisPanel)
            if (auto* c = dynamic_cast<ComponentObj*>(self.object)) thisPanel = c->panel;
    }
    if (thisPanel)
        if (ComponentObj* c = thisPanel->component(name)) return c;
    // A player slot's code: its own directory's components first.
    if (auto* slot = dynamic_cast<PlayerSlotObj*>(self.object); slot && !slot->scope().empty())
        if (ComponentObj* c = slot->panel().scopedComponent(slot->scope(), name)) return c;
    if (ScreenObj* s = next_ ? next_ : current_) {
        if (PanelObj* fp = s->focusPanel(); fp && !fp->acceptsAnyName())
            if (ComponentObj* c = fp->component(name)) return c;
        for (PanelObj* p : s->panels())
            if (!p->acceptsAnyName())
                if (ComponentObj* c = p->component(name)) return c;
    }
    if (thisPanel == nullptr)
        if (ScreenObj* s = dynamic_cast<ScreenObj*>(self.object))
            for (PanelObj* p : s->panels())
                if (!p->acceptsAnyName())
                    if (ComponentObj* c = p->component(name)) return c;
    return nullptr;
}

Value UiManager::callScript(ScriptObject* o, const std::string& msg, std::vector<Value> args) {
    if (!o) return Value::unhandled();
    const DataNode* h = o->handler(msg);
    if (!h) return Value::unhandled();
    try {
        return interp_.callHandler(o, *h, args);
    } catch (const std::exception& e) {
        interp_.onError(o->name() + " " + msg + ": " + e.what());
        return Value::integer(0);
    }
}

Value UiManager::route(const std::string& msg, std::vector<Value> args) {
    // UIManager::Handle: the ui object's handlers (the menu sounds), the
    // screen, then its focus panel.
    Value r = callScript(interp_.findObject("ui"), msg, args);
    if (!r.isUnhandled()) return r;
    // RB: the player's slot hears its panel's messages first (FOCUS_MSG,
    // SELECT_MSG): the slot whose directory holds the component (the band
    // lobby's four), else the one slot.
    PlayerSlotObj* slot = slots_.size() == 1 ? slots_.front().get() : nullptr;
    if (slots_.size() > 1 && !args.empty())
        if (auto* c = dynamic_cast<ComponentObj*>(args[0].object); c && !c->scope.empty())
            for (auto& sl : slots_)
                if (sl->scope() == c->scope) slot = sl.get();
    if (slot) {
        r = slot->dispatch(msg, args);
        if (!r.isUnhandled()) {
            checkSlotsReady();
            return r;
        }
    }
    if (current_) {
        if (current_->routeNative(msg, args, r)) return r;
        // C10: the story song list's pick (StoryChapterSongSelectPanel, no SELECT_MSG of its own).
        if (PanelObj* fp = current_->focusPanel(); fp && msg == "component_select" && beatlesPanelNative(*fp, interp_, "c10_select", args, r)) return r;
        r = callScript(current_, msg, args);
        if (!r.isUnhandled()) return r;
        if (PanelObj* fp = current_->focusPanel()) {
            r = callScript(fp, msg, args);
            if (!r.isUnhandled()) return r;
        }
    }
    return Value::unhandled();
}

void UiManager::checkSlotsReady() {
    // The band lobby goes on by its leader's continue (all_ready,
    // goto_leader_confirmation), not by its slots' readiness.
    // Rock Band 2's difficulty screens (ui/gen/seldiff.dta SELDIFF_SCREEN_HANDLERS)
    // have four slots (COOP_SLOTS_ORDER) and a (start_loading) handler: they
    // go on once every slot is ready (a slot without a player is: its
    // is_ready) [I: RB2's MultiFocusScreen is not read].
    const bool rb2 = current_ && current_->handler("start_loading") && !current_->handler("start_loading_msg");
    if (slots_.empty() || (slots_.size() > 1 && !rb2) || !current_ || phase_ != Phase::Idle) return;
    for (auto& s : slots_)
        if (!s->ready()) return;
    ScreenObj* s = current_;
    // The screen leaves: no more slot messages. The slots may be running a
    // handler right now: they go to retiredSlots_, freed at the next screen.
    for (auto& sl : slots_) retiredSlots_.push_back(std::move(sl));
    slots_.clear();
    callScript(s, rb2 ? "start_loading" : "start_loading_msg");
}

Value UiManager::foreachPlayer(const std::vector<Value>& args) {
    // {x foreach_player $p body...}: $p by name, then the body (lazy code).
    if (args.empty()) return Value::integer(0);
    const std::string var = args[0].str().size() > 1 && args[0].str()[0] == '$' ? args[0].str().substr(1) : args[0].str();
    const int n = std::max(1, gameCfgValue(*this, "num_players").integerValue());
    Value last = Value::integer(0);
    for (int p = 0; p < n; ++p) {
        Value saved = interp_.var(var);
        interp_.var(var) = Value::obj(interp_.findObject("player" + std::to_string(p)));
        for (size_t k = 1; k < args.size(); ++k) last = interp_.evalValue(args[k]);
        interp_.var(var) = saved;
    }
    return last;
}

void UiManager::playSfx(const std::string& name, float volumeDb, float pan, float transpose) {
    // GH2's Synth (audio/synth.h, through the host): a name no bank has is
    // reported once.
    if (!host_.playSfxArgs(name, volumeDb, pan, transpose)) interp_.onStub("synth", "sfx " + name, Value::integer(0));
}

// ---------------------------------------------------------------- screens

std::string UiManager::currentScreen() const {
    if (splash_ >= 0) return "(splash)";
    return current_ ? current_->name() : std::string();
}

bool UiManager::inTransition() const { return phase_ == Phase::Out || phase_ == Phase::In || !pending_.empty(); }

bool UiManager::inGame() const {
    PanelObj* g = panel("game");
    return g && g->up;
}

void UiManager::gotoScreen(const std::string& name0, bool back) {
    std::string name = name0;
    if (redirect)
        if (std::string to = redirect(name, back); !to.empty() && to != name) {
            if (interp_.logReport) SDL_Log("ui: %s replaced by %s", name.c_str(), to.c_str());
            name = to;
        }
    if (!screen(name)) {
        interp_.onUnknown("screen " + name);
        return;
    }
    pending_ = name;
    pendingBack_ = back;
}

void UiManager::pushScreen(const std::string& name) {
    if (current_) stack_.push_back(current_);
    pushing_ = true;
    gotoScreen(name);
}

// RB's PopScreen (0x82257B38, run by the poll 0x822582F0) [C]: nothing
// pushed, nothing happens; else the screen below comes back as it was (not
// entered again), and with a screen named that is not it, the UI goes on
// from it to that one (its panels the named screen does not hold exit).
void UiManager::popScreen(const std::string& name) {
    // Nothing pushed: a pop to a named screen goes there (C17: endgame.dta
    // nextsong_screen's {ui pop_screen nextstats_screen} between a
    // setlist's songs stopped the flow) [I: the original's PopScreen with
    // an empty stack is not read].
    if (stack_.empty()) {
        if (!name.empty() && screen(name)) gotoScreen(name);
        return;
    }
    ScreenObj* s = stack_.back();
    stack_.pop_back();
    ScreenObj* target = name.empty() ? nullptr : screen(name);
    if (!target || target == s) {
        popping_ = true;
        gotoScreen(s->name(), true);
        return;
    }
    resetFrom_ = s;
    gotoScreen(name);  // the poll's GotoScreen (0x822582F0 -> 0x822579F8): forward
}

// RB's ResetScreen (reset_screen 0x822586D8, force_reset_screen 0x82258698)
// [C]: a goto when nothing is pushed, else a pop to the screen named.
void UiManager::resetScreen(const std::string& name) {
    if (stack_.empty()) return gotoScreen(name);
    popScreen(name);
}

// RB's SyncScreen, local (BandUISink 0x824108D8) [C]: with nothing pushed,
// depth 0 goes to the screen (depth 1 would push it); with a screen pushed,
// depth 0 pops to it and depth 1 goes to it over the pushed one. The game's
// outro (game.dta game_outro: lose / win screen, depth 1 over game_screen)
// stays a goto: the port's lose / win screens replace the game screen [I].
void UiManager::syncScreen(const std::string& name, int depth) {
    if (depth == 0 && !stack_.empty()) return resetScreen(name);
    gotoScreen(name);
}

void UiManager::loadPanel(PanelObj* p) {
    if (!p->loaded) p->load();
}

void UiManager::panelViewLoaded(PanelObj* p) {
    // It joins the shared metacam where it is (setMetacamFrame).
    viewPanels_.insert(p->name());
    for (const auto& [group, t] : metacam_) p->view->setFrame(group, t * p->view->endFrame(group));
    // And the shared directories' animations where they are.
    for (const auto& [o, nf] : sharedFrames_)
        if (p->view->find(nf.first) == o) p->view->setFrame(nf.first, nf.second);
}

// One animation frame on a panel's view. GH2 loads a milo once (ObjDirPtr
// reuses a loaded directory), so the subdirectories panels share, such as
// meta_bricks.milo under main, options, training and most menus, are one
// object: its meta_light_off.mnm (ui_exit_back) darkens every panel that
// shows the bricks until a ui_enter_back plays meta_light_on.mnm. The port's
// views pose their own copies, so the frame goes to every view showing the
// same object (before, a panel left by Back kept its own copy dark and came
// back darker the next time).
void UiManager::setViewFrame(PanelObj* p, const std::string& object, float frame) {
    if (!p || !p->view) return;
    p->view->setFrame(object, frame);
    const scene::Object* o = p->view->find(object);
    if (!o || o->dir == (p->view->milo() ? &p->view->milo()->root() : nullptr)) return;  // the panel's own
    sharedFrames_[o] = {object, frame};
    for (const std::string& name : viewPanels_)
        if (PanelObj* q = panel(name); q && q != p && q->view && q->view->find(object) == o) q->view->setFrame(object, frame);
}

// GH2 counts each panel's screens (0x823768E0): a panel no screen holds
// unloads (UIPanel Unload 0x82376C90 frees its directory), and with it the
// last reference to a shared subdirectory such as meta_bricks.milo; the next
// panel that loads it gets the file's state again, its light on. The port
// keeps its panels loaded, so once a transition is over, a shared object no
// panel of the current (or a pushed) screen shows forgets its frames: the
// career's difficulty screen, left with Back (meta_light_off) for Choose
// Band, came back dark until a later Back played meta_light_on
// (gd-backlog GD02-077 / GD02-081) [C: refcounts; I: the moment, the end
// of the transition].
void UiManager::releaseSharedFrames() {
    if (sharedFrames_.empty() || !current_) return;
    std::vector<ScreenObj*> held(stack_.begin(), stack_.end());
    held.push_back(current_);
    for (auto it = sharedFrames_.begin(); it != sharedFrames_.end();) {
        const scene::Object* o = it->first;
        bool shown = false;
        for (ScreenObj* s : held)
            for (PanelObj* p : s->panels()) shown = shown || (p->view && p->view->find(it->second.first) == o);
        if (shown) {
            ++it;
            continue;
        }
        std::unordered_set<const scene::Object*> objects;
        if (o->dir)
            for (const auto& x : o->dir->objects) objects.insert(x.get());
        objects.insert(o);
        for (const std::string& name : viewPanels_)
            if (PanelObj* q = panel(name); q && q->view && q->view->find(it->second.first) == o) q->view->pose().forget(objects);
        it = sharedFrames_.erase(it);
    }
}

// A panel the next screen does not hold is exited, and RB unloads it (the
// panel's screen count, UIPanel Unload, see releaseSharedFrames): it comes
// back freshly loaded, its exit animations' objects where its file has
// them. The port keeps it loaded, so on entering again what its exit
// triggers posed is forgotten (and their animations stopped) [C: the
// unload; I: forgetting only those]. GD09-052: main_panel's ui_exit_back
// (solo.tnm .. training.tnm 25 -> 0, the buttons out to the title) has no
// ui_enter counterpart, so after the title the main menu came back without
// its buttons.
void UiManager::enterPanel(PanelObj* p) {
    if (p->up) return;
    if (auto it = exitPosed_.find(p); it != exitPosed_.end()) {
        if (p->view && p->view->milo()) {
            std::unordered_set<const scene::Object*> objects;
            for (const std::string& name : it->second) {
                stopAnimation(p, name);
                const scene::Object* a = p->view->find(name);
                if (!a || a->dir != &p->view->milo()->root()) continue;  // shared directories keep theirs (setViewFrame)
                objects.insert(a);
                const std::string target = a->as<scene::TransAnim>() ? a->as<scene::TransAnim>()->trans
                                         : a->as<scene::MatAnim>() ? a->as<scene::MatAnim>()->mat : std::string();
                if (const scene::Object* t = target.empty() ? nullptr : p->view->find(target)) objects.insert(t);
            }
            p->view->pose().forget(objects);
        }
        exitPosed_.erase(it);
    }
    p->enter();
}

void UiManager::exitPanel(PanelObj* p) {
    const bool early = exitedEarly_.erase(p) > 0;
    if (!p->up && !early) return;
    for (const char* ev : {"ui_exit", back_ ? "ui_exit_back" : "ui_exit_forward"})
        if (p->view)
            for (const gfx::UiView::Trigger& t : p->view->triggers(ev)) {
                setViewFrame(p, t.anim->name, t.endFrame);
                exitPosed_[p].insert(t.anim->name);
            }
    p->exit();
}

// The fx panel (main.dta) fading to black: fade_out set its in_transition and
// runs fade.mnm from 25 to 0 (is_faded_out: frame 0).
bool UiManager::fxFadingOut() {
    PanelObj* fx = panel("fx");
    if (!(fx && fx->view && fx->getProp(interp_, "in_transition").truthy())) return false;
    // C27: the fx panel need not be up (it is loaded once, ui.dta); fade_out's
    // animate starts on the next update, its frame not set yet.
    if (!fx->up && SDL_getenv("GD09_FXFADE_LEGACY")) return false;
    if (fx->view->frame("fade.mnm") > 0.01f) return true;
    for (const Anim& a : anims_)
        if (a.panel == fx && a.object == "fade.mnm" && a.to < a.from) return true;
    return false;
}

void UiManager::beginTransition(ScreenObj* next, bool back) {
    previous_ = current_;
    next_ = next;
    back_ = back || backwardsAnim_ || (current_ && current_->inBackChain(next));
    backwardsAnim_ = false;
    history_.push_back(next->name());
    if (const char* l = SDL_getenv("GD09_UILOG"); l && *l && *l != '0') SDL_Log("ui: goto_screen %s%s", next->name().c_str(), back_ ? " (back)" : "");
    // [I] A screen without a transition of its own (the port's universal
    // menus) also skips the outgoing screen's: it opens on the next frame.
    const bool animOut = current_ && current_->flag("animate_transition", true) && next->flag("animate_transition", true) && !headless_;
    if (animOut) {
        // The outgoing panels' ui_exit triggers, each anim as its trigger
        // says (RndAnimatable::Animate RB 0x8221BE38). RB's screen waits
        // while a panel is Exiting (PanelDir 0x8225FF60: one of its
        // block_transition triggers still blocking, UITrigger 0x82262918)
        // [C]; the port's phase lasts the longest block [I: the UIManager
        // poll's states].
        double block = 0;
        for (PanelObj* p : current_->panels())
            if (p->up && !next->hasPanel(p) && p->view)
                for (const char* ev : {"ui_exit", back_ ? "ui_exit_back" : "ui_exit_forward"})
                    for (const gfx::UiView::Trigger& t : p->view->triggers(ev)) {
                        animateTrigger(p, t);
                        block = std::max(block, double(t.blockSeconds));
                    }
        // GD09-059: RB's GotoScreen exits the old screen's panels and loads
        // the new screen's as the transition starts (UIScreen Exit; UIPanel
        // load, every time a screen comes up: the port keeps its milos
        // loaded, so the load script runs here), while the old screen still
        // shows: main.dta's main_panel fades the fx panel to black on load
        // and on exit, and the new screen comes in only after (fade_in on
        // TRANSITION_COMPLETE). The port's switch waits for that fade (the
        // 360's load time covered it [I]).
        // (A pushed screen leaves the one below as it is; a pop goes back to it as it was.)
        if (!pushing_)
            for (PanelObj* p : current_->panels())
                if (p->up && !next->hasPanel(p)) p->exit(), exitedEarly_.insert(p);
        // C27: in the original the old screen fades through the fx panel's
        // black (main_panel's exit: {fx fade_out}, its flash movie) while the
        // next screen loads; the port loads in one long frame, which ate the
        // flash: with the fx panel fading, the load waits for the black
        // (updateTransition) [I: the 360's load ran beside the fade].
        // GD09_FXFADE_LEGACY=1: loaded here, as before.
        fxDeferLoad_ = !popping_ && fxFadingOut() && !SDL_getenv("GD09_FXFADE_LEGACY");
        fxBlackFrame_ = 0;
        if (!popping_ && !fxDeferLoad_) loadScreenPanels(next);
        phase_ = Phase::Out;
        phaseMs_ = 0;
        phaseLen_ = block * 1000;
        if (const char* l = SDL_getenv("GD09_UILOG"); l && *l && *l != '0') SDL_Log("ui: exit %s blocks %.0f ms", current_->name().c_str(), phaseLen_);
        return;
    }
    switchScreens();
}

void UiManager::loadScreenPanels(ScreenObj* s) {
    for (PanelObj* p : s->panels())
        if (!p->up) {
            // C37 (GAP-052): the how-to panel loaded with controller_type
            // none (the drum page) loads its controller's page [I: the
            // original, with a guitar, shows first_time_guitar].
            if (p->fileChanged()) p->unload();
            // C37 (GAP-013): GD09_HITCHLOG=<ms> names the panels whose load took longer.
            static const int hitchMs = SDL_getenv("GD09_HITCHLOG") ? std::atoi(SDL_getenv("GD09_HITCHLOG")) : 0;
            const uint64_t t0 = SDL_GetTicksNS();
            const bool first = !p->loaded;
            if (!p->loaded) p->load();
            else callScript(p, "load");
            if (hitchMs > 0 && SDL_GetTicksNS() - t0 > uint64_t(hitchMs) * 250'000ull)
                SDL_Log("hitch: panel %s %s %.1f ms", p->name().c_str(), first ? "load" : "load script", double(SDL_GetTicksNS() - t0) / 1e6);
        }
}

// C27: the fx panel (fx_panel.dta, splash/fx_widescreen.milo): fade_out runs
// fade.mnm 25 -> 0 (black.mat's alpha 0 -> 1 on fade_black.mesh) and
// triggers one of its flash movies; fade_in runs 0 -> 25 with another [C
// data]. The original calls fade_in natively once the next screen is in
// (the port: after switchScreens) [I: measured, the song list's pale flash
// ~0.6 s after the red one]; a fade left at black with no screen change
// coming (1.5 s) fades back in, never leaving the screen black [I].
void UiManager::updateFx() {
    PanelObj* fx = panel("fx");
    if (!fx || !fx->loaded || !fx->view || SDL_getenv("GD09_FXFADE_LEGACY")) return;
    const bool inTransition = fx->getProp(interp_, "in_transition").truthy();
    if (inTransition) fxUsed_ = true;
    const bool black = inTransition && fx->view->frame("fade.mnm") <= 0.01f;
    if (!black || phase_ != Phase::Idle || !pending_.empty()) {
        fxFadedSinceMs_ = -1;
        return;
    }
    if (fxFadedSinceMs_ < 0) fxFadedSinceMs_ = uiMs_;
    else if (uiMs_ - fxFadedSinceMs_ > 1500) {
        fxFadedSinceMs_ = -1;
        callScript(fx, "fade_in");
    }
}

void UiManager::switchScreens() {
    ScreenObj* from = current_;
    ScreenObj* to = next_;
    const bool push = pushing_, pop = popping_;
    pushing_ = popping_ = false;
    popLandedFrom_ = pop ? from : nullptr;
    if (from && !push) {
        callScript(from, "exit");
        for (PanelObj* p : from->panels())
            if (!to->hasPanel(p)) exitPanel(p);
    }
    // W12F-03 (#166): RB's GotoScreen (0x822579F8) leaves the pushed screens
    // as they are (only PopScreen / ResetScreen take one off) [C]: pause >
    // QUIT / RESTART goes to confirm_quit_screen over the paused game, whose
    // NO goes back to pause_screen and RESUME pops to the game. The port took
    // the game screen down at the confirm screen: the song ended there, RESUME
    // had nothing to pop to and a second controller's buttons no longer came
    // as the pausing player's (all a softlock). A pop to another screen (or
    // a reset) takes the pushed screen off: it exits here. A screen gone to
    // that is pushed below is taken off the stack (not twice) [I].
    // GD09_GOTOSTACK_LEGACY=1: a plain goto leaves every pushed screen, as before.
    std::vector<ScreenObj*> leaving;
    if (resetFrom_) leaving.push_back(resetFrom_);
    resetFrom_ = nullptr;
    if (!push && !pop) {
        if (SDL_getenv("GD09_GOTOSTACK_LEGACY")) leaving.insert(leaving.end(), stack_.rbegin(), stack_.rend()), stack_.clear();
        stack_.erase(std::remove(stack_.begin(), stack_.end(), to), stack_.end());
    }
    for (ScreenObj* below : leaving) {
        if (below == to || below == from) continue;
        callScript(below, "exit");
        for (PanelObj* p : below->panels())
            if (!to->hasPanel(p)) exitPanel(p);
    }
    // GH2 loads a screen's panels as it enters and unloads those the next
    // screen does not hold (UIPanel's load references); the port keeps the
    // menus' panels loaded, but world_panel's milo is the venue of the song
    // ({game get_venue}, game.dta), so it goes once the game's screens are
    // left: the next song's world_panel loads its own venue. Kept loaded it
    // stayed the first song's (quick play after a career song played in the
    // career's venue).
    if (from && !push) leaving.push_back(from);
    for (ScreenObj* left : leaving)
        for (PanelObj* p : left->panels())
            if (p->loaded && !to->hasPanel(p) && p->path.rfind("world/", 0) == 0) p->unload();
    // GD09-114: the part / difficulty panels' unload (seldiff.dta
    // SELDIFF_PANEL_HANDLERS, hth_split_seldiff_panel: {session
    // set_all_local_ready_status FALSE}) runs when the next screen does not
    // hold them, as RB's UIPanel Unload would; the port keeps the panel
    // loaded, so the players stayed ready and the next song's part select
    // went straight on to loading (pause > New Song: no part, the drums)
    // [C data; I: only these panels' unload handlers are run so far, the
    // others (game, loading, shop, ...) are not]. GD09_READYRESET_LEGACY=1.
    // GD09-114 (reopened): the panels are really unloaded, as RB's UIPanel
    // Unload frees the panel's milo, so the next part select loads a fresh
    // seldiff milo. Only the unload handler (D116) kept the first visit's
    // component states: once ready, the slot's update hid every BandButton
    // but the chosen difficulty ({$this iterate BandButton $b ... {$b
    // set_showing {! $ready}}}), guitar.btn / bass.btn among them, and
    // nothing shows them again (selpart.grp / guitar.grp do, not the
    // buttons): New Song's part select came up without its guitar / bass
    // labels. GD09_SELDIFFRELOAD_LEGACY=1: the handler only, as D116.
    if (from && !push && !SDL_getenv("GD09_READYRESET_LEGACY"))
        for (PanelObj* p : from->panels())
            if (!to->hasPanel(p) && (p->name() == "seldiff_panel" || p->name() == "seldiff_solo_panel" || p->name() == "hth_split_seldiff_panel")) {
                if (SDL_getenv("GD09_SELDIFFRELOAD_LEGACY") || !p->loaded) callScript(p, "unload");
                else p->unload();  // runs its unload handler, then frees the milo
            }
    current_ = to;
    currentSinceMs_ = uiMs_;
    if (PanelObj* lp = panel("loading_panel"); !lp || !to->hasPanel(lp)) loadAudioBlockMs_ = 0;  // C13
    // The keyboard's split layout (P2 on H J K L ;, N / M, B, O) while the
    // two-player menus need a second controller: from the controller select
    // with fewer than two pads, until the main menu [I: the port's].
    if (to->name() == "multi_controller_select_screen") {
        int pads = 0;
        for (const Input::Device& d : input_.devices()) pads += d.id != "keyboard" ? 1 : 0;
        if (pads < 2) input_.setSplitKeyboard(true);
    } else if (to->name() == "main_screen") {
        input_.setSplitKeyboard(false);
    }
    if (pop) {
        // The screen below was never exited: it goes on as it was.
        updateHelpbar();
        route("screen_change", {Value::obj(to), Value::obj(from), Value::integer(1)});
        if (PanelObj* fx = panel("fx"); fx && fx->loaded && !SDL_getenv("GD09_FXFADE_LEGACY") && fx->getProp(interp_, "in_transition").truthy())
            callScript(fx, "fade_in");
        phase_ = Phase::Complete;
        return;
    }
    // RB's screens have no back history (UIScreen 0x8225AEE8 reads only the
    // screen's own (back ...)): GH2's "back to where we came from" is gone.
    const bool animIn = to->flag("animate_transition", true) && !headless_;
    to->focusOverride = nullptr;
    for (PanelObj* p : to->panels()) loadPanel(p);
    // C13: the screen's own (load_panels ...) as its panels load (seldiff.dta:
    // every local player's set_ready_to_load FALSE), before the slots pick
    // their state: else a NEW SONG's difficulty screen found the player still
    // ready from the song before and sat at READY. GD09_LOADPANELS_LEGACY=1: not called.
    static const bool loadPanelsLegacy = SDL_getenv("GD09_LOADPANELS_LEGACY") != nullptr;
    if (!loadPanelsLegacy && to->handler("load_panels")) callScript(to, "load_panels");
    // The help bar shows the screen's (helpbar ...) (none: empty); the
    // panels' and the screen's enter scripts may set it after (the dialogs).
    updateHelpbar();
    entered_.clear();
    to->nativeEnter();
    for (PanelObj* p : to->panels()) {
        if (p->up) continue;
        enterPanel(p);
        entered_.push_back(p);
    }
    if (!animIn) resetMetacam();
    to->nativeEntered();
    // RB's player slots: made for the new screen, entered and updated before its enter script.
    for (auto& sl : slots_) retiredSlots_.push_back(std::move(sl));
    slots_ = makePlayerSlots(*this, *to);
    for (auto& sl : slots_) sl->dispatch("enter"), sl->dispatch("update");
    callScript(to, "enter");
    // A3-025 (rules2 4): on the calibration screens the screen's helpbar
    // (CANCEL / SET LAG MANUALLY / CONTINUE) is applied after the panel's
    // enter state set BACK / SELECT. GD09_CALHELPBAR_LEGACY=1: the panel's.
    if (PanelObj* fp = to->focusPanel(); fp && fp->className() == "CalibrationPanel" && to->handler("helpbar") && !SDL_getenv("GD09_CALHELPBAR_LEGACY"))
        updateHelpbar();
    // RB: the help bar learns the new screen ({helpbar update $new_screen},
    // meta.dta: its (helpbar ...) config, then refresh_display) [C data; I: the native caller].
    for (const char* hb : {"helpbar", "helpbar_dialog"})
        if (ScriptObject* h = interp_.findObject(hb); h && h->handler("update")) callScript(h, "update", {Value::obj(to)});
    route("screen_change", {Value::obj(to), Value::obj(from), Value::integer(back_ ? 1 : 0)});
    // C27: the next screen is in: the fx panel fades back in (see updateFx).
    // C29: after the new screen's first frame under the black (fxWarmStage_):
    // the song list's first frame took ~350 ms (song_select_details_panel
    // 132, song_select_panel 145, the lower third 44), a 456 ms hole in the
    // frames that ate the start of fade_in's flash movie (the original's
    // flashes play smoothly at ~30 fps). GD09_FXWARM_LEGACY=1: at once.
    if (PanelObj* fx = panel("fx"); fx && fx->loaded && !SDL_getenv("GD09_FXFADE_LEGACY") && fx->getProp(interp_, "in_transition").truthy()) {
        if (!headless_ && !SDL_getenv("GD09_FXWARM_LEGACY") && fx->view && fx->view->frame("fade.mnm") <= 0.01f && !to->panels().empty())
            fxWarmStage_ = 1;
        else
            callScript(fx, "fade_in");
    }
    if (animIn) {
        // RB's screen is Entering while one of its panels' block_transition
        // enter triggers blocks (PanelDir 0x8225FEE0, UITrigger 0x82262918) [C].
        double block = 0;
        for (PanelObj* p : entered_)
            if (p->view)
                for (const char* ev : {"ui_enter", back_ ? "ui_enter_back" : "ui_enter_forward"})
                    for (const gfx::UiView::Trigger& t : p->view->triggers(ev)) block = std::max(block, double(t.blockSeconds));
        phase_ = Phase::In;
        phaseMs_ = 0;
        phaseLen_ = block * 1000;
        if (const char* l = SDL_getenv("GD09_UILOG"); l && *l && *l != '0') SDL_Log("ui: enter %s blocks %.0f ms", to->name().c_str(), phaseLen_);
        applyTransitionPose(0);
    } else {
        phase_ = Phase::Complete;
    }
}

void UiManager::finishTransition() {
    ScreenObj* to = current_;
    phase_ = Phase::Idle;
    resetMetacam();
    releaseSharedFrames();
    next_ = nullptr;
    if (!to) return;
    // C35 (GAP-001): a screen pushed while this one entered (splash.dta's
    // first_time_autoload_screen: enter {autoload} pushes save_screen on a
    // fresh save) goes up first; this screen hears TRANSITION_COMPLETE_MSG
    // when it comes back (the pop's transition), as the script expects
    // (load_finished by then) [I].
    if (pushing_ && !pending_.empty() && !SDL_getenv("GD09_PUSHENTER_LEGACY")) return;
    // TRANSITION_COMPLETE_MSG to the screen and its panels.
    const std::vector<Value> args{Value::obj(to), Value::obj(previous_)};
    callScript(interp_.findObject("ui"), "transition_complete", args);
    callScript(to, "transition_complete", args);
    if (current_ == to)
        for (PanelObj* p : to->panels())
            if (p->up) callScript(p, "transition_complete", args);
    // Audit 3 batch 5 (A3-021): a screen that registered a user's confirm
    // (main.dta community_panel: Leaderboards offline pushes the dialog
    // after {main_community_screen register_user_confirm $player}) gets that
    // confirm again when the dialog pops back to it, so CONTINUE goes on to
    // the leaderboards (ok_with_leaderboards_offline is TRUE by then); the
    // original opens the leaderboard menu straight from the dialog [I:
    // measured, fa/sbs/nA_leaderboards_orig_top_ours_bottom.jpg]. Not after
    // a sign-in screen (SigninScreen): nobody signs in on PC, its cancel
    // pops back too. GD09_USERCONFIRM_LEGACY=1: not sent.
    ScreenObj* poppedFrom = popLandedFrom_;
    popLandedFrom_ = nullptr;
    if (userConfirmScreen_ && poppedFrom && current_ == to && to == userConfirmScreen_) {
        userConfirmScreen_ = nullptr;
        static const bool legacy = SDL_getenv("GD09_USERCONFIRM_LEGACY") != nullptr;
        if (!legacy && poppedFrom->className() != "SigninScreen") routeButton(kPad_X, userConfirmPlayer_);
    } else if (userConfirmScreen_ && current_ == to && to != userConfirmScreen_ && std::find(stack_.begin(), stack_.end(), userConfirmScreen_) == stack_.end()) {
        userConfirmScreen_ = nullptr;  // left another way
    }
}

// GH2 keeps one metacam (ui/metacam.milo, loaded once by 0x822A1070) that
// every panel's camera and bricks hang from; the port's panel views each
// pose their own copy, so the metacam's frames go to all of them. Posing
// only some copies left the others where their last transition put them:
// going back, the main menu came back with the camera of its forward exit
// still applied (off to one side) under the backward entrance.
void UiManager::setMetacamFrame(const std::string& group, float t) {
    auto it = std::find_if(metacam_.begin(), metacam_.end(), [&](const auto& g) { return g.first == group; });
    if (it != metacam_.end()) metacam_.erase(it);
    metacam_.emplace_back(group, t);
    for (const std::string& name : viewPanels_)
        if (PanelObj* p = panel(name); p && p->view) p->view->setFrame(group, t * p->view->endFrame(group));
}

// After every transition (and at boot) GH2 sets trans_in_forward.grp to its
// end, the metacam's resting pose (0x8229FC98 / 0x822A1070).
void UiManager::resetMetacam() {
    metacam_.clear();
    setMetacamFrame("trans_in_forward.grp", 1);
}

void UiManager::applyTransitionPose(float t) {
    // GHScreen's metacam groups (0x8229FB20): one group per phase,
    // trans_out_* leaving the old screen, trans_in_* entering the new one.
    const std::string dir = back_ ? "backward" : "forward";
    if (phase_ == Phase::Out && current_) setMetacamFrame("trans_out_" + dir + ".grp", t);
    else if (phase_ == Phase::In && current_) setMetacamFrame("trans_in_" + dir + ".grp", t);
}

void UiManager::updateTransition() {
    if (phase_ == Phase::Out || phase_ == Phase::In) {
        phaseMs_ += frameDt_;
        const float t = float(std::clamp(phaseMs_ / std::max(1.0, phaseLen_), 0.0, 1.0));
        applyTransitionPose(t);
        // C27: the next screen's load waits for the fade's black (or ~0.47 s,
        // when the original's fade_in had started: the song list's pale flash
        // ~0.58 s after the press) [I: measured]; one black frame is drawn
        // before the load's long frame.
        if (phase_ == Phase::Out && fxDeferLoad_) {
            constexpr double kFxSwitchMs = 467;
            if (phaseMs_ < phaseLen_ || (fxFadingOut() && phaseMs_ < kFxSwitchMs)) return;
            if (fxBlackFrame_ == 0) {
                if (PanelObj* fx = panel("fx"); fx && fx->view) {
                    stopAnimation(fx, "fade.mnm");
                    setViewFrame(fx, "fade.mnm", 0);
                }
                fxBlackFrame_ = 1;
                return;
            }
            fxBlackFrame_ = 0, fxDeferLoad_ = false;
            if (next_) loadScreenPanels(next_);
            switchScreens();
            return;
        }
        // The old screen stays while the fx panel fades to black (at most 2 s more).
        const bool fading = phase_ == Phase::Out && phaseMs_ < phaseLen_ + 2000 && fxFadingOut();
        if (phaseMs_ >= phaseLen_ && !fading) {
            if (phase_ == Phase::Out) switchScreens();
            else phase_ = Phase::Complete;
        }
        return;
    }
    if (phase_ == Phase::Complete) {
        finishTransition();
        return;
    }
    if (!pending_.empty()) {
        if (holdingLoadScreen()) {
            pollLoadAudioBlock();
            return;
        }
        ScreenObj* s = screen(pending_);
        const bool back = pendingBack_;
        pending_.clear();
        pendingBack_ = false;
        if (s) beginTransition(s, back);
    }
}

// The port loads in a moment where the Xbox 360 took seconds, so GH2's
// loading and saving screens flashed by before their animation or tip could
// be read. As gd-game-01 (its memory-card rule), each stays up at least 2 s
// of UI time, animating, before the next screen starts (GD02-155) [I].
bool UiManager::holdingLoadScreen() const {
    static const char* const kHold[] = {"loading_screen", "practice_loading_screen", "tut_loading_screen", "meta_loading_screen",
                                        "saving_screen", "normal_save_screen", "normal_load_screen", "startup_load_screen",
                                        "startup_create_save_screen", "startup_load_finder_screen"};
    if (!current_) return false;
    // C12 development aid: GD09_LOADHOLD_MS=<ms> keeps real_loading_screen
    // (the tip / venue art) up that long, for captures of its animation.
    if (static const int holdMs = SDL_getenv("GD09_LOADHOLD_MS") ? std::atoi(SDL_getenv("GD09_LOADHOLD_MS")) : 0; holdMs > 0 && current_->name() == "real_loading_screen")
        return uiMs_ - currentSinceMs_ < holdMs;
    // C13: the audio loading screens' block (see setLoadAudioBlock).
    if (loadAudioBlockMs_ > 0 && current_->name() == "real_loading_screen")
        return !loadSkipped_ && uiMs_ - currentSinceMs_ < std::max(loadAudioBlockMs_, kLoadScreenHoldMs);
    for (const char* n : kHold)
        if (current_->name() == n) return uiMs_ - currentSinceMs_ < kLoadScreenHoldMs;
    return false;
}

// C13 [I: the native's timing is not read]: the a1 recordings show the
// load finish ("Press START to continue" fades in, about 2.5-4 s in) and the
// screen waiting until about 10 s, loading.dta's max_audio_block_time. Our
// load is done at the 2 s hold: then loading_panel's show_skip handler runs
// (show_skip.anim animate), once.
void UiManager::pollLoadAudioBlock() {
    if (loadAudioBlockMs_ <= 0 || loadSkipShown_ || !current_ || current_->name() != "real_loading_screen") return;
    if (uiMs_ - currentSinceMs_ < kLoadScreenHoldMs) return;
    loadSkipShown_ = true;
    if (PanelObj* lp = panel("loading_panel"); lp && lp->handler("show_skip")) callScript(lp, "show_skip", {});
    if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: loading show_skip at %.0f ms (block %.0f ms)", uiMs_ - currentSinceMs_, loadAudioBlockMs_);
}

// The development kit's keyboard cheats (CheatMgr 0x8235C610 loads
// quick_cheats; the retail game never enables them): (key "name" {script}
// ...), the key a KB_ macro (F-keys 401..412), a digit or a one-character
// symbol ('#', a, A). The port runs them from the Enhanced menu's
// Developer Keyboard Cheats (GD02-045).
bool UiManager::keyCheat(int code) {
    const DataNode* qc = boot_ ? boot_->find("quick_cheats") : nullptr;
    const DataNode* kb = qc ? qc->find("keyboard") : nullptr;
    for (size_t k = 1; kb && k < kb->children.size(); ++k) {
        const DataNode& c = kb->children[k];
        if (!c.isList() || c.children.size() < 3) continue;
        const DataNode& key = c.children[0];
        int want = -1;
        if (key.type == DataNode::Type::Int) want = key.i >= 0 && key.i <= 9 ? '0' + key.i : key.i;
        else if (key.isText()) want = key.s.size() == 1 ? static_cast<unsigned char>(key.s[0]) : macroInt(key.s, -1);
        if (want != code) continue;
        const std::string name = c.children[1].isText() ? c.children[1].s : std::string();
        SDL_Log("dev cheat: %s", name.c_str());
        interp_.runList(c, 2);
        return true;
    }
    return false;
}

void UiManager::updateHelpbar() {
    PanelObj* hb = panel("helpbar");
    if (!hb || !current_) return;
    const DataNode* h = current_->handler("helpbar");
    // Rock Band 2: the help bar is on every screen (no screen lists it; meta.dta's
    // HelpBarPanel), showing the screen's (helpbar ((slot token) ...)) config,
    // evaluated (some are {if_else ...}); none: the bar is hidden [I].
    if (!hb->loaded) loadPanel(hb);
    if (rb2Helpbar(*this, nullptr, nullptr)) {
        Value config = Value::list();
        // A screen class that sets its own (RB2's MatchmakingScreen: "PRESS
        // START TO CONTINUE" once a player is ready; C26).
        std::vector<Value> none;
        Value own;
        if (current_->routeNative("native_helpbar", none, own)) config = own;
        else if (h && h->children.size() > 1) config = h->children[1].type == DataNode::Type::Array ? interp_.toValue(h->children[1]) : interp_.eval(h->children[1]);
        rb2Helpbar(*this, &config, nullptr);
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: helpbar %s: %s", current_->name().c_str(), rb2HelpbarText(*this).c_str());
        return;
    }
    // A pushed screen without the help bar sets the one below's (store_bought_screen).
    if (!current_->hasPanel(hb) && (!hb->up || !h)) return;
    Value display = Value::list();
    if (h) {
        PanelObj* fp = current_->focusPanel();
        const std::string focus = fp ? fp->focus : std::string();
        const DataNode* pick = nullptr;
        for (size_t k = 1; k < h->children.size(); ++k) {
            const DataNode& e = h->children[k];
            if (!e.isList() || e.children.size() < 2 || !e.children[0].isText()) continue;
            if (e.children[0].s == focus) pick = &e;
            else if (e.children[0].s == "default" && !pick) pick = &e;
        }
        if (pick) display = interp_.toValue(pick->children[1]);
    }
    // The port's GAMEPADS is its own button on the main menu (drawGamepadsButton),
    // not a help bar item (Owner wave 05).
    setHelpbarDisplay(*this, display);
}

// ---------------------------------------------------------------- per frame

double UiManager::clockSeconds(int units) const {
    switch (units) {
    case kTaskUISeconds: return uiMs_ / 1000.0;
    case kTaskBeats: return host_.gameLoaded() ? host_.gameBeat() : 0.0;
    case kTaskTutorialSeconds: return tutorialMs_ / 1000.0;
    default: return taskSeconds();
    }
}

// kTaskSeconds: in a game GH2's Game sets the TaskMgr's seconds (and beats)
// from the song: the lead-in at the start (0x822CBD18), then every poll
// (0x822CDEB8, through 0x823118F8) [C]. So the venue's, the band's and the
// faces' kTaskSeconds tasks (the FaceFX lip sync and expressions) run on the
// song clock, not on the time spent in the menus. Outside a game: the
// menus' own seconds.
double UiManager::taskSeconds() const {
    return host_.gameLoaded() ? host_.gameTimeMs() / 1000.0 : secondsMs_ / 1000.0;
}

void UiManager::animate(PanelObj* panel, const std::string& object, float from, float to, float seconds, int units, const std::string& task,
                        bool loop, double delay) {
    stopAnimation(panel, object);
    if (!panel || !panel->view) return;
    if (delay <= 0) setViewFrame(panel, object, from);
    if (seconds <= 0 && delay <= 0) {
        setViewFrame(panel, object, to);
        return;
    }
    Anim a{panel, object, from, to, clockSeconds(units) + std::max(0.0, delay), std::max(1e-3, double(seconds)), units, task};
    a.loop = loop && seconds > 0;
    a.started = delay <= 0;
    anims_.push_back(a);
    // A named task is an object while it runs ({exists unlock_anim}, unlock_venue_panel's poll).
    if (!task.empty() && !namedTasks_.count(task)) {
        auto o = std::make_unique<ScriptObject>(task, "Task");
        interp_.registerObject(o.get());
        namedTasks_[task] = std::move(o);
    }
}

// RndAnimatable::Animate (RB 0x8221BE38) [C]: dest starts from the
// anim's current frame; the delay is in the rate's units (k30_fps: song
// seconds, k480_fpb / k1_fpb: beats, k30_fps_ui: menu seconds,
// k30_fps_tutorial: the tutorial's).
void UiManager::animateTrigger(PanelObj* panel, const gfx::UiView::Trigger& t) {
    if (!panel || !panel->view || !t.anim) return;
    int units = kTaskUISeconds;
    switch (t.rate) {
    case 0: units = kTaskSeconds; break;
    case 1:
    case 3: units = kTaskBeats; break;
    case 4: units = kTaskTutorialSeconds; break;
    default: units = kTaskUISeconds;
    }
    // C11: an anim of a lobby slot's own copy (slot1/instrument_icon_enabled
    // .anim) goes by its scoped key: by its bare name the four slots' copies
    // were one animation and the first slot's took every slot's frames.
    // GD09_SCOPEDTRG_LEGACY=1: the bare name.
    std::string key = t.anim->name;
    static const bool scopedLegacy = SDL_getenv("GD09_SCOPEDTRG_LEGACY") != nullptr;
    if (!scopedLegacy && t.anim->dir && panel->view->find(key) != t.anim) {
        const std::string k2 = gfx::UiView::scopedKey(t.anim->dir->name, key);
        if (panel->view->find(k2) == t.anim) key = k2;
    }
    const float from = t.dest ? panel->view->frame(key) : t.startFrame;
    const float seconds = t.fps > 0 ? std::abs(t.endFrame - from) / t.fps : 0;
    animate(panel, key, from, t.endFrame, seconds, units, "", t.loop, t.delay);
}

void UiManager::endTask(const std::string& task) {
    if (task.empty()) return;
    for (const Anim& a : anims_)
        if (a.task == task) return;
    if (auto it = namedTasks_.find(task); it != namedTasks_.end()) {
        interp_.unregisterObject(it->second.get());
        namedTasks_.erase(it);
    }
}

void UiManager::stopAnimation(PanelObj* panel, const std::string& object) {
    std::vector<std::string> ended;
    for (const Anim& a : anims_)
        if (a.panel == panel && a.object == object) ended.push_back(a.task);
    anims_.erase(std::remove_if(anims_.begin(), anims_.end(), [&](const Anim& a) { return a.panel == panel && a.object == object; }),
                 anims_.end());
    for (const std::string& t : ended) endTask(t);
}

void UiManager::updateAnims() {
    for (size_t i = 0; i < anims_.size();) {
        Anim& a = anims_[i];
        const double now = clockSeconds(a.units);
        if (now < a.start) {  // a delayed anim (EventTrigger delay) has not begun
            ++i;
            continue;
        }
        a.started = true;
        double t = (now - a.start) / a.length;
        // AnimTask's loop (type loop): from..to again and again [C 0x8221BE38].
        if (a.loop) t -= std::floor(t);
        t = std::clamp(t, 0.0, 1.0);
        setViewFrame(a.panel, a.object, a.from + float(t) * (a.to - a.from));
        if (t >= 1 && !a.loop) {
            const std::string task = a.task;
            anims_.erase(anims_.begin() + long(i));
            endTask(task);
        } else {
            ++i;
        }
    }
}

void UiManager::update() {
    retiredSlots_.clear();  // RB player slots retired last frame (no handler of theirs runs now)
    const double wall = double(SDL_GetTicksNS()) / 1e6;
    frameDt_ = std::clamp(wall - lastWall_, 0.0, 100.0);
    lastWall_ = wall;
    uiMs_ += frameDt_;
    if (!(host_.gameLoaded() && host_.gamePaused())) secondsMs_ += frameDt_;
    // kTaskTutorialSeconds: TutorialPanel's own timer, run by its poll while
    // the panel is not paused, so a lesson's sleeps go on with the game
    // paused and stop under tut_pause_screen (tutorial set_paused) [C].
    if (PanelObj* t = panel("tutorial"); !t || !t->paused) tutorialMs_ += frameDt_;
    if (gamepadsAtMs_ > 0 && wall >= gamepadsAtMs_) openGamepads();
    if (splash_ >= 0) {
        // C10: a frame's time counts at most 100 ms: the first frames (the
        // cards' and the intro's loading) took seconds each and skipped all
        // four cards straight into the intro movie (audit row 7). The Beatles
        // hold each card (ui (splash_time 2)) (system default.dta) [C data].
        // GD09_SPLASHDT_LEGACY=1: the whole frame time, 3 s.
        static const bool dtLegacy = SDL_getenv("GD09_SPLASHDT_LEGACY") != nullptr;
        splashMs_ += dtLegacy ? frameDt_ : std::min(frameDt_, 100.0);
        // (An unset min_splash_time reads 0: it held each card no time at all.)
        const double minVar = interp_.var("min_splash_time").isNumber() ? interp_.var("min_splash_time").number() * 1000.0 : 0.0;
        const double minSplashMs = dtLegacy ? (interp_.var("min_splash_time").isNumber() ? minVar : 3000.0) : minVar > 0 ? minVar : 2000.0;
        if (splashMs_ >= minSplashMs) {
            splashMs_ = 0;
            if (++splash_ >= int(splashViews_.size())) skipSplashes();
        }
        if (splash_ >= 0) return;
    }
    TaskMgr& tm = interp_.tasks();
    tm.setTime(kTaskUISeconds, uiMs_ / 1000.0);
    tm.setTime(kTaskSeconds, taskSeconds());
    tm.setTime(kTaskTutorialSeconds, tutorialMs_ / 1000.0);
    tm.setTime(kTaskBeats, host_.gameLoaded() ? host_.gameBeat() : 0.0);
    tm.poll();
    updateFx();
    if (!deferred_.empty()) {
        auto run = std::move(deferred_);
        deferred_.clear();
        for (auto& fn : run) fn();
    }
    updateAnims();
    updateTransition();
    if (current_ && phase_ == Phase::Idle) {
        for (PanelObj* p : current_->panels())
            if (p->up) p->poll(frameDt_);
        if (current_ && current_->handler("poll")) callScript(current_, "poll");
        updateRepeat(frameDt_);
        updateHeldPanel(frameDt_);
    } else {
        for (Held& h : held_) h.ms = 0, h.repeating = false;  // a held direction restarts after a transition (gd01)
    }
}

void UiManager::updateRepeat(double dtMs) {
    // JoypadClient: a held direction repeats after hold_ms, then every
    // repeat_ms (the focus panel's (joypad ...) overrides gh2.dta's).
    float hold = holdMs_, rep = repeatMs_;
    if (PanelObj* fp = focusPanel()) {
        fp->repeatTiming(hold, rep);
        // Audit 3 E (A3-039): the song list's own (joypad (hold_ms 100)) does
        // not shorten its hold delay (measured: first step on the press, the
        // repeat 1000 ms after it, then every ~80 ms) [I: kept for the
        // held-button panels]. GD09_HOLDSCROLL_LEGACY=1: the panel's 100 ms.
        static const bool holdLegacy = SDL_getenv("GD09_HOLDSCROLL_LEGACY") != nullptr;
        if (!holdLegacy && fp->handler("held_buttons")) hold = holdMs_;
    }
    for (int p = 0; p < 2; ++p) {
        Held& h = held_[size_t(p)];
        if (h.button < 0) continue;
        h.ms += dtMs;
        if (!h.repeating && h.ms >= hold) {
            h.repeating = true, h.ms = 0;
            routeButton(h.button, p);
        } else if (h.repeating && h.ms >= rep) {
            h.ms -= rep;
            routeButton(h.button, p);
        }
    }
}

// ---------------------------------------------------------------- input

void UiManager::action(const InputEvent& e) {
    // The yellow fret on the main menu opens GAMEPADS (gd01's help item).
    if (e.action == Action::Fret2 && e.down) yellowButton();
    int pad = -1;
    switch (e.action) {
    case Action::Up: pad = kPad_DUp; break;
    case Action::Down: pad = kPad_DDown; break;
    case Action::Left: pad = kPad_DLeft; break;
    case Action::Right: pad = kPad_DRight; break;
    // The keyboard's Enter is always Start on a text entry (the owner's rule,
    // every build): it finishes the band's name, which a keyboard otherwise
    // cannot (the original has no keyboard); X / green still add letters.
    // (Its release goes as the same button as its press.)
    case Action::Confirm:
        if (e.enterKey && e.down) enterIsStart_ = textEntryFocused();
        pad = e.enterKey && enterIsStart_ ? kPad_Start : kPad_X;
        break;
    case Action::Back: pad = kPad_Tri; break;
    case Action::Start: pad = kPad_Start; break;
    // The frets are the 360 guitar's buttons (hx_guitar_xbox_new: A B Y X LB
    // [C]): green selects and red goes back on every controller, as in gd01
    // (App::uiButton). A joypad's yellow / blue / orange are RB / RT / A,
    // not its Y / X / LB, so only its green / red count (A already selects).
    case Action::Fret0: pad = kPad_X; break;                        // green
    case Action::Fret1: pad = kPad_Tri; break;                      // red
    case Action::Fret2: pad = e.joypad ? -1 : kPad_Circle; break;   // yellow
    case Action::Fret3: pad = e.joypad ? -1 : kPad_Square; break;   // blue
    case Action::Fret4: pad = e.joypad ? -1 : kPad_L1; break;       // orange
    case Action::StarPower: pad = kPad_Select; break;
    default: break;  // strum comes as Up / Down
    }
    // A joypad's yellow / blue / orange still enter the cheats' codes
    // (long_cheats.dta's G_YELLOW / G_BLUE / G_ORANGE).
    if (pad < 0 && e.down && splash_ < 0 && e.action >= Action::Fret2 && e.action <= Action::Fret4)
        feedCheats(e.action == Action::Fret2 ? kPad_Circle : e.action == Action::Fret3 ? kPad_Square : kPad_L1);

    if (pad < 0) return;
    // Two players: the scripts' $player_num is the player whose pad acted
    // (gamecfg set_player), except on the controller select itself, where
    // it is the pad [I: GH2 maps pads to players after set_player].
    int player = e.player;
    if (gameCfgValue(*this, "num_players").integerValue() > 1 && currentScreen() != "multi_controller_select_screen")
        for (int p = 0; p < 2; ++p)
            if (session_->players[size_t(p)].padnum == e.player) {
                player = p;
                break;
            }
    if (e.down) buttonDown(pad, player);
    else buttonUp(pad, player);
}

bool UiManager::textEntryFocused() {
    PanelObj* fp = current_ ? current_->focusPanel() : nullptr;
    ComponentObj* c = fp && fp->up ? fp->focused() : nullptr;
    return c && c->isTextEntry();
}

void UiManager::buttonDown(int button, int player) {
    player = std::clamp(player, 0, 3);
    if (button >= 0 && button < 16) ++presses_[size_t(button)], down_[size_t(button)] = true;
    if (isDirection(button)) held_[size_t(player)] = {button, 0, false};
    if (splash_ < 0) feedCheats(button);
    if (splash_ < 0 && holdBack(button, player)) return;
    // C13: Start ends the audio loading screen's wait once its skip prompt shows.
    if (splash_ < 0 && button == kPad_Start && loadAudioBlockMs_ > 0 && loadSkipShown_ && !loadSkipped_ && current_ && current_->name() == "real_loading_screen") {
        loadSkipped_ = true;
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: loading skipped by Start");
        return;
    }
    if (splash_ >= 0) {
        // The original's splashes can't be skipped [I]; the port skips them
        // all on select, back or Start, as gd01 skips its boot logos.
        if (button == kPad_X || button == kPad_Tri || button == kPad_Circle || button == kPad_Start) {
            if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: boot cards skipped by button %d (player %d)", button, player);
            skipSplashes();
        }
        return;
    }
    routeButton(button, player);
}

// CheatsManager (0x8235B5B0) [C]: a press more than 750 ms after the last
// one starts the buttons afresh (and completes no cheat); the last 16 are
// kept; when the latest ones are a cheat's buttons its script runs (the
// script checks it is allowed: the main menu, no transition) and the
// buttons start afresh.
void UiManager::feedCheats(int button) {
    const double now = double(SDL_GetTicksNS()) / 1e6;
    if (button != kPad_Circle) gamepadsAtMs_ = -1;  // another button: a cheat's code, not GAMEPADS
    bool fresh = false;
    if (!cheatButtons_.empty() && now - cheatLastMs_ > 750) cheatButtons_.clear(), fresh = true;
    cheatLastMs_ = now;
    cheatButtons_.push_back(button);
    while (cheatButtons_.size() > 16) cheatButtons_.pop_front();
    if (fresh) return;
    for (const LongCheat& c : longCheats_) {
        if (c.buttons.size() > cheatButtons_.size()) continue;
        if (!std::equal(c.buttons.begin(), c.buttons.end(), cheatButtons_.end() - std::ptrdiff_t(c.buttons.size()))) continue;
        cheatButtons_.clear();
        gamepadsAtMs_ = -1;
        try {
            interp_.eval(*c.script);
        } catch (const std::exception& e) {
            SDL_Log("ui: long cheat: %s", e.what());
        }
        return;
    }
}

// The scripts' cheat variables (config/long_cheats.dta, reset_all_cheats).
bool UiManager::cheatOn(const std::string& id) const {
    auto& in = const_cast<Interp&>(interp_);
    if (id == "cheat_unlock_all") return in.var("cheat_enabled_unlock_all").truthy();
    if (id == "cheat_air_guitar") return in.var("cheat_guitar").str() == "air_guitar";
    if (id == "cheat_performance_mode") return in.var("cheat_enabled_performance_mode").truthy();
    if (id == "cheat_hyper_speed_mode") return in.var("cheat_enabled_hyper_speed_mode").truthy();
    if (id == "cheat_flaming_head") return in.var("cheat_enabled_flaming_head").truthy();
    if (id == "cheat_eyeball_head_crowd") return in.var("cheat_crowd_heads").str() == "eyeball_crowd_heads";
    if (id == "cheat_monkey_head_crowd") return in.var("cheat_crowd_heads").str() == "monkey_crowd_heads";
    return false;
}

void UiManager::setCheat(const std::string& id, bool on) {
    if (cheatOn(id) == on) return;
    if (id == "cheat_unlock_all") {
        // The code's script turns it on; reset_all_cheats off.
        interp_.var("cheat_enabled_unlock_all") = Value::integer(on ? 1 : 0);
        interp_.var("disable_save") = Value::integer(on ? 1 : 0);
        interp_.var("disable_career") = Value::integer(on ? 1 : 0);
        session_->allAccess = on;
    } else if (id == "cheat_air_guitar") {
        interp_.var("cheat_guitar") = on ? Value::symbol("air_guitar") : Value::integer(0);
    } else if (id == "cheat_performance_mode" || id == "cheat_hyper_speed_mode" || id == "cheat_flaming_head") {
        const std::string var = id == "cheat_flaming_head" ? "cheat_enabled_flaming_head" : "cheat_enabled_" + id.substr(6);
        interp_.var(var) = Value::integer(on ? 1 : 0);
    } else if (id == "cheat_eyeball_head_crowd" || id == "cheat_monkey_head_crowd") {
        interp_.var("cheat_crowd_heads") = on ? Value::symbol(id == "cheat_eyeball_head_crowd" ? "eyeball_crowd_heads" : "monkey_crowd_heads") : Value::integer(0);
    } else {
        return;
    }
    playSfx(on ? "cheat" : "cheat_off");
}

// The port's GAMEPADS on the main menu's yellow fret. GH2's cheat codes are
// entered there with the same frets (CheatsManager), so it opens once no
// other button follows within the codes' 750 ms; a code that completes, or
// any other button, cancels it. The help bar's item (a click) opens it at once.
void UiManager::yellowButton() {
    if (splash_ >= 0 || phase_ != Phase::Idle || currentScreen() != "main_screen") return;
    gamepadsAtMs_ = double(SDL_GetTicksNS()) / 1e6 + 750;
}

// The main menu: main_screen and every screen that shows main_panel beside
// its sub-menu (main_solomode_screen, options_screen, training_menu_screen,
// main_multimode_screen, main_community_screen ... [C data: their (panels
// ...)]). The port's GAMEPADS button shows on all of them (GD09-048).
bool UiManager::onMainMenu() const {
    if (!current_) return false;
    for (const PanelObj* p : current_->panels())
        if (p && p->name() == "main_panel") return true;
    return false;
}

void UiManager::openGamepads() {
    gamepadsAtMs_ = -1;
    if (splash_ >= 0 || phase_ != Phase::Idle || !pending_.empty() || !onMainMenu()) return;
    playSfx("button_select");
    // Back returns to the main menu (which allows no back of its own, so the
    // screen would not take it as its back screen).
    if (ScreenObj* g = screen("gamepads_screen")) g->back = current_;
    gotoScreen("gamepads_screen");
}

// The BLUE fret on Quick Play's song screen opens the "Custom songs" overlay
// (additive songs, docs/guidelines/additive-wave2-contract.md §3; gd-game-09 uses
// blue because the yellow fret already changes Rock Band's song sort). Returns
// true when it handled the fret.
// Quick Play's song list: Rock Band 1's qp_selsong_screen, Rock Band 2's
// song_select_screen (ui/gen/song_select.dta) [C data]. C14: the overlay was
// hooked to RB1's name only, so it never opened in Rock Band 2.
bool UiManager::onQuickplaySongList() const {
    const std::string& s = currentScreen();
    return s == "qp_selsong_screen" || s == "song_select_screen";
}

// Owner 2026-12-31: on The Beatles' song list blue is the original's
// SHOW BASS SCORES (joypad.dta: kPad_Square kAction_ShellOption on every
// guitar and the joypad; song_select.dta song_select_panel BUTTON_DOWN_MSG
// toggle_leaderboard_scoretype on kAction_ShellOption, its help bar's
// option2) [C data]. The song list's scripts handle kAction_Option (yellow /
// R1), kAction_ViewModify (Select), kAction_Cancel, kAction_Start,
// kAction_Confirm, kAction_ShellOption (blue), the raw kPad_L1 only for a
// kControllerVocals user (a joypad's LB: previous heading), and the list's
// Up / Down / PageUp / PageDown; the help bar shows cancel, confirm,
// state_confirm, view_modify, option and option2 [C data]. The guitar's
// orange (kPad_L1, no button meaning on any guitar) is unhandled there and
// never advertised, and is the keyboard's 5 / F5 beside blue's 4: Custom
// Songs moved to it [I: the port's choice]. (A joypad's LB is not routed to
// the menus, so the vocals' previous heading is never shadowed by it.)
// GD09_CUSTOMSONGS_BLUE_LEGACY=1: Custom Songs on blue, blue no action.
bool UiManager::customSongsBlueLegacy() {
    static const bool legacy = SDL_getenv("GD09_CUSTOMSONGS_BLUE_LEGACY") != nullptr;
    return legacy;
}
int UiManager::customSongsButton() { return customSongsBlueLegacy() ? kPad_Square : kPad_L1; }

bool UiManager::openCustomSongs() {
    if (splash_ >= 0 || phase_ != Phase::Idle || !pending_.empty()) return false;
    if (!onQuickplaySongList()) return false;  // Quick Play only (wave 2)
    playSfx("button_select");
    // Back returns to Quick Play's song screen.
    if (ScreenObj* g = screen("custom_songs_screen")) g->back = current_;
    gotoScreen("custom_songs_screen");
    return true;
}

// [I] Port (Owner wave 05, GD09-036): GAMEPADS as a button in the bottom-left
// corner of the main menu, drawn like the options menu's buttons (a dark
// pill with a light rim, white text, the focused one lit) and always there
// while the main menu shows, whichever sub-menu is open (onMainMenu); a
// click (or the yellow fret on main_screen) opens it.
bool UiManager::gamepadsButton(float& x0, float& y0, float& x1, float& y1) const {
    if (splash_ >= 0 || !onMainMenu()) return false;
    // C15: in the middle of RB2's help bar (its BACK / CONFIRM are at the ends).
    // C29 (GAP-009): on the help bar's text row (BACK / CONFIRM at y ~701),
    // under its grey rule (y ~685) instead of over it: the original draws
    // nothing in the middle of that row on the main menu and its sub-menus.
    x0 = 540, y0 = 689, x1 = 740, y1 = 714;
    return true;
}

namespace {
// A pill (half circles at both ends) as the RB menus' buttons.
void pill(PortDraw& pd, float x0, float y0, float x1, float y1, const PortDraw::Color& c) {
    const float r = (y1 - y0) * 0.5f, cy = (y0 + y1) * 0.5f;
    pd.quad(x0 + r, y0, x1 - r, y1, c);
    constexpr int kSeg = 12;
    for (int i = 0; i < kSeg; ++i) {
        const float a0 = float(M_PI) * (0.5f + float(i) / kSeg), a1 = float(M_PI) * (0.5f + float(i + 1) / kSeg);
        pd.triangle(x0 + r, cy, x0 + r + r * std::cos(a0), cy - r * std::sin(a0), x0 + r + r * std::cos(a1), cy - r * std::sin(a1), c);
        pd.triangle(x1 - r, cy, x1 - r - r * std::cos(a0), cy - r * std::sin(a0), x1 - r - r * std::cos(a1), cy - r * std::sin(a1), c);
    }
}
}  // namespace

void UiManager::drawGamepadsButton() {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    if (!gamepadsButton(x0, y0, x1, y1)) return;
    const bool hover = mouseX_ >= x0 && mouseX_ <= x1 && mouseY_ >= y0 && mouseY_ <= y1;
    PortDraw pd(*this);
    pd.begin(0);
    pill(pd, x0, y0, x1, y1, hover ? PortDraw::Color{0.95f, 0.62f, 0.2f, 1} : PortDraw::Color{0.78f, 0.78f, 0.78f, 0.9f});
    pill(pd, x0 + 2.5f, y0 + 2.5f, x1 - 2.5f, y1 - 2.5f, hover ? PortDraw::Color{0.55f, 0.3f, 0.06f, 0.95f} : PortDraw::Color{0.04f, 0.04f, 0.04f, 0.9f});
    // The yellow fret's mark (the yellow fret opens it too).
    const float cy = (y0 + y1) * 0.5f;
    pd.quad(x0 + 22, cy - 4, x0 + 46, cy + 4, PortDraw::Color{0.96f, 0.85f, 0.1f, 1});
    canvas_.flush();
    pd.begin(1);
    pd.text("GAMEPADS", (x0 + 56 + x1 - 18) * 0.5f, cy, (y1 - y0) * 0.62f, PortDraw::Color{1, 1, 1, 1}, 0x22);
    canvas_.flush();
}

// The "CUSTOM SONGS" hint pill on the Quick Play song screen (additive songs).
// Bottom-left corner, clear of Rock Band's own help legend along the bottom
// (whose yellow fret changes the sort). The blue fret opens the overlay, so the
// pill carries a blue fret mark; a click opens it too.
bool UiManager::customSongsHint(float& x0, float& y0, float& x1, float& y1) const {
    if (splash_ >= 0 || phase_ != Phase::Idle || !pending_.empty()) return false;
    if (!onQuickplaySongList()) return false;
    // C15: above RB2's help bar (its BACK is at the bottom left).
    // C29 (GAP-009): it covered the song card's BASS row (y ~620..650). Now
    // the help bar's empty slot: the upper text row (CHANGE SORTING / NEXT
    // CATEGORY, centre y ~647) left of CHANGE SORTING (x 568..), above BACK
    // (y ~673, x 100..175), which the original shows alone there.
    x0 = 70, y0 = 634, x1 = 300, y1 = 659;
    // C15: that slot is the help bar's option2, where the original shows
    // SHOW BASS SCORES (blue, over BACK) with a song highlighted (xref3
    // q_select_iwanttoholdyourhand_byvenue; audit a2 D13: hidden under the
    // pill). Now the lower row's middle, under CHANGE SORTING, which the
    // original leaves empty. GD09_CSPILL_LEGACY=1: the option2 slot.
    static const bool pillLegacy = SDL_getenv("GD09_CSPILL_LEGACY") != nullptr;
    if (!pillLegacy) x0 = 540, y0 = 663, x1 = 770, y1 = 688;
    return true;
}

void UiManager::drawCustomSongsHint() {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    if (!customSongsHint(x0, y0, x1, y1)) return;
    const bool hover = mouseX_ >= x0 && mouseX_ <= x1 && mouseY_ >= y0 && mouseY_ <= y1;
    PortDraw pd(*this);
    pd.begin(0);
    const bool blue = customSongsBlueLegacy();
    pill(pd, x0, y0, x1, y1,
         hover ? (blue ? PortDraw::Color{0.3f, 0.55f, 1.f, 1} : PortDraw::Color{1.f, 0.55f, 0.1f, 1}) : PortDraw::Color{0.78f, 0.78f, 0.78f, 0.9f});
    pill(pd, x0 + 2.5f, y0 + 2.5f, x1 - 2.5f, y1 - 2.5f,
         hover ? (blue ? PortDraw::Color{0.08f, 0.18f, 0.45f, 0.95f} : PortDraw::Color{0.45f, 0.2f, 0.04f, 0.95f})
               : PortDraw::Color{0.04f, 0.04f, 0.04f, 0.9f});
    // The mark of the fret that opens it too: orange (blue with
    // GD09_CUSTOMSONGS_BLUE_LEGACY=1).
    const float cy = (y0 + y1) * 0.5f;
    const PortDraw::Color fret = customSongsBlueLegacy() ? PortDraw::Color{0.3f, 0.55f, 1.f, 1} : PortDraw::Color{1.f, 0.55f, 0.1f, 1};
    pd.quad(x0 + 22, cy - 4, x0 + 46, cy + 4, fret);
    canvas_.flush();
    pd.begin(1);
    pd.text("CUSTOM SONGS", (x0 + 56 + x1 - 18) * 0.5f, cy, (y1 - y0) * 0.62f, PortDraw::Color{1, 1, 1, 1}, 0x22);
    canvas_.flush();
}

bool UiManager::mouse(float x, float y, bool click) {
    if (splash_ >= 0) {
        if (click) skipSplashes();
        return click;
    }
    if (!current_ || phase_ != Phase::Idle || !pending_.empty()) return false;
    mouseX_ = x, mouseY_ = y;
    // A dragged scrollbar keeps the pointer wherever it goes (W12F-12).
    if (PanelObj* fp = current_->focusPanel(); fp && fp->up && fp->mouseCaptured()) return fp->mouse(x, y, click);
    if (wheelHold_ && !click && std::hypot(x - wheelX_, y - wheelY_) <= kWheelHoverSlack) return true;
    wheelHold_ = false;
    if (float x0, y0, x1, y1; gamepadsButton(x0, y0, x1, y1) && x >= x0 && x <= x1 && y >= y0 && y <= y1) {
        if (click) openGamepads();
        return true;
    }
    if (float x0, y0, x1, y1; customSongsHint(x0, y0, x1, y1) && x >= x0 && x <= x1 && y >= y0 && y <= y1) {
        if (click) openCustomSongs();
        return true;
    }
    for (PanelObj* p : current_->panels())
        if (p->up && p->helpMouse(x, y, click)) return true;
    PanelObj* fp = current_->focusPanel();
    if (fp && fp->up && fp->mouse(x, y, click)) return true;
    // [I] Port (Owner wave 05, GD09-037): a click on a button of another
    // panel on the screen (RB's main menu buttons beside their sub-menus:
    // main_panel on main_solomode_screen, options_screen...) gives that
    // panel the focus, as the screen's set_focus_panel does, and selects it:
    // main_panel's SELECT_START_MSG opens its menu from any of them.
    if (!click) return false;
    for (PanelObj* p : current_->panels()) {
        if (p == fp || !p->up || !p->showing || !p->view) continue;
        bool onButton = false;
        for (const gfx::UiView::Hit& h : p->view->hits()) {
            if (x < h.x0 || x > h.x1 || y < h.y0 || y > h.y1) continue;
            const scene::Object* o = p->view->find(h.key.substr(0, h.key.find('#')));
            if (o && (o->as<scene::BandButton>() || o->cls == "UIButton") && p->view->showing(o->name)) onButton = true;
        }
        if (!onButton) continue;
        PanelObj* was = current_->focusOverride;
        current_->focusOverride = p;
        if (p->mouse(x, y, true)) return true;
        current_->focusOverride = was;
    }
    return false;
}

void UiManager::wheel(int dir) {
    if (splash_ >= 0 || !current_ || phase_ != Phase::Idle || !pending_.empty()) return;
    wheelHold_ = true, wheelX_ = mouseX_, wheelY_ = mouseY_;
    // A panel with its own list scrolls it (the Custom songs overlay, W12F-12).
    if (PanelObj* fp = current_->focusPanel(); fp && fp->up && fp->wheel(dir)) return;
    const int b = dir < 0 ? kPad_DUp : kPad_DDown;
    buttonDown(b, 0);
    buttonUp(b, 0);
}

void UiManager::mouseUp() {
    if (!current_) return;
    if (PanelObj* fp = current_->focusPanel()) fp->mouseUp();
}

void UiManager::skipSplashes() {
    splash_ = -1, splashMs_ = 0;
    splashViews_.clear();
    gotoScreen(firstScreen_);
}

// Rock Band 2's button messages: (button_down ($player_num $player
// $raw_button $action $pad_num)) (system/run/config/macros.dta) [C data];
// the action from joypad.dta's button_meanings (kPad_X kAction_Confirm,
// kPad_R1 kAction_Option, kPad_Start kAction_Start, kPad_Select
// kAction_ViewModify, the d-pad Up / Right / Down / Left, kPad_L2 / R2 page
// up / down) [C data]; the port's back button is kPad_Tri, its
// kAction_Cancel (RB2's pad meaning has kPad_Circle) [I]. $player is the
// player's config (RB2's BandUser) [I].
std::vector<Value> UiManager::buttonArgs(int button, int player) {
    int action = 0;
    switch (button) {
    case kPad_X: action = 1; break;
    case kPad_Tri: action = 2; break;
    case kPad_R1: action = 3; break;
    case kPad_Start: action = 4; break;
    case kPad_Select: action = 5; break;
    case kPad_DUp: action = 6; break;
    case kPad_DRight: action = 7; break;
    case kPad_DDown: action = 8; break;
    case kPad_DLeft: action = 9; break;
    case kPad_L2: action = 10; break;
    case kPad_R2: action = 11; break;
    // Audit 3 E (A3-034): the guitar's yellow is kAction_Option
    // (joypad.dta hx_guitar_xbox: (4 kAction_Option), button 4 = Y, the
    // yellow fret) [C data]: NEXT CATEGORY / the category menu.
    // GD09_YELLOWOPTION_LEGACY=1: no action.
    case kPad_Circle: {
        static const bool legacy = SDL_getenv("GD09_YELLOWOPTION_LEGACY") != nullptr;
        if (!legacy && interp_.findObject("profile_mgr")) action = 3;
        break;
    }
    // Owner 2026-12-31: blue is kAction_ShellOption (joypad.dta: (kPad_Square
    // kAction_ShellOption) on every guitar and the joypad; macros.dta
    // kAction_ShellOption 15) [C data]: the song list's SHOW BASS SCORES.
    // GD09_CUSTOMSONGS_BLUE_LEGACY=1: no action (blue opened Custom Songs).
    case kPad_Square:
        if (!customSongsBlueLegacy() && interp_.findObject("profile_mgr")) action = 15;
        break;
    default: break;
    }
    const Value user = interp_.send("game", "get_player_config", {Value::integer(player)}, false);
    // $raw_button as Rock Band 2's scripts name the buttons: red / back
    // kPad_Circle, yellow kPad_Tri (calibration.dta cal_background_panel:
    // kPad_Circle its cancel_screen, kPad_Tri its option1_screen, "SET LAG
    // MANUALLY" on yellow) [C data]; the port's own codes have back on
    // kPad_Tri and yellow on kPad_Circle, so yellow went back.
    // GD09_RAWBUTTON_LEGACY=1: the port's codes.
    int raw = button;
    static const bool rawLegacy = SDL_getenv("GD09_RAWBUTTON_LEGACY") != nullptr;
    if (!rawLegacy && interp_.findObject("profile_mgr")) raw = button == kPad_Tri ? kPad_Circle : button == kPad_Circle ? kPad_Tri : button;
    const Value u = user.type == Value::Type::Object ? user : Value::integer(player);
    if (!buttonArgsLegacy()) return {u, Value::integer(raw), Value::integer(action), Value::integer(player)};
    return {Value::integer(player), u, Value::integer(raw), Value::integer(action), Value::integer(player)};
}

// C10: every BUTTON_DOWN_MSG handler of the Beatles' scripts reads ($user
// $raw_button $action $pad_num): with Rock Band 2's five its $action was
// the raw button, so no (kAction_Confirm ...) case ever ran (the results'
// CONTINUE did nothing).
bool UiManager::buttonArgsLegacy() {
    static const bool legacy = SDL_getenv("GD09_BUTTONARGS_LEGACY") != nullptr;
    return legacy;
}
int UiManager::buttonArgAction(const std::vector<Value>& a) {
    const size_t i = buttonArgsLegacy() || a.size() >= 5 ? 3 : 2;
    return i < a.size() ? int(a[i].number()) : 0;
}
int UiManager::buttonArgRaw(const std::vector<Value>& a) {
    const size_t i = buttonArgsLegacy() || a.size() >= 5 ? 2 : 1;
    return i < a.size() ? int(a[i].number()) : -1;
}
int UiManager::buttonArgPlayer(const std::vector<Value>& a) {
    if (a.empty()) return 0;
    if (buttonArgsLegacy() || a.size() >= 5) return int(a[0].number());
    // $user: a player config (player_config<n>), else $pad_num.
    if (a[0].type == Value::Type::Object && a[0].object) {
        const std::string& n = a[0].object->name();
        if (!n.empty() && n.back() >= '0' && n.back() <= '9') return n.back() - '0';
    }
    if (a[0].isNumber()) return int(a[0].number());
    return a.size() > 3 ? int(a[3].number()) : 0;
}

void UiManager::routeButton(int button, int player) {
    if (splash_ >= 0 || !current_ || phase_ != Phase::Idle || !pending_.empty()) {
        if (interp_.logReport)
            SDL_Log("ui: button %d dropped (screen %s, phase %d, %d pending)", button, current_ ? current_->name().c_str() : "-",
                    int(phase_), int(pending_.size()));
        return;
    }
    // Additive songs: the ORANGE fret (kPad_L1) on Quick Play's song screen opens
    // the Custom Songs overlay (before the screen's own handlers see it). The
    // Beatles' song list handles yellow (NEXT CATEGORY), Select (CHANGE
    // SORTING) and blue (SHOW BASS SCORES, kAction_ShellOption) but not a
    // guitar's orange (see customSongsBlueLegacy); blue falls through to the
    // original's toggle. GD09_CUSTOMSONGS_BLUE_LEGACY=1: the overlay on blue.
    if (button == customSongsButton() && openCustomSongs()) return;
    const std::vector<Value> args = buttonArgs(button, player);
    // The ui object, the screen's script, GHScreen's auto back, the focus
    // panel's script, then PanelDir (the focused component, navigation).
    if (!callScript(interp_.findObject("ui"), "button_down", args).isUnhandled()) {
        if (interp_.logReport) SDL_Log("ui: button %d taken by the ui object", button);
        return;
    }
    ScreenObj* s = current_;
    // RB's MultiFocusScreen (0x8282EA48) [C]: the button goes to the slot
    // whose player_num is the player's, else to the first slot without a
    // player whose allow_button_msg takes it; the slot's handlers, then its
    // own directory's focus (PanelDir); the screen's only when no slot took it.
    if (slots_.size() > 1) {
        PlayerSlotObj* target = nullptr;
        for (auto& sl : slots_)
            if (!target && sl->playerNum() == player) target = sl.get();
        for (auto& sl : slots_)
            if (!target && player != -1 && sl->playerNum() == -1 && sl->dispatch("allow_button_msg", {Value::integer(player)}).truthy())
                target = sl.get();
        if (target) {
            if (!target->dispatch("button_down", args).isUnhandled() || s != current_) return;
            if (target->buttonDown(button, player)) return;
        }
    }
    if (!callScript(s, "button_down", args).isUnhandled()) {
        if (interp_.logReport) SDL_Log("ui: button %d taken by screen %s", button, s->name().c_str());
        return;
    }
    if (s != current_ || !pending_.empty()) return;
    // RB: Start in the song pauses: GamePanel's native side calls its
    // on_pause handler with the player (ui/game.dta on_pause checks the rest)
    // [C data: the handler; I: the native caller is not read].
    if (button == kPad_Start)
        if (ScriptObject* g = interp_.findObject("game"); g && g->handler("on_pause") && s->name() == "game_screen") {
            callScript(g, "on_pause", {Value::integer(player)});
            return;
        }
    // RB2: GamePanel is a held-button panel: (held_buttons (kAction_Start
    // 0.1)) calls its on_button_held ($user_num $user $raw_button $action
    // $pad_num), which pushes the mode's pause_screen (ui/gen/game.dta) [C
    // data]. The port calls it on the press: a tap pauses [I: the 0.1 s hold
    // is not timed].
    if (button == kPad_Start)
        if (ScriptObject* g = interp_.findObject("game"); g && !g->handler("on_pause") && g->handler("on_button_held") && s->name() == "game_screen") {
            callScript(g, "on_button_held", args);
            return;
        }
    // RB: the player's slot (its state's BUTTON_DOWN_MSG, then the type's).
    if (slots_.size() == 1 && !slots_.front()->dispatch("button_down", args).isUnhandled()) {
        checkSlotsReady();
        return;
    }
    // Its directory's focus (a slot copy of its own: seldiff's slot0).
    if (slots_.size() == 1 && slots_.front()->buttonDown(button, player)) {
        checkSlotsReady();
        return;
    }
    if (s->nativeButtonDown(button, player)) return;
    PanelObj* fp = s->focusPanel();
    if (!fp || !fp->up) {
        if (interp_.logReport) SDL_Log("ui: button %d: no focus panel up on %s", button, s->name().c_str());
        return;
    }
    if (!callScript(fp, "button_down", args).isUnhandled()) {
        if (interp_.logReport) SDL_Log("ui: button %d taken by panel %s (focus %s)", button, fp->name().c_str(), fp->focus.c_str());
        return;
    }
    if (s != current_ || !pending_.empty()) return;
    // The focus panel's sinks ({$this add_sink <panel>}) next.
    const std::vector<std::string> sinkNames = fp->sinks;
    for (const std::string& sinkName : sinkNames)
        if (PanelObj* sp = panel(sinkName); sp && sp != fp && sp->up) {
            if (!callScript(sp, "button_down", args).isUnhandled()) {
                if (interp_.logReport) SDL_Log("ui: button %d taken by %s (sink of %s)", button, sp->name().c_str(), fp->name().c_str());
                return;
            }
            if (s != current_ || !pending_.empty()) return;
        }
    const std::string before = fp->focus;
    if (fp->buttonDown(button, player) && fp->focus != before && s->handler("helpbar") && !panelSetsHelpbarOnFocus(fp)) updateHelpbar();
}

// C29 (GAP-049): a panel whose FOCUS_MSG sets the help bar itself
// (options_console.dta: {$this update_helpbar $new_focus}, BACK / TOGGLE
// OPTION) keeps it: the screen's (helpbar ...) (CANCEL / CONFIRM SETTING)
// applied after it on every focus move, so the original's BACK / TOGGLE
// OPTION showed only until the first one. GD09_HBFOCUS_LEGACY=1: as before.
bool UiManager::panelSetsHelpbarOnFocus(PanelObj* fp) const {
    static const bool legacy = SDL_getenv("GD09_HBFOCUS_LEGACY") != nullptr;
    if (legacy || !fp) return false;
    const DataNode* h = fp->handler("component_focus");  // FOCUS_MSG
    if (!h) return false;
    std::function<bool(const DataNode&)> mentions = [&](const DataNode& n) {
        if (n.isText() && n.s.find("helpbar") != std::string::npos) return true;
        for (const DataNode& c : n.children)
            if (mentions(c)) return true;
        return false;
    };
    return mentions(*h);
}

bool UiManager::textEntryFocused() const {
    if (splash_ >= 0 || !current_ || phase_ != Phase::Idle) return false;
    PanelObj* fp = current_->focusPanel();
    ComponentObj* c = fp && fp->up ? fp->focused() : nullptr;
    return c && c->isTextEntry() && !c->done;
}

bool UiManager::typeKey(int code) {
    if (!textEntryFocused()) return false;
    return current_->focusPanel()->focused()->keyChar(code);
}

bool UiManager::holdBack(int button, int player) {
    static const bool legacy = SDL_getenv("GD09_HELDBUTTONS_LEGACY") != nullptr;
    if (legacy || isDirection(button) || heldPanel_.button >= 0 || !current_ || phase_ != Phase::Idle || !pending_.empty()) return false;
    if (current_->name() == "game_screen") return false;  // GamePanel's Start: on the press (routeButton)
    PanelObj* fp = current_->focusPanel();
    const DataNode* hb = fp && fp->up ? fp->handler("held_buttons") : nullptr;
    if (!hb || !fp->handler("on_button_held")) return false;
    const int action = buttonArgAction(buttonArgs(button, player));
    static const std::map<std::string, int> kActions = {{"kAction_Confirm", 1}, {"kAction_Cancel", 2}, {"kAction_Option", 3},
                                                        {"kAction_Start", 4}, {"kAction_ViewModify", 5}};
    for (size_t k = 1; k < hb->children.size(); ++k) {
        const DataNode& e = hb->children[k];
        if (!e.isList() || e.children.size() < 2) continue;
        int a = -1;
        if (e.children[0].type == DataNode::Type::Int) a = e.children[0].i;
        else if (auto it = kActions.find(e.children[0].s); it != kActions.end()) a = it->second;
        if (a != action || action == 0) continue;
        const double secs = interp_.eval(e.children[1]).number();
        if (secs <= 0) return false;
        heldPanel_ = {button, player, 0, secs * 1000.0, false, current_, fp};
        if (interp_.logReport) SDL_Log("ui: button %d held back (%s %.2f s)", button, fp->name().c_str(), secs);
        return true;
    }
    return false;
}

void UiManager::updateHeldPanel(double dtMs) {
    HeldPanel& h = heldPanel_;
    if (h.button < 0 || h.fired) return;
    if (h.screen != current_ || !h.panel || !h.panel->up) {
        h = {};
        return;
    }
    h.ms += dtMs;
    if (h.ms < h.limitMs) return;
    h.fired = true;
    std::vector<Value> args = buttonArgs(h.button, h.player);
    if (interp_.logReport) SDL_Log("ui: button %d held %.0f ms: %s on_button_held", h.button, h.ms, h.panel->name().c_str());
    callScript(h.panel, "on_button_held", args);
}

void UiManager::buttonUp(int button, int player) {
    player = std::clamp(player, 0, 3);
    if (button >= 0 && button < 16) down_[size_t(button)] = false;
    if (heldPanel_.button == button) {
        const bool fired = heldPanel_.fired, same = heldPanel_.screen == current_;
        heldPanel_ = {};
        if (!fired && same) routeButton(button, player);  // released early: the normal press
    }
    if (held_[size_t(player)].button == button) held_[size_t(player)] = {};
    if (splash_ >= 0 || !current_ || phase_ != Phase::Idle) return;
    const std::vector<Value> args = buttonArgs(button, player);
    if (!callScript(current_, "button_up", args).isUnhandled()) return;
    if (PanelObj* fp = current_->focusPanel(); fp && fp->up) {
        callScript(fp, "button_up", args);
        fp->buttonUp(button, player);
    }
}

void UiManager::gameEvent(const std::string& msg, std::vector<Value> args) { gameEventImpl(*this, msg, std::move(args)); }
void UiManager::gameScript(const std::string& msg, std::vector<Value> args) { gameScriptImpl(*this, msg, std::move(args)); }

// ---------------------------------------------------------------- drawing

static void fillMask(Canvas& canvas_, const gfx::UiView::MaskDraw& m) {
    if (m.blend == 0) return;  // kBlendDest: nothing written
    const Uint8 c[4] = {Uint8(std::clamp(m.rgba[0], 0.0f, 1.0f) * 255), Uint8(std::clamp(m.rgba[1], 0.0f, 1.0f) * 255),
                        Uint8(std::clamp(m.rgba[2], 0.0f, 1.0f) * 255), Uint8(std::clamp(m.rgba[3], 0.0f, 1.0f) * 255)};
    const float x = m.rect[0] * kScreenW, y = m.rect[1] * kScreenH, w = m.rect[2] * kScreenW, h = m.rect[3] * kScreenH;
    const Vertex q[6] = {{x, y, 0, 0, 0, c[0], c[1], c[2], c[3]},         {x + w, y, 0, 1, 0, c[0], c[1], c[2], c[3]},
                         {x + w, y + h, 0, 1, 1, c[0], c[1], c[2], c[3]}, {x, y, 0, 0, 0, c[0], c[1], c[2], c[3]},
                         {x + w, y + h, 0, 1, 1, c[0], c[1], c[2], c[3]}, {x, y + h, 0, 0, 1, c[0], c[1], c[2], c[3]}};
    // Src (1) opaque, Add / SrcAlphaAdd (2, 4) additive, the rest alpha [I: subtract / multiply as alpha].
    const Blend b = m.blend == 1 ? Blend::Opaque : m.blend == 2 || m.blend == 4 ? Blend::Add : Blend::Alpha;
    canvas_.draw(q, 6, int(m.texture), b);
}

// RB2's PanelDir `postprocess` (gfx::UiView::postProcName): the panel's
// PostProc, its colour transform / bloom / flicker over the panel's picture
// (gfx::PostFx::beginUi). The main menu's is shell_main_menu.pp [C data].
// Development aid: GD09_MENU_PP=off draws no panel PostProc, =<name> uses
// that PostProc of the panel's directories instead (main.pp...).
static const scene::PostProc* panelPostProc(const gfx::UiView& v) {
    static const char* force = SDL_getenv("GD09_MENU_PP");
    std::string name = v.postProcName();
    if (force && *force) {
        if (std::string(force) == "off") return nullptr;
        if (!name.empty()) name = force;
    }
    if (name.empty()) return nullptr;
    const scene::Object* o = v.find(name);
    const scene::PostProc* pp = o ? o->as<scene::PostProc>() : nullptr;
    // An undecoded PostProc (The Beatles: Rock Band's rev 30, not read yet)
    // holds zeros that black the panel out: none instead [I: a TEMPORARY
    // stand-in until the revision is read].
    if (pp && !pp->decoded) {
        static std::unordered_set<const scene::PostProc*> warned;
        if (warned.insert(pp).second) SDL_Log("ui: panel postprocess %s: undecoded (%s), not applied", name.c_str(), pp->error.c_str());
        return nullptr;
    }
    static std::unordered_set<const gfx::UiView*> logged;
    if (SDL_getenv("GD09_UILOG") && logged.insert(&v).second)
        SDL_Log("ui: panel postprocess %s: %s", name.c_str(), pp ? "found" : o ? "not a PostProc" : "not found");
    if (pp && SDL_getenv("GD09_UILOG") && logged.size() < 64) {
        static std::unordered_set<const scene::PostProc*> ppLogged;
        if (ppLogged.insert(pp).second) {
            const gfx::PostProcState s = gfx::postProcState(*pp, [](const std::string&) { return gfx::TextureId{}; });
            SDL_Log("ui:   %s bloom colour %.3f %.3f %.3f alpha %.3f threshold %.3f intensity %.3f size %.2f", name.c_str(), double(s.bloomColor[0]),
                    double(s.bloomColor[1]), double(s.bloomColor[2]), double(s.bloomColor[3]), double(s.bloomThreshold), double(s.bloomIntensity), double(s.bloomSize));
            SDL_Log("ui:   %s xfm on %d rows (%.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f) bias %.3f %.3f %.3f hsl %.1f %.1f %.1f c %.1f b %.1f in %.3f..%.3f out %.3f..%.3f", name.c_str(), int(s.xfmOn),
                    double(s.colorXfm[0]), double(s.colorXfm[1]), double(s.colorXfm[2]), double(s.colorXfm[3]), double(s.colorXfm[4]), double(s.colorXfm[5]), double(s.colorXfm[6]),
                    double(s.colorXfm[7]), double(s.colorXfm[8]), double(s.colorXfm[9]), double(s.colorXfm[10]), double(s.colorXfm[11]), double(pp->hue), double(pp->saturation),
                    double(pp->lightness), double(pp->contrast), double(pp->brightness), double(pp->levels[0][0]), double(pp->levels[1][0]), double(pp->levels[2][0]), double(pp->levels[3][0]));
        }
    }
    return pp;
}

void UiManager::drawView(gfx::UiView& v) {
    gfx::Renderer& r = canvas_.renderer();
    canvas_.flush();
    bool post = false;
    if (const scene::PostProc* pp = panelPostProc(v)) post = r.post().beginUi(gfx::postProcState(*pp, [](const std::string&) { return gfx::TextureId{}; }));
    struct PostEnd {
        gfx::Renderer& r;
        Canvas& c;
        bool on;
        ~PostEnd() {
            if (on) c.flush(), r.post().endUi();
        }
    } postEnd{r, canvas_, post};
    if (!keepDepth_) r.device().clear(nullptr, true);
    keepDepth_ = false;
    int vx, vy, vw, vh;
    r.pictureRect(vx, vy, vw, vh);
    // C33 (GAP-002/003): a CamShot one of the panel's triggers plays moves
    // the panel's camera (splash.milo's ui_exit: exit.shot 3..63, the camera
    // from y -768 to 44 through the art: the original's PRESS START leaves
    // at the bottom from +170 ms and the screen is black by ~+770 ms; the
    // port held the title still until the cut) [C data: the trigger and the
    // shot; I: that the panel's camera follows it, from the original's
    // frames]. Panels that place their camera themselves keep theirs.
    // GD09_UISHOT_LEGACY=1: the panel's camera.
    bool shotCam = false;
    static const bool shotLegacy = SDL_getenv("GD09_UISHOT_LEGACY") != nullptr;
    if (!shotLegacy && !v.hasCameraOverride() && !v.animatedShot().empty())
        if (const auto* cs = dynamic_cast<const scene::CamShot*>(v.find(v.animatedShot())); cs && !cs->keyframes.empty()) {
            struct Scene : ShotScene {
                const gfx::UiView& v;
                explicit Scene(const gfx::UiView& view) : v(view) {}
                bool targetPoint(const scene::CamTarget& t, std::array<float, 3>& out) const override {
                    scene::Xfm x;
                    if (!parentXfm(t, x)) return false;
                    out = x.pos;
                    return true;
                }
                bool parentXfm(const scene::CamTarget& t, scene::Xfm& out) const override { return !t.object.empty() && v.worldXfm(t.object, out); }
                const scene::TransAnim* path(const std::string& name) const override { return dynamic_cast<const scene::TransAnim*>(v.find(name)); }
            } scene(v);
            v.setCameraOverride(CameraDirector::evaluate(scene, *cs, v.frame(v.animatedShot())));
            shotCam = true;
            // C12: GD09_UILOG logs the followed shot's camera about every second.
            if (static const bool shotLog = SDL_getenv("GD09_UILOG") != nullptr; shotLog) {
                static uint64_t lastLog = 0;
                const uint64_t now = SDL_GetTicks();
                if (now - lastLog >= 1000) {
                    lastLog = now;
                    const gfx::Vec3 p = v.camera().position();
                    SDL_Log("ui: shot %s frame %.2f camera %.1f %.1f %.1f", v.animatedShot().c_str(), double(v.frame(v.animatedShot())), double(p.x), double(p.y), double(p.z));
                }
            }
            static std::unordered_set<std::string> logged;
            if (SDL_getenv("GD09_UILOG") && logged.insert(v.animatedShot()).second) SDL_Log("ui: panel camera follows %s", v.animatedShot().c_str());
        }
    struct ShotEnd {
        gfx::UiView& v;
        bool on;
        ~ShotEnd() {
            if (on) v.clearCameraOverride();
        }
    } shotEnd{v, shotCam};
    r.materials().setFrame(v.camera(), v.environment(), vw, vh);
    if (float d[4]; post && v.panelDof(d)) {
        const gfx::Camera vc = v.camera();
        gfx::DofState ds = gfx::DofState::fromShot(d[0], d[1], d[2], vc.nearPlane, vc.farPlane);
        ds.minBlur = d[3];
        r.post().setUiDof(ds);
    }
    // The panel's own masks at their place in the draw order: what was drawn,
    // the mask over it, then the 3D frame again.
    v.maskNow = [&](const gfx::UiView::MaskDraw& m) {
        fillMask(canvas_, m);
        canvas_.flush();
        r.materials().setFrame(v.camera(), v.environment(), vw, vh);
    };
    v.draw(r.materials());
    v.maskNow = nullptr;
    // C59: the panel's spotlight drawer (practice_space.milo): its beams into
    // the panel PostProc's composite, as the venue's (gfx::UiView::drawSpotlights).
    if (post && !SDL_getenv("GD09_PANELBEAMS_OFF")) {  // development aid: GD09_PANELBEAMS_OFF=1 leaves them out
        canvas_.flush();
        if (const gfx::SpotlightView::Fog* f = v.drawSpotlights(r.materials(), vw, vh, r.post().worldTarget(), r.post().worldDepth())) {
            gfx::PostFx::Fog pf;
            pf.on = f->on, pf.beams = f->beams, pf.density = f->density, pf.c82x = f->c82x, pf.c82y = f->c82y, pf.c91x = f->c91x;
            r.post().setFog(pf);
        }
        r.materials().setFrame(v.camera(), v.environment(), vw, vh);
    }
    if (v.worldExtras) {
        canvas_.flush();
        v.worldExtras();
        canvas_.flush();
        r.materials().setFrame(v.camera(), v.environment(), vw, vh);
    }
    // RB's RenderDir: its texture where it shows (gfx::UiView::rendered).
    if (const gfx::UiView::Rendered& rd = v.rendered(); rd.texture.id) {
        canvas_.flush();
        const float v0 = rd.bottomUp ? 1.0f : 0.0f, v1 = 1.0f - v0;
        const Vertex a{rd.x0, rd.y0, 0, 0, v0, 255, 255, 255, 255}, b{rd.x1, rd.y0, 0, 1, v0, 255, 255, 255, 255};
        const Vertex c{rd.x1, rd.y1, 0, 1, v1, 255, 255, 255, 255}, d{rd.x0, rd.y1, 0, 0, v1, 255, 255, 255, 255};
        const Vertex quad[6] = {a, b, c, a, c, d};
        canvas_.draw(quad, 6, int(rd.texture.id), Blend::Alpha);
        canvas_.flush();
    }
    drawMasks(v);
}


void UiManager::drawMasks(const gfx::UiView& v) {
    for (const gfx::UiView::MaskDraw& m : v.masks()) fillMask(canvas_, m);
    canvas_.flush();
}

bool UiManager::drawMovieOverlay() {
    if (!current_ || splash_ >= 0) return false;
    bool any = false;
    for (PanelObj* p : current_->panels())
        if (p && p->view && p->className() != "MoviePanel" && p->name() != "meta") drawView(*p->view), any = true;
    return any;
}

void UiManager::drawSplash() {
    if (splash_ < 0 || splash_ >= int(splashViews_.size())) return;
    drawView(*splashViews_[size_t(splash_)]);
}

namespace {
// A UiView's objects as a CamShot's targets and paths.
struct UiShotScene : ShotScene {
    const gfx::UiView& v;
    explicit UiShotScene(const gfx::UiView& view) : v(view) {}
    bool targetPoint(const scene::CamTarget& t, std::array<float, 3>& out) const override {
        scene::Xfm x;
        if (!parentXfm(t, x)) return false;
        out = x.pos;
        return true;
    }
    bool parentXfm(const scene::CamTarget& t, scene::Xfm& out) const override { return !t.object.empty() && v.worldXfm(t.object, out); }
    const scene::TransAnim* path(const std::string& name) const override { return dynamic_cast<const scene::TransAnim*>(v.find(name)); }
};
}  // namespace

// The Beatles: Rock Band's menus stand inside one 3D backdrop
// (ui/background/background.milo, a BackgroundDir). A screen names its
// view (main.dta: (background_view main_1)); background.dta's setup_screen
// then places each of the screen's other panels in that view ({$bg_dir
// place_in_view $dir $view}: the view is a PanelDir of the backdrop, main_1
// scaled 0.0234 at (0.5 -79.2 -6.5)) and gives them the backdrop's camera
// [C data]. The camera at a view: the backdrop's CamShot leaving it
// (main_1_to_main_2.shot) at its start, else one coming to it at its end
// (its path main_1_to_main_2CAM.tnm stands the camera at (0.3 -129.2
// -1.45), 50 units in front of main_1) [I: which shot frames a resting
// view; the original's main menu matches it: the menu 0.64x the panel's own
// size, centred 0.57 of the half height down (ref_07_main_menu)].
// GD09_BGVIEW_LEGACY=1: each panel with its own camera, as before.
bool UiManager::backgroundView(ScreenObj* s, gfx::Camera& cam, scene::Xfm& view) {
    static const bool legacy = SDL_getenv("GD09_BGVIEW_LEGACY") != nullptr;
    if (legacy || !s) return false;
    const Value vn = s->getProp(interp_, "background_view");
    if (!vn.isText() || vn.s.empty()) return false;
    PanelObj* bg = panel("background_panel");
    if (!bg || !bg->view || !bg->view->milo()) return false;
    const gfx::UiView& bv = *bg->view;
    if (!bv.worldXfm(vn.s, view)) return false;
    const scene::CamShot* shot = nullptr;
    float frame = 0;
    const std::string out = vn.s + "_to_", in = "_to_" + vn.s + ".shot";
    for (const auto& o : bv.milo()->root().objects) {
        const auto* cs = dynamic_cast<const scene::CamShot*>(o.get());
        if (!cs || !cs->decoded || cs->keyframes.empty()) continue;
        if (o->name.rfind(out, 0) == 0) {
            shot = cs, frame = 0;
            break;
        }
        if (!shot && o->name.size() > in.size() && o->name.compare(o->name.size() - in.size(), in.size(), in) == 0) shot = cs, frame = cs->lengthFrames();
    }
    static std::unordered_set<std::string> logged;
    if (!shot) {
        if (logged.insert(vn.s).second) SDL_Log("ui: background view %s: no camera shot frames it", vn.s.c_str());
        return false;
    }
    cam = CameraDirector::evaluate(UiShotScene(bv), *shot, frame);
    if (SDL_getenv("GD09_UILOG") && logged.insert(vn.s).second) {
        const gfx::Vec3 p = cam.position();
        SDL_Log("ui: background view %s: %s frame %.0f, camera at %.2f %.2f %.2f fov %.3f; view at %.2f %.2f %.2f", vn.s.c_str(), shot->name.c_str(), double(frame), double(p.x),
                double(p.y), double(p.z), double(cam.yFov), double(view.pos[0]), double(view.pos[1]), double(view.pos[2]));
    }
    return true;
}

void UiManager::drawPanels(ScreenObj* s, bool outgoing) {
    if (!s) return;
    gfx::Camera bgCam;
    scene::Xfm bgView;
    bool bgOn = backgroundView(s, bgCam, bgView);
    // A screen without a background_view (main.dta's popups: TRAINING,
    // OPTIONS, EXTRAS) leaves the backdrop where the last one put it:
    // background.dta setup_screen only acts on a screen that has one [C
    // data]; its own panels keep their cameras.
    bool placeOthers = bgOn;
    if (bgOn) lastBgCam_ = bgCam, haveLastBgCam_ = true;
    else if (haveLastBgCam_ && !SDL_getenv("GD09_BGVIEW_LEGACY")) bgOn = true, bgCam = lastBgCam_;
    PanelObj* bgPanel = bgOn ? panel("background_panel") : nullptr;
    // A panel placed in the view: the backdrop's camera seen from the
    // panel's own space (the view's inverse, then the camera).
    auto placed = [&](PanelObj* p) {
        if (!bgOn || !p->view || p->view->hasCameraOverride() || p->name() == "meta" || p->name() == "helpbar") return false;
        if (p == bgPanel) {
            p->view->setCameraOverride(bgCam);
        } else if (!placeOthers) {
            return false;
        } else {
            gfx::Camera c = bgCam;
            c.world = gfx::toMat4(bgView).inverseAffine() * bgCam.world;
            p->view->setCameraOverride(c);
        }
        return true;
    };
    // The screens below a pushed one draw first [I: GH2 draws the stack].
    if (s == current_)
        for (ScreenObj* below : stack_)
            if (below != s)
                for (PanelObj* p : below->panels())
                    if (p->up && p->showing && !s->hasPanel(p)) p->draw();
    // Development aid: GD09_HIDE_PANELS=a,b leaves those panels undrawn.
    static const std::string hidden = SDL_getenv("GD09_HIDE_PANELS") ? "," + std::string(SDL_getenv("GD09_HIDE_PANELS")) + "," : "";
    for (PanelObj* p : s->panels()) {
        if (!p->up && !outgoing) continue;
        if (!p->showing) continue;
        if (!hidden.empty() && hidden.find("," + p->name() + ",") != std::string::npos) continue;
        // C37 (GAP-013): GD09_HITCHLOG=<ms> names the panels slow to draw.
        static const int hitchMs = SDL_getenv("GD09_HITCHLOG") ? std::atoi(SDL_getenv("GD09_HITCHLOG")) : 0;
        const uint64_t t0 = hitchMs > 0 ? SDL_GetTicksNS() : 0;
        const bool isPlaced = placed(p);
        // C12 (r7 1.3): a panel placed in the view (not the backdrop itself)
        // has its directory transform replaced by the view's world.
        const bool inView = isPlaced && p != bgPanel && placeOthers;
        if (inView) p->view->setPlacedInView(true);
        p->draw();
        if (inView) p->view->setPlacedInView(false);
        if (isPlaced) p->view->clearCameraOverride();
        if (hitchMs > 0 && SDL_GetTicksNS() - t0 > uint64_t(hitchMs) * 250'000ull)
            SDL_Log("hitch: panel %s draw %.1f ms", p->name().c_str(), double(SDL_GetTicksNS() - t0) / 1e6);
    }
}

void UiManager::draw() {
    if (headless_) return;
    // RB's fade through black (the fx panel's fade.mnm, main.dta fade_out /
    // fade_in): the walks' black-frame probe leaves those frames out.
    PanelObj* fx = panel("fx");
    // C27: the fx panel is drawn over every screen once a fade has run (updateFx).
    const bool fxDrawn = fx && fx->loaded && fx->view && fxUsed_ && !SDL_getenv("GD09_FXFADE_LEGACY");
    Canvas::expectBlack = fx && (fx->up || fxDrawn) && fx->view && fx->view->frame("fade.mnm") < 24.9f;
    if (splash_ >= 0) {
        drawSplash();
    } else {
        drawPanels(current_, phase_ == Phase::Out);
        if (fxWarmStage_ > 0) {
            // C29: the new screen's first frame (its slow one) went under the
            // black; the fade in starts on the next.
            fxWarmStage_ = 0;
            if (fx && fx->getProp(interp_, "in_transition").truthy()) callScript(fx, "fade_in");
        }
        // Rock Band 2's help bar over every screen that has a config (updateHelpbar).
        if (PanelObj* hb = panel("helpbar"); hb && hb->loaded && !(current_ && current_->hasPanel(hb)))
            if (bool slots = false; rb2Helpbar(*this, nullptr, &slots) && slots) hb->draw();
        drawGamepadsButton();
        drawCustomSongsHint();  // the Quick Play "CUSTOM SONGS" pill (additive songs)
        if (fxDrawn && !(current_ && current_->hasPanel(fx))) {
            const bool shown = fx->showing;
            fx->showing = true;
            fx->draw();
            fx->showing = shown;
        }
    }
    canvas_.flush();
    if (text_) text_->collect();
    warmNextScreens();
}

void UiManager::warmNextScreens() {
    static const bool legacy = SDL_getenv("GD09_UIWARM_LEGACY") != nullptr;
    if (legacy || headless_ || !current_ || splash_ >= 0 || !cache_) return;
    if (warmFor_ != current_) {
        // The screens the current screen and its panels name anywhere in
        // their definitions, and their panels' milos not loaded yet.
        warmFor_ = current_;
        warmQueue_.clear(), warmAt_ = 0, warmTex_.clear(), warmTexAt_ = 0;
        std::unordered_set<std::string> seen;
        std::vector<ScreenObj*> next;
        std::function<void(const DataNode&, int)> scan = [&](const DataNode& n, int depth) {
            if (depth > 64) return;
            if (n.isText() && n.s.size() > 7 && n.s.compare(n.s.size() - 7, 7, "_screen") == 0 && seen.insert(n.s).second)
                if (ScreenObj* sc = screen(n.s); sc && sc != current_) next.push_back(sc);
            for (const DataNode& c : n.children) scan(c, depth + 1);
        };
        if (current_->typeDef()) scan(*current_->typeDef(), 0);
        for (PanelObj* p : current_->panels())
            if (p->typeDef()) scan(*p->typeDef(), 0);
        // And the screens those name (the title's PRESS START goes through
        // first_time_autoload_screen, shown for no time, to main_screen).
        for (size_t i = 0, n = next.size(); i < n; ++i) {
            if (next[i]->typeDef()) scan(*next[i]->typeDef(), 0);
            for (PanelObj* p : next[i]->panels())
                if (p->typeDef()) scan(*p->typeDef(), 0);
        }
        std::unordered_set<std::string> queued;
        for (ScreenObj* sc : next)
            for (PanelObj* p : sc->panels()) {
                const std::string path = p->loaded ? p->path : p->staticArkPath();
                if (path.empty() || path.rfind("world/", 0) == 0 || !data_.exists(path) || !queued.insert(path).second) continue;
                warmQueue_.push_back(path);
            }
        if (const char* l = SDL_getenv("GD09_UILOG"); l && *l && *l != '0' && !warmQueue_.empty())
            SDL_Log("ui: warming %zu milos of the screens %s names", warmQueue_.size(), current_->name().c_str());
        return;  // the screen's own first frame drew this frame
    }
    // About 6 ms a frame (also while the screen fades out, as the original
    // loads the next one): one milo read, or textures up to the budget.
    const uint64_t t0 = SDL_GetTicksNS(), budget = 6'000'000ull;
    while (SDL_GetTicksNS() - t0 < budget) {
        if (warmTexAt_ < warmTex_.size()) {
            cache_->texture(static_cast<const scene::Tex*>(warmTex_[warmTexAt_++]));
            continue;
        }
        if (warmAt_ >= warmQueue_.size()) return;
        try {
            scene::Milo& m = library_->load(warmQueue_[warmAt_++]);
            warmTex_.clear(), warmTexAt_ = 0;
            m.root().forEach([&](scene::Object& o) {
                if (const auto* t = o.as<scene::Tex>()) warmTex_.push_back(t);
            });
        } catch (const std::exception&) {
        }
        return;  // a milo read is the frame's share
    }
}

bool UiManager::loadSave(int& result) {
    bool corrupt = false;
    if (save_->read(career_, corrupt)) {
        campaign::unlockGlitches(*this);  // an older Glitches band (or one just added) gets everything
        result = 0;
        return true;
    }
    result = corrupt ? macroInt("kMCCorrupt", -105) : macroInt("kMCFileNotFound", -301);
    return false;
}

void UiManager::persistOptions() {
    Career file;
    bool corrupt = false;
    if (!save_->read(file, corrupt) && corrupt) return;  // never over a save that does not read
    file.options.lefty = career_.options.lefty;
    file.options.syncOffsetMs = career_.options.syncOffsetMs;
    file.rbOptions = career_.rbOptions;
    std::string error;
    if (!save_->write(file, error)) SDL_Log("save options: %s", error.c_str());
}

void UiManager::readSavedOptions() {
    Career file;
    bool corrupt = false;
    if (!save_->read(file, corrupt)) return;
    career_.options.lefty = file.options.lefty;
    career_.options.syncOffsetMs = file.options.syncOffsetMs;
    career_.rbOptions = file.rbOptions;
}

}  // namespace ui
