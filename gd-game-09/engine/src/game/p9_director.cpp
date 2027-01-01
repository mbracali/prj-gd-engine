// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/p9_director.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>
#include <set>

#include "data/game_data.h"
#include "game/venue.h"
#include "scene/milo.h"
#include "scene/world_objects.h"

namespace p9 {

namespace {

// Big-endian reads of one record (P9SongPref).
struct Rd {
    const Bytes& b;
    size_t p = 0;
    bool ok = true;
    uint32_t u32() {
        if (p + 4 > b.size()) return ok = false, 0;
        const uint32_t v = uint32_t(b[p]) << 24 | uint32_t(b[p + 1]) << 16 | uint32_t(b[p + 2]) << 8 | b[p + 3];
        p += 4;
        return v;
    }
    uint8_t u8() {
        if (p >= b.size()) return ok = false, 0;
        return b[p++];
    }
    std::string str() {
        const uint32_t n = u32();
        if (!ok || n > b.size() - p) return ok = false, std::string();
        std::string s(reinterpret_cast<const char*>(b.data() + p), n);
        p += n;
        return s;
    }
    std::vector<std::string> list() {
        const uint32_t n = u32();
        std::vector<std::string> v;
        for (uint32_t i = 0; ok && i < n && i < 4096; ++i) v.push_back(str());
        return v;
    }
};

const char* const kMembers[] = {"george", "john", "paul", "ringo"};

bool envOn(const char* k) { return SDL_getenv(k) != nullptr; }

// gd09 C16 (r9 4.4): the camera manager's generator, an R250-style lagged
// XOR generator seeded through a linear congruence; range(lo, hi) = lo + r mod (hi - lo).
struct LaggedXor {
    uint32_t w[256] = {};
    int p = 0, q = 103;
    explicit LaggedXor(uint32_t seed) {
        for (uint32_t& x : w) {
            const uint32_t s1 = seed * 1103515245u + 12345u, s2 = s1 * 1103515245u + 12345u;
            x = (s2 & 0x7FFF0000u) | (s1 >> 16);
            seed = s2;
        }
    }
    uint32_t next() {
        w[p] ^= w[q];
        const uint32_t r = w[p];
        p = p >= 248 ? 0 : p + 1;
        q = q >= 248 ? 0 : q + 1;
        return r;
    }
    int range(int lo, int hi) { return hi > lo ? lo + int(next() % uint32_t(hi - lo)) : lo; }
};

std::string dirName(const std::string& path) {
    // world/dreamscape/abbeyroad01/gen/abbeyroad01.milo_xbox -> abbeyroad01
    size_t s = path.rfind('/');
    std::string f = s == std::string::npos ? path : path.substr(s + 1);
    if (size_t d = f.find('.'); d != std::string::npos) f.resize(d);
    return f;
}

}  // namespace

bool readSongPref(const Bytes& rec, SongPref& o) {
    Rd r{rec};
    if (r.u32() != 20) return false;
    // Hdr: u32 revision, str type, u8 hasProps (a DataArray: not expected), str note if revision > 0.
    const uint32_t hrev = r.u32();
    r.str();
    if (r.u8() != 0) return false;
    if (hrev > 0) r.str();
    o.venue = r.str();
    o.minivenues = r.list();
    o.scenes = r.list();
    const uint32_t ng = r.u32();
    for (uint32_t i = 0; r.ok && i < ng && i < 256; ++i) {
        std::string n = r.str();
        o.sceneGroups.emplace_back(n, r.list());
    }
    o.dreamscapeOutfit = r.str();
    o.studioOutfit = r.str();
    for (auto& v : o.instruments) v = r.list();
    o.tempo = r.str();
    o.songClips = r.str();
    o.dreamscapeFont = r.str();
    for (auto& a : o.amps) a = r.str();
    o.mixer = r.str();
    o.dreamscapeCamera = r.u32();
    o.lyricPart = r.str();
    return r.ok && r.p == rec.size();
}

std::string songMiloPath(const GameData& data, const std::string& id) {
    const std::string p = "songs/" + id + "/gen/" + id + ".milo_xbox";
    return data.exists(p) ? p : std::string();
}

bool isHistorical(const std::string& v) {
    return v == "cavern" || v == "sullivan" || v == "shea" || v == "budokan" || v == "rooftop";
}
bool isVenue(const std::string& v) { return isHistorical(v) || v == "dreamscape" || v == "blank"; }

uint32_t configurationBit(const std::string& m) {
    static const std::pair<const char*, uint32_t> kBits[] = {{"kP9JohnPaul", 1},       {"kP9Paul", 2},           {"kP9GeorgeJohnPaul", 4},
                                                             {"kP9George", 8},         {"kP9John", 16},          {"kP9Ringo", 32},
                                                             {"kP9KeyboardJohn", 64},  {"kP9KeyboardPaul", 128}, {"kP9KeyboardGeorge", 256},
                                                             {"kP9Sitar", 512},        {"kP9RingoSolo", 1024}};
    for (const auto& [n, b] : kBits)
        if (m == n) return b;
    return 0;
}

WorldPlan planWorld(const GameData& data, const SongPref& pref, const std::string& over) {
    WorldPlan w;
    // pick_venue: meta_performer's venue when set, else the song pref's (spec 2.2 step 2).
    w.venue = !over.empty() ? over : pref.venue;
    if (w.venue == "none" || w.venue.empty()) return w;
    const bool dream = w.venue == "dreamscape";
    if (dream) {
        w.venues.push_back("greenscreendir");
        for (const auto& m : pref.minivenues) w.venues.push_back(m);
        for (const auto& s : pref.scenes) w.scenes.push_back(s);
    } else if (w.venue != "blank") {
        w.venues.push_back(w.venue);
    } else {
        w.venues.push_back("blank");
    }
    // venue_path (spec 2.3): at most 4 venues and 8 scenes.
    for (size_t i = 0; i < w.venues.size() && i < 4; ++i) {
        const std::string p = dream ? "world/dreamscape/" + w.venues[i] + "/gen/" + w.venues[i] + ".milo_xbox"
                                    : "world/" + w.venues[i] + "/gen/" + w.venues[i] + ".milo_xbox";
        if (data.exists(p)) w.paths.push_back(p);
        else SDL_Log("p9: venue %s missing (%s)", w.venues[i].c_str(), p.c_str());
    }
    if (w.venues.size() > 4) w.venues.resize(4);
    for (size_t i = 0; i < w.scenes.size() && i < 8; ++i) {
        const std::string p = "world/dreamscape/greenscreen/scene/gen/" + w.scenes[i] + ".milo_xbox";
        if (data.exists(p)) w.paths.push_back(p);
        else SDL_Log("p9: scene %s missing (%s)", w.scenes[i].c_str(), p.c_str());
    }
    if (w.scenes.size() > 8) w.scenes.resize(8);
    // world/shared/chars.milo unless venue none (spec 2.2 step 4).
    if (data.exists("world/shared/gen/chars.milo_xbox")) w.paths.push_back("world/shared/gen/chars.milo_xbox");
    return w;
}

Director::Director(const Venue& venue, const scene::Milo* songMilo, const SongPref& pref, const WorldPlan& plan)
    : venue_(venue), pref_(pref), plan_(plan), dream_(plan.venue == "dreamscape") {
    // The venue / scene directories: each plan path's root.
    for (const auto& part : venue_.parts()) {
        const std::string n = dirName(part.path);
        const scene::Directory* root = &part.milo->root();
        if (std::find(plan_.venues.begin(), plan_.venues.end(), n) != plan_.venues.end()) venueDirs_[n] = root;
        else if (std::find(plan_.scenes.begin(), plan_.scenes.end(), n) != plan_.scenes.end()) sceneDirs_[n] = root;
        else if (n == "chars") charsDir_ = root;
    }
    if (auto it = venueDirs_.find("greenscreendir"); it != venueDirs_.end()) backdrop_ = it->second;
    // gd09 C23 (r15 section 2): the director's reset copies film_16mm.pp
    // (a name wired in the director) into its working PostProc.
    pp16mm_ = venue_.find<scene::PostProc>("film_16mm.pp");
    ppThreshold_ = pp16mm_ ? pp16mm_->bloomThreshold : -1.0f;
    SDL_Log("p9: working PostProc reset from film_16mm.pp: %s (bloom threshold %.2f)", pp16mm_ ? "found" : "not found", double(ppThreshold_));
    // Sub-files draw with their owners (greenscreen.milo with the scenes).
    for (const auto* m : {&venueDirs_, &sceneDirs_})
        for (const auto& [n, d] : *m)
            for (const scene::Directory* r : dirsOf(d))
                if (r != d) owners_[r].push_back(d);
    // song.anim (spec 3.3): every keyset targets P9Director.
    if (songMilo)
        if (const scene::Object* a = songMilo->root().find("song.anim")) {
            std::vector<rbprop::KeySet> sets;
            const bool ok = rbprop::parse(a->record, sets);
            for (auto& k : sets) sets_.push_back({k.prop, std::move(k), -2});
            SDL_Log("p9: song.anim %zu keysets%s", sets_.size(), ok ? "" : " (partial read)");
            if (envOn("GD09_P9KEYLOG"))
                for (const auto& st : sets_) {
                    std::string ks;
                    for (size_t j = 0; j < st.keys.keys.size() && j < 6; ++j)
                        ks += " " + std::to_string(int(st.keys.keys[j].frame)) + ":" + (st.keys.type == 0 ? std::to_string(st.keys.keys[j].v[0]) : st.keys.keys[j].name);
                    SDL_Log("p9: keyset %s type %d interp %d keys %zu:%s", st.prop.c_str(), st.keys.type, st.keys.interp, st.keys.keys.size(), ks.c_str());
                }
        }
    // Historical: the venue dir is current at once (spec 2.2 step 5).
    // Dreamscape: the first abbeyroad minivenue (find_first_abbeyroad), else the first venue after greenscreendir.
    const scene::Directory* start = nullptr;
    if (!dream_) {
        if (auto it = venueDirs_.find(plan_.venue); it != venueDirs_.end()) start = it->second;
    } else {
        for (const auto& v : plan_.venues)
            if (v.find("abbeyroad") != std::string::npos && venueDirs_.count(v)) {
                start = venueDirs_[v];
                break;
            }
        if (!start)
            for (const auto& v : plan_.venues)
                if (v != "greenscreendir" && venueDirs_.count(v)) {
                    start = venueDirs_[v];
                    break;
                }
    }
    // gd09 C16 (r9 4.4): the camera seed, per session (net_random_seed);
    // GD09_CAMSEED=<n> fixes it for tests and audits.
    if (const char* cs = SDL_getenv("GD09_CAMSEED")) camSeed_ = uint32_t(std::strtoul(cs, nullptr, 0));
    else camSeed_ = std::random_device{}();
    SDL_Log("p9: camera seed %u", camSeed_);
    setCurrentDir(start);
}

scene::Object* Director::findLocal(const scene::Directory* dir, const std::string& name) const {
    if (!dir) return nullptr;
    // Directory::find also reaches the linked dirs (the other milos of the
    // world); the dir's own objects, inline dirs and sub-files come first.
    std::function<scene::Object*(const scene::Directory*)> local = [&](const scene::Directory* d) -> scene::Object* {
        if (scene::Object* o = d->get(name)) return o;
        for (const auto& [owner, sd] : d->subdirs)
            if (scene::Object* o = local(sd.get())) return o;
        return nullptr;
    };
    for (const scene::Directory* r : dirsOf(dir))
        if (scene::Object* o = local(r)) return o;
    return nullptr;
}

const scene::EventTrigger* Director::findTrig(const scene::Directory* dir, const std::string& name) const {
    scene::Object* o = findLocal(dir, name);
    return o ? o->as<scene::EventTrigger>() : nullptr;
}

void Director::shuffle(std::vector<const scene::CamShot*>& v) const {
    // r9 4.4: re-seeded for every category; for i: j = i + rnd mod (n - i), swap.
    LaggedXor g(camSeed_);
    const int n = int(v.size());
    for (int i = 0; i < n; ++i) std::swap(v[size_t(i)], v[size_t(g.range(i, n))]);
}

void Director::shotOver(const scene::CamShot& s) {
    static const bool legacy = envOn("GD09_P9SHOTOVER_LEGACY");
    if (legacy) {
        shotDirty_ = true;
        return;
    }
    const auto* b = dynamic_cast<const scene::BandCamShot*>(&s);
    const std::string cat = b ? b->category : std::string();
    if (cat == "OUTRO_MULTI") category_ = cat, shotDirty_ = true;
    else if (cat == "INTRO_VENUE") shotDirty_ = true;
    // LOSE / WIN / OUTRO_VENUE: game_outro (the App's game-over path); others hold.
}

std::string Director::currentDirName() const {
    if (activeScene_ && currentDir_ == activeScene_) return "greenscreen";
    return currentDir_ ? currentDir_->name : std::string();
}

// A dir and its own sub-files (a scene's ../greenscreen.milo), however they were first loaded.
std::vector<const scene::Directory*> Director::dirsOf(const scene::Directory* dir) const {
    std::vector<const scene::Directory*> roots{dir};
    std::string curPath;
    for (const auto& p : venue_.parts())
        if (&p.milo->root() == dir) curPath = p.path;
    const auto* own = dir->self ? dir->self->as<scene::DirObj>() : nullptr;
    if (own && !curPath.empty())
        for (const std::string& sub : own->objectDir.subdirs) {
            const std::string sp = scene::findMiloRelative(venue_.data(), curPath, sub);
            for (const auto& p : venue_.parts())
                if (p.path == sp && std::find(roots.begin(), roots.end(), &p.milo->root()) == roots.end()) roots.push_back(&p.milo->root());
        }
    return roots;
}

void Director::setCurrentDir(const scene::Directory* d) {
    if (!d || d == currentDir_) return;
    currentDir_ = d;
    waypoints_ = nullptr;
    for (const scene::Directory* r : dirsOf(d))
        r->forEach([&](scene::Object& o) {
            if (!waypoints_) waypoints_ = o.as<scene::P9WaypointConfiguration>();
        });
    shotDirty_ = true;
    ++placement_;
    // gd09 C8 [Q]: a dreamscape song without dream_outfit keys (Hello Goodbye:
    // none) still opens in Abbey Road in the members' studio clothes and
    // moves to the dream scenes in the dream ones (xref 20_song_hellogoodbye_7
    // against _1.._6): each scene change re-runs 5.2 with the empty symbol
    // (historical in abbeyroad, dream elsewhere). GD09_P9DREAMSCENE_LEGACY=1: only the keys.
    static const bool sceneLegacy = SDL_getenv("GD09_P9DREAMSCENE_LEGACY") != nullptr;
    // gd09 C9 (r6 6.1, reconciling C8's rule): every dir change sets the
    // pending flag and keeps the stored symbol (empty by default, else the
    // last dream_outfit key's), so a song without keys still gets historical
    // in abbeyroad and dream elsewhere. GD09_P9DREAMPEND_LEGACY=1: C8's rule
    // (only songs without dream_outfit keys, the symbol reset to empty).
    static const bool pendLegacy = SDL_getenv("GD09_P9DREAMPEND_LEGACY") != nullptr;
    if (pendLegacy) {
        if (dream_ && !sceneLegacy && std::none_of(sets_.begin(), sets_.end(), [](const auto& k) { return k.prop == "dream_outfit"; })) setDreamOutfit("");
    } else if (dream_ && !sceneLegacy) {
        dreamPending_ = true;
    }
    // gd09 C9 (r6 1.2 step 1): each member's environ is `<m>.env` of the new
    // current dir (and its sub-dirs / sub-files), null when absent, on every
    // dir change (venue, minivenue and scene alike). GD09_P9MEMBERENV_LEGACY=1: none.
    static const bool envLegacy = SDL_getenv("GD09_P9MEMBERENV_LEGACY") != nullptr;
    memberEnvs_.clear();
    if (!envLegacy) {
        std::string found;
        for (const char* m : kMembers) {
            const scene::Environ* e = nullptr;
            // gd09 C16 (r9 3.2): the dir and its own sub-files first, never
            // the linked scene milos (Lucy's abbeyroad01 george.env, not the
            // greenscreen scenes'). GD09_P9ENVLOCAL_LEGACY=1: Directory::find per root.
            static const bool localLegacy = envOn("GD09_P9ENVLOCAL_LEGACY");
            if (!localLegacy) {
                if (scene::Object* o = findLocal(d, std::string(m) + ".env")) e = o->as<scene::Environ>();
            } else
                for (const scene::Directory* r : dirsOf(d))
                    if (!e) e = r->find<scene::Environ>(std::string(m) + ".env");
            memberEnvs_[m] = e;
            if (e && envOn("GD09_ENVKEYLOG")) SDL_Log("p9: member env %s@%zu", e->name.c_str(), size_t(reinterpret_cast<uintptr_t>(e)));
            found += std::string(" ") + m + (e ? "=" + e->name : "=-");
        }
        ++envGen_;
        SDL_Log("p9: member envs in %s:%s", d->name.c_str(), found.c_str());
    }
    // gd09 C16 (r9 0 / 1.2): the start trigger. Reset the previous one, then
    // fire the dir's custom_start_trigger when the dir is of type venue, else
    // ns_start.trig in the dir and its sub-files. GD09_P9STARTTRIG_LEGACY=1: none.
    static const bool startLegacy = envOn("GD09_P9STARTTRIG_LEGACY");
    std::string dtype, custom;
    if (const auto* own = d->self ? d->self->as<scene::DirObj>() : nullptr) {
        dtype = own->header.type;
        if (own->header.hasProps)
            for (const auto& kv : own->header.props.children)
                if (kv.children.size() > 1 && kv.children[0].str == "custom_start_trigger") custom = kv.children[1].str;
    }
    if (!startLegacy) {
        const scene::EventTrigger* t = nullptr;
        if (dtype == "venue" && !custom.empty()) t = findTrig(d, custom);
        if (!t) t = findTrig(d, "ns_start.trig");
        if (!startPending_) startReset_ = startTrig_;
        startTrig_ = t, startPending_ = true;
        SDL_Log("p9: start trigger of %s (type '%s'%s%s): %s", d->name.c_str(), dtype.c_str(), custom.empty() ? "" : ", custom ", custom.c_str(),
                t ? t->name.c_str() : "none");
        flushStartTrigger();  // C23: at once (the App's handler fires it)
    }
    SDL_Log("p9: current dir %s (%s)", d->name.c_str(), waypoints_ ? waypoints_->name.c_str() : "no waypoints");
}

void Director::flushStartTrigger() {
    static const bool orderLegacy = envOn("GD09_STARTTRIGORDER_LEGACY");
    if (orderLegacy || !startPending_ || !onStartTrigger) return;
    if (!onStartTrigger(startTrig_, startReset_)) return;  // no world yet: stays pending
    startPending_ = false, startReset_ = nullptr;
}

scene::Object* Director::findInCurrent(const std::string& name) const {
    if (!currentDir_) return nullptr;
    for (const scene::Directory* r : dirsOf(currentDir_))
        if (scene::Object* o = r->find(name)) return o;
    return nullptr;
}

bool Director::drawsPart(const scene::Directory* d) const {
    if (!d) return true;
    const bool isVenueDir = std::any_of(venueDirs_.begin(), venueDirs_.end(), [&](const auto& e) { return e.second == d; });
    const bool isSceneDir = std::any_of(sceneDirs_.begin(), sceneDirs_.end(), [&](const auto& e) { return e.second == d; });
    if (!isVenueDir && !isSceneDir) {
        auto it = owners_.find(d);
        if (it == owners_.end()) return true;  // chars, the song
        return std::any_of(it->second.begin(), it->second.end(), [&](const scene::Directory* o) { return drawsPart(o); });
    }
    // Development aid: GD09_P9NOSCENE=1 leaves the scene dirs out (the greenscreen alone).
    static const bool noScene = SDL_getenv("GD09_P9NOSCENE") != nullptr;
    if (noScene && isSceneDir) return false;
    if (d == currentDir_) return true;
    // Dreamscape: the greenscreen backdrop draws with a scene (spec 2.4 "what is drawn").
    if (d == backdrop_ && activeScene_ && currentDir_ == activeScene_) return true;
    return false;
}

int Director::keyAt(const rbprop::KeySet& k, float frame) const {
    int idx = -1;
    for (size_t i = 0; i < k.keys.size(); ++i)
        if (k.keys[i].frame <= frame) idx = int(i);
        else break;
    return idx;
}

void Director::applySceneTrigger(const std::string& name) {
    if (!dream_) return;  // the setter ignores it outside dreamscape (spec 3.6)
    const size_t us = name.find('_');
    const std::string dir = us == std::string::npos ? name : name.substr(0, us);
    if (auto it = venueDirs_.find(dir); it != venueDirs_.end()) {
        activeScene_ = nullptr;
        setCurrentDir(it->second);
    } else if (auto jt = sceneDirs_.find(dir); jt != sceneDirs_.end()) {
        activeScene_ = jt->second;
        setCurrentDir(jt->second);
    } else {
        SDL_Log("p9: scenetrigger %s: no dir %s", name.c_str(), dir.c_str());
    }
    // r5 spec 6.1 step 3: reset the previous trigger, fire `<trigger>.trig`
    // in the new current dir. GD09_SCENETRIG_LEGACY=1: not fired, as before.
    static const bool trigLegacy = envOn("GD09_SCENETRIG_LEGACY");
    if (trigLegacy || us == std::string::npos || !onTrigger) return;
    const std::string trig = name.substr(us + 1) + ".trig";
    onTrigger(currentDir_, trig, lastTrig_, lastTrigDir_);
    lastTrig_ = trig, lastTrigDir_ = currentDir_;
}

std::string Director::firstAbbeyroad() const {
    for (const auto& v : plan_.venues)
        if (v.find("abbeyroad") != std::string::npos && venueDirs_.count(v)) return v;
    return {};
}

void Director::update(double songSeconds) {
    static const bool shotLog = envOn("GD09_SHOTLOG");
    const float frame = float(std::max(1e-6, songSeconds * 30.0));
    // r5 spec 8: the forced PostProc's blend (blend += dt x rate).
    const float dt = lastSeconds_ < 0 ? 0.0f : float(std::max(0.0, songSeconds - lastSeconds_));
    lastSeconds_ = songSeconds;
    flushStartTrigger();  // C23: the initial dir's, before any key of this frame
    if (force_ && forceBlend_ < 1) forceBlend_ = std::min(1.0f, forceBlend_ + dt * forceRate_);
    if (disabled_) {
        if (shotDirty_ && !category_.empty()) {
            shotDirty_ = false;
            if (const scene::CamShot* s = pick(category_)) pending_ = s;
        }
        return;
    }
    static const bool keysLegacy = envOn("GD09_P9KEYS_LEGACY");
    for (Set& s : sets_) {
        const rbprop::KeySet& k = s.keys;
        const int i = keyAt(k, frame);
        if (s.prop == "postproc" && ppOverride_) continue;
        if (s.prop == "postproc") {
            // postproc_interp(from, to, t) [I: t linear between the two keys' frames].
            auto ppOf = [&](int j) -> const scene::PostProc* {
                if (j < 0 || j >= int(k.keys.size())) return nullptr;
                return venue_.find<scene::PostProc>(k.keys[size_t(j)].name);
            };
            static const bool interpLegacy = envOn("GD09_PPINTERP_LEGACY");
            // gd09 C22 (r14 1) [C]: the keyset's interp handler always
            // cross-fades key i into key i + 1 by the linear fraction,
            // whatever the keyset's interpolation flag (0 on every Beatles
            // keyset): Within You's black -> grey -> colour ramps, Hello
            // Goodbye's bright.pp flashes decaying, Yellow Submarine's white
            // fading out. GD09_PPBLEND_LEGACY=1: C9's step for interp 0
            // (key i held until the next key).
            static const bool stepC9 = envOn("GD09_PPBLEND_LEGACY");
            // gd09 C23 (r15 section 2) [C]: before the first key the working
            // PostProc is the reset's copy of film_16mm.pp (from and to).
            // GD09_PPTHRESH_LEGACY=1: the first key's (C9).
            static const bool stickyLegacy = envOn("GD09_PPTHRESH_LEGACY");
            if (i < 0 && pp16mm_ && !stickyLegacy) {
                ppFrom_ = ppTo_ = pp16mm_, ppT_ = 1;
            } else if (i < 0) {
                ppFrom_ = ppTo_ = ppOf(0), ppT_ = 1;
            } else if (interpLegacy || i + 1 >= int(k.keys.size()) || (k.interp == 0 && stepC9)) {
                ppFrom_ = ppTo_ = ppOf(i), ppT_ = 1;
            } else {
                ppFrom_ = ppOf(i), ppTo_ = ppOf(i + 1);
                const float f0 = k.keys[size_t(i)].frame, f1 = k.keys[size_t(i + 1)].frame;
                ppT_ = f1 > f0 ? std::clamp((frame - f0) / (f1 - f0), 0.0f, 1.0f) : 1.0f;
            }
            if (shotLog && i != s.last) {
                s.last = i;
                SDL_Log("p9: postproc key %d at frame %.1f: %s -> %s", i, double(frame), ppFrom_ ? ppFrom_->name.c_str() : "-", ppTo_ ? ppTo_->name.c_str() : "-");
            }
            continue;
        }
        if (k.type == 0 && onKey && !keysLegacy && !k.keys.empty()) {
            // Float keys (face_weight_<m>, lookat_<m>, sing_<m>): the value
            // between the two keys [I: linear for every interpolation].
            float val;
            if (i < 0) val = k.keys.front().v[0];
            else if (i + 1 >= int(k.keys.size())) val = k.keys.back().v[0];
            else {
                const auto& a = k.keys[size_t(i)];
                const auto& b = k.keys[size_t(i + 1)];
                const float t = b.frame > a.frame ? std::clamp((frame - a.frame) / (b.frame - a.frame), 0.0f, 1.0f) : 1.0f;
                val = k.interp == 0 ? a.v[0] : a.v[0] + (b.v[0] - a.v[0]) * t;
            }
            onKey(s.prop, std::string(), val);
            continue;
        }
        if (i == s.last || i < 0) continue;
        s.last = i;
        const std::string& v = k.keys[size_t(i)].name;
        if (s.prop == "shot") {
            category_ = v;
            shotDirty_ = true;
            if (shotLog) SDL_Log("p9: shot key %s at frame %.1f", v.c_str(), double(frame));
        } else if (s.prop == "configuration") {
            const uint32_t b = configurationBit(v);
            if (shotLog) SDL_Log("p9: configuration %s (%u) at frame %.1f", v.c_str(), b, double(frame));
            // gd09 C16 (r9 4.5): no cut; the waypoints apply at the next cut.
            // GD09_P9CONFIGCUT_LEGACY=1: a cut and the re-placement at once.
            static const bool cfgLegacy = envOn("GD09_P9CONFIGCUT_LEGACY");
            if (b && b != config_) {
                config_ = b;
                if (cfgLegacy) shotDirty_ = true, ++placement_;
                else configDirty_ = true;
            }
        } else if (s.prop == "scenetrigger") {
            applySceneTrigger(v);
        } else if (s.prop == "dream_outfit") {
            setDreamOutfit(v);
        } else if (onKey && !keysLegacy && k.type != 0) {
            onKey(s.prop, v, 0);
        }
    }
    if (shotDirty_ && !category_.empty()) {
        shotDirty_ = false;
        if (const scene::CamShot* s = pick(category_)) pending_ = s;
    }
}

int Director::slot() const {
    uint32_t bit = config_;
    if (!bit && waypoints_) bit = waypoints_->configuration;
    if (bit && (bit & (bit - 1)) == 0) {
        int i = 0;
        while (!(bit & 1u)) bit >>= 1, ++i;
        return i;
    }
    return int(bit);  // [I: the default may be stored as an index]
}

const scene::CamShot* Director::takeShot() {
    const scene::CamShot* s = pending_;
    pending_ = nullptr;
    if (s) current_ = s, ++cuts_;
    // r9 4.1: a cut applies a pending configuration (the members re-placed).
    if (s && configDirty_) configDirty_ = false, ++placement_;
    return s;
}

const scene::CamShot* Director::pick(const std::string& cat) {
    if (plan_.venue == "blank" || !currentDir_) return nullptr;
    // The category's ordered list in the current dir (and the sub-files it loaded).
    // gd09 C9 (r6 2.2): in a scene the camera manager's source is the
    // director's greenscreen dir, not the scene dir [C]. GD09_P9GSSHOTS_LEGACY=1: the scene's.
    static const bool gsLegacy = envOn("GD09_P9GSSHOTS_LEGACY");
    const scene::Directory* src = currentDir_;
    if (!gsLegacy && activeScene_ && currentDir_ == activeScene_ && backdrop_) src = backdrop_;
    const std::string key = src->name + "/" + cat;
    auto it = order_.find(key);
    if (it == order_.end()) {
        std::vector<const scene::CamShot*> v;
        for (const scene::Directory* d : dirsOf(src))
            d->forEach([&](scene::Object& o) {
                if (auto* c = o.as<scene::BandCamShot>(); c && c->category == cat && !c->keyframes.empty()) v.push_back(c);
            });
        // gd09 C16 (r9 4.4): each list shuffled once with the camera seed.
        // GD09_P9SHUFFLE_LEGACY=1: file order.
        static const bool shufLegacy = envOn("GD09_P9SHUFFLE_LEGACY");
        if (!shufLegacy) shuffle(v);
        it = order_.emplace(key, std::move(v)).first;
    }
    auto& list = it->second;
    static const bool pickLegacy = envOn("GD09_P9PICK_LEGACY");
    // r9 4.3 step 6: nothing passed (or an empty category): the first CamShot
    // of the source dir and its sub-files, any category, unchecked, that is
    // not the current shot.
    auto fallback = [&]() -> const scene::CamShot* {
        const scene::CamShot* f = nullptr;
        for (const scene::Directory* d : dirsOf(src))
            d->forEach([&](scene::Object& o) {
                if (auto* c = o.as<scene::CamShot>(); c && !f && c != current_ && !c->keyframes.empty()) f = c;
            });
        if (envOn("GD09_SHOTLOG")) SDL_Log("p9: %s: nothing passed, fallback %s", cat.c_str(), f ? f->name.c_str() : "-");
        return f;
    };
    if (list.empty()) {
        static int missing = 0;
        if (++missing <= 20) SDL_Log("p9: no %s shot in %s", cat.c_str(), src->name.c_str());
        // gd09 C8 [Q]: game_win_camera's OUTRO_FINALE / OUTRO_VENUE / WIN, in
        // that order: a venue without an outro shot (cavern) takes WIN, the
        // simplest reading. GD09_P9WINFALLBACK_LEGACY=1: none (the last shot stays).
        static const bool fbLegacy = SDL_getenv("GD09_P9WINFALLBACK_LEGACY") != nullptr;
        if (!fbLegacy && (cat == "OUTRO_FINALE" || cat == "OUTRO_VENUE")) return pick(cat == "OUTRO_FINALE" ? "OUTRO_VENUE" : "WIN");
        // Gameplay categories fall back too; the game-over ones keep the old shot.
        if (!pickLegacy && cat != "WIN" && cat != "LOSE" && cat != "OUTRO_VENUE" && cat != "OUTRO_FINALE") return fallback();
        return nullptr;
    }
    const bool special = cat.rfind("dc_", 0) == 0 || cat == "WIN" || cat == "LOSE" || cat == "INTRO_VENUE" || cat == "OUTRO_VENUE" ||
                         cat == "OUTRO_MULTI" || cat == "OUTRO_FINALE";
    const uint32_t curFlags = current_ ? current_->p9Flags : 0;
    const uint32_t facing = special ? 0xF000u : (~(curFlags & 0xF000u) & 0xF000u);
    static const bool filterLegacy = envOn("GD09_P9FILTER_LEGACY");
    // gd09 C9 (r6 2.2): the camera manager's find also needs the shot's
    // "crowd ok": every crowd the shot names must have loaded [I: a crowd
    // that loaded is a WorldCrowd found in the shot's dir or the venue].
    // shot_ok is always TRUE in world_objects.dta. GD09_P9CROWDOK_LEGACY=1: not checked.
    static const bool crowdLegacy = envOn("GD09_P9CROWDOK_LEGACY");
    auto crowdOk = [&](const scene::CamShot* s) {
        if (crowdLegacy) return true;
        auto it = crowdOk_.find(s);
        if (it != crowdOk_.end()) return it->second;
        bool ok = true;
        for (const auto& c : s->p9Crowds) {
            if (c.crowd.empty()) continue;
            const scene::Object* o = s->dir ? s->dir->resolve(c.crowd) : nullptr;
            if (!o) o = venue_.find(c.crowd);
            if (!o || !o->as<scene::WorldCrowd>()) ok = false;
        }
        if (!ok && envOn("GD09_SHOTLOG")) SDL_Log("p9: shot %s: crowd not loaded", s->name.c_str());
        crowdOk_[s] = ok;
        return ok;
    };
    auto passes = [&](const scene::CamShot* s) {
        if (!crowdOk(s)) return false;
        if (filterLegacy) return true;
        const uint32_t f = s->p9Flags;
        // r9 4.3 step 3: a zero mask passes nothing (GD09_P9PICK_LEGACY=1: skipped).
        if (pickLegacy) {
            if (config_ && !(f & config_)) return false;
        } else if (!(f & config_)) return false;
        if (!(f & facing)) return false;
        if (dream_ && (pref_.dreamscapeCamera || !pickLegacy) && !(f & pref_.dreamscapeCamera)) return false;
        return true;
    };
    for (size_t i = 0; i < list.size(); ++i)
        if (passes(list[i])) {
            const scene::CamShot* s = list[i];
            // r9 4.3 step 5: only the chosen shot moves to the end (GD09_P9PICK_LEGACY=1:
            // it and every one skipped before it).
            if (pickLegacy) std::rotate(list.begin(), list.begin() + std::ptrdiff_t(i + 1), list.end());
            else list.erase(list.begin() + std::ptrdiff_t(i)), list.push_back(s);
            return s;
        }
    if (!pickLegacy) return fallback();
    // Nothing passed: the first acceptable (crowd ok) shot other than the current one.
    for (const scene::CamShot* s : list)
        if (s != current_ && crowdOk(s)) return s;
    for (const scene::CamShot* s : list)
        if (s != current_) return s;
    return list.front();
}

}  // namespace p9
