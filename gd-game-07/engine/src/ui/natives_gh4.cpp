// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "ui/natives_gh4.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "data/qbkey.h"
#include "script/globals.h"
#include "script/vm.h"

namespace {

uint32_t K(const char* s) { return qbkey::key(s); }

// The player number (first unnamed int) and the field (first unnamed key).
void args(const qb::Struct& p, int& player, uint32_t& field) {
    player = 0, field = 0;
    for (const qb::Item& it : p.items) {
        if (it.name) continue;
        if (it.value.type == qb::Type::Int && !player) player = it.value.i;
        else if ((it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) && !field) field = it.value.key;
    }
}

// player<n>_status, filled once from player_shared_defaults and
// player<n>_defaults (playerinfo.qb: the statuses start empty) [C data; I:
// when the C fills them].
qb::Struct* status(qs::Vm& vm, int player) {
    if (player < 1 || player > 8) return nullptr;
    const uint32_t name = qbkey::key("player" + std::to_string(player) + "_status");
    qb::Value* v = vm.globals().ensure(name);
    if (v->type != qb::Type::Struct || !v->st) {
        v->type = qb::Type::Struct;
        v->st = std::make_shared<qb::Struct>();
    }
    // The defaults fill the fields the struct lacks: the song's status sync
    // (ui/song_hooks.cpp) may have made it first with only the song's fields,
    // and then is_local_client was missing: Progression_UpdateDetailedStatsForGig
    // kept no stats and the results read a score of 0 [C scripts].
    if (!v->st->find(qbkey::key("is_local_client"))) {
        for (const char* d : {"player_shared_defaults", ""}) {
            const std::string dn = *d ? d : "player" + std::to_string(player) + "_defaults";
            if (const qb::Value* def = vm.global(qbkey::key(dn)); def && def->st)
                for (const qb::Item& it : vm.globals().expand(*def->st))
                    if (!v->st->find(it.name)) qs::Vm::set(*v->st, it.name, it.value);
        }
    }
    return v->st.get();
}

}  // namespace

void addGh4Natives(qs::Vm& vm) {
    using qs::ScriptRun;
    using qs::Vm;
    // GetPlayerInfo <n> <field>: the field of player n's info into a local
    // of its name [C scripts: 1,296 calls; I: the info lives in player<n>_status].
    vm.addNative("GetPlayerInfo", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        int player;
        uint32_t field;
        args(p, player, field);
        qb::Struct* st = status(v, player);
        if (!st || !field) return false;
        const qb::Value* val = st->find(field);
        if (!val) return false;
        if (!run.frames.empty()) {
            if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
            Vm::set(*run.frames.back().locals, field, *val);
        }
        return true;
    });
    // PlayerInfoEquals <n> <field> = <value> ...: every named field of
    // player n's info equal (HUD_attach_widget_player_multiplier's
    // part = vocals; cash milestones, the results' notes hit) [C scripts; I:
    // the comparison].
    // GD07_HUD_LEGACY=1: these three stay unhandled (false), as before.
    const bool hudLegacy = SDL_getenv("GD07_HUD_LEGACY") != nullptr;
    if (!hudLegacy) vm.addNative("PlayerInfoEquals", [](Vm& v, ScriptRun&, qb::Struct& p) {
        int player;
        uint32_t field;
        args(p, player, field);
        qb::Struct* st = status(v, player);
        if (!st) return false;
        bool any = false;
        for (const qb::Item& it : p.items) {
            if (!it.name) continue;
            const qb::Value* have = st->find(it.name);
            if (!have) return false;
            any = true;
            const bool keyish = it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr;
            if (keyish ? have->key != it.value.key : have->number() != it.value.number()) return false;
        }
        return any;
    });
    // GameMode_IsBandScoring: one score for the band (the cooperative modes,
    // <mode>_props cooperative = true) [C data gamemodes.qb; I: the rule].
    // GameMode_IsBandBattle: false (Metallica has no band battle mode) [I].
    if (!hudLegacy) vm.addNative("GameMode_IsBandScoring", [](Vm& v, ScriptRun&, qb::Struct&) {
        const qb::Value* gm = v.global(K("game_mode"));
        if (!gm) return false;
        if (const qb::Value* ps = v.global(qbkey::key(qbkey::name(gm->key) + "_props")); ps && ps->st)
            if (const qb::Value* c = v.globals().field(*ps->st, K("cooperative"))) return c->key == K("true") || c->number() != 0;
        return false;
    });
    if (!hudLegacy) vm.addNative("GameMode_IsBandBattle", [](Vm&, ScriptRun&, qb::Struct&) { return false; });
    // SetPlayerInfo <n> <field> = <value> (named items set those fields).
    vm.addNative("SetPlayerInfo", [](Vm& v, ScriptRun&, qb::Struct& p) {
        int player;
        uint32_t field;
        args(p, player, field);
        qb::Struct* st = status(v, player);
        if (!st) return false;
        for (const qb::Item& it : p.items)
            if (it.name) Vm::set(*st, it.name, it.value);
        // GD07_VMTRACE=2: each player's part as it is set (development aid).
        static const bool nTrace = [] { const char* e = SDL_getenv("GD07_VMTRACE"); return e && *e == '2'; }();
        if (const qb::Value* part = Vm::param(p, K("part")); nTrace && part)
            SDL_Log("qscript: SetPlayerInfo player %d part = %s", player, qbkey::name(part->key).c_str());
        return true;
    });
    // The game mode (game_mode = p1_quickplay ...): <mode>_props over
    // default_gamemode_props [C data gamemodes.qb; I: the merge].
    auto modeProp = [](Vm& v, uint32_t prop) -> qb::Value {
        const qb::Value* gm = v.global(K("game_mode"));
        const uint32_t mode = gm ? gm->key : 0;
        for (const std::string& name : {qbkey::name(mode) + "_props", std::string("default_gamemode_props")})
            if (const qb::Value* ps = v.global(qbkey::key(name)); ps && ps->st)
                if (const qb::Value* x = v.globals().field(*ps->st, prop)) return *x;
        return qb::Value{};
    };
    auto setLocal = [](ScriptRun& run, uint32_t name, const qb::Value& val) {
        if (run.frames.empty()) return;
        if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
        Vm::set(*run.frames.back().locals, name, val);
    };
    vm.addNative("GameMode_GetType", [modeProp, setLocal](Vm& v, ScriptRun& run, qb::Struct&) {
        setLocal(run, K("type"), modeProp(v, K("type")));
        return true;
    });
    vm.addNative("GameMode_GetProperty", [modeProp, setLocal](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* pr = Vm::param(p, K("prop"));
        if (!pr) return false;
        qb::Value val = modeProp(v, pr->key);
        if (val.type == qb::Type::None) return false;
        setLocal(run, pr->key, val);
        return Vm::truth(val);
    });
    // num_players (and num_players_shown: the same outside online play) [I].
    vm.addNative("GameMode_GetNumPlayers", [modeProp, setLocal](Vm& v, ScriptRun& run, qb::Struct&) {
        qb::Value n = modeProp(v, K("num_players"));
        if (n.type == qb::Type::None) n = Vm::makeInt(1);
        setLocal(run, K("num_players"), n);
        return true;
    });
    vm.addNative("GameMode_GetNumPlayersShown", [modeProp, setLocal](Vm& v, ScriptRun& run, qb::Struct&) {
        qb::Value n = modeProp(v, K("num_players"));
        if (n.type == qb::Type::None) n = Vm::makeInt(1);
        setLocal(run, K("num_players_shown"), n);
        return true;
    });
    vm.addNative("GameMode_GetMinPlayers", [modeProp, setLocal](Vm& v, ScriptRun& run, qb::Struct&) {
        qb::Value n = modeProp(v, K("min_players"));
        if (n.type == qb::Type::None) n = modeProp(v, K("num_players"));
        setLocal(run, K("min_players"), n);
        return true;
    });
    // SearchMusicianProfileArray array_name = <global array> id = <name>:
    // the index of the profile of that name -> index; false if none [C
    // 0x820044EC's native, by its use in get_musician_profile_struct_by_id; I].
    vm.addNative("SearchMusicianProfileArray", [setLocal](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* an = Vm::param(p, K("array_name"));
        const qb::Value* id = Vm::param(p, K("id"));
        if (!an || !id) return false;
        const qb::Value* arr = v.global(an->key);
        if (!arr || !arr->arr) return false;
        for (size_t i = 0; i < arr->arr->values.size(); ++i) {
            const qb::Value& e = arr->arr->values[i];
            if (!e.st) continue;
            const qb::Value* n = v.globals().field(*e.st, K("name"));
            if (n && n->key == id->key) {
                setLocal(run, K("index"), Vm::makeInt(int32_t(i)));
                return true;
            }
        }
        return false;
    });
    // GetUpperCaseString <string> -> uppercasestring [C use: the set list's sort keys].
    vm.addNative("GetUpperCaseString", [setLocal](Vm&, ScriptRun& run, qb::Struct& p) {
        std::string out;
        for (const qb::Item& it : p.items)
            if (!it.name && (it.value.type == qb::Type::String || it.value.type == qb::Type::WString)) {
                out = it.value.str;
                break;
            }
        for (char& c : out) c = char(std::toupper(static_cast<unsigned char>(c)));
        setLocal(run, K("uppercasestring"), Vm::makeString(out));
        return true;
    });
    // IsSongAvailable song = <song>: a song of the disc's set list (its first
    // audio bank on the disc; not a tutorial, test or debug chart) [I: D12,
    // the XEX's rule to find].
    vm.addNative("IsSongAvailable", [](Vm& v, ScriptRun&, qb::Struct& p) {
        const qb::Value* sg = Vm::param(p, K("song"));
        if (!sg) return false;
        std::string n = qbkey::name(sg->key);
        for (char& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
        static const char* const kOut[] = {"tut_", "synctest", "debug", "testtones", "placeholder", "drumstreamtest", "jamsession"};
        for (const char* o : kOut)
            if (n.find(o) != std::string::npos) return false;
        if (n.rfind("0x", 0) == 0) return false;
        const qb::Value* props = v.global(K("gh_songlist_props"));
        if (!props || !props->st) return false;
        const qb::Value* sp = v.globals().field(*props->st, sg->key);
        if (!sp || !sp->st) return false;
        const qb::Value* nm = v.globals().field(*sp->st, K("name"));
        return nm && !nm->str.empty() && v.songAvailable && v.songAvailable(nm->str);
    });
    // SortAndBuildSonglist songlist = [{song_checksum song_title song_artist}]
    // sortby = title_alphabetical | artist_alphabetical | career_order ->
    // sorted_songlist (the songs) [C use; I: the order of equal keys].
    vm.addNative("SortAndBuildSonglist", [setLocal](Vm&, ScriptRun& run, qb::Struct& p) {
        const qb::Value* list = Vm::param(p, K("songlist"));
        const qb::Value* by = Vm::param(p, K("sortby"));
        struct E {
            uint32_t song;
            std::string title, artist;
        };
        std::vector<E> es;
        if (list && list->arr)
            for (const qb::Value& e : list->arr->values) {
                if (!e.st) continue;
                E x{0, {}, {}};
                if (const qb::Value* s = e.st->find(K("song_checksum"))) x.song = s->key;
                if (const qb::Value* s = e.st->find(K("song_title"))) x.title = s->str;
                if (const qb::Value* s = e.st->find(K("song_artist"))) x.artist = s->str;
                es.push_back(std::move(x));
            }
        const uint32_t sb = by ? by->key : 0;
        if (sb == K("title_alphabetical"))
            std::stable_sort(es.begin(), es.end(), [](const E& a, const E& b) { return a.title < b.title; });
        else if (sb == K("artist_alphabetical"))
            std::stable_sort(es.begin(), es.end(), [](const E& a, const E& b) { return a.artist != b.artist ? a.artist < b.artist : a.title < b.title; });
        qb::Value out;
        out.type = qb::Type::Array;
        out.arr = std::make_shared<qb::Array>();
        out.arr->type = qb::Type::Key;
        for (const E& e : es) out.arr->values.push_back(Vm::makeKey(e.song));
        setLocal(run, K("sorted_songlist"), out);
        return true;
    });
    // isRBDrum {controller}: a Rock Band drum kit on that controller (the
    // boot's "optimal drumming" tip, boot_download_scan) [C script]; the port
    // reads no such kit as one [I].
    // Card 19: natives_game's IsRBDrum answers by the slot's instrument;
    // this stub only with GD07_CTRL_KIND_LEGACY=1 (or the ctrl natives' legacy).
    if (SDL_getenv("GD07_CTRL_KIND_LEGACY") || SDL_getenv("GD07_CTRL_NATIVES_LEGACY"))
        vm.addNative("isRBDrum", [](Vm&, ScriptRun&, qb::Struct&) { return false; });
    // CAS build queue (cas_build_queue.qb, GD10-020): GetLogicFrame ->
    // logicframe (the 60 Hz game frame; cas_queue_update waits
    // cas_queue_min_frames_between_jobs between jobs: without it the wait
    // never ended, cas_queue_current_job stayed set and the CAS screens'
    // cas_queue_block / block_menu_input waited for ever) [C scripts; I: the
    // frame counter's base].
    vm.addNative("GetLogicFrame", [setLocal](Vm& v, ScriptRun& run, qb::Struct&) {
        setLocal(run, K("logicframe"), Vm::makeInt(int32_t(v.clockMs() * 60.0 / 1000.0)));
        return true;
    });
    // GenerateChecksumFromStruct {structname | struct} -> structure_checksum:
    // a checksum of the struct's contents (the queue compares appearances by
    // it) [C scripts; I: the port's own hash, compared only with itself].
    vm.addNative("GenerateChecksumFromStruct", [setLocal](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* sv = Vm::param(p, K("structname"));
        if (!sv) sv = Vm::param(p, K("struct"));
        if (sv && (sv->type == qb::Type::Key || sv->type == qb::Type::KeyPtr)) sv = v.globals().find(sv->key);
        uint32_t h = 2166136261u;
        auto mix = [&h](uint32_t x) {
            for (int i = 0; i < 4; ++i) h = (h ^ ((x >> (8 * i)) & 0xFF)) * 16777619u;
        };
        std::function<void(const qb::Value&, int)> hv = [&](const qb::Value& x, int depth) {
            mix(uint32_t(x.type));
            if (depth > 16) return;
            switch (x.type) {
            case qb::Type::Int: mix(uint32_t(x.i)); break;
            case qb::Type::Float:
            case qb::Type::Vector:
            case qb::Type::Pair:
                for (float f : x.f) {
                    uint32_t u;
                    std::memcpy(&u, &f, 4);
                    mix(u);
                }
                break;
            case qb::Type::String:
            case qb::Type::WString:
                for (char c : x.str) mix(uint8_t(c));
                break;
            case qb::Type::Struct:
                if (x.st)
                    for (const qb::Item& it : x.st->items) mix(it.name), hv(it.value, depth + 1);
                break;
            case qb::Type::Array:
                if (x.arr)
                    for (const qb::Value& e : x.arr->values) hv(e, depth + 1);
                break;
            default: mix(x.key); break;
            }
        };
        if (sv) hv(*sv, 0);
        setLocal(run, K("structure_checksum"), Vm::makeKey(h));
        return true;
    });
    // CasCancelLoading / CASBlockForLoading / CasBlockForComposite: the
    // port's character loads are not cancelled midway nor waited on here
    // (the band view loads on its own) [C scripts; I].
    vm.addNative("CasCancelLoading", [](Vm&, ScriptRun&, qb::Struct&) { return true; });
    vm.addNative("CASBlockForLoading", [](Vm&, ScriptRun&, qb::Struct&) { return true; });
    vm.addNative("CasBlockForComposite", [](Vm&, ScriptRun&, qb::Struct&) { return true; });
    // ModelBuilderIsCompositingActive: true only while composite jobs are
    // still running (a counter each finished job takes 1 off); the block
    // loops until it is 0 and returns true. The port composites
    // synchronously (the counter is back to 0 before the build call
    // returns), so it is always false and CASWaitForComposite ends at once.
    // Unregistered, the bare name read as true in the condition and the band
    // logo's CASWaitForComposite polled for ever, so on a fresh profile the
    // CAS queue never emptied (cas_queue_wait after the rocker's genre)
    // [docs/spec/gd07_fresh_profile_cas.md].
    vm.addNative("ModelBuilderIsCompositingActive", [](Vm&, ScriptRun&, qb::Struct&) { return false; });
    // obj_getid: the element (object) the script runs on, as objid [C scripts].
    vm.addNative("obj_getid", [setLocal](Vm&, ScriptRun& run, qb::Struct&) {
        if (!run.object) return false;
        setLocal(run, K("objid"), Vm::makeKey(run.object));
        return true;
    });
}
