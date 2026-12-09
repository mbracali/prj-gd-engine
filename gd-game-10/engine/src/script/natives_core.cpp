// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "script/natives_core.h"

#include <SDL3/SDL_log.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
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
        if ((Vm::flag(p, K("seconds")) || Vm::flag(p, K("second"))) && Vm::flag(p, K("ignoreslomo")))
            run.waitUntilRealMs = v.realClockMs() + double(amount) * 1000.0;  // setSlomo's real time
        else if (Vm::flag(p, K("seconds")) || Vm::flag(p, K("second"))) run.waitUntilMs = v.clockMs() + double(amount) * 1000.0;
        else run.waitFrames = std::max(1, int(amount + 0.5f));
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
    // GetPlatform: platform = Xenon (the version this port follows).
    // Except in create_overwrite_menu, whose Xenon case is empty [C script
    // menu_memcard_messages.qb: case PS3 'OVERWRITING...', case Xenon nothing,
    // default 'SAVING...' "Saving Content. Please don't turn off your
    // console." (Xenon's create_save_menu text)]: every autosave after the
    // first overwrites, and memcard_save_file's 3 s (memcard_wait_for_timer)
    // showed no screen at all, black after each song (GD10-093). There the
    // other platforms' default case answers (GH3 PC's) [I].
    vm.addNative("GetPlatform", [](Vm&, ScriptRun& run, qb::Struct&) {
        if (!run.frames.empty() && run.frames.back().locals) {
            const Frame& f = run.frames.back();
            const bool overwrite = f.code && f.code->name == K("create_overwrite_menu");
            Vm::set(*f.locals, K("platform"), Vm::makeKey(overwrite ? K("PC") : K("Xenon")));
        }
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
        // GD10_SPAWNLOG=<script>: who spawns it; =all: every spawn (and,
        // below, every KillSpawnedScript: the song's lifecycle) (development aid).
        static const char* spawnLog = SDL_getenv("GD10_SPAWNLOG");
        if (spawnLog && (qbkey::key(spawnLog) == s->key || std::strcmp(spawnLog, "all") == 0)) {
            std::string w;
            for (auto& f : run.frames) w += " > " + qbkey::name(f.code->name);
            SDL_Log("spawn %s by%s", qbkey::name(s->key).c_str(), w.c_str());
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
        static const char* spawnLog = SDL_getenv("GD10_SPAWNLOG");
        if (spawnLog && std::strcmp(spawnLog, "all") == 0) {
            const qb::Value* n = Vm::param(p, K("name"));
            const qb::Value* i = Vm::param(p, K("id"));
            int alive = 0;
            for (auto& r : v.runs())
                if (!r->finished && ((n && r->name == n->key) || (i && r->type == i->key)) && r.get() != &run) ++alive;
            SDL_Log("kill %s%s (%d running) by %s", n ? qbkey::name(n->key).c_str() : "id ", i ? qbkey::name(i->key).c_str() : "", alive,
                    qbkey::name(run.name).c_str());
        }
        if (const qb::Value* n = Vm::param(p, K("name"))) v.killByName(n->key);
        if (const qb::Value* id = Vm::param(p, K("id")))
            for (auto& r : v.runs())
                if (r->type == id->key && r.get() != &run) r->finished = true;
        return true;
    });
    // SetSpawnInstanceLimits max = n management = ignore_spawn_request /
    // kill_oldest [checkwholecallstack], first in a spawned script or an
    // event handler: with n others of that script running, the new one ends
    // (ignore_spawn_request) or the oldest end (kill_oldest);
    // checkwholecallstack also counts the runs that called it. Without it a
    // second press during generic_blocking_execute_script's wait chose the
    // item twice (game mode's TRAINING pushed select_tutorial twice: the
    // fuzz walk's lost focus, GD10-020) [C names, scripts; I semantics].
    vm.addNative("SetSpawnInstanceLimits", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        if (run.frames.size() != 1 || !run.frames.back().code) return true;  // called from another script: no limit
        const uint32_t name = run.frames.back().code->name;
        const int64_t max = std::max<int64_t>(1, int64_t(Vm::number(Vm::param(p, K("max")), 1)));
        const bool whole = Vm::flag(p, K("checkwholecallstack"));
        std::vector<ScriptRun*> others;
        for (auto& r : v.runs()) {
            if (r.get() == &run || r->finished) continue;
            bool same = r->name == name;
            if (!same && whole)
                for (const Frame& f : r->frames)
                    if (f.code && f.code->name == name) same = true;
            if (same) others.push_back(r.get());
        }
        if (int64_t(others.size()) < max) return true;
        const qb::Value* m = Vm::param(p, K("management"));
        if (m && m->key == K("kill_oldest")) {
            std::sort(others.begin(), others.end(), [](const ScriptRun* a, const ScriptRun* b) { return a->id < b->id; });
            for (size_t k = 0; k + size_t(max) <= others.size(); ++k) others[k]->finished = true;
        } else {
            run.finished = true;  // ignore_spawn_request
        }
        return true;
    });
    // IsObjectScript: the script runs on an object (obj_spawnscript, an
    // element's handler). Without it the extras' lyrics' spawned
    // ui_select_song_section_preview never spawned
    // practice_songpreview_monitor (no song_started,
    // ui_song_extras_finished_load stayed 0 and Back did nothing, GD10-020)
    // [C script; I: the object test].
    vm.addNative("IsObjectScript", [](Vm&, ScriptRun& run, qb::Struct&) { return run.object != 0; });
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
        // random, so a quick play song gets GH3's own (owner GD10-091).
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
        // gh4: also inside an included struct (`{ <profile_struct> appearance =
        // ... }`, globaltag_get_preset_musician's $locked) [C script].
        for (const qb::Item& it : v.globals().expand(*s->st))
            if (!it.name && (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) && it.value.key == n->key) return true;
        return false;
    });
    // RemoveComponent {structure_name = <struct variable> name = <field>}:
    // remove a component from a local or global structure [C uses: CAS's
    // queue removes pending_appearance / requested_frame before scheduling
    // the next request; I: missing fields are a no-op].
    vm.addNative("RemoveComponent", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* owner = Vm::param(p, K("structure_name"));
        const qb::Value* name = Vm::param(p, K("name"));
        if (!owner || !name || (name->type != qb::Type::Key && name->type != qb::Type::KeyPtr)) return false;

        qb::Struct* target = nullptr;
        uint32_t ownerKey = 0;
        if (owner->type == qb::Type::Key || owner->type == qb::Type::KeyPtr) {
            ownerKey = owner->key;
            if (!run.frames.empty() && run.frames.back().locals) {
                const qb::Value* local = Vm::param(*run.frames.back().locals, ownerKey);
                if (local && local->type == qb::Type::Struct && local->st) {
                    qb::Value updated = *local;
                    updated.st = std::make_shared<qb::Struct>(*local->st);
                    auto& items = updated.st->items;
                    items.erase(std::remove_if(items.begin(), items.end(), [name](const qb::Item& it) { return it.name == name->key; }), items.end());
                    Vm::set(*run.frames.back().locals, ownerKey, std::move(updated));
                    return true;
                }
            }
            const qb::Value* global = v.global(ownerKey);
            if (!global || global->type != qb::Type::Struct || !global->st) return false;
            qb::Value updated = *global;
            updated.st = std::make_shared<qb::Struct>(*global->st);
            auto& items = updated.st->items;
            items.erase(std::remove_if(items.begin(), items.end(), [name](const qb::Item& it) { return it.name == name->key; }), items.end());
            v.setGlobal(ownerKey, std::move(updated));
            return true;
        }
        if (owner->type != qb::Type::Struct || !owner->st) return false;
        target = owner->st.get();
        auto& items = target->items;
        items.erase(std::remove_if(items.begin(), items.end(), [name](const qb::Item& it) { return it.name == name->key; }), items.end());
        return true;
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
        static const bool nTrace = [] { const char* e = SDL_getenv("GD10_VMTRACE"); return e && *e == '2'; }();
        if (nTrace) {
            const qb::Value* f0 = first(p);
            SDL_Log("qscript: GetArraySize first %s %s -> %d", f0 ? qb::typeName(f0->type) : "none",
                    f0 && (f0->type == qb::Type::Key || f0->type == qb::Type::KeyPtr) ? qbkey::name(f0->key).c_str() : "", n);
        }
        if (!run.frames.empty()) {
            // A script with no parameters yet has no locals: make them (gh4's
            // ui_setlist_get_next_custom_index starts with GetArraySize).
            if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
            Vm::set(*run.frames.back().locals, K("array_size"), Vm::makeInt(n));
        }
        return true;
    });
    // FormatText checksumName = x / TextName = x 'fmt' params.
    vm.addNative("FormatText", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* f = nullptr;
        for (const qb::Item& it : p.items)
            if (it.name == 0 && (it.value.type == qb::Type::String || it.value.type == qb::Type::WString)) f = &it.value;
        if (!f || run.frames.empty()) return false;
        const std::string text = format(f->str, p, v);
        if (static const bool fl = SDL_getenv("GD10_FMTLOG") != nullptr; fl) SDL_Log("FormatText '%s' -> '%s'", f->str.c_str(), text.c_str());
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
    // GetTrueStartTime -> starttime (ms since boot) [I].
    vm.addNative("GetTrueStartTime", [](Vm& v, ScriptRun& run, qb::Struct&) {
        if (!run.frames.empty() && run.frames.back().locals)
            Vm::set(*run.frames.back().locals, K("starttime"), Vm::makeInt(int32_t(v.clockMs())));
        return true;
    });
    vm.addNative("GetStartTime", [](Vm& v, ScriptRun& run, qb::Struct&) {
        if (!run.frames.empty() && run.frames.back().locals)
            Vm::set(*run.frames.back().locals, K("starttime"), Vm::makeInt(int32_t(v.clockMs())));
        return true;
    });
    // GetTrueElapsedTime's one caller is guitar_startup's legal-screen wait,
    // a loop without a Wait until 6000 ms (the 360 draws the loading screen
    // from another thread meanwhile) [C script guitar_startup]. Here the VM
    // clock stands still within a frame, so the loop spun to the step's
    // budget every frame (~70 ms: the legal screen ran at ~12 fps): the
    // call yields the script to the next frame [I].
    vm.addNative("GetTrueElapsedTime", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const float start = Vm::number(Vm::param(p, K("starttime")), 0);
        if (!run.frames.empty() && run.frames.back().locals)
            Vm::set(*run.frames.back().locals, K("elapsedtime"), Vm::makeInt(int32_t(v.clockMs() - start)));
        run.waitFrames = 1;
        return true;
    });
    vm.addNative("GetElapsedTime", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const float start = Vm::number(Vm::param(p, K("starttime")), 0);
        if (!run.frames.empty() && run.frames.back().locals)
            Vm::set(*run.frames.back().locals, K("elapsedtime"), Vm::makeInt(int32_t(v.clockMs() - start)));
        return true;
    });
    // Random numbers: GetRandomValue name = n a = lo b = hi [integer].
    vm.addNative("GetRandomValue", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const qb::Value* n = Vm::param(p, K("name"));
        const float a = Vm::number(Vm::param(p, K("a")), 0), b = Vm::number(Vm::param(p, K("b")), 1);
        if (!n || run.frames.empty() || !run.frames.back().locals) return false;
        const float r = a + (b - a) * float(v.rng()() % 100000) / 100000.0f;
        Vm::set(*run.frames.back().locals, n->key, Vm::flag(p, K("integer")) ? Vm::makeInt(int32_t(r + 0.5f)) : Vm::makeFloat(r));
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
        // GD10_TAGLOG=<tag name>: log that tag's reads (development aid).
        static const char* tagLog = SDL_getenv("GD10_TAGLOG");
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
        static const char* tagLog = SDL_getenv("GD10_TAGLOG");  // and its writes, with the script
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
        // gh4: Block {type = taskmenu_callback} (ui_event_block) until the UI
        // state machine has handled the event (ui/ui_states.cpp) [I].
        if (const qb::Value* t = Vm::param(p, qbkey::key("type")); t && (t->type == qb::Type::Key || t->type == qb::Type::KeyPtr))
            seen.push_back({t->key, v.eventSeq(t->key)});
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
    // Memory and profiling calls of the console build: nothing to do on PC.
    for (const char* n : {"MemInitHeap", "PushMemProfile", "PopMemProfile", "StopRendering", "StartRendering",
                          "MemPushContext", "MemPopContext", "AddToStringLookup", "DisplayLoadingScreen", "hideloadingscreen",
                          "ToggleMetrics", "SetScreenMode", "InitCOIM", "ProcessorMgr_Init", "PassMgr_Init",
                          "RegisterProcessorGroupDesc", "RegisterPassGroupDesc", "RegisterCompositeObjectDesc", "InitAnimCompressTable",
                          "InitAnimSystem", "InitLightManager", "engineconfig", "LaunchViewer", "AllocateDataBuffer", "InitAtoms",
                          "ScreenElementSystemInit", "SetShadowRenderingFlags", "SetShadowMapParams", "SetShadowProjectionTexture",
                          "SetDynamicShadowIntensity", "SetModelLightsFadeTime", "MemCardSystemInitialize", "AddEditableList"})
        vm.addNative(n, [](Vm&, ScriptRun&, qb::Struct&) { return true; });
}

}  // namespace qs
