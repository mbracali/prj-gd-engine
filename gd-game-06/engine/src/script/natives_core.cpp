// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "script/natives_core.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>
#include <string>

#include "data/qbkey.h"

// The engine-independent C functions every script uses: waits, globals,
// spawning, structures and arrays, text formatting. Each lists the
// cfuncs.tsv address it reimplements; the behaviour is read from the
// scripts' use [I] until each is confirmed in its code (docs/qscript.md).
namespace qs {

namespace {

uint32_t K(const char* s) { return qbkey::key(s); }

// printf-style text with %s %d %f %i and %% from the params (FormatText,
// printf): `%s` takes the next named param s, d, ... in order of the letters
// QScript uses: s=, d=, f=, a=, b= ... [I].
std::string format(const std::string& fmt, const qb::Struct& p, Vm& vm) {
    // usecommas: thousands separators (the scores, the cash) [I: the name];
    // decimalplaces = n: floats with n decimals, 3 by default [C 0x82264F88].
    const bool commas = Vm::flag(p, K("usecommas"));
    const qb::Value* places = Vm::param(p, K("decimalplaces"));
    auto withCommas = [](std::string d) {
        const size_t start = !d.empty() && d[0] == '-' ? 1 : 0;
        for (int at = int(d.size()) - 3; at > int(start); at -= 3) d.insert(size_t(at), ",");
        return d;
    };
    std::string out;
    for (size_t i = 0; i < fmt.size(); ++i) {
        if (fmt[i] != '%' || i + 1 >= fmt.size()) {
            out += fmt[i];
            continue;
        }
        const char c = fmt[i + 1];
        if (c == '%') {
            out += '%';
            ++i;
            continue;
        }
        // %<letter>: the parameter named by that letter (%s -> s, %d -> d).
        const qb::Value* v = Vm::param(p, qbkey::key(std::string(1, c)));
        ++i;
        if (!v) continue;
        // A key naming a global number prints the number (add_text_to_column's
        // `d = <arg> column_elements`, a checksumName) [I].
        if (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr)
            if (const qb::Value* g = vm.global(v->key); g && (g->type == qb::Type::Int || g->type == qb::Type::Float)) v = g;
        char buf[64];
        switch (v->type) {
        case qb::Type::Int:
            std::snprintf(buf, sizeof buf, "%d", v->i);
            out += commas ? withCommas(buf) : std::string(buf);
            break;
        case qb::Type::Float:
            // "%.<decimalplaces>f", 3 places by default [C 0x82264F88: li r26,3; 0x822649F0 "%%.%df"].
            std::snprintf(buf, sizeof buf, "%.*f", places ? std::clamp(int(Vm::number(places, 3)), 0, 9) : 3, double(v->f[0]));
            out += buf;
            break;
        case qb::Type::String:
        case qb::Type::WString: out += v->str; break;
        case qb::Type::Key:
        case qb::Type::KeyPtr: out += qbkey::name(v->key); break;
        default: break;
        }
    }
    return out;
}

const qb::Value* first(const qb::Struct& p) {
    for (const qb::Item& it : p.items)
        if (it.name == 0) return &it.value;
    return nullptr;
}

}  // namespace

void addCoreNatives(Vm& vm) {
    // Wait <n> [seconds|frames|gameframes]: suspends the script [I: units
    // default to frames when no unit flag].
    vm.addNative("Wait", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* n = Vm::positional(p);
        float amount = Vm::number(n, 1);
        if (Vm::flag(p, K("seconds")) || Vm::flag(p, K("second"))) {
            // ignoreslomo: on the unscaled clock (boot.md 4.4). The duration
            // truncated to whole ms first (seconds x 1000 toward zero, 4.7).
            run.waitTrue = Vm::flag(p, K("ignoreslomo"));
            // Our one script pass runs after the frame's clock step, so the
            // start frame's delta counts at once (4.7, waits after the step).
            const double ms = std::trunc(double(amount) * 1000.0);
            run.waitLenS = float(ms * 0.001);
            run.waitSumS = float((run.waitTrue ? v.trueFrameMs() : v.frameMs()) / 1000.0);
        } else {
            run.waitFrames = std::max(1, int(amount + 0.5f));
        }
        return true;
    });
    // SetSlomo <factor>: the slow-motion factor of the frames' delta time
    // (boot.md 4.6; tutorials pause with 0.0 and wait ignoreslomo).
    vm.addNative("SetSlomo", [](Vm& v, ScriptRun&, qb::Struct& p) {
        if (const qb::Value* f = Vm::positional(p); f && (f->type == qb::Type::Float || f->type == qb::Type::Int)) v.setSlomo(f->number());
        return true;
    });
    // SetSpawnInstanceLimits max = n management = ignore_spawn_request: a
    // second start of the calling script does nothing (boot.md 4.4;
    // Menu_Music_On's first line). Other management values: none on the disc.
    vm.addNative("SetSpawnInstanceLimits", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* m = Vm::param(p, K("management"));
        if (!m || m->key != K("ignore_spawn_request") || run.frames.empty() || !run.frames.back().code) return true;
        v.setSpawnLimit(run.frames.back().code->name, int(Vm::number(Vm::param(p, K("max")), 1)));
        return true;
    });
    // change <global> = value [C: the scripts' `change name = value`].
    // Also `change structurename = S field = v ...` (fields of the global
    // struct S) and `change globalname = G newvalue = v` (the global G
    // named by a key) [C use: player_status, unlock_cheat].
    vm.addNative("change", [](Vm& v, ScriptRun&, qb::Struct& p) {
        if (const qb::Value* sn = Vm::param(p, K("structurename"))) {
            const qb::Value* cur = v.global(sn->key);
            qb::Value st;
            st.type = qb::Type::Struct;
            st.st = cur && cur->st ? std::make_shared<qb::Struct>(*cur->st) : std::make_shared<qb::Struct>();
            for (const qb::Item& it : p.items)
                if (it.name && it.name != K("structurename")) Vm::set(*st.st, it.name, it.value);
            v.setGlobal(sn->key, st);
            return true;
        }
        if (const qb::Value* gn = Vm::param(p, K("globalname"))) {
            if (const qb::Value* nv = Vm::param(p, K("newvalue"))) v.setGlobal(gn->key, *nv);
            return true;
        }
        for (const qb::Item& it : p.items)
            if (it.name) v.setGlobal(it.name, it.value);
        return true;
    });
    vm.addNative("printf", [](Vm&, ScriptRun&, qb::Struct&) { return true; });
    vm.addNative("printstruct", [](Vm&, ScriptRun&, qb::Struct&) { return true; });
    vm.addNative("ScriptAssert", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* s = first(p);
        v.logOnce("ScriptAssert in " + qbkey::name(run.name) + ": " + (s ? format(s->str, p, v) : std::string()));
        return true;
    });
    // GetPlatform -> platform = Xenon (boot.md 4.7), in every script
    // (create_overwrite_menu's empty Xenon case: boot.md 4.8).
    vm.addNative("GetPlatform", [](Vm&, ScriptRun& run, qb::Struct&) {
        if (!run.frames.empty() && run.frames.back().locals) Vm::set(*run.frames.back().locals, K("platform"), Vm::makeKey(K("Xenon")));
        return true;
    });
    vm.addNative("IsXenon", [](Vm&, ScriptRun&, qb::Struct&) { return true; });
    vm.addNative("IsPS3", [](Vm&, ScriptRun&, qb::Struct&) { return false; });
    vm.addNative("IsPS2", [](Vm&, ScriptRun&, qb::Struct&) { return false; });
    vm.addNative("IsFmodEnabled", [](Vm&, ScriptRun&, qb::Struct&) { return true; });
    // SpawnScriptNow / SpawnScriptLater <script> params = {...} id = x.
    auto spawn = [](Vm& v, ScriptRun& run, qb::Struct& p, bool now) {
        const qb::Value* s = first(p);
        if (!s || s->type != qb::Type::Key) return false;
        qb::Struct params;
        if (const qb::Value* ps = Vm::param(p, K("params")); ps && ps->st) params = *ps->st;
        // GD06_SPAWNLOG=<script>: who spawns it (development aid).
        static const char* spawnLog = SDL_getenv("GD06_SPAWNLOG");
        if (spawnLog && qbkey::key(spawnLog) == s->key) {
            std::string w;
            for (auto& f : run.frames) w += " > " + qbkey::name(f.code->name);
            SDL_Log("spawn %s by%s", spawnLog, w.c_str());
        }
        const uint32_t id = v.spawn(s->key, params, run.id);
        if (const qb::Value* sid = Vm::param(p, K("id")))
            for (auto& r : v.runs())
                if (r->id == id) r->type = sid->key;
        if (id && now) v.runNow(id);
        return id != 0;
    };
    vm.addNative("SpawnScriptNow", [spawn](Vm& v, ScriptRun& run, qb::Struct& p) { return spawn(v, run, p, true); });
    vm.addNative("SpawnScriptLater", [spawn](Vm& v, ScriptRun& run, qb::Struct& p) { return spawn(v, run, p, false); });
    // SpawnScript: later unless updateimmediately is set [C 0x8226A048].
    vm.addNative("SpawnScript", [spawn](Vm& v, ScriptRun& run, qb::Struct& p) {
        return spawn(v, run, p, Vm::number(Vm::param(p, K("updateimmediately")), 0) != 0);
    });
    vm.addNative("KillSpawnedScript", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        if (const qb::Value* n = Vm::param(p, K("name"))) v.killByName(n->key);
        if (const qb::Value* id = Vm::param(p, K("id")))
            for (auto& r : v.runs())
                if (r->type == id->key && r.get() != &run) r->finished = true;
        return true;
    });
    vm.addNative("ScriptIsRunning", [](Vm& v, ScriptRun&, qb::Struct& p) {
        const qb::Value* s = first(p);
        return s && v.running(s->key);
    });
    // GotParam <name>: the calling script has a parameter of that name.
    vm.addNative("GotParam", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const qb::Value* n = first(p);
        if (!n || run.frames.empty() || !run.frames.back().locals) return false;
        for (const qb::Item& it : run.frames.back().locals->items)
            if (it.name == n->key || (it.name == 0 && it.value.type == qb::Type::Key && it.value.key == n->key)) return true;
        return false;
    });
    // StructureContains structure = s name = n.
    vm.addNative("StructureContains", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* s = Vm::param(p, K("structure"));
        const qb::Value* n = Vm::param(p, K("name"));
        if (!n) n = first(p);
        // A key names the global struct [C data: start_flow_manager passes the flow state's key].
        if (s && (s->type == qb::Type::Key || s->type == qb::Type::KeyPtr)) s = v.global(s->key);
        if (!s || !n || s->type != qb::Type::Struct || !s->st) return false;
        // Enhanced > Enable Cut Content: the debug_only flag reads as absent,
        // so the musician profiles (the BoneMan characters) and the venues
        // (z_credits, z_soundcheck) GH3 keeps out of its menus show; the
        // viewer zone stays out [C scripts get_valid_character_index,
        // create_select_venue_menu; I: the port's switch].
        // Not in quick play's random guitarist (quickplay_start_song:
        // cs_get_total_guitarists, get_valid_character_index): the option
        // shows the cut characters to pick, it does not deal them out at
        // random, so a quick play song gets GH3's own (owner GD06-091).
        if (Vm::cutContent && n->key == K("debug_only") && !run.calledFrom(K("quickplay_start_song"))) {
            const qb::Value* nm = v.globals().field(*s->st, K("name"));
            const bool viewer = nm && (nm->type == qb::Type::String || nm->type == qb::Type::WString) && nm->str == "z_viewer";
            if (!viewer) return false;
        }
        if (v.globals().field(*s->st, n->key) != nullptr) return true;
        // A flag (a nameless key, `$boss` / `$encorep1` in GH3_Career_Songs'
        // tiers) counts too: Progression_GetBossSong finds a tier's boss so,
        // and leaves the encore out of its count [C script; I: the native's
        // flag test, which the script relies on].
        for (const qb::Item& it : s->st->items)
            if (!it.name && (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) && it.value.key == n->key) return true;
        return false;
    });
    // GetArraySize <array> -> array_size.
    // GetArraySize <array> | <name> globalarray (a global array by its name,
    // `{ $musician_instrument $globalarray }`) -> array_size [C use].
    vm.addNative("GetArraySize", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* a = first(p);
        if (a && (a->type == qb::Type::Key || a->type == qb::Type::KeyPtr) && a->key != K("globalarray")) {
            const qb::Value* g = v.global(a->key);
            if (!g && !run.frames.empty() && run.frames.back().locals) g = Vm::param(*run.frames.back().locals, a->key);
            if (g) a = g;
        }
        const int n = a && a->type == qb::Type::Array && a->arr ? int(a->arr->values.size()) : 0;
        if (!run.frames.empty() && run.frames.back().locals) Vm::set(*run.frames.back().locals, K("array_size"), Vm::makeInt(n));
        return true;
    });
    // FormatText checksumName = x / TextName = x 'fmt' params.
    vm.addNative("FormatText", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* f = nullptr;
        for (const qb::Item& it : p.items)
            if (it.name == 0 && (it.value.type == qb::Type::String || it.value.type == qb::Type::WString)) f = &it.value;
        if (!f || run.frames.empty()) return false;
        const std::string text = format(f->str, p, v);
        if (static const bool fl = SDL_getenv("GD06_FMTLOG") != nullptr; fl) SDL_Log("FormatText '%s' -> '%s'", f->str.c_str(), text.c_str());
        if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
        if (const qb::Value* c = Vm::param(p, K("checksumName"))) {
            qbkey::names().add(text);
            Vm::set(*run.frames.back().locals, c->key, Vm::makeKey(qbkey::key(text)));
        }
        if (const qb::Value* t = Vm::param(p, K("TextName"))) {
            qb::Value s = Vm::makeString(text);
            s.type = qb::Type::WString;
            Vm::set(*run.frames.back().locals, t->key, s);
        }
        return true;
    });
    // GetTrueStartTime -> starttime: the real time in ms, not slowed (boot.md 4.7).
    vm.addNative("GetTrueStartTime", [](Vm&, ScriptRun& run, qb::Struct&) {
        if (!run.frames.empty() && run.frames.back().locals)
            Vm::set(*run.frames.back().locals, K("starttime"), Vm::makeInt(int32_t(Vm::realMs())));
        return true;
    });
    vm.addNative("GetStartTime", [](Vm& v, ScriptRun& run, qb::Struct&) {
        if (!run.frames.empty() && run.frames.back().locals)
            Vm::set(*run.frames.back().locals, K("starttime"), Vm::makeInt(int32_t(v.clockMs())));
        return true;
    });
    // GetTrueElapsedTime starttime = t -> elapsedtime: real ms since t
    // (boot.md 4.7). Its one caller is guitar_startup's legal-screen wait, a
    // loop without a Wait: it runs to its end within the call, as on the
    // console (boot.md 2.12, 4.4), the legal screen kept on the screen
    // meanwhile (Vm::onNative). A 0.5 ms sleep per call spares the CPU.
    vm.addNative("GetTrueElapsedTime", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const double start = Vm::number(Vm::param(p, K("starttime")), 0);
        SDL_DelayNS(500000);
        if (!run.frames.empty() && run.frames.back().locals)
            Vm::set(*run.frames.back().locals, K("elapsedtime"), Vm::makeInt(int32_t(int64_t(Vm::realMs()) - int64_t(start))));
        return true;
    });
    vm.addNative("GetElapsedTime", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const float start = Vm::number(Vm::param(p, K("starttime")), 0);
        if (!run.frames.empty() && run.frames.back().locals)
            Vm::set(*run.frames.back().locals, K("elapsedtime"), Vm::makeInt(int32_t(v.clockMs() - start)));
        return true;
    });
    // GetRandomValue name = n a = lo b = hi [integer] (boot.md 4.7, stage.md
    // 2.2): integer: a, b swapped when a > b, a + a generator A draw over
    // b - a + 1 values. Else k = a draw over R values, R the
    // resolution (default 1000; its parameter's name is not in boot.md:
    // `resolution` [I], unused on the disc), n = a + (b - a) k / (R - 1), a float.
    vm.addNative("GetRandomValue", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* n = Vm::param(p, K("name"));
        if (!n || run.frames.empty() || !run.frames.back().locals) return false;
        if (Vm::flag(p, K("integer"))) {
            // a + one draw of generator A with n = b - a + 1 (stage.md 2.2).
            int64_t a = int64_t(Vm::number(Vm::param(p, K("a")), 0)), b = int64_t(Vm::number(Vm::param(p, K("b")), 1));
            if (a > b) std::swap(a, b);
            Vm::set(*run.frames.back().locals, n->key, Vm::makeInt(int32_t(a + v.genA().draw(int32_t(b - a + 1)))));
        } else {
            // The float form's draw: one draw of generator A with n = R
            // (the count of steps; how the console draws it: UNKNOWN).
            const float a = Vm::number(Vm::param(p, K("a")), 0), b = Vm::number(Vm::param(p, K("b")), 1);
            const int64_t r = std::max<int64_t>(2, int64_t(Vm::number(Vm::param(p, K("resolution")), 1000)));
            const int64_t k = v.genA().draw(int32_t(r));
            Vm::set(*run.frames.back().locals, n->key, Vm::makeFloat(a + (b - a) * float(k) / float(r - 1)));
        }
        return true;
    });
    // PermuteArray array = a newarrayname = n: a shuffled copy of a as the
    // local n (the gig money's deductions) [I: create_deductions_list reads it].
    vm.addNative("PermuteArray", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* a = Vm::param(p, K("array"));
        const qb::Value* n = Vm::param(p, K("newarrayname"));
        if (!a || !n || a->type != qb::Type::Array || !a->arr || run.frames.empty() || !run.frames.back().locals) return false;
        qb::Value out = *a;
        out.arr = std::make_shared<qb::Array>(*a->arr);
        auto& vals = out.arr->values;
        for (size_t i = vals.size(); i > 1; --i) std::swap(vals[i - 1], vals[size_t(v.rng()() % i)]);
        Vm::set(*run.frames.back().locals, n->key, out);
        return true;
    });
    // SetArrayElement arrayname = a [globalarray] index = i newvalue = v: one
    // element of a global (or the caller's local) array, copied on write [I].
    vm.addNative("SetArrayElement", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* name = Vm::param(p, K("arrayname"));
        const qb::Value* idx = Vm::param(p, K("index"));
        const qb::Value* nv = Vm::param(p, K("newvalue"));
        if (!name || !idx || !nv) return false;
        const int i = int(Vm::number(idx, -1));
        qb::Value arr;
        if (Vm::flag(p, K("globalarray"))) {
            if (const qb::Value* g = v.global(name->key)) arr = *g;
        } else if (!run.frames.empty() && run.frames.back().locals) {
            if (const qb::Value* l = Vm::param(*run.frames.back().locals, name->key)) arr = *l;
        }
        if (arr.type != qb::Type::Array || !arr.arr || i < 0 || size_t(i) >= arr.arr->values.size()) return false;
        arr.arr = std::make_shared<qb::Array>(*arr.arr);
        arr.arr->values[size_t(i)] = *nv;
        if (Vm::flag(p, K("globalarray"))) v.setGlobal(name->key, arr);
        else Vm::set(*run.frames.back().locals, name->key, arr);
        return true;
    });
    // GetGlobalTags <tag>: the tag's fields into the caller's parameters;
    // false when the tag was never set. SetGlobalTags <tag> params = {...}.
    vm.addNative("GetGlobalTags", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* tag = first(p);
        if (!tag) return false;
        auto it = v.globalTags.find(tag->key);
        // GD06_TAGLOG=<tag name>: log that tag's reads (development aid).
        static const char* tagLog = SDL_getenv("GD06_TAGLOG");
        if (tagLog && qbkey::key(tagLog) == tag->key) {
            std::string d = it == v.globalTags.end() ? "missing" : "";
            if (it != v.globalTags.end())
                for (const qb::Item& item : it->second.items)
                    d += qbkey::name(item.name) + "=" + qb::typeName(item.value.type) + ":" +
                         (item.value.type == qb::Type::Int                                           ? std::to_string(item.value.i)
                          : item.value.type == qb::Type::Key || item.value.type == qb::Type::KeyPtr ? qbkey::name(item.value.key)
                                                                                                    : item.value.str) +
                         " ";
            SDL_Log("tag %s read: %s", tagLog, d.c_str());
        }
        if (it == v.globalTags.end()) return false;
        if (!run.frames.empty()) {
            if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
            const qb::Value* only = Vm::param(p, K("param"));
            for (const qb::Item& item : it->second.items)
                if (!only || item.name == only->key) Vm::set(*run.frames.back().locals, item.name, item.value);
        }
        return true;
    });
    vm.addNative("SetGlobalTags", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* tag = first(p);
        if (!tag) return false;
        static const char* tagLog = SDL_getenv("GD06_TAGLOG");  // and its writes, with the script
        if (tagLog && qbkey::key(tagLog) == tag->key)
            SDL_Log("tag %s set by %s", tagLog, run.frames.empty() ? "?" : qbkey::name(run.frames.back().code->name).c_str());
        qb::Struct& t = v.globalTags[tag->key];
        if (const qb::Value* ps = Vm::param(p, K("params")); ps && ps->st)
            for (const qb::Item& item : v.globals().expand(*ps->st)) Vm::set(t, item.name, item.value);
        return true;
    });
    // PushGlobalTags <tag> section = S: the tag's current fields kept in
    // section S; PopGlobalTags section = S: every tag kept there restored
    // (push_bandtags / pop_bandtags swap a band's career in and out)
    // [I: from the scripts; natives 0x821239D0 / 0x82123A98].
    vm.addNative("PushGlobalTags", [](Vm& v, ScriptRun&, qb::Struct& p) {
        const qb::Value* tag = first(p);
        const qb::Value* sec = Vm::param(p, K("section"));
        if (!tag || !sec) return false;
        auto it = v.globalTags.find(tag->key);
        v.globalTagSections[sec->key][tag->key] = it == v.globalTags.end() ? qb::Struct{} : it->second;
        if (v.onTagSection) v.onTagSection(v, sec->key, false);
        return true;
    });
    vm.addNative("PopGlobalTags", [](Vm& v, ScriptRun&, qb::Struct& p) {
        const qb::Value* sec = Vm::param(p, K("section"));
        if (!sec) return false;
        auto it = v.globalTagSections.find(sec->key);
        if (it == v.globalTagSections.end()) return false;
        for (const auto& [k, st] : it->second) v.globalTags[k] = st;
        if (v.onTagSection) v.onTagSection(v, sec->key, true);
        return true;
    });
    // AddParams <struct>: merged into the caller's parameters [I].
    vm.addNative("AddParams", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        if (run.frames.empty()) return false;
        if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
        for (const qb::Item& it : p.items) {
            if (it.name == 0 && it.value.type == qb::Type::Struct && it.value.st)
                for (const qb::Item& s2 : v.globals().expand(*it.value.st)) Vm::set(*run.frames.back().locals, s2.name, s2.value);
            else if (it.name)
                Vm::set(*run.frames.back().locals, it.name, it.value);
        }
        return true;
    });
    // ExtendCRC <key> <text|int> out = name: the key's CRC continued with the
    // text (QB keys are the running CRC, so this is the key of name + text) [I].
    vm.addNative("ExtendCRC", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const qb::Value* base = nullptr;
        std::string suffix;
        for (const qb::Item& it : p.items) {
            if (it.name) continue;
            if (!base && (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr)) base = &it.value;
            else if (it.value.type == qb::Type::String || it.value.type == qb::Type::WString) suffix = it.value.str;
            else if (it.value.type == qb::Type::Int) suffix = std::to_string(it.value.i);
        }
        const qb::Value* out = Vm::param(p, K("out"));
        if (!base || !out || run.frames.empty()) return false;
        uint32_t c = base->key;
        for (char ch : suffix) c = qbkey::detail::kTable[(c ^ uint8_t(qbkey::detail::lower(ch))) & 0xFF] ^ (c >> 8);
        if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
        Vm::set(*run.frames.back().locals, out->key, Vm::makeKey(c));
        return true;
    });
    vm.addNative("AppendSuffixToChecksum", [](Vm&, ScriptRun& run, qb::Struct& p) {
        const qb::Value* base = Vm::param(p, K("base"));
        const qb::Value* suf = Vm::param(p, K("suffixstring"));
        if (!base || !suf || run.frames.empty()) return false;
        uint32_t c = base->key;
        for (char ch : suf->str) c = qbkey::detail::kTable[(c ^ uint8_t(qbkey::detail::lower(ch))) & 0xFF] ^ (c >> 8);
        if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
        Vm::set(*run.frames.back().locals, K("appended_id"), Vm::makeKey(c));
        return true;
    });
    // Block: the script waits for an event that nothing sends yet [I].
    // Block: waits for good; with `anytypes = [...]` until one of those event
    // types is launched (Venue_PulseOnEvents' drumkick_left / _right) [C script].
    vm.addNative("Block", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        std::vector<std::pair<uint32_t, uint64_t>> seen;
        if (const qb::Value* a = Vm::param(p, qbkey::key("anytypes")); a && a->arr)
            for (const qb::Value& e : a->arr->values) seen.push_back({e.key, v.eventSeq(e.key)});
        if (seen.empty()) {
            run.waitFor = [] { return false; };
            return true;
        }
        Vm* vm = &v;
        run.waitFor = [vm, seen] {
            for (const auto& [type, seq] : seen)
                if (vm->eventSeq(type) != seq) return true;
            return false;
        };
        return true;
    });
    // The data buffers (the replay recorder: guitar_startup's AllocateDataBuffer
    // name = replay; gem_scroller's ClearDataBuffer and DataBufferPut*; the
    // replay menu's restart_gem_scroller {replay = <file>}: ReadDataBuffer, then
    // DataBufferGet* in the order they were put; playback_timer's
    // DataBufferGetFloat) [C scripts]. A named byte buffer with one write and
    // one read cursor: a put appends, a get reads the next value into the
    // caller's <int> / <float> / <checksum> and fails past the end [I: the
    // layout is the port's, 4 big-endian bytes per value; `bytes = n` (the
    // difficulty checksums, 16) takes n bytes, the key in the first 4].
    // ReadDataBuffer loads a file of that layout (none is written: the console
    // build's replays never left the dev kit) and fails when there is none.
    struct DataBuffer {
        std::vector<uint8_t> data;
        size_t read = 0;
    };
    auto buffers = std::make_shared<std::unordered_map<uint32_t, DataBuffer>>();
    auto bufName = [](const qb::Struct& p) {
        const qb::Value* n = Vm::param(p, K("name"));
        return n && (n->type == qb::Type::Key || n->type == qb::Type::KeyPtr) ? n->key : 0u;
    };
    auto slot = [](const qb::Struct& p) {
        const qb::Value* b = Vm::param(p, K("bytes"));
        return b ? std::max<size_t>(4, size_t(std::max(0.0f, b->number()))) : size_t(4);
    };
    vm.addNative("AllocateDataBuffer", [buffers, bufName](Vm&, ScriptRun&, qb::Struct& p) {
        (*buffers)[bufName(p)] = DataBuffer{};
        return true;
    });
    vm.addNative("ClearDataBuffer", [buffers, bufName](Vm&, ScriptRun&, qb::Struct& p) {
        (*buffers)[bufName(p)] = DataBuffer{};
        return true;
    });
    auto put = [buffers, bufName, slot](qb::Struct& p, uint32_t bits) {
        DataBuffer& b = (*buffers)[bufName(p)];
        const size_t n = slot(p);
        for (int i = 3; i >= 0; --i) b.data.push_back(uint8_t(bits >> (8 * i)));
        b.data.resize(b.data.size() + (n - 4), 0);
    };
    auto value = [](const qb::Struct& p) { return Vm::param(p, K("value")); };
    vm.addNative("DataBufferPutInt", [put, value](Vm&, ScriptRun&, qb::Struct& p) {
        const qb::Value* v = value(p);
        put(p, uint32_t(int32_t(v ? v->number() : 0)));
        return true;
    });
    vm.addNative("DataBufferPutFloat", [put, value](Vm&, ScriptRun&, qb::Struct& p) {
        const qb::Value* v = value(p);
        const float f = v ? v->number() : 0.0f;
        uint32_t bits = 0;
        std::memcpy(&bits, &f, 4);
        put(p, bits);
        return true;
    });
    vm.addNative("DataBufferPutChecksum", [put, value](Vm&, ScriptRun&, qb::Struct& p) {
        const qb::Value* v = value(p);
        put(p, v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0u);
        return true;
    });
    auto get = [buffers, bufName, slot](qb::Struct& p, uint32_t& bits) {
        auto it = buffers->find(bufName(p));
        if (it == buffers->end()) return false;
        DataBuffer& b = it->second;
        const size_t n = slot(p);
        if (b.read + n > b.data.size()) return false;
        bits = 0;
        for (size_t i = 0; i < 4; ++i) bits = (bits << 8) | b.data[b.read + i];
        b.read += n;
        return true;
    };
    auto out = [](ScriptRun& run, uint32_t name, qb::Value v) {
        if (run.frames.empty()) return;
        if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
        Vm::set(*run.frames.back().locals, name, std::move(v));
    };
    vm.addNative("DataBufferGetInt", [get, out](Vm&, ScriptRun& run, qb::Struct& p) {
        uint32_t bits = 0;
        if (!get(p, bits)) return false;
        out(run, K("int"), Vm::makeInt(int32_t(bits)));
        return true;
    });
    vm.addNative("DataBufferGetFloat", [get, out](Vm&, ScriptRun& run, qb::Struct& p) {
        uint32_t bits = 0;
        if (!get(p, bits)) return false;
        float f = 0;
        std::memcpy(&f, &bits, 4);
        out(run, K("float"), Vm::makeFloat(f));
        return true;
    });
    vm.addNative("DataBufferGetChecksum", [get, out](Vm&, ScriptRun& run, qb::Struct& p) {
        uint32_t bits = 0;
        if (!get(p, bits)) return false;
        out(run, K("checksum"), Vm::makeKey(bits));
        return true;
    });
    vm.addNative("ReadDataBuffer", [buffers, bufName](Vm&, ScriptRun&, qb::Struct& p) {
        const qb::Value* f = Vm::param(p, K("filename"));
        if (!f || f->type != qb::Type::String || f->str.empty()) return false;
        std::FILE* fp = std::fopen(f->str.c_str(), "rb");
        if (!fp) return false;
        DataBuffer b;
        uint8_t chunk[4096];
        for (size_t n; (n = std::fread(chunk, 1, sizeof chunk, fp)) > 0;) b.data.insert(b.data.end(), chunk, chunk + n);
        std::fclose(fp);
        (*buffers)[bufName(p)] = std::move(b);
        return true;
    });
    // The cutscene destroy list (CreateParticleSystem_WithScript without a pos,
    // DestroyFlexibleParticleSystem, DestroyParticleSystem_Editor): while a
    // cutscene plays, the systems it makes are listed to be destroyed when
    // it ends. Cutscenes are the engine's .cut player (CutsceneFinished,
    // cutscene_infos.pak), which no script of this game starts: every career
    // "cutscene" is a transition table (research cutscenes_r11 Q1) [C
    // scripts]. So the list is never active and the systems live as made;
    // Add / Remove keep it should one ever be [I].
    auto destroyList = std::make_shared<std::vector<uint32_t>>();
    vm.addNative("CutsceneDestroyListActive", [](Vm&, ScriptRun&, qb::Struct&) { return false; });
    vm.addNative("AddToCutsceneDestroyList", [destroyList, bufName](Vm&, ScriptRun&, qb::Struct& p) {
        if (const uint32_t n = bufName(p)) destroyList->push_back(n);
        return true;
    });
    vm.addNative("RemoveFromCutsceneDestroyList", [destroyList, bufName](Vm&, ScriptRun&, qb::Struct& p) {
        destroyList->erase(std::remove(destroyList->begin(), destroyList->end(), bufName(p)), destroyList->end());
        return true;
    });
    // Memory and profiling calls of the console build: nothing to do on PC.
    for (const char* n : {"MemInitHeap", "PushMemProfile", "PopMemProfile", "StopRendering", "StartRendering",
                          "MemPushContext", "MemPopContext", "AddToStringLookup", "DisplayLoadingScreen", "hideloadingscreen",
                          "SetButtonEventMappings", "ToggleMetrics", "SetScreenMode", "InitCOIM", "ProcessorMgr_Init", "PassMgr_Init",
                          "RegisterProcessorGroupDesc", "RegisterPassGroupDesc", "RegisterCompositeObjectDesc", "InitAnimCompressTable",
                          "InitAnimSystem", "InitLightManager", "engineconfig", "LaunchViewer", "InitAtoms",
                          "ScreenElementSystemInit", "SetShadowRenderingFlags", "SetShadowMapParams", "SetShadowProjectionTexture",
                          "SetDynamicShadowIntensity", "SetModelLightsFadeTime", "MemCardSystemInitialize", "AddEditableList"})
        vm.addNative(n, [](Vm&, ScriptRun&, qb::Struct&) { return true; });
}

}  // namespace qs
