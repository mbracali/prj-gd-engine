// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/p9_director.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>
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
    setCurrentDir(start);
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
    SDL_Log("p9: current dir %s (%s)", d->name.c_str(), waypoints_ ? waypoints_->name.c_str() : "no waypoints");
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
    // [the trigger part, <trig>.trig, is not fired yet]
}

void Director::update(double songSeconds) {
    static const bool shotLog = envOn("GD09_SHOTLOG");
    const float frame = float(std::max(1e-6, songSeconds * 30.0));
    for (Set& s : sets_) {
        const rbprop::KeySet& k = s.keys;
        const int i = keyAt(k, frame);
        if (s.prop == "postproc") {
            // postproc_interp(from, to, t) [I: t linear between the two keys' frames].
            auto ppOf = [&](int j) -> const scene::PostProc* {
                if (j < 0 || j >= int(k.keys.size())) return nullptr;
                return venue_.find<scene::PostProc>(k.keys[size_t(j)].name);
            };
            static const bool interpLegacy = envOn("GD09_PPINTERP_LEGACY");
            if (i < 0) {
                ppFrom_ = ppTo_ = ppOf(0), ppT_ = 1;
            } else if (interpLegacy || i + 1 >= int(k.keys.size())) {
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
            if (b && b != config_) config_ = b, shotDirty_ = true, ++placement_;
        } else if (s.prop == "scenetrigger") {
            applySceneTrigger(v);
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
    return s;
}

const scene::CamShot* Director::pick(const std::string& cat) {
    if (plan_.venue == "blank" || !currentDir_) return nullptr;
    // The category's ordered list in the current dir (and the sub-files it loaded).
    const std::string key = currentDir_->name + "/" + cat;
    auto it = order_.find(key);
    if (it == order_.end()) {
        std::vector<const scene::CamShot*> v;
        for (const scene::Directory* d : dirsOf(currentDir_))
            d->forEach([&](scene::Object& o) {
                if (auto* c = o.as<scene::BandCamShot>(); c && c->category == cat && !c->keyframes.empty()) v.push_back(c);
            });
        it = order_.emplace(key, std::move(v)).first;
    }
    auto& list = it->second;
    if (list.empty()) {
        static int missing = 0;
        if (++missing <= 20) SDL_Log("p9: no %s shot in %s", cat.c_str(), currentDir_->name.c_str());
        return nullptr;
    }
    const bool special = cat.rfind("dc_", 0) == 0 || cat == "WIN" || cat == "LOSE" || cat == "INTRO_VENUE" || cat == "OUTRO_VENUE" ||
                         cat == "OUTRO_MULTI" || cat == "OUTRO_FINALE";
    const uint32_t curFlags = current_ ? current_->p9Flags : 0;
    const uint32_t facing = special ? 0xF000u : (~(curFlags & 0xF000u) & 0xF000u);
    static const bool filterLegacy = envOn("GD09_P9FILTER_LEGACY");
    auto passes = [&](const scene::CamShot* s) {
        if (filterLegacy) return true;
        const uint32_t f = s->p9Flags;
        if (config_ && !(f & config_)) return false;
        if (!(f & facing)) return false;
        if (dream_ && pref_.dreamscapeCamera && !(f & pref_.dreamscapeCamera)) return false;
        return true;
    };
    for (size_t i = 0; i < list.size(); ++i)
        if (passes(list[i])) {
            const scene::CamShot* s = list[i];
            // Round-robin: the chosen shot and every one skipped before it move to the end.
            std::rotate(list.begin(), list.begin() + std::ptrdiff_t(i + 1), list.end());
            return s;
        }
    for (const scene::CamShot* s : list)
        if (s != current_) return s;
    return list.front();
}

}  // namespace p9
