// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The game's script objects: the game panel (GamePanel + GameConfig
// 0x822B8B18), gamecfg (modes.dta), the players' configs, player0 / player1
// / band (the results), beatmatch, and the track and HUD panels over the
// program's track and HUD (UiHost).
#include "render/tutorial_tv.h"
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>

#include "game/band_performer.h"
#include "game/player.h"
#include "game/song_db.h"
#include "input/input.h"
#include "scene/ui_styles.h"
#include "ui/campaign.h"
#include "ui/char_select.h"
#include "ui/natives.h"
#include "ui/ui_host.h"
#include "ui/ui_objects.h"

namespace ui {

namespace {
// config/scoring.dta (star_ratings (symbols (* ** *** **** ***** 66666
// 77777))) [C data]: the label text of n stars, n >= 1 (the stars font
// draws '*' as a star, '6' / '7' as the gold ones); none for 0 [I: the
// index rule of the native, not read].
std::string starSymbol(ui::UiManager& ui, int stars) {
    if (stars <= 0) return "";
    static const std::vector<std::string> fallback{"*", "**", "***", "****", "*****", "66666", "77777"};
    std::vector<std::string> symbols = fallback;
    if (const DataNode* boot = ui.bootTree())
        if (const DataNode* sr = boot->find("star_ratings"))
            if (const DataNode* sy = sr->find("symbols"); sy && sy->children.size() > 1) {
                symbols.clear();
                for (size_t k = 1; k < sy->children.size(); ++k) {
                    const DataNode& e = sy->children[k];  // 66666 reads as a number
                    symbols.push_back(e.type == DataNode::Type::Int ? std::to_string(e.i) : e.s);
                }
            }
    return symbols.empty() ? std::string() : symbols[size_t(std::min<int>(stars, int(symbols.size())) - 1)];
}
}  // namespace

namespace {

std::string nameOf(const Value& v) { return v.type == Value::Type::Object && v.object ? v.object->name() : v.str(); }
int intArg(const std::vector<Value>& a, size_t i, int def = 0) { return i < a.size() && a[i].isNumber() ? a[i].integerValue() : def; }

class GamePanelObj;
GamePanelObj* gGame = nullptr;

// A local pad that can play: player 1's keyboard always, a connected pad,
// or one the tests give an instrument (GD09_INSTRUMENT's list, app.cpp
// controllerType) [I: the port's devices].
bool padPresent(UiManager& ui, int pad) {
    if (pad == 0 || ui.host().padConnected(pad)) return true;
    if (const char* e = SDL_getenv("GD09_INSTRUMENT")) {
        int n = 1;
        for (const char* c = e; *c; ++c) n += *c == ',';
        return pad < n;
    }
    return false;
}

const char* instrumentOf(int controllerType) { return controllerType == 0 ? "drum" : controllerType == 2 ? "vocals" : "guitar"; }

// RB2's BandUser get_gameplay_options (pause.dta lefty_flip, the vocal
// style): the lefty flag is the options object's per player (so the game
// applies it as the options screen's) [I: GameplayOptions not read].
class GameplayOptionsObj : public ScriptObject {
public:
    GameplayOptionsObj(int index) : ScriptObject("gameplay_options" + std::to_string(index), "GameplayOptions"), i_(index) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "get_lefty") return r = in.send("options", "get_lefty", {Value::integer(i_)}, false), true;
        if (msg == "set_lefty") return in.send("options", "set_lefty", {Value::integer(i_), Value::integer(!args.empty() && args[0].truthy() ? 1 : 0)}, false), true;
        if (msg == "get_vocal_style") return r = Value::integer(vocalStyle_), true;
        if (msg == "set_vocal_style") return vocalStyle_ = intArg(args, 0), true;
        // Audit 3 batch 5 (A3-009): options_vocal.dta's MIC SENSITIVITY /
        // MIC VOLUME sliders (12 steps) read get_mic_gain / get_vocal_volume;
        // unhandled they read 0 and both knobs sat at the left end.
        if (msg == "get_mic_gain") return r = Value::integer(micGain_), true;
        if (msg == "set_mic_gain") return micGain_ = intArg(args, 0), true;
        if (msg == "get_vocal_volume") return r = Value::integer(vocalVolume_), true;
        if (msg == "set_vocal_volume") return vocalVolume_ = intArg(args, 0), true;
        return false;
    }

private:
    int i_;
    // Audit 3 batch 5 (A3-008 / A3-009): a fresh profile's values. The
    // original shows "Scrolling" (kVocalStyleScrolling 1, macros.dta), the
    // MIC SENSITIVITY knob at 4 of 0..11 (x 752 on the track 678..880 = 0.366
    // = 4/11) and MIC VOLUME at the right end (11) [I: measured,
    // fa/sbs/nA_options_vocal_audio.jpg]. GD09_VOCALOPTS_LEGACY=1: 0, 0, 0.
    static bool legacy() { return SDL_getenv("GD09_VOCALOPTS_LEGACY") != nullptr; }
    int vocalStyle_ = legacy() ? 0 : 1;
    int micGain_ = legacy() ? 0 : 4;
    int vocalVolume_ = legacy() ? 0 : 11;
};

// {game get_player_config n}: the character, guitar, difficulty a player chose.
class PlayerConfigObj : public ScriptObject {
public:
    PlayerConfigObj(UiManager& ui, int index) : ScriptObject("player_config" + std::to_string(index), "PlayerConfig"), ui_(ui), i_(index) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        Session::PlayerCfg& p = ui_.session().players[size_t(i_)];
        r = Value::integer(0);
        if (msg == "set_difficulty") {
            // An int (kDifficulty*) or, from the two-player difficulty panels'
            // set_selection, the symbol easy / medium / hard / expert [I].
            int d = intArg(args, 0, 1);
            if (!args.empty() && !args[0].isNumber())
                for (int k = 0; k < 4; ++k)
                    if (nameOf(args[0]) == difficultySym(k)) d = k;
            return p.difficulty = std::clamp(d, 0, 3), true;
        }
        if (msg == "get_difficulty" || msg == "difficulty") return r = Value::integer(p.difficulty), true;
        // {$pcfg score} (endgame.dta, head to head): the player's score [I].
        if (msg == "score") {
            const Player* pl = ui_.host().gamePlayer(i_);
            return r = Value::integer(pl ? long(pl->score()) : 0), true;
        }
        if (chars::playerConfigNative(ui_, p, msg, args, r)) return true;
        if (msg == "set_track_type") {
            // An int (kTrack*) or the instrument's symbol (tour_solo.dta: {$pcfg
            // set_track_type {$char get_instrument}}) [C data].
            if (!args.empty() && !args[0].isNumber()) {
                const std::string sym = nameOf(args[0]);
                p.trackType = sym == "drum" ? 0 : sym == "bass" ? 1 : sym == "vocals" ? 3 : 2;
                return true;
            }
            return p.trackType = intArg(args, 0), true;
        }
        if (msg == "get_track_type") return r = Value::integer(p.trackType), true;
        // Rock Band's PlayerConfig messages (ui/*.dta): RB's track types are
        // kTrackDrum 0, kTrackBass 1, kTrackGuitar 2, kTrackVocals 3 [C data: macros.dta].
        if (msg == "player_num") return r = Value::integer(i_), true;
        // The Beatles' users ($user is_local, ui.dta SELECT_MSG's menu sound):
        // the port's players are local [I].
        if (msg == "is_local") return r = Value::integer(1), true;
        // global.dta play_instr_sfx_impl: {$user connected_controller_sym}
        // (button_select_<sym>), as get_controller_sym of the connected type.
        if (msg == "connected_controller_sym") {
            const int t = ui_.host().controllerType(p.padnum >= 0 ? p.padnum : i_);
            return r = Value::symbol(t == 0 ? "drum" : t == 2 ? "vocals" : "guitar"), true;
        }
        // RB's PlayerConfig player: the player's Player object (endgame.dta
        // {{$pcfg player} notes_hit_fraction}, longest_streak, score).
        if (msg == "player") {
            if (ScriptObject* po = in.findObject("player" + std::to_string(i_))) return r = Value::obj(po), true;
            return r = Value::integer(i_), true;
        }
        if (msg == "is_local_player" || msg == "is_participating") return r = Value::integer(ui_.session().joined(i_) ? 1 : 0), true;
        // has_char (matchmaking_band.dta): a character chosen for the player.
        if (msg == "has_char") return r = Value::integer(p.hasChar ? 1 : 0), true;
        if (msg == "get_track_sym") {
            static const char* const kTracks[] = {"drum", "bass", "guitar", "vocals", "none"};
            return r = Value::symbol(kTracks[std::clamp(p.trackType, 0, 4)]), true;
        }
        // The controller: kControllerDrum 0, kControllerGuitar 1, kControllerVocals 2 [C data: macros.dta].
        if (msg == "get_controller_sym") return r = Value::symbol(p.controllerType == 0 ? "drum" : p.controllerType == 2 ? "vocals" : "guitar"), true;
        if (msg == "get_controller_type") return r = Value::integer(p.controllerType), true;
        if (msg == "set_controller_type") return p.controllerType = intArg(args, 0, 1), true;
        // RB2's BandUser connected_controller_type / get_pad_num (training.dta
        // player_on_instrument, options.dta SET_UP_GAMERTAG): the type of the
        // controller on the player's pad (the host's, as the controller
        // select's) [I, C12].
        if (msg == "connected_controller_type") return r = Value::integer(ui_.host().controllerType(p.padnum >= 0 ? p.padnum : i_)), true;
        if (msg == "get_pad_num") return r = Value::integer(p.padnum >= 0 ? p.padnum : i_), true;
        if (msg == "get_difficulty_sym") return r = Value::symbol(difficultySym(p.difficulty)), true;
        if (msg == "get_char") {
            // A character object; until the player has one, the stand-in of
            // the player's controller (ui/rb_natives.cpp, M6) [I].
            ScriptObject* c = in.findObject(p.character);
            if (!c) c = in.findObject(std::string("prefab_") + (p.controllerType == 0 ? "drum" : p.controllerType == 2 ? "vocals" : "guitar"));
            return r = c ? Value::obj(c) : Value::integer(0), true;
        }
        if (msg == "set_char") {
            // A character object, or 0 (the lobby's release_char): none.
            const bool none = args.empty() || (args[0].type != Value::Type::Object && (args[0].isNumber() || args[0].str().empty()));
            p.character = none ? std::string() : nameOf(args[0]);
            p.hasChar = !none;
            return true;
        }
        // RB's ui waiting state (meta_loading.dta: kUIWaitPreAutosave until the autosave) [C data].
        if (msg == "set_ui_waiting") return uiWaiting_ = args.empty() ? Value::integer(0) : args[0], true;
        if (msg == "ui_waiting") return r = uiWaiting_, true;
        if (msg == "is_ready") return r = Value::integer(ready_ ? 1 : 0), true;
        if (msg == "set_ready") {
            ready_ = !args.empty() && args[0].truthy();
            // Every local player ready: the session's sinks start loading
            // (tour_solo.dta: session add_sink, then start_loading_msg) [I: the
            // session's own check is not read].
            if (ready_) in.send("session", "check_ready", {}, false);
            return true;
        }
        // The player with no profile signed in: "Player 1" (the reference
        // captures' part select, pause and song intro; C17).
        // On tour (RB2, a band chosen), the player's rocker's name: the
        // original's tour seldiff shows "Ady", the rocker made (C26).
        if (msg == "intro_name" && i_ == 0 && !SDL_getenv("GD09_STORYNAME_LEGACY") && ui_.interp().findObject("story") &&
            ui_.interp().send("gamemode", "in_mode", {Value::symbol("story")}, false).truthy())
            return r = Value::string(beatlesProfileName()), true;  // C13 (see below)
        if (msg == "intro_name") {
            const auto& pl = ui_.session().players[size_t(i_)];
            if (pl.hasChar && ui_.interp().findObject("tour"))
                if (ScriptObject* c = ui_.interp().findObject(pl.character))
                    if (const Value band = ui_.interp().send("tour", "band", {}, false); band.object) {
                        const std::string n = ui_.interp().send(c, "get_char_name", {}).str();
                        if (!n.empty()) return r = Value::string(n), true;
                    }
            return r = Value::string("Player " + std::to_string(i_ + 1)), true;
        }
        // RB2's BandUser names (charcreator_gender_panel: {$user get
        // player_name}; the band select's char_name / get_user_name): the
        // player's intro name, its character's name (C26) [I].
        // C13: in story the first player is the signed-in local profile:
        // its name on the lobby, the track's badge and the results (xref2
        // 44 "Audit"). GD09_STORYNAME_LEGACY=1: "Player 1".
        if ((msg == "get" && !args.empty() && args[0].str() == "player_name") || msg == "get_user_name" || msg == "user_name" || msg == "intro_name")
            if (i_ == 0 && !SDL_getenv("GD09_STORYNAME_LEGACY") && ui_.interp().findObject("story") &&
                ui_.interp().send("gamemode", "in_mode", {Value::symbol("story")}, false).truthy())
                return r = Value::string(beatlesProfileName()), true;
        if ((msg == "get" && !args.empty() && args[0].str() == "player_name") || msg == "get_user_name" || msg == "user_name")
            return r = Value::string("Player " + std::to_string(i_ + 1)), true;
        // RB2's BandUser name checks (tour_band_create_panel accept:
        // {{{tour band} get_owner} is_band_name_unique <name>}): the port's
        // profile has no other band of that name [I] (C26).
        if (msg == "is_band_name_unique" || msg == "is_char_name_unique") return r = Value::integer(1), true;
        // C37 (GAP-029): tour / shop / endgame achievements ({$user
        // can_get_achievements} before {achievements submit ...}): the port's
        // signed-in profile may [I: the submit is a stub].
        if (msg == "can_get_achievements") return r = Value::integer(1), true;
        if (msg == "get_user_num") return r = Value::integer(i_), true;  // C37: the local user's number, the player's
        if (msg == "set_char_name_dirty") return r = Value::integer(0), true;
        // A local user's net UI state is the screens' (net_sync set_ui_state:
        // meta_loading.dta check_waiting waits for kNetUI_PreAutoSave) [I] (C26).
        if (msg == "get_net_ui_state") return r = ui_.interp().send("net_sync", "get_ui_state", {}, false), true;
        if (msg == "char_name") {
            ScriptObject* c = ui_.session().players[size_t(i_)].hasChar ? ui_.interp().findObject(ui_.session().players[size_t(i_)].character) : nullptr;
            return r = c ? ui_.interp().send(c, "get_char_name", {}) : Value::string(""), true;
        }
        if (msg == "get_gameplay_options") return r = Value::obj(&options_), true;
        // The Beatles' BandUser (seldiff.dta): ready to load once the
        // difficulty is chosen (check_ready_to_start_loading), the track's
        // icon, the hardcore icon level (none), the preferred score type
        // [C data: the messages; I: the answers].
        if (msg == "set_ready_to_load") return ready_ = !args.empty() && args[0].truthy(), true;
        if (msg == "is_ready_to_load") return r = Value::integer(ready_ ? 1 : 0), true;
        if (msg == "get_track_icon") {
            static const char* const kIcons[] = {"D", "B", "G", "V", "G"};
            return r = Value::string(kIcons[std::clamp(p.trackType, 0, 4)]), true;
        }
        if (msg == "get_hardcore_icon_level") return r = Value::integer(0), true;
        if (msg == "get_preferred_score_type") return r = Value::integer(preferredScore_), true;
        if (msg == "set_preferred_score_type") {
            preferredScore_ = intArg(args, 0, 2);
            // Card C6: kScoreHarmony (4, config/macros.dta) plays the harmonies.
            if (!SDL_getenv("GD09_HARMSELECT_LEGACY")) ui_.session().players[size_t(i_)].harmony = preferredScore_ == 4;
            return true;
        }
        return false;
    }

private:
    UiManager& ui_;
    int i_;
    GameplayOptionsObj options_{i_};
    int preferredScore_ = 2;  // kScoreGuitar
    bool ready_ = false;  // RB: the difficulty is chosen (seldiff.dta set_ready) [I: kept here, not in the session]
    Value uiWaiting_ = Value::integer(0);
};

// {game get_bank_loader} reset, {game video_provider} get_video_file.
class SmallObj : public ScriptObject {
public:
    using ScriptObject::ScriptObject;
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "reset") return true;
        if (msg == "get_video_file") {
            // store.dta's video items: video2 wg.wmv, video3 hmx.wmv (bonus_material_screen) [C data].
            const std::string v = args.empty() ? "" : args[0].str();
            r = Value::string(v == "video2" ? "wg.wmv" : v == "video3" ? "hmx.wmv" : "");
            return true;
        }
        return false;
    }
};

// The songs.dta entries (caption, venue) the game panel reads.
const DataNode* songEntry(UiManager& ui, const std::string& song) {
    static DataNode songs;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        try {
            songs = scene::loadPlainDta(ui.data(), "songs/gen/songs.dtb");
        } catch (const std::exception&) {
        }
    }
    return songs.find(song);
}

}  // namespace

std::vector<std::string> songInstruments(UiManager& ui, const std::string& song) {
    std::vector<std::string> out;
    const DataNode* e = songEntry(ui, song);
    if (!e) return out;
    const DataNode* block = e->find(gameCfgValue(ui, "song_block").str());
    if (!block) block = e->find("song");
    const DataNode* tracks = block ? block->find("tracks") : nullptr;
    const DataNode* list = tracks && tracks->children.size() > 1 && tracks->children[1].isList() ? &tracks->children[1] : nullptr;
    if (list)
        for (const DataNode& t : list->children)
            if (t.isList() && !t.children.empty() && t.children[0].isText()) out.push_back(t.children[0].s);
    return out;
}

int trackTypeOf(const std::string& instrument) { return instrument == "bass" ? 0 : instrument == "rhythm" ? 1 : 2; }

namespace {
// get_track_sym (0x822BDDC0): the instrument player `p` plays.
Value trackSym(UiManager& ui, int p) {
    const Session::PlayerCfg& c = ui.session().players[size_t(p)];
    const std::vector<std::string> inst = songInstruments(ui, ui.session().song);
    if (c.track >= 0 && c.track < int(inst.size())) return Value::symbol(inst[size_t(c.track)]);
    return Value::symbol(c.trackType == 0 ? "bass" : c.trackType == 1 ? "rhythm" : "guitar");
}
}  // namespace

const char* difficultySym(int d) {
    static const char* const k[4] = {"easy", "medium", "hard", "expert"};
    return k[std::clamp(d, 0, 3)];
}

int songInfoIndex(UiManager& ui, const std::string& song) {
    const auto& songs = ui.host().songs();
    for (size_t i = 0; i < songs.size(); ++i)
        if (songs[i].id == song) return int(i);
    return -1;
}

Value gameCfgValue(UiManager& ui, const std::string& key) {
    Session& s = ui.session();
    if (auto it = s.cfgSet.find(key); it != s.cfgSet.end()) return it->second;
    if (key == "mode") return Value::symbol(s.mode);
    const DataNode* modes = ui.modes();
    // Beatles (config/modes.dta): a mode's (parent_mode m) chain is read
    // before (defaults) [C data: qp_coop_local > qp_coop > multisong].
    std::vector<std::string> chain{s.mode};
    for (int guard = 0; modes && guard < 8; ++guard) {
        const DataNode* mode = modes->find(chain.back());
        const DataNode* pm = mode ? mode->find("parent_mode") : nullptr;
        if (!pm || pm->children.size() < 2 || pm->children[1].type == DataNode::Type::Command) break;
        const std::string parent = ui.interp().toValue(pm->children[1]).str();
        if (parent.empty() || parent == "NULL" || parent == "0") break;
        chain.push_back(parent);
    }
    chain.push_back("defaults");
    for (const std::string& m : chain) {
        const DataNode* mode = modes ? modes->find(m) : nullptr;
        const DataNode* v = mode ? mode->find(key) : nullptr;
        if (!v || v->children.size() < 2) continue;
        if (v->children.size() > 2) {  // a handler, e.g. multi_coop's (sp_engage ...)
            std::vector<Value> list;
            for (size_t k = 1; k < v->children.size(); ++k) list.push_back(ui.interp().toValue(v->children[k]));
            return Value::list(std::move(list));
        }
        const DataNode& n = v->children[1];
        return n.type == DataNode::Type::Command ? ui.interp().eval(n) : ui.interp().toValue(n);
    }
    return Value::integer(0);
}

namespace {

// section_provider (PS2 0x0011b5b8, its methods 0x0011b920..0x0011bba8)
// [C]: the practice sections of the song, row 0 the whole song
// (full_song), row n the song's section n - 1; a row before the start
// section (set_start_section n: rows from n + 1) and a section without a
// gem of the player's chart are inactive; section_after_last names the
// section after practice_sections' end one ('' after the last or the whole
// song). Loaded for the configured song, part and difficulty when a list
// takes it (load_practice_sections 0x0011b818).
class SectionProviderObj : public ListProvider {
public:
    explicit SectionProviderObj(UiManager& ui) : ListProvider("section_provider", "SectionProvider"), ui_(ui) {}
    void load() {
        const Session& s = ui_.session();
        const std::vector<std::string> inst = songInstruments(ui_, s.song);
        const int t = s.players[0].track;
        full_ = {};
        sections_ = ui_.host().songSections(s.song, t >= 0 && t < int(inst.size()) ? inst[size_t(t)] : "guitar", s.players[0].difficulty, full_);
        full_.name = "full_song";
        startRow_ = 0;
    }
    void initData() override { load(); }
    int numData() override { return int(sections_.size()) + 1; }
    const UiHost::Section& entry(int sec) const {  // 0x0011ba20: -1 the whole song
        return sec < 0 || sec >= int(sections_.size()) ? full_ : sections_[size_t(sec)];
    }
    std::string symbol(int row) override { return entry(row - 1).name; }
    bool active(int row) override {  // 0x0011bb68
        if (row < startRow_) return false;
        return row <= 0 || entry(row - 1).hasGems;
    }
    void rows(std::vector<gfx::UiView::ListRow>& out, int selected, int& selectedRow) override {
        out.assign(size_t(numData()), {});
        for (int i = 0; i < numData(); ++i) {
            out[size_t(i)].texts["list.txt"] = ui_.localize(symbol(i));
            // RB2 (ui/resource list_practice_section.milo): the row's section.lbl [C data].
            out[size_t(i)].texts["section.lbl"] = out[size_t(i)].texts["list.txt"];
            out[size_t(i)].disabled = !active(i);
        }
        selectedRow = selected;
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "num_data") return r = Value::integer(numData()), true;
        if (msg == "get_symbol") return r = Value::symbol(symbol(intArg(args, 0))), true;
        if (msg == "is_active") return r = Value::integer(active(intArg(args, 0)) ? 1 : 0), true;
        if (msg == "set_start_section") return startRow_ = intArg(args, 0) + 1, true;
        if (msg == "init_sections") return load(), true;  // RB practice.dta
        if (msg == "get_section_start_ms") return r = Value::real(entry(intArg(args, 0, -1)).startMs), true;
        if (msg == "get_section_end_ms") return r = Value::real(entry(intArg(args, 0, -1)).endMs), true;
        if (msg == "section_after_last") {
            const Value ps = gameCfgValue(ui_, "practice_sections");
            const int last = ps.type == Value::Type::Array && ps.array && ps.array->size() > 1 ? in.evalValue((*ps.array)[1]).integerValue() : -1;
            return r = Value::symbol(last != -1 && last != int(sections_.size()) - 1 ? entry(last + 1).name : std::string()), true;
        }
        return false;
    }
    int startTick(int sec) const { return entry(sec).startTick; }

private:
    UiManager& ui_;
    std::vector<UiHost::Section> sections_;
    UiHost::Section full_;
    int startRow_ = 0;  // +0x54
};

// gamecfg practice_sections (n): the chosen section of index n (0 the
// start, 1 the end), -1 the whole song.
int practiceSection(UiManager& ui, int n) {
    const Value ps = gameCfgValue(ui, "practice_sections");
    if (ps.type != Value::Type::Array || !ps.array || int(ps.array->size()) <= n) return -1;
    return ui.interp().evalValue((*ps.array)[size_t(n)]).integerValue();
}

// GamePanel `game`: GH2's GamePanel with GameConfig's methods. Entering it
// loads the configured song through the host; its sinks get the game
// events (UiManager::gameEvent).
class GamePanelObj : public PanelObj, public SinkHolder {
public:
    GamePanelObj(UiManager& ui, const std::string& name) : PanelObj(ui, name, "GamePanel") {
        gGame = this;
        configs_[0] = std::make_unique<PlayerConfigObj>(ui, 0);
        configs_[1] = std::make_unique<PlayerConfigObj>(ui, 1);
        configs_[2] = std::make_unique<PlayerConfigObj>(ui, 2);
        configs_[3] = std::make_unique<PlayerConfigObj>(ui, 3);
        bank_ = std::make_unique<SmallObj>("bank_loader", "BankLoader");
        video_ = std::make_unique<SmallObj>("video_provider", "VideoProvider");
    }
    ~GamePanelObj() override {
        stopHolding();
        if (gGame == this) gGame = nullptr;
    }

    std::string fileName() override { return ""; }

    // GamePanel enter: the song loads (unless load_song loaded it already),
    // then the panel enters and the intro waits for the screen.
    void enter() override {
        if (!preloaded_) loadGame();
        preloaded_ = false;
        pendingBegin_ = true;
        PanelObj::enter();
    }

    void loadGame() {
        Session& s = ui.session();
        props["won"] = Value::integer(0);
        props["game_over"] = Value::integer(0);
        s.gameOver = false;
        UiHost::GameSetup setup;
        setup.song = s.song;
        setup.difficulty = s.players[0].difficulty;
        setup.autoplay = gameCfgValue(ui, "force_autoplay").truthy() || SDL_getenv("GD09_AUTOPLAY") != nullptr;
        const Career::Options& o = ui.career().options;
        setup.lefty = o.lefty[0];
        setup.syncOffsetMs = o.syncOffsetMs;
        setup.bandVolume = volume(o.bandVolumeIdx), setup.guitarVolume = volume(o.guitarVolumeIdx);
        if (ui.interp().findObject("profile_mgr"))  // RB2's options (C12): its profile's levels
            setup.bandVolume = ui.rbGain("background_volume"), setup.guitarVolume = ui.rbGain("foreground_volume"), setup.syncOffsetMs = ui.rbSyncMs();
        setup.fastIntro = getProp(ui.interp(), "fast_intro").truthy();
        // The band's look: the players' configs (0x822B7670 change_chars).
        for (size_t p = 0; p < 2; ++p) {
            Session::PlayerCfg& pc = s.players[p];
            chars::validate(ui, pc);
            setup.outfit[p] = pc.outfit, setup.guitar[p] = pc.guitar, setup.skin[p] = pc.skin;
        }
        // The endgame photo (0x822CC730): with a win_preload_panel (quick
        // play, career), one picture per player of the game.
        s.winnerPhotos.clear();
        if (!gameCfgValue(ui, "win_preload_panel").str().empty())
            for (int p = 0; p < std::max(1, gameCfgValue(ui, "num_players").integerValue()) && p < 2; ++p)
                s.winnerPhotos.push_back(chars::pickPhoto(ui, s.players[size_t(p)]));
        // The encore (0x822CA6E0 / 0x822CA5D0): GamePanel's script sets
        // [encore_unlock_check] as it enters; the native reads the same.
        const bool career = gameCfgValue(ui, "mode").str() == "career";
        encoreCheck_ = gameCfgValue(ui, "encore_fx").truthy() &&
                       (getProp(ui.interp(), "force_encore").truthy() ||
                        (career && ui.interp().send("campaign", "encore_unlock_potential", {}).truthy()));
        setup.encoreCheck = encoreCheck_;
        setup.encoreFx = wantEncoreFx();
        setup.campaignFinal = career && ui.interp().send("campaign", "final_song", {}).truthy();
        // The mode, its players, their difficulties, parts, lefty and pads.
        setup.mode = gameCfgValue(ui, "mode").str();
        setup.numPlayers = std::clamp(gameCfgValue(ui, "num_players").integerValue(), 1, 2);
        const std::vector<std::string> inst = songInstruments(ui, s.song);
        for (size_t p = 0; p < 2; ++p) {
            setup.difficulties[p] = s.players[p].difficulty;
            const int t = s.players[p].track;
            setup.parts[p] = t >= 0 && t < int(inst.size()) ? inst[size_t(t)] : std::string("guitar");
            // Rock Band: the slot's track type (seldiff.dta set_track_type:
            // kTrackDrum 0, kTrackBass 1, kTrackGuitar 2, kTrackVocals 3) [C data].
            static const char* const kRbTracks[] = {"drum", "bass", "guitar", "vocals"};
            if (const int tt = s.players[p].trackType; tt >= 0 && tt <= 3) setup.parts[p] = kRbTracks[tt];
            if (s.players[p].trackType == 3 && s.players[p].harmony) setup.parts[p] = "harmony";  // card C6
            setup.leftys[p] = o.lefty[p];
            setup.pads[p] = s.players[p].padnum;
        }
        // Rock Band's band: the session's other players, each its slot's
        // part, its difficulty, its pad (the player's number) (wave 02).
        static const char* const kRbParts[] = {"drum", "bass", "guitar", "vocals"};
        for (size_t p = 1; p < s.players.size(); ++p) {
            const Session::PlayerCfg& pc = s.players[p];
            if (!pc.participating) continue;
            const int tt = pc.trackType >= 0 && pc.trackType <= 3 ? pc.trackType : (pc.controllerType == 0 ? 0 : pc.controllerType == 2 ? 3 : 2);
            setup.rbBand.push_back({kRbParts[tt], pc.difficulty, int(p)});
        }
        // The audio block (modes.dta song_block), skip_intro and practice's
        // speed and sections (PS2 0x00106840: practice_speeds[practice_speed]
        // / 100 of the song, else sound.dta's default_speeds) [C].
        setup.songBlock = gameCfgValue(ui, "song_block").str();
        setup.skipIntro = gameCfgValue(ui, "skip_intro").truthy();
        if (setup.mode == "practice") {
            const int i = songInfoIndex(ui, s.song);
            std::vector<int> speeds = i >= 0 ? ui.host().songs()[size_t(i)].practiceSpeeds : std::vector<int>{};
            if (speeds.size() < 4) speeds = {100, 90, 80, 60};  // config/sound.dta (practice_mode (default_speeds ...)) [C data]
            const int k = std::clamp(gameCfgValue(ui, "practice_speed").integerValue(), 0, 3);
            setup.practiceSpeed = float(speeds[size_t(k)]) / 100.0f;
            if (auto* sp = dynamic_cast<SectionProviderObj*>(ui.interp().findObject("section_provider"))) {
                if (sp->numData() <= 1) sp->load();
                setup.practiceStartTick = sp->entry(practiceSection(ui, 0)).startTick;
                setup.practiceEndTick = sp->entry(practiceSection(ui, 1)).endTick;
            }
        }
        skipIntro_ = setup.skipIntro;
        props["fast_intro"] = Value::integer(0);
        clearPlayerSinks();
        resetFaders();  // music_fader back at 0 dB with the music (the mixer's volume at load)
        std::string error;
        if (!ui.host().gameLoad(setup, error)) SDL_Log("game: %s", error.c_str());
    }
    void clearPlayerSinks();

    void exit() override {
        PanelObj::exit();
        // The sinks stay (GD02-086): GamePanel's exit (0x822CC0A0) removes the
        // panel from the world's source and nothing from its own, so RESTART
        // ({game exit}, the same screen again: track_panel and hud are not
        // entered again) keeps blow_streak and peak_on / peak_off [C].
        pendingBegin_ = false;
        ui.host().gameEnd();
    }

    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        // After every game panel has entered (their sinks are in): the intro.
        if (pendingBegin_ && ui.current() && !ui.inTransition()) {
            pendingBegin_ = false;
            if (ui.host().gameLoaded()) {
                ui.host().gameBegin();
                // skip_intro (practice): intro_skip instead of the intro [I: the
                // handlers practice_panel and game.dta have for it].
                if (skipIntro_) ui.gameEvent("intro_skip", {});
                else ui.gameEvent("intro_start_msg", {Value::integer(0), Value::integer(wantEncoreFx() ? 1 : 0)});  // 0x822CCA60
                // Rock Band 2's game panel (ui/gen/game.dta) picks its intro in
                // script, pick_intro -> intro_start / intro_skip, which its sinks
                // hear (track_panel.dta's TRACK_PANEL_HANDLERS intro_start shows
                // the track) [C data; I: the native side calls it here].
                if (handler("pick_intro") && !skipIntro_) dispatch("intro_start", {});
                else if (handler("pick_intro")) dispatch("intro_skip", {});
            }
        }
    }

    static float volume(int idx) { return float(std::clamp(idx, 0, 11)) / 11.0f; }

    // want_encore_fx (0x822CA5D0): the mode's encore_fx, and force_encore or
    // an encore whose venue's encore is unlocked.
    bool wantEncoreFx() {
        if (!gameCfgValue(ui, "encore_fx").truthy()) return false;
        return getProp(ui.interp(), "force_encore").truthy() || campaign::wantEncoreFx(ui);
    }
    bool encoreCheck_ = false, skipIntro_ = false;

    void dispatch(const std::string& msg, std::vector<Value> args) {
        if (msg == "game_won_msg") props["won"] = Value::integer(1);
        if (msg == "game_won_msg" || msg == "game_lost") props["game_over"] = Value::integer(1), ui.session().gameOver = true;
        ui.callScript(this, msg, args);
        // The sinks: (object, messages) pairs; no messages means all of them.
        toSinks(msg, args);
    }

    // To the sinks that want `msg`, from a copy: a sink a handler removes or
    // deletes on the way is skipped (still in sinks_).
    void toSinks(const std::string& msg, const std::vector<Value>& args) {
        const auto sinks = sinks_;
        for (const auto& [o, msgs] : sinks) {
            if (!msgs.empty() && !msgs.count(msg)) continue;
            if (std::none_of(sinks_.begin(), sinks_.end(), [o = o](const auto& p) { return p.first == o; })) continue;
            if (auto* p = dynamic_cast<PanelObj*>(o); p && !p->up) continue;
            // As MsgSource's export: the sink's handler, then (no handler, or
            // it returned kDataUnhandled) its native one, which is the
            // world's (its crowd: CrowdAudio is a game sink, intro_start_msg
            // / game_won_msg / game_lost, 0x822DF9D8) [C].
            ui.interp().send(o, msg, args, false);
        }
    }

    // A sink deleted while held: a world loaded outside a game (Enhanced
    // Options' backdrop adds itself on enter, `{game add_sink $this}`, and
    // is freed when the screen goes) no longer gets the next game's
    // intro_start_msg (the career crash, bug-fix 5).
    void sinkDestroyed(ScriptObject* o) override { removeSink(o); }

    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        Session& s = ui.session();
        UiHost& host = ui.host();
        r = Value::integer(0);
        const auto argStr = [&](size_t i) { return i < args.size() ? nameOf(args[i]) : std::string(); };
        // The players' parts (game.dta / world_objects.dta): guitar unless co-op
        // gives player 1 the bass [I: the part pick is M10's].
        if (msg == "get_track_sym") return r = trackSym(ui, std::clamp(intArg(args, 0), 0, 1)), true;
        if (msg == "get_track_type") return r = Value::integer(s.players[size_t(std::clamp(intArg(args, 0), 0, 1))].trackType), true;
        if (msg == "get_song") return r = Value::symbol(s.song), true;
        if (msg == "set_song") return s.song = argStr(0), true;
        if (msg == "get_song_index") return r = Value::integer(s.songIndex), true;
        if (msg == "set_song_index") {
            s.songIndex = intArg(args, 0, -1);
            if (auto* p = dynamic_cast<ListProvider*>(in.findObject("song_provider")); p && s.songIndex >= 0 && s.songIndex < p->numData())
                s.song = p->symbol(s.songIndex);
            return true;
        }
        if (msg == "set_need_intro" || msg == "retain_world_bank") return true;
        // The career's venue and song (0x822B42C8 / 0x822B89B8, ui/campaign.h);
        // the song's index in song_provider's list.
        if (msg == "set_career_venue") return campaign::setCareerVenue(ui), true;
        if (msg == "set_career_song") {
            campaign::setCareerSong(ui);
            if (auto* p = dynamic_cast<ListProvider*>(in.findObject("song_provider"))) s.songIndex = p->indexOf(s.song);
            return true;
        }
        if (msg == "get_venue_index") return r = Value::integer(campaign::venueIndex(ui, s.venue)), true;
        if (msg == "set_quickplay") {
            // The song's quickplay venue (songs.dta (quickplay (venue x))),
            // when a band has opened it (0x822B86D0, campaign::quickplayVenue).
            const int i = songInfoIndex(ui, s.song);
            if (i >= 0) s.venue = campaign::quickplayVenue(ui, s.song, host.songs()[size_t(i)].venue);
            // 0x822B86D0: player 0 plays the song's (quickplay (character_outfit X)
            // (guitar G) [(guitar_skin S)]), skin `default` when none.
            const DataNode* e = songEntry(ui, s.song);
            const DataNode* q = e ? e->find("quickplay") : nullptr;
            const DataNode* co = q ? q->find("character_outfit") : nullptr;
            const DataNode* g = q ? q->find("guitar") : nullptr;
            const DataNode* sk = q ? q->find("guitar_skin") : nullptr;
            if (co && co->children.size() > 1) chars::setCharacter(ui, s.players[0], co->textAt(1), false);
            if (g && g->children.size() > 1) chars::setGuitar(ui, s.players[0], g->textAt(1), sk && sk->children.size() > 1 ? sk->textAt(1) : "default", false);
            return true;
        }
        if (msg == "get_venue") return r = Value::symbol(s.venue), true;
        if (msg == "set_venue") return s.venue = argStr(0), true;
        if (msg == "get_player_config" || msg == "get_participant_config") return r = Value::obj(configs_[size_t(std::clamp(intArg(args, 0), 0, 3))].get()), true;
        // C37 (GAP-029): lose.dta / complete.dta / tour.dta retry ({game
        // send_restart_game_net_msg} before {game_restart}): no remote players [I].
        if (msg == "send_restart_game_net_msg") return true;
        if (msg == "set_player_slot_num" || msg == "get_player_num_from_slot_num" || msg == "get_slot_num_from_player_num" ||
            msg == "get_instrument_from_controller" || msg == "get_controller_type_from_controller")
            return r = in.send("gamecfg", msg, args), true;
        // can_local_player_join (the band lobby's join): not in the session
        // yet, the lobby open and room among the mode's max_local_players [I:
        // RB's Game::CanLocalPlayerJoin not read].
        if (msg == "can_local_player_join") {
            const int n = intArg(args, 0, -1);
            const bool ok = n >= 0 && n < 4 && !s.joined(n) && props.count("joining_allowed") && props["joining_allowed"].truthy() &&
                            s.numJoined() < std::max(1, gameCfgValue(ui, "max_local_players").integerValue());
            return r = Value::integer(ok ? 1 : 0), true;
        }
        // Game joining_allowed (the band lobby's enter): its session starts
        // empty (main_panel's session clear before it) [C data: matchmaking_band.dta].
        // RB2: set_joining_allowed <bool> (matchmaking.dta enter) [C data]: the same (C26).
        if (msg == "set_joining_allowed") {
            std::vector<Value> a{Value::symbol("joining_allowed"), args.empty() ? Value::integer(0) : args[0]};
            handleNative(in, "set", a, r);
            return r = Value::integer(0), true;
        }
        if (msg == "set" && args.size() >= 2 && args[0].str() == "joining_allowed" && args[1].truthy() && !s.lobby) {
            s.lobby = true;
            for (Session::PlayerCfg& pc : s.players) pc.participating = false, pc.slot = -1;
            s.cfgSet["leader_num"] = Value::integer(-1);
        }
        // RB: one local player participates (the band modes: M7) [I].
        if (msg == "get_num_participants") return r = in.send("session", "num_players", {}), true;
        if (msg == "has_participating_guitar_controller") {
            for (int n = 0; n < 4; ++n)
                if (ui.session().joined(n) && ui.session().players[size_t(n)].controllerType == 1) return r = Value::integer(1), true;
            return true;
        }
        if (msg == "get_player_num_from_slot_num") return r = Value::integer(intArg(args, 0)), true;  // [I] slot n is player n
        if (msg == "is_player_participating") {
            return r = Value::integer(ui.session().joined(intArg(args, 0)) ? 1 : 0), true;
        }
        // RB's game panel queries (ui/game.dta, loading.dta) [I where noted].
        if (msg == "lost") return r = Value::integer(ui.host().songLostForUi() ? 1 : 0), true;
        // RB2's users (BandUser) are the player configs: {game foreach_user $u ...},
        // {game foreach_local_user $u ...} (meta_loading.dta, game.dta) [C data] (C26).
        if (msg == "foreach_user" || msg == "foreach_local_user") return handleNative(in, "foreach_player_config", args, r);
        if (msg == "foreach_local_player" || msg == "foreach_local_player_config" || msg == "foreach_player_config") {
            // $var bound to player 0's object (the player, or its config) [I: one local player].
            std::string var = args.empty() ? std::string() : args[0].str();
            if (!var.empty() && var[0] == '$') var = var.substr(1);
            const Value saved = in.var(var);
            // Every player in the session (player 0, and the band's) [I: RB's order].
            for (int n = 0; n < 4; ++n) {
                if (!ui.session().joined(n)) continue;
                ScriptObject* who = msg == "foreach_local_player" ? in.findObject("player" + std::to_string(n)) : configs_[size_t(n)].get();
                if (!who) continue;
                in.var(var) = Value::obj(who);
                for (size_t k = 1; k < args.size(); ++k) r = in.evalValue(args[k]);
            }
            in.var(var) = saved;
            return true;
        }
        if (msg == "get_venue_dir") {
            // The venue's kind folder (world/<kind>/<venue>): small_club_06 -> small_club [C data: world/].
            std::string v = in.send(this, "get_venue", {}, false).str();
            const size_t us = v.rfind('_');
            return r = Value::symbol(us != std::string::npos ? v.substr(0, us) : v), true;
        }
        // The band name generator's AI (BandNameAI) is not there [I].
        if (msg == "is_advanced_band_name_ai_active") return r = Value::integer(0), true;
        if (msg == "get_player") return r = Value::obj(in.findObject("player" + std::to_string(std::clamp(intArg(args, 0), 0, 3)))), true;
        if (msg == "is_game_over") return r = Value::integer(props.count("game_over") && props["game_over"].truthy() ? 1 : 0), true;
        // C13: {game can_pause} (game.dta on_button_held): yes [I: RB's own
        // (the intro, a net game) not read]; unanswered it read 0 and a
        // mic player's Start never paused. GD09_CANPAUSE_LEGACY=1: unanswered.
        if (msg == "can_pause" && !SDL_getenv("GD09_CANPAUSE_LEGACY")) return r = Value::integer(1), true;
        // reset_config (main_panel enter): the players' lobby state goes [I: RB's PlayerConfig reset not read].
        if (msg == "reset_config") {
            for (Session::PlayerCfg& pc : s.players) pc.hasChar = false, pc.slot = -1;
            return r = Value::integer(0), true;
        }
        if (msg == "load_all_chars" || msg == "load_crowd_audio" || msg == "unload_crowd_audio")
            return r = Value::integer(0), true;
        // The solo modes' score to the profile: RB's saves are M7 (GD09-009).
        if (msg == "submit_solo_song_score") return in.onStub("game", msg, Value::integer(0)), r = Value::integer(0), true;
        if (msg == "get_difficulty") return r = Value::integer(s.players[size_t(std::clamp(intArg(args, 0), 0, 1))].difficulty), true;
        if (msg == "get_difficulty_sym")
            return r = Value::symbol(difficultySym(s.players[size_t(std::clamp(intArg(args, 0), 0, 1))].difficulty)), true;
        // GameConfig passes the look to player 0's config (0x822BDDC0).
        if (chars::playerConfigNative(ui, s.players[0], msg, args, r)) return true;
        // is_multiple_controllers (0x822B4248): more than one pad connected.
        // The port's keyboard plays two with its split layout (P2 on H J K L
        // ;, N / M, B, O: input/input.h), so two players are always
        // possible [I: the port's choice].
        if (msg == "is_multiple_controllers") return r = Value::integer(1), true;
        // is_playing (band_objects.dta's coda, ui/game.dta): a song loaded and
        // its clock between its start and its end [I: RB's Game::IsPlaying not read].
        if (msg == "is_playing") {
            const double t = ui.host().gameTimeMs();
            return r = Value::integer(ui.host().gameLoaded() && t >= 0 && t < ui.host().songDurationMs() ? 1 : 0), true;
        }
        // multiplayer: num_players > 1; multiplayer_vs (0x822B37F8): and the mode's competitive [C].
        if (msg == "multiplayer" || msg == "multiplayer_vs")
            return r = Value::integer(gameCfgValue(ui, "num_players").integerValue() > 1 &&
                                      (msg == "multiplayer" || gameCfgValue(ui, "competitive").truthy())), true;
        if (msg == "num_players" || msg == "get_num_players") return r = Value::integer(std::max(1, gameCfgValue(ui, "num_players").integerValue())), true;
        if (msg == "get_controller") {
            // guitar when a guitar plays (main_panel then offers Training first), else joypad.
            bool guitar = false;
            for (const Input::Device& d : ui.input().devices())
                if (d.id.rfind("pad:", 0) == 0 && ui.input().gh2Type(d.id).find("joypad") == std::string::npos) guitar = true;
            return r = Value::symbol(guitar ? "guitar" : "joypad"), true;
        }
        // Player 1's slot, and player 2's in multiplayer, lost its device mid-song
        // (as gd-game-01 / gd-game-03): the song pauses on
        // pause_controller_screen (game.dta). The keyboard plays any free
        // slot unless the Gamepads screen gave it a player, so only a pad
        // unplugged with the keyboard on the other player leaves one empty.
        if (msg == "is_missing_controller") {
            const bool multi = gameCfgValue(ui, "num_players").integerValue() > 1;
            return r = Value::integer(ui.host().gameDeviceLost(0) || (multi && ui.host().gameDeviceLost(1)) ? 1 : 0), true;
        }
        if (msg == "set_paused") {
            const bool p = !args.empty() && args[0].truthy();
            paused = p;
            host.gameSetPaused(p);
            // GamePanel's SetPaused (0x00107b90) with a song loaded sets the
            // beatmatch's pause too (0x00122310, the flag beatmatch
            // set_paused sets, 0x001231c8) [C]: tutorial_32's {game
            // set_paused FALSE} starts the song the lesson before paused.
            if (host.gameLoaded()) host.setMusicPaused(p);
            ui.gameEvent("on_set_paused", {Value::integer(p ? 1 : 0)});
            return true;
        }
        if (msg == "paused") return r = Value::integer(host.gamePaused() ? 1 : 0), true;
        if (msg == "set_realtime") return true;
        if (msg == "song_duration_sec") return r = Value::real(host.songDurationMs() / 1000.0f), true;
        if (msg == "get_song_text" || msg == "get_song_artist_text") {
            const int i = songInfoIndex(ui, s.song);
            if (i >= 0) r = Value::string(msg == "get_song_text" ? host.songs()[size_t(i)].name : host.songs()[size_t(i)].artist);
            else r = Value::string(s.song);
            return true;
        }
        if (msg == "get_song_caption") {
            const DataNode* e = songEntry(ui, s.song);
            const DataNode* c = e ? e->find("caption") : nullptr;
            r = Value::string(ui.localize(c && c->children.size() > 1 && c->children[1].isText() ? c->children[1].s : "mtv_made_famous"));
            return true;
        }
        if (msg == "want_encore_fx") return r = Value::integer(wantEncoreFx() ? 1 : 0), true;
        if (msg == "set_tutorial_running") return s.tutorialRunning = !args.empty() && args[0].truthy(), true;
        if (msg == "is_tutorial_running") return r = Value::integer(s.tutorialRunning ? 1 : 0), true;
        if (msg == "get_bank_loader") return r = Value::obj(bank_.get()), true;
        if (msg == "video_provider") return r = Value::obj(video_.get()), true;
        if (msg == "add_sink" || msg == "add_sinks") {
            // The sink as an object ({game add_sink $this}) or by name
            // (tutorial_24's {game add_sink tut_24_callback star_power_start}).
            if (!args.empty() && args[0].type != Value::Type::Object)
                if (ScriptObject* o = in.findObject(args[0].str())) args[0] = Value::obj(o);
            if (args.empty() || args[0].type != Value::Type::Object) return true;
            // A second add_sinks adds messages to the same sink (hud's peak_on / peak_off).
            std::set<std::string> msgs;
            for (size_t k = 1; k < args.size(); ++k) msgs.insert(args[k].str());
            for (auto& [o, m] : sinks_)
                if (o == args[0].object) {
                    if (msgs.empty() || m.empty()) m.clear();
                    else m.insert(msgs.begin(), msgs.end());
                    return true;
                }
            sinks_.push_back({args[0].object, msgs});
            return true;
        }
        if (msg == "remove_sink") {
            if (!args.empty() && args[0].type != Value::Type::Object)
                if (ScriptObject* o = in.findObject(args[0].str())) args[0] = Value::obj(o);
            if (!args.empty() && args[0].type == Value::Type::Object) removeSink(args[0].object);
            return true;
        }
        if (msg == "foreach_player_matcher") return true;
        if (msg == "has_sink") {  // for the walks
            const std::string n = args.empty() ? std::string() : argStr(0);
            bool found = false;
            for (const auto& [o, msgs] : sinks_) found = found || (o && o->name() == n);
            return r = Value::integer(found ? 1 : 0), true;
        }
        if (msg == "foreach_player") return r = ui.foreachPlayer(args), true;  // GameConfig's, on the game (game.dta beat)
        // player.dta's {handle (game star_power_start / stop $player_num)}:
        // the HUD and the world get Star Power from the program (HudView,
        // WorldDriver), so it goes on only to the sinks that named it
        // (tutorial_24's {game add_sink tut_24_callback star_power_start})
        // [C: MsgSource 0x002c01f8; I: the all-message sinks left out].
        if (msg == "star_power_start" || msg == "star_power_stop") {
            const auto sinks = sinks_;
            for (const auto& [o, msgs] : sinks)
                if (msgs.count(msg) && std::any_of(sinks_.begin(), sinks_.end(), [o = o](const auto& p) { return p.first == o; }))
                    in.send(o, msg, args, false);
            return true;
        }
        // practice_section_provider (0x001275f0): GameConfig's section provider
        // (+0x20c); load_practice_sections (0x0011b818) loads it again.
        if (msg == "practice_section_provider" || msg == "load_practice_sections") {
            auto* sp = dynamic_cast<SectionProviderObj*>(in.findObject("section_provider"));
            if (sp && msg == "load_practice_sections") sp->load();
            return r = Value::obj(sp), true;
        }
        // load_song <song> (0x00109210 -> 0x00107f40): the game config's
        // song set, then the song loaded; the tutorials' switch_to_song
        // (game exit, load_song, wait for loaded, game enter) [C].
        if (msg == "load_song") {
            if (!args.empty()) s.song = argStr(0);
            loadGame();
            preloaded_ = true;
            return true;
        }
        if (msg == "loaded") return r = Value::integer(host.gameLoaded() ? 1 : 0), true;
        // A3-012: the tutorials' next lesson song (tutorial/globals/song.dta
        // LOAD_NEW_SONG_START / _AFTER): {game start_load_song <song>}, then
        // {$task wait {! {game is_loaded}}} (a task's wait holds while its
        // condition is true: until the song is loaded; the port loads at
        // once), then {game start_song_now}:
        // the song begins as a game panel enter's does [C data; I: the
        // native's names read as the script uses them]. Before, both were
        // unhandled and the lesson waited forever after LESSON 2.
        // GD09_TUTSONG_LEGACY=1: unhandled.
        static const bool tutSongLegacy = SDL_getenv("GD09_TUTSONG_LEGACY") != nullptr;
        if (!tutSongLegacy && msg == "start_load_song") {
            if (!args.empty()) s.song = argStr(0);
            loadGame();
            return true;
        }
        if (!tutSongLegacy && msg == "is_loaded") return r = Value::integer(host.gameLoaded() ? 1 : 0), true;
        if (!tutSongLegacy && msg == "start_song_now") return pendingBegin_ = true, true;
        if (PanelObj::handleNative(in, msg, args, r)) return true;
        // What the game's script and natives leave goes on to the sinks:
        // game.dta's {handle ($this slide_meter_in)} reaches hud_panel,
        // {handle ($this intro_end)} the world [I: GH2's MsgSource
        // forwarding, seen in those scripts]. Only messages a sink names, and
        // intro_end, so that a query nobody answers stays unhandled (the
        // world takes every message).
        bool any = msg == "intro_end";
        for (const auto& [o, msgs] : sinks_) any = any || msgs.count(msg);
        if (!any) return false;
        toSinks(msg, args);
        return true;
    }

    void removeSink(ScriptObject* o) {
        sinks_.erase(std::remove_if(sinks_.begin(), sinks_.end(), [&](const auto& p) { return p.first == o; }), sinks_.end());
    }

private:
    std::array<std::unique_ptr<PlayerConfigObj>, 4> configs_;
    std::unique_ptr<SmallObj> bank_, video_;
    std::vector<std::pair<ScriptObject*, std::set<std::string>>> sinks_;
    bool pendingBegin_ = false;
    bool preloaded_ = false;  // load_song loaded the song: enter does not load it again
};

// A3-012: the tutorials' TV anims ({get_track_panel} find
// tutorials_tv_camera.anim, {{get_track_panel} get_first_track} find
// tutorials_game_camera.anim) and trackpanel triggers ({coop_track_panel
// find tutorial_setup.trig} trigger): animate (range a b) (period s) /
// set_frame go to render/tutorial_tv.h, trigger to the HUD view.
class TutorialTvObj : public ScriptObject {
public:
    TutorialTvObj(const std::string& name, int which) : ScriptObject(name, which == 2 ? "EventTrigger" : "PropAnim"), which_(which) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (which_ == 2) {
            if (msg == "trigger" && name().rfind("track:", 0) != 0) tutorial_tv::pendingTriggers().push_back(name()), tutorial_tv::firedTriggers().push_back(name());
            return true;
        }
        tutorial_tv::Anim& a = which_ == 0 ? tutorial_tv::hud() : tutorial_tv::game();
        if (msg == "set_frame") {
            const Value v = args.empty() ? Value::integer(0) : in.evalValue(args[0]);
            a = {};
            a.to = v.isNumber() ? float(v.number()) : 0.0f;
            if (SDL_getenv("GD09_HUDLOG")) SDL_Log("tutorial tv: %s set_frame %.0f", name().c_str(), double(a.to));
            return true;
        }
        if (msg == "animate") {
            float from = a.frame(tutorial_tv::nowMs()), to = 30, period = 0;
            for (const Value& raw : args) {
                Value v = in.evalValue(raw);
                if (v.type != Value::Type::Array || !v.array || v.array->empty()) continue;
                const std::string key = (*v.array)[0].str();
                auto num = [&](size_t i, float def) {
                    if (i >= v.array->size()) return def;
                    const Value x = in.evalValue((*v.array)[i]);
                    return x.isNumber() ? float(x.number()) : def;
                };
                if (key == "range") from = num(1, from), to = num(2, to);
                else if (key == "period") period = num(1, 0);
            }
            a.from = from, a.to = to, a.period = period, a.startMs = tutorial_tv::nowMs();
            if (SDL_getenv("GD09_HUDLOG")) SDL_Log("tutorial tv: %s %.0f -> %.0f over %.2f s", name().c_str(), double(from), double(to), double(period));
            return true;
        }
        return msg == "frame" || msg == "end_frame";
    }

private:
    int which_;  // 0 HUD camera anim, 1 game camera anim, 2 trackpanel trigger
};

static ScriptObject* tutorialTvObject(const std::string& name) {
    static std::map<std::string, std::unique_ptr<TutorialTvObj>> objs;
    auto& o = objs[name];
    if (!o) o = std::make_unique<TutorialTvObj>(name, name == "tutorials_tv_camera.anim" ? 0 : name == "tutorials_game_camera.anim" ? 1 : 2);
    return o.get();
}

// TrackPanel / HudPanel: GH2's track and HUD panels, drawn by the program
// (render/track_view.h, render/hud_view.h) and steered by the scripts.
class HostPanelObj : public PanelObj {
public:
    HostPanelObj(UiManager& ui, const std::string& name, const std::string& cls, bool track) : PanelObj(ui, name, cls), track_(track) {
        anyComponent_ = true;  // meters_slide_in.view and friends: the HUD view animates them itself
    }
    std::string fileName() override { return ""; }  // the program loads ../track/*.milo and ../hud/*.milo itself
    bool drawsSomething() const override { return true; }
    void draw() override {
        if (!showing || !ui.host().gameLoaded()) return;
        if (track_) ui.host().drawTrack();
        else ui.host().drawHud();
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        static const std::set<std::string> kTrack = {"reset", "reload", "set_frame", "animate", "explode", "pop_smasher", "set_smasher_glowing",
                                                     "sync_to_time", "intro_skip", "set_track_in", "set_track_out"};
        static const std::set<std::string> kHud = {"reset", "set_meters_showing", "set_win_showing", "show_message", "on_game_over",
                                                   "find", "intro_skip", "set_paused"};
        if (msg == "set_showing") {
            showing = !args.empty() && args[0].truthy();
            if (track_) ui.host().trackCommand(msg, args);
            else ui.host().hudCommand(msg, args);
            return true;
        }
        // {hth_track_panel band_to_slot n} (endgame.dta set_results, head
        // to head): the track slot of side n; the port lays side n in slot n
        // [I: the native is not read].
        if (track_ && msg == "band_to_slot") return r = Value::integer(std::clamp(intArg(args, 0), 0, 1)), true;
        // RB's track panel: its first track ({coop_track_panel get_first_track}, the tutorials) [I: the first player's].
        static const bool tvLegacy = SDL_getenv("GD09_TUTORIALTV_LEGACY") != nullptr;
        if (track_ && msg == "find" && !tvLegacy && !args.empty()) {
            const std::string n = in.evalValue(args[0]).str();
            if (n == "tutorials_tv_camera.anim" || (n.size() > 5 && n.compare(n.size() - 5, 5, ".trig") == 0)) return r = Value::obj(tutorialTvObject(n)), true;
        }
        if (track_ && msg == "get_first_track") {
            ScriptObject* t = in.findObject("track_dir0");
            // A3-012: the first player's track (player0 track); track_dir0 is
            // not a registered name. GD09_TUTORIALTV_LEGACY=1: as before.
            if (!t && !SDL_getenv("GD09_TUTORIALTV_LEGACY"))
                if (ScriptObject* p0 = in.findObject("player0")) {
                    Value tv = Value::integer(0);
                    std::vector<Value> none;
                    if (p0->handleNative(in, "track", none, tv) && tv.object) t = tv.object;
                }
            return r = t ? Value::obj(t) : Value::integer(0), true;
        }
        if (track_ ? kTrack.count(msg) : kHud.count(msg)) {
            if (msg == "set_paused") paused = !args.empty() && args[0].truthy();
            if (track_ && msg == "animate") {
                // The options evaluated ((range 2000 2025) (period 0.4): the barf cheat's beat bump).
                std::vector<Value> a;
                for (const Value& raw : args) {
                    Value v = in.evalValue(raw);
                    if (v.type == Value::Type::Array && v.array) {
                        std::vector<Value> l;
                        for (const Value& x : *v.array) l.push_back(in.evalValue(x));
                        v = Value::list(std::move(l));
                    }
                    a.push_back(v);
                }
                ui.host().trackCommand(msg, a);
                return true;
            }
            if (track_) ui.host().trackCommand(msg, args);
            else ui.host().hudCommand(msg, args);
            // HudPanel's reset ends with the script's on_reset (0x8268E440):
            // the HUD's showing (show_hud, the Performance Mode cheat) and meters.
            if (!track_ && msg == "reset") ui.callScript(this, "on_reset");
            return true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }

private:
    bool track_;
};

// Panels with nothing to draw (MidiLoaderPanel, TrackMaskPanel).
class EmptyPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    std::string fileName() override { return ""; }
};

// A player's track ({player0 track}: its GHTrackDir, 0x82695D48): its
// extend anim ({{$this track} extend_anim} animate (range 2000 2025): the
// Star Power bump, player.dta start_using) goes to the program's track view;
// set_bonus_gems and on_miss_phrase the view does itself on the players'
// events (render/track_view.h) [C].
class TrackDirObj : public ScriptObject {
public:
    TrackDirObj(UiManager& ui, int player) : ScriptObject("track_dir" + std::to_string(player), "GHTrackDir"), ui_(ui), p_(player) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "extend_anim") return r = Value::obj(this), true;
        if (msg == "practice_reset") return true;  // RB practice.dta: the track starts again with the song [I]
        // RB's deploy / stop_deploy (player.dta send_track): the program's track view draws Overdrive itself.
        if (msg == "deploy" || msg == "stop_deploy") return true;
        if (msg == "get_dir") return r = Value::obj(this), true;
        if (msg == "find" && !args.empty() && !SDL_getenv("GD09_TUTORIALTV_LEGACY")) {
            const std::string n = in.evalValue(args[0]).str();
            if (n == "tutorials_game_camera.anim") return r = Value::obj(tutorialTvObject(n)), true;
            // The track's other tutorial objects (tails.grp, band_power_meter,
            // tutorial_*_intro.tnm): accepted and not drawn [I].
            return r = Value::obj(tutorialTvObject("track:" + n)), true;
        }
        if (msg == "handle_new_song" || msg == "enable_slot" || msg == "disable_slot") return true;
        if (msg == "animate") {
            std::vector<Value> a{Value::integer(p_)};
            for (const Value& raw : args) {
                Value v = in.evalValue(raw);
                if (v.type == Value::Type::Array && v.array) {
                    std::vector<Value> l;
                    for (const Value& x : *v.array) l.push_back(in.evalValue(x));
                    v = Value::list(std::move(l));
                }
                a.push_back(v);
            }
            ui_.host().trackCommand("player_animate", a);
            return true;
        }
        return msg == "set_bonus_gems" || msg == "on_miss_phrase";
    }

private:
    UiManager& ui_;
    int p_;
};

// player0 / player1 / band: a player's results for the end screens; the
// co-op band (index -1, host gameBand: its score, stars 0x822CE5D8,
// streak and meter), player 0 outside co-op.
class PlayerObj : public ScriptObject {
public:
    PlayerObj(UiManager& ui, const std::string& name, int index)
        : ScriptObject(name, "Player"), ui_(ui), i_(index), track_(ui, std::max(0, index)) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        // player.dta's handlers: {$this track}, {$this player_matcher} (0x822C7060).
        if (msg == "track") return r = Value::obj(&track_), true;
        if (msg == "player_matcher") return r = Value::obj(in.findObject("player_matcher" + std::to_string(std::max(0, i_)))), true;
        if (i_ < 0)
            if (const BandPerformer* b = ui_.host().gameBand()) {
                r = Value::integer(0);
                if (msg == "score") return r = Value::integer(b->score()), true;
                if (msg == "num_stars") return r = Value::integer(b->stars()), true;
                if (msg == "star_rating") return r = Value::string(starSymbol(ui_, SDL_getenv("GD09_STARFLOOR_LEGACY") ? b->stars() : std::max(1, b->stars()))), true;  // A3-018
                if (msg == "longest_streak") return r = Value::integer(b->longestStreak()), true;
                if (msg == "current_streak") return r = Value::integer(b->streak()), true;
                if (msg == "base_multiplier") return r = Value::integer(b->baseMultiplier()), true;
                if (msg == "crowd_rating") return r = Value::real(b->rockMeter()), true;
                if (msg == "failed") return r = Value::integer(b->failed() ? 1 : 0), true;
                if (msg == "win") return r = Value::integer(b->failed() ? 0 : 1), true;
            }
        return playerNative(in, msg, args, r);
    }

private:
    bool playerNative(Interp&, const std::string& msg, std::vector<Value>& args, Value& r) {
        const int index = std::max(0, i_);
        const Player* p = ui_.host().gamePlayer(index);
        r = Value::integer(0);
        const int gems = ui_.host().gameCounter(index, "gems");
        // C37 (GAP-029): game.dta game_lost / game_outro ({$p on_game_lost},
        // {$p disable_controller}: the port's input stops with the song),
        // endgame_helpers.dta send_player_stats (no remote players), and
        // complete_song's {main_performer accumulated_score} / total_stars /
        // {{main_performer} band} longest_streak: the score, the stars and
        // the band's results [I: no bonus kept apart from the score].
        if (msg == "on_game_lost" || msg == "disable_controller" || msg == "send_remote_stats") return true;
        if (msg == "accumulated_score") return handleNative(ui_.interp(), "score", args, r);
        if (msg == "total_stars") return handleNative(ui_.interp(), "num_stars", args, r);
        if (msg == "band") {
            ScriptObject* b = ui_.interp().findObject("band");
            return r = Value::obj(b ? b : this), true;
        }
        // RB's endgame (ui/endgame.dta): asked after the song closed, from the kept result.
        if (!p) {
            const UiHost::SongResult res = ui_.host().lastResult(index);
            if (res.valid) {
                if (msg == "score") return r = Value::integer(res.score), true;
                if (msg == "num_stars") return r = Value::integer(res.stars), true;
                if (msg == "notes_hit" || msg == "gems_hit") return r = Value::integer(res.notesHit), true;
                if (msg == "longest_streak") return r = Value::integer(res.longestStreak), true;
                if (msg == "percent_hit") return r = Value::integer(res.gems > 0 ? res.notesHit * 100 / res.gems : 0), true;
                if (msg == "notes_hit_fraction") return r = Value::real(res.gems > 0 ? float(res.notesHit) / float(res.gems) : 0.0f), true;
                if (msg == "failed") return r = Value::integer(res.failed ? 1 : 0), true;
                if (msg == "win") return r = Value::integer(res.failed ? 0 : 1), true;
                if (msg == "percent_complete") return r = Value::integer(res.percentComplete), true;
            }
        }
        // RB's player stats (endgame.dta send_player_stats) [I: counters not kept yet are 0].
        if (msg == "player_num") return r = Value::integer(index), true;
        if (msg == "add_sinks") return true;  // RB practice.dta: callbacks the port's practice does not need [I]
        if (msg == "difficulty") return r = Value::integer(ui_.session().players[size_t(std::clamp(index, 0, 3))].difficulty), true;
        if (msg == "band_energy") return r = Value::real(p ? p->starMeter() : 0.0f), true;
        // RB player.dta's deploy / stop_deploy and the HUD's state [C data].
        if (msg == "can_deploy") return r = Value::integer(p && p->starPowerReady() ? 1 : 0), true;
        if (msg == "is_deploying") return r = Value::integer(p && p->starPowerActive() ? 1 : 0), true;
        if (msg == "popup_help" || msg == "enable_drum_solos") return true;  // [I] RB's help popups are not drawn
        // player.dta's enable_drum_solos (set_energy crossing 0.5 / leaving
        // ready): the drummer's fills on (enable_solos 2400) or off
        // (RB 0x82461540). RbBonus shows a fill only when Overdrive is ready
        // as it starts, the same gate [I: the 2400 ms lead not applied].
        if (msg == "enable_solos" || msg == "disable_solos") return true;
        if (msg == "enable_phrase_bonus" || msg == "set_auto_play" || msg == "set_tutorial_arrow") return true;  // RB's tutorials [I: not done]
        if (msg == "get_times_failed") return r = Value::integer(0), true;  // [I] the band's fail-outs are not counted per player yet
        if (msg == "notes_per_streak") return r = Value::integer(0), true;
        if (msg == "instrument") {
            static const char* const kTracks[] = {"drum", "bass", "guitar", "vocals", "guitar"};
            return r = Value::symbol(kTracks[std::clamp(ui_.session().players[size_t(std::clamp(index, 0, 3))].trackType, 0, 4)]), true;
        }
        if (msg == "get_saved_count") return r = Value::integer(ui_.host().gameCounter(index, "band_saves")), true;
        if (msg == "config") return r = ui_.interp().send("game", "get_player_config", {Value::integer(index)}), true;
        if (msg == "is_net") return r = Value::integer(0), true;
        if (msg == "finalize_stats") return true;
        if (msg == "can_pause") return r = Value::integer(1), true;  // [I] RB's (the intro, a remote player) not read
        // After the pause (pause.dta resume): the watcher's input back on, the
        // vocal style re-read; the port's watcher never stops taking input,
        // the vocals are not in the game yet (D7) [I].
        if (msg == "enable_swings" || msg == "update_vocal_style" || msg == "update_lefty_flip") return true;
        if (msg == "stats_finalized") return r = Value::integer(1), true;
        if (msg == "notes_hit") return r = Value::integer(p ? p->notesHit() : 0), true;
        if (msg == "notes_hit_fraction") return r = Value::real(p && gems > 0 ? float(p->notesHit()) / float(gems) : 0.0f), true;
        if (msg == "fill_hit_count") return r = Value::integer(ui_.host().gameCounter(index, "fills_deployed")), true;
        // A3-113: the award line's solo share (performance_awards.dta), from
        // the song's kept result. GD09_SOLOAWARD_LEGACY=1: 0.
        if (msg == "solo_percentage" && !SDL_getenv("GD09_SOLOAWARD_LEGACY")) {
            const UiHost::SongResult res = ui_.host().lastResult(index);
            return r = Value::integer(res.valid ? res.soloPct : 0), true;
        }
        if (msg == "failed_deploy" || msg == "saved_count" || msg == "strummed_down" || msg == "strummed_up" ||
            msg == "deploy_count" || msg == "solo_percentage")
            return r = Value::integer(0), true;
        if (msg == "score") return r = Value::integer(p ? p->score() : 0), true;
        if (msg == "percent_hit") return r = Value::integer(p && gems > 0 ? p->notesHit() * 100 / gems : 0), true;
        // Rock Band's stars (game/rb_bonus.h: star_thresholds.dtb).
        if (msg == "num_stars") return r = Value::integer(p ? ui_.host().gameCounter(index, "stars") : 0), true;
        if (msg == "star_rating") {
            int st = p ? ui_.host().gameCounter(index, "stars") : 0;
            // C26: after the song (RB2's tour_world_complete_panel: GIG
            // COMPLETED's stars), the song just completed's (meta_performer complete_song).
            if (st <= 0 && ui_.interp().findObject("meta_performer"))
                st = ui_.interp().send("meta_performer", "completed_stars", {}, false).integerValue();
            // A3-018: the results' star label shows one star for a completed
            // song with no star earned (the original: 0 points, No Fail, one
            // star beside the 0) [I: the floor measured, not read].
            // GD09_STARFLOOR_LEGACY=1: nothing for 0 stars.
            if (st <= 0 && !SDL_getenv("GD09_STARFLOOR_LEGACY")) st = 1;
            return r = Value::string(starSymbol(ui_, st)), true;
        }
        if (msg == "longest_streak") return r = Value::integer(p ? p->longestStreak() : 0), true;
        if (msg == "current_streak") return r = Value::integer(p ? p->streak() : 0), true;
        if (msg == "gems_hit") return r = Value::integer(p ? p->notesHit() : 0), true;
        if (msg == "gems_passed") return r = Value::integer(p ? p->gemsPassed() : 0), true;
        // RB2 lose.dta: how far the song got (its section on the lose screen) [I].
        if (msg == "progress_ms") return r = Value::real(float(ui_.host().gameTimeMs())), true;
        if (msg == "percent_complete") {
            const float dur = ui_.host().songDurationMs();
            const double t = ui_.host().gameTimeMs();
            return r = Value::integer(dur > 0 ? std::clamp(int(t * 100 / dur), 0, 100) : 0), true;
        }
        if (msg == "avg_multiplier") {
            // The mean multiplier: score over base score [I].
            return r = Value::real(p && p->baseScore() > 0 ? float(p->score()) / float(p->baseScore()) : 1.0f), true;
        }
        // sp_phrases: "<captured>/<started>" (0x822C7060: sprintf "%d/%d") [C].
        if (msg == "sp_phrases")
            return r = Value::string(std::to_string(ui_.host().gameCounter(index, "sp_phrases")) + "/" +
                                     std::to_string(ui_.host().gameCounter(index, "sp_started"))),
                   true;
        if (msg == "streaks_broken") return r = Value::integer(ui_.host().gameCounter(index, msg)), true;
        if (msg == "lead_time_sec") return r = Value::real(0), true;
        if (msg == "base_multiplier") return r = Value::integer(p ? p->baseMultiplier() : 1), true;
        if (msg == "in_star_mode") return r = Value::integer(p && p->starPowerActive() ? 1 : 0), true;
        if (msg == "star_power_ready") return r = Value::integer(p && p->starPowerReady() ? 1 : 0), true;
        if (msg == "crowd_rating") return r = Value::real(p ? p->rockMeter() : 0.5f), true;
        if (msg == "crowd_rating_active") return r = Value::integer(1), true;
        // The developer cheats (cheats.dta l / # $ %): lose now, win now [I:
        // the win's star count is not forced, the song just ends won].
        if (msg == "lose") return ui_.host().gameForceLose(), true;
        if (msg == "win" && !args.empty()) return ui_.host().gameForceWin(), true;
        if (msg == "win") return r = Value::integer(p && !p->failed() ? 1 : 0), true;
        if (msg == "failed") return r = Value::integer(p && p->failed() ? 1 : 0), true;
        if (sinks_.handle(ui_.interp(), msg, args)) return true;
        if (msg == "set_crowd_rating" || msg == "set_crowd_rating_active" || msg == "on_downbeat" || msg == "on_game_over" || msg == "load")
            return true;
        // The Star Power natives the tutorials use [C]: fill_star_power /
        // empty_star_power / set_star_power <n> set the meter, clamped to
        // 0..1; set_star_power_deploy_rate and set_star_power_phrase_boost
        // replace the meter lost per measure while deployed and the meter a
        // captured phrase adds for this song.
        if (msg == "fill_star_power" || msg == "empty_star_power" || msg == "set_star_power") {
            const float v = msg == "fill_star_power" ? 1.0f : msg == "empty_star_power" ? 0.0f : args.empty() ? 0.0f : args[0].number();
            ui_.host().setPlayerStarPower(index, "meter", v);
            return true;
        }
        if (msg == "set_star_power_deploy_rate" || msg == "set_star_power_phrase_boost") {
            ui_.host().setPlayerStarPower(index, msg == "set_star_power_deploy_rate" ? "deploy_rate" : "phrase_boost",
                                          args.empty() ? 0.0f : args[0].number());
            return true;
        }
        // The tutorials' switches [C].
        if (msg == "set_whammystarpowerenabled" || msg == "set_mercuryswitchenabled") {
            ui_.host().setPlayerSwitch(index, msg == "set_whammystarpowerenabled" ? "whammy_star_power" : "mercury_switch",
                                       !args.empty() && args[0].truthy());
            return true;
        }
        // What the player's handlers leave (player.dta's {handle ($this
        // whammy_start_callback)}...) and its own held_note_released_callback
        // go to its sinks (MsgSource) [C].
        if (msg.size() > 9 && msg.compare(msg.size() - 9, 9, "_callback") == 0) {
            sinks_.send(ui_.interp(), msg, args);
            return true;
        }
        return false;
    }

public:
    // A new song: the players are made with the game, so no sink stays.
    void clearSinks() { sinks_.clear(); }

private:
    UiManager& ui_;
    int i_;
    TrackDirObj track_;
    MsgSinks sinks_;
};

// player_matcher0 / 1: the handlers are beatmatch.dta's
// player_matcher_handlers; the gameplay's gem_hit_callback ($slot $hopoable
// $hopoed), gem_miss_callback, gem_pass_callback and what the hopo /
// swingAtHopo handlers pass on (hopo_callback, swingAtHopo_callback) go to
// the sinks [C]. on_start_starpower / on_stop_starpower tell the player's
// character, which the program's band does on the Star Power events
// (game/world_driver.cpp).
class MatcherObj : public ScriptObject {
public:
    explicit MatcherObj(const std::string& name) : ScriptObject(name, "PlayerMatcher") {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (sinks_.handle(in, msg, args)) return true;
        if (msg == "auto_solo" || msg == "set_auto_solo" || msg == "on_start_starpower" || msg == "on_stop_starpower" ||
            msg == "refresh_track_buttons")
            return true;
        if (msg.size() > 9 && msg.compare(msg.size() - 9, 9, "_callback") == 0) {
            sinks_.send(in, msg, args);
            return true;
        }
        return false;
    }
    void clearSinks() { sinks_.clear(); }

private:
    MsgSinks sinks_;
};

// gamecfg: GameConfig's mode table (config/modes.dta) and players.
class GameCfgObj : public ScriptObject {
public:
    explicit GameCfgObj(UiManager& ui) : ScriptObject("gamecfg", "GameConfig"), ui_(ui) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        Session& s = ui_.session();
        r = Value::integer(0);
        const auto argStr = [&](size_t i) { return i < args.size() ? nameOf(args[i]) : std::string(); };
        // A path ((practice_sections 1)): the element of a list value (GameConfig 0x822B8B18 get / set
        // through DataArray paths) [C data: practice.dta].
        // RB2's gamecfg set_joining_allowed (matchmaking.dta enter): the game's lobby (C26).
        if (msg == "set_joining_allowed") return in.send("game", msg, args), true;
        const bool path = !args.empty() && args[0].type == Value::Type::Array && args[0].array && args[0].array->size() >= 2;
        if (path && (msg == "get" || msg == "set")) {
            const std::string key = (*args[0].array)[0].str();
            const size_t idx = size_t(std::max(0, (*args[0].array)[1].integerValue()));
            Value v = gameCfgValue(ui_, key);
            std::vector<Value> list = v.type == Value::Type::Array && v.array ? *v.array : std::vector<Value>{};
            if (msg == "get") return r = idx < list.size() ? in.evalValue(list[idx]) : Value::integer(0), true;
            if (args.size() < 2) return true;
            if (list.size() <= idx) list.resize(idx + 1, Value::integer(0));
            list[idx] = args[1];
            s.cfgSet[key] = Value::list(std::move(list));
            return true;
        }
        if (msg == "get") return r = gameCfgValue(ui_, argStr(0)), true;
        if (msg == "set") {
            if (args.size() < 2) return true;
            if (argStr(0) == "mode") {
                s.mode = args[1].str();
                s.cfgSet.clear();  // a new mode: its own table
            } else {
                s.cfgSet[argStr(0)] = args[1];
            }
            return true;
        }
        if (msg == "get_song") return r = Value::symbol(s.song), true;
        if (msg == "multiplayer") return r = Value::integer(gameCfgValue(ui_, "num_players").integerValue() > 1 ? 1 : 0), true;
        if (msg == "get_num_players") return r = Value::integer(std::max(1, gameCfgValue(ui_, "num_players").integerValue())), true;
        if (msg == "set_player") {
            const int p = std::clamp(intArg(args, 0), 0, 1);
            s.players[size_t(p)].padnum = intArg(args, 1, p);
            return true;
        }
        if (msg == "get_difficulty") return r = Value::integer(s.players[size_t(std::clamp(intArg(args, 0), 0, 1))].difficulty), true;
        if (msg == "get_difficulty_sym")
            return r = Value::symbol(difficultySym(s.players[size_t(std::clamp(intArg(args, 0), 0, 1))].difficulty)), true;
        if (msg == "set_track") {
            // 0x822B6BD0: the player plays the song's instrument n
            // (song_provider get_instrument), its track type from it.
            Session::PlayerCfg& p = s.players[size_t(std::clamp(intArg(args, 0), 0, 1))];
            p.track = intArg(args, 1);
            const std::vector<std::string> inst = songInstruments(ui_, s.song);
            p.trackType = p.track >= 0 && p.track < int(inst.size()) ? trackTypeOf(inst[size_t(p.track)]) : 2;
            return true;
        }
        if (msg == "set_track_type") return s.players[size_t(std::clamp(intArg(args, 0), 0, 1))].trackType = intArg(args, 1), true;
        if (msg == "get_track_type") return r = Value::integer(s.players[size_t(std::clamp(intArg(args, 0), 0, 1))].trackType), true;
        if (msg == "get_track_sym") return r = trackSym(ui_, std::clamp(intArg(args, 0), 0, 1)), true;
        if (msg == "get_player_config") return r = in.send("game", "get_player_config", args), true;
        if (msg == "foreach_player") return r = ui_.foreachPlayer(args), true;
        // Rock Band 2's {gamecfg foreach_user $user ...} (ui/gen/seldiff.dta): its
        // users are the port's player configs, the session's players [I].
        if (msg == "foreach_user" || msg == "foreach_local_user") return r = in.send("game", "foreach_player_config", args), true;
        if (msg == "win_campaign_song") return r = Value::integer(0), true;
        // get_section_bounds $sec $start $end (0x00127138) [C]: section $sec's
        // start and end ms into $start / $end (-1 the whole song); the
        // variables come by name (Interp::byNameMessages).
        if (msg == "get_section_bounds") {
            auto var = [&](size_t i) {
                std::string n = i < args.size() ? args[i].str() : std::string();
                return n.size() > 1 && n[0] == '$' ? n.substr(1) : n;
            };
            const int sec = !args.empty() && args[0].isNumber() ? args[0].integerValue() : in.var(var(0)).integerValue();
            auto* sp = dynamic_cast<SectionProviderObj*>(in.findObject("section_provider"));
            const UiHost::Section e = sp ? sp->entry(sec) : UiHost::Section{};
            if (args.size() > 1) in.var(var(1)) = Value::real(e.startMs);
            if (args.size() > 2) in.var(var(2)) = Value::real(e.endMs);
            return true;
        }
        // Rock Band's GameConfig messages (ui/*.dta) [I: answers for one local
        // player until the band modes (M7)].
        if (msg == "get_player_config" || msg == "get_player") return r = in.send("game", "get_player_config", args), true;
        if (msg == "is_missing_mic") return true;  // 0: the vocals' mic check comes with the mic (M8)
        if (msg == "is_player_participating") return r = Value::integer(s.joined(intArg(args, 0)) ? 1 : 0), true;
        if (msg == "set_active_roster") return true;
        // The players' slots (the band lobby, kGameCoopSlot*: Guitar0 0, Drum 1,
        // Vocals 2, Guitar1 3) [C data: macros.dta]. In the lobby a slot
        // gives the part: the second guitar slot the bass [I: RB asks in seldiff].
        if (msg == "set_player_slot_num") {
            const int n = intArg(args, 0, -1), slot = intArg(args, 1, -1);
            if (n < 0 || n > 3) return true;
            s.players[size_t(n)].slot = slot;
            static const int kSlotTrack[] = {2, 0, 3, 1};
            if (s.lobby && slot >= 0 && slot < 4) s.players[size_t(n)].trackType = kSlotTrack[slot];
            return true;
        }
        if (msg == "get_player_num_from_slot_num") return r = Value::integer(s.playerInSlot(intArg(args, 0, -1))), true;
        if (msg == "get_slot_num_from_player_num") {
            const int n = intArg(args, 0, -1);
            return r = Value::integer(n >= 0 && n < 4 ? s.players[size_t(n)].slot : -1), true;
        }
        if (msg == "foreach_player_config") return r = in.send("game", msg, args), true;
        // is_controller_type_with_lowest_pad_num <pad> <kController*>: no
        // lower pad has that controller and is free (the first guitar slot's
        // allow_button_msg) [I].
        if (msg == "is_controller_type_with_lowest_pad_num") {
            const int n = intArg(args, 0, -1), t = intArg(args, 1, 1);
            for (int q = 0; q < n; ++q)
                if (!s.joined(q) && ui_.host().controllerType(q) == t && padPresent(ui_, q)) return r = Value::integer(0), true;
            return r = Value::integer(1), true;
        }
        if (msg == "is_instrument_available") return r = Value::integer(1), true;
        // get_join_state_for_instrument <slot> <slot num> <provider>: a free
        // local pad of the slot's instrument can join, else none (local play:
        // no sign-in, no remote) [I: kGameJoin* from macros.dta].
        if (msg == "get_join_state_for_instrument") {
            const std::string inst = args.empty() ? std::string() : args[0].str();
            for (int q = 0; q < 4; ++q)
                if (!s.joined(q) && instrumentOf(ui_.host().controllerType(q)) == inst && padPresent(ui_, q)) return r = Value::integer(0), true;  // kGameJoinCanJoin
            return r = Value::integer(1), true;  // kGameJoinNoInstrument
        }
        if (msg == "load_all_chars") return true;  // the band's characters load with the venue (M6, GD09-008) [I]
        // The help bar's icons (meta.dta refresh_display): a guitar (the
        // keyboard and gamepads play as one) is always there; drums and a
        // microphone are not recognised yet (M8) [I].
        // is_instrument_connected <instrument> <kGameController*> (All 0,
        // Participating 1, NotParticipating 2): a present pad of that
        // instrument, in the session or not [C data: macros.dta; I: the
        // port's pads, the keyboard a guitar].
        if (msg == "is_instrument_connected") {
            const std::string inst = args.empty() ? std::string() : args[0].str() == "bass" ? "guitar" : args[0].str();
            const int which = intArg(args, 1, 0);
            for (int q = 0; q < 4; ++q) {
                if (!padPresent(ui_, q) || instrumentOf(ui_.host().controllerType(q)) != inst) continue;
                if (which == 0 || (which == 1) == s.joined(q)) return r = Value::integer(1), true;
            }
            return r = Value::integer(0), true;
        }
        if (msg == "is_player_local") return r = Value::integer(s.joined(intArg(args, 0)) ? 1 : 0), true;
        if (msg == "get_instrument_from_controller") return r = Value::symbol(instrumentOf(ui_.host().controllerType(intArg(args, 0)))), true;
        if (msg == "get_controller_type_from_controller") return r = Value::integer(ui_.host().controllerType(intArg(args, 0))), true;
        if (msg == "get_num_participants") return r = in.send("session", "num_players", {}), true;
        if (msg == "has_participating_guitar_controller") return r = in.send("game", "has_participating_guitar_controller", {}), true;
        // RB practice (wave 02): the chosen sections in (practice_sections),
        // get_section_bounds[_tick] <section> $start $end sets the variables
        // (their names come by name: Interp::byNameMessages) [I: the natives].
        if (msg == "set_section" || msg == "get_section" || msg == "get_section_bounds" || msg == "get_section_bounds_tick") {
            Session& ss = ui_.session();
            Value& v = ss.cfgSet["practice_sections"];
            if (v.type != Value::Type::Array || !v.array || v.array->size() < 2) v = Value::list({Value::integer(-1), Value::integer(-1)});
            if (msg == "set_section") return (*v.array)[size_t(std::clamp(intArg(args, 0), 0, 1))] = Value::integer(intArg(args, 1, -1)), true;
            if (msg == "get_section") return r = Value::integer(in.evalValue((*v.array)[size_t(std::clamp(intArg(args, 0), 0, 1))]).integerValue()), true;
            auto* sp = dynamic_cast<SectionProviderObj*>(in.findObject("section_provider"));
            if (sp && sp->numData() <= 1) sp->load();
            const UiHost::Section e = sp ? sp->entry(intArg(args, 0, -1)) : UiHost::Section{};
            const bool ticks = msg == "get_section_bounds_tick";
            for (size_t k = 1; k < 3 && k < args.size(); ++k) {
                std::string name = args[k].str();
                if (!name.empty() && name[0] == '$') name = name.substr(1);
                in.var(name) = ticks ? Value::real(float(k == 1 ? e.startTick : e.endTick)) : Value::real(k == 1 ? e.startMs : e.endMs);
            }
            return true;
        }
        if (msg == "get_controller_type_from_pad") return r = Value::integer(ui_.host().controllerType(intArg(args, 0))), true;
        if (msg == "auto_assign_missing_slots" || msg == "reset_config" || msg == "debug_get_force_controller" || msg == "foreach_player_config") return true;
        // A handler of the mode's table (practice's full_speed_block,
        // pre_processed_audio: GameConfig evaluates the mode's entry) [C data: modes.dta].
        if (const DataNode* modes = ui_.modes())
            for (const std::string& m : {s.mode, std::string("defaults")})
                if (const DataNode* mode = modes->find(m); mode && mode->find(msg)) return r = gameCfgValue(ui_, msg), true;
        return false;
    }

private:
    UiManager& ui_;
};

// beatmatch: the music and the players' input while the song plays.
class BeatmatchObj : public ScriptObject {
public:
    explicit BeatmatchObj(UiManager& ui) : ScriptObject("beatmatch", "Beatmatch"), ui_(ui) {}
    bool timePaused_ = false;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "set_paused") return ui_.host().setMusicPaused(!args.empty() && args[0].truthy()), true;
        if (msg == "paused") return r = Value::integer(ui_.host().musicPaused() ? 1 : 0), true;
        if (msg == "set_music_speed") return ui_.host().setMusicSpeed(args.empty() ? 1.0f : args[0].number()), true;
        if (msg == "set_volume") return ui_.host().setMusicVolume(args.empty() ? 0.0f : args[0].number(), 0), true;
        if (msg == "update_practice_speed" || msg == "jump" || msg == "set_shuttle") return true;
        if (msg == "set_realtime") return true;  // RB: the beat clock follows real time after the song [I]
        // C37 (GAP-029): game.dta's restart ({beatmatch reset_audio}): the
        // port's restart reloads the song and its audio [I].
        if (msg == "reset_audio") return true;
        // RB: the performer whose score the solo modes keep (endgame.dta) [I: player 0 for one player].
        if (msg == "is_active_player") return r = Value::integer(intArg(args, 0) == 0 ? 1 : 0), true;  // one local player [I]
        if (msg == "main_performer") return r = Value::obj(ui_.interp().findObject("player0")), true;
        // C10: {beatmatch is_active_user $user} (endgame_helpers.dta set_results:
        // an empty slot greys out): the user is a player config whose player
        // played the song [I: the native is not read]. GD09_RESULTS_LEGACY=1: unhandled.
        if (msg == "is_active_user" && !SDL_getenv("GD09_RESULTS_LEGACY")) {
            const Value u = args.empty() ? Value::integer(0) : in.evalValue(args[0]);
            int n = -1;
            if (u.type == Value::Type::Object && u.object) {
                const std::string& nm = u.object->name();
                if (nm.rfind("player_config", 0) == 0 && nm.size() > 13) n = std::atoi(nm.c_str() + 13);
            }
            return r = Value::integer(n == 0 || (n > 0 && ui_.host().gamePlayer(n)) ? 1 : 0), true;
        }
        // {beatmatch get_result TRUE} (endgame.dta, head to head): kWonTie,
        // kWonBand0 or kWonBand1 by the two sides' scores [I: the native and
        // its argument are not read].
        // {beatmatch max_delta_points} (endgame.dta, Tug of War): scoring.dta
        // (tug_of_war (max_delta (5000 10000 15000 20000))) by the first
        // player's difficulty [C data; I: the native's index].
        if (msg == "max_delta_points") {
            static const int kMaxDelta[4] = {5000, 10000, 15000, 20000};
            return r = Value::integer(kMaxDelta[std::clamp(ui_.session().players[0].difficulty, 0, 3)]), true;
        }
        if (msg == "get_result") {
            const Player* a = ui_.host().gamePlayer(0);
            const Player* b = ui_.host().gamePlayer(1);
            const long sa = a ? long(a->score()) : 0, sb = b ? long(b->score()) : 0;
            return r = Value::integer(sa == sb ? 5 : sa > sb ? 3 : 4), true;  // kWonTie 5, kWonBand0 3, kWonBand1 4 (macros.dta)
        }
        // {beatmatch active_player n} (ui/lose.dta) [C data: the use].
        if (msg == "active_player") return r = Value::obj(ui_.interp().findObject("player" + std::to_string(std::clamp(intArg(args, 0), 0, 3)))), true;
        // never_allow_input (pause.dta): the pause screen blocks the players' input itself [I].
        if (msg == "never_allow_input") return true;
        // RB practice.dta: the song's beat length and the start of play [I].
        if (msg == "ms_per_beat") return r = Value::real(float(std::max(1, ui_.host().gameCounter(0, "ms_per_beat")))), true;
        if (msg == "start") return true;
        if (msg == "set_time_paused") return timePaused_ = !args.empty() && in.evalValue(args[0]).truthy(), true;
        if (msg == "time_paused") return r = Value::integer(timePaused_ ? 1 : 0), true;
        // {beatmatch player n}: the player object while a song is loaded (ui/game.dta on_pause).
        if (msg == "player") {
            const int p = intArg(args, 0);
            return r = ui_.host().gameLoaded() && p == 0 ? Value::obj(ui_.interp().findObject("player0")) : Value::integer(0), true;
        }
        if (msg == "foreach_active_player") {
            std::string var = args.empty() ? std::string() : args[0].str();
            if (!var.empty() && var[0] == '$') var = var.substr(1);
            Interp& interp = ui_.interp();
            const Value saved = interp.var(var);
            interp.var(var) = Value::obj(interp.findObject("player0"));
            for (size_t k = 1; k < args.size(); ++k) r = interp.evalValue(args[k]);
            interp.var(var) = saved;
            return true;
        }
        if (msg == "shuttle_active") return true;
        // {beatmatch get_section_at_ms ms} (endgame/lose.dta song_section.lbl
        // text_token): the practice section the ms falls in, '' before the
        // first [I: the native is not read; the sections as section_provider's].
        if (msg == "get_section_at_ms") {
            const Session& s = ui_.session();
            const std::vector<std::string> inst = songInstruments(ui_, s.song);
            const int t = s.players[0].track;
            UiHost::Section full;
            const float ms = args.empty() ? 0.0f : args[0].number();
            std::string name;
            for (const UiHost::Section& sec : ui_.host().songSections(s.song, t >= 0 && t < int(inst.size()) ? inst[size_t(t)] : "guitar", s.players[0].difficulty, full))
                if (ms >= sec.startMs) name = sec.name;
            return r = Value::symbol(name), true;
        }
        return false;
    }

private:
    UiManager& ui_;
};

// The PS2 makes its players and matchers with each game (0x001107d8), so
// a new song starts with no sinks on them [C].
void GamePanelObj::clearPlayerSinks() {
    Interp& in = ui.interp();
    for (const char* n : {"player0", "player1", "player2", "player3"})
        if (auto* p = dynamic_cast<PlayerObj*>(in.findObject(n))) p->clearSinks();
    for (const char* n : {"player_matcher0", "player_matcher1"})
        if (auto* m = dynamic_cast<MatcherObj*>(in.findObject(n))) m->clearSinks();
}

}  // namespace

std::unique_ptr<ScriptObject> makeGameClass(UiManager& ui, const std::string& cls, const std::string& name) {
    if (cls == "GamePanel") return std::make_unique<GamePanelObj>(ui, name);
    if (cls == "TrackPanel") return std::make_unique<HostPanelObj>(ui, name, cls, true);
    if (cls == "HudPanel") return std::make_unique<HostPanelObj>(ui, name, cls, false);
    if (cls == "TrackMaskPanel" || cls == "MidiLoaderPanel") return std::make_unique<EmptyPanelObj>(ui, name, cls);
    return nullptr;
}

void installGameNatives(UiManager& ui, Interp& in, std::vector<std::unique_ptr<ScriptObject>>& owned) {
    auto add = [&](std::unique_ptr<ScriptObject> o) {
        in.registerObject(o.get());
        owned.push_back(std::move(o));
    };
    add(std::make_unique<GameCfgObj>(ui));
    add(std::make_unique<PlayerObj>(ui, "player0", 0));
    add(std::make_unique<PlayerObj>(ui, "player1", 1));
    add(std::make_unique<PlayerObj>(ui, "player2", 2));  // Rock Band's band (wave 02)
    add(std::make_unique<PlayerObj>(ui, "player3", 3));
    add(std::make_unique<MatcherObj>("player_matcher0"));
    add(std::make_unique<MatcherObj>("player_matcher1"));
    add(std::make_unique<PlayerObj>(ui, "band", -1));
    add(std::make_unique<BeatmatchObj>(ui));
    add(std::make_unique<SectionProviderObj>(ui));
    // Rock Band's practice (ui/practice.dta): the provider is also
    // practice_section_provider; gamecfg set_section / get_section keep the
    // chosen sections in (practice_sections), get_section_bounds[_tick]
    // <section> $start $end set the two variables [C data: the uses; I: the
    // natives] (wave 02).
    auto* sp = dynamic_cast<SectionProviderObj*>(in.findObject("section_provider"));
    in.registerAs("practice_section_provider", sp);
    in.byNameMessages.push_back("get_section_bounds");
    in.byNameMessages.push_back("get_section_bounds_tick");
}

bool MsgSinks::handle(Interp& in, const std::string& msg, const std::vector<Value>& args) {
    if (msg != "add_sink" && msg != "remove_sink") return false;
    ScriptObject* o = args.empty() ? nullptr : args[0].type == Value::Type::Object ? args[0].object : in.findObject(args[0].str());
    if (!o) return true;
    if (msg == "remove_sink") {
        sinkDestroyed(o);
        return true;
    }
    std::vector<std::string> msgs;
    for (size_t k = 1; k < args.size(); ++k) msgs.push_back(args[k].str());
    for (auto& [s, m] : sinks_)
        if (s == o) {
            if (msgs.empty() || m.empty()) m.clear();
            else m.insert(m.end(), msgs.begin(), msgs.end());
            return true;
        }
    sinks_.push_back({o, msgs});
    return true;
}

void MsgSinks::send(Interp& in, const std::string& msg, const std::vector<Value>& args) {
    const auto sinks = sinks_;
    for (const auto& [o, msgs] : sinks) {
        if (!msgs.empty() && std::find(msgs.begin(), msgs.end(), msg) == msgs.end()) continue;
        if (std::none_of(sinks_.begin(), sinks_.end(), [o = o](const auto& p) { return p.first == o; })) continue;
        in.send(o, msg, args, false);
    }
}

void MsgSinks::sinkDestroyed(ScriptObject* sink) {
    sinks_.erase(std::remove_if(sinks_.begin(), sinks_.end(), [&](const auto& p) { return p.first == sink; }), sinks_.end());
}

void gameEventImpl(UiManager&, const std::string& msg, std::vector<Value> args) {
    if (gGame) gGame->dispatch(msg, std::move(args));
}

void gameScriptImpl(UiManager& ui, const std::string& msg, std::vector<Value> args) {
    if (gGame) ui.callScript(gGame, msg, std::move(args));
}

}  // namespace ui
