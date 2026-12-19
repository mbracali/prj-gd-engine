// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "data/band.h"

#include <list>
#include <map>
#include <cstring>
#include <mutex>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <stdexcept>

#include "data/cas_composite.h"
#include "data/disc.h"
#include "data/inflate.h"
#include "data/pak.h"
#include "data/matlib.h"
#include "data/qbkey.h"
#include "render/gh3_shader.h"
#include "script/globals.h"

#include <SDL3/SDL_log.h>

namespace band {
namespace {

constexpr uint32_t K(const char* s) { return qbkey::key(s); }

uint32_t keyOf(const qb::Value* v) {
    return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0;
}

std::string strOf(const qb::Value* v) {
    return v && (v->type == qb::Type::String || v->type == qb::Type::WString) ? v->str : std::string();
}

// A path the data holds as a string or as a checksum key (its name when known).
std::string pathOf(const qb::Value* v) {
    if (const uint32_t k = keyOf(v)) return qbkey::names().get(k);
    return strOf(v);
}
uint32_t pathKeyOf(const qb::Value* v) {
    if (const uint32_t k = keyOf(v)) return k;
    const std::string s = strOf(v);
    return s.empty() ? 0 : qbkey::key(s);
}

const qb::Struct* structOf(const qb::Value* v) { return v && v->type == qb::Type::Struct && v->st ? v->st.get() : nullptr; }

int intOf(const qb::Value* v, int fallback) {
    if (!v) return fallback;
    if (v->type == qb::Type::Int) return v->i;
    if (v->type == qb::Type::Float) return int(v->f[0]);
    return fallback;
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

const qb::Array* globalArray(const Globals& g, uint32_t name) {
    const qb::Value* v = g.find(name);
    return v && v->type == qb::Type::Array && v->arr ? v->arr.get() : nullptr;
}

const qb::Struct* globalStruct(const Globals& g, uint32_t name) {
    const qb::Value* v = g.find(name);
    return v && v->type == qb::Type::Struct && v->st ? v->st.get() : nullptr;
}

// A desc array's entry by desc_id (musician_body, musician_instrument; the
// download_* arrays are empty on the disc).
const qb::Struct* findDesc(const Globals& g, uint32_t array, uint32_t id) {
    if (!id) return nullptr;
    if (const qb::Array* a = globalArray(g, array))
        for (const qb::Value& e : a->values)
            if (e.type == qb::Type::Struct && e.st && keyOf(e.st->find(K("desc_id"))) == id) return e.st.get();
    return nullptr;
}

uint32_t profileField(const qb::Struct* p, const char* field) {
    if (!p) return 0;
    const qb::Value* v = p->find(K(field));
    if (v && v->type == qb::Type::Struct && v->st) return keyOf(v->st->find(K("desc_id")));
    return keyOf(v);
}

Member makeMember(const Globals& g, Role role, uint32_t object, const qb::Struct* profile) {
    (void)g;
    Member m;
    m.role = role;
    m.object = object;
    m.profile = profile;
    m.profileName = strOf(profile->find(K("name")));
    m.body = profileField(profile, "musician_body");
    m.instrument = profileField(profile, "musician_instrument");
    m.skeleton = keyOf(profile->find(K("skeleton")));
    // A uniform scale (create_guitarist / create_bassist assert uniformity) [C script].
    if (const qb::Value* s = profile->find(K("scale")); s && s->type == qb::Type::Vector) m.scale = s->f[0];
    return m;
}

ClipMap readClips(const Pak& pak) {
    ClipMap out;
    for (const PakEntry& e : pak.entries()) {
        if (e.type != K(".ska")) continue;
        auto [p, size] = pak.data(e);
        auto clip = std::make_shared<anim::Clip>(anim::parseClip(p, size));
        out.emplace(e.name, clip);
        if (e.fullName && e.fullName != e.name) out.emplace(e.fullName, clip);
    }
    return out;
}

}  // namespace

ClipMap readPakClips(const Pak& pak) { return readClips(pak); }

const char* roleName(Role r) {
    switch (r) {
    case Role::Guitarist: return "guitarist";
    case Role::Bassist: return "bassist";
    case Role::Drummer: return "drummer";
    case Role::Vocalist: return "vocalist";
    }
    return "?";
}

std::string pakPath(const std::string& qbPath) {
    const size_t slash = qbPath.find_last_of("\\/");
    return "DATA/COMPRESSED/PAK/" + (slash == std::string::npos ? qbPath : qbPath.substr(slash + 1)) + ".xen";
}

const qb::Struct* findProfile(const Globals& g, const std::string& name) {
    const std::string want = lower(name);
    if (const qb::Array* a = globalArray(g, K("musician_profiles")))
        for (const qb::Value& e : a->values)
            if (e.type == qb::Type::Struct && e.st && lower(strOf(e.st->find(K("name")))) == want) return e.st.get();
    return nullptr;
}

const qb::Struct* bodyDesc(const Globals& g, uint32_t id) { return findDesc(g, K("musician_body"), id); }
const qb::Struct* instrumentDesc(const Globals& g, uint32_t id) { return findDesc(g, K("musician_instrument"), id); }

std::vector<Member> chooseBand(const Globals& g, const std::string& zone, uint32_t songKey) {
    if (globalArray(g, K("Preset_Musician_Profiles_Locked"))) return chooseBandGh4(g, songKey);
    std::vector<Member> out;
    if (const qb::Value* d = g.find(K("disable_band")); intOf(d, 0) == 1) return out;
    // Two players (create_band, current_num_players = 2): Guitarist from the
    // lead player (player 1; co-op: player 2 when player 1 plays rhythm),
    // Bassist from the other, both through create_guitarist_profile; the
    // drummer; no vocalist [C scripts create_band, create_guitarist_profile].
    // A boss battle's player 2 is the boss's character_profile (start_gem_scroller).
    const bool two = intOf(g.find(K("current_num_players")), 1) == 2;
    bool p2Lead = false;
    if (two) {
        const uint32_t mode = keyOf(g.find(K("game_mode")));
        if (mode == K("p2_career") || mode == K("p2_coop"))
            if (const qb::Struct* p1 = globalStruct(g, K("player1_status")); p1 && keyOf(p1->find(K("part"))) != K("guitar")) p2Lead = true;
    }
    auto guitarist = [&](const qb::Struct* ps, Role role, uint32_t object) {

        // The guitarist: player1_status.character_id (find_profile_by_id: the
        // profile whose name's key is the id; else Axel), outfit, style ->
        // body 'Guitarist_%n_Outfit%o_Style%s'; the instrument from instrument_id
        // [C script create_guitarist_profile].
        const qb::Struct* gp = nullptr;
        const uint32_t charId = ps ? keyOf(ps->find(K("character_id"))) : 0;
        if (const qb::Array* a = globalArray(g, K("musician_profiles")))
            for (const qb::Value& e : a->values)
                if (e.type == qb::Type::Struct && e.st && qbkey::key(strOf(e.st->find(K("name")))) == charId) {
                    gp = e.st.get();
                    break;
                }
        if (!gp) gp = findProfile(g, "axel");
        if (gp) {
            Member m = makeMember(g, role, object, gp);
            m.outfit = std::max(1, ps ? intOf(ps->find(K("outfit")), 1) : 1);
            m.style = std::max(1, ps ? intOf(ps->find(K("style")), 1) : 1);
            char body[160];
            std::snprintf(body, sizeof body, "Guitarist_%s_Outfit%d_Style%d", m.profileName.c_str(), m.outfit, m.style);
            if (bodyDesc(g, qbkey::key(body))) m.body = qbkey::key(body);
            if (const uint32_t inst = ps ? keyOf(ps->find(K("instrument_id"))) : 0; inst && instrumentDesc(g, inst)) m.instrument = inst;
            if (intOf(g.find(K("cheat_airguitar")), 0) == 1) m.instrument = 0;
            // create_band_member: outfit 2 uses skeleton2 [C script].
            if (m.outfit == 2)
                if (const uint32_t s2 = keyOf(gp->find(K("skeleton2")))) m.skeleton = s2;
            out.push_back(m);
        }
    };
    if (two && zone != "z_credits") {
        guitarist(globalStruct(g, K(p2Lead ? "player2_status" : "player1_status")), Role::Guitarist, K("guitarist"));
        guitarist(globalStruct(g, K(p2Lead ? "player1_status" : "player2_status")), Role::Bassist, K("bassist"));
        if (const qb::Struct* p = findProfile(g, "drummer")) out.push_back(makeMember(g, Role::Drummer, K("drummer"), p));
        return out;
    }
    guitarist(globalStruct(g, K("player1_status")), Role::Guitarist, K("guitarist"));
    if (zone == "z_credits") return out;

    if (const qb::Struct* p = findProfile(g, "drummer")) out.push_back(makeMember(g, Role::Drummer, K("drummer"), p));

    const qb::Struct* songSt = nullptr;
    if (const qb::Struct* props = globalStruct(g, K("gh3_songlist_props")))
        if (const qb::Value* s = g.field(*props, songKey); s && s->type == qb::Type::Struct && s->st) songSt = s->st.get();
    std::string bassist = "bassist";
    if (songSt)
        if (const std::string b = strOf(songSt->find(K("bassist"))); !b.empty()) bassist = b;
    if (const qb::Struct* p = findProfile(g, bassist)) {
        Member m = makeMember(g, Role::Bassist, K("bassist"), p);
        // current_bass_model overrides the instrument when set [C script create_bassist].
        if (const uint32_t cb = keyOf(g.find(K("current_bass_model"))); cb && cb != K("none")) m.instrument = cb;
        out.push_back(m);
    }

    std::string singer = "singer";
    const bool bret = intOf(g.find(K("cheat_bretmichaels")), 0) == 1;
    bool none = false;
    if (songSt && songSt->find(K("singer"))) {
        const uint32_t s = keyOf(songSt->find(K("singer")));
        const bool alt = zone == "z_wikker" || zone == "z_budokan" || zone == "z_hell";
        none = s == K("none");
        singer = s == K("female") ? "singer_female" : s == K("bret") ? "singer_bret" : "singer";
        if (bret && s != K("female")) singer = "singer_bret";
        if (alt) singer += "_alt";
    } else if (bret) {
        singer = "singer_bret";
    }
    if (!none)
        if (const qb::Struct* p = findProfile(g, singer)) out.push_back(makeMember(g, Role::Vocalist, K("vocalist"), p));
    return out;
}

// ---- gh4 (World Tour engine) ----

namespace {

const qb::Struct* songStruct(const Globals& g, uint32_t songKey) {
    for (const char* name : {"gh_songlist_props", "gh3_songlist_props", "permanent_songlist_props"})
        if (const qb::Struct* props = globalStruct(g, K(name)))
            if (const qb::Value* s = g.field(*props, songKey); s && s->type == qb::Type::Struct && s->st) return s->st.get();
    return nullptr;
}

// A CAS part array's desc by desc_id (CAS_Full_Body, CAS_Guitar_Body, ...).
const qb::Struct* casDesc(const Globals& g, uint32_t partArray, uint32_t id) {
    if (!id || id == K("none")) return nullptr;
    if (const qb::Array* a = globalArray(g, partArray))
        for (const qb::Value& e : a->values)
            if (e.type == qb::Type::Struct && e.st && keyOf(g.field(*e.st, K("desc_id"))) == id) return e.st.get();
    return nullptr;
}

std::string meshOf(const Globals& g, const qb::Struct& desc) { return strOf(g.field(desc, K("mesh"))); }

// The instrument parts a part plays with [C data modifiable_preset_musician_instrument_parts; I: by part].
const std::vector<const char*>& instrumentParts(uint32_t part) {
    static const std::vector<const char*> guitar = {"CAS_Guitar_Body", "CAS_Guitar_Neck", "CAS_Guitar_Head", "CAS_Guitar_Pickguards",
                                                    "cas_guitar_bridges", "CAS_Guitar_Knobs", "CAS_Guitar_Pickups"};
    static const std::vector<const char*> bass = {"CAS_Bass_Body", "CAS_Bass_Neck", "CAS_Bass_Head", "CAS_Bass_Pickguards",
                                                  "cas_bass_bridges", "CAS_Bass_Knobs", "CAS_Bass_Pickups"};
    static const std::vector<const char*> drum = {"CAS_Drums", "CAS_Drums_Sticks"};
    static const std::vector<const char*> vocals = {"CAS_Mic", "CAS_Mic_Stand"};
    static const std::vector<const char*> none;
    if (part == K("guitar") || part == K("rhythm")) return guitar;
    if (part == K("bass")) return bass;
    if (part == K("drum")) return drum;
    if (part == K("vocals")) return vocals;
    return none;
}

bool isInstrumentPart(uint32_t key) {
    for (uint32_t p : {K("guitar"), K("bass"), K("drum"), K("vocals")})
        for (const char* n : instrumentParts(p))
            if (K(n) == key) return true;
    return false;
}

std::string pakOfName(const Disc* disc, const std::string& name) {
    (void)disc;
    return "DATA/COMPRESSED/PAK/" + name + ".pak.xen";
}

// Development aid (GD07_CASMATLOG): a QB value as text.
std::string qbText(const qb::Value& v, int depth = 0) {
    char buf[96];
    switch (v.type) {
    case qb::Type::Int: return std::to_string(v.i);
    case qb::Type::Float: std::snprintf(buf, sizeof buf, "%g", double(v.f[0])); return buf;
    case qb::Type::Pair: std::snprintf(buf, sizeof buf, "(%g,%g)", double(v.f[0]), double(v.f[1])); return buf;
    case qb::Type::Vector: std::snprintf(buf, sizeof buf, "(%g,%g,%g)", double(v.f[0]), double(v.f[1]), double(v.f[2])); return buf;
    case qb::Type::String:
    case qb::Type::WString: return "'" + v.str + "'";
    case qb::Type::Key: return qbkey::names().get(v.key);
    case qb::Type::KeyPtr: return "$" + qbkey::names().get(v.key);
    case qb::Type::Struct: {
        if (!v.st) return "{}";
        if (depth > 4) return "{...}";
        std::string out = "{";
        for (const qb::Item& it : v.st->items) out += (it.name ? qbkey::names().get(it.name) + "=" : std::string()) + qbText(it.value, depth + 1) + " ";
        return out + "}";
    }
    case qb::Type::Array: {
        if (!v.arr) return "[]";
        if (depth > 4) return "[...]";
        std::string out = "[";
        for (const qb::Value& e : v.arr->values) out += qbText(e, depth + 1) + " ";
        return out + "]";
    }
    default: std::snprintf(buf, sizeof buf, "<type %d>", int(v.type)); return buf;
    }
}


// The CAS materials of an appearance (docs/spec/gd07_cas_materials.md 2-7):
// every part's texture swaps (its desc's, then the part instance's), then
// the material values of the parts whose desc names a shader with
// variable_mappings ($cas_shader_skin): the desc's set_materials, the
// instance's set_materials, its chosen_materials (a color_lookup_table
// name), each key matching a material group's desc_id (or material1,
// material2, ...). Integer channels / 255, floats as they are.
// A bare flag (an unnamed key item) or a named item, also inside the
// struct's includes (an unnamed global reference / struct value).
bool qbFlag(const Globals& g, const qb::Struct& st, uint32_t flag, int depth = 0) {
    for (const qb::Item& it : st.items) {
        if (it.name == flag) return true;
        if (it.name) continue;
        if (it.value.type == qb::Type::Key && it.value.key == flag) return true;
        if (depth > 6) continue;
        if (it.value.type == qb::Type::KeyPtr) {
            if (it.value.key == flag) return true;
            const qb::Value* inc = g.find(it.value.key);
            if (inc && inc->type == qb::Type::Struct && inc->st && qbFlag(g, *inc->st, flag, depth + 1)) return true;
        } else if (it.value.type == qb::Type::Struct && it.value.st && qbFlag(g, *it.value.st, flag, depth + 1)) {
            return true;
        }
    }
    return false;
}

void casMaterials(const Globals& g, const qb::Struct& app, Member& m) {
    static const bool log = std::getenv("GD07_CASMATLOG") != nullptr;
    m.texSwaps.clear(), m.matValues.clear(), m.caps.clear();
    if (std::getenv("GD07_CHAR_MAT_LEGACY")) return;
    struct PartDesc {
        uint32_t part;
        const qb::Struct *inst, *desc;
    };
    std::vector<PartDesc> parts;
    for (const qb::Item& it : app.items)
        if (it.name && it.value.type == qb::Type::Struct && it.value.st)
            parts.push_back({it.name, it.value.st.get(), casDesc(g, it.name, keyOf(it.value.st->find(K("desc_id"))))});
    auto swapsOf = [&](uint32_t holder, const qb::Struct& st) {
        for (int i = 0; i < 7; ++i) {
            const std::string n = i == 0 ? std::string() : std::to_string(i);
            Member::TexSwap sw;
            sw.from = strOf(g.field(st, qbkey::key("replace" + n)));
            sw.with = strOf(g.field(st, qbkey::key("with" + n)));
            if (sw.from.empty() || sw.with.empty()) continue;
            sw.target = keyOf(g.field(st, qbkey::key("in" + n)));
            if (!sw.target) sw.target = holder;
            m.texSwaps.push_back(std::move(sw));
        }
    };
    for (const PartDesc& pd : parts) {
        if (pd.desc) swapsOf(pd.part, *pd.desc);
        swapsOf(pd.part, *pd.inst);
    }
    const qb::Struct* lookup = globalStruct(g, K("color_lookup_table"));
    for (const PartDesc& pd : parts) {
        if (!pd.desc) continue;
        const qb::Value* sh = g.field(*pd.desc, K("shader"));
        const qb::Struct* shader = sh ? structOf(sh->type == qb::Type::KeyPtr ? g.find(sh->key) : sh) : nullptr;
        // No `shader`: the default mapping, the skin shader's (spec 9;
        // clothing and instruments). GD07_CAS_CAPS_LEGACY=1: none (card 25b).
        static const bool noDefault = std::getenv("GD07_CAS_CAPS_LEGACY") != nullptr;
        if (!sh && !noDefault) shader = globalStruct(g, K("cas_shader_skin"));
        const qb::Struct* maps = shader ? structOf(g.field(*shader, K("variable_mappings"))) : nullptr;
        // The groups: material_groups (by desc_id, else material1, ...), else each of `materials`.
        std::vector<std::pair<uint32_t, std::vector<uint32_t>>> groups;
        // Hair (docs/spec/gd07_cas_hair_mouth.md 1): only modify_all_materials
        // -> ONE group, material1, over every material of the part's meshes.
        // GD07_HAIR_COLOR_LEGACY=1: no group (card 35).
        static const bool hairLegacy = std::getenv("GD07_HAIR_COLOR_LEGACY") != nullptr;
        bool allMats = false;
        if (const qb::Value* mg = g.field(*pd.desc, K("material_groups")); mg && mg->type == qb::Type::Array && mg->arr) {
            for (const qb::Value& e : mg->arr->values) {
                if (e.type != qb::Type::Struct || !e.st) continue;
                uint32_t id = keyOf(e.st->find(K("desc_id")));
                if (!id) id = qbkey::key("material" + std::to_string(groups.size() + 1));
                std::vector<uint32_t> mats;
                if (const qb::Value* ms = e.st->find(K("materials")); ms && ms->type == qb::Type::Array && ms->arr)
                    for (const qb::Value& mv : ms->arr->values)
                        if (keyOf(&mv)) mats.push_back(keyOf(&mv));
                groups.emplace_back(id, std::move(mats));
            }
        } else if (const qb::Value* ms = g.field(*pd.desc, K("materials")); ms && ms->type == qb::Type::Array && ms->arr) {
            for (const qb::Value& mv : ms->arr->values)
                if (keyOf(&mv)) groups.push_back({qbkey::key("material" + std::to_string(groups.size() + 1)), {keyOf(&mv)}});
        } else if (!hairLegacy && qbFlag(g, *pd.desc, K("modify_all_materials"))) {
            groups.push_back({K("material1"), {}}), allMats = true;
        }
        auto apply = [&](const qb::Struct* set, bool byName, const char* from) {
            if (!set) return;
            for (const qb::Item& it : set->items) {
                const qb::Struct* colour = byName ? (lookup ? structOf(g.field(*lookup, keyOf(&it.value))) : nullptr) : structOf(&it.value);
                auto grp = std::find_if(groups.begin(), groups.end(), [&](const auto& gr) { return gr.first == it.name; });
                if (!colour || grp == groups.end() || !maps) {
                    SDL_Log("band: %s: %s %s.%s: %s", m.profileName.c_str(), qbkey::names().get(pd.part).c_str(), from,
                            qbkey::names().get(it.name).c_str(), !colour ? "no such colour" : grp == groups.end() ? "no such material group" : "the desc's shader maps no variables");
                    continue;
                }
                for (const qb::Item& f : colour->items) {
                    const qb::Struct* map = structOf(g.field(*maps, f.name));
                    const qb::Value* sv = map ? map->find(K("shader_var")) : nullptr;
                    const uint32_t varKey = sv && (sv->type == qb::Type::String) ? qbkey::key(sv->str) : keyOf(sv);
                    if (!varKey) continue;
                    const std::string varName = qbkey::names().get(varKey);
                    Member::MatValue mv;
                    mv.part = pd.part, mv.materials = grp->second, mv.var = varKey, mv.allMaterials = allMats;
                    const qb::Value& v = f.value;
                    if (v.type == qb::Type::Array && v.arr) {
                        for (const qb::Value& c : v.arr->values) {
                            if (mv.count >= 4) break;
                            mv.v[mv.count++] = c.type == qb::Type::Int ? float(c.i) * 0.003921569f : c.number();
                        }
                    } else if (v.type == qb::Type::Int || v.type == qb::Type::Float) {
                        mv.v[0] = v.number(), mv.count = 1;
                    } else if (v.type == qb::Type::Vector) {
                        mv.v[0] = v.f[0], mv.v[1] = v.f[1], mv.v[2] = v.f[2], mv.count = 3;
                    }
                    if (!mv.count) continue;
                    if (log)
                        SDL_Log("casmat %s: %s %s.%s %s -> %s (%.4f %.4f %.4f %.4f)/%d on %zu materials", m.profileName.c_str(),
                                qbkey::names().get(pd.part).c_str(), from, qbkey::names().get(it.name).c_str(), qbkey::names().get(f.name).c_str(),
                                varName.c_str(), double(mv.v[0]), double(mv.v[1]), double(mv.v[2]), double(mv.v[3]), mv.count, mv.materials.size());
                    m.matValues.push_back(std::move(mv));
                }
            }
        };
        apply(structOf(g.field(*pd.desc, K("set_materials"))), false, "desc set_materials");
        apply(structOf(pd.inst->find(K("set_materials"))), false, "set_materials");
        apply(structOf(pd.inst->find(K("chosen_materials"))), true, "chosen_materials");
    }
    // Cap composites (spec 8, 10-13): the part instance's cap entries.
    if (std::getenv("GD07_CAS_CAPS_LEGACY")) return;
    auto num = [&](const qb::Struct& st, const char* k, float def) {
        const qb::Value* v = g.field(st, K(k));
        return v && (v->type == qb::Type::Int || v->type == qb::Type::Float) ? v->number() : def;
    };
    for (const PartDesc& pd : parts) {
        const qb::Value* cv = pd.inst->find(K("cap"));
        if (!cv || cv->type != qb::Type::Array || !cv->arr) continue;
        for (const qb::Value& ce : cv->arr->values) {
            const qb::Struct* c = structOf(&ce);
            if (!c) continue;
            Member::Cap cap;
            cap.part = pd.part, cap.material = keyOf(g.field(*c, K("material"))), cap.baseTex = pathOf(g.field(*c, K("base_tex")));
            cap.baseKey = pathKeyOf(g.field(*c, K("base_tex")));
            if (!cap.material || cap.baseTex.empty()) continue;
            Member::CapLayer base;  // white 255,255,255,255, no transform (spec 10)
            base.texture = cap.baseTex, base.textureKey = cap.baseKey, base.r = base.g = base.b = 255, base.flags = 32;
            cap.layers.push_back(base);
            for (const char* list : {"pre_layer", "layers", "post_layer"}) {
                const qb::Value* lv = g.field(*c, K(list));
                if (!lv || lv->type != qb::Type::Array || !lv->arr) continue;
                for (const qb::Value& le : lv->arr->values) {
                    const qb::Struct* l = structOf(&le);
                    if (!l) continue;
                    Member::CapLayer L;
                    L.texture = pathOf(g.field(*l, K("texture")));
                    L.textureKey = pathKeyOf(g.field(*l, K("texture")));
                    L.text = g.field(*l, K("font")) || g.field(*l, K("text"));
                    if (const qb::Value* col = g.field(*l, K("color")); col && lookup) {
                        const qb::Struct* cs = structOf(g.field(*lookup, keyOf(col)));
                        const qb::Value* d = cs ? g.field(*cs, K("diffuse")) : nullptr;
                        if (d && d->type == qb::Type::Array && d->arr && d->arr->values.size() >= 3) {
                            uint8_t* rgb[3] = {&L.r, &L.g, &L.b};
                            for (int k = 0; k < 3; ++k) *rgb[k] = uint8_t(std::clamp(int(d->arr->values[size_t(k)].number()), 0, 255));
                        } else
                            SDL_Log("band: %s: cap layer colour %s: no diffuse", m.profileName.c_str(), qbkey::names().get(keyOf(col)).c_str());
                    }
                    L.a = uint8_t(std::clamp(int(num(*l, "a", 100) * 2.55f), 0, 255));
                    L.flags = int(num(*l, "flags", 0));
                    L.transform = std::strcmp(list, "layers") == 0;
                    L.xTrans = num(*l, "x_trans", 0) * 0.01f, L.yTrans = num(*l, "y_trans", 0) * 0.01f;
                    const float xs = num(*l, "x_scale", 100), ys = num(*l, "y_scale", 100);
                    L.xScale = xs != 0 ? 1.0f / (xs * 0.01f) : 0, L.yScale = ys != 0 ? 1.0f / (ys * 0.01f) : 0;
                    L.rot = num(*l, "rot", 0) * 0.001f, L.xSkew = num(*l, "x_skew", 0) * 0.01f, L.ySkew = num(*l, "y_skew", 0) * 0.01f;
                    if (L.texture.empty() && !L.text) continue;
                    cap.layers.push_back(std::move(L));
                }
            }
            if (log)
                SDL_Log("casmat %s: %s cap %s on %s: %zu layers", m.profileName.c_str(), qbkey::names().get(pd.part).c_str(), cap.baseTex.c_str(),
                        qbkey::names().get(cap.material).c_str(), cap.layers.size());
            m.caps.push_back(std::move(cap));
        }
    }
}


// A flag of a QB struct: an unnamed key item (no_propagate) or a named one.
bool hasFlag(const qb::Struct& st, uint32_t flag) {
    for (const qb::Item& it : st.items)
        if ((!it.name && keyOf(&it.value) == flag) || it.name == flag) return true;
    return false;
}
float numOf(const qb::Value* v, float fallback) {
    if (!v) return fallback;
    if (v->type == qb::Type::Float) return v->f[0];
    if (v->type == qb::Type::Int) return float(v->i);
    return fallback;
}
// A scalar or vector QB value as xyz (a scalar applies to x, y and z; spec 3).
bool vec3Of(const qb::Value* v, float out[3]) {
    if (!v) return false;
    if (v->type == qb::Type::Vector) {
        for (int k = 0; k < 3; ++k) out[k] = v->f[k];
        return true;
    }
    if (v->type == qb::Type::Float || v->type == qb::Type::Int) {
        out[0] = out[1] = out[2] = numOf(v, 0);
        return true;
    }
    return false;
}

// CAS face shape (docs/spec/gd07_face_deform.md 1-9): every group of the
// body desc's deform_bones that the preset's cas_body.bones names (spec 4),
// its slider clamped to the group's [min, max] (default 0..1), t = (s -
// min) / (max - min), each bone transform's value = from + t (to - from) per
// component (spec 3; a transform's own min / max override the group's).
// Then the physique's additional_bone_transforms, `value` as is (spec 7).
void faceDeform(const Globals& g, const qb::Struct& app, Member& m) {
    static const bool log = std::getenv("GD07_FACEDEFORM_LOG") != nullptr;
    m.boneTweaks.clear(), m.deformMeshes.clear(), m.deformSkel = 0;
    if (std::getenv("GD07_FACEDEFORM_LEGACY")) return;
    const qb::Struct* bodyInst = structOf(app.find(K("cas_body")));
    const qb::Struct* body = bodyInst ? casDesc(g, K("cas_body"), keyOf(bodyInst->find(K("desc_id")))) : nullptr;
    const std::string who = m.profileName.empty() ? "?" : m.profileName;
    if (body) {
        m.deformSkel = keyOf(g.field(*body, K("deform_skel")));
        const std::string defMesh = strOf(g.field(*body, K("deform_mesh")));
        // The parts that follow the head (deform_child_parts: their part
        // arrays as body_specific_parts names them) and their deform skins.
        std::vector<uint32_t> childArrays;
        if (const qb::Value* dc = g.field(*body, K("deform_child_parts")); dc && dc->type == qb::Type::Array && dc->arr)
            for (const qb::Value& e : dc->arr->values)
                if (keyOf(&e)) childArrays.push_back(keyOf(&e));
        const qb::Struct* specific = structOf(g.field(*body, K("body_specific_parts")));
        m.deformMeshes.assign(m.meshes.size(), std::string());
        for (size_t i = 0; i < m.meshes.size(); ++i) {
            const uint32_t arr = i < m.meshParts.size() ? m.meshParts[i] : 0;
            if (arr == K("cas_body")) {
                m.deformMeshes[i] = defMesh;
                continue;
            }
            uint32_t real = arr;
            if (specific)
                if (const uint32_t k = keyOf(g.field(*specific, arr))) real = k;
            if (std::find(childArrays.begin(), childArrays.end(), real) == childArrays.end() &&
                std::find(childArrays.begin(), childArrays.end(), arr) == childArrays.end())
                continue;
            const qb::Struct* inst = structOf(app.find(arr));
            const qb::Struct* d = inst ? casDesc(g, arr, keyOf(inst->find(K("desc_id")))) : nullptr;
            if (d) m.deformMeshes[i] = strOf(g.field(*d, K("deform_mesh")));
            if (log)
                SDL_Log("facedeform %s: child part %s (%s): deform mesh '%s'", who.c_str(), qbkey::names().get(arr).c_str(),
                        qbkey::names().get(real).c_str(), m.deformMeshes[i].c_str());
        }
        const qb::Struct* sliders = bodyInst ? structOf(bodyInst->find(K("bones"))) : nullptr;
        const qb::Value* tv = g.field(*body, K("deform_bones"));
        if (tv && tv->type == qb::Type::KeyPtr) tv = g.find(tv->key);
        if (tv && tv->type == qb::Type::Key) tv = g.find(tv->key);
        const qb::Array* table = tv && tv->type == qb::Type::Array && tv->arr ? tv->arr.get() : nullptr;
        if (log)
            SDL_Log("facedeform %s: body %s, deform_skel %s, deform_mesh '%s', %zu groups, %zu sliders", who.c_str(),
                    qbkey::names().get(keyOf(bodyInst->find(K("desc_id")))).c_str(), qbkey::names().get(m.deformSkel).c_str(), defMesh.c_str(),
                    table ? table->values.size() : size_t(0), sliders ? sliders->items.size() : size_t(0));
        if (sliders && table)
            for (const qb::Value& ge : table->values) {
                const qb::Struct* grp = structOf(&ge);
                if (!grp) continue;
                const uint32_t gname = keyOf(grp->find(K("group_name")));
                const qb::Value* sv = sliders->find(gname);
                // GD07_FACE_SYNC_SLIDERS=min|max (development aid, card 57): every group at that end (an extreme CAS face).
                static const int extreme = [] {
                    const char* e = std::getenv("GD07_FACE_SYNC_SLIDERS");
                    return !e ? 0 : std::strcmp(e, "min") == 0 ? -1 : std::strcmp(e, "max") == 0 ? 1 : 0;
                }();
                if (!gname || (!sv && !extreme)) continue;  // only the groups the preset names (spec 4)
                const float gmin = numOf(grp->find(K("min")), 0), gmax = numOf(grp->find(K("max")), 1);
                const float slider = extreme ? (extreme > 0 ? gmax : gmin) : numOf(sv, 0);
                const qb::Value* bl = grp->find(K("bones"));
                if (!bl || bl->type != qb::Type::Array || !bl->arr) continue;
                for (const qb::Value& be : bl->arr->values) {
                    const qb::Struct* bs = structOf(&be);
                    if (!bs) continue;
                    Member::BoneTweak tw;
                    tw.bone = keyOf(bs->find(K("bone")));
                    tw.group = gname;
                    tw.noPropagate = hasFlag(*bs, K("no_propagate"));
                    tw.stopPropagate = hasFlag(*bs, K("stop_propagate"));
                    for (int kind = 0; kind < 3; ++kind) {
                        const qb::Struct* x = structOf(bs->find(K(kind == 0 ? "scaling" : kind == 1 ? "translation" : "rotation")));
                        if (!x) continue;
                        float from[3] = {0, 0, 0}, to[3] = {0, 0, 0};
                        vec3Of(x->find(K("from")), from);
                        if (!vec3Of(x->find(K("to")), to)) std::copy(from, from + 3, to);
                        const float lo = numOf(x->find(K("min")), gmin), hi = numOf(x->find(K("max")), gmax);
                        const float s = std::clamp(slider, std::min(lo, hi), std::max(lo, hi));
                        const float t = hi != lo ? (s - lo) / (hi - lo) : 0.0f;
                        float* out = kind == 0 ? tw.scale : kind == 1 ? tw.trans : tw.rot;
                        for (int c = 0; c < 3; ++c) out[c] = from[c] + t * (to[c] - from[c]);
                        (kind == 0 ? tw.hasScale : kind == 1 ? tw.hasTrans : tw.hasRot) = true;
                        if (hasFlag(*x, K("no_propagate"))) tw.noPropagate = true;
                        if (hasFlag(*x, K("stop_propagate"))) tw.stopPropagate = true;
                        if (log)
                            SDL_Log("facedeform %s: %s=%g t=%.4f %s %s (%.5f %.5f %.5f)%s%s", who.c_str(), qbkey::names().get(gname).c_str(), double(slider),
                                    double(t), qbkey::names().get(tw.bone).c_str(), kind == 0 ? "scale" : kind == 1 ? "trans" : "rot", double(out[0]),
                                    double(out[1]), double(out[2]), tw.noPropagate ? " no_propagate" : "", tw.stopPropagate ? " stop_propagate" : "");
                    }
                    if (tw.bone && (tw.hasScale || tw.hasTrans || tw.hasRot)) m.boneTweaks.push_back(tw);
                }
            }
    } else if (log)
        SDL_Log("facedeform %s: no cas_body desc", who.c_str());
    // The physique's additional_bone_transforms (the preset's, else its desc's).
    // GD07_FACEDEFORM_NOPHYSIQUE=1 (development aid): the face groups alone.
    if (std::getenv("GD07_FACEDEFORM_NOPHYSIQUE")) return;
    if (const qb::Struct* ph = structOf(app.find(K("cas_physique")))) {
        const qb::Value* abt = ph->find(K("additional_bone_transforms"));
        if (!abt)
            if (const qb::Struct* pd = casDesc(g, K("cas_physique"), keyOf(ph->find(K("desc_id"))))) abt = g.field(*pd, K("additional_bone_transforms"));
        if (abt && abt->type == qb::Type::Array && abt->arr)
            for (const qb::Value& e : abt->arr->values) {
                const qb::Struct* bs = structOf(&e);
                if (!bs) continue;
                Member::BoneTweak tw;
                tw.bone = keyOf(bs->find(K("bone")));
                for (int kind = 0; kind < 3; ++kind) {
                    const qb::Struct* x = structOf(bs->find(K(kind == 0 ? "scaling" : kind == 1 ? "translation" : "rotation")));
                    if (!x) continue;
                    float* out = kind == 0 ? tw.scale : kind == 1 ? tw.trans : tw.rot;
                    vec3Of(x->find(K("value")), out);
                    (kind == 0 ? tw.hasScale : kind == 1 ? tw.hasTrans : tw.hasRot) = true;
                    // The flags sit in each transform; no_propagate is about the scale.
                    if (kind == 0 && hasFlag(*x, K("no_propagate"))) tw.noPropagate = true;
                    if (kind == 0 && hasFlag(*x, K("stop_propagate"))) tw.stopPropagate = true;
                }
                if (log)
                    SDL_Log("facedeform %s: physique %s scale (%g %g %g) trans (%g %g %g)%s%s", who.c_str(), qbkey::names().get(tw.bone).c_str(),
                            double(tw.scale[0]), double(tw.scale[1]), double(tw.scale[2]), double(tw.trans[0]), double(tw.trans[1]), double(tw.trans[2]),
                            tw.noPropagate ? " no_propagate" : "", tw.stopPropagate ? " stop_propagate" : "");
                if (tw.bone && (tw.hasScale || tw.hasTrans || tw.hasRot)) m.boneTweaks.push_back(tw);
            }
    }
}

}  // namespace

const qb::Struct* findProfileGh4(const Globals& g, uint32_t id) {
    if (!id) return nullptr;
    for (const char* arr : {"Preset_Musician_Profiles_Locked", "Preset_Musician_Profiles_Modifiable"})
        if (const qb::Array* a = globalArray(g, K(arr)))
            for (const qb::Value& e : a->values)
                if (e.type == qb::Type::Struct && e.st && keyOf(e.st->find(K("name"))) == id) return e.st.get();
    return nullptr;
}

bool memberGh4(const Globals& g, const qb::Struct& profile, uint32_t object, uint32_t part, uint32_t songKey, Member& m) {
    const qb::Struct* app = structOf(profile.find(K("appearance")));
    if (!app) return false;
    m = Member{};
    m.gh4 = true;
    m.object = object;
    m.part = part;
    m.profile = &profile;
    const uint32_t nameKey = keyOf(profile.find(K("name")));
    m.profileName = qbkey::names().get(nameKey);
    m.role = part == K("bass") ? Role::Bassist : part == K("drum") ? Role::Drummer : part == K("vocals") ? Role::Vocalist : Role::Guitarist;
    if (object == K("bassist")) m.role = Role::Bassist;
    if (object == K("drummer")) m.role = Role::Drummer;
    if (object == K("vocalist")) m.role = Role::Vocalist;
    // The body: CAS_Full_Body (the talent: one mesh with its skeleton), else
    // every body part with a mesh [C data car_rocker_full_body.qb, scripts
    // get_body_key_from_appearance].
    const qb::Struct* body = nullptr;
    if (const qb::Struct* fb = structOf(app->find(K("CAS_Full_Body")))) body = casDesc(g, K("CAS_Full_Body"), keyOf(fb->find(K("desc_id"))));
    bool female = false;
    std::string skeleton;
    if (body) {
        m.meshes.push_back(meshOf(g, *body));
        m.meshParts.push_back(K("CAS_Full_Body"));
        m.fullBody = body;
        skeleton = qbkey::names().get(keyOf(body->find(K("skeleton"))));
        female = intOf(body->find(K("is_female")), 0) == 1;
    } else {
        if (const qb::Struct* ph = structOf(app->find(K("cas_physique")))) female = keyOf(ph->find(K("desc_id"))) == K("FemalePhysique");
        skeleton = female ? "GH_Rocker_Female" : "GH_Rocker_Male";
        for (const qb::Item& it : app->items) {
            if (!it.name || isInstrumentPart(it.name) || it.value.type != qb::Type::Struct || !it.value.st) continue;
            if (const qb::Struct* d = casDesc(g, it.name, keyOf(it.value.st->find(K("desc_id"))))) {
                if (std::string mesh = meshOf(g, *d); !mesh.empty()) m.meshes.push_back(mesh), m.meshParts.push_back(it.name);
                // cas_process_accessory_part: a part with acc_bones.
                const qb::Value* ab = g.field(*d, K("acc_bones"));
                const qb::Value *as = d->find(K("acc_skeleton")), *ar = d->find(K("acc_ragdoll"));
                if (ab && ab->type == qb::Type::Array && ab->arr && as) {
                    Member::AccPart ap;
                    ap.skeleton = as->key;
                    ap.ragdoll = ar ? ar->key : 0;
                    for (const qb::Value& b : ab->arr->values)
                        if (b.key) ap.bones.push_back(b.key);
                    if (ap.skeleton && !ap.bones.empty()) m.accParts.push_back(std::move(ap));
                }
            }
        }
        m.casBody = globalStruct(g, female ? K("cas_create_a_rocker_female") : K("cas_create_a_rocker_male"));
    }
    casMaterials(g, *app, m);
    faceDeform(g, *app, m);
    if (m.meshes.empty() || m.meshes.front().empty()) return false;
    m.female = female;
    // The skeleton: the body's, as the global pak keeps it (`<name>_original`;
    // a drummer's `<name>_Drummer`) [C data ZONES/global.pak; I: the accessory
    // bones merged on top at run time are not added].
    m.skeleton = 0;
    if (m.role == Role::Drummer) m.skeleton = qbkey::key(skeleton + "_Drummer");
    m.body = qbkey::key(skeleton + "_original");
    if (!m.skeleton) m.skeleton = m.body;
    // The instrument: the appearance's parts for the part, song_specific_instrument_data.<song>.<name> over them [C data].
    std::unordered_map<uint32_t, const qb::Struct*> parts;
    for (const qb::Item& it : app->items)
        if (it.name && it.value.type == qb::Type::Struct && it.value.st) parts[it.name] = it.value.st.get();
    const qb::Struct* songSt = songKey ? songStruct(g, songKey) : nullptr;
    if (const qb::Struct* ssid = globalStruct(g, K("song_specific_instrument_data")))
        if (const qb::Struct* forSong = structOf(g.field(*ssid, songKey)))
            if (const qb::Struct* forMe = structOf(g.field(*forSong, nameKey)))
                for (const qb::Item& it : g.expand(*forMe))
                    if (it.name && it.value.type == qb::Type::Struct && it.value.st) parts[it.name] = it.value.st.get();
    for (const char* n : instrumentParts(part)) {
        auto it = parts.find(K(n));
        if (it == parts.end()) continue;
        if (const qb::Struct* d = casDesc(g, K(n), keyOf(it->second->find(K("desc_id")))))
            if (std::string mesh = meshOf(g, *d); !mesh.empty()) m.meshes.push_back(mesh), m.meshParts.push_back(K(n));
    }
    // The anims: the body's anim_struct, the song's version of it
    // (<struct>_<song name>, its _alt when the song uses alt anim structs)
    // and its member for the part (bass / rhythm drop to guitar) [C script
    // get_anim_struct_member].
    const uint32_t animStruct = body ? keyOf(body->find(K("anim_struct"))) : K(female ? "car_female_anim_struct" : "car_male_anim_struct");
    m.animStruct = animStruct;
    const std::string asName = qbkey::names().get(animStruct);
    const uint32_t member = part ? part : K("frontend");
    auto pick = [&](const qb::Struct* st) -> const qb::Struct* {
        if (!st) return nullptr;
        if (const qb::Struct* x = structOf(st->find(member))) return x;
        if (member == K("bass") || member == K("rhythm")) return structOf(st->find(K("guitar")));
        return nullptr;
    };
    if (songSt && part) {
        const std::string songName = strOf(songSt->find(K("name")));
        uint32_t k = qbkey::key(asName + "_" + songName);
        if (intOf(songSt->find(K("use_alt_anim_structs")), 0) == 1 && globalStruct(g, qbkey::key(asName + "_" + songName + "_alt")))
            k = qbkey::key(asName + "_" + songName + "_alt");
        m.animPart = pick(globalStruct(g, k));
        if (const std::string mocap = strOf(songSt->find(K("mocap_anim_pak"))); !mocap.empty()) m.animPaks.push_back(pakPath(mocap));
    }
    if (!m.animPart) m.animPart = pick(globalStruct(g, animStruct));
    if (m.animPart)
        if (const uint32_t pk = keyOf(m.animPart->find(K("pak")))) m.animPaks.push_back(pakOfName(nullptr, qbkey::names().get(pk)));
    return true;
}

bool songAnimPart(const Globals& g, const std::vector<qb::File>& songFiles, uint32_t songKey, Member& m) {
    const qb::Struct* songSt = songKey ? songStruct(g, songKey) : nullptr;
    if (!m.gh4 || !songSt || !m.part || !m.animStruct) return false;
    auto find = [&](uint32_t k) -> const qb::Struct* {
        if (const qb::Struct* st = globalStruct(g, k)) return st;
        for (const qb::File& f : songFiles)
            if (const qb::Value* v = f.find(k); v && v->type == qb::Type::Struct && v->st) return v->st.get();
        return nullptr;
    };
    const std::string asName = qbkey::names().get(m.animStruct), songName = strOf(songSt->find(K("name")));
    const qb::Struct* st = find(qbkey::key(asName + "_" + songName));
    if (intOf(songSt->find(K("use_alt_anim_structs")), 0) == 1)
        if (const qb::Struct* alt = find(qbkey::key(asName + "_" + songName + "_alt"))) st = alt;
    if (!st) return false;
    const qb::Struct* part = structOf(st->find(m.part));
    if (!part && (m.part == K("bass") || m.part == K("rhythm"))) part = structOf(st->find(K("guitar")));
    if (!part) return false;
    m.animPart = part;
    if (const uint32_t pk = keyOf(part->find(K("pak")))) {
        const std::string path = pakOfName(nullptr, qbkey::names().get(pk));
        if (std::find(m.animPaks.begin(), m.animPaks.end(), path) == m.animPaks.end()) m.animPaks.push_back(path);
    }
    return true;
}

std::vector<Member> everyTalentGh4(const Globals& g, uint32_t songKey) {
    std::vector<Member> out;
    const qb::Array* a = globalArray(g, K("Preset_Musician_Profiles_Locked"));
    if (!a) return out;
    for (const qb::Value& e : a->values) {
        if (e.type != qb::Type::Struct || !e.st) continue;
        const qb::Struct* app = structOf(e.st->find(K("appearance")));
        if (!app || !structOf(app->find(K("CAS_Full_Body")))) continue;
        const qb::Value* parts = e.st->find(K("allowed_parts"));
        if (!parts || parts->type != qb::Type::Array || !parts->arr) continue;
        for (const qb::Value& pv : parts->arr->values) {
            const uint32_t part = keyOf(&pv);
            const uint32_t object = part == K("bass") ? K("bassist") : part == K("drum") ? K("drummer") : part == K("vocals") ? K("vocalist")
                                                                                                                         : K("guitarist");
            Member m;
            if (memberGh4(g, *e.st, object, part, songKey, m)) out.push_back(std::move(m));
        }
    }
    return out;
}

std::vector<Member> chooseBandGh4(const Globals& g, uint32_t songKey) {
    std::vector<Member> out;
    if (!globalArray(g, K("Preset_Musician_Profiles_Locked"))) return out;
    if (const qb::Value* d = g.find(K("disable_band")); intOf(d, 0) == 1) return out;
    // World Tour: band_builder_current_setup, made by the scripts' band
    // builder before the song (app.cpp runs create_band's setup scripts):
    // {name part real_part character_id}; a random character's appearance is
    // its band_builder_random_appearances entry (cas_set_random_appearance)
    // [C scripts guitar_band_builder*.qb].
    if (const qb::Array* setup = globalArray(g, K("band_builder_current_setup")); setup && !setup->values.empty()) {
        const qb::Array* randoms = globalArray(g, K("band_builder_random_appearances"));
        for (const qb::Value& v : setup->values) {
            const qb::Struct* e = structOf(&v);
            if (!e) continue;
            const uint32_t part = keyOf(e->find(K("part")));
            uint32_t real = keyOf(e->find(K("real_part")));
            if (!real) real = part;
            const uint32_t id = keyOf(e->find(K("character_id")));
            const uint32_t object = part == K("guitar") ? K("guitarist") : part == K("bass") ? K("bassist") : part == K("drum") ? K("drummer")
                                                                                                                                : K("vocalist");
            // A random appearance first (the Locked list's RandomAppearance<n>
            // profiles hold none: band_builder_get_random_appearance reads this array) [C script].
            const qb::Struct* prof = nullptr;
            if (randoms)
                for (const qb::Value& r : randoms->values)
                    if (const qb::Struct* rs = structOf(&r); rs && keyOf(rs->find(K("character_id"))) == id && structOf(rs->find(K("appearance")))) prof = rs;
            if (!prof) prof = findProfileGh4(g, id);
            if (!prof) {
                SDL_Log("band: %s: no profile for %s", qbkey::names().get(object).c_str(), qbkey::names().get(id).c_str());
                continue;
            }
            Member m;
            const bool ok = memberGh4(g, *prof, object, real == K("vocals") ? K("vocals") : real, songKey, m);
            // GD07_BANDLOG=1 (development aid): each setup entry and its member.
            if (SDL_getenv("GD07_BANDLOG"))
                SDL_Log("band setup: %s part %s real %s id %s -> %s (%zu meshes)", qbkey::names().get(object).c_str(), qbkey::names().get(part).c_str(),
                        qbkey::names().get(real).c_str(), qbkey::names().get(id).c_str(), ok ? "member" : "NO appearance", ok ? m.meshes.size() : size_t(0));
            if (SDL_getenv("GD07_BANDLOG"))
                if (const qb::Struct* app = structOf(prof->find(K("appearance")))) {
                    std::string parts;
                    for (const qb::Item& it : app->items) {
                        parts += " " + qbkey::names().get(it.name);
                        if (const qb::Struct* ps = structOf(&it.value))
                            if (const qb::Value* d = ps->find(K("desc_id"))) parts += "=" + qbkey::names().get(d->key);
                    }
                    SDL_Log("band setup:   appearance%s", parts.c_str());
                }
            if (ok) out.push_back(std::move(m));
        }
        if (!out.empty()) return out;
    }
    // band_builder_get_band_global / get_band_name: the song's band (cheats
    // not read), else default_band (random characters: none drawn) [C scripts].
    const qb::Struct* songSt = songStruct(g, songKey);
    const qb::Struct* band = nullptr;
    if (songSt)
        if (const uint32_t b = keyOf(songSt->find(K("band")))) band = globalStruct(g, b);
    if (!band) band = globalStruct(g, K("default_band"));
    if (!band) return out;
    // band_builder_add_players: player 1's character on its part (guitar
    // unless drums / vocals); band_builder_add_cpu_characters: the drummer,
    // the vocalist (James sings with a rhythm guitar, Lemmy with a bass), the
    // bassist, the guitarist [C scripts].
    const qb::Struct* p1 = globalStruct(g, K("player1_status"));
    uint32_t p1Part = p1 ? keyOf(p1->find(K("part"))) : K("guitar");
    if (p1Part != K("drum") && p1Part != K("vocals") && p1Part != K("bass")) p1Part = K("guitar");
    uint32_t p1Char = p1 ? keyOf(p1->find(K("character_id"))) : 0;
    auto bandOf = [&](const char* role) { return keyOf(band->find(K(role))); };
    struct Want {
        uint32_t object, part, id;
    };
    std::vector<Want> want;
    const uint32_t partRole = p1Part == K("guitar") ? K("guitarist") : p1Part == K("bass") ? K("bassist") : p1Part == K("drum") ? K("drummer")
                                                                                                                               : K("vocalist");
    if (!findProfileGh4(g, p1Char)) p1Char = bandOf(p1Part == K("guitar") ? "guitarist" : p1Part == K("bass") ? "bassist"
                                                       : p1Part == K("drum")                    ? "drummer"
                                                                                                : "vocalist");
    want.push_back({partRole, p1Part, p1Char});
    auto has = [&](uint32_t object) {
        for (const Want& w : want)
            if (w.object == object) return true;
        return false;
    };
    if (!has(K("drummer"))) want.push_back({K("drummer"), K("drum"), bandOf("drummer")});
    if (!has(K("vocalist"))) {
        const uint32_t v = bandOf("vocalist");
        uint32_t real = K("vocals");
        if (v == K("James") || v == K("James_ALT") || v == K("James_ZomB")) real = K("rhythm");
        else if (v == K("lemmy")) real = K("bass");
        want.push_back({K("vocalist"), real, v});
    }
    if (!has(K("bassist"))) want.push_back({K("bassist"), K("bass"), bandOf("bassist")});
    if (!has(K("guitarist"))) want.push_back({K("guitarist"), K("guitar"), bandOf("guitarist")});
    // RandomCharacter: band_builder_new_random_character makes a random CAS
    // appearance (cas_set_random_appearance, by genre); the port takes a
    // Preset_Musician_Profiles_Modifiable rocker allowed on the part (not a
    // Metallica member), picked by the song and the part, each once
    // [C script; I: the presets stand in for the randomizer, GD10-020].
    std::vector<uint32_t> used;
    auto randomFor = [&](uint32_t part) -> const qb::Struct* {
        const qb::Array* a = globalArray(g, K("Preset_Musician_Profiles_Modifiable"));
        if (!a) return nullptr;
        std::vector<const qb::Struct*> c;
        for (const qb::Value& e : a->values) {
            const qb::Struct* p = structOf(&e);
            if (!p) continue;
            const uint32_t n = keyOf(p->find(K("name")));
            const std::string nm = lower(qbkey::names().get(n));
            if (nm.rfind("james", 0) == 0 || nm.rfind("rob", 0) == 0 || nm.rfind("kirk", 0) == 0 || nm.rfind("larsulrich", 0) == 0) continue;
            if (std::find(used.begin(), used.end(), n) != used.end()) continue;
            bool ok = false;
            if (const qb::Value* ap = p->find(K("allowed_parts")); ap && ap->type == qb::Type::Array && ap->arr)
                for (const qb::Value& x : ap->arr->values) ok = ok || x.key == (part == K("rhythm") ? K("guitar") : part);
            const qb::Struct* app = structOf(p->find(K("appearance")));
            if (ok && app && !app->items.empty()) c.push_back(p);
        }
        if (c.empty()) return nullptr;
        uint32_t h = songKey ^ (part * 2654435761u);
        h ^= h >> 15, h *= 2246822519u, h ^= h >> 13;
        return c[h % c.size()];
    };
    for (const Want& w : want) {
        const qb::Struct* prof = findProfileGh4(g, w.id);
        if (!prof && w.id == K("RandomCharacter")) prof = randomFor(w.part);
        if (!prof) continue;
        used.push_back(keyOf(prof->find(K("name"))));
        Member m;
        if (memberGh4(g, *prof, w.object, w.part, songKey, m)) out.push_back(std::move(m));
    }
    return out;
}

Member memberOf(const Globals& g, uint32_t object, const qb::Struct& profile) {
    const uint32_t type = keyOf(profile.find(K("type")));
    const Role role = object == K("bassist") ? Role::Bassist : object == K("drummer") ? Role::Drummer
                      : object == K("vocalist")                                     ? Role::Vocalist
                      : object == K("guitarist")                                    ? Role::Guitarist
                      : type == K("bassist")                                        ? Role::Bassist
                      : type == K("drummer")                                        ? Role::Drummer
                      : type == K("vocalist")                                       ? Role::Vocalist
                                                                                    : Role::Guitarist;
    Member m = makeMember(g, role, object, &profile);
    m.outfit = std::max(1, intOf(profile.find(K("outfit")), 1));
    // create_band_member: outfit 2 uses skeleton2 [C script].
    if (m.outfit == 2)
        if (const uint32_t s2 = keyOf(profile.find(K("skeleton2")))) m.skeleton = s2;
    if (m.body && !bodyDesc(g, m.body)) m.body = 0;
    if (m.instrument && !instrumentDesc(g, m.instrument)) m.instrument = 0;
    return m;
}

std::vector<Member> everyBody(const Globals& g) {
    std::vector<Member> out;
    const qb::Array* profiles = globalArray(g, K("musician_profiles"));
    if (!profiles) return out;
    for (const qb::Value& e : profiles->values) {
        if (e.type != qb::Type::Struct || !e.st) continue;
        const qb::Struct* p = e.st.get();
        const uint32_t type = keyOf(p->find(K("type")));
        const Role role = type == K("bassist") ? Role::Bassist : type == K("drummer") ? Role::Drummer
                          : type == K("vocalist")                      ? Role::Vocalist
                                                                       : Role::Guitarist;
        Member base = makeMember(g, role, role == Role::Guitarist ? K("guitarist") : role == Role::Bassist ? K("bassist")
                                                                   : role == Role::Drummer                ? K("drummer")
                                                                                                          : K("vocalist"),
                                 p);
        std::vector<uint32_t> seen;
        auto add = [&](Member m) {
            if (!m.body || std::find(seen.begin(), seen.end(), m.body) != seen.end()) return;
            seen.push_back(m.body);
            out.push_back(m);
        };
        int outfits = 1;
        if (const qb::Value* o = p->find(K("outfits")); o && o->type == qb::Type::Array && o->arr) outfits = int(o->arr->values.size());
        for (int o = 1; o <= std::max(1, outfits); ++o)
            for (int s = 1; s <= 4; ++s) {
                char body[160];
                std::snprintf(body, sizeof body, "Guitarist_%s_Outfit%d_Style%d", base.profileName.c_str(), o, s);
                if (!bodyDesc(g, qbkey::key(body))) continue;
                Member m = base;
                m.body = qbkey::key(body);
                m.outfit = o, m.style = s;
                if (o == 2)
                    if (const uint32_t s2 = keyOf(p->find(K("skeleton2")))) m.skeleton = s2;
                add(m);
            }
        add(base);
    }
    return out;
}

std::vector<Member> everyInstrument(const Globals& g) {
    std::vector<Member> out;
    const qb::Array* a = globalArray(g, K("musician_instrument"));
    if (!a) return out;
    const qb::Struct* guitarist = findProfile(g, "axel");
    const qb::Struct* bassist = findProfile(g, "bassist");
    const qb::Struct* drummer = findProfile(g, "drummer");
    const qb::Struct* singer = findProfile(g, "singer");
    const qb::Struct* female = findProfile(g, "singer_female");
    for (const qb::Value& e : a->values) {
        if (e.type != qb::Type::Struct || !e.st) continue;
        const uint32_t id = keyOf(e.st->find(K("desc_id")));
        const uint32_t type = keyOf(e.st->find(K("type")));
        const std::string name = lower(qbkey::names().get(id));
        const qb::Struct* p = type == K("guitar") ? guitarist : type == K("bass") ? bassist
                              : name.find("drum") != std::string::npos ? drummer
                              : name.find("fem") != std::string::npos  ? female
                              : name.find("mic") != std::string::npos  ? singer
                                                                       : guitarist;
        if (!p || !id) continue;
        const uint32_t ptype = keyOf(p->find(K("type")));
        const Role role = ptype == K("bassist") ? Role::Bassist : ptype == K("drummer") ? Role::Drummer
                          : ptype == K("vocalist")                      ? Role::Vocalist
                                                                        : Role::Guitarist;
        Member m = makeMember(g, role, K(roleName(role)), p);
        m.instrument = id;
        out.push_back(m);
    }
    return out;
}

// gh4: standalone instrument-only members built from the preset talents'
// appearances — only the instrument parts (no body), skinned to the default
// rocker skeleton, one per distinct mesh set. For the Explore screen's
// Guitars / Bass / Drums / Mics groups (owner 11-23: "standalone, rough is
// fine"); everyInstrument reads GH3's musician_instrument, empty on gh4 discs.
std::vector<Member> everyInstrumentGh4(const Globals& g) {
    std::vector<Member> out;
    const qb::Array* a = globalArray(g, K("Preset_Musician_Profiles_Locked"));
    if (!a) return out;
    std::vector<std::vector<std::string>> seen;  // dedupe identical instruments
    for (const qb::Value& e : a->values) {
        if (e.type != qb::Type::Struct || !e.st) continue;
        const qb::Struct* app = structOf(e.st->find(K("appearance")));
        if (!app) continue;
        const qb::Value* parts = e.st->find(K("allowed_parts"));
        if (!parts || parts->type != qb::Type::Array || !parts->arr) continue;
        std::unordered_map<uint32_t, const qb::Struct*> appParts;
        for (const qb::Item& it : app->items)
            if (it.name && it.value.type == qb::Type::Struct && it.value.st) appParts[it.name] = it.value.st.get();
        const std::string talent = qbkey::names().get(keyOf(e.st->find(K("name"))));
        for (const qb::Value& pv : parts->arr->values) {
            const uint32_t part = keyOf(&pv);
            std::vector<std::string> meshes;
            for (const char* n : instrumentParts(part)) {
                auto it = appParts.find(K(n));
                if (it == appParts.end()) continue;
                if (const qb::Struct* d = casDesc(g, K(n), keyOf(it->second->find(K("desc_id")))))
                    if (std::string mesh = meshOf(g, *d); !mesh.empty()) meshes.push_back(mesh);
            }
            if (meshes.empty()) continue;
            if (std::find(seen.begin(), seen.end(), meshes) != seen.end()) continue;
            seen.push_back(meshes);
            Member m{};
            m.gh4 = true;
            m.part = part;
            m.role = part == K("bass")     ? Role::Bassist
                     : part == K("drum")   ? Role::Drummer
                     : part == K("vocals") ? Role::Vocalist
                                           : Role::Guitarist;
            m.object = m.role == Role::Bassist    ? K("bassist")
                       : m.role == Role::Drummer  ? K("drummer")
                       : m.role == Role::Vocalist ? K("vocalist")
                                                  : K("guitarist");
            m.profileName = talent;
            m.meshes = std::move(meshes);
            m.skeleton = K("GH_Rocker_Male_original");
            m.body = m.skeleton;
            out.push_back(std::move(m));
        }
    }
    return out;
}

void Library::load(const Disc& disc) {
    const auto globalPak = Pak::shared(disc, "DATA/COMPRESSED/ZONES/global.pak.xen");
    const Pak& global = *globalPak;
    for (const PakEntry& e : global.entries()) {
        if (e.type != K(".ske")) continue;
        auto [p, size] = global.data(e);
        try {
            // gh4's talent skeletons: full name <skeleton>_original, short name
            // <skeleton> (GH_Rocker_Male_James_original / GH_Rocker_Male_James)
            // [C data ZONES/global.pak]: kept under both (by the short name
            // alone, every talent fell back to GH_Rocker_Male_original and its
            // mesh was skinned on the wrong bones: James' and Rob's hands).
            auto sk = skeletons_.emplace(e.name, anim::parseSkeleton(p, size));
            if (e.fullName && e.fullName != e.name) skeletons_.emplace(e.fullName, sk.first->second);
        } catch (const std::exception& ex) {
            SDL_Log("band: skeleton %s: %s", qbkey::names().get(e.name).c_str(), ex.what());
        }
    }
    // gh4: perm_anims.pak (the hands' strums, frets and chords) and, in a
    // song, perm_anims_in_game.pak (load_perm_ingame_anims: the crowd peds'
    // GH3xp1_Crowd_* dances, the band's short intros); the two share no
    // clip [C script guitar_gems.qb, data]. GD07_CROWD_ANIMS_LEGACY=1: the
    // first only (before GD10-064: every crowd clip missing, a still crowd).
    const char* perm = "DATA/COMPRESSED/PAK/perm_anims.pak.xen";
    const char* inGame = "DATA/COMPRESSED/PAK/perm_anims_in_game.pak.xen";
    static const bool legacy = std::getenv("GD07_CROWD_ANIMS_LEGACY") != nullptr;
    if (!disc.exists(perm)) perm = inGame;
    if (disc.exists(perm)) perm_ = readClips(*Pak::shared(disc, perm));
    if (!legacy && perm != inGame && disc.exists(inGame))
        for (auto& [k, c] : readClips(*Pak::shared(disc, inGame))) perm_.emplace(k, std::move(c));
}

std::shared_ptr<Library> Library::shared(const Disc& disc) {
    static std::mutex mutex;
    static const Disc* forDisc = nullptr;
    static std::shared_ptr<Library> lib;
    std::lock_guard<std::mutex> lock(mutex);
    if (lib && forDisc == &disc) return lib;
    auto l = std::make_shared<Library>();
    l->load(disc);
    lib = l, forDisc = &disc;
    return lib;
}

const ClipMap& Library::songClips(const Disc& disc, const std::string& song) {
    std::lock_guard<std::mutex> lock(songsMutex_);
    auto it = songs_.find(song);
    if (it != songs_.end()) return it->second;
    ClipMap clips;
    const std::string path = "DATA/COMPRESSED/SONGS/" + song + "_song.pak.xen";
    if (!song.empty() && disc.exists(path)) {
        try {
            clips = readClips(*Pak::shared(disc, path));
        } catch (const std::exception&) {
            clips.clear();
        }
    }
    return songs_.emplace(song, std::move(clips)).first->second;
}

namespace {

// The CAS archive paks (cas_archive_paks: DATA/PAK/CAS/<name>.pak.xen, not
// compressed): their entry tables, read once (a few KB each), so that a
// part's .skin and its parent .tex are read alone (the paks hold 375 MB)
// [C data cas_paks.qb; I: the engine's lookup is by name across them].
struct CasEntry {
    std::string pak;
    uint64_t at = 0;  // file offset of the data
    uint32_t size = 0, type = 0, parent = 0;
    // World Tour: cas_globalpak / cas_acc_bones / cas_deform are under
    // DATA/COMPRESSED/PAK (chunked): read through the loaded pak.
    std::shared_ptr<const Pak> loaded;
    size_t index = 0;
};
class CasArchive {
public:
    static CasArchive& shared(const Disc& disc) {
        static std::mutex m;
        static std::map<const Disc*, std::unique_ptr<CasArchive>> all;
        std::lock_guard<std::mutex> lock(m);
        auto& a = all[&disc];
        if (!a) {
            a = std::make_unique<CasArchive>();
            a->index(disc);
        }
        return *a;
    }
    // The .skin (by its short name: the mesh path's base name) or the .tex (by full name key).
    const CasEntry* skin(const std::string& meshPath) const {
        std::string base = lower(meshPath);
        if (const size_t sl = base.find_last_of("\\/"); sl != std::string::npos) base = base.substr(sl + 1);
        if (const size_t dot = base.find('.'); dot != std::string::npos) base = base.substr(0, dot);
        auto it = skins_.find(qbkey::key(base));
        return it == skins_.end() ? nullptr : &it->second;
    }
    // A lone .img by its short name (cas_preset_texswaps' swap images).
    const CasEntry* img(uint32_t shortName) const {
        auto it = imgs_.find(shortName);
        return it == imgs_.end() ? nullptr : &it->second;
    }
    // A .ske by its short name (the body desc's deform_skel, GH_Male_Deform).
    const CasEntry* ske(uint32_t shortName) const {
        auto it = skes_.find(shortName);
        return it == skes_.end() ? nullptr : &it->second;
    }
    const CasEntry* byFull(uint32_t full) const {
        auto it = full_.find(full);
        return it == full_.end() ? nullptr : &it->second;
    }
    // Every .tex of the archive by full name (the guitar finishes).
    const std::unordered_map<uint32_t, CasEntry>& all() const { return full_; }
    static Bytes read(const Disc& disc, const CasEntry& e) {
        if (e.loaded) {
            auto [p, n] = e.loaded->data(e.loaded->entries()[e.index]);
            return Bytes(p, p + n);
        }
        Bytes b(e.size);
        disc.readRange(e.pak, e.at, b.data(), b.size());
        if (b.size() >= 16 && std::memcmp(b.data(), "GZ\0\0", 4) == 0) {
            const uint32_t want = uint32_t(b[4]) << 24 | uint32_t(b[5]) << 16 | uint32_t(b[6]) << 8 | b[7];
            Bytes out = inflateRaw(b.data() + 16, b.size() - 16);
            if (out.size() != want) throw std::runtime_error(e.pak + ": GZ entry inflates to the wrong size");
            return out;
        }
        return b;
    }

private:
    void index(const Disc& disc) {
        const qb::Value* dummy = nullptr;
        (void)dummy;
        static const char* const paks[] = {"cas_full_parts", "cas_globalpak", "cas_female_bodypak", "cas_male_bodypak", "cas_female_accpak", "cas_male_accpak",
                                           "cas_female_torsopak", "cas_male_torsopak", "cas_female_legspak", "cas_male_legspak",
                                           "cas_female_shoespak", "cas_male_shoespak", "cas_guitarpak", "cas_guitarpak_finishes_0",
                                           "cas_guitarpak_finishes_1", "cas_guitarpak_finishes_2", "cas_guitarpak_nh", "cas_basspak",
                                           "cas_basspak_finishes_0", "cas_basspak_finishes_1", "cas_basspak_finishes_2", "cas_basspak_nh",
                                           "cas_drumspak", "cas_vocalspak", "cas_preset_texswaps", "cas_acc_bones", "cas_deform"};
        for (const char* name : paks) {
            const std::string path = std::string("DATA/PAK/CAS/") + name + ".pak.xen";
            if (!disc.exists(path)) {
                // World Tour keeps cas_globalpak, cas_acc_bones and cas_deform with
                // the boot paks (guitar_startup LoadPak 'pak/cas_globalpak.pak', is_raw),
                // stored chunked [C data, C script]: indexed through the loaded pak.
                const std::string cp = std::string("DATA/COMPRESSED/PAK/") + name + ".pak.xen";
                if (!disc.exists(cp)) continue;
                try {
                    std::shared_ptr<const Pak> pk = Pak::shared(disc, cp);
                    const auto& es = pk->entries();
                    for (size_t i = 0; i < es.size(); ++i) {
                        CasEntry e;
                        e.pak = cp, e.size = es[i].size, e.type = es[i].type, e.parent = es[i].parent;
                        e.loaded = pk, e.index = i;
                        full_.emplace(es[i].fullName, e);
                        if (es[i].type == K(".skin")) skins_.emplace(es[i].name, e);
                        if (es[i].type == K(".img")) imgs_.emplace(es[i].name, e);
                        if (es[i].type == K(".ske")) skes_.emplace(es[i].name, e);
                        if (es[i].type == K(".ska")) skes_.emplace(es[i].name, e);
                    }
                } catch (const std::exception& ex) {
                    SDL_Log("band: %s: %s", cp.c_str(), ex.what());
                }
                continue;
            }
            const uint64_t fileSize = disc.size(path).value_or(0);
            Bytes head;
            uint64_t pos = 0;
            bool ended = false;
            while (!ended && pos + 32 <= fileSize) {
                if (pos + 32 > head.size()) {
                    const size_t chunk = size_t(std::min<uint64_t>(4096, fileSize - head.size()));
                    const size_t old = head.size();
                    head.resize(old + chunk);
                    disc.readRange(path, old, head.data() + old, chunk);
                    continue;
                }
                auto u = [&](size_t o) {
                    return uint32_t(head[o]) << 24 | uint32_t(head[o + 1]) << 16 | uint32_t(head[o + 2]) << 8 | head[o + 3];
                };
                const size_t o = size_t(pos);
                const uint32_t type = u(o);
                if (type == K(".last") || type == K("last")) break;
                CasEntry e;
                e.pak = path;
                e.at = pos + u(o + 4);
                e.size = u(o + 8);
                e.type = type;
                e.parent = u(o + 24);
                const uint32_t full = u(o + 16), shortName = u(o + 20);
                if (e.at + e.size <= fileSize) {
                    full_.emplace(full, e);
                    if (type == K(".skin")) skins_.emplace(shortName, e);
                    if (type == K(".img")) imgs_.emplace(shortName, e);
                    if (type == K(".ske")) skes_.emplace(shortName, e);
                    if (type == K(".ska")) skes_.emplace(shortName, e);
                }
                pos += 32;
            }
        }
    }
    std::unordered_map<uint32_t, CasEntry> skins_, full_, imgs_, skes_;
};

// PAK/global_model_tex's dictionary, decoded once per disc.
std::shared_ptr<const std::unordered_map<uint32_t, gh3tex::Texture>> globalModelTextures(const Disc& disc) {
    static std::mutex mu;
    static const Disc* forDisc = nullptr;
    static std::shared_ptr<const std::unordered_map<uint32_t, gh3tex::Texture>> cache;
    std::lock_guard<std::mutex> lock(mu);
    if (forDisc == &disc && cache) return cache;
    auto out = std::make_shared<std::unordered_map<uint32_t, gh3tex::Texture>>();
    const char* path = "DATA/COMPRESSED/PAK/global_model_tex.pak.xen";
    try {
        if (disc.exists(path)) {
            const auto pak = Pak::shared(disc, path);
            for (const PakEntry& e : pak->entries()) {
                if (e.type != K(".tex")) continue;
                auto [p, n] = pak->data(e);
                for (gh3tex::Texture& tx : gh3tex::decodeTexDict(p, n))
                    if (tx.supported && !tx.levels.empty()) out->emplace(tx.key, std::move(tx));
            }
        }
    } catch (const std::exception& ex) {
        SDL_Log("band: %s: %s", path, ex.what());
    }
    forDisc = &disc, cache = out;
    return cache;
}

// Cap composites (docs/spec/gd07_cas_materials.md 8, 10-13), after the
// texture swaps: per cap, its base texture (as the material holds it) and
// its layers' .img files from the CAS paks composited into a new RGBA8
// image, which replaces the base texture in that material of that part.
void applyCasCaps(const Disc& disc, const CasArchive& cas, Model& model, const std::string& who) {
    static const bool log = std::getenv("GD07_CASMATLOG") != nullptr;
    auto slashed = [](std::string s) {
        std::replace(s.begin(), s.end(), '/', '\\');
        return s;
    };
    std::unordered_map<uint32_t, gh3tex::Texture> imgs;  // layer images by the path's key
    auto layerTex = [&](const std::string& path, uint32_t rawKey) -> const gh3tex::Texture* {
        if (rawKey)
            if (auto it = imgs.find(rawKey); it != imgs.end()) return &it->second;
        std::string img = slashed(path);
        if (const size_t dot = img.find_last_of('.'); dot != std::string::npos && img.find('\\', dot) == std::string::npos) img.resize(dot);
        img += ".img";
        const uint32_t k = qbkey::key(img);
        if (auto it = imgs.find(k); it != imgs.end()) return &it->second;
        const CasEntry* e = rawKey ? cas.byFull(rawKey) : nullptr;
        if (!e) e = cas.byFull(k);
        if (!e) {
            const std::string base = img.substr(img.find_last_of('\\') == std::string::npos ? 0 : img.find_last_of('\\') + 1);
            e = cas.img(qbkey::key(base.substr(0, base.find('.'))));
        }
        if (!e) return nullptr;
        try {
            gh3tex::Texture t = gh3tex::decodeImg(CasArchive::read(disc, *e));
            if (!t.supported || t.levels.empty()) return nullptr;
            return &imgs.emplace(rawKey ? rawKey : k, std::move(t)).first->second;
        } catch (const std::exception& ex) {
            SDL_Log("band: %s: cap layer %s: %s", who.c_str(), path.c_str(), ex.what());
            return nullptr;
        }
    };
    int capNo = 0;
    for (const Member::Cap& cap : model.member.caps) {
        ++capNo;
        // The base texture: the path's key as the material holds it ('\' or '/').
        uint32_t baseKey = 0;
        for (uint32_t k : {cap.baseKey, qbkey::key(cap.baseTex), qbkey::key(slashed(cap.baseTex))}) {
            for (const Part& p : model.parts)
                if (p.casPart == cap.part)
                    for (const scene::Material& mat : p.scene.materials)
                        if (mat.key == cap.material && std::find(mat.textures.begin(), mat.textures.end(), k) != mat.textures.end()) baseKey = k;
            if (baseKey) break;
        }
        const gh3tex::Texture* base = nullptr;
        if (baseKey)
            if (auto it = model.textures.find(baseKey); it != model.textures.end()) base = &it->second;
        if (!base) {
            std::string have;
            for (const Part& p : model.parts)
                if (p.casPart == cap.part)
                    for (const scene::Material& mat : p.scene.materials) {
                        have += " " + qbkey::names().get(mat.key) + (mat.key == cap.material ? "*[" : "[");
                        for (uint32_t t : mat.textures) have += " " + qbkey::names().get(t);
                        have += "]";
                    }
            SDL_Log("band: %s: cap %s on %s: %s (part has%s)", who.c_str(), cap.baseTex.c_str(), qbkey::names().get(cap.material).c_str(),
                    !baseKey ? "the material does not use that texture" : "the texture is not loaded", have.c_str());
            continue;
        }
        std::vector<cascomp::Layer> layers;
        for (size_t i = 0; i < cap.layers.size(); ++i) {
            const Member::CapLayer& cl = cap.layers[i];
            cascomp::Layer L;
            L.tex = i == 0 ? base : cl.text ? nullptr : layerTex(cl.texture, cl.textureKey);
            if (!L.tex) {
                SDL_Log("band: %s: cap layer %s: %s", who.c_str(), cl.texture.c_str(), cl.text ? "a font layer (not drawn)" : "no such image in the CAS paks");
                continue;
            }
            L.r = cl.r, L.g = cl.g, L.b = cl.b, L.a = cl.a, L.flags = cl.flags, L.transform = cl.transform;
            L.xTrans = cl.xTrans, L.yTrans = cl.yTrans, L.xScale = cl.xScale, L.yScale = cl.yScale;
            L.rot = cl.rot, L.xSkew = cl.xSkew, L.ySkew = cl.ySkew;
            layers.push_back(L);
        }
        gh3tex::Texture out;
        std::string error;
        if (!cascomp::composite(*base, layers, out, error)) {
            SDL_Log("band: %s: cap %s: %s", who.c_str(), cap.baseTex.c_str(), error.c_str());
            continue;
        }
        const uint32_t newKey = qbkey::key("cap:" + who + ":" + std::to_string(capNo) + ":" + cap.baseTex);
        out.key = newKey;
        const int w = out.width, h = out.height;
        model.textures.insert_or_assign(newKey, std::move(out));
        int slots = 0;
        for (Part& p : model.parts)
            if (p.casPart == cap.part)
                for (scene::Material& mat : p.scene.materials)
                    if (mat.key == cap.material)
                        for (uint32_t& tk : mat.textures)
                            if (tk == baseKey) tk = newKey, ++slots;
        if (log)
            SDL_Log("casmat %s: cap %s on %s: %zu layers -> %dx%d (%d slots)", who.c_str(), cap.baseTex.c_str(), qbkey::names().get(cap.material).c_str(),
                    layers.size(), w, h, slots);
    }
}

// The CAS material steps of a gh4 rocker's build, once, after its meshes
// (docs/spec/gd07_cas_materials.md 1-5; Member::texSwaps, matValues).
// Texture swap: the `replace` path's key in the target part's meshes'
// materials takes the `with` image (its .img in the CAS paks), every slot
// that uses it. Material values: the shader constant by name in the
// material template's pixel (else vertex) shader constant table.
void applyCasMaterials(const Disc& disc, const CasArchive& cas, Model& model, const std::string& who) {
    static const bool log = std::getenv("GD07_CASMATLOG") != nullptr;
    const Member& m = model.member;
    for (const Member::TexSwap& sw : m.texSwaps) {
        auto slashed = [](std::string s) {
            std::replace(s.begin(), s.end(), '/', '\\');
            return s;
        };
        // The image: the `with` path with its extension changed to .img.
        std::string img = slashed(sw.with);
        if (const size_t dot = img.find_last_of('.'); dot != std::string::npos && img.find('\\', dot) == std::string::npos) img.resize(dot);
        img += ".img";
        const CasEntry* e = cas.byFull(qbkey::key(img));
        if (!e) e = cas.byFull(qbkey::key(sw.with.substr(0, sw.with.find_last_of('.')) + ".img"));
        if (!e) {
            std::string base = img.substr(img.find_last_of('\\') == std::string::npos ? 0 : img.find_last_of('\\') + 1);
            e = cas.img(qbkey::key(base.substr(0, base.find('.'))));
        }
        // The replaced texture: the path's key as the materials hold it
        // (their keys are of the '\' spelling; the descs mix both).
        uint32_t fromKey = 0;
        int slots = 0;
        for (uint32_t fk : {qbkey::key(sw.from), qbkey::key(slashed(sw.from))}) {
            for (const Part& p : model.parts)
                if (p.casPart == sw.target)
                    for (const scene::Material& mat : p.scene.materials)
                        for (uint32_t t : mat.textures) slots += t == fk;
            if (slots) {
                fromKey = fk;
                break;
            }
        }
        if (!e || !slots) {
            SDL_Log("band: %s: texture swap %s -> %s in %s: %s", who.c_str(), sw.from.c_str(), sw.with.c_str(), qbkey::names().get(sw.target).c_str(),
                    !e ? "no such image in the CAS paks" : "no material of the part uses it");
            continue;
        }
        try {
            gh3tex::Texture t = gh3tex::decodeImg(CasArchive::read(disc, *e));
            if (!t.supported || t.levels.empty()) {
                SDL_Log("band: %s: texture swap %s: unsupported image", who.c_str(), sw.with.c_str());
                continue;
            }
            // Its own key: only the target part's materials change.
            const uint32_t newKey = qbkey::key(img);
            t.key = newKey;
            const int w = t.width, h = t.height;
            model.textures.insert_or_assign(newKey, std::move(t));
            for (Part& p : model.parts)
                if (p.casPart == sw.target)
                    for (scene::Material& mat : p.scene.materials)
                        for (uint32_t& tk : mat.textures)
                            if (tk == fromKey) tk = newKey;
            if (log)
                SDL_Log("casmat %s: swapped %s -> %s in %s (%d slots, %dx%d)", who.c_str(), sw.from.c_str(), sw.with.c_str(),
                        qbkey::names().get(sw.target).c_str(), slots, w, h);
        } catch (const std::exception& ex) {
            SDL_Log("band: %s: texture swap %s: %s", who.c_str(), sw.with.c_str(), ex.what());
        }
    }
    applyCasCaps(disc, cas, model, who);
    if (m.matValues.empty()) return;
    const std::shared_ptr<const matlib::Library> lib = gh3shader::library(disc);
    // A constant's register: the template's Default pixel shader, else its vertex shader.
    auto reg = [&](uint32_t shader, uint32_t var, bool& pixel) -> int {
        const matlib::Template* tp = lib ? lib->find(shader) : nullptr;
        if (!tp) return -1;
        for (bool ps : {true, false}) {
            const int si = ps ? tp->ps[matlib::Default] : tp->vs[matlib::Default];
            if (si < 0) continue;
            for (const matlib::Constant& c : lib->shader(si).constants)
                if (c.set == 2 && qbkey::key(c.name) == var) {
                    pixel = ps;
                    return c.reg;
                }
        }
        return -1;
    };
    for (const Member::MatValue& mv : m.matValues) {
        int done = 0;
        int allCount = 0;  // modify_all_materials: the first 32 materials of the part's meshes
        for (Part& p : model.parts) {
            if (p.casPart != mv.part) continue;
            for (scene::Material& mat : p.scene.materials) {
                if (mv.allMaterials ? allCount++ >= 32 : std::find(mv.materials.begin(), mv.materials.end(), mat.key) == mv.materials.end()) continue;
                bool pixel = true;
                const int r = reg(mat.shader, mv.var, pixel);
                if (r < 0 || r >= 63) {
                    SDL_Log("band: %s: material %s: its shader %s has no constant %s", who.c_str(), qbkey::names().get(mat.key).c_str(),
                            qbkey::names().get(mat.shader).c_str(), qbkey::names().get(mv.var).c_str());
                    continue;
                }
                auto& consts = pixel ? mat.constsB : mat.constsA;
                if (consts.size() <= size_t(r)) consts.resize(size_t(r) + 1, {0, 0, 0, 0});
                for (int k = 0; k < mv.count; ++k) consts[size_t(r)][size_t(k)] = mv.v[k];
                ++done;
                if (log)
                    SDL_Log("casmat %s: %s %s -> %c%d", who.c_str(), qbkey::names().get(mat.key).c_str(), qbkey::names().get(mv.var).c_str(), pixel ? 'B' : 'A', r);
            }
        }
        if (!done) {
            std::string have;
            for (const Part& p : model.parts)
                if (p.casPart == mv.part)
                    for (const scene::Material& mat : p.scene.materials) have += " " + qbkey::names().get(mat.key);
            std::string want;
            for (uint32_t k : mv.materials) want += " " + qbkey::names().get(k);
            SDL_Log("band: %s: %s: no material of %s takes it (wants%s; has%s)", who.c_str(), qbkey::names().get(mv.var).c_str(),
                    qbkey::names().get(mv.part).c_str(), want.c_str(), have.c_str());
        }
    }
}

// CAS poly removal (docs/spec/gd07_poly_removal.md): OR every part's trailer
// "removes" mask; a part's triangle whose record mask shares a bit with it
// gets the indices 0x7FFF (a degenerate triangle, so every pass, shadows
// included, skips it). Once per rocker build, after the reskin and before
// the material colours. GD07_POLYREMOVE_LEGACY=1 keeps every triangle.
void applyPolyRemoval(Model& model, const std::string& who) {
    if (std::getenv("GD07_POLYREMOVE_LEGACY")) return;
    uint64_t combined = 0;
    for (const Part& p : model.parts) combined |= p.scene.removesMask;
    const bool log = std::getenv("GD07_POLYREMOVE_LOG") != nullptr;
    if (log) SDL_Log("polyremove %s: combined mask 0x%016llx", who.c_str(), (unsigned long long)combined);
    for (Part& p : model.parts) {
        scene::Scene& sc = p.scene;
        if (log && sc.removesMask) SDL_Log("polyremove %s: part %zu removes 0x%016llx", who.c_str(), size_t(&p - model.parts.data()),
                                           (unsigned long long)sc.removesMask);
        std::vector<uint32_t> removed(sc.meshes.size(), 0);
        size_t bad = 0;
        for (const scene::PolyRemoval& r : sc.removals) {
            if (!(r.mask & combined)) continue;
            if (r.mesh >= sc.meshes.size()) { ++bad; continue; }
            std::vector<uint16_t>& ix = sc.meshes[r.mesh].indices;
            if (size_t(r.start) + 3 > ix.size()) { ++bad; continue; }
            if (ix[r.start] != r.a || ix[r.start + 1] != r.b || ix[r.start + 2] != r.c) ++bad;  // not the recorded triangle
            if (!sc.meshes[r.mesh].triangleList) {  // strips (none on the disc): repeat the middle index
                ix[r.start] = ix[r.start + 2] = ix[r.start + 1];
            } else {
                ix[r.start] = ix[r.start + 1] = ix[r.start + 2] = 0x7FFF;
            }
            ++removed[r.mesh];
        }
        if (log)
            for (size_t i = 0; i < sc.meshes.size(); ++i)
                if (removed[i] || bad)
                    SDL_Log("polyremove %s: part %zu mesh %zu %s: %u/%zu triangles removed%s", who.c_str(), size_t(&p - model.parts.data()), i,
                            qbkey::name(sc.meshes[i].material).c_str(), removed[i], sc.meshes[i].indices.size() / 3,
                            bad ? " (records not matching their triangle!)" : "");
    }
}

// CAS bone deforms (docs/spec/gd07_face_deform.md 5-7). Column-vector
// affine matrices (p' = M p), rows of 4.
struct M4 {
    double m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};
M4 mul(const M4& a, const M4& b) {
    M4 r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            double v = 0;
            for (int k = 0; k < 4; ++k) v += a.m[i * 4 + k] * b.m[k * 4 + j];
            r.m[i * 4 + j] = v;
        }
    return r;
}
// The inverse of a rigid transform [R t].
M4 rigidInverse(const M4& a) {
    M4 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) r.m[i * 4 + j] = a.m[j * 4 + i];
        r.m[i * 4 + 3] = -(a.m[0 * 4 + i] * a.m[3] + a.m[1 * 4 + i] * a.m[7] + a.m[2 * 4 + i] * a.m[11]);
    }
    return r;
}
// A bone's bind local transform as the rig uses it: rotation conj(file q)
// then the file position (render/band_anim.cpp Rig::init).
M4 rotOf(double x, double y, double z, double w) {
    M4 r;
    r.m[0] = 1 - 2 * (y * y + z * z), r.m[1] = 2 * (x * y - z * w), r.m[2] = 2 * (x * z + y * w);
    r.m[4] = 2 * (x * y + z * w), r.m[5] = 1 - 2 * (x * x + z * z), r.m[6] = 2 * (y * z - x * w);
    r.m[8] = 2 * (x * z - y * w), r.m[9] = 2 * (y * z + x * w), r.m[10] = 1 - 2 * (x * x + y * y);
    return r;
}
M4 eulerDeg(const float r[3]) {  // x, then y, then z [I: the order; the face values are a few degrees]
    const double k = 3.14159265358979323846 / 180.0;
    const double cx = std::cos(r[0] * k), sx = std::sin(r[0] * k), cy = std::cos(r[1] * k), sy = std::sin(r[1] * k), cz = std::cos(r[2] * k),
                 sz = std::sin(r[2] * k);
    M4 X, Y, Z;
    X.m[5] = cx, X.m[6] = -sx, X.m[9] = sx, X.m[10] = cx;
    Y.m[0] = cy, Y.m[2] = sy, Y.m[8] = -sy, Y.m[10] = cy;
    Z.m[0] = cz, Z.m[1] = -sz, Z.m[4] = sz, Z.m[5] = cz;
    return mul(Z, mul(Y, X));
}

// The tweaks on a skeleton: per bone, the skin matrix K = R' diag(A) W^-1
// that takes a bind-space vertex to the deformed bind pose (W the bind
// world, R' the rigid deformed world, A the bone's accumulated scale) and
// the deformed local positions. Scaling is added to the bone's scale
// (1 + value) and passes to the children (their offsets and their own
// vertices) unless no_propagate; stop_propagate ends what the bone inherits
// [I: stop_propagate's exact meaning]. Translation moves the bone in its
// parent's space; rotation (degrees [I]) turns the bone and its children.
struct Deformed {
    std::vector<M4> skin, rigid;
    std::vector<std::array<float, 3>> pos;
    std::vector<std::array<double, 3>> pass;  // the scale each bone passes to its children
    std::vector<std::array<double, 3>> acc;   // each bone's own vertex scale (in its frame)
    std::vector<bool> touched;
};
// spec55 (card 57, Card 55 items 4 and 7): a translation is a model-space
// vector turned by the 3x3 of the bone's file inverse bind, and the scale the
// parent passes acts on the whole local translation (clip + tweak).
Deformed deformSkeleton(const anim::Skeleton& sk, const std::vector<const Member::BoneTweak*>& tweaks, const anim::Clip* base = nullptr,
                        bool spec55 = false) {
    const size_t n = sk.bones.size();
    Deformed d;
    d.skin.resize(n), d.rigid.resize(n), d.pos.resize(n), d.touched.assign(n, false);
    std::vector<M4> bindW(n);
    std::vector<std::array<double, 3>> pass(n);  // the scale the children inherit
    std::vector<std::array<double, 3>> accs(n, {1, 1, 1});
    // The pose the tweaks go on: the bind pose, else `base`'s first frame
    // (the deform skeleton's _default anim, spec 6).
    std::vector<anim::BonePose> basePose;
    if (base) anim::sample(*base, 0, basePose);
    for (size_t i = 0; i < n; ++i) {
        const anim::Bone& b = sk.bones[i];
        const int p = b.parent;
        // The bind local transform (Rig::init): conj(q), pos.
        M4 L = rotOf(-b.rot[0], -b.rot[1], -b.rot[2], b.rot[3]);
        L.m[3] = b.pos[0], L.m[7] = b.pos[1], L.m[11] = b.pos[2];
        bindW[i] = p >= 0 && size_t(p) < i ? mul(bindW[size_t(p)], L) : L;
        M4 P = L;  // the posed local
        if (i < basePose.size()) {
            const anim::BonePose& bp = basePose[i];
            if (bp.hasRot) {
                const double x = bp.rot[0], y = bp.rot[1], z = bp.rot[2], w = bp.rot[3];
                const double l = std::sqrt(x * x + y * y + z * z + w * w);
                if (l > 1e-9) {
                    const M4 R = rotOf(-x / l, -y / l, -z / l, w / l);
                    for (int r = 0; r < 3; ++r)
                        for (int c = 0; c < 3; ++c) P.m[r * 4 + c] = R.m[r * 4 + c];
                }
            }
            if (bp.hasPos)
                for (int c = 0; c < 3; ++c) P.m[c * 4 + 3] = base->singlePose ? bp.pos[size_t(c)] : b.pos[size_t(c)] + bp.pos[size_t(c)];
        }
        const double posed[3] = {P.m[3], P.m[7], P.m[11]};
        std::array<double, 3> inherited = {1, 1, 1};
        if (p >= 0 && size_t(p) < i) inherited = pass[size_t(p)];
        std::array<double, 3> own = {1, 1, 1};
        float trans[3] = {0, 0, 0};
        M4 rot;
        bool noProp = false, stop = false, hasRot = false;
        for (const Member::BoneTweak* t : tweaks)
            if (t->bone == b.name) {
                d.touched[i] = true;
                if (t->hasScale)
                    for (int c = 0; c < 3; ++c) own[size_t(c)] += t->scale[c];
                if (t->hasTrans)
                    for (int c = 0; c < 3; ++c) trans[c] += t->trans[c];
                if (t->hasRot) rot = mul(rot, eulerDeg(t->rot)), hasRot = true;
                noProp = noProp || (t->hasScale && t->noPropagate);
                stop = stop || t->stopPropagate;
            }
        std::array<double, 3> acc;
        for (int c = 0; c < 3; ++c) acc[size_t(c)] = (stop ? 1.0 : inherited[size_t(c)]) * own[size_t(c)];
        accs[i] = acc;
        pass[i] = stop ? std::array<double, 3>{1, 1, 1} : noProp ? inherited : acc;
        if (stop && noProp) pass[i] = {1, 1, 1};
        // The deformed local: the offset scaled by what the parent passes, plus the translation.
        M4 Ld = hasRot ? mul(P, rot) : P;
        // GD07_FACEDEFORM_TSPACE=bone (development aid): the translation in the bone's own axes.
        static const bool boneSpace = [] {
            const char* e = std::getenv("GD07_FACEDEFORM_TSPACE");
            return e && std::strcmp(e, "bone") == 0;
        }();
        double tr[3] = {trans[0], trans[1], trans[2]};
        if (spec55) {
            // The file's row-vector inverse bind B: v' = v B, so the column-vector 3x3 is B transposed.
            for (int r = 0; r < 3; ++r)
                tr[r] = b.invBind[size_t(0 * 4 + r)] * trans[0] + b.invBind[size_t(1 * 4 + r)] * trans[1] + b.invBind[size_t(2 * 4 + r)] * trans[2];
        } else if (boneSpace)
            for (int r = 0; r < 3; ++r) tr[r] = P.m[r * 4] * trans[0] + P.m[r * 4 + 1] * trans[1] + P.m[r * 4 + 2] * trans[2];
        for (int c = 0; c < 3; ++c)
            d.pos[i][size_t(c)] = spec55 ? float(inherited[size_t(c)] * (posed[c] + tr[c])) : float(inherited[size_t(c)] * posed[c] + tr[c]);
        Ld.m[3] = d.pos[i][0], Ld.m[7] = d.pos[i][1], Ld.m[11] = d.pos[i][2];
        d.rigid[i] = p >= 0 && size_t(p) < i ? mul(d.rigid[size_t(p)], Ld) : Ld;
        M4 A;
        A.m[0] = acc[0], A.m[5] = acc[1], A.m[10] = acc[2];
        d.skin[i] = mul(d.rigid[i], mul(A, rigidInverse(bindW[i])));
    }
    d.pass = std::move(pass);
    d.acc = std::move(accs);
    return d;
}

// One vertex through the deformed skin matrices (its 3 weights).
void deformVertex(const Deformed& d, const scene::Mesh& mesh, size_t k, std::array<float, 3>& p, std::array<float, 3>* nrm) {
    const auto bi = k < mesh.blendIndices.size() ? mesh.blendIndices[k] : std::array<uint8_t, 4>{0, 0, 0, 0};
    const auto bw = k < mesh.blendWeights.size() ? mesh.blendWeights[k] : std::array<float, 4>{1, 0, 0, 0};
    double out[3] = {0, 0, 0}, on[3] = {0, 0, 0}, wsum = 0;
    for (int j = 0; j < 3; ++j) {
        const double w = bw[size_t(j)];
        if (w <= 0 || bi[size_t(j)] >= d.skin.size()) continue;
        const M4& M = d.skin[bi[size_t(j)]];
        for (int r = 0; r < 3; ++r) {
            out[r] += w * (M.m[r * 4] * p[0] + M.m[r * 4 + 1] * p[1] + M.m[r * 4 + 2] * p[2] + M.m[r * 4 + 3]);
            if (nrm) on[r] += w * (M.m[r * 4] * (*nrm)[0] + M.m[r * 4 + 1] * (*nrm)[1] + M.m[r * 4 + 2] * (*nrm)[2]);
        }
        wsum += w;
    }
    if (wsum <= 0) return;
    for (int r = 0; r < 3; ++r) p[size_t(r)] = float(out[r] / wsum);
    if (nrm) {
        const double l = std::sqrt(on[0] * on[0] + on[1] * on[1] + on[2] * on[2]);
        if (l > 1e-9)
            for (int r = 0; r < 3; ++r) (*nrm)[size_t(r)] = float(on[r] / l);
    }
}

// Card 45: the tweaks on the main rig (Model::rigTweaks). `sk` is the
// skeleton the tweaks were posed on (the deform skeleton, or the main rig
// for the physique), d0 / d its pose without / with them. Every main bone
// that `sk` also has gets its deform parent's frame relative to its main
// parent's (the tweak bones between them that the main rig lacks: spec 6
// "translations and rotations also to the children of each bone in the
// deform skeleton"), the scale that parent passes (spec 5) and its own
// translation / rotation, applied after the clips (card 40 item 4).
void addRigTweaks(Model& model, const anim::Skeleton& sk, const Deformed& d0, const Deformed& d, const std::vector<const Member::BoneTweak*>& tweaks,
                  bool log, const std::string& who) {
    const anim::Skeleton& main = *model.skeleton;
    for (size_t i = 0; i < sk.bones.size(); ++i) {
        const anim::Bone& b = sk.bones[i];
        const int mi = main.find(b.name);
        const int dp = b.parent;
        if (mi < 0 || dp < 0 || size_t(dp) >= i) continue;
        const int pd = sk.find(main.bones[size_t(mi)].parentName);
        if (pd < 0) continue;
        int a = dp;  // the main parent must be a deform ancestor
        while (a >= 0 && a != pd) a = sk.bones[size_t(a)].parent;
        if (a != pd) {
            if (log) SDL_Log("facerig %s: %s: main parent is not a deform ancestor, left alone", who.c_str(), qbkey::names().get(b.name).c_str());
            continue;
        }
        Model::RigTweak rt;
        rt.bone = b.name;
        const M4 G0 = mul(rigidInverse(d0.rigid[size_t(pd)]), d0.rigid[size_t(dp)]);
        const M4 G1 = mul(rigidInverse(d.rigid[size_t(pd)]), d.rigid[size_t(dp)]);
        const M4 G0i = rigidInverse(G0);
        double change = 0;
        for (int k = 0; k < 12; ++k) rt.g0inv[k] = float(G0i.m[k]), rt.g1[k] = float(G1.m[k]), change = std::max(change, std::fabs(G1.m[k] - G0.m[k]));
        for (int c = 0; c < 3; ++c) rt.s[c] = float(d.pass[size_t(dp)][size_t(c)]), change = std::max(change, std::fabs(d.pass[size_t(dp)][size_t(c)] - 1.0));
        for (int c = 0; c < 3; ++c) rt.acc[c] = float(d.acc[i][size_t(c)]), change = std::max(change, std::fabs(d.acc[i][size_t(c)] - 1.0));
        M4 rot;
        for (const Member::BoneTweak* t : tweaks)
            if (t->bone == b.name) {
                if (t->hasTrans)
                    for (int c = 0; c < 3; ++c) rt.trans[c] += t->trans[c];
                if (t->hasRot) rot = mul(rot, eulerDeg(t->rot));
            }
        for (int r = 0; r < 3; ++r) {
            change = std::max(change, double(std::fabs(rt.trans[r])));
            for (int c = 0; c < 3; ++c) rt.rot[r * 3 + c] = float(rot.m[r * 4 + c]), change = std::max(change, std::fabs(rot.m[r * 4 + c] - (r == c ? 1.0 : 0.0)));
        }
        if (change < 1e-6) continue;
        if (log)
            SDL_Log("facerig %s: %s (deform parent %s): parent frame moved, scale (%.4f %.4f %.4f), trans (%.5f %.5f %.5f), change %.5f", who.c_str(),
                    qbkey::names().get(b.name).c_str(), qbkey::names().get(sk.bones[size_t(dp)].name).c_str(), double(rt.s[0]), double(rt.s[1]),
                    double(rt.s[2]), double(rt.trans[0]), double(rt.trans[1]), double(rt.trans[2]), change);
        model.rigTweaks.push_back(rt);
    }
}

// A general affine inverse (3x3 by cofactors).
bool affineInverse(const M4& a, M4& r) {
    const double* m = a.m;
    const double c00 = m[5] * m[10] - m[6] * m[9], c01 = m[2] * m[9] - m[1] * m[10], c02 = m[1] * m[6] - m[2] * m[5];
    const double det = m[0] * c00 + m[4] * c01 + m[8] * c02;
    if (std::fabs(det) < 1e-12) return false;
    const double k = 1.0 / det;
    r = M4{};
    double* o = r.m;
    o[0] = c00 * k, o[1] = c01 * k, o[2] = c02 * k;
    o[4] = (m[6] * m[8] - m[4] * m[10]) * k, o[5] = (m[0] * m[10] - m[2] * m[8]) * k, o[6] = (m[2] * m[4] - m[0] * m[6]) * k;
    o[8] = (m[4] * m[9] - m[5] * m[8]) * k, o[9] = (m[1] * m[8] - m[0] * m[9]) * k, o[10] = (m[0] * m[5] - m[1] * m[4]) * k;
    for (int i = 0; i < 3; ++i) o[i * 4 + 3] = -(o[i * 4] * m[3] + o[i * 4 + 1] * m[7] + o[i * 4 + 2] * m[11]);
    return true;
}
// A rotation matrix's quaternion (column-vector convention: x y z w).
std::array<double, 4> quatOfM(const M4& a) {
    const double* m = a.m;
    const double tr = m[0] + m[5] + m[10];
    double x, y, z, w;
    if (tr > 0) {
        const double s = std::sqrt(tr + 1.0) * 2;
        w = 0.25 * s, x = (m[9] - m[6]) / s, y = (m[2] - m[8]) / s, z = (m[4] - m[1]) / s;
    } else if (m[0] > m[5] && m[0] > m[10]) {
        const double s = std::sqrt(1.0 + m[0] - m[5] - m[10]) * 2;
        w = (m[9] - m[6]) / s, x = 0.25 * s, y = (m[1] + m[4]) / s, z = (m[2] + m[8]) / s;
    } else if (m[5] > m[10]) {
        const double s = std::sqrt(1.0 + m[5] - m[0] - m[10]) * 2;
        w = (m[2] - m[8]) / s, x = (m[1] + m[4]) / s, y = 0.25 * s, z = (m[6] + m[9]) / s;
    } else {
        const double s = std::sqrt(1.0 + m[10] - m[0] - m[5]) * 2;
        w = (m[4] - m[1]) / s, x = (m[2] + m[8]) / s, y = (m[6] + m[9]) / s, z = 0.25 * s;
    }
    const double l = std::sqrt(x * x + y * y + z * z + w * w);
    return {x / l, y / l, z / l, w / l};
}

// Card 57 (docs/spec/gd07_face_deform.md, Card 55): the per-frame rig of the
// shape (Model::boneShapes) and the baked vertices stored for it.
// Every main bone's neutral frame W1 follows its features: the motion the
// face pass gave the same bone on the deform skeleton (tweak bones the main
// rig lacks included: item 6's lowres rig recursion), then the physique
// pass's; a bone neither pass has keeps its local under its parent. The
// shape is that local as the animator builds it from the bind local: the
// translation added before the parent's passed scale, the rotation after the
// clip's (items 5, 7). Then each body vertex is stored as the inverse of the
// neutral skin (W1 x own scale x the FILE inverse bind, item 7) applied to
// the baked shape, so the neutral pose shows the bake once (item 8).
void buildBoneShapes(Model& model, const anim::Skeleton& defSk, bool haveFace, const Deformed& f0, const Deformed& f1, bool havePhys,
                     const Deformed& p0, const Deformed& p1, bool log, const std::string& who) {
    (void)p0;  // the physique's rest is the bind (W0)
    const anim::Skeleton& main = *model.skeleton;
    const size_t n = main.bones.size();
    std::vector<M4> W0(n), W1(n), L0(n), invBind(n);
    std::vector<std::array<double, 3>> pass(n, {1, 1, 1}), scale(n, {1, 1, 1});
    for (size_t i = 0; i < n; ++i) {
        const anim::Bone& b = main.bones[i];
        const int p = b.parent;
        M4 L = rotOf(-b.rot[0], -b.rot[1], -b.rot[2], b.rot[3]);
        L.m[3] = b.pos[0], L.m[7] = b.pos[1], L.m[11] = b.pos[2];
        L0[i] = L;
        W0[i] = p >= 0 && size_t(p) < i ? mul(W0[size_t(p)], L) : L;
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) invBind[i].m[r * 4 + c] = b.invBind[size_t(c * 4 + r)];
            invBind[i].m[r * 4 + 3] = b.invBind[size_t(12 + r)];
        }
    }
    int shaped = 0;
    double maxMove = 0;
    for (size_t i = 0; i < n; ++i) {
        const anim::Bone& b = main.bones[i];
        const int p = b.parent >= 0 && size_t(b.parent) < i ? b.parent : -1;
        const int di = haveFace ? defSk.find(b.name) : -1;
        // The scales: the face pass's (a bone the deform skeleton lacks inherits its parent's), times the physique's.
        std::array<double, 3> fp = {1, 1, 1}, fa = {1, 1, 1};
        if (di >= 0) fp = f1.pass[size_t(di)], fa = f1.acc[size_t(di)];
        else if (p >= 0 && haveFace) fp = fa = pass[size_t(p)];  // [I] propagate as the deform skeleton would
        for (int c = 0; c < 3; ++c) {
            pass[i][size_t(c)] = fp[size_t(c)] * (havePhys ? p1.pass[i][size_t(c)] : 1.0);
            scale[i][size_t(c)] = fa[size_t(c)] * (havePhys ? p1.acc[i][size_t(c)] : 1.0);
        }
        // The neutral frame.
        M4 Mf;  // the face motion in model space
        if (di >= 0) Mf = mul(f1.rigid[size_t(di)], rigidInverse(f0.rigid[size_t(di)]));
        bool own = di >= 0 || havePhys;
        if (own) {
            const M4 base = havePhys ? p1.rigid[i] : W0[i];
            // The physique moved the bone from W0 to `base`; the face moves it by Mf at the bind.
            W1[i] = havePhys ? mul(mul(p1.rigid[i], rigidInverse(W0[i])), mul(Mf, W0[i])) : mul(Mf, base);
        } else {
            M4 L = L0[i];
            if (p >= 0)
                for (int c = 0; c < 3; ++c) L.m[c * 4 + 3] *= pass[size_t(p)][size_t(c)];
            W1[i] = p >= 0 ? mul(W1[size_t(p)], L) : L;
            // Its local is the bind's; only the scales it passes / takes, if any.
            Model::BoneShape sh;
            sh.bone = b.name;
            double change = 0;
            for (int c = 0; c < 3; ++c) {
                sh.scale[c] = float(scale[i][size_t(c)]), sh.pass[c] = float(pass[i][size_t(c)]);
                change = std::max({change, std::fabs(scale[i][size_t(c)] - 1), std::fabs(pass[i][size_t(c)] - 1)});
            }
            if (change >= 1e-6) model.boneShapes.push_back(sh);
            continue;
        }
        // Its local under the parent, as the animator will build it.
        const M4 L1 = p >= 0 ? mul(rigidInverse(W1[size_t(p)]), W1[i]) : W1[i];
        const std::array<double, 3> pp = p >= 0 ? pass[size_t(p)] : std::array<double, 3>{1, 1, 1};
        Model::BoneShape sh;
        sh.bone = b.name;
        double change = 0;
        for (int c = 0; c < 3; ++c) {
            sh.trans[c] = float(L1.m[c * 4 + 3] / pp[size_t(c)] - L0[i].m[c * 4 + 3]);
            sh.scale[c] = float(scale[i][size_t(c)]), sh.pass[c] = float(pass[i][size_t(c)]);
            change = std::max({change, std::fabs(double(sh.trans[c])), std::fabs(scale[i][size_t(c)] - 1), std::fabs(pass[i][size_t(c)] - 1)});
        }
        // Rotation: the clip's (the bind's at neutral) then the shape's: q1 = q0 dq.
        M4 R0 = L0[i], R1 = L1;
        for (int r = 0; r < 3; ++r) R0.m[r * 4 + 3] = R1.m[r * 4 + 3] = 0;
        const auto dq = quatOfM(mul(rigidInverse(R0), R1));
        for (int c = 0; c < 4; ++c) sh.rot[c] = float(dq[size_t(c)]);
        change = std::max(change, std::sqrt(dq[0] * dq[0] + dq[1] * dq[1] + dq[2] * dq[2]));
        // The stored local must rebuild W1 exactly; snap W1 to what the animator will make.
        {
            const M4 Rq = rotOf(dq[0], dq[1], dq[2], dq[3]);
            M4 L = mul(R0, Rq);
            for (int c = 0; c < 3; ++c) L.m[c * 4 + 3] = (L0[i].m[c * 4 + 3] + double(sh.trans[c])) * pp[size_t(c)];
            W1[i] = p >= 0 ? mul(W1[size_t(p)], L) : L;
        }
        if (change < 1e-6) continue;
        maxMove = std::max(maxMove, std::sqrt(std::pow(W1[i].m[3] - W0[i].m[3], 2) + std::pow(W1[i].m[7] - W0[i].m[7], 2) + std::pow(W1[i].m[11] - W0[i].m[11], 2)));
        model.boneShapes.push_back(sh);
        ++shaped;
        if (log)
            SDL_Log("facesync %s: shape %s: trans (%.5f %.5f %.5f) rot (%.4f %.4f %.4f %.4f) scale (%.4f %.4f %.4f) pass (%.4f %.4f %.4f)", who.c_str(),
                    qbkey::names().get(b.name).c_str(), double(sh.trans[0]), double(sh.trans[1]), double(sh.trans[2]), dq[0], dq[1], dq[2], dq[3],
                    double(sh.scale[0]), double(sh.scale[1]), double(sh.scale[2]), double(sh.pass[0]), double(sh.pass[1]), double(sh.pass[2]));
    }
    // The neutral skin per bone (W1 x the file inverse bind; the bone's own
    // scale stays in the stored vertices, which every skinning path then
    // shows: the accessory ragdolls skin world x invBind) and the stored vertices.
    std::vector<M4> K(n);
    for (size_t i = 0; i < n; ++i) K[i] = mul(W1[i], invBind[i]);
    double maxFix = 0;
    size_t fixed = 0;
    for (Part& part : model.parts)
        for (scene::Mesh& tm : part.scene.meshes)
            for (size_t k = 0; k < tm.positions.size(); ++k) {
                const auto bi = k < tm.blendIndices.size() ? tm.blendIndices[k] : std::array<uint8_t, 4>{0, 0, 0, 0};
                const auto bw = k < tm.blendWeights.size() ? tm.blendWeights[k] : std::array<float, 4>{1, 0, 0, 0};
                M4 S;
                for (double& v : S.m) v = 0;
                double ws = 0;
                for (int j = 0; j < 3; ++j) {
                    if (bw[size_t(j)] <= 0 || bi[size_t(j)] >= n) continue;
                    for (int e = 0; e < 12; ++e) S.m[e] += bw[size_t(j)] * K[bi[size_t(j)]].m[e];
                    ws += bw[size_t(j)];
                }
                if (ws <= 0) continue;
                for (int e = 0; e < 12; ++e) S.m[e] /= ws;
                S.m[15] = 1;
                M4 Si;
                if (!affineInverse(S, Si)) continue;
                std::array<float, 3>& v = tm.positions[k];
                const double x = v[0], y = v[1], z = v[2];
                double o[3];
                for (int r = 0; r < 3; ++r) o[r] = Si.m[r * 4] * x + Si.m[r * 4 + 1] * y + Si.m[r * 4 + 2] * z + Si.m[r * 4 + 3];
                const double mv = std::sqrt((o[0] - x) * (o[0] - x) + (o[1] - y) * (o[1] - y) + (o[2] - z) * (o[2] - z));
                if (mv < 1e-9) continue;
                maxFix = std::max(maxFix, mv), ++fixed;
                for (int r = 0; r < 3; ++r) v[size_t(r)] = float(o[r]);
                if (k < tm.normals.size()) {
                    std::array<float, 3>& nn = tm.normals[k];
                    double q[3], l = 0;
                    for (int r = 0; r < 3; ++r) q[r] = Si.m[r * 4] * nn[0] + Si.m[r * 4 + 1] * nn[1] + Si.m[r * 4 + 2] * nn[2], l += q[r] * q[r];
                    if (l > 1e-12)
                        for (int r = 0; r < 3; ++r) nn[size_t(r)] = float(q[r] / std::sqrt(l));
                }
            }
    if (log)
        SDL_Log("facesync %s: %d bone shapes (max bone move %.3f cm), %zu vertices stored for the neutral skin (max %.3f cm)", who.c_str(), shaped,
                maxMove * 100.0, fixed, maxFix * 100.0);
}

// Spec 6: the face groups posed on the deform skeleton, the deform skins
// re-skinned from that pose and the change copied onto the parts' own
// vertices (the same vertex order; meshes matched by material and count);
// then the physique transforms on the main rig: its bones moved (the
// children's offsets) and the vertices baked with each bone's scale.
void applyBoneTweaks(const Disc& disc, const CasArchive& cas, Library& lib, Model& model, const std::string& who) {
    const Member& m = model.member;
    model.rigTweaks.clear(), model.boneShapes.clear(), model.faceRefs.clear();
    if (m.boneTweaks.empty()) return;
    static const bool log = std::getenv("GD07_FACEDEFORM_LOG") != nullptr;
    // Card 57: GD07_FACE_SYNC_LOG=1 keeps the vertices before / after the shape for the animator's checks.
    static const bool syncLog = std::getenv("GD07_FACE_SYNC_LOG") != nullptr;
    if (syncLog)
        for (size_t pi = 0; pi < model.parts.size(); ++pi) {
            if (model.parts[pi].casPart && isInstrumentPart(model.parts[pi].casPart)) continue;
            for (size_t mi = 0; mi < model.parts[pi].scene.meshes.size(); ++mi) {
                Model::FaceRef r;
                r.part = pi, r.mesh = mi, r.orig = model.parts[pi].scene.meshes[mi].positions;
                model.faceRefs.push_back(std::move(r));
            }
        }
    // Card 45: the tweaks also go on the main rig, after the clips (spec 6's
    // last step; card 40 item 4). GD07_FACE_RIG_LEGACY=1: the bake alone.
    static const bool rigLegacy = std::getenv("GD07_FACE_RIG_LEGACY") != nullptr;
    // GD07_FACE_RIG_NOBAKE=1 (development aid): no vertex bake; the rig carries the scale too.
    static const bool noBake = !rigLegacy && std::getenv("GD07_FACE_RIG_NOBAKE") != nullptr;
    // Card 57: the spec's rig (Card 55): Model::boneShapes, the file's inverse
    // binds, the bake stored for them. GD07_FACE_SYNC_LEGACY=1: card 45's rigTweaks.
    static const bool syncLegacy = rigLegacy || noBake || std::getenv("GD07_FACE_SYNC_LEGACY") != nullptr;
    const bool spec55 = !syncLegacy;
    // What the shapes are made from: the face pass on the deform skeleton and
    // the physique pass on the main one, each without / with the tweaks.
    anim::Skeleton shapeDefSk;
    Deformed faceD0, faceD1, physD0, physD1;
    bool haveFace = false, havePhys = false;
    std::vector<const Member::BoneTweak*> face, physique;
    // GD07_FACEDEFORM_DROP=<group>,<group> (development aid, card 35): those face groups left out.
    static const std::string drop = [] {
        const char* e = std::getenv("GD07_FACEDEFORM_DROP");
        return e ? "," + std::string(e) + "," : std::string();
    }();
    for (const Member::BoneTweak& t : m.boneTweaks) {
        if (t.group && !drop.empty() && drop.find("," + qbkey::names().get(t.group) + ",") != std::string::npos) continue;
        (t.group ? face : physique).push_back(&t);
    }
    if (!face.empty() && m.deformSkel) {
        anim::Skeleton defSk;
        if (const anim::Skeleton* s = lib.skeleton(m.deformSkel)) defSk = *s;
        else if (const CasEntry* e = cas.ske(m.deformSkel)) {
            try {
                const Bytes b = CasArchive::read(disc, *e);
                defSk = anim::parseSkeleton(b.data(), b.size());
            } catch (const std::exception& ex) {
                SDL_Log("band: %s: deform skeleton: %s", who.c_str(), ex.what());
            }
        }
        if (defSk.bones.empty()) SDL_Log("band: %s: no deform skeleton %s", who.c_str(), qbkey::names().get(m.deformSkel).c_str());
        else {
            // Its _default anim (perm_anims, else the CAS paks).
            std::shared_ptr<const anim::Clip> defClip;
            const uint32_t dk = qbkey::key(qbkey::names().get(m.deformSkel) + "_default");
            if (auto it = lib.permClips().find(dk); it != lib.permClips().end()) defClip = it->second;
            else if (const CasEntry* ce = cas.ske(dk)) {
                try {
                    const Bytes b = CasArchive::read(disc, *ce);
                    defClip = std::make_shared<anim::Clip>(anim::parseClip(b.data(), b.size()));
                } catch (const std::exception& ex) {
                    SDL_Log("band: %s: deform default anim: %s", who.c_str(), ex.what());
                }
            }
            static const bool noDefault = std::getenv("GD07_FACEDEFORM_NODEFAULT") != nullptr;  // development aid
            if (noDefault) defClip.reset();
            if (log)
                SDL_Log("facedeform %s: deform skeleton %s (%zu bones), default anim %s", who.c_str(), qbkey::names().get(m.deformSkel).c_str(),
                        defSk.bones.size(), defClip ? "found" : "none");
            const Deformed d = deformSkeleton(defSk, face, defClip.get(), spec55);
            if (spec55 && model.skeleton) {
                shapeDefSk = defSk, faceD0 = deformSkeleton(defSk, {}, defClip.get(), true), faceD1 = d, haveFace = true;
            } else if (!rigLegacy && model.skeleton) {
                // The tweak bones the main rig lacks pass on their translations,
                // rotations and the scale of their children's offsets (card 45:
                // dropping that scale opened more mouths). GD07_FACE_RIG_NOSCALE=1
                // (development aid): without their scale.
                static const bool allScale = std::getenv("GD07_FACE_RIG_NOSCALE") == nullptr;
                std::vector<Member::BoneTweak> own;
                own.reserve(face.size());
                for (const Member::BoneTweak* t : face) {
                    own.push_back(*t);
                    if (!allScale && model.skeleton->find(t->bone) < 0) own.back().hasScale = false;
                }
                std::vector<const Member::BoneTweak*> rigFace;
                for (const Member::BoneTweak& t : own) rigFace.push_back(&t);
                addRigTweaks(model, defSk, deformSkeleton(defSk, {}, defClip.get()), deformSkeleton(defSk, rigFace, defClip.get()), rigFace, log, who);
            }
            if (std::getenv("GD07_FACERIG_PROBE") && model.skeleton) {
                std::vector<int> wc(model.skeleton->bones.size(), 0);
                for (const Part& part : model.parts)
                    for (const scene::Mesh& tm : part.scene.meshes)
                        for (size_t k = 0; k < tm.blendIndices.size(); ++k)
                            for (int j = 0; j < 3; ++j)
                                if (k < tm.blendWeights.size() && tm.blendWeights[k][size_t(j)] > 0 && tm.blendIndices[k][size_t(j)] < wc.size())
                                    ++wc[tm.blendIndices[k][size_t(j)]];
                for (size_t i = 0; i < defSk.bones.size(); ++i) {
                    const anim::Bone& b = defSk.bones[i];
                    const int mi = model.skeleton->find(b.name);
                    SDL_Log("facerigprobe %s: def %s parent %s | main %s parent %s weights %d", who.c_str(), qbkey::names().get(b.name).c_str(),
                            qbkey::names().get(b.parentName).c_str(), mi >= 0 ? "yes" : "NO",
                            mi >= 0 ? qbkey::names().get(model.skeleton->bones[size_t(mi)].parentName).c_str() : "-", mi >= 0 ? wc[size_t(mi)] : -1);
                }
            }
            if (log)
                for (size_t i = 0; i < defSk.bones.size(); ++i)
                    if (d.touched[i]) {
                        const M4& k = d.skin[i];
                        SDL_Log("facedeform %s: deform bone %s: scale (%.4f %.4f %.4f) pos (%.4f %.4f %.4f) -> (%.4f %.4f %.4f)", who.c_str(),
                                qbkey::names().get(defSk.bones[i].name).c_str(), std::sqrt(k.m[0] * k.m[0] + k.m[4] * k.m[4] + k.m[8] * k.m[8]),
                                std::sqrt(k.m[1] * k.m[1] + k.m[5] * k.m[5] + k.m[9] * k.m[9]), std::sqrt(k.m[2] * k.m[2] + k.m[6] * k.m[6] + k.m[10] * k.m[10]),
                                double(defSk.bones[i].pos[0]), double(defSk.bones[i].pos[1]), double(defSk.bones[i].pos[2]), double(d.pos[i][0]),
                                double(d.pos[i][1]), double(d.pos[i][2]));
                    }
            for (Part& part : model.parts) {
                if (noBake) break;
                size_t mi = 0;
                for (; mi < m.meshes.size(); ++mi)
                    if (mi < m.meshParts.size() && m.meshParts[mi] == part.casPart) break;
                if (mi >= m.deformMeshes.size() || m.deformMeshes[mi].empty()) continue;
                const CasEntry* e = cas.skin(m.deformMeshes[mi]);
                if (!e) {
                    SDL_Log("band: %s: deform mesh %s is not in the CAS paks", who.c_str(), m.deformMeshes[mi].c_str());
                    continue;
                }
                scene::Scene def;
                try {
                    const Bytes b = CasArchive::read(disc, *e);
                    def = scene::parse(b.data(), b.size(), scene::Kind::Skin);
                } catch (const std::exception& ex) {
                    SDL_Log("band: %s: %s: %s", who.c_str(), m.deformMeshes[mi].c_str(), ex.what());
                    continue;
                }
                std::vector<bool> used(def.meshes.size(), false);
                int matched = 0;
                double maxMove = 0, maxOff = 0;
                for (size_t j = 0; j < part.scene.meshes.size(); ++j) {
                    scene::Mesh& tm = part.scene.meshes[j];
                    const size_t nv = tm.positions.size();
                    size_t dj = def.meshes.size();
                    for (size_t c = 0; c < def.meshes.size() && dj == def.meshes.size(); ++c)
                        if (!used[c] && def.meshes[c].material == tm.material && def.meshes[c].positions.size() == nv) dj = c;
                    if (dj == def.meshes.size() && j < def.meshes.size() && !used[j] && def.meshes[j].positions.size() == nv) dj = j;
                    if (dj == def.meshes.size()) {
                        if (log) SDL_Log("facedeform %s: %s mesh %zu (%zu verts): no deform mesh", who.c_str(), m.deformMeshes[mi].c_str(), j, nv);
                        continue;
                    }
                    used[dj] = true, ++matched;
                    const scene::Mesh& dm = def.meshes[dj];
                    // The deform skin's vertex for each of ours: the same
                    // index when it sits at the same place, else the one
                    // at our vertex's position [I: the files keep the order
                    // for most meshes].
                    std::unordered_map<uint64_t, size_t> at;
                    auto keyAt = [](const std::array<float, 3>& p) {
                        auto q = [](float v) { return uint64_t(int64_t(std::lround(double(v) * 2000.0)) & 0x1fffff); };
                        return q(p[0]) << 42 | q(p[1]) << 21 | q(p[2]);
                    };
                    int moved = 0, unmatched = 0;
                    for (size_t k = 0; k < nv; ++k) {
                        size_t src = k;
                        double off = 0;
                        for (int c = 0; c < 3; ++c) off = std::max(off, double(std::fabs(tm.positions[k][size_t(c)] - dm.positions[k][size_t(c)])));
                        if (off > 1e-3) {
                            if (at.empty())
                                for (size_t q = 0; q < dm.positions.size(); ++q) at.emplace(keyAt(dm.positions[q]), q);
                            auto it = at.find(keyAt(tm.positions[k]));
                            if (it == at.end()) {
                                ++unmatched;
                                continue;
                            }
                            src = it->second, ++moved;
                        }
                        maxOff = std::max(maxOff, off);
                        std::array<float, 3> p = dm.positions[src], n1 = src < dm.normals.size() ? dm.normals[src] : std::array<float, 3>{0, 0, 0};
                        const std::array<float, 3> n0 = n1;
                        deformVertex(d, dm, src, p, src < dm.normals.size() ? &n1 : nullptr);
                        double mv = 0;
                        for (int c = 0; c < 3; ++c) {
                            const float delta = p[size_t(c)] - dm.positions[src][size_t(c)];
                            tm.positions[k][size_t(c)] += delta;
                            mv = std::max(mv, double(std::fabs(delta)));
                        }
                        maxMove = std::max(maxMove, mv);
                        if (k < tm.normals.size() && src < dm.normals.size()) {
                            std::array<float, 3>& tn = tm.normals[k];
                            double l = 0;
                            for (int c = 0; c < 3; ++c) tn[size_t(c)] += n1[size_t(c)] - n0[size_t(c)], l += double(tn[size_t(c)]) * tn[size_t(c)];
                            if (l > 1e-12)
                                for (int c = 0; c < 3; ++c) tn[size_t(c)] = float(tn[size_t(c)] / std::sqrt(l));
                        }
                    }
                    if (log && (moved || unmatched))
                        SDL_Log("facedeform %s: %s mesh %zu (%s, %zu verts): %d by position, %d unmatched", who.c_str(), m.deformMeshes[mi].c_str(), j,
                                qbkey::names().get(tm.material).c_str(), nv, moved, unmatched);
                }
                if (log)
                    SDL_Log("facedeform %s: %s: %d/%zu meshes re-skinned (deform skin %zu meshes), max move %.4f, max part-vs-deform offset %.5f", who.c_str(),
                            m.deformMeshes[mi].c_str(), matched, part.scene.meshes.size(), def.meshes.size(), maxMove, maxOff);
            }
        }
    }
    if (!physique.empty() && model.skeleton) {
        const Deformed d = deformSkeleton(*model.skeleton, physique, nullptr, spec55);
        if (spec55) physD0 = deformSkeleton(*model.skeleton, {}, nullptr, true), physD1 = d, havePhys = true;
        else if (!rigLegacy) addRigTweaks(model, *model.skeleton, deformSkeleton(*model.skeleton, {}), d, physique, log, who);
        auto sk = std::make_shared<anim::Skeleton>(*model.skeleton);
        for (size_t i = 0; i < sk->bones.size(); ++i) {
            anim::Bone& b = sk->bones[i];
            b.pos = {d.pos[i][0], d.pos[i][1], d.pos[i][2]};
            const M4 inv = rigidInverse(d.rigid[i]);
            // Back to the file's row-vector layout (Rig::init transposes it).
            b.invBind.fill(0);
            for (int r = 0; r < 3; ++r) {
                for (int c = 0; c < 3; ++c) b.invBind[size_t(c * 4 + r)] = float(inv.m[r * 4 + c]);
                b.invBind[size_t(12 + r)] = float(inv.m[r * 4 + 3]);
            }
            b.invBind[15] = 1;
        }
        for (Part& part : model.parts) {
            if (noBake) break;
            if (part.casPart && isInstrumentPart(part.casPart)) continue;
            for (scene::Mesh& tm : part.scene.meshes)
                for (size_t k = 0; k < tm.positions.size(); ++k) deformVertex(d, tm, k, tm.positions[k], k < tm.normals.size() ? &tm.normals[k] : nullptr);
        }
        if (log)
            for (const Member::BoneTweak* t : physique) {
                const int i = sk->find(t->bone);
                if (i < 0) SDL_Log("facedeform %s: physique bone %s is not in the skeleton", who.c_str(), qbkey::names().get(t->bone).c_str());
            }
        // Card 45: the bind stays; the animator moves the bones (rigTweaks).
        if (rigLegacy) {
            model.mergedSkeleton = sk;
            model.skeleton = sk.get();
        }
    }
    for (Model::FaceRef& r : model.faceRefs) r.target = model.parts[r.part].scene.meshes[r.mesh].positions;
    if (spec55 && (haveFace || havePhys) && model.skeleton) buildBoneShapes(model, shapeDefSk, haveFace, faceD0, faceD1, havePhys, physD0, physD1, log, who);
}

namespace {
// Card 257: AnimEvents_TempoMatching = [{anim = <clip> events = [{time = <s>} ...]} ...]
// from PAK/animq.pak.xen, read once [spec].
std::shared_ptr<const std::unordered_map<uint32_t, std::vector<float>>> tempoMarkers(const Disc& disc) {
    static std::mutex mu;
    static std::shared_ptr<const std::unordered_map<uint32_t, std::vector<float>>> cached;
    static bool tried = false;
    std::lock_guard<std::mutex> lock(mu);
    if (tried) return cached;
    tried = true;
    auto out = std::make_shared<std::unordered_map<uint32_t, std::vector<float>>>();
    const std::string path = "DATA/COMPRESSED/PAK/animq.pak.xen";
    try {
        if (!disc.exists(path)) throw std::runtime_error("not on the disc");
        const auto pak = Pak::shared(disc, path);
        constexpr uint32_t kQb = qbkey::key(".qb");
        for (const PakEntry& e : pak->entries()) {
            if (e.type != kQb) continue;
            const auto span = pak->data(e);
            const qb::File f = qb::decode(span.first, span.second);
            const qb::Value* v = f.find(qbkey::key("AnimEvents_TempoMatching"));
            if (!v || v->type != qb::Type::Array || !v->arr) continue;
            for (const qb::Value& ent : v->arr->values) {
                if (ent.type != qb::Type::Struct || !ent.st) continue;
                const qb::Value* anim = ent.st->find(qbkey::key("anim"));
                const qb::Value* evs = ent.st->find(qbkey::key("events"));
                if (!anim || !evs || evs->type != qb::Type::Array || !evs->arr) continue;
                std::vector<float> times;
                for (const qb::Value& ev : evs->arr->values)
                    if (ev.type == qb::Type::Struct && ev.st)
                        if (const qb::Value* t = ev.st->find(qbkey::key("time"))) times.push_back(t->number());
                std::sort(times.begin(), times.end());
                (*out)[anim->key] = std::move(times);
            }
        }
        SDL_Log("band: AnimEvents_TempoMatching: %zu clips", out->size());
    } catch (const std::exception& ex) {
        SDL_Log("band: %s: %s", path.c_str(), ex.what());
    }
    cached = out;
    return cached;
}
}  // namespace

std::unique_ptr<Model> loadModelGh4(const Disc& disc, Library& lib, const Member& m, std::string& error) {
    auto model = std::make_unique<Model>();
    model->member = m;
    model->skeleton = lib.skeleton(m.skeleton);
    if (!model->skeleton) model->skeleton = lib.skeleton(m.body);
    if (!model->skeleton) model->skeleton = lib.skeleton(K("GH_Rocker_Male_original"));
    const std::string who = m.profileName.empty() ? std::string(roleName(m.role)) : m.profileName;
    if (!model->skeleton) {
        error = who + ": no skeleton " + qbkey::names().get(m.body);
        return nullptr;
    }
    const CasArchive& cas = CasArchive::shared(disc);
    // skeleton_mergeskeleton: each accessory part's acc_bones as its
    // acc_skeleton has them (bind pose, parent) over the body's skeleton,
    // which holds every accessory bone at a stock place [C script
    // cas_process_accessory_part; I: the bone's transforms and parent
    // copied by name]. Without it the parts' hair / coat tails were skinned
    // on the stock bones and no ragdoll moved them: they followed the head /
    // hips rigidly, through the body.
    if (!m.accParts.empty() && !std::getenv("GD07_NO_ACC_MERGE")) {
        auto sk = std::make_shared<anim::Skeleton>(*model->skeleton);
        for (const Member::AccPart& ap : m.accParts) {
            const CasEntry* se = cas.byFull(ap.skeleton);
            if (!se) {
                SDL_Log("band: %s: accessory skeleton %s is not in the CAS paks", who.c_str(), qbkey::names().get(ap.skeleton).c_str());
                continue;
            }
            try {
                const Bytes sb = CasArchive::read(disc, *se);
                const anim::Skeleton acc = anim::parseSkeleton(sb.data(), sb.size());
                for (uint32_t k : ap.bones) {
                    const int i = sk->find(k), j = acc.find(k);
                    if (i < 0 || j < 0) {
                        SDL_Log("band: %s: accessory bone %s is not in %s", who.c_str(), qbkey::names().get(k).c_str(),
                                i < 0 ? "the body's skeleton" : qbkey::names().get(ap.skeleton).c_str());
                        continue;
                    }
                    anim::Bone& d = sk->bones[size_t(i)];
                    const anim::Bone& s = acc.bones[size_t(j)];
                    const int p = sk->find(s.parentName);
                    if (std::getenv("GD07_RAGDOLL_LOG"))
                        SDL_Log("band: %s: merge %s from %s: parent %s -> %s, pos (%.3f %.3f %.3f) -> (%.3f %.3f %.3f)", who.c_str(),
                                qbkey::names().get(k).c_str(), qbkey::names().get(ap.skeleton).c_str(), qbkey::names().get(d.parentName).c_str(),
                                qbkey::names().get(s.parentName).c_str(), double(d.pos[0]), double(d.pos[1]), double(d.pos[2]), double(s.pos[0]),
                                double(s.pos[1]), double(s.pos[2]));
                    d.pos = s.pos, d.rot = s.rot, d.invBind = s.invBind, d.flags = s.flags;
                    if (p >= 0 && p < i) d.parent = p, d.parentName = s.parentName;
                    else if (s.parentName != d.parentName)
                        SDL_Log("band: %s: accessory bone %s keeps its parent (%s is after it)", who.c_str(), qbkey::names().get(k).c_str(),
                                qbkey::names().get(s.parentName).c_str());
                }
            } catch (const std::exception& ex) {
                SDL_Log("band: %s: accessory skeleton %s: %s", who.c_str(), qbkey::names().get(ap.skeleton).c_str(), ex.what());
            }
        }
        model->mergedSkeleton = sk;
        model->skeleton = sk.get();
    }
    std::vector<uint32_t> texDone;
    for (size_t mi = 0; mi < m.meshes.size(); ++mi) {
        const std::string& mesh = m.meshes[mi];
        const CasEntry* e = cas.skin(mesh);
        if (!e) {
            if (mesh == m.meshes.front()) {
                error = who + ": " + mesh + " is not in the CAS paks";
                return nullptr;
            }
            SDL_Log("band: %s: %s is not in the CAS paks", who.c_str(), mesh.c_str());
            continue;
        }
        try {
            const Bytes b = CasArchive::read(disc, *e);
            Part part;
            part.pak = e->pak;
            part.casPart = mi < m.meshParts.size() ? m.meshParts[mi] : 0;
            part.scene = scene::parse(b.data(), b.size(), scene::Kind::Skin);
            if (std::getenv("GD07_SKINLOG"))  // development aid: the CAS skins' mesh records
                for (const scene::Mesh& sm : part.scene.meshes) {
                    std::string mn = qbkey::name(sm.material);
                    SDL_Log("skinlog %s: %s verts %zu tris %zu w10 0x%x w18 0x%x w58 0x%x w68 0x%x w78 0x%x flags 0x%x", mesh.c_str(), mn.c_str(),
                            sm.positions.size(), sm.indices.size() / 3, sm.word10, sm.word18, sm.word58, sm.word68, sm.word78, sm.vertexFlags);
                }
            model->parts.push_back(std::move(part));
            if (e->parent && std::find(texDone.begin(), texDone.end(), e->parent) == texDone.end())
                if (const CasEntry* t = cas.byFull(e->parent)) {
                    texDone.push_back(e->parent);
                    const Bytes tb = CasArchive::read(disc, *t);
                    for (gh3tex::Texture& tx : gh3tex::decodeTexDict(tb.data(), tb.size()))
                        if (tx.supported && !tx.levels.empty()) model->textures.emplace(tx.key, std::move(tx));
                }
        } catch (const std::exception& ex) {
            if (mesh == m.meshes.front()) {
                error = who + ": " + mesh + ": " + ex.what();
                return nullptr;
            }
            SDL_Log("band: %s: %s: %s", who.c_str(), mesh.c_str(), ex.what());
        }
    }
    // The materials' textures their own .tex lacks (the talents' eyes,
    // skin detail and environment maps): global_model_tex.tex, the shared
    // character textures of PAK/global_model_tex [C data: every such key of
    // the talents is there].
    std::vector<uint32_t> want;
    for (const Part& p : model->parts)
        for (const scene::Material& mat : p.scene.materials)
            for (uint32_t t : mat.textures)
                if (!model->textures.count(t) && std::find(want.begin(), want.end(), t) == want.end()) want.push_back(t);
    if (!want.empty())
        if (const auto global = globalModelTextures(disc))
            for (uint32_t t : want)
                if (auto it = global->find(t); it != global->end()) model->textures.emplace(t, it->second);
    applyBoneTweaks(disc, cas, lib, *model, who);
    applyPolyRemoval(*model, who);
    applyCasMaterials(disc, cas, *model, who);
    for (const std::string& path : m.animPaks) {
        if (!disc.exists(path)) {
            SDL_Log("band: %s: %s is not on the disc", who.c_str(), path.c_str());
            continue;
        }
        try {
            for (auto& [k, c] : readClips(*Pak::shared(disc, path))) model->clips.emplace(k, c);
        } catch (const std::exception& ex) {
            SDL_Log("band: %s: %s: %s", who.c_str(), path.c_str(), ex.what());
        }
    }
    for (const auto& [k, c] : lib.permClips()) model->clips.emplace(k, c);
    model->tempoMarkers = tempoMarkers(disc);
    return model;
}

std::unique_ptr<Model> loadModelUncached(const Disc& disc, const Globals& g, Library& lib, const Member& m, const std::string& song,
                                         std::string& error);
}

Bytes casFile(const Disc& disc, uint32_t key) {
    const CasArchive& cas = CasArchive::shared(disc);
    const CasEntry* e = cas.byFull(key);
    return e ? CasArchive::read(disc, *e) : Bytes{};
}

namespace {
// The models loaded before (the 8 last: character select scrolls back and
// forth, a song loads the menu's guitarist again), most recent first.
// Each part loaded took about 0.2 s (owner 1.7: character select's stutters).
struct Cached {
    const Disc* disc;
    uint32_t body, instrument, skeleton;
    int outfit, style;
    std::string song;
    std::shared_ptr<const Model> model;
    std::vector<std::string> meshes, animPaks;  // gh4
    std::string look;  // gh4: its appearance (texture swaps, material colours)
};
std::string lookOf(const Member& m) {
    if (!m.gh4 || !m.profile) return {};
    const qb::Value* app = m.profile->find(K("appearance"));
    return app ? qbText(*app, -8) : std::string();
}
std::mutex cacheMutex;
std::list<Cached> modelCache;
bool sameModel(const Cached& c, const Disc& disc, const Member& m, const std::string& song) {
    return c.disc == &disc && c.body == m.body && c.instrument == m.instrument && c.skeleton == m.skeleton && c.outfit == m.outfit &&
           c.style == m.style && c.song == song && c.meshes == m.meshes && c.animPaks == m.animPaks && c.look == lookOf(m);
}
}  // namespace

std::unique_ptr<Model> cachedModel(const Disc& disc, const Member& m, const std::string& song) {
    std::lock_guard<std::mutex> lock(cacheMutex);
    for (auto it = modelCache.begin(); it != modelCache.end(); ++it)
        if (sameModel(*it, disc, m, song)) {
            modelCache.splice(modelCache.begin(), modelCache, it);
            auto copy = std::make_unique<Model>(*modelCache.front().model);
            copy->member = m;
            return copy;
        }
    return nullptr;
}

// A copy of a model loaded before, else loaded (and kept).
std::unique_ptr<Model> loadModel(const Disc& disc, const Globals& g, Library& lib, const Member& m, const std::string& song,
                                 std::string& error) {
    if (auto copy = cachedModel(disc, m, song)) return copy;
    auto model = loadModelUncached(disc, g, lib, m, song, error);
    if (!model) return model;
    std::lock_guard<std::mutex> lock(cacheMutex);
    for (const Cached& c : modelCache)
        if (sameModel(c, disc, m, song)) return model;  // another thread loaded it meanwhile
    modelCache.push_front(Cached{&disc, m.body, m.instrument, m.skeleton, m.outfit, m.style, song, std::make_shared<const Model>(*model), m.meshes,
                                 m.animPaks, lookOf(m)});
    if (modelCache.size() > 8) modelCache.pop_back();
    return model;
}

namespace {
std::unique_ptr<Model> loadModelUncached(const Disc& disc, const Globals& g, Library& lib, const Member& m, const std::string& song,
                                         std::string& error) {
    if (m.gh4) return loadModelGh4(disc, lib, m, error);
    (void)g;
    auto model = std::make_unique<Model>();
    model->member = m;
    model->skeleton = lib.skeleton(m.skeleton);
    const std::string who = m.profileName.empty() ? std::string(roleName(m.role)) : m.profileName;
    if (!model->skeleton) {
        error = who + ": no skeleton " + qbkey::names().get(m.skeleton);
        return nullptr;
    }
    auto loadPak = [&](const std::string& path, bool skins, bool clips) -> bool {
        if (!disc.exists(path)) {
            error = who + ": " + path + " is not on the disc";
            return false;
        }
        try {
            const auto pakShared = Pak::shared(disc, path);
            const Pak& pak = *pakShared;
            for (const PakEntry& e : pak.entries()) {
                auto [p, size] = pak.data(e);
                if (skins && e.type == K(".skin")) {
                    Part part;
                    part.pak = path;
                    part.scene = scene::parse(p, size, scene::Kind::Skin);
                    if (std::getenv("GD07_SKINLOG"))  // development aid: the CAS skins' mesh records
                        for (const scene::Mesh& m : part.scene.meshes) {
                            std::string mn = "?";
                            for (const scene::Material& mm : part.scene.materials)
                                if (mm.key == m.material) mn = qbkey::name(mm.key);
                            SDL_Log("skinlog %s: %s verts %zu w10 0x%x w18 0x%x w58 0x%x w68 0x%x w78 0x%x flags 0x%x", path.c_str(), mn.c_str(), m.positions.size(),
                                    m.word10, m.word18, m.word58, m.word68, m.word78, m.vertexFlags);
                        }
                    model->parts.push_back(std::move(part));
                } else if (skins && e.type == K(".tex")) {
                    for (gh3tex::Texture& t : gh3tex::decodeTexDict(p, size))
                        if (t.supported && !t.levels.empty()) model->textures.emplace(t.key, std::move(t));
                }
            }
            if (clips)
                for (auto& [k, c] : readClips(pak)) model->clips.emplace(k, c);
        } catch (const std::exception& ex) {
            error = who + ": " + path + ": " + ex.what();
            return false;
        }
        return true;
    };
    // No body: an instrument alone (the store's display guitar,
    // store_do_guitar_load) [C script].
    if (m.body || !m.instrument) {
        const qb::Struct* body = bodyDesc(g, m.body);
        if (!body) {
            error = who + ": no musician_body " + qbkey::names().get(m.body);
            return nullptr;
        }
        if (!loadPak(pakPath(strOf(body->find(K("pak")))), true, true)) return nullptr;
        if (model->parts.empty()) {
            error = who + ": the body pak has no skin";
            return nullptr;
        }
        if (const std::string anims = strOf(body->find(K("anims_pak"))); !anims.empty() && !loadPak(pakPath(anims), false, true))
            return nullptr;
    }
    if (m.instrument) {
        const qb::Struct* inst = instrumentDesc(g, m.instrument);
        if (!inst) {
            error = who + ": no musician_instrument " + qbkey::names().get(m.instrument);
            return nullptr;
        }
        if (!loadPak(pakPath(strOf(inst->find(K("pak")))), true, false)) return nullptr;
    }
    for (const auto& [k, c] : lib.permClips()) model->clips.emplace(k, c);
    for (const auto& [k, c] : lib.songClips(disc, song)) model->clips.emplace(k, c);
    return model;
}
}  // namespace

}  // namespace band
