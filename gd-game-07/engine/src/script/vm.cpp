// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include <cstdlib>
#include "script/vm.h"
#include "script/pc_strings.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "data/qbkey.h"
#include "data/qs.h"

namespace qs {

namespace {

bool isEnd(Op op) { return op == kEndOfLine || op == kEndOfLineNumber || op == kEndScript; }

qb::Value none() { return qb::Value{}; }

// GD07_CAS_UI_LEGACY=1: the Create-a-Rocker UI fixes of card 34 off.
bool casUiLegacy() {
    static const bool on = [] {
        const char* v = SDL_getenv("GD07_CAS_UI_LEGACY");
        return v && *v && *v != '0';
    }();
    return on;
}

bool structMergeLegacy() {
    static const bool on = [] {
        const char* v = SDL_getenv("GD07_STRUCT_MERGE_LEGACY");
        return v && *v && *v != '0';
    }();
    return on;
}

}  // namespace

// The executor of one line: a cursor over the frame's tokens.
struct Exec {
    Vm& vm;
    ScriptRun& run;
    Frame* fr;
    const std::vector<Token>& t;
    size_t i;
    int parens = 0;  // inside ( ): a name may be a call
    int brackets = 0;  // inside an index [ ]: "x -1" is a subtraction too (#272)
    size_t missingArgEnd_ = size_t(-1);  // the token after the last unset <name> read

    Exec(Vm& v, ScriptRun& r) : vm(v), run(r), fr(&r.frames.back()), t(fr->code->tokens), i(fr->pc) {}

    const Token& cur() const { return t[i]; }
    bool atEnd() const { return i >= t.size() || isEnd(t[i].op); }
    void skipNops() {
        // Inside parentheses an expression goes on over line ends
        // (create_detailed_stats_menu's `( $ game_mode = p2_career or` /
        // `$ game_mode = p2_coop )`) [C data].
        while (i < t.size() && (t[i].op == kNop || (parens > 0 && (t[i].op == kEndOfLine || t[i].op == kEndOfLineNumber)))) ++i;
    }

    // -- values ---------------------------------------------------------
    const qb::Value* local(uint32_t name) const {
        if (!fr->locals) return nullptr;
        const qb::Value* found = nullptr;
        for (const qb::Item& it : fr->locals->items)
            if (it.name == name) found = &it.value;
        return found;
    }

    qb::Value globalValue(uint32_t name) {
        if (const qb::Value* v = vm.global(name)) return *v;
        vm.logOnce("UNKNOWN global " + qbkey::name(name));
        return none();
    }

    static qb::Value member(const qb::Value& base0, uint32_t field, Vm& vm) {
        // `.field` on a key reads the global struct the key names [C data:
        // start_flow_manager's `<arg> current_flow_state . Create`].
        qb::Value base = base0;
        if ((base.type == qb::Type::Key || base.type == qb::Type::KeyPtr) && vm.global(base.key)) base = *vm.global(base.key);
        if (base.type == qb::Type::Struct && base.st) {
            if (const qb::Value* v = vm.globals().field(*base.st, field)) {
                // A pointer field (`marker = <slowride_markers_text_e5fa3adf>`)
                // reads the string global it points at [I: get_section_stats'
                // section names].
                if (v->type == qb::Type::KeyPtr)
                    if (const qb::Value* g = vm.global(v->key); g && (g->type == qb::Type::String || g->type == qb::Type::WString)) return *g;
                return *v;
            }
        }
        return none();
    }

    qb::Value index(const qb::Value& base, const qb::Value& idx) {
        if (base.type == qb::Type::Array && base.arr) {
            const int k = int(Vm::number(&idx, -1));
            if (k >= 0 && size_t(k) < base.arr->values.size()) return base.arr->values[size_t(k)];
        }
        // A pair's / vector's component (`<arg> pos [ 0 ]`: TileSpriteLoop) [I: only so do its tiles scroll].
        if (base.type == qb::Type::Pair || base.type == qb::Type::Vector) {
            const int k = int(Vm::number(&idx, -1));
            if (k >= 0 && k < (base.type == qb::Type::Pair ? 2 : 3)) return Vm::makeFloat(base.f[k]);
        }
        return none();
    }

    // A struct literal `{ ... }` (cursor on `{`).
    qb::Value structLiteral() {
        ++i;  // {
        auto st = std::make_shared<qb::Struct>();
        while (i < t.size() && t[i].op != kEndStruct) {
            const Op op = t[i].op;
            if (op == kEndOfLine || op == kEndOfLineNumber || op == kComma || op == kNop) {
                ++i;
                continue;
            }
            if (op == kEndScript) break;
            const size_t before = st->items.size();
            paramItem(*st);
            // An unnamed struct inside a struct literal gives its fields, later
            // ones replacing earlier, as a call's parameters (scriptParams):
            // World Tour's ui_event_spawned builds `Data = {object = <object>
            // <Data>}` and the UI reads Data.state [C data: uistatemachine.qb;
            // I: the rule]. GD07_STRUCT_MERGE_LEGACY=1 keeps the unnamed item.
            if (st->items.size() == before + 1 && !st->items.back().name &&
                st->items.back().value.type == qb::Type::Struct && st->items.back().value.st && !structMergeLegacy()) {
                const std::shared_ptr<qb::Struct> sub = st->items.back().value.st;
                st->items.pop_back();
                for (const qb::Item& it : sub->items) {
                    if (it.name) Vm::set(*st, it.name, it.value);
                    else st->items.push_back(it);
                }
            }
        }
        if (i < t.size() && t[i].op == kEndStruct) ++i;
        qb::Value v;
        v.type = qb::Type::Struct;
        v.st = st;
        return v;
    }

    // An array literal `[ ... ]` (cursor on `[`).
    qb::Value arrayLiteral() {
        ++i;
        auto a = std::make_shared<qb::Array>();
        while (i < t.size() && t[i].op != kEndArray) {
            const Op op = t[i].op;
            if (op == kEndOfLine || op == kEndOfLineNumber || op == kComma || op == kNop) {
                ++i;
                continue;
            }
            if (op == kEndScript) break;
            qb::Value v = unary();
            if (a->type == qb::Type::None) a->type = v.type;
            a->values.push_back(std::move(v));
        }
        if (i < t.size() && t[i].op == kEndArray) ++i;
        qb::Value v;
        v.type = qb::Type::Array;
        v.arr = a;
        return v;
    }

    // primary: literals, names (keys), <arg>, $global, (expr), {..}, [..].
    qb::Value primary() {
        skipNops();
        if (atEnd()) return none();
        const Token& k = t[i];
        qb::Value v;
        switch (k.op) {
        case kInteger: ++i; return Vm::makeInt(k.i());
        case kHexInteger: ++i; return Vm::makeInt(k.i());
        case kFloat: ++i; return Vm::makeFloat(k.f[0]);
        case kString: ++i; return Vm::makeString(pcstrings::pcText(k.str));  // PC wording (GD10-039)
        case kLocalString:
        case kWideString:
            ++i;
            v = Vm::makeString(pcstrings::pcText(k.str));
            v.type = qb::Type::WString;
            return v;
        case kVector:
            ++i;
            v.type = qb::Type::Vector;
            std::copy(k.f, k.f + 3, v.f);
            return v;
        case kPair:
            ++i;
            v.type = qb::Type::Pair;
            v.f[0] = k.f[0], v.f[1] = k.f[1];
            return v;
        case kName: {
            // A call inside an expression (`( StructureContains structure = s boss )`):
            // a native or script name followed by its parameters [C data].
            const uint32_t n = k.u;
            const bool callable = vm.hasNative(n) || (vm.globals().find(n) && vm.globals().find(n)->type == qb::Type::Script);
            const Op next = i + 1 < t.size() ? t[i + 1].op : kEndOfLine;
            const bool operandFollows = next == kName || next == kArg || next == kStartStruct || next == kInlineStruct ||
                                        next == kAllArgs;
            // Right after a comparison it is the operand, a key (`<arg> mode = restart_song`,
            // a script's name too) [C data: create_loading_screen].
            size_t pj = i;
            while (pj > 0 && t[pj - 1].op == kNop) --pj;
            const Op prev = pj > 0 ? t[pj - 1].op : kEndOfLine;
            if (prev == kEquals || prev == kNotEqual || prev == kSameAs || prev == kLessThan || prev == kLessThanEqual ||
                prev == kGreaterThan || prev == kGreaterThanEqual) {
                ++i;
                return Vm::makeKey(n);
            }
            if (parens > 0 && callable && operandFollows) {
                ++i;
                qb::Struct p = params();
                return Vm::makeInt(vm.callForValue(run, n, p) ? 1 : 0);
            }
            if (parens > 0 && callable && (next == kCloseParen || next == kOr || next == kAnd)) {
                // A call without parameters (`( IsXenon )`).
                ++i;
                qb::Struct p;
                return Vm::makeInt(vm.callForValue(run, n, p) ? 1 : 0);
            }
            ++i;
            return Vm::makeKey(n);
        }
        case kArg: {
            ++i;
            skipNops();
            if (i < t.size() && t[i].op == kName) {
                const uint32_t n = t[i++].u;
                if (const qb::Value* lv = local(n)) return *lv;
                // <g_...> with no such argument: the global of that name
                // (menu_venue.qb's venue_scroll_up / _down read <g_venue_index>
                // and <g_venue_current_pos>, set by `change`; without this the
                // venue list never moved) [I: GH3's fallback for these].
                if (const std::string nm = qbkey::name(n); nm.size() > 2 && (nm[0] == 'g' || nm[0] == 'G') && nm[1] == '_')
                    if (const qb::Value* gv = vm.global(n)) return *gv;
                // An unset <name> is nothing: GH3 looks it up in the script's
                // parameters only (0x82142968 from the evaluator's 0x2D case,
                // 0x821977A0) and leaves the value empty; a struct being built
                // gets no component for it (0x82194BE0) [C]. paramItem drops it.
                missingArgEnd_ = i;
                return none();
            }
            return none();
        }
        case kAllArgs: {
            ++i;
            v.type = qb::Type::Struct;
            v.st = fr->locals ? std::make_shared<qb::Struct>(*fr->locals) : std::make_shared<qb::Struct>();
            return v;
        }
        case kGlobal: {
            ++i;
            skipNops();
            // $name, or $<arg> x (the global named by a local's key).
            uint32_t name = 0;
            if (i < t.size() && t[i].op == kName) name = t[i++].u;
            else {
                qb::Value inner = primary();
                if (inner.type == qb::Type::Key || inner.type == qb::Type::KeyPtr) name = inner.key;
                // `$ <arg> song_array` where the local already holds the global's
                // value (a name in an array literal read as its global: gh4's
                // ui_create_setlist_spawned final_array) [I].
                else if (inner.type == qb::Type::Array || inner.type == qb::Type::Struct) return inner;
            }
            return name ? globalValue(name) : none();
        }
        case kOpenParen: {
            ++i;
            ++parens;
            // Whether the parentheses hold one local alone (`( <arg> x )`).
            size_t peek = i;
            while (peek < t.size() && t[peek].op == kNop) ++peek;
            const bool loneArg = peek + 2 < t.size() && t[peek].op == kArg && t[peek + 1].op == kName &&
                                 (t[peek + 2].op == kCloseParen || (t[peek + 2].op == kNop && peek + 3 < t.size() && t[peek + 3].op == kCloseParen));
            qb::Value e = expression();
            --parens;
            skipNops();
            if (i < t.size() && t[i].op == kCloseParen) ++i;
            // `( <arg> column_just )`, a FormatText checksumName naming a global
            // array or pair: its value (add_text_to_column) [I: only so is
            // the detailed stats' layout right].
            // A plain key only: a `$name` read from data (World Tour's
            // body_specific_parts . CAS_Torso = $CAS_Female_Torso) is a part's
            // name the scripts pass on (ResolveBodySpecificPart) [C scripts
            // cas_appearance.qb]. GD07_KEYPTR_LEGACY=1: both.
            static const bool kpLegacy = [] {
                const char* x = SDL_getenv("GD07_KEYPTR_LEGACY");
                return x && *x && *x != '0';
            }();
            // ... and only for one local alone in the parentheses: a member read
            // (`( <arg> body_specific_parts . <arg> part )`) keeps its key.
            if ((loneArg || kpLegacy) && (e.type == qb::Type::Key || e.type == qb::Type::KeyPtr))
                if (const qb::Value* g = vm.global(e.key);
                    g && (g->type == qb::Type::Array || g->type == qb::Type::Pair || g->type == qb::Type::Vector))
                    return *g;
            return e;
        }
        case kStartStruct: return structLiteral();
        case kStartArray: return arrayLiteral();
        case kInlineStruct:
            ++i;
            v.type = qb::Type::Struct;
            v.st = std::make_shared<qb::Struct>(*k.st);
            return v;
        case kRandom:
        case kRandom2:
        case kRandomNoRepeat:
        case kRandomPermute: return randomChoice();
        case kLocalKey:
            ++i;
            v.type = qb::Type::String;
            v.str = qstr::text(k.u);
            if (v.str.empty() && !qstr::find(k.u)) v.str = qbkey::name(k.u);
            return v;
        case kRandomFloat:
        case kRandomInt: {
            // gh4: `0x4F (a, b)` a float in [a, b), `0x50 (a, b)` an integer
            // in [a, b] [I: from their uses (wait 0x4F (2, 4) seconds,
            // player = 0x50 (1, 4)); the XEX's rule to confirm].
            const bool isInt = k.op == kRandomInt;
            ++i;
            skipNops();
            if (i >= t.size() || t[i].op != kPair) return none();
            const float a = t[i].f[0], b = t[i].f[1];
            ++i;
            const float lo = std::min(a, b), hi = std::max(a, b);
            if (isInt) {
                const int32_t il = int32_t(std::lround(lo)), ih = int32_t(std::lround(hi));
                return Vm::makeInt(il + int32_t(vm.rng()() % uint32_t(ih - il + 1)));
            }
            return Vm::makeFloat(lo + float(vm.rng()() % 0x7ff9u) * (hi - lo) * 3.0525032e-05f);
        }
        case kRandomRange:
        case kRandomRange2: {
            // random_range pair:(a, b): whole-number ends give an integer in
            // [min, max]; otherwise a float in [min, max) [C 0x82190940].
            ++i;
            skipNops();
            if (i >= t.size() || t[i].op != kPair) return none();
            const float a = t[i].f[0], b = t[i].f[1];
            ++i;
            const float lo = std::min(a, b), hi = std::max(a, b);
            if (std::fabs(lo - std::round(lo)) <= 1e-5f && std::fabs(hi - std::round(hi)) <= 1e-5f) {
                const int32_t il = int32_t(std::lround(lo)), ih = int32_t(std::lround(hi));
                return Vm::makeInt(il + int32_t(vm.rng()() % uint32_t(ih - il + 1)));
            }
            return Vm::makeFloat(lo + float(vm.rng()() % 0x7ff9u) * (hi - lo) * 3.0525032e-05f);
        }
        default:
            ++i;
            vm.logOnce(std::string("UNHANDLED token ") + std::to_string(int(k.op)) + " in an expression (" + qbkey::name(fr->code->name) + ")");
            return none();
        }
    }

    // Random(@a @b ...): weighted pick of the branches that follow; each
    // branch is an expression ended by a jump past the rest [I].
    qb::Value randomChoice() {
        const Token& k = t[i];
        const size_t after = i + 1;
        if (k.weights.empty()) {
            ++i;
            return none();
        }
        uint32_t total = 0;
        for (uint16_t w : k.weights) total += w ? w : 1;
        uint32_t r = uint32_t(vm.rng()() % std::max<uint32_t>(1, total));
        size_t pick = 0;
        for (size_t n = 0; n < k.weights.size(); ++n) {
            const uint32_t w = k.weights[n] ? k.weights[n] : 1;
            if (r < w) {
                pick = n;
                break;
            }
            r -= w;
        }
        // Each offset counts from just after itself [C data: every random
        // on the disc lands its branches on token starts so, e.g. the
        // setlist's `random:((1,1,1),(8,24,40))` lines, 20 bytes apart].
        const int32_t from = int32_t(k.end) - 4 * int32_t(k.offsets.size() - 1 - pick);
        const uint32_t target = uint32_t(from + k.offsets[pick]);
        i = after;
        for (size_t n = after; n < t.size(); ++n)
            if (t[n].at == target) {
                i = n;
                break;
            }
        qb::Value v = unary();
        // A branch may end with a comma before its jump (z_prison's caged
        // dancer: `Anim = random(...) clip1 , jump clip2 , ...`) [C data].
        skipNops();
        while (i < t.size() && t[i].op == kComma) ++i, skipNops();
        // ... and its jump may come on the next line (`clip1 ,` new line
        // `jump`): look past line ends for it.
        for (size_t n = i; n < t.size(); ++n) {
            if (t[n].op == kEndOfLine || t[n].op == kEndOfLineNumber || t[n].op == kNop) continue;
            if (t[n].op == kJump) i = n;
            break;
        }
        // Each branch but the last ends with a jump past the others (its
        // target is the token's end + the operand) [C data: every random on
        // the disc]; without following it the next branch's value was read
        // as one more item (the guards' first clip lost).
        skipNops();
        if (i < t.size() && t[i].op == kJump) {
            const uint32_t to = t[i].end + t[i].u;
            for (size_t n = i + 1; n < t.size(); ++n)
                if (t[n].at >= to) {
                    i = n;
                    break;
                }
        }
        return v;
    }

    qb::Value postfix() {
        qb::Value v = primary();
        for (;;) {
            skipNops();
            if (i < t.size() && t[i].op == kDot) {
                ++i;
                skipNops();
                // Between two pairs / vectors `.` is their dot product
                // ("<arg> dims . pair:(1.0, 0.0)" takes the x: fit_text_in_rectangle,
                // user_control_build_pills) [I: the results only make sense so].
                auto vec = [](const qb::Value& x) { return x.type == qb::Type::Pair || x.type == qb::Type::Vector; };
                if (vec(v) && i < t.size() && t[i].op != kName) {
                    const qb::Value w = primary();
                    if (vec(w)) {
                        v = Vm::makeFloat(v.f[0] * w.f[0] + v.f[1] * w.f[1] + (v.type == qb::Type::Vector && w.type == qb::Type::Vector ? v.f[2] * w.f[2] : 0));
                        continue;
                    }
                    if (w.type == qb::Type::Key || w.type == qb::Type::KeyPtr) v = member(v, w.key, vm);
                    continue;
                }
                if (i < t.size() && t[i].op == kName) v = member(v, t[i++].u, vm);
                else if (i < t.size() && t[i].op == kOpenParen) {
                    // `. ( $ target_store_camera_prop )`: the field a key expression names
                    // (store_camera_script) [C data].
                    const qb::Value key = primary();
                    if (key.type == qb::Type::Key || key.type == qb::Type::KeyPtr) v = member(v, key.key, vm);
                    else v = none();
                } else if (i < t.size() && (t[i].op == kArg || t[i].op == kGlobal)) {
                    // `. <arg> x` / `. $ x`: the field the local's / global's value names
                    // (create_select_venue_menu's `$ game_mode_names . $ game_mode`: the
                    // band's tags were never found, so the career's movies never played;
                    // owner 11-04 doc 1.5) [C data].
                    qb::Value key = primary();
                    if (key.type == qb::Type::Key || key.type == qb::Type::KeyPtr) v = member(v, key.key, vm);
                    else v = none();
                }
                continue;
            }
            // A key naming a global array indexes that array (get_section_stats'
            // `<arg> section_array [ i ]`, a checksumName 'slowride_markers') [I].
            if (i < t.size() && t[i].op == kStartArray && (v.type == qb::Type::Key || v.type == qb::Type::KeyPtr))
                if (const qb::Value* g = vm.global(v.key); g && g->type == qb::Type::Array) v = *g;
            if (i < t.size() && t[i].op == kStartArray && (v.type == qb::Type::Array || v.type == qb::Type::Pair || v.type == qb::Type::Vector)) {
                ++i;
                // GuitarEvent_Kick_Drum_Hit_Note's "$highway_pos_table [ <arg>
                // player -1 ]": the compiler's "player - 1", as in ( ) below [I] (#272).
                static const bool legacy = [] {
                    const char* e = SDL_getenv("GD07_HWFX_LEGACY");
                    return e && *e && *e != '0';
                }();
                if (!legacy) ++brackets;
                qb::Value idx = expression();
                if (!legacy) --brackets;
                skipNops();
                if (i < t.size() && t[i].op == kEndArray) ++i;
                v = index(v, idx);
                continue;
            }
            break;
        }
        return v;
    }

    qb::Value unary() {
        skipNops();
        if (i < t.size() && t[i].op == kMinus) {
            ++i;
            qb::Value v = unary();
            if (v.type == qb::Type::Int) v.i = -v.i;
            else if (v.type == qb::Type::Float) v.f[0] = -v.f[0];
            return v;
        }
        if (i < t.size() && t[i].op == kNot) {
            ++i;
            qb::Value v = unary();
            return Vm::makeInt(Vm::truth(v) ? 0 : 1);
        }
        return postfix();
    }

    static int prec(Op op) {
        switch (op) {
        case kMultiply: case kDivide: return 6;
        case kAdd: case kMinus: return 5;
        case kLessThan: case kLessThanEqual: case kGreaterThan: case kGreaterThanEqual: return 4;
        case kSameAs: case kNotEqual: case kEquals: return 3;  // `=` in an expression is a comparison [C data]
        case kAnd: case kAnd2: return 2;
        case kOr: case kOr2: case kXor: return 1;
        default: return 0;
        }
    }

    qb::Value binary(Op op, const qb::Value& a0, const qb::Value& b0) {
        // A key naming a global number / pair / vector stands for its value
        // (`pair:(1.0, 0.0) * <arg> column_x`, column_x = FormatText's
        // checksumName 'left_column_x') [I: add_text_to_column].
        auto deref = [this](const qb::Value& v) -> const qb::Value& {
            if (v.type == qb::Type::Key || v.type == qb::Type::KeyPtr)
                if (const qb::Value* g = vm.global(v.key);
                    g && (g->type == qb::Type::Int || g->type == qb::Type::Float || g->type == qb::Type::Pair || g->type == qb::Type::Vector))
                    return *g;
            return v;
        };
        const bool arith = op == kAdd || op == kMinus || op == kMultiply || op == kDivide;
        const qb::Value& a = arith ? deref(a0) : a0;
        const qb::Value& b = arith ? deref(b0) : b0;
        const bool anyFloat = a.type == qb::Type::Float || b.type == qb::Type::Float;
        auto numeric = [](const qb::Value& v) { return v.type == qb::Type::Int || v.type == qb::Type::Float; };
        switch (op) {
        case kAdd:
        case kMinus:
        case kMultiply:
        case kDivide: {
            if ((a.type == qb::Type::Vector || a.type == qb::Type::Pair) && (b.type == a.type) && (op == kAdd || op == kMinus)) {
                qb::Value r = a;
                for (int k = 0; k < 3; ++k) r.f[k] = op == kAdd ? a.f[k] + b.f[k] : a.f[k] - b.f[k];
                return r;
            }
            if ((a.type == qb::Type::Vector || a.type == qb::Type::Pair) && numeric(b) && (op == kMultiply || op == kDivide)) {
                qb::Value r = a;
                const float s = b.number();
                for (int k = 0; k < 3; ++k) r.f[k] = op == kMultiply ? a.f[k] * s : (s != 0 ? a.f[k] / s : 0);
                return r;
            }
            if (numeric(a) && (b.type == qb::Type::Vector || b.type == qb::Type::Pair) && op == kMultiply) {
                qb::Value r = b;
                for (int k = 0; k < 3; ++k) r.f[k] = b.f[k] * a.number();
                return r;
            }
            if ((a.type == qb::Type::String || a.type == qb::Type::WString) && op == kAdd) {
                qb::Value r = a;
                r.str += b.str;
                return r;
            }
            // Arrays add by concatenation, an unset value plus an array is the
            // array; structs add by merging (the right one's fields win)
            // [C scripts: cas_create_filtered_parts_array's
            // `filtered_array = (<filtered_array> + [<part>])`, setup_unlocks;
            // I: the rules]. GD07_ARITH_LEGACY=1 keeps them unhandled.
            static const bool arithLegacy = [] {
                const char* v = SDL_getenv("GD07_ARITH_LEGACY");
                return v && *v && *v != '0';
            }();
            if (op == kAdd && !arithLegacy) {
                const bool aArr = a.type == qb::Type::Array && a.arr, bArr = b.type == qb::Type::Array && b.arr;
                const bool aNone = a.type == qb::Type::None, bNone = b.type == qb::Type::None;
                if ((aArr || aNone) && (bArr || bNone) && (aArr || bArr)) {
                    qb::Value r;
                    r.type = qb::Type::Array;
                    r.arr = std::make_shared<qb::Array>();
                    r.arr->type = aArr && !a.arr->values.empty() ? a.arr->type : bArr ? b.arr->type : a.arr->type;
                    if (aArr) r.arr->values = a.arr->values;
                    if (bArr) r.arr->values.insert(r.arr->values.end(), b.arr->values.begin(), b.arr->values.end());
                    return r;
                }
                // An array plus one value: the value appended [I: setup_unlocks].
                if (aArr && !bArr && !bNone && b.type != qb::Type::Struct) {
                    qb::Value r = a;
                    r.arr = std::make_shared<qb::Array>(*a.arr);
                    r.arr->values.push_back(b);
                    return r;
                }
                // Checksums add (globaltag_checksum + venue_checksum: a combined
                // id) [C script setup_venuetags; I: the 32-bit sum]; an unset
                // value plus a key or a number is that value [I].
                const bool aKey = a.type == qb::Type::Key || a.type == qb::Type::KeyPtr, bKey = b.type == qb::Type::Key || b.type == qb::Type::KeyPtr;
                if (aKey && bKey) return Vm::makeKey(a.key + b.key);
                if (aNone && (bKey || numeric(b))) return b;
                if (bNone && (aKey || numeric(a))) return a;
                const bool aSt = a.type == qb::Type::Struct && a.st, bSt = b.type == qb::Type::Struct && b.st;
                if ((aSt || aNone) && (bSt || bNone) && (aSt || bSt)) {
                    qb::Value r;
                    r.type = qb::Type::Struct;
                    r.st = std::make_shared<qb::Struct>(aSt ? *a.st : qb::Struct{});
                    if (bSt)
                        for (const qb::Item& it : b.st->items) {
                            if (it.name) Vm::set(*r.st, it.name, it.value);
                            else r.st->items.push_back(it);
                        }
                    return r;
                }
            }
            if (!numeric(a) || !numeric(b)) {
                vm.logOnce(std::string("UNHANDLED arithmetic on ") + qb::typeName(a.type) + " and " + qb::typeName(b.type) + " (" + qbkey::name(fr->code->name) + ")");
                return none();
            }
            if (anyFloat || op == kDivide) {
                const float x = a.number(), y = b.number();
                float r = op == kAdd ? x + y : op == kMinus ? x - y : op == kMultiply ? x * y : (y != 0 ? x / y : 0);
                // Integer division stays integer when both are ints [I].
                if (!anyFloat && op == kDivide) return Vm::makeInt(b.i ? a.i / b.i : 0);
                return Vm::makeFloat(r);
            }
            const int32_t x = a.i, y = b.i;
            return Vm::makeInt(op == kAdd ? x + y : op == kMinus ? x - y : x * y);
        }
        case kLessThan: return Vm::makeInt(a.number() < b.number());
        case kLessThanEqual: return Vm::makeInt(a.number() <= b.number());
        case kGreaterThan: return Vm::makeInt(a.number() > b.number());
        case kGreaterThanEqual: return Vm::makeInt(a.number() >= b.number());
        case kSameAs:
        case kEquals:
        case kNotEqual: {
            bool eq;
            if (numeric(a) && numeric(b)) eq = a.number() == b.number();
            else if (a.type != b.type) eq = false;
            else if (a.type == qb::Type::String || a.type == qb::Type::WString) eq = a.str == b.str;
            else if (a.type == qb::Type::Key || a.type == qb::Type::KeyPtr) eq = a.key == b.key;
            else if (a.type == qb::Type::Vector || a.type == qb::Type::Pair) eq = a.f[0] == b.f[0] && a.f[1] == b.f[1] && a.f[2] == b.f[2];
            else eq = false;
            return Vm::makeInt(op != kNotEqual ? eq : !eq);
        }
        case kAnd:
        case kAnd2: return Vm::makeInt(Vm::truth(a) && Vm::truth(b));
        case kOr:
        case kOr2: return Vm::makeInt(Vm::truth(a) || Vm::truth(b));
        case kXor: return Vm::makeInt(Vm::truth(a) != Vm::truth(b));
        default: return none();
        }
    }

    qb::Value expression(int minPrec = 1) {
        qb::Value left = unary();
        for (;;) {
            skipNops();
            if (i >= t.size()) break;
            const Op op = t[i].op;
            const int p = prec(op);
            // A negative number straight after an operand inside parentheses
            // ("( <arg> old_height -24.0 )" in create_main_menu, GH3's
            // compiler's "x - 24.0") is a subtraction [I: only so do the main
            // menu's XBOX LIVE and OPTIONS sit under TRAINING].
            if (p == 0 && (parens > 0 || brackets > 0) && minPrec <= prec(kAdd) &&
                ((op == kInteger && t[i].i() < 0) || (op == kFloat && t[i].f[0] < 0))) {
                qb::Value right = expression(prec(kAdd) + 1);
                left = binary(kAdd, left, right);
                continue;
            }
            if (p < minPrec || p == 0) break;
            ++i;
            qb::Value right = expression(p + 1);
            left = binary(op, left, right);
        }
        return left;
    }

    // -- parameter lists ---------------------------------------------------
    // One item of a parameter list or struct literal.
    // Whether the value just read was only an unset <name> (GH3 adds no
    // component for it: `change { current_level = <g_last_venue_selected> }`
    // changes nothing when the script has no such parameter) [C 0x82194BE0].
    bool onlyMissingArg(size_t start) {
        size_t j = start;
        while (j < t.size() && t[j].op == kNop) ++j;
        return j < t.size() && t[j].op == kArg && missingArgEnd_ == i;
    }

    void paramItem(qb::Struct& out) {
        skipNops();
        const Token& k = t[i];
        if (k.op == kName && i + 1 < t.size() && t[i + 1].op == kEquals) {
            i += 2;
            const size_t start = i;
            qb::Value v = paramValue();
            if (onlyMissingArg(start)) return;
            // A value that reads as nothing (a field the struct does not
            // have) adds no component either: the colour wheel's slices set
            // `rgba = (... . diffuse)` then `rgba = (... . rgb)`, and the
            // lookup entries have no rgb, so the diffuse colour stays (the
            // skin-tone wheel was blank white) [C scripts colorwheel.qb
            // add_screen_elements, data colorwheel_lookup.qb; I: the rule
            // above]. GD07_CAS_UI_LEGACY=1: set to nothing.
            if (v.type == qb::Type::None && !casUiLegacy()) return;
            Vm::set(out, k.u, std::move(v));
            return;
        }
        if (k.op == kAllArgs) {
            ++i;
            if (fr->locals)
                for (const qb::Item& it : fr->locals->items) Vm::set(out, it.name, it.value);
            return;
        }
        if (k.op == kInlineStruct || k.op == kStartStruct) {
            const bool inlineConst = k.op == kInlineStruct;
            qb::Value v = paramValue();
            if (v.st)
                for (qb::Item it : vm.globals().expand(*v.st)) {
                    // `$name` inside an inline struct is a key reference: the
                    // global's value at call time [I]. Only in a precompiled
                    // inline struct: in a struct literal a `$name` value came
                    // from an <arg> and is passed on as is (World Tour's
                    // cas_random_should_include_part {part_name = <arg> part_name}:
                    // the part's name, not its array) [C scripts cas_randomizer.qb].
                    static const bool kptrLegacy = [] {
                        const char* e = SDL_getenv("GD07_KEYPTR_LEGACY");
                        return e && *e && *e != '0';
                    }();
                    if (it.value.type == qb::Type::KeyPtr && (inlineConst || kptrLegacy)) {
                        if (const qb::Value* gv = vm.global(it.value.key)) it.value = *gv;
                        // A nameless `<name>` that is no global is the
                        // script's parameter of that name, and nothing when
                        // the script has none (cas_item_is_visible's
                        // `IsTrue { <worst_case_cas_debug> }` read true, so
                        // the $hidden cas_body rows showed as PLACEHOLDER
                        // items on Select Gender) [C scripts cas_utils.qb;
                        // I: the unset-argument rule above].
                        else if (!it.name && inlineConst && !casUiLegacy()) {
                            if (const qb::Value* lv = local(it.value.key)) it.value = *lv;
                            else continue;
                        }
                    }
                    if (it.name) Vm::set(out, it.name, std::move(it.value));
                    else out.items.push_back(std::move(it));
                }
            return;
        }
        if (k.op == kName) {
            // A flag: an unnamed key.
            ++i;
            out.items.push_back(qb::Item{0, Vm::makeKey(k.u)});
            return;
        }
        // A positional value.
        const size_t start = i;
        qb::Value v = paramValue();
        if (onlyMissingArg(start)) return;
        out.items.push_back(qb::Item{0, std::move(v)});
    }

    qb::Value paramValue() {
        skipNops();
        return unary();
    }

    qb::Struct params() {
        qb::Struct p;
        while (true) {
            skipNops();
            if (atEnd()) break;
            const Op op = t[i].op;
            if (op == kEndIf || op == kFastElse || op == kElseIf || op == kCloseParen || op == kOr || op == kAnd) break;
            const size_t before = i;
            paramItem(p);
            if (i == before) ++i;  // never stall
        }
        return p;
    }
};

// -- Vm ------------------------------------------------------------------

namespace {

// A called script's parameters: an unnamed struct among them (`<arg>
// create_params`, a flow state's `state_create_params`) gives its fields,
// later ones replacing earlier [C data: ui_flow_manager_respond_to_action
// passes create_pause_menu's for_options so].
qb::Struct scriptParams(qb::Struct p) {
    bool any = false;
    for (const qb::Item& it : p.items) any = any || (it.name == 0 && it.value.type == qb::Type::Struct && it.value.st);
    if (!any) return p;
    qb::Struct out;
    for (qb::Item& it : p.items) {
        if (it.name == 0 && it.value.type == qb::Type::Struct && it.value.st) {
            // Included structs nest (add_menu_frontend_item's pad_params =
            // {container_id <pad_choose_params>}: generic_event_choose's
            // `state` is two levels down; Extras / Cheats never opened) [I].
            for (qb::Item& sub : scriptParams(*it.value.st).items) {
                if (sub.name) Vm::set(out, sub.name, std::move(sub.value));
                else out.items.push_back(std::move(sub));
            }
        } else if (it.name) {
            Vm::set(out, it.name, std::move(it.value));
        } else {
            out.items.push_back(std::move(it));
        }
    }
    return out;
}

}  // namespace

Vm::Vm(Globals& globals) : g_(globals) {
    const char* v = SDL_getenv("GD07_UILOG");
    uiLog_ = v && *v && *v != '0';
    // GetRandomValue / PermuteArray: a new seed every launch, as the 360's
    // (quickplay's random guitarist, guitar and venue); GD07_SEED fixes it
    // for the tests (main.cpp sets 12345 for every test mode).
    const char* seed = SDL_getenv("GD07_SEED");
    rng_.seed(seed && *seed ? uint32_t(std::strtoul(seed, nullptr, 10)) : std::random_device{}());
}

Native Vm::native(const std::string& name) const {
    auto it = natives_.find(qbkey::key(name));
    return it == natives_.end() ? Native{} : it->second;
}

void Vm::addNative(const std::string& name, Native fn) { natives_[qbkey::key(name)] = std::move(fn); }

void Vm::logOnce(const std::string& what) {
    if (!logged_.insert(what).second) return;
    if (uiLog_) SDL_Log("qscript: %s", what.c_str());
}

const qb::Value* Vm::param(const qb::Struct& p, uint32_t name) {
    const qb::Value* found = nullptr;
    for (const qb::Item& it : p.items)
        if (it.name == name) found = &it.value;
    return found;
}

bool Vm::flag(const qb::Struct& p, uint32_t name) {
    for (const qb::Item& it : p.items)
        if (it.name == 0 && (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) && it.value.key == name) return true;
    return false;
}

const qb::Value* Vm::positional(const qb::Struct& p, size_t index) {
    size_t n = 0;
    for (const qb::Item& it : p.items)
        if (it.name == 0 && it.value.type != qb::Type::Key) {
            if (n++ == index) return &it.value;
        }
    return nullptr;
}

void Vm::set(qb::Struct& s, uint32_t name, qb::Value v) {
    if (name) {
        for (qb::Item& it : s.items)
            if (it.name == name) {
                it.value = std::move(v);
                return;
            }
    }
    s.items.push_back(qb::Item{name, std::move(v)});
}

qb::Value Vm::makeInt(int32_t i) {
    qb::Value v;
    v.type = qb::Type::Int;
    v.i = i;
    return v;
}
qb::Value Vm::makeFloat(float f) {
    qb::Value v;
    v.type = qb::Type::Float;
    v.f[0] = f;
    return v;
}
qb::Value Vm::makeKey(uint32_t k) {
    qb::Value v;
    v.type = qb::Type::Key;
    v.key = k;
    return v;
}
qb::Value Vm::makeString(std::string s) {
    qb::Value v;
    v.type = qb::Type::String;
    v.str = std::move(s);
    return v;
}

float Vm::number(const qb::Value* v, float fallback) {
    if (!v) return fallback;
    if (v->type == qb::Type::Int) return float(v->i);
    if (v->type == qb::Type::Float) return v->f[0];
    return fallback;
}

bool Vm::truth(const qb::Value& v) {
    switch (v.type) {
    case qb::Type::None: return false;
    case qb::Type::Int: return v.i != 0;
    case qb::Type::Float: return v.f[0] != 0;
    default: return true;
    }
}

const qb::Value* Vm::global(uint32_t name) const {
    const qb::Value* v = g_.find(name);
    if (v && v->type == qb::Type::KeyPtr) return g_.resolve(*v);
    return v;
}

void Vm::setGlobal(uint32_t name, qb::Value v) { *g_.ensure(name) = std::move(v); }

std::shared_ptr<const CodeCache> Vm::code(uint32_t name) {
    auto it = codes_.find(name);
    if (it != codes_.end()) return it->second;
    const qb::Value* v = g_.find(name);
    if (!v || v->type != qb::Type::Script || !v->script) return nullptr;
    auto c = std::make_shared<CodeCache>();
    c->name = name;
    try {
        c->tokens = tokenize(v->script->code.data(), v->script->code.size());
    } catch (const std::exception& e) {
        logOnce("BAD script " + qbkey::name(name) + ": " + e.what());
        return nullptr;
    }
    codes_[name] = c;
    return c;
}

bool Vm::callName(ScriptRun& run, uint32_t name, qb::Struct& params, bool& result) {
    ++stats_.calls;
    // A global whose value is a key names the script to call
    // (`change MemcardDoneScript = $memcard_sequence_generic_done`) [C data].
    if (!natives_.count(name)) {
        const qb::Value* g = g_.find(name);
        if (g && g->type == qb::Type::Key && g->key != name) name = g->key;
    }
    auto nat = natives_.find(name);
    if (nat != natives_.end()) {
        ++stats_.nativeCalls;
        result = nat->second(*this, run, params);
        // GD07_VMTRACE=2: natives too, with their result (development aid).
        static const bool nTrace = [] { const char* e = SDL_getenv("GD07_VMTRACE"); return e && *e == '2'; }();
        if (nTrace) SDL_Log("qscript: native %s -> %d", qbkey::name(name).c_str(), result ? 1 : 0);
        return true;
    }
    if (auto c = code(name)) {
        ++stats_.scriptCalls;
        static const bool trace = [] {
            const char* v = SDL_getenv("GD07_VMTRACE");
            return v && *v && *v != '0';
        }();
        if (trace) SDL_Log("qscript: %.0f ms call %s (from %s)", clockMs_, qbkey::name(name).c_str(), qbkey::name(run.name).c_str());
        if (onScriptEnter) onScriptEnter(name, params);
        Frame f;
        f.code = std::move(c);
        f.locals = std::make_shared<qb::Struct>(scriptParams(std::move(params)));
        if (run.frames.size() > 200) {
            logOnce("script call depth over 200 at " + qbkey::name(name));
            result = false;
            return true;
        }
        run.frames.push_back(std::move(f));
        // A loading screen stays up at least kLoadingHoldMs of the VM clock
        // (GD10-040 had 2 s as gd-game-01..03; 0 since D23, as the original's
        // destroy_loading_screen [C script]). The wait goes before the song starts (the native
        // start_gem_scroller: the 360 loaded the song under the loading
        // screen, the intro starts once it is loaded), else before
        // destroy_loading_screen.
        if (name == kCreateLoading) loadingShownMs_ = clockMs_;
        if (name == kDestroyLoading && loadingShownMs_ >= 0) {
            if (clockMs_ < loadingShownMs_ + kLoadingHoldMs) {
                run.waitUntilMs = loadingShownMs_ + kLoadingHoldMs;
                heldLoadingMs_ += run.waitUntilMs - clockMs_;
            }
            const double shown = std::max(clockMs_, run.waitUntilMs) - loadingShownMs_;
            minLoadingShownMs_ = minLoadingShownMs_ < 0 ? shown : std::min(minLoadingShownMs_, shown);
        }
        if (name == kDestroyLoading) loadingShownMs_ = -1;
        result = true;
        return true;
    }
    if (run.object && objectCall) {
        bool handled = false;
        result = objectCall(*this, run, run.object, name, params, handled);
        if (handled) return true;
    }
    if (unhandledNames_.insert(name).second) {
        stats_.unhandled = unhandledNames_.size();
        logOnce("UNHANDLED call " + qbkey::name(name) + " (in " + qbkey::name(run.frames.empty() ? run.name : run.frames.back().code->name) + ")");
    }
    result = false;
    return false;
}

uint32_t Vm::spawnOn(uint32_t name, const qb::Struct& params, uint32_t object) {
    const uint32_t id = spawn(name, params);
    for (auto& r : runs_)
        if (r->id == id) r->object = object;
    return id;
}

bool Vm::run(uint32_t name, const qb::Struct& params, bool* result, uint32_t object) {
    auto c = code(name);
    if (!c) {
        if (natives_.count(name)) {
            ScriptRun tmp;
            tmp.object = object;
            qb::Struct p = params;
            const bool r = natives_[name](*this, tmp, p);
            if (result) *result = r;
            return true;
        }
        return false;
    }
    if (const char* v = SDL_getenv("GD07_VMTRACE"); v && *v && *v != '0') SDL_Log("qscript: %.0f ms run %s", clockMs_, qbkey::name(name).c_str());
    if (onScriptEnter) onScriptEnter(name, params);
    auto r = std::make_unique<ScriptRun>();
    r->id = nextId_++;
    r->name = name;
    r->object = object;
    r->handler = object != 0;
    Frame f;
    f.code = c;
    f.locals = std::make_shared<qb::Struct>(scriptParams(params));  // an included struct gives its fields (gh4 transitions)
    r->frames.push_back(std::move(f));
    const bool alive = step(*r, 1 << 20);
    if (result) *result = true;
    if (alive) runs_.push_back(std::move(r));
    return true;
}

uint32_t Vm::spawn(uint32_t name, const qb::Struct& params, uint32_t spawnedBy) {
    auto c = code(name);
    // The native start_gem_scroller spawns destroy_loading_screen (GD10-040's measure).
    if (name == kDestroyLoading && loadingShownMs_ >= 0) {
        const double shown = clockMs_ - loadingShownMs_;
        minLoadingShownMs_ = minLoadingShownMs_ < 0 ? shown : std::min(minLoadingShownMs_, shown);
        loadingShownMs_ = -1;
    }
    if (const char* v = SDL_getenv("GD07_VMTRACE"); v && *v && *v != '0') {
        std::string ps;
        for (const qb::Item& it : params.items) {
            ps += " " + (it.name ? qbkey::name(it.name) : std::string("_")) + ":" + qb::typeName(it.value.type);
            if (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) ps += "=" + qbkey::name(it.value.key);
        }
        SDL_Log("qscript: %.0f ms spawn %s (%s)", clockMs_, qbkey::name(name).c_str(), ps.c_str());
    }
    if (!c) {
        if (unhandledNames_.insert(name).second) logOnce("UNHANDLED spawn " + qbkey::name(name));
        return 0;
    }
    if (onScriptEnter) onScriptEnter(name, params);
    auto r = std::make_unique<ScriptRun>();
    r->id = nextId_++;
    r->name = name;
    r->spawnedBy = spawnedBy;
    Frame f;
    f.code = c;
    f.locals = std::make_shared<qb::Struct>(scriptParams(params));  // as run()
    r->frames.push_back(std::move(f));
    const uint32_t id = r->id;
    runs_.push_back(std::move(r));
    return id;
}

void Vm::runNow(uint32_t id) {
    // SpawnScriptNow's updateimmediately: to its first Wait, inside the
    // caller's line [C 0x8226A0B8]. A run spawning itself goes on next frame.
    static int depth = 0;
    if (depth >= 32) return;
    for (size_t k = 0; k < runs_.size(); ++k) {
        if (runs_[k]->id != id) continue;
        ScriptRun& r = *runs_[k];  // a unique_ptr's target: stays put if runs_ grows
        ++depth;
        r.busy = true;
        if (!step(r, 100000)) r.finished = true;
        r.busy = false;
        --depth;
        return;
    }
}

void Vm::update(double dtMs) {
    clockMs_ += dtMs;
    if (dtMs > 0) frameMs_ = dtMs;
    // Scripts spawned during this update start next frame (the list grows).
    const size_t n = runs_.size();
    for (size_t k = 0; k < n && k < runs_.size(); ++k) {
        ScriptRun& r = *runs_[k];
        if (r.finished || r.paused || r.busy) continue;
        if (!ready(r)) continue;
        r.busy = true;
        if (!step(r, 100000)) r.finished = true;
        r.busy = false;
    }
    runs_.erase(std::remove_if(runs_.begin(), runs_.end(), [](const std::unique_ptr<ScriptRun>& r) { return r->finished; }),
                runs_.end());
}

bool Vm::ready(ScriptRun& r) {
    if (r.waitFrames > 0) {
        --r.waitFrames;
        if (r.waitFrames > 0) return false;
    }
    if (r.waitUntilMs >= 0) {
        if (clockMs_ < r.waitUntilMs) return false;
        r.waitUntilMs = -1;
    }
    if (r.waitFor) {
        if (!r.waitFor()) return false;
        r.waitFor = nullptr;
    }
    return true;
}

void Vm::pump(double dtMs, uint32_t fromId) {
    clockMs_ += dtMs;
    const size_t n = runs_.size();
    for (size_t k = 0; k < n && k < runs_.size(); ++k) {
        ScriptRun& r = *runs_[k];
        if (r.finished || r.paused || r.busy || r.id < fromId) continue;
        if (!ready(r)) continue;
        r.busy = true;
        if (!step(r, 100000)) r.finished = true;
        r.busy = false;
    }
}

void Vm::kill(uint32_t id) {
    for (auto& r : runs_)
        if (r->id == id) r->finished = true;
}

void Vm::killByName(uint32_t name) {
    for (auto& r : runs_)
        if (r->name == name) r->finished = true;
}

bool Vm::running(uint32_t name) const {
    for (auto& r : runs_)
        if (r->name == name && !r->finished) return true;
    return false;
}

bool Vm::callForValue(ScriptRun& run, uint32_t name, qb::Struct& params) {
    auto nat = natives_.find(name);
    if (nat != natives_.end()) {
        ++stats_.nativeCalls;
        const bool value = nat->second(*this, run, params);
        // GD07_VMTRACE=2: natives used as a condition too (development aid).
        static const bool nTrace = [] { const char* e = SDL_getenv("GD07_VMTRACE"); return e && *e == '2'; }();
        if (nTrace) SDL_Log("qscript: native %s (condition) -> %d", qbkey::name(name).c_str(), value ? 1 : 0);
        return value;
    }
    if (auto c = code(name)) {
        // A script in a condition runs to its end at once [I]; a wait inside
        // it is ignored (logged).
        ScriptRun sub;
        sub.id = 0;
        sub.name = name;
        sub.caller = &run;
        Frame f;
        f.code = std::move(c);
        f.locals = std::make_shared<qb::Struct>(scriptParams(params));
        sub.frames.push_back(std::move(f));
        // A wait inside it: the caller blocks while the scripts it spawned
        // run on, frame by frame, until it ends (LoadPakAsync waiting for its
        // load's callback), at most 10 s of game time [I: GH3 runs it to its
        // end; the other scripts' order is kept].
        const uint32_t fromId = nextId_;
        sub.busy = true;
        bool alive = step(sub, 1 << 16);
        for (int frames = 0; alive && frames < 600; ++frames) {
            pump(1000.0 / 60.0, fromId);
            if (ready(sub)) alive = step(sub, 1 << 16);
        }
        if (alive) logOnce("WAIT inside a script used as a condition did not end: " + qbkey::name(name));
        // A script's value: whether it returned the flag `true` [C data:
        // get_valid_character_index's `return index = x true`]; its other
        // returned parameters reach the caller.
        bool value = false;
        if (sub.returned) {
            value = flag(sub.lastReturn, qbkey::key("true"));
            if (!run.frames.empty()) {
                if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
                for (const qb::Item& it : sub.lastReturn.items)
                    if (it.name) set(*run.frames.back().locals, it.name, it.value);
            }
        }
        // GD07_CONDTRACE=1: each script used as a condition and its value (development aid).
        static const bool condTrace = [] { const char* v = SDL_getenv("GD07_CONDTRACE"); return v && *v && *v != '0'; }();
        if (condTrace) {
            std::string ps;
            for (const qb::Item& it : params.items) {
                ps += " " + (it.name ? qbkey::name(it.name) : std::string("_")) + "=" + qb::typeName(it.value.type);
                if (it.value.type == qb::Type::Key || it.value.type == qb::Type::KeyPtr) ps += ":" + qbkey::name(it.value.key);
                else if (it.value.type == qb::Type::Int) ps += ":" + std::to_string(it.value.i);
                else if (it.value.type == qb::Type::Struct && it.value.st) {
                    ps += "{";
                    for (const qb::Item& f : it.value.st->items)
                        ps += (f.name ? qbkey::name(f.name) : std::string("_")) + ":" + qb::typeName(f.value.type) + " ";
                    ps += "}";
                }
            }
            SDL_Log("qscript: condition %s -> %d (%s)", qbkey::name(name).c_str(), value ? 1 : 0, ps.c_str());
        }
        return value;
    }
    if (unhandledNames_.insert(name).second) {
        stats_.unhandled = unhandledNames_.size();
        logOnce("UNHANDLED call " + qbkey::name(name));
    }
    return false;
}

bool Vm::evalCondition(Exec& ex) {
    bool negate = false;
    ex.skipNops();
    while (ex.i < ex.t.size() && ex.t[ex.i].op == kNot) {
        negate = !negate;
        ++ex.i;
        ex.skipNops();
    }
    bool value;
    const size_t at = ex.i;
    {
        // A member call as the condition (`<arg> id : GetSingleTag x`).
        size_t j = at;
        uint32_t objId = 0;
        bool isObj = false;
        if (j + 2 < ex.t.size() && ex.t[j].op == kArg && ex.t[j + 1].op == kName && ex.t[j + 2].op == kColon) {
            const qb::Value* lv = ex.local(ex.t[j + 1].u);
            objId = lv ? lv->key : 0;
            j += 3, isObj = true;
        } else if (j + 1 < ex.t.size() && ex.t[j].op == kName && ex.t[j + 1].op == kColon) {
            objId = ex.t[j].u;
            j += 2, isObj = true;
        }
        if (isObj && j < ex.t.size() && ex.t[j].op == kName && objectCall) {
            const uint32_t method = ex.t[j].u;
            ex.i = j + 1;
            qb::Struct p = ex.params();
            bool handled = false;
            value = objId ? objectCall(*this, ex.run, objId, method, p, handled) : false;
            while (ex.i < ex.t.size() && !isEnd(ex.t[ex.i].op)) ++ex.i;
            return negate ? !value : value;
        }
        // A member name called plainly by a script running on an object.
        if (at < ex.t.size() && ex.t[at].op == kName && ex.run.object && objectCall && !natives_.count(ex.t[at].u) &&
            !(g_.find(ex.t[at].u) && g_.find(ex.t[at].u)->type == qb::Type::Script)) {
            ex.i = at + 1;
            qb::Struct p = ex.params();
            bool handled = false;
            value = objectCall(*this, ex.run, ex.run.object, ex.t[at].u, p, handled);
            if (handled) {
                while (ex.i < ex.t.size() && !isEnd(ex.t[ex.i].op)) ++ex.i;
                return negate ? !value : value;
            }
            ex.i = at;
        }
    }
    if (at < ex.t.size() && ex.t[at].op == kName && (natives_.count(ex.t[at].u) || (g_.find(ex.t[at].u) &&
                                                     g_.find(ex.t[at].u)->type == qb::Type::Script))) {
        ++ex.i;
        qb::Struct p = ex.params();
        ++stats_.calls;
        value = callForValue(ex.run, ex.t[at].u, p);
    } else {
        value = truth(ex.expression());
        static const bool nTrace = [] { const char* e = SDL_getenv("GD07_VMTRACE"); return e && *e == '2'; }();
        if (nTrace && at < ex.t.size() && ex.t[at].op == kName)
            SDL_Log("qscript: condition name %s (expression) -> %d", qbkey::name(ex.t[at].u).c_str(), value ? 1 : 0);
    }
    // The rest of the line belongs to the condition.
    while (ex.i < ex.t.size() && !isEnd(ex.t[ex.i].op)) ++ex.i;
    return negate ? !value : value;
}

// Runs lines until the script waits (true) or ends (false).
bool Vm::step(ScriptRun& run, int budget) {
    while (budget-- > 0) {
        if (run.finished) return false;
        if (run.frames.empty()) return false;
        if (run.waitFrames > 0 || run.waitUntilMs >= 0 || run.waitFor) return true;
        Frame& fr = run.frames.back();
        const auto& t = fr.code->tokens;
        if (fr.pc >= t.size()) {
            run.frames.pop_back();
            continue;
        }
        const Token& k = t[fr.pc];
        auto jumpTo = [&](uint32_t target) {
            // Targets are byte offsets just past a token (or on an elseif).
            for (size_t n = 0; n < t.size(); ++n)
                if (t[n].at == target) {
                    fr.pc = n;
                    fr.arrivedByJump = true;
                    return;
                }
            fr.pc = t.size();
            logOnce("bad jump in " + qbkey::name(fr.code->name));
        };
        const bool byJump = fr.arrivedByJump;
        fr.arrivedByJump = false;
        switch (k.op) {
        case kNop:
        case kEndOfLine:
        case kEndOfLineNumber:
        case kEndIf:
        case kEndSwitch:
        case kDebugInfo:
            ++fr.pc;
            continue;
        case kEndScript: {
            std::shared_ptr<qb::Struct> done = fr.locals;
            run.frames.pop_back();
            (void)done;
            if (run.frames.empty()) return false;
            ++stats_.lines;
            continue;
        }
        case kReturn: {
            Exec ex(*this, run);
            ++ex.i;
            qb::Struct ret = ex.params();
            run.lastReturn = ret;
            run.returned = true;
            run.frames.pop_back();
            if (run.frames.empty()) return false;
            Frame& caller = run.frames.back();
            if (!caller.locals) caller.locals = std::make_shared<qb::Struct>();
            for (qb::Item& it : ret.items) set(*caller.locals, it.name, std::move(it.value));
            continue;
        }
        case kFastIf: {
            Exec ex(*this, run);
            ++ex.i;
            const bool c = evalCondition(ex);
            if (c) fr.pc = ex.i;
            else jumpTo(k.at + 1 + k.u);
            ++stats_.lines;
            continue;
        }
        case kFastElse:
            jumpTo(k.at + 1 + k.u);
            continue;
        case kElseIf: {
            if (!byJump) {
                jumpTo(k.at + 3 + k.u2);  // the branch before ran: past the endif
                continue;
            }
            Exec ex(*this, run);
            ++ex.i;
            const bool c = evalCondition(ex);
            if (c) fr.pc = ex.i;
            else jumpTo(k.at + 1 + k.u);
            continue;
        }
        case kShortJump:
            jumpTo(k.at + 1 + k.u);
            continue;
        case kJump:
            jumpTo(k.at + 1 + k.u);
            continue;
        case kBegin:
            fr.loops.push_back(Frame::Loop{fr.pc + 1, -2});
            ++fr.pc;
            continue;
        case kRepeat: {
            Exec ex(*this, run);
            ++ex.i;
            int64_t count = -1;
            if (!ex.atEnd()) {
                qb::Value v = ex.expression();
                if (v.type == qb::Type::Int || v.type == qb::Type::Float) count = int64_t(v.number());
                else {
                    // A count that is not a number ends the loop [I].
                    logOnce("repeat count is not a number in " + qbkey::name(fr.code->name));
                    count = 1;
                }
            }
            if (fr.loops.empty()) {
                fr.pc = ex.i;
                continue;
            }
            Frame::Loop& lp = fr.loops.back();
            if (lp.remaining == -2) lp.remaining = count < 0 ? -1 : count;
            if (lp.remaining > 0) --lp.remaining;
            if (lp.remaining == 0) {
                fr.loops.pop_back();
                fr.pc = ex.i;
            } else {
                fr.pc = lp.start;
                // An endless loop without a wait would hang: the budget ends it.
            }
            ++stats_.lines;
            continue;
        }
        case kBreak: {
            // Leave the innermost loop: skip to the token after its repeat line.
            int depth = 0;
            size_t n = fr.pc + 1;
            for (; n < t.size(); ++n) {
                if (t[n].op == kBegin) ++depth;
                else if (t[n].op == kRepeat) {
                    if (depth == 0) break;
                    --depth;
                }
            }
            if (!fr.loops.empty()) fr.loops.pop_back();
            fr.pc = n;
            while (fr.pc < t.size() && !isEnd(t[fr.pc].op)) ++fr.pc;
            continue;
        }
        case kSwitch: {
            Exec ex(*this, run);
            ++ex.i;
            qb::Value v = ex.expression();
            // Walk the cases: `case shortjump(+n) <value>` ... `default`.
            size_t n = ex.i;
            bool matched = false;
            while (n < t.size()) {
                if (t[n].op == kCase) {
                    // case, then a short jump to the next case, then the value.
                    size_t vpos = n + 1;
                    uint32_t nextCase = 0;
                    if (vpos < t.size() && t[vpos].op == kShortJump) {
                        nextCase = t[vpos].at + 1 + t[vpos].u;
                        ++vpos;
                    }
                    Exec cv(*this, run);
                    cv.i = vpos;
                    qb::Value c = cv.expression();
                    bool eq = false;
                    if (c.type == v.type || ((c.type == qb::Type::Int || c.type == qb::Type::Float) &&
                                             (v.type == qb::Type::Int || v.type == qb::Type::Float))) {
                        Exec tmp(*this, run);
                        eq = truth(tmp.binary(kSameAs, v, c));
                    }
                    static const bool swTrace = [] { const char* e = SDL_getenv("GD07_VMTRACE"); return e && *e && *e != '0'; }();
                    if (swTrace)
                        SDL_Log("qscript: switch %s %s vs case %s %s -> %d", qb::typeName(v.type), qbkey::name(v.key).c_str(), qb::typeName(c.type),
                                qbkey::name(c.key).c_str(), eq ? 1 : 0);
                    if (eq) {
                        // An empty body (only its jump to the end, then the next
                        // case) shares the next case's body: `case p1_quickplay
                        // case p2_quickplay ... case p4_quickplay <body>`
                        // (ui_create_play_song_spawned) [I: D11; the compiled
                        // jumps of empty cases point past endswitch].
                        auto nl = [&](size_t k) {
                            while (k < t.size() && (t[k].op == kEndOfLine || t[k].op == kEndOfLineNumber)) ++k;
                            return k;
                        };
                        // The last empty case can share the default's body too:
                        // `case p2_battle case p1_career default start_song`
                        // (ui_create_play_song_spawned: career and every other
                        // mode run start_song, docs/spec/gd07_career_start.md step 4).
                        size_t at = cv.i;
                        for (;;) {
                            const size_t j = nl(at);
                            if (j + 1 < t.size() && t[j].op == kShortJump && t[nl(j + 1)].op == kDefault) {
                                at = nl(j + 1) + 1;
                                if (at < t.size() && t[at].op == kShortJump) ++at;
                                break;
                            }
                            if (!(j + 1 < t.size() && t[j].op == kShortJump && t[nl(j + 1)].op == kCase)) break;
                            at = nl(j + 1);
                            size_t h = at + 1;
                            if (h < t.size() && t[h].op == kShortJump) ++h;
                            Exec skip(*this, run);
                            skip.i = h;
                            (void)skip.expression();  // the next case's value
                            at = skip.i;
                        }
                        fr.pc = at;
                        matched = true;
                        break;
                    }
                    if (!nextCase) break;
                    size_t m = n;
                    for (; m < t.size(); ++m)
                        if (t[m].at == nextCase) break;
                    // The jump lands after the short jump that ends the previous case body.
                    n = m;
                    continue;
                }
                if (t[n].op == kDefault) {
                    fr.pc = n + 1;
                    if (n + 1 < t.size() && t[n + 1].op == kShortJump) fr.pc = n + 2;
                    matched = true;
                    break;
                }
                if (t[n].op == kEndSwitch) {
                    fr.pc = n + 1;
                    matched = true;
                    break;
                }
                ++n;
            }
            if (!matched) fr.pc = n;
            ++stats_.lines;
            continue;
        }
        case kCase:
        case kDefault:
            // Falling into the next case: a body ended without its jump [I].
            ++fr.pc;
            continue;
        default:
            break;
        }
        // An ordinary line: an assignment or a call.
        ++stats_.lines;
        Exec ex(*this, run);
        ex.skipNops();
        const Token& first = t[ex.i];
        {
            // `<arg> id : Method params` / `name : Method params`: a member call on
            // the object the id names (screen elements) [C data: ':' token 0x42].
            size_t j = ex.i;
            uint32_t objId = 0;
            bool isObj = false;
            if (t[j].op == kArg && j + 2 < t.size() && t[j + 1].op == kName && t[j + 2].op == kColon) {
                const qb::Value* lv = ex.local(t[j + 1].u);
                objId = lv && (lv->type == qb::Type::Key || lv->type == qb::Type::KeyPtr) ? lv->key : 0;
                j += 3;
                isObj = true;
            } else if (t[j].op == kName && j + 1 < t.size() && t[j + 1].op == kColon) {
                objId = t[j].u;
                j += 2;
                isObj = true;
            } else if (t[j].op == kOpenParen) {
                // `( $ player1_status . band_member ) : obj_setposition ...`: the
                // object named by an expression (setup_character_hub) [C data].
                const size_t start = ex.i;
                const qb::Value o = ex.primary();
                ex.skipNops();
                if (ex.i < t.size() && t[ex.i].op == kColon) {
                    objId = o.type == qb::Type::Key || o.type == qb::Type::KeyPtr ? o.key : 0;
                    j = ex.i + 1;
                    isObj = true;
                }
                ex.i = start;
            }
            if (isObj && j < t.size() && t[j].op == kName) {
                const uint32_t method = t[j].u;
                ex.i = j + 1;
                qb::Struct p = ex.params();
                while (ex.i < t.size() && !isEnd(t[ex.i].op)) ++ex.i;
                fr.pc = ex.i;
                bool handled = false;
                if (objectCall && objId) objectCall(*this, run, objId, method, p, handled);
                if (!handled) logOnce("UNHANDLED member call " + qbkey::name(method) + " (in " + qbkey::name(fr.code->name) + ", on " + qbkey::name(objId) + ")");
                continue;
            }
        }
        if (first.op == kArg || (first.op == kName && ex.i + 1 < t.size() && t[ex.i + 1].op == kEquals)) {
            // <arg> x = value / x = value: sets a local.
            uint32_t name = 0;
            if (first.op == kArg) {
                ++ex.i;
                ex.skipNops();
                if (ex.i < t.size() && t[ex.i].op == kName) name = t[ex.i++].u;
            } else {
                name = first.u;
                ++ex.i;
            }
            ex.skipNops();
            if (ex.i < t.size() && t[ex.i].op == kEquals) {
                ++ex.i;
                qb::Value v = ex.expression();
                if (!fr.locals) fr.locals = std::make_shared<qb::Struct>();
                set(*fr.locals, name, std::move(v));
                // More `name = value` on the same line set those too:
                // ui_create_cas_color_edit's `Title = ... controller = ( $
                // primary_controller )` (without the controller the skin-tone
                // helpers read LB/RB ROTATE, RT ZOOM on a guitar) [C script;
                // I: one statement after another]. GD07_CAS_UI_LEGACY=1: the
                // first only.
                while (!casUiLegacy()) {
                    ex.skipNops();
                    if (!(ex.i + 1 < t.size() && t[ex.i].op == kName && t[ex.i + 1].op == kEquals)) break;
                    const uint32_t more = t[ex.i].u;
                    ex.i += 2;
                    qb::Value mv = ex.expression();
                    set(*fr.locals, more, std::move(mv));
                }
            } else if (first.op == kArg) {
                // `<arg> f params...`: calls the script / native the local names
                // [C data: start_flow_manager's `<arg> create_func player = ...`].
                const qb::Value* fn = ex.local(name);
                if (fn && (fn->type == qb::Type::Key || fn->type == qb::Type::KeyPtr)) {
                    const uint32_t callee = fn->key;
                    qb::Struct p = ex.params();
                    while (ex.i < t.size() && !isEnd(t[ex.i].op)) ++ex.i;
                    fr.pc = ex.i;
                    bool result = false;
                    callName(run, callee, p, result);
                    continue;
                }
                logOnce("UNHANDLED call through a non-key local in " + qbkey::name(fr.code->name));
            } else {
                logOnce("UNHANDLED statement in " + qbkey::name(fr.code->name));
            }
            while (ex.i < t.size() && !isEnd(t[ex.i].op)) ++ex.i;
            fr.pc = ex.i;
            continue;
        }
        if (first.op == kInlineStruct || first.op == kStartStruct) {
            // A line that is only a struct: the script's default parameters,
            // kept where the caller gave none [I: setup_setlisttags etc.];
            // also written out over lines (`{` ... `}`: add_text_to_column) [C data].
            if (!fr.locals) fr.locals = std::make_shared<qb::Struct>();
            qb::Struct literal;
            if (first.op == kStartStruct) {
                const qb::Value v = ex.structLiteral();
                if (v.st) literal = *v.st;
            }
            const qb::Struct& defaults = first.op == kStartStruct ? literal : *first.st;
            for (qb::Item it : g_.expand(defaults)) {
                if (it.value.type == qb::Type::KeyPtr)
                    if (const qb::Value* gv = global(it.value.key)) it.value = *gv;
                if (it.name && param(*fr.locals, it.name)) continue;
                if (it.name) set(*fr.locals, it.name, std::move(it.value));
                else fr.locals->items.push_back(std::move(it));
            }
            fr.pc = first.op == kStartStruct ? ex.i : ex.i + 1;
            continue;
        }
        if (first.op == kName) {
            ++ex.i;
            qb::Struct p = ex.params();
            while (ex.i < t.size() && !isEnd(t[ex.i].op)) ++ex.i;
            fr.pc = ex.i;  // continue after the line when the call returns
            bool result = false;
            const size_t depth = run.frames.size();
            callName(run, first.u, p, result);
            (void)depth;
            continue;
        }
        if (first.op == kOpenParen) {
            // gh4: `( $ default_loading_screen . create ) play_song`: a call of
            // the script an expression names (ui_create_play_song_spawned) [C data].
            const qb::Value target = ex.primary();
            if (target.type == qb::Type::Key || target.type == qb::Type::KeyPtr) {
                qb::Struct p = ex.params();
                while (ex.i < t.size() && !isEnd(t[ex.i].op)) ++ex.i;
                fr.pc = ex.i;
                bool result = false;
                callName(run, target.key, p, result);
                continue;
            }
        }
        logOnce("UNHANDLED line start token " + std::to_string(int(first.op)) + " in " + qbkey::name(fr.code->name));
        while (ex.i < t.size() && !isEnd(t[ex.i].op)) ++ex.i;
        fr.pc = ex.i < fr.pc + 1 ? fr.pc + 1 : ex.i;
    }
    return true;  // out of budget: treat as waiting a frame
}

}  // namespace qs
