// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "data/band.h"

#include <SDL3/SDL_stdinc.h>

#include <list>
#include <mutex>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <exception>
#include <stdexcept>

#include "data/disc.h"
#include "data/pak.h"
#include "data/qbkey.h"
#include "script/globals.h"

namespace band {
namespace {

constexpr uint32_t K(const char* s) { return qbkey::key(s); }

uint32_t keyOf(const qb::Value* v) {
    return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0;
}

std::string strOf(const qb::Value* v) {
    return v && (v->type == qb::Type::String || v->type == qb::Type::WString) ? v->str : std::string();
}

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
    m.extra = profileField(profile, "musician_extra_instrument");
    m.extra2 = profileField(profile, "musician_extra_instrument2");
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

bool atomicOf(uint32_t partName, Atomic& out) {
    if (partName == K("musician_body")) out = Atomic::Body;
    else if (partName == K("musician_instrument")) out = Atomic::Instrument;
    else if (partName == K("musician_extra_instrument")) out = Atomic::Extra;
    else if (partName == K("musician_extra_instrument2")) out = Atomic::Extra2;
    else return false;
    return true;
}

const qb::Struct* bodyDesc(const Globals& g, uint32_t id) { return findDesc(g, K("musician_body"), id); }
const qb::Struct* instrumentDesc(const Globals& g, uint32_t id) { return findDesc(g, K("musician_instrument"), id); }

// create_guitarist_profile's body name: 'Guitarist_%n_Outfit%o_Style%s' with
// %n the profile's `highway` when it has one (the Joe Perry variants:
// 'JoeP'), else its name [C script create_guitarist_profile; stage.md 1.5].
static std::string bodyBase(const qb::Struct* profile) {
    if (const qb::Value* h = profile->find(K("highway")); h && h->type == qb::Type::String && !h->str.empty()) return h->str;
    return strOf(profile->find(K("name")));
}

std::vector<Member> chooseBand(const Globals& g, const std::string& zone, uint32_t songKey) {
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
        if (mode == K("p2_career") || mode == K("p2_coop") || mode == K("p2_quickplay"))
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
            std::snprintf(body, sizeof body, "Guitarist_%s_Outfit%d_Style%d", bodyBase(gp).c_str(), m.outfit, m.style);
            if (bodyDesc(g, qbkey::key(body))) m.body = qbkey::key(body);
            if (const uint32_t inst = ps ? keyOf(ps->find(K("instrument_id"))) : 0; inst && instrumentDesc(g, inst)) m.instrument = inst;
            if (intOf(g.find(K("cheat_airguitar")), 0) == 1) m.instrument = 0;
            // create_band_member: outfit 2 uses skeleton2 [C script].
            if (m.outfit == 2)
                if (const uint32_t s2 = keyOf(gp->find(K("skeleton2")))) m.skeleton = s2;
            out.push_back(m);
        }
    };
    // The song's band (create_band / create_guitarist_profile): the song struct's
    // `band` field names a band struct whose slots name the member profiles,
    // else $default_band (stage.md 1.4) [C scripts create_band,
    // create_guitarist_profile; data gh3_songlist_props.<song>.band].
    const qb::Struct* songSt = nullptr;
    if (const qb::Struct* props = globalStruct(g, K("gh3_songlist_props")))
        if (const qb::Value* s = g.field(*props, songKey); s && s->type == qb::Type::Struct && s->st) songSt = s->st.get();
    const uint32_t bandKey = songSt ? keyOf(songSt->find(K("band"))) : 0;
    // default_band / dmc_band keep the player's own guitarist (stage.md 1.4);
    // dmc_band's own slots (Singer_DMC) still apply.
    const bool defaultBand = !bandKey || bandKey == K("default_band") || bandKey == K("dmc_band");
    const qb::Struct* bandSt = globalStruct(g, bandKey ? bandKey : K("default_band"));
    if (!bandSt) bandSt = globalStruct(g, K("default_band"));
    // A non-default band without allow_player_selected_guitarist forces its own
    // guitarist (create_guitarist_profile: override_player_selected_guitarist).
    const bool overrideGuitarist = !defaultBand && bandSt && !bandSt->find(K("allow_player_selected_guitarist")) &&
                                   !SDL_getenv("GD06_BAND_PLAYER_GUITARIST_LEGACY");
    // A band-struct field's profile name ('JoeP', 'aero_drummer', ...): a
    // string, or a key resolved through the name table.
    auto bandName = [&](const char* field) -> std::string {
        if (!bandSt) return "";
        const qb::Value* v = bandSt->find(K(field));
        if (!v) return "";
        std::string s = strOf(v);
        if (s.empty())
            if (const uint32_t k = keyOf(v)) s = qbkey::names().get(k);
        return s;
    };
    // A band-struct instrument override (<slot>_instrument) when it is a real musician_instrument.
    auto bandInstrument = [&](const char* field) -> uint32_t {
        const uint32_t id = bandSt ? keyOf(bandSt->find(K(field))) : 0;
        return id && instrumentDesc(g, id) ? id : 0;
    };
    // The Aerosmith members' body in the venue loaded (create_bassist:
    // Aero_Bassist / Aero_Guitar -> Guitarist_TomH / _BradW_Outfit1_Style2-6;
    // create_vocalist: Aero_Singer -> Aero_Singer_<venue>; create_drummer:
    // Aero_Drummer -> Aero_Drummer_<venue>; any other zone: the profile's body)
    // [stage.md 1.6; C scripts create_bassist, create_vocalist, create_drummer].
    const std::string zl = lower(zone);
    const int venueStyle = zl == "z_nipmuc" ? 2 : zl == "z_maxskc" ? 3 : zl == "z_fenway" ? 4 : zl == "z_nine_lives" ? 5 : zl == "z_jpplay" ? 6 : 0;
    auto venueBody = [&](Member& m) {
        if (!venueStyle) return;
        static const char* const kVenue[7] = {"", "", "Nipmuc", "MaxKC", "Orpheum", "Nine_Lives", "JPPlay"};
        char b[160] = {0};
        if (m.body == K("Aero_Bassist")) std::snprintf(b, sizeof b, "Guitarist_TomH_Outfit1_Style%d", venueStyle);
        else if (m.body == K("Aero_Guitar")) std::snprintf(b, sizeof b, "Guitarist_BradW_Outfit1_Style%d", venueStyle);
        else if (m.body == K("Aero_Singer")) std::snprintf(b, sizeof b, "Aero_Singer_%s", kVenue[venueStyle]);
        else if (m.body == K("Aero_Drummer")) std::snprintf(b, sizeof b, "Aero_Drummer_%s", kVenue[venueStyle]);
        if (b[0] && bodyDesc(g, qbkey::key(b))) m.body = qbkey::key(b);
    };
    // The drummer: the band's Drummer profile (default 'drummer'), also with two players.
    auto drummer = [&] {
        std::string dn = bandName("Drummer");
        if (dn.empty()) dn = "drummer";
        if (const qb::Struct* p = findProfile(g, dn)) {
            Member m = makeMember(g, Role::Drummer, K("drummer"), p);
            venueBody(m);
            out.push_back(m);
        }
    };

    if (two && zone != "z_credits") {
        // get_start_node_id with two players: the lead's member at
        // guitarist_player<its player>, the other's at the other one [C script].
        guitarist(globalStruct(g, K(p2Lead ? "player2_status" : "player1_status")), Role::Guitarist, K("guitarist"));
        if (!out.empty()) out.back().waypoint = p2Lead ? "guitarist_player2" : "guitarist_player1";
        const size_t before = out.size();
        guitarist(globalStruct(g, K(p2Lead ? "player1_status" : "player2_status")), Role::Bassist, K("bassist"));
        if (out.size() > before) out.back().waypoint = p2Lead ? "guitarist_player1" : "guitarist_player2";
        drummer();
        return out;
    }

    if (overrideGuitarist) {
        // The forced guitarist (Joe Perry): band.Guitarist's profile, Joe's
        // per-venue outfit / style and the band's guitarist_instrument
        // [stage.md 1.5, 1.6; C create_guitarist_profile].
        if (const qb::Struct* gp = findProfile(g, bandName("Guitarist"))) {
            Member m = makeMember(g, Role::Guitarist, K("guitarist"), gp);
            const std::string name = lower(m.profileName);
            m.outfit = 1, m.style = 1;
            if (name == "joepshakinmycage") m.outfit = 2, m.style = 1;
            else if ((name == "joep" || name == "joepragdoll" || name == "joepsweetemotion") && venueStyle) m.style = venueStyle;
            char body[160];
            std::snprintf(body, sizeof body, "Guitarist_%s_Outfit%d_Style%d", bodyBase(gp).c_str(), m.outfit, m.style);
            if (bodyDesc(g, qbkey::key(body))) m.body = qbkey::key(body);
            if (const uint32_t inst = bandInstrument("guitarist_instrument")) m.instrument = inst;
            if (m.outfit == 2)
                if (const uint32_t s2 = keyOf(gp->find(K("skeleton2")))) m.skeleton = s2;
            out.push_back(m);
        }
    } else {
        guitarist(globalStruct(g, K("player1_status")), Role::Guitarist, K("guitarist"));
    }
    if (zone == "z_credits") return out;

    drummer();

    // The bassist: the band's Bassist profile, none when the band has none
    // (aerosmith_band_walkthiswayDMC). Instrument: bassist_instrument
    // (random_tom_guitar: TomH_Guitars[the script's draw], see
    // port_tom_guitar_index), else current_bass_model, else the profile's
    // [stage.md 1.5 step 3; C create_bassist].
    if (const std::string bn = bandName("Bassist"); !bn.empty())
        if (const qb::Struct* p = findProfile(g, bn)) {
            Member m = makeMember(g, Role::Bassist, K("bassist"), p);
            const bool aeroBassist = m.body == K("Aero_Bassist");
            venueBody(m);
            const uint32_t alt = bandSt ? keyOf(bandSt->find(K("bassist_instrument"))) : 0;
            if (alt == K("random_tom_guitar")) {
                // The draw is the script generator's (start_gem_scroller's native
                // makes it as create_bassist would); without one (the tests) the profile's guitar.
                const qb::Array* tg = globalArray(g, K("TomH_Guitars"));
                const qb::Value* idx = g.find(K("port_tom_guitar_index"));
                if (aeroBassist && tg && idx && !tg->values.empty()) {
                    const int i = std::clamp(intOf(idx, 0), 0, int(tg->values.size()) - 1);
                    if (const uint32_t id = keyOf(&tg->values[size_t(i)]); id && instrumentDesc(g, id)) m.instrument = id;
                }
            } else if (const uint32_t inst = bandInstrument("bassist_instrument")) {
                m.instrument = inst;
            } else if (const uint32_t cb = keyOf(g.find(K("current_bass_model"))); cb && cb != K("none")) {
                m.instrument = cb;
            }
            out.push_back(m);
        }

    // The vocalist: song_struct.singer: none -> no vocalist (and no second);
    // female -> band.vocalist_female; else band.vocalist_male (fallback
    // 'singer' / 'singer_female') [stage.md 1.5 step 4; C create_band].
    const uint32_t singer = songSt ? keyOf(songSt->find(K("singer"))) : 0;
    if (singer != K("none")) {
        const bool female = singer == K("female");
        std::string sn = bandName(female ? "vocalist_female" : "vocalist_male");
        if (sn.empty()) sn = female ? "singer_female" : "singer";
        if (const qb::Struct* p = findProfile(g, sn)) {
            Member m = makeMember(g, Role::Vocalist, K("vocalist"), p);
            venueBody(m);
            out.push_back(m);
        }
    }

    // vocalist2 empties the Rhythm slot and adds a second vocalist; else the
    // band's Rhythm profile, created like a bassist with rhythm_instrument
    // [stage.md 1.5 step 5; C create_band, create_bassist name = Rhythm].
    if (const std::string v2 = bandName("vocalist2"); !v2.empty()) {
        if (singer != K("none"))
            if (const qb::Struct* p = findProfile(g, v2)) {
                Member m = makeMember(g, Role::Vocalist, K("vocalist2"), p);
                venueBody(m);
                m.waypoint = "vocalist2";
                out.push_back(m);
            }
    } else if (const std::string rn = bandName("Rhythm"); !rn.empty()) {
        if (const qb::Struct* p = findProfile(g, rn)) {
            Member m = makeMember(g, Role::Bassist, K("rhythm"), p);
            venueBody(m);
            if (const uint32_t inst = bandInstrument("rhythm_instrument")) m.instrument = inst;
            m.waypoint = "rhythm";
            out.push_back(m);
        }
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
        // The first profile that carries the instrument (its musician_instrument
        // desc_id), on that profile's skeleton: Steven Tyler's microphones are
        // skinned to GH3_Singer_StevenTyler's bones [C data: musician_profiles];
        // else a stand-in profile of the instrument's kind.
        const qb::Struct* owner = nullptr;
        if (const qb::Array* profiles = globalArray(g, K("musician_profiles")))
            for (const qb::Value& pv : profiles->values)
                if (pv.type == qb::Type::Struct && pv.st && profileField(pv.st.get(), "musician_instrument") == id) {
                    owner = pv.st.get();
                    break;
                }
        const qb::Struct* p = owner                                    ? owner
                              : type == K("guitar")                    ? guitarist
                              : type == K("bass")                      ? bassist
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

void Library::load(const Disc& disc) {
    const auto globalPak = Pak::shared(disc, "DATA/COMPRESSED/ZONES/global.pak.xen");
    const Pak& global = *globalPak;
    for (const PakEntry& e : global.entries()) {
        if (e.type != K(".ske")) continue;
        auto [p, size] = global.data(e);
        skeletons_.emplace(e.name, anim::parseSkeleton(p, size));
    }
    perm_ = readClips(*Pak::shared(disc, "DATA/COMPRESSED/PAK/perm_anims.pak.xen"));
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
std::unique_ptr<Model> loadModelUncached(const Disc& disc, const Globals& g, Library& lib, const Member& m, const std::string& song,
                                         std::string& error);
}

namespace {
// The models loaded before (the 8 last: character select scrolls back and
// forth, a song loads the menu's guitarist again), most recent first.
// Each part loaded took about 0.2 s (owner 1.7: character select's stutters).
struct Cached {
    const Disc* disc;
    uint32_t body, instrument, skeleton, extra, extra2;
    int outfit, style;
    std::string song;
    std::shared_ptr<const Model> model;
};
std::mutex cacheMutex;
std::list<Cached> modelCache;
bool sameModel(const Cached& c, const Disc& disc, const Member& m, const std::string& song) {
    return c.disc == &disc && c.body == m.body && c.instrument == m.instrument && c.skeleton == m.skeleton && c.extra == m.extra &&
           c.extra2 == m.extra2 && c.outfit == m.outfit && c.style == m.style && c.song == song;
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
    modelCache.push_front(Cached{&disc, m.body, m.instrument, m.skeleton, m.extra, m.extra2, m.outfit, m.style, song,
                                 std::make_shared<const Model>(*model)});
    if (modelCache.size() > 8) modelCache.pop_back();
    return model;
}

namespace {
std::unique_ptr<Model> loadModelUncached(const Disc& disc, const Globals& g, Library& lib, const Member& m, const std::string& song,
                                         std::string& error) {
    auto model = std::make_unique<Model>();
    model->member = m;
    model->skeleton = lib.skeleton(m.skeleton);
    const std::string who = m.profileName.empty() ? std::string(roleName(m.role)) : m.profileName;
    if (!model->skeleton) {
        error = who + ": no skeleton " + qbkey::names().get(m.skeleton);
        return nullptr;
    }
    // The body pak's skins: the body's mesh, and the extra instruments'
    // meshes (musician_extra_instrument(2) entries name a mesh only, in the
    // body's pak: Joe Perry's paks carry joeperry_airbag.skin, the talkbox
    // tube, and JoeP_2 the back guitars). The ped is built from its
    // profile's parts (create_model_from_appearance over ped_editable_list:
    // musician_body, musician_instrument, musician_extra_instrument,
    // musician_extra_instrument2), so an extra instrument's mesh the
    // profile does not name is not part of the member: only
    // JoePsweetemotion (Sweet Emotion) has the talkbox [C data
    // musician_profiles, musician_extra_instrument, cas_parts.qb].
    // GD06_EXTRA_INSTRUMENT_LEGACY: every skin in the pak, the old way.
    auto meshKey = [](const std::string& mesh) -> uint32_t {
        std::string b = mesh.substr(mesh.find_last_of("\\/") == std::string::npos ? 0 : mesh.find_last_of("\\/") + 1);
        if (const size_t dot = b.find('.'); dot != std::string::npos) b.resize(dot);
        return b.empty() ? 0 : qbkey::key(lower(b));
    };
    auto extraMesh = [&](uint32_t array, uint32_t id) -> uint32_t {
        const qb::Struct* d = findDesc(g, array, id);
        return d ? meshKey(strOf(d->find(K("mesh")))) : 0;
    };
    const uint32_t extraKey = extraMesh(K("musician_extra_instrument"), m.extra);
    const uint32_t extra2Key = extraMesh(K("musician_extra_instrument2"), m.extra2);
    std::vector<uint32_t> otherExtras;  // every extra instrument's mesh
    for (const char* arr : {"musician_extra_instrument", "musician_extra_instrument2"})
        if (const qb::Array* a = globalArray(g, K(arr)))
            for (const qb::Value& e : a->values)
                if (e.type == qb::Type::Struct && e.st)
                    if (const uint32_t k = meshKey(strOf(e.st->find(K("mesh"))))) otherExtras.push_back(k);
    const bool extraLegacy = SDL_getenv("GD06_EXTRA_INSTRUMENT_LEGACY") != nullptr;
    Atomic loadingAtomic = Atomic::Body;
    uint32_t bodyMeshKey = 0;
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
                    part.atomic = loadingAtomic;
                    if (loadingAtomic == Atomic::Body && !extraLegacy && e.name != bodyMeshKey) {
                        if (extraKey && e.name == extraKey) part.atomic = Atomic::Extra;
                        else if (extra2Key && e.name == extra2Key) part.atomic = Atomic::Extra2;
                        else if (std::find(otherExtras.begin(), otherExtras.end(), e.name) != otherExtras.end()) continue;
                    }
                    part.scene = scene::parse(p, size, scene::Kind::Skin);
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
        bodyMeshKey = meshKey(strOf(body->find(K("mesh"))));
        if (!loadPak(pakPath(strOf(body->find(K("pak")))), true, true)) return nullptr;
        if (model->parts.empty()) {
            error = who + ": the body pak has no skin";
            return nullptr;
        }
        const std::string anims = strOf(body->find(K("anims_pak")));
        if (!anims.empty() && !loadPak(pakPath(anims), false, true)) return nullptr;
        // #205: a body whose anims_pak holds none of its anim set's clips stood
        // in the bind pose (a T-pose) until a song clip came. On the disc only
        // Aero_Singer_Walk (Walk This Way (Run-DMC)'s vocalist2: anim_set
        // singer_StevenT_animations, anims_pak Rhythm_anims.pak, no Steven
        // clips; his first clip, walkidle01, at 1599 ms). It takes the anims_pak
        // of the body desc that shares its model pak (Aero_Singer_Nine_Lives:
        // Aero_singer_anims.pak), so its intro and idles play as in every other
        // song [I: disc data; the original's pose here is unverified].
        // GD06_ANIMS_PAK_LEGACY=1: the body's own anims_pak only.
        const qb::Value* setV = m.profile ? g.find(keyOf(m.profile->find(K("anim_set")))) : nullptr;
        if (setV && !SDL_getenv("GD06_ANIMS_PAK_LEGACY")) {
            bool any = false;
            auto scan = [&](const qb::Value& v, auto& self) -> void {
                if (any) return;
                if ((v.type == qb::Type::Key || v.type == qb::Type::KeyPtr) && model->clips.count(v.key)) any = true;
                else if (v.type == qb::Type::Struct && v.st)
                    for (const qb::Item& it : v.st->items) self(it.value, self);
                else if (v.type == qb::Type::Array && v.arr)
                    for (const qb::Value& e : v.arr->values) self(e, self);
            };
            scan(*setV, scan);
            const std::string bodyPak = strOf(body->find(K("pak")));
            if (const qb::Array* a = !any ? globalArray(g, K("musician_body")) : nullptr)
                for (const qb::Value& e : a->values) {
                    if (e.type != qb::Type::Struct || !e.st || e.st.get() == body) continue;
                    const std::string other = strOf(e.st->find(K("anims_pak")));
                    if (other.empty() || other == anims || strOf(e.st->find(K("pak"))) != bodyPak) continue;
                    SDL_Log("band: %s: no %s clip in %s; anims from %s", who.c_str(), qbkey::names().get(keyOf(m.profile->find(K("anim_set")))).c_str(),
                            anims.c_str(), other.c_str());
                    if (!loadPak(pakPath(other), false, true)) return nullptr;
                    break;
                }
        }
    }
    if (m.instrument) {
        const qb::Struct* inst = instrumentDesc(g, m.instrument);
        if (!inst) {
            error = who + ": no musician_instrument " + qbkey::names().get(m.instrument);
            return nullptr;
        }
        loadingAtomic = Atomic::Instrument;
        if (!loadPak(pakPath(strOf(inst->find(K("pak")))), true, false)) return nullptr;
    }
    for (const auto& [k, c] : lib.permClips()) model->clips.emplace(k, c);
    for (const auto& [k, c] : lib.songClips(disc, song)) model->clips.emplace(k, c);
    // The vocalist's per-song animations. gh3_songlist_props.<song>.singer_anim_pak
    // names a per-song pak of the singer's performance clips (the band_playanim /
    // tempo_anim picks of <song>_performance); it exists only for the singer
    // (e.g. Aero_Singer_anims_makeit.pak). GH3's band loader built the clip pool
    // from the body pak, the body's static anims_pak, perm_anims and <song>_song.pak
    // only, so the Aerosmith vocalist's performance events resolved to clips that
    // were not in the pool and fell back to a handful of idles. Load it for the
    // Vocalist and merge it in. GD06_SINGER_ANIM_LEGACY restores the old pool.
    if (m.role == Role::Vocalist && !song.empty() && !SDL_getenv("GD06_SINGER_ANIM_LEGACY")) {
        const qb::Struct* props = globalStruct(g, K("gh3_songlist_props"));
        const qb::Value* sv = props ? g.field(*props, qbkey::key(song)) : nullptr;
        const qb::Struct* songSt = sv && sv->type == qb::Type::Struct && sv->st ? sv->st.get() : nullptr;
        const std::string pakField = songSt ? strOf(songSt->find(K("singer_anim_pak"))) : std::string();
        if (!pakField.empty()) {
            const std::string path = pakPath(pakField);
            if (disc.exists(path)) {
                try {
                    for (const auto& [k, c] : readClips(*Pak::shared(disc, path))) model->clips.emplace(k, c);
                } catch (const std::exception& ex) {
                    // A missing / corrupt singer pak must not blank the band.
                    SDL_Log("band: %s: %s (singer anims skipped)", path.c_str(), ex.what());
                }
            }
        }
    }
    return model;
}
}  // namespace

}  // namespace band
