// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "ui/natives_flow.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <ctime>
#include <string>
#include <unordered_map>

#include "data/qbkey.h"
#include "render/gh3_shader.h"
#include "game/save.h"
#include "ui/glitches.h"
#include "script/globals.h"
#include "script/vm.h"

// The C functions the front-end flow calls (agents/scratch/flow_path.md
// section 15 lists them with their XEX addresses): the platform answers a
// PC port gives (a retail disc, a local profile signed in, a save device),
// script utilities, the event system and the pause state. Each is
// described with what the scripts need from it [C: the scripts' use;
// details I unless an address is given].
namespace {

uint32_t K(const char* s) { return qbkey::key(s); }

qb::Struct* locals(qs::ScriptRun& run) {
    if (run.frames.empty()) return nullptr;
    if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
    return run.frames.back().locals.get();
}

const qb::Value* firstUnnamed(const qb::Struct& p) {
    for (const qb::Item& it : p.items)
        if (it.name == 0) return &it.value;
    return nullptr;
}

}  // namespace

void addFlowNatives(qs::Vm& vm, FlowState& st) {
    using qs::ScriptRun;
    using qs::Vm;
    auto yes = [](Vm&, ScriptRun&, qb::Struct&) { return true; };
    auto no = [](Vm&, ScriptRun&, qb::Struct&) { return false; };
    // A retail disc: NotCD false, CD true (0x822873C8 / 0x822873B8) [C addresses; values I].
    vm.addNative("NotCD", no);
    vm.addNative("CD", yes);
    // A local profile is signed in; Xbox Live is not (not in the port).
    vm.addNative("CheckForSignIn", [](Vm&, ScriptRun&, qb::Struct& p) { return Vm::flag(p, K("local")); });
    // Aerosmith's nine new QScript C functions (GD06-003; cfuncs.tsv, re-found
    // in gd06's XEX by name). All answered offline, as GH3's sign-in / Live
    // path is (OPEN_QUESTIONS 4): no Xbox Live, no custom-soundtrack music.
    //  - RefreshXUserSigninInfo (0x820eb520) / ClearXUserSigninInfo (0x820eb588):
    //    refresh / clear the cached Xbox sign-in struct. No one is signed in to
    //    Live in the port; CheckForSignIn already answers "local", so these are
    //    no-ops (the script reads sign-in state through the existing predicates).
    //  - WriteSongDataToFile (0x820ecf20) / DeleteAllSongDataFromFile (0x820ed260)
    //    / ResetScoreUpdateReady (0x820ece08): per-song score bookkeeping to the
    //    save file; the port keeps scores through its own save path (gd04's), so
    //    these succeed as no-ops here (score wiring is M3).
    //  - DeleteAllTeslaEffectObjects (0x82150850): tears down the Tesla-lightning
    //    particle objects (new venue FX); SetLightMapOverlayParams (0x822755c0):
    //    feeds a venue light-map overlay parameter. Venue work is M4; no-op now.
    for (const char* n : {"RefreshXUserSigninInfo", "ClearXUserSigninInfo", "WriteSongDataToFile", "DeleteAllSongDataFromFile",
                          "ResetScoreUpdateReady", "DeleteAllTeslaEffectObjects"})
        vm.addNative(n, yes);
    // SetLightMapOverlayParams {cutofflow cutoffhigh}: c134.z / .w, each only
    // when given (no script calls it) [M: research/floor_r5_answers.md Q1].
    vm.addNative("SetLightMapOverlayParams", [](Vm&, ScriptRun&, qb::Struct& p) {
        const qb::Value* lo = Vm::param(p, K("cutofflow"));
        const qb::Value* hi = Vm::param(p, K("cutoffhigh"));
        const float l = lo ? float(lo->number()) : 0, h = hi ? float(hi->number()) : 0;
        gh3shader::setLightMapOverlayParams(lo ? &l : nullptr, hi ? &h : nullptr);
        return true;
    });
    //  - IsStarEntry (0x8210b2f8): whether a leaderboard entry is a "star"
    //    (star-power) entry; no Live leaderboards in the port, so false.
    //  - IsUserMusicPlaying (0x82280298): whether the player's own Xbox music
    //    (custom soundtrack) is playing; the port has none, so false.
    vm.addNative("IsStarEntry", no);
    vm.addNative("IsUserMusicPlaying", no);
    for (const char* n : {"GameProfileSettingsFinished", "StartGameProfileSettingsRead", "RefreshSigninStatus", "ReAcquireControllers",
                          "ResumeControllerChecking", "UnBindGuitarControllerStatus", "SetInput", "SetMenuAutoRepeatTimes",
                          "StartRendering_C", "StopRendering_C", "SetScreen",
                          "PrintScriptInfo", "UnPauseSpawnedScript", "OnExitRun", "ClearEventHandlerGroup",
                          "ResetEventHandlersFromTable", "RequireParams", "EnableUserMusic", "MassiveInit", "English",
                          "ClearDataBuffer", "SetRandomSeeds", "LockDSP", "UnLockDSP", "KillCamAnim", "PlayIGCCam",
                          "SetViewportProperties", "ScreenFX_ClearFXInstances", "ScreenFX_UpdateFXInstanceParams",
                          "ScreenFX_AddFXInstance", "ScreenFX_RemoveFXInstance", "HideObjectByType", "SetProgressionMaxDifficulty", "Init2DParticles",
                          "AddToMaterialLibrary", "SetFontProperties", "SetFontNonProportionalNumbers", "EnableRemoveSoundEntry",
                          "SetScenePermanent", "ParseNodeArray", "startup", "CreateBussSystem", "SetSoundBussParams", "SoundBussLock",
                          "SoundBussUnLock", "createsoundbusseffects", "SetSoundBussEffects", "createnodeflag", "LightShow_Init",
                          "LightShow_SetProcessors", "CreatePakManMap", "UnloadPak", "WaitUnloadPak",
                          // The song's streams are the native core's (D10, GD06-021): it starts,
                          // pauses and stops them itself, with the guitar volume it tracks
                          // [C scripts startpreloadpaused_song, begin_song, preload_song];
                          // practice's section preview replaces these (ui/song_preview.cpp).
                          "StartPreloadedStream", "PauseSound", "SetLastGuitarVolume",
                          // Achievements and leaderboard posts, dropped (GD06-013) [C scripts
                          // Achievements_SongWon, send_leader_board_message].
                          "AddParam", "GetNetID", "CheckAndWriteMakerAchievement"})
        vm.addNative(n, yes);
    for (const char* n : {"IsHost", "EnumContentFiles", "IsEnumContentFilesDamaged", "GetLatestContentIndexFile",
                          "GetContentFolderIndexFromFile", "French", "German", "Spanish", "Italian", "IsCreated", "CompositeObjectExists",
                          "IsInNodeArray", "IsMovieInBuffer", "IsMoviePreLoaded", "GetGameProfileSetting"})
        vm.addNative(n, no);
    vm.addNative("EnumContentFilesFinished", yes);
    // LoadFSB filename = <bank> numstreams [nowait] -> fsb_index (boot.md
    // 4.7; guitar_startup keeps it as streamall_fsb_index). The banks are
    // read by audio/fsb when played; the index counts the banks opened
    // from 0 [I: its value is not in boot.md].
    vm.addNative("LoadFSB", [](Vm&, ScriptRun& run, qb::Struct&) {
        static int next = 0;
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("fsb_index"), Vm::makeInt(next++));
        return true;
    });
    // StartKeyboardHandler (guitar_startup, NotCD builds only): a debug
    // native, nothing to do (boot.md 4.7).
    vm.addNative("StartKeyboardHandler", yes);
    // NetSessionFunc: no Xbox LIVE in the port, false. func = showsigninui /
    // showmarketplaceui open the system's sign-in / marketplace blade; the
    // scripts then wait for it to close (wait_for_blade_complete ->
    // wait_for_sysnotify_unpause: the flag sysnotify_handle_unpause sets as
    // the system unpauses). The port has no blade: it closes at once, so the
    // store's DOWNLOADS goes on to the content scan and back to the store
    // (before, the wait never ended: softlock, W12F-02 #165) [C scripts
    // store_select_downloads, online_select_downloads, bootup_check_for_sign_in,
    // wait_for_blade_complete, sysnotify_handle_unpause_console; I].
    vm.addNative("NetSessionFunc", [](Vm& v, ScriptRun&, qb::Struct& p) {
        if (const qb::Value* f = Vm::param(p, K("func")); f && (f->key == K("showsigninui") || f->key == K("showmarketplaceui")))
            v.spawn(K("sysnotify_handle_unpause_console"), qb::Struct{});
        return false;
    });
    // No system UI (guide, blades, notifications) ever pauses the port, so
    // sysnotify_handle_unpause goes on and sysnotify_wait_until_safe does not
    // wait (unregistered, their bare names read as true: the unpause returned
    // before its flag, or waited for ever) [C scripts sysnotify_handle_unpause,
    // sysnotify_wait_until_safe; I].
    vm.addNative("ShouldGameBePausedDueToSysNotification", [](Vm&, ScriptRun&, qb::Struct&) { return false; });
    vm.addNative("SystemUIDelayed", [](Vm&, ScriptRun&, qb::Struct&) { return false; });
    // GetDisplaySettings -> widescreen = true / false (boot.md 4.7; the
    // scripts test `<widescreen> = true`): the port draws a 16:9 frame.
    vm.addNative("GetDisplaySettings", [](Vm&, ScriptRun& run, qb::Struct&) {
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("widescreen"), Vm::makeKey(K("true")));
        return true;
    });
    // The save device: always present (the save folder); the folder and
    // file checks follow what is saved (M7) [I].
    vm.addNative("CardIsInSlot", yes);
    vm.addNative("NewShowStorageSelector", yes);
    vm.addNative("StorageSelectorFinished", yes);
    vm.addNative("MC_WaitAsyncOpsFinished", yes);
    // SaveToMemoryCard / LoadFromMemoryCard: the global tags as save.json
    // in the save folder (game/save.h); result = 1 on success [I: result use from the memcard scripts].
    vm.addNative("SaveToMemoryCard", [&st](Vm& v, ScriptRun& run, qb::Struct&) {
        std::string err;
        const bool ok = save::write(glitchesSaveView(v), v.globalTagSections, err);
        if (!ok) SDL_Log("save: %s", err.c_str());
        else st.saveExists = true, ++st.saves;
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("result"), Vm::makeInt(ok ? 1 : 0));
        return ok;
    });
    vm.addNative("LoadFromMemoryCard", [&st](Vm& v, ScriptRun& run, qb::Struct&) {
        std::string err;
        save::Tags tags;
        save::Sections sections;
        const bool ok = save::read(tags, sections, err);
        if (ok) {
            for (auto& [k, t] : tags) v.globalTags[k] = std::move(t);
            for (auto& [k, t] : sections) v.globalTagSections[k] = std::move(t);
            ++st.loads;
        } else {
            SDL_Log("save: %s", err.c_str());
        }
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("result"), Vm::makeInt(ok ? 1 : 0));
        return ok;
    });
    for (const char* n : {"MC_EnumerateFolders", "MC_SetActiveFolder", "MC_LoadTOCInActiveFolder", "MC_CreateFolder", "MC_DeleteFolder"})
        vm.addNative(n, [](Vm&, ScriptRun& run, qb::Struct&) {
            if (qb::Struct* l = locals(run)) Vm::set(*l, K("result"), Vm::makeInt(1));
            return true;
        });
    vm.addNative("MC_FolderExists", [&st](Vm&, ScriptRun&, qb::Struct&) { return st.saveExists; });
    vm.addNative("MC_HasActiveFolder", [&st](Vm&, ScriptRun&, qb::Struct&) { return st.saveExists; });
    vm.addNative("MemCardFileExists", [&st](Vm&, ScriptRun&, qb::Struct&) { return st.saveExists; });
    // ResetTimer / TimeGreaterThan <seconds>: a script timer [I: the 3 s popup].
    vm.addNative("ResetTimer", [&st](Vm& v, ScriptRun&, qb::Struct&) {
        st.timerMs = v.clockMs();
        return true;
    });
    vm.addNative("TimeGreaterThan", [&st](Vm& v, ScriptRun&, qb::Struct& p) {
        return v.clockMs() - st.timerMs >= double(Vm::number(Vm::positional(p), 0)) * 1000.0;
    });
    // Pause state (0x820EABD8 / 0x820EAC20 / 0x820EAC50).
    // GD06_PAUSELOG=1: who pauses and unpauses (development aid).
    static const bool pauseLog = SDL_getenv("GD06_PAUSELOG") != nullptr;
    auto who = [](ScriptRun& r) {
        std::string w;
        for (auto& f : r.frames) w += " > " + qbkey::name(f.code->name);
        return w;
    };
    vm.addNative("PauseGame", [&st, who](Vm&, ScriptRun& r, qb::Struct&) {
        if (pauseLog) SDL_Log("PauseGame%s", who(r).c_str());
        st.paused = true;
        return true;
    });
    vm.addNative("UnPauseGame", [&st, who](Vm&, ScriptRun& r, qb::Struct&) {
        if (pauseLog) SDL_Log("UnPauseGame%s", who(r).c_str());
        st.paused = false;
        return true;
    });
    vm.addNative("GameIsPaused", [&st](Vm&, ScriptRun&, qb::Struct&) { return st.paused; });
    // Script utilities.
    vm.addNative("ScriptExists", [](Vm& v, ScriptRun&, qb::Struct& p) {
        const qb::Value* n = firstUnnamed(p);
        const qb::Value* g = n ? v.globals().find(n->key) : nullptr;
        return (g && g->type == qb::Type::Script) || (n && v.hasNative(n->key));
    });
    vm.addNative("GlobalExists", [](Vm& v, ScriptRun&, qb::Struct& p) {
        const qb::Value* n = Vm::param(p, K("name"));
        if (!n) n = firstUnnamed(p);
        return n && v.globals().find(n->key) != nullptr;
    });
    // CastToInteger <local>: the local made an integer.
    vm.addNative("CastToInteger", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const qb::Value* n = firstUnnamed(p);
        qb::Struct* l = locals(run);
        if (!n || !l) return false;
        if (const qb::Value* v = Vm::param(*l, n->key)) Vm::set(*l, n->key, Vm::makeInt(int32_t(Vm::number(v, 0))));
        return true;
    });
    // cs_check_if_new_page dir = d icon_index = i total_guitarists = n ->
    // cs_go_new_page: the script reads `$ <icon_index>`, but its caller
    // passes the icon's number (`icon_index = $ <char_select_icon_index>`),
    // and `$` of a number names no global (0x821977A0's 0x4B case keeps the
    // argument's raw word as a global's key) [C], so the down test never
    // pages. A retail disc has at most 13 guitarists, g_cs_num_icons, and
    // never pages; Enable Cut Content's 17 (the Bone Men) need the second
    // page the menu is built for (cs_load_characters' starting_index,
    // cs_icon_id_next / _prev): the script's tests on the number. With 13
    // or fewer the answer is the script's on a retail disc (owner GD06-094)
    // [C script cs_check_if_new_page; I: the port's reading].
    vm.addNative("cs_check_if_new_page", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* iv = Vm::param(p, K("icon_index"));
        if (iv && (iv->type == qb::Type::Key || iv->type == qb::Type::KeyPtr)) iv = v.global(iv->key);
        const int icon = int(Vm::number(iv, 0));
        const int total = int(Vm::number(Vm::param(p, K("total_guitarists")), 0));
        const qb::Value* nIcons = v.global(K("g_cs_num_icons"));
        const int icons = nIcons ? int(nIcons->number()) : 13;
        const qb::Value* dir = Vm::param(p, K("dir"));
        const bool down = !dir || dir->key == K("down");
        const bool page = down ? (icon + 1 >= icons && total > icon + 1) : (icon - 1 < 0);
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("cs_go_new_page"), Vm::makeInt(page ? 1 : 0));
        return true;
    });
    vm.addNative("MathMin", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const float a = Vm::number(Vm::param(p, K("a")), 0), b = Vm::number(Vm::param(p, K("b")), 0);
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("min"), Vm::makeFloat(std::min(a, b)));
        return true;
    });
    vm.addNative("MathMax", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const float a = Vm::number(Vm::param(p, K("a")), 0), b = Vm::number(Vm::param(p, K("b")), 0);
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("max"), Vm::makeFloat(std::max(a, b)));
        return true;
    });
    // StringRemoveTrailingWhitespace string = s -> new_string [C use: confirm_band_name].
    vm.addNative("StringRemoveTrailingWhitespace", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const qb::Value* s = Vm::param(p, K("string"));
        if (!s) s = firstUnnamed(p);
        if (!s) return false;
        qb::Value out = *s;
        while (!out.str.empty() && (out.str.back() == ' ' || out.str.back() == '\t')) out.str.pop_back();
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("new_string"), out);
        return true;
    });
    // StringRemove Text = s remove = r new_string = <name>: s without r, in
    // the local <name> [C use: store_do_guitar_load's meshname; I: every occurrence].
    vm.addNative("StringRemove", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const qb::Value* s = Vm::param(p, K("Text"));
        const qb::Value* r = Vm::param(p, K("remove"));
        const qb::Value* n = Vm::param(p, K("new_string"));
        if (!s || (s->type != qb::Type::String && s->type != qb::Type::WString)) return false;
        qb::Value out = *s;
        if (r && !r->str.empty())
            for (size_t at; (at = out.str.find(r->str)) != std::string::npos;) out.str.erase(at, r->str.size());
        const uint32_t name = n && (n->type == qb::Type::Key || n->type == qb::Type::KeyPtr) ? n->key : K("new_string");
        if (qb::Struct* l = locals(run)) Vm::set(*l, name, out);
        return true;
    });
    // GetUpperCaseString <text> -> uppercasestring [C use: intro_song_info, the band-name date].
    vm.addNative("GetUpperCaseString", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const qb::Value* s = firstUnnamed(p);
        if (!s) return false;
        qb::Value out = *s;
        if (out.type != qb::Type::String && out.type != qb::Type::WString) out.type = qb::Type::WString;
        for (char& c : out.str)
            if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("uppercasestring"), out);
        return true;
    });
    // GetLocalSystemTime -> localsystemtime {year month (0..11, us_month_names'
    // index) dayofmonth hour minute second} [I: the field names from the scripts].
    vm.addNative("GetLocalSystemTime", [](Vm&, ScriptRun& run, qb::Struct&) {
        const std::time_t now = std::time(nullptr);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &now);
#else
        localtime_r(&now, &tm);
#endif
        qb::Value t;
        t.type = qb::Type::Struct;
        t.st = std::make_shared<qb::Struct>();
        Vm::set(*t.st, K("year"), Vm::makeInt(tm.tm_year + 1900));
        Vm::set(*t.st, K("month"), Vm::makeInt(tm.tm_mon));
        Vm::set(*t.st, K("dayofmonth"), Vm::makeInt(tm.tm_mday));
        Vm::set(*t.st, K("hour"), Vm::makeInt(tm.tm_hour));
        Vm::set(*t.st, K("minute"), Vm::makeInt(tm.tm_min));
        Vm::set(*t.st, K("second"), Vm::makeInt(tm.tm_sec));
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("localsystemtime"), t);
        return true;
    });
    vm.addNative("StringLength", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const qb::Value* s = Vm::param(p, K("string"));
        if (!s) s = firstUnnamed(p);
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("str_len"), Vm::makeInt(s ? int32_t(s->str.size()) : 0));
        return true;
    });
    // AddArrayElement array = a element = e -> array (the new array).
    vm.addNative("AddArrayElement", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const qb::Value* a = Vm::param(p, K("array"));
        const qb::Value* e = Vm::param(p, K("element"));
        if (!e) return false;
        qb::Value out;
        out.type = qb::Type::Array;
        out.arr = a && a->arr ? std::make_shared<qb::Array>(*a->arr) : std::make_shared<qb::Array>();
        if (out.arr->type == qb::Type::None) out.arr->type = e->type;
        out.arr->values.push_back(*e);
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("array"), out);
        return true;
    });
    // RemoveArrayElement array = a index = i -> array (a copy without element
    // i) [C script store_prune_guitar_finishes: the finishes a guitar lacks].
    vm.addNative("RemoveArrayElement", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const qb::Value* a = Vm::param(p, K("array"));
        const int i = int(Vm::number(Vm::param(p, K("index")), -1));
        qb::Value out;
        out.type = qb::Type::Array;
        out.arr = a && a->arr ? std::make_shared<qb::Array>(*a->arr) : std::make_shared<qb::Array>();
        if (i >= 0 && size_t(i) < out.arr->values.size()) out.arr->values.erase(out.arr->values.begin() + i);
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("array"), out);
        return true;
    });
    // Goto <script> params: runs it in place of the rest of the caller [I].
    vm.addNative("Goto", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* s = firstUnnamed(p);
        if (!s || run.frames.empty()) return false;
        qb::Struct params;
        if (const qb::Value* ps = Vm::param(p, K("params")); ps && ps->st) params = *ps->st;
        auto c = v.code(s->key);
        if (!c && run.frames.back().locals) {
            // A local naming the script (memcard_sequence_quit's `goto MemcardDoneScript`) [C data].
            if (const qb::Value* lv = Vm::param(*run.frames.back().locals, s->key))
                if (lv->type == qb::Type::Key || lv->type == qb::Type::KeyPtr) c = v.code(lv->key);
        }
        if (!c)
            if (const qb::Value* gv = v.globals().find(s->key); gv && gv->type == qb::Type::Key) c = v.code(gv->key);
        if (!c) {
            v.logOnce("Goto: no script " + qbkey::name(s->key));
            return false;
        }
        qs::Frame f;
        f.code = c;
        f.locals = std::make_shared<qb::Struct>(params);
        run.frames.back() = std::move(f);
        return true;
    });
    // The event system: SetEventHandler event = e scr = s [params]; BroadcastEvent type = e data = {..}
    // runs every handler (0x82266088, 0x82158160) [I: handlers per script object, here global].
    vm.addNative("SetEventHandler", [&st](Vm&, ScriptRun&, qb::Struct& p) {
        const qb::Value* e = Vm::param(p, K("event"));
        const qb::Value* s = Vm::param(p, K("scr"));
        if (!e || !s) return false;
        FlowState::Handler h{e->key, s->key, {}};
        if (const qb::Value* ps = Vm::param(p, K("params")); ps && ps->st) h.params = *ps->st;
        st.handlers.push_back(std::move(h));
        return true;
    });
    vm.addNative("BroadcastEvent", [&st](Vm& v, ScriptRun&, qb::Struct& p) {
        const qb::Value* t = Vm::param(p, K("type"));
        if (!t) return false;
        qb::Struct data;
        if (const qb::Value* d = Vm::param(p, K("data")); d && d->st) data = *d->st;
        ++st.broadcasts;
        st.lastBroadcast = t->key;
        if (st.onBroadcast) st.onBroadcast(t->key);
        for (const FlowState::Handler& h : st.handlers) {
            if (h.event != t->key) continue;
            qb::Struct params = h.params;
            for (const qb::Item& it : data.items) Vm::set(params, it.name, it.value);
            v.spawn(h.script, params);
        }
        return true;
    });
}
