// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Rock Band's band on stage (GD09-008, wave 02): the venue's four band
// slots filled with the disc's premade characters, each assembled from its
// outfit pieces, and kept moving with the base character's clips.
//
// [C data] what the disc says:
// - the slots: CompositeCharacters player_<guitar|bass|drum|vocals><n> in
//   world/<kind>/gen/<kind>_char.milo (docs/FINDINGS.md "Venues");
// - the characters: config/gen/characters.dtb (prefab (guitar0 ...)
//   (drum0 ...) (vocals0 ...)): gender, and an (outfit ...) naming one
//   piece per category (hair, heads, eyes, torso, legs, feet, ..., guitar,
//   bass, drum, mic) or none;
// - the base character: char/<gender>/gen/<gender>_<guitar|drum|vocals>.milo
//   (a bassist is the guitar one), with the skeleton, drivers and clips;
// - the pieces: char/<gender>/outfits/<category>/gen/<piece>.milo (its
//   geometry in the subdir milo it names, chr::Character::loadOutfit), the
//   instruments in char/instruments/<guitar|bass|mic>/gen/<piece>.milo and
//   the venue's drum kit in char/instruments/drum/gen/<kind>_drums_<piece>.milo.
//
// [I] what the port chooses: which premade character plays in Quickplay
// (one per instrument by the song's name; RB's rule is not read), and
// the animation (the main driver's "stand" group, a new clip as the last
// ends; RB's BandDirector and the per-part clip choice are not read).
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "data/dta.h"
#include "data/game_data.h"
#include "game/band.h"
#include "char/deform.h"
#include "game/song_db.h"
#include "game/world.h"
#include "char/char_objects.h"
#include "char/rb_midi_parser.h"
#include "data/midi.h"
#include "game/chart.h"
#include "script/script.h"
#include "scene/milo.h"
#include "scene/objects.h"
#include "scene/ui_objects.h"

namespace {

bool startsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

// config/macros.dta, system/run/band/band_macros.dta [C data].
constexpr uint32_t kLeftArm = 1, kRightArm = 2;
constexpr uint32_t kGenreRocker = 256, kGenreDramatic = 512, kGenreBanger = 1024, kGenreSpazz = 2048;
constexpr uint32_t kPlayAndAttitudeFlags = 524032;
constexpr uint32_t kValidGuitar = 1048576, kValidBass = 2097152;
constexpr uint32_t kPlayIdleRealtime = 4096, kPlayIdle = 8192, kPlayIdleIntense = 16384, kPlayMellow = 32768, kPlayNormal = 65536,
                   kPlayIntense = 131072, kPlaySolo = 262144;
constexpr uint32_t kPlayModes = 0x7F000;  // RB 0x822E5A68 clears these before set_play
constexpr uint32_t kPlayRealTime = 0x200;

// The (prefab ...) block of characters.dtb: the full one (the file keeps a
// MINIMAL_OUTFITS variant too, a shorter list of one look).
const DataNode* prefabBlock(const DataNode& root) {
    const DataNode* best = nullptr;
    std::function<void(const DataNode&)> walk = [&](const DataNode& n) {
        for (const DataNode& c : n.children) {
            if (c.isList() && !c.children.empty() && c.children[0].isText() && c.children[0].s == "prefab") {
                if (!best || c.children.size() > best->children.size()) best = &c;
            }
        }
    };
    walk(root);
    return best;
}

std::string text(const DataNode* n, size_t i = 1) {
    return n && n->children.size() > i && n->children[i].isText() ? n->children[i].s : std::string();
}

// The premades' file: RB1 keeps (prefab ...) in characters.dtb; RB2's
// characters.dta only #includes prefabs.dta (config/gen/prefabs.dtb, its own
// compiled file on the disc), so the block is read from there [C data].
DataNode prefabRoot(const GameData& data) {
    DataNode root = parseDtb(data.read("config/gen/characters.dtb"));
    if (!prefabBlock(root) && data.exists("config/gen/prefabs.dtb")) root = parseDtb(data.read("config/gen/prefabs.dtb"));
    return root;
}

// A premade's instrument: RB2's (instrument guitar|drum|vocals) field when it
// has one (rb2drum0..17 are guitarists by it), else RB1's name prefix [C data].
bool prefabPlays(const DataNode& c, const std::string& pool) {
    if (const DataNode* i = c.find("instrument")) return text(i) == pool;
    return startsWith(text(&c, 0), pool.c_str());
}

}  // namespace

// The premade each RB member was built from (prefabs.dtb: rb2drum3, guitar6...),
// for the song intro's name card (locale prefab_<name>: "Buzzsaw") [C data:
// worldbase.dta's game enter sets name_<part>.lbl to the character's name].
std::map<const void*, std::string>& rbPrefabOf() {
    static std::map<const void*, std::string> m;
    return m;
}
std::string rbMemberPrefab(const void* member) {
    auto it = rbPrefabOf().find(member);
    return it == rbPrefabOf().end() ? std::string() : it->second;
}

std::vector<std::string> Band::rbPrefabs(const GameData& data, const std::string& instrument) {
    std::vector<std::string> out;
    try {
        static DataNode root;
        static bool loaded = false;
        if (!loaded) root = prefabRoot(data), loaded = true;
        if (const DataNode* p = prefabBlock(root))
            for (size_t i = 1; i < p->children.size(); ++i)
                if (p->children[i].isList() && prefabPlays(p->children[i], instrument)) out.push_back(text(&p->children[i], 0));
    } catch (const std::exception& e) {
        SDL_Log("band: characters.dtb: %s", e.what());
    }
    return out;
}

namespace {
const DataNode* prefabsCached(const GameData& data) {
    static DataNode root;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        try {
            root = prefabRoot(data);
        } catch (const std::exception& e) {
            SDL_Log("band: prefabs: %s", e.what());
        }
    }
    return prefabBlock(root);
}
}  // namespace

bool Band::rbPrefabLook(const GameData& data, const std::string& name, Config::RbLook& out, std::vector<std::pair<std::string, std::pair<int, int>>>* colors) {
    const DataNode* p = prefabsCached(data);
    const DataNode* pre = nullptr;
    for (size_t i = 1; p && i < p->children.size() && !pre; ++i)
        if (p->children[i].isList() && text(&p->children[i], 0) == name) pre = &p->children[i];
    if (!pre) return false;
    out = Config::RbLook();
    if (const std::string g = text(pre->find("gender")); !g.empty()) out.gender = g;
    if (const DataNode* n = pre->find("skin_color_index"); n && n->children.size() > 1) out.skin = n->intAt(1);
    const std::string a = text(pre->find("attitude"));
    out.attitude = a == "kGenreDramatic" ? kGenreDramatic : a == "kGenreBanger" ? kGenreBanger : a == "kGenreSpazz" ? kGenreSpazz : kGenreRocker;
    if (const DataNode* n = pre->find("weight"); n && n->children.size() > 1) out.weight = n->floatAt(1);
    if (const DataNode* n = pre->find("height"); n && n->children.size() > 1) out.height = n->floatAt(1);
    if (const DataNode* o = pre->find("outfit"))
        for (size_t i = 1; i < o->children.size(); ++i) {
            const DataNode& e = o->children[i];
            const std::string cat = text(&e, 0), piece = text(&e, 1);
            if (cat.empty()) continue;
            out.outfit[cat] = piece;
            if (const DataNode* cn = e.find("colors"); colors && cn && cn->children.size() > 2) colors->push_back({cat, {cn->intAt(1), cn->intAt(2)}});
        }
    return true;
}

std::map<int, std::string>& Band::rbChosenPrefab() {
    static std::map<int, std::string> m;
    return m;
}

std::vector<std::string> Band::rbSelectablePrefabs(const GameData& data) {
    std::vector<std::string> out;
    const DataNode* p = prefabsCached(data);
    for (size_t i = 1; p && i < p->children.size(); ++i) {
        const DataNode& c = p->children[i];
        const DataNode* f = c.isList() ? c.find("selectable") : nullptr;
        if (f && text(f) == "TRUE") out.push_back(text(&c, 0));
    }
    return out;
}

std::string Band::rbLobbyPrefab(const GameData& data, const std::string& instrument, int index) {
    if (auto it = rbChosenPrefab().find(index); it != rbChosenPrefab().end() && !it->second.empty()) return it->second;
    const DataNode* p = prefabsCached(data);
    std::vector<std::string> own, all;
    const std::string pool = instrument == "bass" ? "guitar" : instrument;
    for (size_t i = 1; p && i < p->children.size(); ++i) {
        const DataNode& c = p->children[i];
        const DataNode* f = c.isList() ? c.find("selectable") : nullptr;
        if (!f || text(f) != "TRUE") continue;
        std::string n = text(&c, 0);
        all.push_back(n);
        if (startsWith(n, "rb2")) n = n.substr(3);
        if (startsWith(n, pool.c_str())) own.push_back(text(&c, 0));
    }
    const std::vector<std::string>& v = own.empty() ? all : own;
    return v.empty() ? std::string() : v[size_t(std::max(index, 0)) % v.size()];
}

bool Band::assembleRb(const GameData& data, const SongInfo& song) {
    std::map<std::string, const scene::CharacterObj*> slots;
    world_.venue().forEach([&](scene::Object& o) {
        auto* c = o.as<scene::CharacterObj>();
        if (c && !c->own && startsWith(c->name, "player_")) slots.emplace(c->name, c);
    });
    if (slots.empty()) return false;
    DataNode root;
    try {
        root = prefabRoot(data);
    } catch (const std::exception& e) {
        problems_.push_back(std::string("characters.dtb: ") + e.what());
        return true;
    }
    const DataNode* prefabs = prefabBlock(root);
    if (!prefabs) {
        problems_.push_back("characters.dtb: no prefab block");
        return true;
    }
    // The venue's kind (arena_07 -> arena) for the drum kit.
    std::string kind = venueName_;
    if (const size_t u = kind.rfind('_'); u != std::string::npos) kind = kind.substr(0, u);
    uint32_t h = 2166136261u;
    for (char ch : song.id) h = (h ^ uint8_t(ch)) * 16777619u;
    for (const char* inst : {"guitar", "bass", "drum", "vocals"}) {
        const std::string instrument = inst;
        auto it = slots.find("player_" + instrument + "0");
        if (it == slots.end()) {
            problems_.push_back("no slot player_" + instrument + "0 in " + venueName_);
            continue;
        }
        // The premade characters for the instrument (a bassist: a guitarist's look).
        const std::string pool = instrument == "bass" ? "guitar" : instrument;
        std::vector<const DataNode*> cands;
        for (size_t i = 1; i < prefabs->children.size(); ++i) {
            const DataNode& c = prefabs->children[i];
            if (c.isList() && prefabPlays(c, pool)) cands.push_back(&c);
        }
        if (cands.empty()) continue;
        std::string want = config_.rbPrefab.count(instrument) ? config_.rbPrefab.at(instrument) : std::string();
        // Development aid: GD09_PREFAB_<INSTRUMENT>=<premade> (GD09_PREFAB_VOCALS=vocals2) picks the premade.
        std::string envName = "GD09_PREFAB_" + instrument;
        for (char& ch : envName) ch = char(std::toupper(uint8_t(ch)));
        if (const char* e = SDL_getenv(envName.c_str()); e && *e) want = e;
        const DataNode* pre = cands[(h + (instrument == "bass" ? 7u : 0u)) % cands.size()];
        for (const DataNode* c : cands)
            if (!want.empty() && text(c, 0) == want) pre = c;
        // C61: a named premade of another instrument's pool (the lobby's
        // selectable session musicians: rb2drum5 is a guitarist by its
        // (instrument) field) plays this part too.
        if (!want.empty() && text(pre, 0) != want)
            for (size_t i = 1; i < prefabs->children.size(); ++i)
                if (prefabs->children[i].isList() && text(&prefabs->children[i], 0) == want) pre = &prefabs->children[i];
        // C30 (GAP-023): a player's member, without a look or a pick of its
        // own, is a selectable premade (available_prefab: set_char in
        // main.dta / song_select.dta) [C data: prefabs.dta's selectable ten,
        // each named in locale_translationpackage1 (prefab_guitar6 "Maynard
        // Winter"); the original's captures show guitar6 drumming and
        // vocals20 on guitar; I: which one (a per-song pick here, the
        // original's choice not measured)]. Before: guitar11 / drum8, which
        // have no name, and the intro card showed "guitar11".
        const bool player = std::find(config_.rbPlayerParts.begin(), config_.rbPlayerParts.end(), instrument) != config_.rbPlayerParts.end();
        if (player && want.empty() && !config_.rbLooks.count(instrument)) {
            std::vector<const DataNode*> sel;
            for (size_t i = 1; i < prefabs->children.size(); ++i) {
                const DataNode& c = prefabs->children[i];
                if (const DataNode* f = c.isList() ? c.find("selectable") : nullptr; f && text(f) == "TRUE") sel.push_back(&c);
            }
            size_t taken = 0;
            for (const std::string& p : config_.rbPlayerParts) {
                if (p == instrument) break;
                ++taken;
            }
            if (!sel.empty()) pre = sel[(h / 7u + taken) % sel.size()];
        }
        const Config::RbLook* look = config_.rbLooks.count(instrument) ? &config_.rbLooks.at(instrument) : nullptr;
        const std::string gender = look ? look->gender : text(pre->find("gender")).empty() ? "male" : text(pre->find("gender"));
        const std::string baseInst = instrument == "bass" ? "guitar" : instrument;
        std::string base = "char/" + gender + "/gen/" + gender + "_" + baseInst + ".milo_xbox";
        // RB2 names the singer's base <gender>_vocal.milo [C data: char/<gender>/gen].
        if (baseInst == "vocals" && !data.exists(base)) base = "char/" + gender + "/gen/" + gender + "_vocal.milo_xbox";
        std::vector<std::pair<std::string, std::string>> pieces;
        if (look) {
            for (const auto& [cat, name] : look->outfit) pieces.emplace_back(cat, name);
        } else if (const DataNode* o = pre->find("outfit")) {
            for (size_t i = 1; i < o->children.size(); ++i) pieces.emplace_back(text(&o->children[i], 0), text(&o->children[i], 1));
        }
        std::vector<std::string> missing;
        const std::map<std::string, std::string> outfits = rbOutfitMilos(data, gender, instrument, pieces, kind, &missing);
        for (const std::string& path : missing) problems_.push_back(text(pre, 0) + ": no " + path);
        auto m = std::make_unique<Member>();
        m->rbGender = gender;
        m->slot = it->first;
        m->miloPath = base;
        m->object = it->second;
        m->type = "rb_" + instrument;
        for (const auto& [k, path] : outfits) m->pieces.push_back(path);
        try {
            m->character = std::make_unique<chr::Character>(data, base, *clips_, outfits);
        } catch (const std::exception& e) {
            problems_.push_back(m->slot + ": " + e.what());
            continue;
        }
        // Rock Band 2: the main driver's clip set (anim/<part>/base.milo)
        // holds `still` alone; the playing clips (groups stand / sit /
        // closeup / extreme_closeup ...) are in
        // char/<gender>/anim/<guitar|drum|vocal>/tempo/<tempo>_<attitude>.milo,
        // one per song tempo (songs.dta anim_tempo) and character attitude
        // (characters' kGenre*): load_song_clips sets [tempo] from
        // song_mgr anim_tempo and load_clips (native) loads them [C data:
        // the file names and char_objects.dta; the native rule I].
        if (chr::ClipDriver* d = m->character->mainDriver(); d && d->clipSet() && !d->clipSet()->group(instrument == "drum" ? "sit" : "stand")) {
            static const char* kTempo[3] = {"slow", "medium", "fast"};
            std::string att = text(pre->find("attitude"));
            uint32_t lookAtt = look ? look->attitude : 0;
            const char* attName = lookAtt == kGenreDramatic ? "dramatic" : lookAtt == kGenreBanger ? "banger" : lookAtt == kGenreSpazz ? "spazz"
                                : lookAtt == kGenreRocker                                         ? "rocker"
                                : att == "kGenreDramatic"                                          ? "dramatic"
                                : att == "kGenreBanger"                                            ? "banger"
                                : att == "kGenreSpazz"                                             ? "spazz"
                                                                                                    : "rocker";
            const std::string animInst = instrument == "bass" ? "guitar" : instrument == "vocals" ? "vocal" : instrument;
            const std::string rel = "char/" + gender + "/anim/" + animInst + "/tempo/" + kTempo[std::clamp(song.animTempo, 0, 2)] + "_" + attName + ".milo";
            m->rbAtt = attName;
            if (chr::ClipSet* set = clips_->get("", rel)) {
                m->rbBaseSets[d] = d->clipSet();
                d->setClipSet(set);
                // C30: its channels, bone_facing among them (the tempo clips'
                // steps about the stage, CharServoBone's root motion with the
                // set's move_self). GD09_ROOTMOTION_LEGACY=1: not listed (the
                // members rooted to their spot, as before).
                static const bool rootLegacy = SDL_getenv("GD09_ROOTMOTION_LEGACY") != nullptr;
                if (!rbLegacy() && !rootLegacy) m->character->addSetChannels(d, set);
                if (log) SDL_Log("band: %s main.drv clips <- %s", it->first.c_str(), rel.c_str());
            } else {
                problems_.push_back(it->first + ": no clips " + rel);
            }
            // C30: the drummer's main_add.drv set drum_play is the same kind
            // of proxy (its CharClipSet record names anim/drum_play/base.milo,
            // which holds no sit group); its playing clips are in
            // char/<gender>/anim/drum_play/tempo/<tempo>_<attitude>.milo, the
            // same rule as main.drv [C data: the file names on the disc; I: the
            // rule]. Without them the drummer's body never left `still` in the
            // play modes (rbChangeGroup picks main_add.drv in mellow .. solo):
            // "main_add.drv: no group 'sit'" every frame.
            if (instrument == "drum")
                if (chr::ClipDriver* add = m->character->driver("main_add.drv"); add && add->clipSet() && !add->clipSet()->group("sit")) {
                    const std::string addRel = "char/" + gender + "/anim/drum_play/tempo/" + kTempo[std::clamp(song.animTempo, 0, 2)] + "_" + attName + ".milo";
                    if (chr::ClipSet* set = clips_->get("", addRel)) {
                        m->rbBaseSets[add] = add->clipSet();
                        add->setClipSet(set);
                        m->character->addSetChannels(add, set);
                        if (log) SDL_Log("band: %s main_add.drv clips <- %s", it->first.c_str(), addRel.c_str());
                    } else {
                        problems_.push_back(it->first + ": no clips " + addRel);
                    }
                }
        }
        rbSkin(data, *m->character, pre, look ? look->skin : -1);
        {
            std::vector<RbPieceColors> cols;
            if (const DataNode* o = look ? nullptr : pre->find("outfit"))
                for (size_t i = 1; i < o->children.size(); ++i) {
                    const DataNode& e = o->children[i];
                    RbPieceColors pc;
                    pc.cat = text(&e, 0);
                    if (const DataNode* cn = e.find("colors"); cn && cn->children.size() > 2) pc.primary = cn->intAt(1), pc.secondary = cn->intAt(2);
                    cols.push_back(pc);
                }
            rbOutfitColors(data, *m->character, cols);
        }
        if (look) rbPatches(data, *m->character, look->patches);
        {
            // The body's height and weight (char/deform.h, GD09-084): the
            // player's character's, else the premade's (characters.dtb) [C data].
            auto f = [&](const char* k) {
                const DataNode* n = pre->find(k);
                return n && n->children.size() > 1 ? n->floatAt(1) : 0.5f;
            };
            float dw = look ? look->weight : f("weight"), dh = look ? look->height : f("height");
            // C44 development aid: GD09_DEFORM_FORCE=<weight>,<height> (0..1) for every member.
            if (const char* df = SDL_getenv("GD09_DEFORM_FORCE")) std::sscanf(df, "%f,%f", &dw, &dh);
            if (log || SDL_getenv("GD09_STRETCH_LOG")) SDL_Log("band: %s deform weight %.2f height %.2f", it->first.c_str(), double(dw), double(dh));
            chr::applyDeform(*m->character, dw, dh);
            // C47 development aid: GD09_DEFORMLOG=1 lists the CharIKScales.
            if (SDL_getenv("GD09_DEFORMLOG"))
                m->character->forEachObject([&](scene::Object& o) {
                    if (const auto* k = o.as<scene::CharIKScale>()) {
                        std::string b;
                        for (const std::string& n : k->bones) b += " " + n;
                        SDL_Log("ikscale %s: %s dest %s scale %.3f bones%s flag %d %.3f %.3f", it->first.c_str(), o.name.c_str(), k->dest.c_str(),
                                double(k->scale), b.c_str(), int(k->flag), double(k->f0), double(k->f1));
                    }
                });
        }
        m->character->setXfm(slotXfm(*m));
        if (!it->second->rnd.environment.empty() && it->second->dir)
            m->character->slotEnviron = it->second->dir->resolve<scene::Environ>(it->second->rnd.environment);
        if (log) {
            SDL_Log("band: %s <- %s (%s, %d pieces)", m->slot.c_str(), look ? "the player's own character" : text(pre, 0).c_str(), base.c_str(), int(outfits.size()));
            std::string order;
            for (const std::string& n : m->character->rig().order()) {
                char w[32];
                SDL_snprintf(w, sizeof w, "=%.2f", m->character->rig().weightOf(n));
                order += " " + n + w;
            }
            SDL_Log("band:   rig order:%s", order.c_str());
            chr::Skeleton& sk = m->character->skeleton();
            for (const char* b : {"bone_R-hand.mesh", "bone_L-hand.mesh", "bone_pick.mesh", "bone_pick_strum.mesh", "bone_tip.mesh", "bone_mic.mesh", "bone_L-tip.mesh"}) {
                std::string chain;
                for (int i = sk.find(b), n = 0; i >= 0 && n < 8; i = sk.parent(i), ++n) {
                    char e[96];
                    SDL_snprintf(e, sizeof e, " <- %s(%.1f)", sk.name(i).c_str(), std::sqrt(sk.bind(i).pos[0] * sk.bind(i).pos[0] + sk.bind(i).pos[1] * sk.bind(i).pos[1] + sk.bind(i).pos[2] * sk.bind(i).pos[2]));
                    chain += e;
                }
                if (!chain.empty()) SDL_Log("band:   %s", chain.c_str());
            }
            for (const std::string& b : m->character->unresolvedBones()) SDL_Log("band:   unresolved bone %s", b.c_str());
        }
        rbPrefabUsed_[instrument] = text(pre, 0);
        // The play flags' constant part: the type's clip_flags (char_objects.dta
        // CompositeCharacter guitar: kValidGuitar, as a bassist kValidBass;
        // drum / vocal 0) and the character's attitude (characters.dtb
        // (attitude kGenre*)).
        {
            uint32_t att = kGenreRocker;
            const std::string a = text(pre->find("attitude"));
            if (a == "kGenreDramatic") att = kGenreDramatic;
            else if (a == "kGenreBanger") att = kGenreBanger;
            else if (a == "kGenreSpazz") att = kGenreSpazz;
            if (look && look->attitude) att = look->attitude;  // the player's character's own
            m->rbFlags = att | (instrument == "guitar" ? kValidGuitar : instrument == "bass" ? kValidBass : 0u);
        }
        rbPrefabOf()[m.get()] = text(pre, 0);
        members_.push_back(std::move(m));
    }
    world_.band = this;
    chr::Rig::legacySetters = rbLegacy();
    chr::Character::ignoreDrawOnly = rbLegacy();
    if (const char* c = SDL_getenv("GD09_BANDCHECK"); c && *c && *c != '0') rbCheck_ = std::make_shared<RbCheck>();
    return true;
}

std::map<std::string, std::string> Band::rbOutfitMilos(const GameData& data, const std::string& gender, const std::string& instrument,
                                                     const std::vector<std::pair<std::string, std::string>>& pieces, const std::string& kind,
                                                     std::vector<std::string>* missing) {
    std::map<std::string, std::string> outfits;
    int order = 0;
    auto add = [&](const std::string& path) {
        if (data.exists(path)) {
            char key[16];
            SDL_snprintf(key, sizeof key, "+%02d", order++);
            outfits[key] = path;
        } else if (missing) {
            missing->push_back(path);
        }
    };
    for (const auto& [cat, name] : pieces) {
        if (cat.empty() || name.empty() || name == "none") continue;
        if (cat == "guitar" || cat == "bass" || cat == "mic" || cat == "drum") {
            // The member's own instrument only (a guitarist's bass stays in the closet).
            const bool mine = (cat == "guitar" && instrument == "guitar") || (cat == "bass" && instrument == "bass") ||
                              (cat == "mic" && instrument == "vocals") || (cat == "drum" && instrument == "drum");
            if (!mine) continue;
            // RB2's kits: char/instruments/drum/gen/<piece>_<venue kind>.milo [C data].
            if (cat == "drum") {
                const std::string rb1 = "char/instruments/drum/gen/" + kind + "_drums_" + name + ".milo_xbox";
                std::string rb2 = "char/instruments/drum/gen/" + name + "_" + kind + ".milo_xbox";
                // The music-video venues (kind "video") have no kits of their
                // own (the disc's kits: _arena, _big_club, _small_club,
                // _theater only) [C data], yet the original's video_03 drum
                // shots show the kit: a club's [I: which kind not known; the
                // four differ only in their resource milo's name] (C25).
                if (!data.exists(rb1) && !data.exists(rb2))
                    if (const std::string club = "char/instruments/drum/gen/" + name + "_small_club.milo_xbox"; data.exists(club)) rb2 = club;
                add(data.exists(rb1) ? rb1 : rb2);
            }
            else add("char/instruments/" + cat + "/gen/" + name + ".milo_xbox");
            continue;
        }
        add("char/" + gender + "/outfits/" + cat + "/gen/" + name + ".milo_xbox");
    }
    // C47 development aid: GD09_OUTFITLOG=1 lists the pieces and the milos.
    if (SDL_getenv("GD09_OUTFITLOG")) {
        std::string s;
        for (const auto& [cat, name] : pieces) s += " " + cat + "=" + name;
        SDL_Log("outfits %s %s:%s", gender.c_str(), instrument.c_str(), s.c_str());
        for (const auto& [k, p] : outfits) SDL_Log("outfits   %s", p.c_str());
    }
    return outfits;
}

// The skin (GD09-022 / GD09-084, DECISIONS D84), as CompositeCharacter's
// sync after its outfits load (RB 0x822E94B8) [C]:
// - every "skin.mat" of the character (the skin proxies' base: the skin
//   texture tinted) takes the skin palette's colour at skin_color_index
//   (set_skin_color RB 0x822E5110: the mat's colour, rgb), and every skin
//   proxy (an RndDir of type skin_proxy, world_objects.dta) its
//   tattoo_overlay_color, skin_tattoo_overlay.pal's colour at the same
//   index (when the palettes are the same size), on its
//   tattoo_overlay_mat(2, 3) [C data: skin_proxy's set_color];
// - make-up: in head_skin_proxy, makeup_eyes.mask and makeup_eyes_overlay.mask
//   draw the character's makeup_eyes.tex (the eyes outfit's) through
//   makeup_eyes.mat / makeup_eyes_overlay.mat, makeup_lips.mask the
//   lips'; a mask shows only while its texture and material exist [C]
//   (RB looks for makeup_lips_overlay.mask; the data's is named
//   makeup_lips_ovelay.mask, so that one stays as loaded [C data]);
// - render/char_skin.h renders the TexRenderers (head_skin.rndtex,
//   torso_skin.rndtex) from their proxies into the heads' and torsos'
//   placeholder textures.
// A torso proxy's ObjectDir subdir (outfits/torso/naked/
// torso_skin_subdir.milo: the base skin texture) is loaded and linked
// (RB 0x823C2C10 names <gender>/outfits/torso/naked/torso_skin_subdir.milo).
// Other placeholder textures nothing renders (the legs' naked parts) keep
// wave 05's stand-in: the skin colour, nothing for an overlay, a dark cloth
// else [I].
void Band::rbSkin(const GameData& data, chr::Character& c, const DataNode* prefab, int skinIndex) {
    static std::vector<std::array<float, 4>> skin, tattoo;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        try {
            auto milo = scene::loadMilo(data, "char/gen/skin.milo_xbox");
            if (auto* pal = milo->root().find<scene::ColorPalette>("skin.pal")) skin = pal->colors;
            if (auto* pal = milo->root().find<scene::ColorPalette>("skin_tattoo_overlay.pal")) tattoo = pal->colors;
        } catch (const std::exception& e) {
            SDL_Log("band: skin.milo: %s", e.what());
        }
    }
    int idx = 0;
    if (const DataNode* n = prefab ? prefab->find("skin_color_index") : nullptr; n && n->children.size() > 1) idx = n->intAt(1);
    if (skinIndex >= 0) idx = skinIndex;
    // RB 0x822E5110: the index clamped to the palette (out of range: 0).
    if (idx < 0 || size_t(idx) >= skin.size()) idx = 0;
    // The tone tints the skin proxies' skin.mat over the head / torso
    // diffuse bitmaps, which carry the base skin colour themselves: skin.pal[0]
    // is 1 1 1 (the bitmap as painted), [1..6] darken it (0.88 .. 0.33) [C
    // data: the proxies' renders, head_head6 at index 0 = its bitmap, head_head1
    // at index 4 = bitmap x 0.675 0.467 0.376 + the overlay pass]. The world's
    // head_naked / torso_naked.mat (colour 1) sample those renders.
    std::array<float, 4> tone{0.8f, 0.62f, 0.5f, 1};
    if (size_t(idx) < skin.size()) tone = skin[size_t(idx)];
    std::array<float, 4> overlay{1, 1, 1, 1};
    if (tattoo.size() == skin.size() && size_t(idx) < tattoo.size()) overlay = tattoo[size_t(idx)];

    // C44: the character's own ObjectDir subdirs (female_guitar.milo:
    // outfits/static_skin_textures.milo, the male's
    // outfits/static_naked_textures.milo: legs_naked_diffuse / _norm /
    // _spec.tex and torso_naked_norm / _spec.tex, which legs_skin.mat and
    // torso_naked.mat name) are linked into its directory, so the bare
    // legs draw their skin texture and the skin its normal and specular
    // maps [C data: the subdir names and the textures in those milos].
    // Before: "not found", the legs a flat skin colour, the skin unshaded.
    // GD09_SKINSUBDIR_LEGACY=1: not linked.
    static const bool subdirLegacy = SDL_getenv("GD09_SKINSUBDIR_LEGACY") != nullptr;
    if (!subdirLegacy)
        for (const std::string& sub : c.own().objectDir.subdirs) {
            if (sub.empty()) continue;
            const std::string p = scene::findMiloRelative(data, c.path(), sub);
            const scene::Directory* d = c.linkMilo(data, const_cast<scene::Directory&>(c.dir()), p);
            if (SDL_getenv("GD09_SKINLOG")) SDL_Log("skin %s: subdir %s -> %s (%s)", c.name().c_str(), sub.c_str(), p.c_str(), d ? "linked" : "missing");
        }
    // The TexRenderers' proxies and outputs.
    std::set<const scene::Directory*> proxies;
    std::set<const scene::Tex*> rendered;
    std::vector<std::pair<const scene::DirObj*, const scene::Directory*>> skinProxies;
    c.forEachObject([&](scene::Object& o) {
        const auto* t = o.as<scene::TexRenderer>();
        if (!t || !o.dir) return;
        if (const scene::Tex* out = o.dir->resolve<scene::Tex>(t->outputTexture)) rendered.insert(out);
        if (o.as<scene::PatchRenderer>() || t->drawName.empty()) return;
        const scene::Directory* proxy = c.proxyDir(t->drawName);
        if (!proxy) return;
        proxies.insert(proxy);
        const auto* own = o.dir->resolve<scene::DirObj>(t->drawName);
        if (own && own->header.type == "skin_proxy") skinProxies.emplace_back(own, proxy);
        // Its ObjectDir subdirs (torso_skin_subdir.milo), relative to the
        // character's milo.
        if (own)
            for (const std::string& sub : own->objectDir.subdirs)
                if (!sub.empty()) c.linkMilo(data, const_cast<scene::Directory&>(*proxy), scene::findMiloRelative(data, c.path(), sub));
    });
    auto prop = [](const scene::ObjectHeader& h, const std::string& key) -> std::string {
        if (!h.hasProps) return {};
        for (const auto& kv : h.props.children)
            if (kv.children.size() > 1 && kv.children[0].str == key) return kv.children[1].str;
        return {};
    };
    c.forEachObject([&](scene::Object& o) {
        auto* mat = o.as<scene::Mat>();
        if (mat && mat->name == "skin.mat") mat->color = {tone[0], tone[1], tone[2], mat->color[3]};
    });
    for (const auto& [own, proxy] : skinProxies) {
        if (SDL_getenv("GD09_SKINLOG")) {
            std::string ps;
            if (own->header.hasProps)
                for (const auto& kv : own->header.props.children)
                    if (kv.children.size() > 1) ps += " " + kv.children[0].str + "=" + kv.children[1].str;
            SDL_Log("skin %s: proxy %s props:%s (tone %.2f %.2f %.2f overlay %.2f %.2f %.2f)", c.name().c_str(), own->name.c_str(), ps.c_str(), double(tone[0]),
                    double(tone[1]), double(tone[2]), double(overlay[0]), double(overlay[1]), double(overlay[2]));
        }
        if (auto* m = proxy->find<scene::Mat>(prop(own->header, "mat"))) m->color = {tone[0], tone[1], tone[2], m->color[3]};
        for (const char* k : {"tattoo_overlay_mat", "tattoo_overlay_mat2", "tattoo_overlay_mat3"})
            if (auto* m = proxy->find<scene::Mat>(prop(own->header, k))) m->color = {overlay[0], overlay[1], overlay[2], m->color[3]};
    }
    // Make-up (RB 0x822E94B8).
    if (const scene::Directory* head = c.proxyDir("head_skin_proxy")) {
        auto findTex = [&](const std::string& name) {
            const scene::Tex* t = nullptr;
            c.forEachObject([&](scene::Object& o) {
                if (!t && o.name == name && !proxies.count(o.dir)) t = o.as<scene::Tex>();
            });
            return t;
        };
        static const char* const kMakeup[][3] = {{"makeup_eyes.mask", "makeup_eyes.tex", "makeup_eyes.mat"},
                                                 {"makeup_eyes_overlay.mask", "makeup_eyes.tex", "makeup_eyes_overlay.mat"},
                                                 {"makeup_lips.mask", "makeup_lips.tex", "makeup_lips.mat"},
                                                 {"makeup_lips_overlay.mask", "makeup_lips.tex", "makeup_lips_overlay.mat"}};
        for (const auto& m : kMakeup) {
            auto* mask = head->find<scene::ScreenMask>(m[0]);
            if (!mask) continue;
            const scene::Tex* tex = findTex(m[1]);
            auto* mat = head->find<scene::Mat>(m[2]);
            mask->draw.showing = tex && mat;
            if (tex && mat) mat->diffuseTex = tex->name;
        }
    }
    // C47: an outfit's skin materials are placeholders for the character's
    // own: the outfits' "<outfit>_resource" subdirs (and the bare-hands
    // outfit "naked") carry torso_naked.mat / legs_skin.mat over 8x8
    // dummy_torso / dummy_legs / dummy_hands.tex, the same names as the
    // character's own materials, which sample the rendered skin
    // (torso_naked.tex: the torso_skin TexRenderer) and the naked legs'
    // textures [C data: the names, the 8x8 dummies]. Those materials take
    // the character's own (its textures resolve from the character's
    // directory, an ancestor of the outfit's), so the bare arms, hands and
    // legs inside an outfit draw the skin with its tattoos, normal and
    // specular maps. Before: a flat skin colour (the stand-in below).
    // GD09_OUTFITSKIN_LEGACY=1: not taken.
    static const bool outfitSkinLegacy = SDL_getenv("GD09_OUTFITSKIN_LEGACY") != nullptr;
    if (!outfitSkinLegacy) {
        const scene::Directory& top = c.dir();
        auto dummy = [](const scene::Mat& m) {
            const scene::Tex* t = m.dir ? m.dir->resolve<scene::Tex>(m.diffuseTex) : nullptr;
            return m.diffuseTex.rfind("dummy_", 0) == 0 && (!t || t->width <= 8);
        };
        c.forEachObject([&](scene::Object& o) {
            auto* mat = o.as<scene::Mat>();
            if (!mat || !mat->dir || mat->dir == &top || proxies.count(mat->dir) || !dummy(*mat)) return;
            const auto* own = top.get(mat->name) ? top.get(mat->name)->as<scene::Mat>() : nullptr;
            if (!own || own == mat || dummy(*own)) return;
            // Every texture the character's material names must resolve from the outfit's directory to the same object.
            for (const std::string* n : {&own->diffuseTex, &own->normalMap, &own->specularMap})
                if (!n->empty() && mat->dir->resolve(*n) != top.resolve(*n)) return;
            const std::string name = mat->name;
            scene::Directory* dir = mat->dir;
            const scene::ObjectHeader header = mat->header;
            static_cast<scene::Mat&>(*mat) = *own;
            mat->name = name, mat->dir = dir, mat->header = header, mat->uid = scene::Object::nextUid();
            if (SDL_getenv("GD09_SKINLOG")) SDL_Log("skin %s: %s/%s takes the character's (%s)", c.name().c_str(), dir->name.c_str(), name.c_str(), own->diffuseTex.c_str());
        });
    }
    // The placeholders nothing renders (wave 05's stand-in) [I].
    c.forEachObject([&](scene::Object& o) {
        auto* mat = o.as<scene::Mat>();
        if (!mat || mat->diffuseTex.empty() || !mat->dir || proxies.count(mat->dir)) return;
        const scene::Tex* t = mat->dir->resolve<scene::Tex>(mat->diffuseTex);
        if (t && !t->bitmap.levels.empty() && t->width > 8) return;
        if (t && rendered.count(t)) return;
        const bool skinMat = mat->name.find("skin") != std::string::npos || mat->name.find("naked") != std::string::npos;
        // C44: a tiny bitmap on anything but skin is drawn as the data has it
        // (the kits' cowbell.tex: an 8x8 all-black DXT1, its file
        // textures/cowbell.bmp not on the disc) [C data]; before, a dark grey
        // stand-in. GD09_TINYTEX_LEGACY=1: the stand-in.
        static const bool tinyLegacy = SDL_getenv("GD09_TINYTEX_LEGACY") != nullptr;
        if (t && !t->bitmap.levels.empty() && !skinMat && !tinyLegacy) return;
        // C44: every stand-in logged once (the texture the material names,
        // why it cannot draw, the character).
        static std::set<std::string> logged;
        if (logged.insert(c.name() + "|" + mat->dir->name + "|" + mat->name + "|" + mat->diffuseTex).second)
            SDL_Log("texture stand-in: %s of Mat %s (%s, dir %s): %s", mat->diffuseTex.c_str(), mat->name.c_str(), c.name().c_str(), mat->dir->name.c_str(),
                    !t ? "not found" : t->bitmap.levels.empty() ? "no bitmap, nothing renders it" : ("tiny bitmap " + std::to_string(t->width) + "x" + std::to_string(t->height)).c_str());
        mat->diffuseTex.clear();
        if (skinMat) mat->color = {tone[0], tone[1], tone[2], mat->color[3]};
        else if (mat->blend == 3) mat->color[3] = 0;
        else mat->color = {0.22f, 0.22f, 0.24f, mat->color[3]};
    });
    // C47 development aid: GD09_MATLOG=<text> logs the character's materials whose name holds it.
    if (const char* ml = SDL_getenv("GD09_MATLOG"))
        c.forEachObject([&](scene::Object& o) {
            const auto* mat = o.as<scene::Mat>();
            if (!mat || mat->name.find(ml) == std::string::npos) return;
            const scene::Tex* t = mat->dir ? mat->dir->resolve<scene::Tex>(mat->diffuseTex) : nullptr;
            SDL_Log("mat %s/%s: tex %s (%dx%d fmt %d) colour %.2f %.2f %.2f %.2f blend %d cut %d twoColor %d mask '%s' colour2 %.2f %.2f %.2f norm '%s' spec '%s' env '%s' "
                    "customDiffuse '%s' prelit %d useEnv %d",
                    mat->dir ? mat->dir->name.c_str() : "-", mat->name.c_str(), mat->diffuseTex.c_str(), t ? t->width : 0, t ? t->height : 0,
                    t ? int(t->bitmap.format) : -1, mat->color[0], mat->color[1], mat->color[2], mat->color[3], mat->blend, int(mat->alphaCut), int(mat->twoColor),
                    mat->twoColorMask.c_str(), mat->color2[0], mat->color2[1], mat->color2[2], mat->normalMap.c_str(), mat->specularMap.c_str(),
                    mat->environMap.c_str(), mat->customDiffuseMap.c_str(), int(mat->prelit), int(mat->useEnviron));
        });
    if (SDL_getenv("GD09_SKINLOG"))
        c.forEachObject([&](scene::Object& o) {
            const auto* mat = o.as<scene::Mat>();
            if (!mat || !proxies.count(mat->dir)) return;
            const scene::Tex* t = mat->dir->resolve<scene::Tex>(mat->diffuseTex);
            SDL_Log("skin %s/%s: tex %s (%s %dx%d) colour %.2f %.2f %.2f %.2f blend %d z %d useEnv %d prelit %d cut %d/%d awrite %d", mat->dir->name.c_str(),
                    mat->name.c_str(), mat->diffuseTex.c_str(), t ? (t->bitmap.levels.empty() ? "placeholder" : "bitmap") : "missing",
                    t ? t->width : 0, t ? t->height : 0, mat->color[0], mat->color[1], mat->color[2], mat->color[3], mat->blend, mat->zMode,
                    int(mat->useEnviron), int(mat->prelit), int(mat->alphaCut), mat->alphaThreshold, int(mat->alphaWrite));
        });
    ++c.skinSerial;
}

void Band::rbOutfitColors(const GameData& data, chr::Character& c, const std::vector<RbPieceColors>& pieces) {
    static std::map<std::string, std::vector<std::array<float, 4>>> pals;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        try {
            auto milo = scene::loadMilo(data, "char/gen/colorpalettes.milo_xbox");
            milo->root().forEach([&](scene::Object& o) {
                if (auto* p = o.as<scene::ColorPalette>()) pals[o.name] = p->colors;
            });
        } catch (const std::exception& e) {
            SDL_Log("band: colorpalettes.milo: %s", e.what());
        }
    }
    static const bool log = SDL_getenv("GD09_OUTFITLOG") != nullptr;
    std::vector<scene::OutfitConfig*> cfgs;
    std::map<std::string, scene::Mat*> mats;
    c.forEachObject([&](scene::Object& o) {
        if (auto* cfg = o.as<scene::OutfitConfig>()) cfgs.push_back(cfg);
        if (auto* m = o.as<scene::Mat>()) mats.emplace(o.name, m);
    });
    static bool palLogged = false;
    if (log && !palLogged) {
        palLogged = true;
        for (const auto& [n, cs] : pals) {
            std::string s;
            for (size_t i = 0; i < cs.size(); ++i) {
                char b[48];
                SDL_snprintf(b, sizeof b, " [%zu]%.2f,%.2f,%.2f", i, cs[i][0], cs[i][1], cs[i][2]);
                s += b;
            }
            SDL_Log("palette %s:%s", n.c_str(), s.c_str());
        }
    }
    if (log) {
        for (const auto& p : pieces) SDL_Log("outfit %s: piece %s colors %d %d", c.name().c_str(), p.cat.c_str(), p.primary, p.secondary);
        for (auto* cfg : cfgs) {
            SDL_Log("outfit %s: cfg %s (dir %s)", c.name().c_str(), cfg->name.c_str(), cfg->dir ? cfg->dir->name.c_str() : "-");
            for (const auto& col : cfg->colors)
                for (const auto& me : col.mats) {
                    std::string tx;
                    for (const auto& t : me.textures) tx += " " + t;
                    SDL_Log("   index %u mat %s primary '%s' secondary '%s' textures%s", col.index, me.mat.c_str(), me.primaryPalette.c_str(),
                            me.secondaryPalette.c_str(), tx.c_str());
                }
        }
        for (const auto& [n, m] : mats)
            SDL_Log("   mat %s colour %.2f %.2f %.2f %.2f two %d c2 %.2f %.2f %.2f mask '%s' diffuse '%s' blend %d", n.c_str(), m->color[0], m->color[1],
                    m->color[2], m->color[3], int(m->twoColor), m->color2[0], m->color2[1], m->color2[2], m->twoColorMask.c_str(),
                    m->diffuseTex.c_str(), m->blend);
    }
    // The colours [C data]. A piece's OutfitConfig (<cat>.cfg) lists its
    // materials, each with the palette of the piece's first colour
    // ("primary") and / or its second ("secondary") and the authored
    // default index. The data's materials already hold the defaults where
    // the artists baked them (featheredshort hair: hair.pal[15] =
    // 0.94 0.76 0.25 and hair_secondary.pal[15] = 0.87 0.55 0.08 in colour
    // and colour2; head2 facehair hair.pal[7] / hair_secondary.pal[7];
    // eyebrows hair.pal[4]); cloth was left white (the robe's colour 1 1 1,
    // its default cloth_dulled.pal[9]), so an outfit drew its grey
    // diffuse untinted, white (GAP-026). A material's first palette entry
    // sets its colour, a second one on the same material (the jean jacket,
    // a two-colour guitar body, the hair's pair) its colour2 [I: the slot
    // order]. The premade's (colors P S) pick the indices; without them
    // the default; an index past the palette's end clamps to 0 (as
    // skin_color_index).
    auto pick = [&](const std::string& pal, int idx, uint32_t def, std::array<float, 4>& out) {
        auto it = pals.find(pal);
        if (pal.empty() || it == pals.end() || it->second.empty()) return false;
        int i = idx >= 0 ? idx : int(def);
        if (i < 0 || size_t(i) >= it->second.size()) i = 0;
        const auto& col = it->second[size_t(i)];
        out = {col[0], col[1], col[2], out[3]};
        return true;
    };
    for (auto* cfg : cfgs) {
        std::string cat = cfg->name;
        if (const size_t dot = cat.rfind(".cfg"); dot != std::string::npos) cat = cat.substr(0, dot);
        const RbPieceColors* pc = nullptr;
        for (const auto& p : pieces)
            if (p.cat == cat) pc = &p;
        std::map<scene::Mat*, int> slots;
        for (const auto& col : cfg->colors)
            for (const auto& me : col.mats) {
                auto it = mats.find(me.mat);
                if (it == mats.end()) continue;
                scene::Mat* m = it->second;
                for (int which = 0; which < 2; ++which) {
                    const std::string& pal = which == 0 ? me.primaryPalette : me.secondaryPalette;
                    if (pal.empty()) continue;
                    const int idx = pc ? (which == 0 ? pc->primary : pc->secondary) : -1;
                    int& slot = slots[m];
                    std::array<float, 4>& dst = slot == 0 ? m->color : m->color2;
                    if (slot < 2 && pick(pal, idx, col.index, dst)) ++slot;
                }
            }
    }
}

const DataNode* Band::rbPatchConfig(const GameData& data) {
    static DataNode root;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        try {
            root = parseDtb(data.read("ui/gen/ui.dtb"));
        } catch (const std::exception& e) {
            SDL_Log("band: ui.dtb: %s", e.what());
        }
    }
    // Audit 3 batch 4 (A3-101): Rock Band 2's (patch (sets ...) (stickers
    // ...)) is under (CompositeCharacter ...) in char/gen/char_objects.dtb
    // [C data]; ui.dtb's top level has none. GD09_ARTMAKER_LEGACY=1: ui.dtb only.
    const DataNode* p = root.find("patch");
    if ((!p || !p->find("stickers")) && !SDL_getenv("GD09_ARTMAKER_LEGACY")) {
        static DataNode objs;
        static bool objsLoaded = false;
        if (!objsLoaded) {
            objsLoaded = true;
            try {
                objs = parseDtb(data.read("char/gen/char_objects.dtb"));
            } catch (const std::exception& e) {
                SDL_Log("band: char_objects.dtb: %s", e.what());
            }
        }
        const DataNode* cc = objs.find("CompositeCharacter");
        if (const DataNode* q = cc ? cc->find("patch") : nullptr) return q;
    }
    return p;
}

std::string Band::rbStickerMilo(const GameData& data, const std::string& category) {
    const DataNode* cfg = rbPatchConfig(data);
    const DataNode* st = cfg ? cfg->find("stickers") : nullptr;
    const DataNode* cat = st ? st->find(category) : nullptr;
    if (!cat || cat->children.size() < 2) return {};
    // ../patchcreator/stickers_sailor_jerry.milo, relative to ui/ [C data].
    return scene::findMiloRelative(data, "ui/gen/ui.dtb", text(cat, 1));
}

// The character's patches (GD09-084, D93): each layer's sticker (the
// category milo's Tex objects of type sticker, in table order), its half
// extents (the sticker's sizex / sizey x the layer's scale), its colour
// (patch_warpmesh.milo's sticker.pal at the layer's index when the sticker
// allows a colour, else white) [C data; I: the layer's geometry].
void Band::rbPatches(const GameData& data, chr::Character& c, const std::map<std::string, chr::Patch>& patches) {
    c.patches.clear();
    std::vector<std::array<float, 4>> pal;
    if (const DataNode* cfg = rbPatchConfig(data))
        if (const DataNode* pl = cfg->find("patch_layer"); pl && pl->children.size() > 1)
            if (const scene::Directory* d = c.keepMilo(data, scene::findMiloRelative(data, "ui/gen/ui.dtb", text(pl, 1))))
                if (const auto* p = d->find<scene::ColorPalette>("sticker.pal")) pal = p->colors;
    auto prop = [](const scene::ObjectHeader& h, const char* key, float def) {
        if (!h.hasProps) return def;
        for (const auto& kv : h.props.children)
            if (kv.children.size() > 1 && kv.children[0].str == key) return kv.children[1].asFloat();
        return def;
    };
    for (const auto& [loc, layers] : patches) {
        std::vector<chr::PatchDraw>& out = c.patches[loc];
        for (const chr::PatchLayer& l : layers) {
            if (l.category.empty() || l.sticker < 0) continue;
            const scene::Directory* d = c.keepMilo(data, rbStickerMilo(data, l.category));
            if (!d) continue;
            const scene::Tex* tex = nullptr;
            int n = 0;
            for (const auto& o : d->objects)
                if (const auto* t = o->as<scene::Tex>(); t && t->header.type == "sticker" && n++ == l.sticker) tex = t;
            if (!tex) continue;
            chr::PatchDraw pd;
            pd.tex = tex;
            pd.halfW = 0.5f * prop(tex->header, "sizex", 1) * l.sx, pd.halfH = 0.5f * prop(tex->header, "sizey", 1) * l.sy;
            pd.x = l.x, pd.y = l.y, pd.rot = l.rot, pd.flipX = l.flipX, pd.flipY = l.flipY;
            if (prop(tex->header, "allow_color", 0) != 0 && l.color >= 0 && size_t(l.color) < pal.size()) pd.color = pal[size_t(l.color)];
            out.push_back(pd);
        }
    }
    ++c.skinSerial;
}

// ---- the band at run time ----------------------------------------------------
//
// Rock Band moves its band with the song's MIDI (char_objects.dta, the
// CompositeCharacter types guitar / drum / vocal, and config/midi_parsers.dta)
// [C data unless noted]:
// - the character's parser (guitarist_parser, bassist_parser, drummer_parser,
//   vocal_parser: the part's [idle] / [play] / [mellow] / [intense] /
//   [play_solo] / [idle_realtime] text events, a beat early) changes the play
//   mode; the main driver plays the start group's (stand, the drummer's sit)
//   clip whose flags hold the mode, the attitude and the instrument
//   (RB 0x822E5908 / 0x822E4A80 / CharClipGroup FindClip 0x8231BF10);
// - each CharDriverMidi (fret, strum, string_hi / _low, face_accent; the
//   drummer's kick, snare, hands, feet, toms, cymbals, ride, hihat) hears its
//   parser and plays the named clip, or a clip of the named group, starting
//   `length` before its first frame and blending in over that length, so the
//   hit lands on the note (RB 0x82342168);
// - fret.ikmidi takes the fret hand's spot along the neck (new_spot);
// - the weight setters (left_hand.weight = 1 - main.drv's kLeftArm weight
//   ...) hand the arms between the main clips and the hand drivers / IK.

namespace {

// An object's (key value) property (a CharDriverMidi's (parser drums_kick)).
std::string headerProp(const scene::ObjectHeader& h, const std::string& key) {
    if (!h.hasProps) return {};
    const auto& kids = h.props.children;
    for (size_t i = 0; i < kids.size(); ++i) {
        const auto& c = kids[i];
        if (c.children.size() > 1 && c.children[0].str == key) return c.children[1].str;
        if (c.str == key && i + 1 < kids.size()) return kids[i + 1].str;
    }
    return {};
}

// char_objects.dta CharWeightSetter drummer_play get_hand_weight [C data].
float drumHandWeight(const std::string& g);
}  // namespace
float bandDrumHandWeight(const std::string& g) { return drumHandWeight(g); }
namespace {
float drumHandWeight(const std::string& g) {
    static const std::map<std::string, float> w = {
        {"hihat_fast", 0.8f}, {"snare_fast", 0.5f}, {"cymbal_r_grab", 0.0f}, {"cymbal_l_grab", 0.0f}, {"cymbal_l_crash", 0.5f},
        {"cymbal_l_crash_big", 0.2f}, {"cymbal_r_crash", 0.5f}, {"cymbal_l_crash_fast", 0.5f}, {"floortom", 0.5f}, {"floortom_fast", 0.5f},
        {"cymbal_l_side", 0.2f}, {"cymbal_l_side_fast", 0.1f}, {"cymbal_r_side", 0.2f}, {"cymbal_r_side_fast", 0.1f}, {"ride", 0.65f},
        {"ride_fast", 0.45f}, {"ride_side_l", 0.25f}, {"ride_side_r", 0.25f}, {"cymbal_l", 0.5f}, {"cymbal_r", 0.5f}, {"tom_l", 0.75f},
        {"tom_r", 0.75f}, {"tom_r_fast", 0.5f}, {"tom_l_fast", 0.5f}};
    auto it = w.find(g);
    return it != w.end() ? it->second : 1.0f;
}

}  // namespace

// A parser's sink: the character itself or one of its objects.
class Band::RbPart : public ScriptObject {
public:
    enum Kind { kChar, kDriverMidi, kIkMidi, kDrumPlay, kLookat, kSingalong };
    RbPart(Band& band, Member& m, Kind kind, std::string object)
        : ScriptObject(m.slot + ":" + object, "RbPart"), band_(band), m_(m), kind_(kind), object_(std::move(object)) {}

    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        auto val = [&](size_t k) { return k < args.size() ? in.evalValue(args[k]) : Value::integer(0); };
        auto str = [&](size_t k) {
            const Value v = val(k);
            return v.isText() ? v.s : v.type == Value::Type::Object && v.object ? v.object->name() : v.str();
        };
        auto num = [&](size_t k) {
            const Value v = val(k);
            return v.isNumber() ? v.number() : 0.0f;
        };
        r = Value::integer(0);
        chr::Character& c = *m_.character;
        switch (kind_) {
        case kChar: {
            // CHAR_COMMON's play modes (char_objects.dta) [C data].
            static const std::map<std::string, uint32_t> modes = {{"idle_realtime", kPlayIdleRealtime}, {"idle", kPlayIdle},
                                                                  {"idle_intense", kPlayIdleIntense}, {"mellow", kPlayMellow},
                                                                  {"play", kPlayNormal},           {"intense", kPlayIntense},
                                                                  {"play_solo", kPlaySolo}};
            if (auto it = modes.find(msg); it != modes.end()) {
                band_.rbChangePlay(m_, it->second);
                return true;
            }
            // C30 (GAP-027): CHAR_COMMON's percussion handlers (char_objects
            // .dta: tambourine_start {$this group_override tambourine}, its
            // _end {$this group_override ''}; cowbell, clap the same), which
            // the vocal parser's PART VOCALS texts reach: the singer's tempo
            // set's tambourine / cowbell / clap group played over the current
            // one, then back [C data; I: group_override as change_group with
            // the old group kept]. Before, they went unheard.
            static const std::map<std::string, std::string> overrides = {{"tambourine_start", "tambourine"}, {"cowbell_start", "cowbell"},
                                                                          {"clap_start", "clap"},             {"tambourine_end", ""},
                                                                          {"cowbell_end", ""},                {"clap_end", ""}};
            if (auto it = overrides.find(msg); it != overrides.end()) {
                band_.rbGroupOverride(m_, it->second);
                return true;
            }
            return false;
        }
        case kDriverMidi: {
            chr::ClipDriver* d = c.driver(object_);
            chr::ClipSet* set = d ? d->clipSet() : nullptr;
            if (!set) {
                static int warned = 0;
                if (band_.log && warned++ < 20) SDL_Log("band: %s %s: %s, no clip set (%s)", m_.slot.c_str(), object_.c_str(), msg.c_str(), d ? "driver" : "no driver");
                return true;
            }
            if (msg == "midi_parser") {
                // RB 0x82342168: the clip named (a group: its next clip [I]).
                const std::string name = str(0);
                scene::CharClipSamples* clip = set->clip(name);
                if (!clip)
                    if (scene::CharClipGroup* g = set->group(name)) clip = set->next(*g);
                if (!clip) {
                    if (band_.log) SDL_Log("band: %s %s: no clip %s", m_.slot.c_str(), object_.c_str(), name.c_str());
                    return true;
                }
                band_.rbDriverClip(m_, object_, clip, num(1));
                return true;
            }
            if (msg == "strum" || msg == "drum_lhand" || msg == "drum_rhand") {
                // CharDriverMidi musician strum (char_objects.dta): the group's clip
                // with the character's play and attitude flags, else its next.
                scene::CharClipGroup* g = set->group(str(0));
                if (!g) return true;
                scene::CharClipSamples* clip = set->nextMatching(*g, m_.rbFlags & kPlayAndAttitudeFlags);
                if (!clip) clip = set->next(*g);
                if (!clip) return true;
                float length = num(1);
                if (clip->playFlags & kPlayRealTime) {
                    const Value p = in.var("mp.parser");
                    if (p.type == Value::Type::Object && p.object) length = in.send(p.object, "beat_to_sec_length", {Value::real(length)}, false).number();
                }
                band_.rbDriverClip(m_, object_, clip, length);
                return true;
            }
            return false;
        }
        case kIkMidi:
            if (msg == "new_spot") {
                c.rig().newSpot(object_, str(0), num(1));
                return true;
            }
            return false;
        case kDrumPlay:
            if (msg == "drum_lhand" || msg == "drum_rhand") {
                (msg == "drum_lhand" ? lhand_ : rhand_) = drumHandWeight(str(0));
                c.rig().setSetter(object_, "base_weight", lhand_ * rhand_);
                return true;
            }
            return false;
        case kLookat:
            if (msg == "lookat_in" || msg == "lookat_out") {
                c.rig().setSetter(object_, "base_weight", msg == "lookat_in" ? 1.0f : 0.0f);
                return true;
            }
            return false;
        case kSingalong:
            if (msg == "set" && str(0) == "weight") {
                c.rig().setWeight(object_, num(1));
                return true;
            }
            return false;
        }
        return false;
    }

private:
    Band& band_;
    Member& m_;
    Kind kind_;
    std::string object_;
    float lhand_ = 1, rhand_ = 1;
};

void Band::rbLoadSong(const MidiFile& midi, const Song* song) {
    song_ = song;
    // Each member's sinks and the parsers they hear (world_configure,
    // the musician types' (parser ...), CompositeCharacter (parser ...)).
    struct Hook {
        Member* m;
        RbPart::Kind kind;
        std::string object, parser;
    };
    std::vector<Hook> hooks;
    for (auto& mp : members_) {
        Member& m = *mp;
        const std::string inst = m.type.substr(3);  // guitar / bass / drum / vocals
        const scene::Directory& d = m.character->dir();
        const std::string pre = inst == "bass" ? "bass" : "guitar";
        hooks.push_back({&m, RbPart::kChar, "character",
                         inst == "guitar" ? "guitarist_parser" : inst == "bass" ? "bassist_parser" : inst == "drum" ? "drummer_parser" : "vocal_parser"});
        for (const auto& o : d.objects) {
            if (auto* dm = o->as<scene::CharDriverMidi>()) {
                std::string parser = headerProp(dm->header, "parser");
                if (parser.empty()) parser = dm->parser;  // RB2: the record's own field (CharDriverMidi rev 4) [C data]
                if (inst == "guitar" || inst == "bass") {
                    // world_configure: the guitar's or the bass's parsers.
                    if (o->name == "fret.dmidi") parser = pre + "_fret";
                    else if (o->name == "strum.dmidi") parser = pre + "_strum";
                    else if (o->name == "face_accent.dmidi") parser = pre + "_face_accent";
                    else if (o->name == "string_hi.dmidi") parser = pre + "_string_hi";
                    else if (o->name == "string_low.dmidi") parser = pre + "_string_low";
                }
                if (!parser.empty()) hooks.push_back({&m, RbPart::kDriverMidi, o->name, parser});
            } else if (o->as<scene::CharIKMidi>()) {
                std::string parser = headerProp(o->header, "parser");
                if (inst == "guitar" || inst == "bass") parser = pre + "_fret_pos";
                if (!parser.empty()) hooks.push_back({&m, RbPart::kIkMidi, o->name, parser});
            } else if (o->as<scene::CharWeightSetter>()) {
                const std::string& t = o->header.type;
                if (t == "drummer_play") {
                    hooks.push_back({&m, RbPart::kDrumPlay, o->name, "drums_left_hand"});
                    hooks.push_back({&m, RbPart::kDrumPlay, o->name, "drums_right_hand"});
                } else if (t == "guitar_lookat" && inst == "guitar") {
                    hooks.push_back({&m, RbPart::kLookat, o->name, "guitar_streak_parser"});
                } else if (t == "singalong") {
                    std::string parser = headerProp(o->header, "parser");
                    if (inst == "guitar" || inst == "bass") parser = pre + "_singalong_parser";
                    if (!parser.empty()) hooks.push_back({&m, RbPart::kSingalong, o->name, parser});
                }
            }
        }
    }
    std::vector<std::string> names;
    for (const Hook& h : hooks)
        if (std::find(names.begin(), names.end(), h.parser) == names.end()) names.push_back(h.parser);
    rbParsers_ = std::make_unique<RbMidiParserSet>(world_.interp(), data_, names);
    rbParsers_->load(midi, song);
    // One sink per (member, object); the drummer_play setter hears two parsers.
    for (const Hook& h : hooks) {
        RbMidiParser* p = rbParsers_->find(h.parser);
        if (!p) {
            // C41: char_objects.dta's bass configure names bass_face_accent,
            // which config/midi_parsers.dta never defines (only
            // guitar_face_accent) [C data]: the bassist's face_accent.dmidi
            // hears no parser in the original either; not a problem.
            if (h.parser == "bass_face_accent") {
                if (log) SDL_Log("band: %s face_accent.dmidi: no bass_face_accent on the disc (as the original)", h.m->slot.c_str());
                continue;
            }
            problems_.push_back(h.m->slot + ": no parser " + h.parser);
            continue;
        }
        RbPart* part = nullptr;
        for (auto& existing : h.m->rbParts)
            if (existing->name() == h.m->slot + ":" + h.object) part = static_cast<RbPart*>(existing.get());
        if (!part) {
            h.m->rbParts.push_back(std::make_unique<RbPart>(*this, *h.m, h.kind, h.object));
            part = static_cast<RbPart*>(h.m->rbParts.back().get());
        }
        p->addSink(part);
        if (log) SDL_Log("band: %s %s <- %s (%zu events)", h.m->slot.c_str(), h.object.c_str(), h.parser.c_str(), p->events().size());
    }
}

void Band::rbEnter(Member& m) {
    chr::Character& c = *m.character;
    const std::string inst = m.type.substr(3);
    m.rbPlaying = true;
    m.rbCurPlay = 0;
    // CHAR_ENTER_COMMON: every driver's groups shuffled (randomize_groups).
    for (const auto& d : c.drivers())
        if (chr::ClipSet* set = d->clipSet()) set->shuffleGroups(rng_);
    if (inst == "guitar" || inst == "bass") {
        // CompositeCharacter guitar enter: the hands' setters start at 0, at once.
        for (const char* w : {"left_hand.weight", "right_hand.weight"}) {
            c.rig().setSetter(w, "beats_per_weight", 0);
            c.rig().setWeight(w, 0);
        }
        // C55 (char IK spec 6.1): {fret_add.drv play open}; the clip stays
        // playing, fret.ikmidi only sets the driver's weight (the open-hand
        // pulse over each move along the neck). GD09_IKMIDI_LEGACY=1: not played.
        if (!SDL_getenv("GD09_IKMIDI_LEGACY"))
            if (chr::ClipDriver* fa = c.driver("fret_add.drv"); fa && fa->clipSet()) {
                scene::CharClipSamples* open = fa->clipSet()->clip("open");
                if (!open)
                    if (scene::CharClipGroup* g = fa->clipSet()->group("open"); g && !g->clips.empty()) open = fa->clipSet()->clip(g->clips.front());
                if (open) fa->playClip(open, 0);
                if (log) SDL_Log("band: %s fret_add.drv play open: %s", m.slot.c_str(), open ? "ok" : "no clip");
            }
        // world_configure: as a bassist, zBassOffset.drv plays offset (the
        // guitar held as a bass) [C data].
        if (inst == "bass")
            if (chr::ClipDriver* z = c.driver("zBassOffset.drv"); z && z->clipSet())
                if (scene::CharClipSamples* off = z->clipSet()->clip("offset")) z->playClip(off, 0);
    } else if (inst == "drum") {
        // drum enter: the sticks (singlestick.grp in a song), the hands ready.
        c.setDrawOnly("sticks.grp", "singlestick.grp");
        for (const char* h : {"right_hand.dmidi", "left_hand.dmidi"})
            if (chr::ClipDriver* d = c.driver(h); d && d->clipSet())
                if (scene::CharClipSamples* ready = d->clipSet()->clip("ready")) d->playClip(ready, 0);
    } else if (inst == "vocals") {
        // vocal enter: set_instrument mic.
        c.setDrawOnly("hands.grp", "mic.grp");
        c.setShowing("mic_trans.grp", true);
    }
    // CharDriverMidi musician enter: a parser with an idle message plays its
    // clip (a group's first) as the inactive clip.
    for (auto& part : m.rbParts) {
        const std::string obj = part->name().substr(m.slot.size() + 1);
        chr::ClipDriver* d = c.driver(obj);
        chr::ClipSet* set = d ? d->clipSet() : nullptr;
        if (!set || !rbParsers_) continue;
        for (const auto& p : rbParsers_->parsers()) {
            if (std::find(p->sinks().begin(), p->sinks().end(), part.get()) == p->sinks().end()) continue;
            const std::string idle = p->getProp(world_.interp(), "idle_message").str();
            if (idle.empty() || idle == "0") continue;
            scene::CharClipSamples* clip = set->clip(idle);
            if (!clip)
                if (scene::CharClipGroup* g = set->group(idle); g && !g->clips.empty()) clip = set->clip(g->clips.front());
            if (clip) d->playClip(clip, 0);
        }
    }
    // set_play kPlayIdleRealtime, change_group start_group.
    m.rbFlags = (m.rbFlags & ~kPlayModes) | kPlayIdleRealtime;
    // C30 (GAP-023): the port loads the intro shot before the band enters,
    // where RB enters first and the shot's band targets follow: the shot's
    // group (intro_walk04) stands over the start group then [I: the order].
    std::string start = inst == "drum" ? "sit" : "stand";
    if (!m.shotGroup.empty()) {
        const chr::ClipSet* mainSet = c.mainDriver() ? c.mainDriver()->clipSet() : nullptr;
        if ((m.rbDircut && m.rbDircut->group(m.shotGroup)) || (mainSet && mainSet->group(m.shotGroup))) start = m.shotGroup;
    }
    rbChangeGroup(m, start, m.rbFlags, true);
}

// change_play (char_objects.dta CHAR_COMMON) [C data].
void Band::rbChangePlay(Member& m, uint32_t mode) {
    m.rbCurPlay = mode;
    if (!m.rbPlaying) {
        if (mode == kPlayIntense || mode == kPlaySolo) mode = kPlayIdleIntense;
        else if (mode == kPlayMellow || mode == kPlayNormal) mode = kPlayIdle;
    }
    if (over_) return;
    // set_play (RB 0x822E5A68): the mode bits replaced.
    rbChangeGroup(m, m.rbGroup, (m.rbFlags & ~kPlayModes) | mode, false);
}

// RB 0x822E5908 [C]: a new group or flags; the drummer plays with main_add.drv
// in his sit group while the mode is mellow .. solo; a new clip when forced,
// when the driver changed or when the playing clip lacks the flags.
void Band::rbChangeGroup(Member& m, const std::string& group, uint32_t flags, bool force) {
    if (group != m.rbGroup) m.rbGroup = group, force = true;
    m.rbFlags = flags;
    chr::Character& c = *m.character;
    chr::ClipDriver* prev = m.rbActive;
    chr::ClipDriver* add = c.driver("main_add.drv");
    m.rbActive = add && add->clipSet() && group == "sit" && (flags & 0x78000) ? add : c.mainDriver();
    // C30: a directed cut plays through (its clip has no play-mode flags; a
    // mode change replayed it from its start: the intro walk restarted).
    const bool dircut = m.rbDircut && m.rbActive == c.mainDriver() && m.rbDircut->group(group);
    if (!force && m.rbActive && !dircut) {
        const scene::CharClipSamples* cur = m.rbActive->firstPlaying();
        if (m.rbActive != prev || !cur || (cur->flags & flags) != flags) force = true;
    }
    if (force) rbPlayGroup(m);
}

// C30: CHAR_COMMON group_override (see RbPart kChar).
void Band::rbGroupOverride(Member& m, const std::string& group) {
    if (over_ || !m.character) return;
    chr::ClipDriver* d = m.character->mainDriver();
    chr::ClipSet* set = d ? d->clipSet() : nullptr;
    if (!group.empty()) {
        if (!set || !set->group(group) || m.rbOverride == group) return;
        if (m.rbOverride.empty()) m.rbOverrideBase = m.rbGroup;
        m.rbOverride = group;
        if (log) SDL_Log("band: %8.2f %s group_override %s (over %s)", beat_, m.slot.c_str(), group.c_str(), m.rbOverrideBase.c_str());
        rbChangeGroup(m, group, m.rbFlags, true);
        return;
    }
    if (m.rbOverride.empty()) return;
    const std::string back = m.rbOverrideBase.empty() ? std::string("stand") : m.rbOverrideBase;
    m.rbOverride.clear(), m.rbOverrideBase.clear();
    if (log) SDL_Log("band: %8.2f %s group_override off (back to %s)", beat_, m.slot.c_str(), back.c_str());
    rbChangeGroup(m, back, m.rbFlags, true);
}

// RB 0x822E4A80 [C]: the group's clip with every play flag (FindClip, round
// robin from the current one); with main_add.drv the other driver plays still.
void Band::rbPlayGroup(Member& m) {
    chr::Character& c = *m.character;
    chr::ClipDriver* d = m.rbActive;
    chr::ClipSet* set = d ? d->clipSet() : nullptr;
    // C30: the directed cut's set while its group plays (rbShotTargets).
    if (m.rbDircut && d == c.mainDriver() && m.rbDircut->group(m.rbGroup) && (!set || !set->group(m.rbGroup))) set = m.rbDircut;
    scene::CharClipGroup* g = set ? set->group(m.rbGroup) : nullptr;
    if (!g) {
        if (log) SDL_Log("band: %s %s: no group '%s' (%s)", m.slot.c_str(), d ? d->name().c_str() : "no driver", m.rbGroup.c_str(), set ? set->path().c_str() : "no clip set");
        return;
    }
    scene::CharClipSamples* clip = set->nextMatching(*g, m.rbFlags);
    // [I] no clip has every flag (a part the set lacks): the mode alone.
    if (!clip) clip = set->nextMatching(*g, m.rbFlags & kPlayModes);
    if (!clip) clip = set->next(*g);
    if (!clip) return;
    if (chr::ClipDriver* add = c.driver("main_add.drv"); add && add->clipSet()) {
        chr::ClipDriver* other = d == c.mainDriver() ? add : c.mainDriver();
        // C41: `still` is in the driver's own set (anim/drum/base.milo,
        // anim/drum_play/base.milo), which the tempo set replaced: looked up
        // only there, main.drv kept its sit idle (flags 0x3f: both arms and
        // legs) under the play clips, so left_hand.weight / right_hand.weight
        // (1 - main.drv's arm weight) stayed 0 and the hands, feet and their
        // IK never moved; main_add.drv kept adding its play clip over the
        // idles. GD09_DRUMSTILL_LEGACY=1: the tempo set only, as before.
        static const bool stillLegacy = SDL_getenv("GD09_DRUMSTILL_LEGACY") != nullptr;
        if (other && other->clipSet()) {
            scene::CharClipSamples* still = other->clipSet()->clip("still");
            if (auto it = m.rbBaseSets.find(other); !still && !stillLegacy && it != m.rbBaseSets.end() && it->second) still = it->second->clip("still");
            if (still && other->firstPlaying() != still) other->playClip(still, 0);
            else if (!still && log) SDL_Log("band: %s %s: no clip still", m.slot.c_str(), other->name().c_str());
        }
    }
    d->playClip(clip, 1);  // kPlayNow
    if (onClip) onClip(beat_, m.slot, clip->name);
    if (log) SDL_Log("band: %8.2f %s %s %s (flags %#x)", beat_, m.slot.c_str(), d->name().c_str(), clip->name.c_str(), m.rbFlags);
}

// The musician / shell CharClip types' enter (char_objects.dta) [C data]:
// {if [viseme_group] {$clip.dude change_face_group [viseme_group]}}, the
// type's default `normal`; BandCharacter change_face_group (RB 0x822E5850 ->
// 0x822E4C58) plays a clip of that group on expression.drv (GD09-106 A3).
void Band::rbFaceGroup(Member& m, const scene::CharClipSamples& clip) {
    if (!startsWith(m.type, "rb_") || !m.character->rbFace()) return;
    const std::string& t = clip.header.type;
    if (t != "musician" && t != "shell") return;
    std::string g = headerProp(clip.header, "viseme_group");
    if (g.empty()) g = "normal";
    if (m.character->changeFaceGroup(g) && log) SDL_Log("band: %8.2f %s expr %s <- %s", beat_, m.slot.c_str(), g.c_str(), clip.name.c_str());
}

// CharDriverMidi midi_parser (RB 0x82342168) [C]: the clip starts `length`
// before its first frame (seconds x its rate for a realtime clip) and
// blends in over that length.
bool Band::rbDriverClip(Member& m, const std::string& driver, scene::CharClipSamples* clip, float length, float blendPct) {
    chr::ClipDriver* d = m.character->driver(driver);
    if (!d || !clip) return false;
    float frames = length;
    if (clip->playFlags & kPlayRealTime) frames *= clip->framesPerSec;
    if (frames < 0) frames = 0;
    // The node's frame is the value passed, -length (RB 0x82312CB0 ->
    // 0x82361620: node +0x10 = f1) [C]: the clip's frame 0, where the hand
    // clips touch their pad (their data: the pad's target nearest it at
    // frame 0), lands on the note; their lead-in sits at negative frames
    // (-0.7..-0.85 beats). GD09_MIDICLIP_LEGACY=1: from the clip's first
    // frame, as before (the drummer's hits 0.7..0.85 beats late, GD09-108).
    static const bool legacy = [] {
        const char* e = SDL_getenv("GD09_MIDICLIP_LEGACY");
        return e && *e && *e != '0';
    }();
    // gd09 r5 spec 3.2: the play node's blend is blend_override_pct x length (1 elsewhere).
    d->playAt(clip, 0, (legacy ? clip->startFrame : 0.0f) - frames, 0, frames * blendPct);
    if (rbCheck_ && song_ && m.type == "rb_drum" && (driver == "left_hand.dmidi" || driver == "right_hand.dmidi")) {
        // bandcheck drum reach: the note, `length` from now (frame 0 lands there;
        // GD09_MIDICLIP_LEGACY: the clip's first frame).
        const double div = song_->tempo.division();
        const double now = song_->tempo.tickToMs(beat_ * div);
        const double at = (clip->playFlags & kPlayRealTime) ? now + double(length) * 1000.0 : song_->tempo.tickToMs((beat_ + double(length)) * div);
        rbCheckDrumHit(at, driver == "left_hand.dmidi" ? 0 : 1, clip);
    }
    if (log) SDL_Log("band: %8.2f %s %s %s over %.2f (start %.2f)", beat_, m.slot.c_str(), driver.c_str(), clip->name.c_str(), frames, double(clip->startFrame));
    return true;
}

// Audit 3 batch 4: GD09_WINCLIP_LEGACY=1: the win / lose groups from the
// tempo set at the song's end, as before (no realtime set, shots ignored).
bool Band::winClipLegacy() {
    static const bool v = [] {
        const char* e = SDL_getenv("GD09_WINCLIP_LEGACY");
        return e && *e && *e != '0';
    }();
    return v;
}

// The member's realtime clip set char/<gender>/anim/<guitar|drum|vocal>/
// realtime/gen/<attitude>.milo (rules3 2.1) [C data: the files and groups].
chr::ClipSet* Band::rbRealtimeSet(Member& m) {
    if (!startsWith(m.type, "rb_") || !clips_) return nullptr;
    const std::string inst = m.type.substr(3);
    const std::string animInst = inst == "bass" ? "guitar" : inst == "vocals" ? "vocal" : inst;
    const std::string rel = "char/" + (m.rbGender.empty() ? std::string("male") : m.rbGender) + "/anim/" + animInst + "/realtime/" + (m.rbAtt.empty() ? std::string("rocker") : m.rbAtt) + ".milo";
    chr::ClipSet* rs = clips_->get("", rel);
    if (log) SDL_Log("band: %s realtime set %s: %s", m.slot.c_str(), rel.c_str(), rs ? "loaded" : "none");
    return rs;
}

// Each frame: a new clip of the group as the playing one ends [I: RB's
// clips loop through their own transitions; the next clip of the group
// keeps the variety the port had].
void Band::rbPoll(Member& m) {
    chr::ClipDriver* d = m.rbActive;
    if (!d || !d->clipSet()) return;
    if (over_ && !winClipLegacy() && !m.rbOverShot && !endShots_) {
        // Audit 3 batch 4: no WIN / LOSE shot has named this member's group
        // yet (a 2D venue, a shot without band targets): the realtime set's
        // win / lose (drummer win_sit / lose_sit, rules3 2.2) [I: the
        // fallback; the original's groups come from the shots].
        const bool drum = m.type == "rb_drum";
        const std::string g = std::string(won_ ? "win" : "lose") + (drum ? "_sit" : "");
        if (m.rbGroup != g)
            if (chr::ClipSet* rs = rbRealtimeSet(m); rs && rs->group(g) && m.character->mainDriver()) {
                m.character->addSetChannels(m.character->mainDriver(), rs);
                m.rbDircut = rs;
                m.rbActive = m.character->mainDriver();
                m.rbGroup = g;
                rbPlayGroup(m);
                return;
            }
    }
    if (over_ && winClipLegacy() && m.rbGroup != (won_ ? "win" : "lose")) {
        if (chr::ClipSet* set = m.character->mainDriver() ? m.character->mainDriver()->clipSet() : nullptr; set && set->group(won_ ? "win" : "lose")) {
            m.rbActive = m.character->mainDriver();
            m.rbGroup = won_ ? "win" : "lose";
            rbPlayGroup(m);
        }
        return;
    }
    const auto& chain = d->chain();
    bool need = chain.empty();
    if (!need) {
        const auto& n = chain.back();
        if (n.clip) need = n.frame >= n.clip->endFrame - std::max(1.0f, n.clip->blendWidth);
    }
    if (need) rbPlayGroup(m);
}

// Camera shots' band targets (BandCamShot start RB 0x822D8108).
void Band::rbShotTargets(const std::vector<std::pair<std::string, std::string>>& groups, const std::vector<std::pair<std::string, scene::Xfm>>& moves) {
    for (const auto& [slot, group] : groups)
        if (Member* m = member(slot); m && m->character && m->shotGroup != group) {
            m->shotGroup = group;
            if (chr::ClipDriver* d = m->character->mainDriver()) {
                chr::ClipSet* set = d->clipSet();
                // C30 (GAP-023): a directed cut's group (the INTRO shots'
                // intro_walk01..05, cam_duo_*, bre_*): its own clip file,
                // char/<gender>/anim/<guitar|drum|vocal>/dircut/<group>.milo
                // (outfitloader.dta create_path: category dircut ->
                // get_dircut_file) [C data: the files and their one group of
                // that name; I: the path rule]. Before, the group was not in
                // the tempo set and the member kept playing: the intro's
                // guitarist never walked up to the name card.
                chr::ClipSet* dircut = nullptr;
                if ((!set || !set->group(group)) && !rbLegacy() && startsWith(m->type, "rb_")) {
                    const std::string inst = m->type.substr(3);
                    const std::string animInst = inst == "bass" ? "guitar" : inst == "vocals" ? "vocal" : inst;
                    const std::string rel = "char/" + (m->rbGender.empty() ? std::string("male") : m->rbGender) + "/anim/" + animInst + "/dircut/" + group + ".milo";
                    if (chr::ClipSet* ds = clips_->get("", rel); ds && ds->group(group)) dircut = ds, m->character->addSetChannels(d, ds);
                    if (log) SDL_Log("band: %s dircut %s: %s", slot.c_str(), rel.c_str(), dircut ? "loaded" : "none");
                    // Audit 3 batch 4 (rules3 2.1): win / lose / win_sit /
                    // lose_sit / realtime_idle live in the member's realtime
                    // set char/<gender>/anim/<part>/realtime/gen/<attitude>
                    // [C data]. GD09_WINCLIP_LEGACY=1: not looked up.
                    if (!dircut && !winClipLegacy()) {
                        if (chr::ClipSet* rs = rbRealtimeSet(*m); rs && rs->group(group)) dircut = rs, m->character->addSetChannels(d, rs);
                    }
                }
                // Audit 3 batch 4 (rules3 2.3): each WIN / LOSE shot start
                // re-sends its targets' groups after the song's end too
                // (before, the end froze the groups: the band kept a
                // port-side win / lose of the tempo set).
                const bool overOk = !over_ || !winClipLegacy();
                if (overOk && ((set && set->group(group)) || dircut)) {
                    if (over_) m->rbOverShot = true;
                    m->rbDircut = dircut;
                    // r71 D2-D4: the shot's group goes through the member's
                    // own change-group rule (band_objects.dta play_group ->
                    // change_group): back in `sit` after a directed cut, in a
                    // play mode, the drummer's play clip runs on main_add.drv
                    // and main.drv plays still at once. Before, the shot
                    // forced main.drv active: main.drv played the sit idle
                    // until the next PART DRUMS mode text, the hand / foot
                    // weights stayed 0 and the arms froze through the opening
                    // drum solo. GD09_SHOTGROUP_LEGACY=1: main.drv forced, as
                    // before.
                    static const bool shotLegacy = [] {
                        const char* e = SDL_getenv("GD09_SHOTGROUP_LEGACY");
                        return e && *e && *e != '0';
                    }();
                    if (shotLegacy) {
                        m->rbActive = d;
                        m->rbGroup = group;
                        rbPlayGroup(*m);
                    } else {
                        rbChangeGroup(*m, group, m->rbFlags, false);
                    }
                }
            }
        }
    for (const auto& [slot, to] : moves) {
        if (Member* m = member(slot); m && m->character) {
            m->character->teleport(to);
            continue;
        }
        // A venue object (an INTRO shot's label_<part>.trans, the name card's
        // anchor): its transform is the target's [I: as a member's teleport].
        if (scene::Object* o = world_.venue().find(slot); o && gfx::transOf(o)) {
            world_.pose().setLocal(o, to);
            if (log) SDL_Log("band: teleport %s to %.2f %.2f %.2f", slot.c_str(), double(to.pos[0]), double(to.pos[1]), double(to.pos[2]));
        }
    }
}

void Band::rbShotStart(const scene::BandCamShot& shot, bool teleports) {
    for (auto& m : members_) {
        m->frozen = false;
        if (m->hasReturn && m->character) m->character->teleport(m->returnTo);
        m->hasReturn = false;
        if (m->character) m->character->shotEnviron = nullptr;
    }
    // Each target's env_override: the Environ the member draws in while the
    // shot runs (BandCamShot rev 18, 2nd-last string of a band target [C
    // data]; resolved in the shot's directory, else the venue's) [I: the
    // whole member, as the slot's own environ].
    for (const auto& tg : shot.bandTargets) {
        if (tg.envOverride.empty()) continue;
        const scene::Environ* e = shot.dir ? shot.dir->resolve<scene::Environ>(tg.envOverride) : nullptr;
        if (!e) e = world_.venue().find<scene::Environ>(tg.envOverride);
        if (Member* m = member(tg.target); m && m->character) m->character->shotEnviron = e;
        if (log || !e) SDL_Log("band: shot %s target %s env_override %s%s", shot.name.c_str(), tg.target.c_str(), tg.envOverride.c_str(), e ? "" : " (not found)");
    }
    std::vector<std::pair<std::string, std::string>> groups;
    std::vector<std::pair<std::string, scene::Xfm>> moves;
    for (const auto& tg : shot.bandTargets) {
        if (!tg.anim.empty()) groups.emplace_back(tg.target, tg.anim);
        Member* m = member(tg.target);
        if (tg.teleport && teleports) {
            if (tg.returns && m && m->character) m->hasReturn = true, m->returnTo = m->character->xfm();
            moves.emplace_back(tg.target, tg.to);
        }
        if (tg.freeze && m) m->frozen = true, m->frozenAt = seconds_ + double(tg.freezeDelay);
        if (log) SDL_Log("band: shot %s target %s (%s) group '%s' teleport %d freeze %d at %.3f, now at %.1f %.1f %.1f", shot.name.c_str(), tg.target.c_str(), m ? "found" : "no member",
                         tg.anim.c_str(), int(tg.teleport), int(tg.freeze), m ? m->frozenAt : 0.0, m && m->character ? double(m->character->xfm().pos[0]) : 0.0,
                         m && m->character ? double(m->character->xfm().pos[1]) : 0.0, m && m->character ? double(m->character->xfm().pos[2]) : 0.0);
    }
    rbShotTargets(groups, moves);
}

// ---- measurements (GD09_BANDCHECK=1) -----------------------------------------
//
// Objective checks of the band, frame by frame (the owner's rule: measured,
// not eyeballed), printed as "bandcheck:" lines when the band goes:
// - stretch: every body bone that skins a mesh (not the face's, which the
//   visemes move, nor CharHair strands) keeps its distance to its parent within
//   1.2 x its bind length (the "bubble gum" arms); C56: a frame whose only
//   bones past 1.2 hang below an arm whose hand IK goal is out of reach by
//   the data (weight > 0, shoulder to goal > a + b) is the original's
//   stretch hand (docs/spec/gd09_char_ik.md rev 3), counted apart, not
//   failed; the arm skin twist (S bend) check does the same per arm, and
//   counts apart an S bend that is within 75 deg once the elbow swing the
//   arm's hand IK applied that frame is taken off (fret.ikhand's
//   elbow_swing 0.7, spec 2.3 step 4: the original's, measured as the
//   cause: GD09_ELBOWSWING_LEGACY=1 leaves 1 frame over 75);
// - reach: with the hand IK fully on, the guitarist's fret finger (bone_tip)
//   on its target on the neck (bone_tip_fret) and the pick (bone_pick) on
//   the strum target (bone_pick_strum), in world units;
// - drums: the share of the drum chart's notes for which a hand or the kick
//   foot moves over 2 units in the 250 ms up to the note;
// - lips: the singer's jaw / lip bones away from their bind pose (degrees /
//   units) while the song's .voc drives the face;
// - mic: the mic bone's distance to the nearer hand, and hands.grp drawing
//   only mic.grp;
// - channels: every position channel of the servo's bones (not the root's
//   bone_facing*) within the sum over the drivers of the largest value their
//   clip sets hold for it (x 1.01): a channel added into every frame without
//   being scaled down or blended out grows past it (GD09-088).
struct Band::RbCheck {
    struct Hit {
        double ms;
        float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
        std::array<std::array<float, 3>, 3> first{};
        bool seen = false;
        float move = 0;
    };
    int frames = 0;
    std::map<std::string, float> maxStretch;
    std::map<std::string, std::string> worstBone;
    std::map<std::string, int> stretchFrames;
    // C56: the hand IK's goal beyond the arm's a + b by the data (char IK
    // spec rev 3: the original keeps the IK on and its stretch hand leaves
    // the forearm too): per member the frames, the worst goal / arm and the
    // hands; stretch frames whose every bone past 1.2 is in such an arm.
    std::map<std::string, int> reachOutFrames, stretchReachFrames;
    std::map<std::string, float> reachOutWorst;
    std::map<std::string, double> reachOutWorstMs;
    std::map<std::string, std::set<std::string>> reachOutHands;
    std::map<std::string, float> maxStretchInReach;
    std::map<std::string, std::string> worstBoneInReach;
    std::map<std::string, float> minStretch;  // informative: bones the clips shorten
    std::map<std::string, std::string> shortBone;
    std::map<std::string, std::vector<float>> reachFret, reachPick;
    std::map<std::string, int> ikFrames;
    // r71 C-D2 / C-D4: the drummer's frames 5-21 s and those with both hand
    // weights >= 0.99; frames in sit + a play mode and those not on main_add.drv.
    int drumWin = 0, drumWinHands = 0, drumSitPlay = 0, drumSitPlayBad = 0;
    std::vector<Hit> hits;
    bool hitsBuilt = false;
    float jawMax = 0, lipMax = 0;
    int faceFrames = 0, faceMoving = 0;
    float prevJaw = 0;
    // C43: the singer's jaw moving (over 0.2 deg a frame) during the vocal
    // notes (100 ms before each to its end) and away from them (over 1 s
    // from any note), in frames.
    int jawInNote = 0, jawInNoteMoving = 0, jawRest = 0, jawRestMoving = 0;
    std::vector<float> micDist;
    std::string micDrawOnly;
    std::map<std::string, std::vector<float>> channelBound;  // per servo channel (0: not checked)
    // C47: each driver's clip sets seen so far (a driver changes its set mid
    // song: the singer's main.drv takes the camera-sing clips) and the
    // per-channel maxima over them.
    std::map<std::string, std::map<const void*, std::set<const void*>>> channelSets;
    std::map<std::string, std::map<const void*, std::vector<float>>> channelMost;
    std::map<std::string, float> channelWorst;               // |value| / bound
    std::map<std::string, std::string> channelWorstName;
    std::map<std::string, int> channelFrames;                // frames with a channel past 1.01
    // The face's rest (GD09-097): each member's jaw from its bind (degrees),
    // the most over the run.
    std::map<std::string, float> jawWorst;
    // Faces (GD09-106): per member, the eyes' turn from bind (degrees, the
    // most, and frames over 2), blinks (the servo's Blink rising past 0.8),
    // each blink's song time, the upper lid's turn, expressions.
    struct Face {
        float eyeMax = 0, lidMax = 0;
        int eyeFrames = 0, eyeMoved = 0;
        float eyeMin = 1e30f, eyeTop = 0;
        // Eye in socket (GD09-112): either eye's position off its bind in
        // the head (its parent) frame, its look direction's yaw / pitch past
        // its look-at's limits (degrees), and the frames each went wrong.
        float eyePosMax = 0, eyeOutMax = 0;
        int eyePosFrames = 0, eyeOutFrames = 0;
        // Head rig (GD09-116): either eye's local position off the place
        // its head outfit gives it (head_<n>.milo's bone_L-eye / _R-eye), and
        // the brows' (bone_*brow*), the most per frame; frames over 0.05.
        float headEyeMax = 0, headBrowMax = 0;
        int headEyeFrames = 0, headFrames = 0;
        double eyePosMs = 0, eyeOutMs = 0;
        // The upper lid following the eye (RB 0x82329588): per frame with
        // the Blink weight under 0.3, the eye's vertical turn (its look's x,
        // degrees) and the upper lid's turn about its z from its bind; their
        // least-squares slope (RB: about -1, the lid turned by -the look's x).
        double lidSx = 0, lidSy = 0, lidSxx = 0, lidSxy = 0;
        int lidN = 0;
        int blinks = 0;
        bool blinkHigh = false;
        std::vector<double> blinkMs;
        int expFrames = 0, faceFrames = 0;
        double firstMs = -1, lastMs = 0;
        std::set<std::string> expClips;
        std::string firstGroup;
    };
    std::map<std::string, Face> face;
    // Drum reach (GD09-108 B1): each hand clip the drum parsers start, its hit
    // time (the clip's first frame), the pad its IK target calls, the stick
    // tip's distance to that target / the pad at the hit, the closest approach
    // and its time against the hit, the hand IK's weight at the hit.
    struct DrumHit {
        double ms = 0;
        int hand = 0;  // 0 left, 1 right
        std::string clip;
        bool noted = false;
        std::string pad;
        float bestLocal = 1e30f, localAtNote = -1;
        float clipMin = 1e30f, clipMinFrame = 0, clipStart = 0;
        double bestLocalMs = 0;
        float tipAtNote = -1, padAtNote = -1, ikAtNote = -1;
        float minPad = 1e30f;
        double minPadMs = 0;
    };
    std::vector<DrumHit> drumHits;
    // Arms (GD09-110): per member, the arm chain's bones (clavicle, upper
    // arm, fore arm, the twist bones, the hand, both sides): the local
    // rotation's change between consecutive frames (degrees), the twist /
    // fore arm bones' turn from their bind, the hands' world moves per frame.
    struct Arm {
        std::vector<int> bones;
        std::vector<std::array<float, 9>> prev;
        std::array<std::array<float, 3>, 2> prevHand{};
        bool havePrev = false;
        std::vector<float> jumps, handJumps;
        float jumpMax = 0, twistMax = 0;
        std::string jumpBone, twistBone;
        double jumpMs = 0;
        int over30 = 0, frames = 0, twistFrames = 0;
        // The skin's twist along each arm (S bends): the skinned segments
        // upper twist 1, 2, fore twist 1, 2, hand; between neighbours, the
        // turn about the lower one's long axis (x), which a bend leaves 0.
        std::array<std::vector<int>, 2> chain;
        std::vector<float> segTwist;
        float segMax = 0;
        std::string segPair;
        double segMs = 0;
        int segFrames = 0;
        int segReachFrames = 0;  // C56: S bends only on arms out of reach by the data
        int segSwingFrames = 0;  // C56: S bends within 75 deg once the IK's elbow swing is taken off
        float segMaxInReach = 0;
    };
    std::map<std::string, Arm> arms;
    // Hair (GD09-113): each member's CharHair collision after every hair
    // step (chr::RigHairStats), summed over the run.
    std::map<std::string, chr::RigHairStats> hair;
};

bool Band::rbLegacy() {
    const char* l = SDL_getenv("GD09_BAND_LEGACY");
    return l && *l && *l != '0';
}

namespace {

float dist3(const std::array<float, 3>& a, const std::array<float, 3>& b) {
    const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
float len3(const std::array<float, 3>& a) { return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }

// The angle (degrees) between two rotations (rows), through the trace.
float angleBetween(const std::array<float, 9>& a, const std::array<float, 9>& b) {
    float tr = 0;
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k) tr += a[size_t(i * 3 + k)] * b[size_t(i * 3 + k)];
    return std::acos(std::clamp((tr - 1) * 0.5f, -1.0f, 1.0f)) * 57.29578f;
}

float percentile(std::vector<float> v, float p) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, size_t(p * float(v.size() - 1) + 0.5f))];
}

}  // namespace

void Band::rbCheckFrame() {
    RbCheck& k = *rbCheck_;
    ++k.frames;
    const double ms = song_ ? song_->tempo.tickToMs(beat_ * song_->tempo.division()) : beat_ * 500.0;
    if (!k.hitsBuilt && song_) {
        k.hitsBuilt = true;
        for (const Gem& g : song_->chart(Part::Drums, Difficulty::Expert).gems) k.hits.push_back({g.ms});
    }
    for (auto& mp : members_) {
        Member& m = *mp;
        chr::Character& c = *m.character;
        chr::Skeleton& sk = c.skeleton();
        if (m.type == "rb_drum" && !over_) {
            if (ms >= 5000 && ms <= 21000) {
                ++k.drumWin;
                k.drumWinHands += c.rig().weightOf("left_hand.weight") >= 0.99f && c.rig().weightOf("right_hand.weight") >= 0.99f;
            }
            if (m.rbGroup == "sit" && (m.rbFlags & (kPlayMellow | kPlayNormal | kPlayIntense | kPlaySolo))) {
                ++k.drumSitPlay;
                k.drumSitPlayBad += m.rbActive != c.driver("main_add.drv");
            }
        }
        // Stretch: the skinned bones.
        static std::map<const chr::Character*, std::vector<int>> skinned;
        auto& bones = skinned[&c];
        if (bones.empty()) {
            std::set<int> b;
            std::set<std::string> strands;  // CharHair points: the hair sim moves them
            c.forEachObject([&](scene::Object& o) {
                if (auto* h = o.as<scene::CharHair>())
                    for (const auto& st : h->strands)
                        for (const auto& pt : st.points) strands.insert(pt.bone);
            });
            c.forEachObject([&](scene::Object& o) {
                if (auto* mesh = o.as<scene::Mesh>())
                    for (const auto& mb : mesh->bones)
                        if (int i = sk.find(mb.name); i >= 0 && sk.parent(i) >= 0) {
                            // The body: not the face (the visemes move its
                            // bones by design) nor the hair strands.
                            bool body = sk.name(i).find("hair") == std::string::npos && !strands.count(sk.name(i));
                            for (int p = i; p >= 0 && body; p = sk.parent(p)) body = sk.name(p) != "bone_head.mesh";
                            if (body) b.insert(i);
                        }
            });
            bones.assign(b.begin(), b.end());
        }
        // C56: the arms whose hand IK goal is out of reach by the data this
        // frame (weight > 0, shoulder to goal > the arm's a + b): their
        // upper arm's descendants are excused from the stretch / S bend
        // fails (counted apart); in reach they still fail.
        std::vector<int> outUppers;
        const std::vector<chr::RigHandReach> handReach = c.rig().handReach();
        for (const chr::RigHandReach& r : handReach)
            if (r.weight > 0 && r.goal >= 0 && r.arm > 0 && r.upper >= 0 && r.goal > r.arm) {
                outUppers.push_back(r.upper);
                k.reachOutHands[m.slot].insert(r.name);
                if (r.goal / r.arm > k.reachOutWorst[m.slot]) k.reachOutWorst[m.slot] = r.goal / r.arm, k.reachOutWorstMs[m.slot] = ms;
            }
        if (!outUppers.empty()) ++k.reachOutFrames[m.slot];
        // C56 development aid: GD09_IKLOG set, which of the fret reach
        // chain's bones the servo's channels write (else their rest holds).
        if (static const bool ikLog = SDL_getenv("GD09_IKLOG") != nullptr; ikLog && !outUppers.empty()) {
            static std::set<std::string> logged;
            if (logged.insert(m.slot).second) {
                std::string s;
                for (const char* n : {"bone_tip.pos", "bone_tip_fret.pos", "bone_target_fret.pos", "bone_L-hand.pos", "bone_L-foreArm.pos", "bone_target_belly.pos",
                                      "bone_guitar.pos"}) {
                    const int i = c.bones().find(n);
                    char e[128];
                    if (i < 0) SDL_snprintf(e, sizeof e, " %s -", n);
                    else SDL_snprintf(e, sizeof e, " %s (%.2f %.2f %.2f)", n, double(c.bones().channels()[size_t(i)].v[0]), double(c.bones().channels()[size_t(i)].v[1]),
                                      double(c.bones().channels()[size_t(i)].v[2]));
                    s += e;
                }
                for (const char* n : {"bone_tip.mesh", "bone_tip_fret.mesh", "bone_target_fret.mesh"})
                    if (const int i = sk.find(n); i >= 0) {
                        char e[160];
                        SDL_snprintf(e, sizeof e, " | %s local (%.2f %.2f %.2f) bind (%.2f %.2f %.2f)", n, double(sk.local(i).pos[0]), double(sk.local(i).pos[1]),
                                     double(sk.local(i).pos[2]), double(sk.bind(i).pos[0]), double(sk.bind(i).pos[1]), double(sk.bind(i).pos[2]));
                        s += e;
                    }
                SDL_Log("reachchain %.0f %s:%s", ms, m.slot.c_str(), s.c_str());
            }
        }
        auto outOfReach = [&](int b) {
            for (int p = sk.parent(b); p >= 0; p = sk.parent(p))
                if (std::find(outUppers.begin(), outUppers.end(), p) != outUppers.end()) return true;
            return false;
        };
        bool bad = false, badOut = false;
        for (int i : bones) {
            const float rest = len3(sk.bind(i).pos);
            if (rest < 0.5f) continue;
            const float r = len3(sk.local(i).pos) / rest;
            if (r > k.maxStretch[m.slot]) k.maxStretch[m.slot] = r, k.worstBone[m.slot] = sk.name(i);
            const bool excused = outOfReach(i);
            if (!excused && r > k.maxStretchInReach[m.slot]) k.maxStretchInReach[m.slot] = r, k.worstBoneInReach[m.slot] = sk.name(i);
            if (r > 1.2f && excused) {
                badOut = true;
            } else if (r > 1.2f) {
                static const bool slog = SDL_getenv("GD09_STRETCH_LOG") != nullptr;
                if (slog && !bad) {
                    const scene::CharClipSamples* cur = c.mainDriver() ? c.mainDriver()->firstPlaying() : nullptr;
                    SDL_Log("stretch: %.0f %s %s %.2f main %s 0x%x", ms, m.slot.c_str(), sk.name(i).c_str(), double(r), cur ? cur->name.c_str() : "-", cur ? cur->flags : 0u);
                }
                bad = true;
            }
            if (auto it = k.minStretch.find(m.slot); it == k.minStretch.end() || r < it->second) k.minStretch[m.slot] = r, k.shortBone[m.slot] = sk.name(i);
        }
        if (bad) ++k.stretchFrames[m.slot];
        else if (badOut) ++k.stretchReachFrames[m.slot];
        // Hair: the rig's measure since the last frame (the first call starts it).
        {
            chr::RigHairStats h = c.rig().takeHairStats();
            chr::RigHairStats& a = k.hair[m.slot];
            a.collides = h.collides, a.points = h.points, a.rbPairs = h.rbPairs, a.usedPairs = h.usedPairs;
            a.steps += h.steps, a.pairSamples += h.pairSamples, a.pointSamples += h.pointSamples;
            a.pen.insert(a.pen.end(), h.pen.begin(), h.pen.end());
            a.penBetween.insert(a.penBetween.end(), h.penBetween.begin(), h.penBetween.end());
            a.penAll.insert(a.penAll.end(), h.penAll.begin(), h.penAll.end());
            a.penMid.insert(a.penMid.end(), h.penMid.begin(), h.penMid.end());
            a.motion += h.motion, a.motionSeconds += h.motionSeconds;
        }
        // Channels against their clips' largest values.
        auto& ch = c.bones().channels();
        auto& bound = k.channelBound[m.slot];
        // C47: a driver's new clip set widens its maxima (before: the sets of
        // the first frame only, so a clip of a later set, the singer's
        // stand_sing_cam_* in main.drv, read as past its clips: 1.149 x).
        // GD09_CHANSETS_LEGACY=1: the first frame's sets only.
        static const bool setsLegacy = SDL_getenv("GD09_CHANSETS_LEGACY") != nullptr;
        bool newSet = false;
        if (!setsLegacy && bound.size() == ch.size())
            for (const auto& d : c.drivers())
                if (d->clipSet()) {
                    if (!k.channelSets[m.slot][d.get()].count(d->clipSet())) newSet = true;
                    for (const auto& nd : d->chain())
                        if (nd.clip && !k.channelSets[m.slot][d.get()].count(nd.clip)) newSet = true;
                }
        if (bound.size() != ch.size() || newSet) {
            bound.assign(ch.size(), 0.0f);
            for (const auto& d : c.drivers()) {
                if (!d->clipSet()) continue;
                std::vector<float>& most = k.channelMost[m.slot][d.get()];
                most.resize(ch.size(), 0.0f);
                if (setsLegacy) std::fill(most.begin(), most.end(), 0.0f);
                // The set's clips when the set is new, and any clip its chain
                // plays from elsewhere (a clip of another set played on it).
                std::vector<const scene::CharClipSamples*> fresh;
                auto& seen = k.channelSets[m.slot][d.get()];
                if (seen.insert(d->clipSet()).second || setsLegacy)
                    for (const scene::CharClipSamples* clip : d->clipSet()->clips()) fresh.push_back(clip), seen.insert(clip);
                if (!setsLegacy)
                    for (const auto& nd : d->chain())
                        if (nd.clip && seen.insert(nd.clip).second) fresh.push_back(nd.clip);
                for (const scene::CharClipSamples* clip : fresh)
                    for (const scene::CharBonesSamples* set : {&clip->one, &clip->full})
                        for (size_t b = 0; b < set->bones.size(); ++b) {
                            const int i = c.bones().find(set->bones[b].name);
                            if (i < 0 || set->bones[b].type != scene::CharBonesSamples::kPos) continue;
                            for (uint32_t n = 0; n < set->count; ++n)
                                for (int x = 0; x < 3; ++x)
                                    most[size_t(i)] = std::max(most[size_t(i)], std::fabs(set->sample(n)[set->offset[b] + x]));
                        }
                for (size_t i = 0; i < ch.size(); ++i) bound[i] += most[i];
            }
            for (size_t i = 0; i < ch.size(); ++i)
                if (ch[i].name.rfind("bone_facing", 0) == 0) bound[i] = 0;
            // The channel's start: its bone's bind (CharBonesMeshes
            // ReallocateInternal RB 0x82364508, GD09-110), which stays in it
            // as far as the drivers' blend leaves it.
            static const bool posLegacy = [] {
                const char* e = SDL_getenv("GD09_SERVOPOS_LEGACY");
                const char* f = SDL_getenv("GD09_SERVOBIND_LEGACY");
                return (e && *e && *e != '0') || (f && *f && *f != '0');
            }();
            for (size_t i = 0; i < ch.size() && !posLegacy; ++i) {
                if (bound[i] <= 0 || ch[i].type != scene::CharBonesSamples::kPos) continue;
                const std::string base = scene::CharBonesSamples::boneOf(ch[i].name);
                int b = sk.find(base + ".trans");
                if (b < 0) b = sk.find(base + ".mesh");
                if (b >= 0) {
                    const auto& p = sk.bind(b).pos;
                    bound[i] += std::max({std::fabs(p[0]), std::fabs(p[1]), std::fabs(p[2])});
                }
            }
        }
        bool over = false;
        for (size_t i = 0; i < ch.size(); ++i) {
            if (bound[i] <= 0 || ch[i].type != scene::CharBonesSamples::kPos) continue;
            const float v = std::max({std::fabs(ch[i].v[0]), std::fabs(ch[i].v[1]), std::fabs(ch[i].v[2])});
            const float r = v / bound[i];
            if (r > k.channelWorst[m.slot]) k.channelWorst[m.slot] = r, k.channelWorstName[m.slot] = ch[i].name;
            // C47 development aid: GD09_CHANLOG=1 names the drivers' chains on a channel past its clips.
            static const bool clog = SDL_getenv("GD09_CHANLOG") != nullptr;
            if (clog && r > 1.01f && !over) {
                std::string s;
                for (const auto& d : c.drivers()) {
                    s += " | " + d->name() + " (apply " + std::to_string(d->apply) + ", w " + std::to_string(d->weight()) + "):";
                    for (const auto& nd : d->chain())
                        s += " " + (nd.clip ? nd.clip->name : std::string("-")) + "@" + std::to_string(nd.weight).substr(0, 4) + "/" + std::to_string(nd.blendWeight).substr(0, 4);
                }
                SDL_Log("chan: %.0f %s %s %.3f (%.2f %.2f %.2f) bound %.2f%s", ms, m.slot.c_str(), ch[i].name.c_str(), double(r), double(ch[i].v[0]),
                        double(ch[i].v[1]), double(ch[i].v[2]), double(bound[i]), s.c_str());
            }
            if (r > 1.01f) over = true;
        }
        if (over) ++k.channelFrames[m.slot];
        if (const int jaw = sk.find("bone_jaw.mesh"); jaw >= 0 && c.rbFace())
            k.jawWorst[m.slot] = std::max(k.jawWorst[m.slot], angleBetween(sk.local(jaw).rot, sk.bind(jaw).rot));
        auto at = [&](const char* n, std::array<float, 3>& out) {
            const int i = sk.find(n);
            if (i < 0) return false;
            out = sk.world(i).pos;
            return true;
        };
        if (ms > 0) {
            RbCheck::Arm& am = k.arms[m.slot];
            if (am.bones.empty()) {
                static const char* parts[] = {"clavicle", "upperarm", "uppertwist", "forearm", "foretwist", "hand.mesh"};
                for (int i = 0; i < sk.size(); ++i) {
                    std::string n = sk.name(i);
                    if (n.rfind("bone_L-", 0) != 0 && n.rfind("bone_R-", 0) != 0) continue;
                    for (char& ch : n) ch = char(std::tolower(static_cast<unsigned char>(ch)));
                    for (const char* p : parts)
                        if (n.compare(7, std::strlen(p), p) == 0) am.bones.push_back(i);
                }
                am.prev.resize(am.bones.size());
            }
            const int hands[2] = {sk.find("bone_L-hand.mesh"), sk.find("bone_R-hand.mesh")};
            int twisted = 0;
            ++am.frames;
            for (size_t j = 0; j < am.bones.size(); ++j) {
                const int b = am.bones[j];
                const auto& r = sk.local(b).rot;
                if (am.havePrev) {
                    const float d = angleBetween(r, am.prev[j]);
                    am.jumps.push_back(d);
                    if (d > am.jumpMax) am.jumpMax = d, am.jumpBone = sk.name(b), am.jumpMs = ms;
                    if (d > 30) ++am.over30;
                }
                am.prev[j] = r;
                const std::string& n = sk.name(b);
                std::string ln = n;
                for (char& ch : ln) ch = char(std::tolower(static_cast<unsigned char>(ch)));
                if (ln.find("twist") != std::string::npos || ln.find("forearm") != std::string::npos) {
                    const float t = angleBetween(r, sk.bind(b).rot);
                    if (t > am.twistMax) am.twistMax = t, am.twistBone = n;
                    if (t > 90) ++twisted;
                }
            }
            if (twisted) ++am.twistFrames;
            if (am.chain[0].empty() && am.chain[1].empty())
                for (int h = 0; h < 2; ++h) {
                    const std::string side = h ? "bone_R-" : "bone_L-";
                    for (const char* n : {"upperTwist1", "upperTwist2", "foreTwist1", "foreTwist2", "hand"}) {
                        const int b = sk.find(side + n + ".mesh");
                        if (b >= 0) am.chain[size_t(h)].push_back(b);
                    }
                }
            bool sBend = false, sBendOut = false, sBendSwing = false;
            // Rotations are rows (the axes): world = local x parent's world.
            using R3 = std::array<float, 9>;
            auto mulR = [](const R3& x, const R3& y) {
                R3 r{};
                for (int i = 0; i < 3; ++i)
                    for (int j = 0; j < 3; ++j)
                        for (int q = 0; q < 3; ++q) r[size_t(i * 3 + j)] += x[size_t(i * 3 + q)] * y[size_t(q * 3 + j)];
                return r;
            };
            auto trR = [](const R3& x) {
                R3 r{};
                for (int i = 0; i < 3; ++i)
                    for (int j = 0; j < 3; ++j) r[size_t(i * 3 + j)] = x[size_t(j * 3 + i)];
                return r;
            };
            auto ortho = [](R3 x) {  // rows to unit length (no scale)
                for (int i = 0; i < 3; ++i) {
                    const float l = std::sqrt(x[size_t(i * 3)] * x[size_t(i * 3)] + x[size_t(i * 3 + 1)] * x[size_t(i * 3 + 1)] + x[size_t(i * 3 + 2)] * x[size_t(i * 3 + 2)]);
                    if (l > 1e-6f)
                        for (int j = 0; j < 3; ++j) x[size_t(i * 3 + j)] /= l;
                }
                return x;
            };
            auto bindWorld = [&](int i) {
                R3 r = ortho(sk.bind(i).rot);
                for (int p = sk.parent(i); p >= 0; p = sk.parent(p)) r = mulR(r, ortho(sk.bind(p).rot));
                return r;
            };
            for (const auto& c : am.chain) {
                const bool armOut = !c.empty() && outOfReach(c.back());
                // The largest elbow swing (degrees) an IK of this arm applied
                // this frame (fret.ikhand's elbow_swing 0.7, spec 2.3 step 4).
                float swingDeg = 0;
                for (const chr::RigHandReach& r : handReach) {
                    bool mine = false;
                    for (int p = c.empty() ? -1 : sk.parent(c.back()); p >= 0 && !mine; p = sk.parent(p)) mine = p == r.upper;
                    if (mine && r.goal >= 0) swingDeg = std::max(swingDeg, std::fabs(r.swing) * 57.29578f);
                }
                for (size_t j = 1; j < c.size(); ++j) {
                    // b's turn against a since the bind, in b's frame; its
                    // twist about b's long axis (x, as CharForeTwist turns it).
                    const R3 rel = mulR(ortho(sk.world(c[j]).rot), trR(ortho(sk.world(c[j - 1]).rot)));
                    const R3 relBind = mulR(bindWorld(c[j]), trR(bindWorld(c[j - 1])));
                    const R3 e = mulR(rel, trR(relBind));
                    const float t = std::fabs(std::atan2(e[5] - e[7], e[4] + e[8])) * 57.29578f;
                    am.segTwist.push_back(t);
                    if (t > am.segMax) am.segMax = t, am.segPair = sk.name(c[j - 1]) + ">" + sk.name(c[j]), am.segMs = ms;
                    if (!armOut) am.segMaxInReach = std::max(am.segMaxInReach, t);
                    if (t > 75) (armOut ? sBendOut : t - swingDeg <= 75 ? sBendSwing : sBend) = true;
                    // C56 development aid: GD09_TWISTREACH_LOG=1 each S bend with
                    // its arm's hand IKs (weight, shoulder to goal / a + b) and
                    // the main clip.
                    if (static const bool trl = SDL_getenv("GD09_TWISTREACH_LOG") != nullptr; trl && t > 75) {
                        std::string hs;
                        for (const chr::RigHandReach& r : m.character->rig().handReach()) {
                            bool mine = false;
                            for (int p = sk.parent(c.back()); p >= 0 && !mine; p = sk.parent(p)) mine = p == r.upper;
                            if (!mine || r.goal < 0 || r.arm <= 0) continue;
                            char e[96];
                            SDL_snprintf(e, sizeof e, " %s w %.2f goal/arm %.3f swing %.1f", r.name.c_str(), double(r.weight), double(r.goal / r.arm), double(r.swing * 57.29578f));
                            hs += e;
                        }
                        const scene::CharClipSamples* cur = m.character->mainDriver() ? m.character->mainDriver()->firstPlaying() : nullptr;
                        SDL_Log("twistreach: %.0f %s %s>%s %.1f main %s 0x%x |%s", ms, m.slot.c_str(), sk.name(c[j - 1]).c_str(), sk.name(c[j]).c_str(), double(t),
                                cur ? cur->name.c_str() : "-", cur ? cur->flags : 0u, hs.c_str());
                    }
                }
            }
            if (sBend) ++am.segFrames;
            else if (sBendOut) ++am.segReachFrames;
            else if (sBendSwing) ++am.segSwingFrames;
            for (int h = 0; h < 2; ++h) {
                if (hands[h] < 0) continue;
                const auto w = sk.world(hands[h]).pos;
                if (am.havePrev) am.handJumps.push_back(dist3(w, am.prevHand[size_t(h)]));
                am.prevHand[size_t(h)] = w;
            }
            am.havePrev = true;
            // GD09_ARMDUMP=<file>: each frame's elbows and hands (world), to
            // compare two runs frame by frame (tools: agents/scratch).
            static FILE* dump = [] {
                const char* f = SDL_getenv("GD09_ARMDUMP");
                return f && *f ? std::fopen(f, "w") : nullptr;
            }();
            if (dump) {
                std::fprintf(dump, "%.1f %s", ms, m.slot.c_str());
                for (const char* n : {"bone_L-foreArm.mesh", "bone_L-hand.mesh", "bone_R-foreArm.mesh", "bone_R-hand.mesh"}) {
                    const int b = sk.find(n);
                    const auto w = b >= 0 ? sk.world(b).pos : std::array<float, 3>{};
                    std::fprintf(dump, " %.3f %.3f %.3f", double(w[0]), double(w[1]), double(w[2]));
                }
                std::fputc('\n', dump);
            }
        }
        if (c.rbFace() && ms > 0) {
            RbCheck::Face& f = k.face[m.slot];
            ++f.faceFrames;
            if (f.firstMs < 0) f.firstMs = ms;
            f.lastMs = ms;
            const int le = sk.find("bone_L-eye.mesh"), lid = sk.find("bone_L-lid.mesh");
            if (le >= 0) {
                const float ang = angleBetween(sk.local(le).rot, sk.bind(le).rot);
                f.eyeMax = std::max(f.eyeMax, ang);
                f.eyeMin = std::min(f.eyeMin, ang), f.eyeTop = std::max(f.eyeTop, ang);
                ++f.eyeFrames;
                if (ang > 2) ++f.eyeMoved;
            }
            if (lid >= 0) f.lidMax = std::max(f.lidMax, angleBetween(sk.local(lid).rot, sk.bind(lid).rot));
            if (const auto& placed = c.outfitBoneLocals(); !placed.empty()) {
                float eyeOff = 0, browOff = 0;
                for (const auto& [name, x] : placed) {
                    const bool eye = name == "bone_L-eye.mesh" || name == "bone_R-eye.mesh", brow = name.find("brow") != std::string::npos;
                    const int b = (eye || brow) ? sk.find(name) : -1;
                    if (b < 0) continue;
                    const auto& p = sk.local(b).pos;
                    const float d = std::sqrt((p[0] - x.pos[0]) * (p[0] - x.pos[0]) + (p[1] - x.pos[1]) * (p[1] - x.pos[1]) + (p[2] - x.pos[2]) * (p[2] - x.pos[2]));
                    (eye ? eyeOff : browOff) = std::max(eye ? eyeOff : browOff, d);
                }
                f.headEyeMax = std::max(f.headEyeMax, eyeOff), f.headBrowMax = std::max(f.headBrowMax, browOff);
                f.headEyeFrames += eyeOff > 0.05f;
                ++f.headFrames;
            }
            {
                // Eye in socket (GD09-112): each eye look-at's source (its
                // pivot when it has none, RB 0x82321A48): the local position
                // against the bind, and the local y (the look) against the
                // look-at's yaw (x) / pitch (z) limits in the parent's frame.
                static std::map<const chr::Character*, std::vector<std::pair<int, std::array<float, 4>>>> eyesOf;
                static std::map<const chr::Character*, std::pair<int, int>> lidOf;  // the first eye's look-at source, its upper lid
                auto& ev = eyesOf[&c];
                if (ev.empty()) {
                    c.forEachObject([&](scene::Object& o) {
                        auto* ce = o.as<scene::CharEyes>();
                        if (!ce || ce->eyes.empty() || ce->upperLids.empty() || lidOf.count(&c)) return;
                        int src = -1;
                        c.forEachObject([&](scene::Object& q) {
                            if (auto* l = q.as<scene::CharLookAt>(); l && q.name == ce->eyes[0]) src = sk.find(l->source.empty() ? l->pivot : l->source);
                        });
                        lidOf[&c] = {src, sk.find(ce->upperLids[0])};
                    });
                    c.forEachObject([&](scene::Object& o) {
                        if (auto* l = o.as<scene::CharLookAt>()) {
                            const int b = sk.find(l->source.empty() ? l->pivot : l->source);
                            if (b >= 0 && sk.name(b).find("-eye") != std::string::npos)
                                ev.push_back({b, {l->values[1], l->values[2], l->values[3], l->values[4]}});
                        }
                    });
                    if (ev.empty()) ev.push_back({-1, {}});
                }
                float posOff = 0, out = 0;
                for (const auto& [b, lim] : ev) {
                    if (b < 0) continue;
                    const auto& lp = sk.local(b).pos;
                    const auto& bp = sk.bind(b).pos;
                    posOff = std::max(posOff, std::sqrt((lp[0] - bp[0]) * (lp[0] - bp[0]) + (lp[1] - bp[1]) * (lp[1] - bp[1]) + (lp[2] - bp[2]) * (lp[2] - bp[2])));
                    const auto& r = sk.local(b).rot;  // row 1: the look in the parent's frame
                    const float ax = std::atan2(r[3], r[4]) * 57.29578f, az = std::atan2(r[5], r[4]) * 57.29578f;
                    // values: half time, min / max yaw, min / max pitch; the
                    // box bounds x by the pitch pair, z by the yaw pair (RB
                    // 0x82321FB8) [C].
                    const float yawLo = std::clamp(lim[0], -80.0f, 80.0f), yawHi = std::clamp(lim[1], -80.0f, 80.0f);
                    const float pitchLo = std::clamp(lim[2], -80.0f, 80.0f), pitchHi = std::clamp(lim[3], -80.0f, 80.0f);
                    out = std::max({out, pitchLo - ax, ax - pitchHi, yawLo - az, az - yawHi});
                    static const bool log = [] { const char* e = SDL_getenv("GD09_EYELOG"); return e && *e && *e != '0'; }();
                    if (log)
                        SDL_Log("eyelog %.0f %s %s pos %.3f %.3f %.3f (bind %.3f %.3f %.3f) x %.1f z %.1f deg, turn %.1f", ms, m.slot.c_str(),
                                sk.name(b).c_str(), double(lp[0]), double(lp[1]), double(lp[2]), double(bp[0]), double(bp[1]), double(bp[2]), double(ax),
                                double(az), double(angleBetween(sk.local(b).rot, sk.bind(b).rot)));
                }
                if (auto it = lidOf.find(&c); it != lidOf.end() && it->second.first >= 0 && it->second.second >= 0 && c.blinkValue() < 0.3f) {
                    const auto& er = sk.local(it->second.first).rot;
                    const auto& lr = sk.local(it->second.second).rot;
                    const auto& lb = sk.bind(it->second.second).rot;
                    const double x = std::asin(std::clamp(double(er[3]), -1.0, 1.0)) * 57.29578;
                    double y = (std::atan2(double(lr[1]), double(lr[0])) - std::atan2(double(lb[1]), double(lb[0]))) * 57.29578;
                    while (y > 180) y -= 360;
                    while (y < -180) y += 360;
                    f.lidSx += x, f.lidSy += y, f.lidSxx += x * x, f.lidSxy += x * y, ++f.lidN;
                }
                if (posOff > f.eyePosMax) f.eyePosMax = posOff, f.eyePosMs = ms;
                if (out > f.eyeOutMax) f.eyeOutMax = out, f.eyeOutMs = ms;
                f.eyePosFrames += posOff > 0.05f;
                f.eyeOutFrames += out > 1.0f;
            }
            const float bv = c.blinkValue();
            if (bv > 0.8f && !f.blinkHigh) ++f.blinks, f.blinkMs.push_back(ms);
            f.blinkHigh = bv > 0.8f;
            if (const auto* e = c.expressionClip()) {
                ++f.expFrames;
                f.expClips.insert(e->name);
                if (f.firstGroup.empty()) f.firstGroup = c.faceGroup();
            }
        }
        if (m.type == "rb_drum" && !k.drumHits.empty()) {
            static std::map<const chr::Character*, std::array<std::vector<int>, 2>> targetsOf;
            static std::map<const chr::Character*, std::array<std::string, 2>> ikOf;
            auto& tg = targetsOf[&c];
            if (tg[0].empty() && tg[1].empty()) {
                for (int i = 0; i < sk.size(); ++i)
                    for (int h = 0; h < 2; ++h)
                        if (sk.name(i).rfind(h ? "bone_R-tip_" : "bone_L-tip_", 0) == 0) tg[size_t(h)].push_back(i);
                c.forEachObject([&](scene::Object& o) {
                    if (auto* ik = o.as<scene::CharIKHand>()) {
                        if (ik->finger == "bone_L-tip.mesh") ikOf[&c][0] = o.name;
                        if (ik->finger == "bone_R-tip.mesh") ikOf[&c][1] = o.name;
                    }
                });
            }
            const int tips[2] = {sk.find("bone_L-tip.mesh"), sk.find("bone_R-tip.mesh")};
            for (auto& h : k.drumHits) {
                if (ms < h.ms - 250 || ms > h.ms + 250 || tips[h.hand] < 0) continue;
                // The pad the clip hits, from its name (hihat_norm_01 -> hihat,
                // tom_l_* -> L-tom ...): its target bone_X-tip_<pad>.
                static const std::pair<const char*, const char*> padOf[] = {
                    {"hihat", "hihat"},       {"snare", "snare"},       {"tom_l", "L-tom"}, {"tom_r", "R-tom"},
                    {"floor", "floor_tom"},   {"cymbal_l", "L-cymbal"}, {"cymbal_r", "R-cymbal"}, {"ride", "ride"}};
                if (h.pad.empty()) {
                    h.pad = "?";
                    for (const auto& [pre, pad] : padOf)
                        if (h.clip.rfind(pre, 0) == 0) h.pad = pad;
                }
                const int best = sk.find(std::string(h.hand ? "bone_R-tip_" : "bone_L-tip_") + h.pad + ".mesh");
                if (best < 0) continue;
                const float bl = len3(sk.local(best).pos);
                const auto tip = sk.world(tips[h.hand]).pos;
                const int pad = sk.parent(best);
                const float dPad = pad >= 0 ? dist3(tip, sk.world(pad).pos) : -1;
                if (!h.noted && ms >= h.ms) {
                    static const bool dlog = SDL_getenv("GD09_DRUMREACH_LOG") != nullptr;
                    if (dlog) {
                        std::string t;
                        for (int x : tg[size_t(h.hand)]) {
                            char b[96];
                            SDL_snprintf(b, sizeof b, " %s=%.1f/%.1f", sk.name(x).c_str() + 11, double(len3(sk.local(x).pos)),
                                         double(dist3(sk.world(tips[h.hand]).pos, sk.world(x).pos)));
                            t += b;
                        }
                        SDL_Log("drumreach: %.0f %c %s ik %.2f:%s", h.ms, h.hand ? 'R' : 'L', h.clip.c_str(),
                                double(ikOf[&c][size_t(h.hand)].empty() ? -1.0f : c.rig().weightOf(ikOf[&c][size_t(h.hand)])), t.c_str());
                    }
                    h.noted = true;
                    h.localAtNote = bl;
                    h.tipAtNote = dist3(tip, sk.world(best).pos);
                    h.padAtNote = dPad;
                    const std::string& ik = ikOf[&c][size_t(h.hand)];
                    h.ikAtNote = ik.empty() ? -1 : c.rig().weightOf(ik);
                }
                if (bl < h.bestLocal) h.bestLocal = bl, h.bestLocalMs = ms;
                if (dPad >= 0 && dPad < h.minPad) h.minPad = dPad, h.minPadMs = ms;
            }
        }
        std::array<float, 3> a{}, b{};
        if (m.type == "rb_guitar" || m.type == "rb_bass") {
            if (c.rig().weightOf("left_hand.weight") >= 0.99f && at("bone_tip.mesh", a) && at("bone_tip_fret.mesh", b)) k.reachFret[m.slot].push_back(dist3(a, b)), ++k.ikFrames[m.slot];
            if (c.rig().weightOf("right_hand.weight") >= 0.99f && at("bone_pick.mesh", a) && at("bone_pick_strum.mesh", b)) k.reachPick[m.slot].push_back(dist3(a, b));
        } else if (m.type == "rb_drum") {
            const char* limbs[3] = {"bone_R-hand.mesh", "bone_L-hand.mesh", "bone_R-ankle.mesh"};
            for (auto& h : k.hits) {
                if (ms < h.ms - 250 || ms > h.ms) continue;
                for (int l = 0; l < 3; ++l)
                    if (at(limbs[l], a)) {
                        if (!h.seen) h.first[size_t(l)] = a;
                        h.move = std::max(h.move, dist3(a, h.first[size_t(l)]));
                    }
                h.seen = true;
            }
        } else if (m.type == "rb_vocals") {
            const int jaw = sk.find("bone_jaw.mesh");
            const int lip = sk.find("bone_lowlip_mid.mesh");
            if (jaw >= 0 && ms > 0) {
                const float ang = angleBetween(sk.local(jaw).rot, sk.bind(jaw).rot);
                k.jawMax = std::max(k.jawMax, ang);
                ++k.faceFrames;
                const bool moving = std::fabs(ang - k.prevJaw) > 0.2f;
                if (moving) ++k.faceMoving;
                k.prevJaw = ang;
                if (song_ && !song_->vocals.empty()) {
                    bool in = false;
                    float gap = 1e30f;
                    for (const VocalNote& vn : song_->vocals.notes) {
                        if (ms >= vn.ms - 100 && ms <= vn.ms + vn.durationMs) in = true;
                        gap = std::min(gap, float(std::max(vn.ms - ms, ms - (vn.ms + vn.durationMs))));
                    }
                    if (in) ++k.jawInNote, k.jawInNoteMoving += moving ? 1 : 0;
                    else if (gap > 1000) ++k.jawRest, k.jawRestMoving += moving ? 1 : 0;
                }
            }
            if (lip >= 0) k.lipMax = std::max(k.lipMax, dist3(sk.local(lip).pos, sk.bind(lip).pos));
            if (at("bone_mic.mesh", a)) {
                float d = 1e30f;
                if (at("bone_R-hand.mesh", b)) d = std::min(d, dist3(a, b));
                if (at("bone_L-hand.mesh", b)) d = std::min(d, dist3(a, b));
                k.micDist.push_back(d);
            }
            if (const scene::Object* g = c.dir().get("hands.grp"))
                if (const auto* grp = g->as<scene::Group>()) k.micDrawOnly = c.drawOnly(*grp);
        }
    }
}

void Band::rbCheckDrumHit(double ms, int hand, const scene::CharClipSamples* clip) {
    RbCheck::DrumHit h;
    h.ms = ms, h.hand = hand, h.clip = clip->name;
    // The clip's own data: the frame where its pad's target (bone_X-tip_<pad>)
    // is nearest its pad, and how near.
    static const std::pair<const char*, const char*> padOf[] = {
        {"hihat", "hihat"}, {"snare", "snare"}, {"tom_l", "L-tom"}, {"tom_r", "R-tom"}, {"floor", "floor_tom"}, {"cymbal_l", "L-cymbal"}, {"cymbal_r", "R-cymbal"}, {"ride", "ride"}};
    std::string pad;
    for (const auto& [pre, pd] : padOf)
        if (h.clip.rfind(pre, 0) == 0) pad = pd;
    const std::string ch = std::string(hand ? "bone_R-tip_" : "bone_L-tip_") + pad + ".pos";
    const scene::CharBonesSamples& set = clip->full;
    for (size_t b = 0; b < set.bones.size() && !pad.empty(); ++b) {
        if (set.bones[b].name != ch) continue;
        for (uint32_t i = 0; i < set.count; ++i) {
            const float* v = set.sample(i) + set.offset[b];
            const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (l < h.clipMin) h.clipMin = l, h.clipMinFrame = clip->startFrame + (set.count > 1 ? float(i) / float(set.count - 1) * clip->length() : 0.0f);
        }
    }
    h.clipStart = clip->startFrame;
    rbCheck_->drumHits.push_back(h);
}

void Band::rbCheckReport() {
    const RbCheck& k = *rbCheck_;
    int problems = 0;
    auto line = [&](bool ok, const std::string& what) {
        if (!ok) ++problems;
        SDL_Log("bandcheck: %s %s", ok ? "ok  " : "FAIL", what.c_str());
    };
    char buf[512];
    for (auto& mp : members_) {
        const Member& m = *mp;
        const float st = k.maxStretch.count(m.slot) ? k.maxStretch.at(m.slot) : 0;
        if (k.minStretch.count(m.slot))
            SDL_Log("bandcheck: info %s shortest %.3f x bind (%s)", m.slot.c_str(), k.minStretch.at(m.slot), k.shortBone.at(m.slot).c_str());
        const int sf = k.stretchFrames.count(m.slot) ? k.stretchFrames.at(m.slot) : 0;
        // C56: frames past 1.2 only in an arm whose IK goal is out of reach
        // by the data are the original's stretch hand (char IK spec rev 3),
        // reported, not failed; anything else past 1.2 fails.
        const int srf = k.stretchReachFrames.count(m.slot) ? k.stretchReachFrames.at(m.slot) : 0;
        SDL_snprintf(buf, sizeof buf, "%s stretch: worst %.3f x bind (%s), in reach %.3f (%s), %d of %d frames past 1.2 (+%d out of reach by data)", m.slot.c_str(), st,
                     k.worstBone.count(m.slot) ? k.worstBone.at(m.slot).c_str() : "-",
                     k.maxStretchInReach.count(m.slot) ? double(k.maxStretchInReach.at(m.slot)) : 0.0,
                     k.worstBoneInReach.count(m.slot) ? k.worstBoneInReach.at(m.slot).c_str() : "-", sf, k.frames, srf);
        line(sf == 0, buf);
        if (const int of = k.reachOutFrames.count(m.slot) ? k.reachOutFrames.at(m.slot) : 0; of > 0) {
            std::string hs;
            for (const std::string& h : k.reachOutHands.at(m.slot)) hs += " " + h;
            SDL_Log("bandcheck: info %s hand IK out of reach by data on %d of %d frames (goal up to %.3f x the arm at %.0f ms; hands%s)", m.slot.c_str(), of, k.frames,
                    double(k.reachOutWorst.at(m.slot)), k.reachOutWorstMs.at(m.slot), hs.c_str());
        }
        // Hair (GD09-113): every (point, collide) pair Rock Band's hookup makes
        // (RB 0x823392A0) is tested by the step, and after each step no hooked
        // point is inside its collide by more than 0.01 (RB pushes it to the
        // hard radius in the same step, RB 0x82335B10), unless a later collide
        // of its list pushed it back in (counted apart: RB's one ordered pass
        // does that too). The points against
        // every collide and the segments' midpoints are informative: RB tests
        // neither (hookup flags and segments let hair through in RB too).
        if (auto hi = k.hair.find(m.slot); hi != k.hair.end() && hi->second.points > 0) {
            const chr::RigHairStats& h = hi->second;
            const float mx = h.pen.empty() ? 0.0f : percentile(h.pen, 1);
            SDL_snprintf(buf, sizeof buf, "hair %s: %d points, %d collides, %d hooked pairs (RB's hookup %d), %d hair-steps: hooked pairs inside on %zu of %ld pair-steps, "
                         "p99 of those %.3f, max %.3f; pushed into it from another hooked collide %zu (max %.3f)",
                         m.slot.c_str(), h.points, h.collides, h.usedPairs, h.rbPairs, h.steps, h.pen.size(), h.pairSamples, double(percentile(h.pen, 0.99f)), double(mx),
                         h.penBetween.size(), double(percentile(h.penBetween, 1)));
            line(h.steps > 0 && h.usedPairs == h.rbPairs && h.rbPairs > 0 && mx <= 0.01f, buf);
            SDL_Log("bandcheck: info hair %s: points inside any collide on %zu of %ld point-steps (p99 %.3f, max %.3f), segment midpoints %zu (p99 %.3f, max %.3f); "
                    "points move %.2f units/s against their strand root",
                    m.slot.c_str(), h.penAll.size(), h.pointSamples, double(percentile(h.penAll, 0.99f)), double(percentile(h.penAll, 1)), h.penMid.size(),
                    double(percentile(h.penMid, 0.99f)), double(percentile(h.penMid, 1)), h.motionSeconds > 0 ? h.motion / h.motionSeconds : 0.0);
        }
        // Arms (GD09-110): the arm chain's bones turn more than 30 deg in one
        // frame on at most 1 in 1000 bone-frames (a clip's blend or the IK
        // moves them a few degrees a frame; the odd unblended clip change or
        // cut snaps one). A drummer whose stick targets are out of reach
        // flips his arms every frame (shouldistay before the fix: 2225 of
        // 90000). The twist from bind is informative: these rigs' bind is not
        // their rest, their twist bones pass 90 deg in every build.
        if (auto ai = k.arms.find(m.slot); ai != k.arms.end()) {
            const RbCheck::Arm& am = ai->second;
            SDL_snprintf(buf, sizeof buf, "%s arms: %zu bones, turn per frame p99 %.1f max %.1f deg (%s at %.0f ms), %d of %zu bone-frames over 30; hand moves p99 %.2f max %.2f",
                         m.slot.c_str(), am.bones.size(), double(percentile(am.jumps, 0.99f)), double(am.jumpMax), am.jumpBone.empty() ? "-" : am.jumpBone.c_str(),
                         am.jumpMs, am.over30, am.jumps.size(), double(percentile(am.handJumps, 0.99f)), double(percentile(am.handJumps, 1)));
            line(!am.bones.empty() && size_t(am.over30) * 1000 <= am.jumps.size(), buf);
            // The skin twisted between neighbouring segments (an S bend): the
            // twisters spread the hand's and the upper arm's twist in thirds,
            // so neighbours stay within ~60 deg (inbloom after GD09-110: 55-64
            // at most); with the twisters polled before the arm's IK the
            // guitarist's forearm reached 107 (bass 95).
            SDL_snprintf(buf, sizeof buf, "%s arm skin twist between segments: p99 %.1f max %.1f deg (%s at %.0f ms), in reach max %.1f, %d of %d frames over 75 (+%d out of reach by data, +%d within 75 without the IK's elbow swing)",
                         m.slot.c_str(), double(percentile(am.segTwist, 0.99f)), double(am.segMax), am.segPair.empty() ? "-" : am.segPair.c_str(), am.segMs,
                         double(am.segMaxInReach), am.segFrames, am.frames, am.segReachFrames, am.segSwingFrames);
            line(size_t(am.segFrames) * 1000 <= size_t(am.frames), buf);
            SDL_Log("bandcheck: info %s arm twist: fore arm / twist bones up to %.1f deg from bind (%s), %d of %d frames over 90", m.slot.c_str(),
                    double(am.twistMax), am.twistBone.empty() ? "-" : am.twistBone.c_str(), am.twistFrames, am.frames);
        }
        const int cf = k.channelFrames.count(m.slot) ? k.channelFrames.at(m.slot) : 0;
        SDL_snprintf(buf, sizeof buf, "%s channels within their clips: worst %.3f x (%s), %d of %d frames past 1.01", m.slot.c_str(),
                     k.channelWorst.count(m.slot) ? double(k.channelWorst.at(m.slot)) : 0.0,
                     k.channelWorstName.count(m.slot) ? k.channelWorstName.at(m.slot).c_str() : "-", cf, k.frames);
        line(cf == 0, buf);
        // The face's rest (GD09-097): the jaw (its bind is the face set's
        // Base) never turns further from it than the face set's clips reach.
        if (k.jawWorst.count(m.slot)) {
            const float spread = m.character->faceRestSpread("bone_jaw.quat");
            SDL_snprintf(buf, sizeof buf, "%s face rest: jaw up to %.1f deg from bind, the face clips reach %.1f from Base", m.slot.c_str(),
                         double(k.jawWorst.at(m.slot)), double(spread));
            // Two visemes lit at once (the lip sync's blends) may add up: 1.5 x.
            line(spread >= 0 && k.jawWorst.at(m.slot) <= spread * 1.5f, buf);
        }
        if (m.type == "rb_guitar" || m.type == "rb_bass") {
            const auto fret = k.reachFret.count(m.slot) ? k.reachFret.at(m.slot) : std::vector<float>{};
            const auto pick = k.reachPick.count(m.slot) ? k.reachPick.at(m.slot) : std::vector<float>{};
            SDL_snprintf(buf, sizeof buf, "%s fret hand on the neck: IK on %zu of %d frames, finger to target p95 %.2f max %.2f", m.slot.c_str(),
                         fret.size(), k.frames, percentile(fret, 0.95f), percentile(fret, 1));
            line(fret.size() * 2 > size_t(k.frames) && percentile(fret, 0.95f) < 1.0f, buf);
            SDL_snprintf(buf, sizeof buf, "%s pick on the strings: IK on %zu of %d frames, pick to target p95 %.2f max %.2f", m.slot.c_str(),
                         pick.size(), k.frames, percentile(pick, 0.95f), percentile(pick, 1));
            line(pick.size() * 2 > size_t(k.frames) && percentile(pick, 0.95f) < 1.0f, buf);
        } else if (m.type == "rb_drum") {
            int seen = 0, moved = 0;
            for (const auto& h : k.hits)
                if (h.seen) ++seen, moved += h.move > 2.0f ? 1 : 0;
            SDL_snprintf(buf, sizeof buf, "%s moves on the drum notes: %d of %d notes (a hand or the kick foot over 2 units in the 250 ms before)",
                         m.slot.c_str(), moved, seen);
            line(seen > 0 && moved * 10 >= seen * 8, buf);
        } else if (m.type == "rb_vocals") {
            SDL_snprintf(buf, sizeof buf, "%s lips: jaw up to %.1f deg from bind, moving on %d of %d frames, low lip up to %.2f units", m.slot.c_str(),
                         k.jawMax, k.faceMoving, k.faceFrames, k.lipMax);
            line(k.jawMax > 3 && k.faceMoving * 10 > k.faceFrames, buf);
            // C43: the mouth with the vocals (from the song's lip sync): moving
            // on at least a third of the note frames, and at least 3 x as often
            // as away from the notes.
            if (k.jawInNote > 0) {
                const double inShare = double(k.jawInNoteMoving) / k.jawInNote, restShare = k.jawRest ? double(k.jawRestMoving) / k.jawRest : 0.0;
                SDL_snprintf(buf, sizeof buf, "%s lips with the vocals: jaw moving on %d of %d frames in the notes (%.0f%%), %d of %d away from them (%.0f%%)", m.slot.c_str(),
                             k.jawInNoteMoving, k.jawInNote, inShare * 100, k.jawRestMoving, k.jawRest, restShare * 100);
                line(inShare >= 0.33 && inShare >= 3 * restShare, buf);
            }
            SDL_snprintf(buf, sizeof buf, "%s mic: to the nearer hand p95 %.2f, hands.grp draws %s", m.slot.c_str(), percentile(k.micDist, 0.95f),
                         k.micDrawOnly.empty() ? "every member" : k.micDrawOnly.c_str());
            line(!k.micDist.empty() && percentile(k.micDist, 0.95f) < 8 && k.micDrawOnly == "mic.grp", buf);
        }
    }
    // Faces (GD09-106): informative lines (RB's numbers are not measured;
    // the study's expectations: eyes > 2 deg on every member, blinks on all
    // four, expressions playing on the non-singers).
    for (auto& mp : members_) {
        const Member& m = *mp;
        auto it = k.face.find(m.slot);
        if (it == k.face.end()) continue;
        const RbCheck::Face& f = it->second;
        const double minutes = (f.lastMs - f.firstMs) / 60000.0;
        SDL_Log("bandcheck: face %s eyes: up to %.1f deg from bind (range %.1f), over 2 deg on %d of %d frames, %d gaze points", m.slot.c_str(),
                double(f.eyeMax), double(f.eyeTop - std::min(f.eyeMin, f.eyeTop)), f.eyeMoved, f.eyeFrames, m.character->rig().eyeRetargets());
        // Eye in socket (GD09-112): fails when an eye leaves its bind spot in
        // the head (over 0.05 units) or looks past its look-at's limits (over
        // 1 deg), on more than 1 frame in 1000.
        SDL_snprintf(buf, sizeof buf, "face %s eye in socket: off its bind spot up to %.3f units (%d frames over 0.05, worst at %.0f ms), past the look-at limits up to %.1f deg (%d frames over 1, worst at %.0f ms), of %d frames",
                     m.slot.c_str(), double(f.eyePosMax), f.eyePosFrames, f.eyePosMs, double(f.eyeOutMax), f.eyeOutFrames, f.eyeOutMs, f.eyeFrames);
        line(f.eyePosFrames * 1000 <= f.eyeFrames && f.eyeOutFrames * 1000 <= f.eyeFrames, buf);
        // Head rig (GD09-116): fails when an eye sits off its head's own
        // place (over 0.05 units) on any frame: the eyeball out of the socket.
        if (f.headFrames > 0) {
            SDL_snprintf(buf, sizeof buf, "face %s eyes on the head's rig: off the head outfit's eye place up to %.3f units (%d of %d frames over 0.05); brows off the head's up to %.3f (info: the visemes' Base poses them)",
                         m.slot.c_str(), double(f.headEyeMax), f.headEyeFrames, f.headFrames, double(f.headBrowMax));
            line(f.headEyeFrames == 0, buf);
        }
        if (f.lidN > 0) {
            const double n = f.lidN, var = f.lidSxx / n - (f.lidSx / n) * (f.lidSx / n);
            const double slope = var > 1e-6 ? (f.lidSxy / n - (f.lidSx / n) * (f.lidSy / n)) / var : 0;
            // Fails when the upper lid does not follow the eye's vertical
            // turn (RB's rule: slope about -1; the legacy port 0: the iris
            // under a still lid, the white bared, the eye looks popped out).
            SDL_snprintf(buf, sizeof buf, "face %s lid follows the eye: upper lid turn per degree of the eye's vertical turn %.2f (RB -1), eye vertical turn sd %.1f deg, %d frames",
                         m.slot.c_str(), slope, std::sqrt(std::max(0.0, var)), f.lidN);
            line(slope < -0.6 && slope > -1.4, buf);
        }
        SDL_Log("bandcheck: face %s blinks: %d (%.1f a minute), upper lid up to %.1f deg", m.slot.c_str(), f.blinks,
                minutes > 0 ? double(f.blinks) / minutes : 0.0, double(f.lidMax));
        std::string clips;
        for (const auto& n : f.expClips) clips += (clips.empty() ? "" : " ") + n;
        SDL_Log("bandcheck: face %s expressions: %d started, a clip on %d of %d frames, %zu distinct (%s), first group %s", m.slot.c_str(),
                m.character->expressionsPlayed(), f.expFrames, f.faceFrames, f.expClips.size(), clips.empty() ? "-" : clips.c_str(),
                f.firstGroup.empty() ? "-" : f.firstGroup.c_str());
    }
    {
        // Blinks together: a blink within 50 ms of another member's.
        int all = 0, together = 0;
        for (const auto& [slot, f] : k.face)
            for (double t : f.blinkMs) {
                ++all;
                for (const auto& [slot2, g] : k.face) {
                    if (slot2 == slot) continue;
                    bool hit = false;
                    for (double u : g.blinkMs) hit = hit || std::fabs(u - t) <= 50;
                    if (hit) {
                        ++together;
                        break;
                    }
                }
            }
        if (all) SDL_Log("bandcheck: face blinks within 50 ms of another member's: %d of %d", together, all);
    }
    if (!k.drumHits.empty()) {
        // Drum reach (GD09-108 B1), per hand and pad.
        std::map<std::string, std::vector<const RbCheck::DrumHit*>> by;
        // Hits with the hand IK off (main.drv's clip flags the arm: a
        // directed shot's or an idle clip) counted apart.
        int off = 0, noted = 0;
        for (const auto& h : k.drumHits) {
            if (!h.noted) continue;
            ++noted;
            if (h.ikAtNote < 0.99f) ++off;
            else by[std::string(h.hand ? "R " : "L ") + h.pad].push_back(&h);
        }
        SDL_Log("bandcheck: drum reach: %d hand hits, %d with the hand IK under 0.99 (left out below)", noted, off);
        for (const auto& [key, v] : by) {
            std::vector<float> tip, pad, minPad, dt, ik, loc, minLoc, ldt, cmin, cfr, cst;
            for (const auto* h : v) {
                if (h->clipMin < 1e29f) cmin.push_back(h->clipMin), cfr.push_back(h->clipMinFrame), cst.push_back(h->clipStart);
                tip.push_back(h->tipAtNote), pad.push_back(h->padAtNote), ik.push_back(h->ikAtNote), loc.push_back(h->localAtNote);
                if (h->minPad < 1e29f) minPad.push_back(h->minPad), dt.push_back(float(h->minPadMs - h->ms));
                if (h->bestLocal < 1e29f) minLoc.push_back(h->bestLocal), ldt.push_back(float(h->bestLocalMs - h->ms));
            }
            SDL_Log("bandcheck: drum reach %-12s n %3zu at the hit: tip to target p50 %.2f p95 %.2f, tip to pad p50 %.2f p95 %.2f, the clip's "
                    "target offset p50 %.2f p95 %.2f; closest: offset p50 %.2f at %+.0f ms, tip to pad p50 %.2f at %+.0f ms; IK weight p50 %.2f min %.2f",
                    key.c_str(), v.size(), percentile(tip, 0.5f), percentile(tip, 0.95f), percentile(pad, 0.5f), percentile(pad, 0.95f),
                    percentile(loc, 0.5f), percentile(loc, 0.95f), percentile(minLoc, 0.5f), percentile(ldt, 0.5f), percentile(minPad, 0.5f),
                    percentile(dt, 0.5f), percentile(ik, 0.5f), percentile(ik, 0));
            SDL_Log("bandcheck: drum reach %-12s the clips' data: their pad's target nearest its pad p50 %.2f p95 %.2f, at frame p50 %+.2f (clip "
                    "start p50 %+.2f)",
                    key.c_str(), percentile(cmin, 0.5f), percentile(cmin, 0.95f), percentile(cfr, 0.5f), percentile(cst, 0.5f));
        }
    }
    SDL_Log("bandcheck: info drum hands 5-21 s: both weights >= 0.99 on %d of %d frames; sit + play mode frames %d, not on main_add.drv %d",
            k.drumWinHands, k.drumWin, k.drumSitPlay, k.drumSitPlayBad);
    SDL_Log("bandcheck: %s (%d problem(s), %d frames)", problems ? "FAILED" : "passed", problems, k.frames);
}

// ---- Rock Band 2's lip sync (C43) -------------------------------------------
//
// RB2's characters have no FaceFX lip servo (the port's face path never ran:
// the singer's jaw never moved, no member blinked). Each has a CharFaceServo
// (face.faceservo, a header alone) and a CharLipSyncDriver song.lipdrv [C
// data: the record after the object header: a CharWeightable (rev 2: 1,
// owner song.weight for the singer's type vocal, singalong.weight for the
// nonvocal others), the servo face.faceservo, an empty name, the blink milo
// ../blinktrack.milo, the lip sync song.lipsync]. The singer's song.lipsync
// is the song's songs/<s>/gen/<s>.milo one; char/gen/blinktrack.milo holds
// one with Blink alone, 1068 s long [C data]. Here [I: RB's driver not read]:
// - the face set: char/<gender>/anim/<gender>_viseme_head_<n>.milo for the
//   head outfit head_<n> (head_1's when it has none), its Base the rest;
// - the singer: the song's lip sync at the song's time, its visemes x the
//   driver's weight (song.weight = 1 - expression.weight), its Blink at full;
// - the others: the blink track looped at a random offset each (Blink at
//   full), the song's visemes x singalong.weight (0 unless a script sings
//   along).
void Band::rbSetupLipSync(Member& m, const scene::Object& driver) {
    if (!m.character) return;
    // The driver's record.
    struct Rd {
        const Bytes& b;
        size_t p = 0;
        uint32_t u32() {
            if (p + 4 > b.size()) throw std::runtime_error("short");
            const uint32_t v = uint32_t(b[p]) << 24 | uint32_t(b[p + 1]) << 16 | uint32_t(b[p + 2]) << 8 | uint32_t(b[p + 3]);
            p += 4;
            return v;
        }
        std::string str() {
            const uint32_t n = u32();
            if (p + n > b.size()) throw std::runtime_error("short");
            std::string s(reinterpret_cast<const char*>(b.data() + p), n);
            p += n;
            return s;
        }
    };
    std::string type, owner, blinkMilo, lipName;
    try {
        Rd r{driver.record};
        r.u32();                      // version 0
        const uint32_t hdr = r.u32();  // the object header
        type = r.str();
        if (r.p >= r.b.size() || r.b[r.p++]) throw std::runtime_error("header props");
        if (hdr > 0) r.str();
        const uint32_t wrev = r.u32();  // CharWeightable
        r.u32();
        if (wrev > 1) owner = r.str();
        r.str();  // the servo (face.faceservo)
        r.str();  // (empty on the disc)
        blinkMilo = r.str();
        lipName = r.str();
    } catch (const std::exception& e) {
        problems_.push_back(m.slot + ": " + driver.name + ": " + e.what());
        return;
    }
    // The lip syncs, once for the band.
    if (!rbLipLoaded_) {
        rbLipLoaded_ = true;
        auto load = [&](const std::string& milo, const std::string& name) -> std::shared_ptr<const facefx::RbLipSync> {
            if (milo.empty() || !data_.exists(milo)) return nullptr;
            try {
                auto mi = scene::loadMilo(data_, milo);
                std::shared_ptr<const facefx::RbLipSync> found;
                mi->root().forEach([&](scene::Object& o) {
                    if (!found && o.cls == "CharLipSync" && o.name == name) found = std::make_shared<facefx::RbLipSync>(facefx::RbLipSync::decode(o.record));
                });
                if (!found) problems_.push_back(milo + ": no CharLipSync " + name);
                return found;
            } catch (const std::exception& e) {
                problems_.push_back(milo + ": " + e.what());
                return nullptr;
            }
        };
        // songs/<s>/<s>.mid -> songs/<s>/gen/<s>.milo_xbox.
        std::string song;
        if (const size_t slash = midiFile_.find_last_of('/'); slash != std::string::npos) {
            std::string base = midiFile_.substr(slash + 1);
            if (const size_t dot = base.find('.'); dot != std::string::npos) base.resize(dot);
            song = midiFile_.substr(0, slash) + "/gen/" + base + ".milo_xbox";
        }
        rbSongLip_ = load(song, lipName.empty() ? "song.lipsync" : lipName);
        const std::string blink = blinkMilo.empty() ? std::string() : scene::findMiloRelative(data_, m.miloPath, blinkMilo);
        rbBlinkLip_ = load(blink, "song.lipsync");
        if (log) SDL_Log("band: lip sync %s: %s (%d frames), blink %s: %s", song.c_str(), rbSongLip_ ? "yes" : "no", rbSongLip_ ? rbSongLip_->frames : 0, blink.c_str(), rbBlinkLip_ ? "yes" : "no");
    }
    if (!rbSongLip_ && !rbBlinkLip_) return;
    // The face set by the head outfit.
    std::string head = "1";
    for (const std::string& p : m.pieces)
        if (const size_t at = p.find("/heads/gen/head_"); at != std::string::npos) {
            std::string n;
            for (size_t i = at + 16; i < p.size() && std::isdigit(static_cast<unsigned char>(p[i])); ++i) n += p[i];
            if (!n.empty()) head = n;
        }
    const std::string g = m.rbGender.empty() ? "male" : m.rbGender;
    chr::ClipSet* set = clips_->get("", "char/" + g + "/anim/" + g + "_viseme_head_" + head + ".milo");
    if (!set || !set->clip("Base")) set = clips_->get("", "char/" + g + "/anim/" + g + "_viseme_head_1.milo");
    if (!set || !set->clip("Base")) {
        problems_.push_back(m.slot + ": no viseme set for head " + head);
        return;
    }
    // The names: the song's, then the blink track's others.
    std::vector<std::string> names;
    for (const auto* l : {rbSongLip_.get(), rbBlinkLip_.get()})
        if (l)
            for (const std::string& n : l->names)
                if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
    auto indexOf = [&](const facefx::RbLipSync* l) {
        std::vector<int> v;
        if (l)
            for (const std::string& n : l->names) v.push_back(int(std::find(names.begin(), names.end(), n) - names.begin()));
        return v;
    };
    const int blinkIndex = int(std::find(names.begin(), names.end(), "Blink") - names.begin());
    m.rbLipVocal = type == "vocal";
    m.rbLipWeight = owner;
    m.rbBlinkOffset = faceRng_.real(0.0f, 1000.0f);
    m.character->setRbFace(set, names);
    int mapped = 0;
    for (const std::string& n : names) mapped += set->clip(n) ? 1 : 0;
    if (log) SDL_Log("band: %s lip sync %s (%s), face %s: %d of %zu names have a clip", m.slot.c_str(), type.c_str(), owner.c_str(), set->path().c_str(), mapped, names.size());
    m.character->rbLipPoll = [this, &m, names, blinkIndex, songIx = indexOf(rbSongLip_.get()), blinkIx = indexOf(rbBlinkLip_.get()),
                              song = rbSongLip_, blink = rbBlinkLip_](const chr::RigContext& ctx, facefx::FacePose& pose) {
        std::vector<float> w(names.size(), 0.0f), s;
        const float lw = m.rbLipWeight.empty() ? 1.0f : m.character->rig().weightOf(m.rbLipWeight);
        if (song && (lw > 0 || m.rbLipVocal)) {
            song->sample(ctx.faceSongSeconds, false, s);
            for (size_t i = 0; i < s.size(); ++i) {
                const int k = songIx[i];
                if (k == blinkIndex) {
                    if (m.rbLipVocal) w[size_t(k)] = std::max(w[size_t(k)], s[i]);
                } else {
                    w[size_t(k)] += s[i] * lw;
                }
            }
        }
        if (blink && !m.rbLipVocal) {
            blink->sample(ctx.faceSongSeconds + m.rbBlinkOffset, true, s);
            for (size_t i = 0; i < s.size(); ++i) w[size_t(blinkIx[i])] = std::max(w[size_t(blinkIx[i])], s[i]);
        }
        pose.frames.clear();
        for (size_t i = 0; i < w.size(); ++i)
            if (w[i] > 0) pose.frames.push_back({int(i), std::min(w[i], 1.0f), int(i)});
        return true;
    };
}

// ---- gd09: The Beatles' band (docs/spec/gd09_r4_venue_band.md 2.2 step 7, 5) ----

// The four P9Characters of world/shared/chars.milo (proxies of
// char/<m>/<m>.milo), each assembled from its own milo, its skeleton, its
// head and hands and its outfit (the `beatle` OutfitLoader's historical /
// dreamscape set), with the body clips of its instrument (body_guitar:
// guitar_<era>_<tempo>, body_drum: drum_<era>_<tempo>) on main.drv and a
// play group running [I: the group choice; kP9Play* flag matching is gd08's].
// GD09_P9BAND_LEGACY=1: no band.
bool Band::assembleP9(const GameData& data) {
    if (SDL_getenv("GD09_P9BAND_LEGACY")) return true;
    std::map<std::string, const scene::CharacterObj*> slots;
    world_.venue().forEach([&](scene::Object& o) {
        auto* c = o.as<scene::CharacterObj>();
        if (c && !c->own && c->p9) slots.emplace(c->name, c);
    });
    if (slots.empty()) return false;
    const std::string era = config_.p9Era.empty() ? "early" : config_.p9Era;
    const std::string tempo = config_.p9Tempo.empty() ? "medium" : config_.p9Tempo;
    for (const char* name : {"george", "john", "paul", "ringo"}) {
        auto it = slots.find(name);
        if (it == slots.end()) continue;
        const std::string m9 = name;
        const std::string base = "char/" + m9 + "/gen/" + m9 + ".milo_xbox";
        if (!data.exists(base)) continue;
        std::map<std::string, std::string> outfits;
        auto add = [&](const std::string& key, const std::string& path) {
            if (data.exists(path)) outfits[key] = path;
            else problems_.push_back(m9 + ": no " + path);
        };
        add("+0skeleton", "char/" + m9 + "/gen/" + m9 + "_skeleton.milo_xbox");
        std::string hh = "char/" + m9 + "/gen/" + m9 + "_headhands_" + (era == "early" ? "short" : "long") + ".milo_xbox";
        if (!data.exists(hh)) hh = "char/" + m9 + "/gen/" + m9 + "_headhands_short.milo_xbox";
        add("+1headhands", hh);
        add("+2outfit", "char/" + m9 + "/outfit/gen/" + config_.p9Outfit + ".milo_xbox");
        // gd09 r5 (C7): the `rigging` category (r4 5.2): george / john
        // guitar_rh, paul guitar_lh, ringo drum (its dmidis, sticks, IK).
        if (!p9Legacy()) {
            const std::string rig = m9 == "ringo" ? "drum" : m9 == "paul" ? "guitar_lh" : "guitar_rh";
            // C7 kept the guitar rigging out: without its IK
            // (which the port cannot place yet) its string / neck bones
            // stretched the guitars into long spikes (C7).
            // The rigging's IK hands are rev 10 (r5 readers): none under
            // GD09_CHARREV_LEGACY (those undecoded hands crashed the rig).
            // gd09 C8: in by default now (the instrument's own bones take the
            // rigging's placeholders' place, character.cpp; the strum sets load,
            // p9_band.cpp). GD09_P9GUITARRIG_LEGACY=1: out, as C7.
            if (!SDL_getenv("GD09_CHARREV_LEGACY") && (m9 == "ringo" || !SDL_getenv("GD09_P9GUITARRIG_LEGACY"))) add("+3rigging", "char/rigging/gen/" + rig + ".milo_xbox");
            // instrument0 (r4 5.4): the member's first instrument outfit
            // (char/instrument/<x>.milo) [I: only slot 0 is loaded].
            // GD09_P9INST_LEGACY=1: none.
            const int mi = m9 == "george" ? 0 : m9 == "john" ? 1 : m9 == "paul" ? 2 : 3;
            if (!SDL_getenv("GD09_P9INST_LEGACY") && !config_.p9Instruments[size_t(mi)].empty()) {
                const std::string inst = "char/instrument/gen/" + config_.p9Instruments[size_t(mi)].front() + ".milo_xbox";
                if (data.exists(inst)) outfits["+4instrument"] = inst;
            }
        }
        auto mem = std::make_unique<Member>();
        mem->slot = m9;
        mem->miloPath = base;
        mem->object = it->second;
        mem->type = "p9";
        for (const auto& [k, p] : outfits) mem->pieces.push_back(p);
        try {
            mem->character = std::make_unique<chr::Character>(data, base, *clips_, outfits);
        } catch (const std::exception& e) {
            problems_.push_back(m9 + ": " + e.what());
            SDL_Log("band: %s: %s", name, e.what());
            continue;
        }
        chr::Character& c = *mem->character;
        // The body clips (5.2: body_* renamed `body`, one clip namespace).
        const std::string body = m9 == "ringo" ? "drum_" + era + "_" + tempo : "guitar_" + era + "_" + tempo;
        const std::string rel = "char/" + m9 + "/body/" + body + ".milo";
        chr::ClipDriver* d = c.mainDriver();
        if (!d) d = c.driver("main.drv");
        chr::ClipSet* set = clips_->get("", rel);
        std::string group;
        if (d && set) {
            d->setClipSet(set);
            c.addSetChannels(d, set);
            // A play group: song_dlc_play_norm_* first, then any *play_norm*, *play*, else the first.
            std::vector<std::string> names;
            set->dir().forEach([&](scene::Object& o) {
                if (o.as<scene::CharClipGroup>()) names.push_back(o.name);
            });
            // The drummer sits (his playing is body_add's [not loaded yet]).
            const std::vector<const char*> wants = m9 == "ringo" ? std::vector<const char*>{"sit"} : std::vector<const char*>{"play_norm", "play", "idle", "stand"};
            for (const char* want : wants)
                for (const std::string& n : names)
                    if (group.empty() && n.find(want) != std::string::npos) group = n;
            if (group.empty() && !names.empty()) group = names.front();
            if (!group.empty() && p9Legacy()) d->playGroup(group, 0);
        } else {
            problems_.push_back(m9 + ": no body clips " + rel);
        }
        c.setXfm(slotXfm(*mem));
        p9Builds_[m9] = {outfits, rel, config_.p9Outfit};
        if (!p9Legacy()) p9Assemble(*mem);
        SDL_Log("band: p9 %s outfit %s body %s group %s (%zu pieces)", name, config_.p9Outfit.c_str(), body.c_str(), group.empty() ? "-" : group.c_str(),
                outfits.size());
        members_.push_back(std::move(mem));
    }
    world_.band = this;
    return true;
}

void Band::p9Place(const std::string& name, const scene::Xfm& xfm, bool shown) {
    // gd09 C8: for a member the slot's u8 is not "shown": Ringo's is 0 in
    // every slot of every venue but greenscreen's RingoSolo, at valid drum
    // riser places (z 28..35), and George's is 0 only in kP9Sitar and
    // kP9RingoSolo [C data: 22 configurations]; the reference shows Ringo
    // drumming in Hello Goodbye (xref 20_song_hellogoodbye_2) where the port
    // hid him for whole songs. [I] For a member the byte is the stand flag
    // (0: sits, the drummer and the sitar), the member is placed and shown
    // either way. GD09_P9WAYPOINTHIDE_LEGACY=1: 0 hides (C4).
    static const bool hideLegacy = SDL_getenv("GD09_P9WAYPOINTHIDE_LEGACY") != nullptr;
    if (!hideLegacy) {
        P9Wp& wp = p9Wp_[name];
        wp.xfm = xfm, wp.placed = true;
        for (auto& m : members_)
            if (m->slot == name && m->character) {
                m->character->setXfm(p9WpXfm(name));
                p9SetStand(*m, shown);
            }
        return;
    }
    for (auto& m : members_)
        if (m->slot == name && m->character) {
            m->character->setXfm(xfm);
            m->character->visible = shown;
        }
}

void Band::p9Teleport(const std::string& name, const scene::Xfm& xfm) {
    // r6 2.3: `to` is in world (venue) coordinates, the member unparented
    // from its waypoint (members are placed in world space here); the App
    // re-places every member at its waypoint at the next shot start, which
    // puts the saved transform back.
    for (auto& m : members_)
        if (m->slot == name && m->character) m->character->setXfm(xfm);
}

// gd09 C9 (r6 2.4): the waypoint, 42 units back along its local Y while
// the member stepped out [C: step_out]. GD09_P9STEPOUT_LEGACY=1: no offset.
scene::Xfm Band::p9WpXfm(const std::string& slot) const {
    auto it = p9Wp_.find(slot);
    if (it == p9Wp_.end()) return {};
    scene::Xfm x = it->second.xfm;
    static const bool legacy = SDL_getenv("GD09_P9STEPOUT_LEGACY") != nullptr;
    if (it->second.out && !legacy)
        for (size_t c = 0; c < 3; ++c) x.pos[c] += 42.0f * x.rot[3 + c];
    return x;
}

void Band::p9SetEnv(const std::string& name, const scene::Environ* env) {
    for (auto& m : members_)
        if (m->slot == name && m->character) m->character->slotEnviron = env;
}

void Band::p9ShotEnv(const scene::BandCamShot& shot, const std::function<const scene::Environ*(const std::string&)>& find) {
    // The previous shot's overrides end with it (r6 1.2 step 2: saved at
    // shot start, put back at shot end): the member's own environ again.
    for (auto& m : members_)
        if (m->character) m->character->shotEnviron = nullptr;
    for (const auto& tg : shot.bandTargets) {
        if (tg.envOverride.empty()) continue;
        const scene::Environ* e = find(tg.envOverride);
        if (Member* m = member(tg.target); m && m->character) m->character->shotEnviron = e;
        if (log || !e || SDL_getenv("GD09_SHOTLOG")) SDL_Log("band: p9 shot %s target %s env_override %s%s", shot.name.c_str(), tg.target.c_str(), tg.envOverride.c_str(), e ? "" : " (not found)");
    }
}
