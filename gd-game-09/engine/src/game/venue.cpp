// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/venue.h"
#include "render/scene_gpu.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <stdexcept>

#include "data/game_data.h"
#include "game/song_db.h"
#include "scene/ui_styles.h"

namespace venues {

// Rock Band 2's venues: config/macros.dta's VENUES (blank_01 first, the
// port's backdrop index 1 = small_club_01, then RB2's 16 small clubs, 17
// big clubs, 11 theaters and 12 arenas), each
// world/<kind>/<venue>/gen/<venue>.milo with the kind's shared milos in
// world/<kind>/gen [C data].
const std::vector<std::string>& names() {
    static const std::vector<std::string> v = [] {
        std::vector<std::string> out{"blank_01"};
        auto add = [&](const char* kind, int n) {
            for (int i = 1; i <= n; ++i) out.push_back(std::string(kind) + (i < 10 ? "_0" : "_") + std::to_string(i));
        };
        add("small_club", 16), add("big_club", 17), add("theater", 11), add("arena", 12);
        return out;
    }();
    return v;
}

// macros.dta VIDEO_VENUES (video_01 .. video_04): the music-video venues
// (world/video/<v>), picked only through a song's (video_venues ...) [C data].
const std::vector<std::string>& videoNames() {
    static const std::vector<std::string> v{"video_01", "video_02", "video_03", "video_04"};
    return v;
}

bool isVideo(const std::string& venue) { return std::find(videoNames().begin(), videoNames().end(), venue) != videoNames().end(); }

bool known(const std::string& venue) {
    return std::find(names().begin(), names().end(), venue) != names().end() || isVideo(venue);
}

const char* suffix(VenueVariant v) { return v == VenueVariant::Mp ? "_mp" : v == VenueVariant::Coop ? "_coop" : ""; }
const char* variantName(VenueVariant v) { return v == VenueVariant::Mp ? "mp" : v == VenueVariant::Coop ? "coop" : "sp"; }

// RB has one milo per venue (no _mp / _coop variants on the disc) [C data].
std::string worldMilo(const std::string& venue, VenueVariant v) {
    (void)v;
    const size_t us = venue.rfind('_');
    const std::string kind = us == std::string::npos ? venue : venue.substr(0, us);
    return "world/" + kind + "/" + venue + "/gen/" + venue + ".milo_xbox";
}

std::string careerTier(const GameData& data, const std::string& song) {
    static ::DataNode campaign;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        try {
            campaign = scene::loadPlainDta(data, "config/campaign.dta");
        } catch (const std::exception& e) {
            SDL_Log("venue: config/campaign.dta: %s", e.what());
        }
    }
    const ::DataNode* order = campaign.find("order");
    if (!order) return {};
    for (size_t k = 1; k < order->children.size(); ++k) {
        const ::DataNode& t = order->children[k];
        if (!t.isList() || t.children.empty()) continue;
        for (size_t s = 1; s < t.children.size(); ++s)
            if (t.children[s].isText() && t.children[s].s == song) return t.children[0].s;
    }
    return {};
}

// A venue for the song. RB2's quickplay (modes.dta: (use_video_venues_from_songs
// TRUE), macros.dta kVideoVenueProbability 0.5): half the plays go to one of
// the song's (video_venues ...) (We Got the Beat: video_02), the others to
// one of VENUES [C data; I: how {random_venue} combines them]. Without the
// menus the pick is fixed per song (a hash of its id), so a song always
// plays in the same place; pickQuickplay() draws it at random as the menus do.
static size_t songHash(const SongInfo& song) {
    size_t h = 0;
    for (char c : song.id) h = h * 31 + size_t(static_cast<unsigned char>(c));
    return h;
}

static std::string pick(const SongInfo& song, double r01, size_t n) {
    if (known(song.venue)) return song.venue;
    if (!song.videoVenues.empty() && r01 < 0.5) {
        const std::string& v = song.videoVenues[n % song.videoVenues.size()];
        if (known(v)) return v;
    }
    const auto& v = names();
    return v[1 + n % (v.size() - 1)];
}

std::string forSong(const GameData& data, const SongInfo& song) {
    (void)data;
    const size_t h = songHash(song);
    return pick(song, double((h >> 7) & 1023) / 1024.0, h);
}

std::string pickQuickplay(const GameData& data, const SongInfo& song) {
    (void)data;
    // The walks: GD09_QP_VIDEO=1 always the song's video venue (if it has
    // one), GD09_QP_VIDEO=video_0N that music-video venue.
    const char* forceVideo = SDL_getenv("GD09_QP_VIDEO");
    if (forceVideo && isVideo(forceVideo)) return forceVideo;
    const bool video = forceVideo && *forceVideo == '1';
    return pick(song, video ? 0.0 : double(SDL_randf()), size_t(SDL_rand(1 << 30)));
}

std::string fromEnv() {
    const char* v = SDL_getenv("GD09_VENUE");
    return v && known(v) ? std::string(v) : std::string();
}

}  // namespace venues

Venue::Venue(const GameData& data, std::string name, VenueVariant variant, const std::string& language)
    : data_(data), name_(std::move(name)), language_(language), variant_(variant),
      library_(std::make_unique<scene::MiloLibrary>(data)) {
    const std::string path = venues::worldMilo(name_, variant_);
    if (!data_.exists(path)) throw std::runtime_error("no venue " + path);
    loadChain(path, "", 0);
    // The game's character bank (config/bankreport.dta's configuration
    // `game`: venue_banks game_bank character_bank, the last
    // char/shared/guitar_smashing_sounds: gtr_smash1..3, which the
    // characters' win clips play, {gtr_smash1 play}) [C data]; loaded with
    // the venue, its objects found as the venue's [I: the bank loader's].
    // Rock Band 2's disc has no such milo (no char/shared/ at all; the
    // bank list is RB1's), so it loads only where it exists (GAP-030: every
    // song logged "File not in archive").
    if (const std::string smash = scene::miloArkPath("char/shared/guitar_smashing_sounds.milo"); data_.exists(smash)) loadChain(smash, path, 1);
    for (size_t i = 0, n = parts_.size(); i < n; ++i) loadProxies(*parts_[i].milo, 0);
    // The chain's directories find each other's objects (FindObject
    // searches sub-directories): each links every other one, in chain order.
    for (const auto& p : parts_) {
        auto& linked = p.milo->root().linked;
        linked.clear();
        for (const auto& q : parts_)
            if (q.milo != p.milo) linked.push_back(&q.milo->root());
    }
    // Rock Band's WorldDir overrides (SyncProperty RB 0x82289DC8:
    // hide_overrides, mat_overrides; applied by the load, 0x8228B6C8 ->
    // 0x822870D8) [C data; I: the order]: a variant's own record names the
    // meshes that take its materials (arena_geom's stage draws with the
    // placeholder temp.mat otherwise) and the objects it hides.
    for (const auto& p : parts_) {
        const scene::Directory& root = p.milo->root();
        auto* self = root.self ? root.self->as<scene::DirObj>() : nullptr;
        if (!self || !self->hasWorld) continue;
        for (const auto& [meshName, matName] : self->world.matOverrides)
            if (auto* mesh = root.find<scene::Mesh>(meshName) ? root.find<scene::Mesh>(meshName) : root.find<scene::Mesh>(meshName + ".mesh"))
                mesh->mat = matName.find('.') == std::string::npos ? matName + ".mat" : matName;
        for (const std::string& hide : self->world.subdirHides)
            if (scene::Object* o = root.find(hide))
                if (auto* d = const_cast<scene::Draw*>(gfx::drawOf(o))) d->showing = false;
        if (SDL_getenv("GD09_HUELOG")) {
            SDL_Log("huelog %s: %zu preset pairs, list160 %zu list174 %zu camshots %zu", p.path.c_str(), self->world.presetOverrides.size(),
                    self->world.list160.size(), self->world.list174.size(), self->world.camshots.size());
            for (const auto& [a, b] : self->world.presetOverrides) SDL_Log("huelog   pair '%s' -> '%s'", a.c_str(), b.c_str());
            for (const auto& s : self->world.list160) SDL_Log("huelog   l160 '%s'", s.c_str());
            for (const auto& s : self->world.list174) SDL_Log("huelog   l174 '%s'", s.c_str());
        }
    }
    if (SDL_getenv("GD09_HUELOG"))
        for (const auto& p : parts_)
            for (const auto& o : p.milo->root().objects)
                if (o->cls == "LightHue") {
                    std::string hex;
                    for (size_t i = 0; i < o->record.size() && i < 96; ++i) {
                        char b[4];
                        SDL_snprintf(b, sizeof b, "%02x", o->record[i]);
                        hex += b;
                    }
                    SDL_Log("huelog LightHue %s in %s: %zu bytes be %d: %s", o->name.c_str(), p.path.c_str(), o->record.size(), int(o->bigEndian), hex.c_str());
                }
}

Venue::Venue(const GameData& data, std::string name, const std::vector<std::string>& roots, const std::string& language)
    : data_(data), name_(std::move(name)), language_(language), variant_(VenueVariant::Single),
      library_(std::make_unique<scene::MiloLibrary>(data)) {
    if (roots.empty()) throw std::runtime_error("no world for venue " + name_);
    for (size_t i = 0; i < roots.size(); ++i) loadChain(roots[i], std::string(), i ? 1 : 0);
    for (size_t i = 0, n = parts_.size(); i < n; ++i) loadProxies(*parts_[i].milo, 0);
    for (const auto& p : parts_) {
        auto& linked = p.milo->root().linked;
        linked.clear();
        for (const auto& q : parts_)
            if (q.milo != p.milo) linked.push_back(&q.milo->root());
    }
    for (const auto& p : parts_) {
        const scene::Directory& root = p.milo->root();
        auto* self = root.self ? root.self->as<scene::DirObj>() : nullptr;
        if (!self || !self->hasWorld) continue;
        for (const auto& [meshName, matName] : self->world.matOverrides)
            if (auto* mesh = root.find<scene::Mesh>(meshName) ? root.find<scene::Mesh>(meshName) : root.find<scene::Mesh>(meshName + ".mesh"))
                mesh->mat = matName.find('.') == std::string::npos ? matName + ".mat" : matName;
        for (const std::string& hide : self->world.subdirHides)
            if (scene::Object* o = root.find(hide))
                if (auto* d = const_cast<scene::Draw*>(gfx::drawOf(o))) d->showing = false;
    }
}

void Venue::loadChain(const std::string& path, const std::string& from, int depth) {
    if (depth > 8) {
        problems_.push_back(path + ": sub-directories nested too deep");
        return;
    }
    for (const auto& p : parts_)
        if (p.path == path) return;  // loaded already
    scene::Milo* milo = nullptr;
    try {
        milo = &library_->load(path);
    } catch (const std::exception& e) {
        if (depth == 0) throw;
        problems_.push_back(e.what());
        return;
    }
    parts_.push_back({path, milo, from});
    const auto* own = milo->root().self ? milo->root().self->as<scene::DirObj>() : nullptr;
    if (!own) return;
    for (std::string sub : own->objectDir.subdirs) {
        // The per-language folder (stone's ../eng/starmessage.milo).
        if (size_t i = sub.find("/eng/"); i != std::string::npos) sub.replace(i, 5, "/" + language_ + "/");
        const std::string p = scene::findMiloRelative(data_, path, sub);
        if (!data_.exists(p)) {
            problems_.push_back(path + ": sub-directory " + sub + " -> " + p + " is missing");
            continue;
        }
        loadChain(p, path, depth + 1);
    }
}

void Venue::loadProxies(scene::Milo& milo, int depth) {
    if (depth > 4) return;
    for (const auto& o : milo.root().objects) {
        const auto* d = o->as<scene::DirObj>();
        if (!d || d->own || d->objectDir.proxyFile.empty() || d->objectDir.inlineProxy == 1 || d->objectDir.inlineProxy == 2) continue;
        const std::string p = scene::findMiloRelative(data_, milo.path(), d->objectDir.proxyFile);
        scene::Milo* m = nullptr;
        try {
            m = &library_->load(p);
        } catch (const std::exception& e) {
            problems_.push_back(milo.path() + ": proxy " + d->name + ": " + e.what());
            continue;
        }
        proxies_.push_back({d, m, p});
        if (std::find(uniqueProxyMilos_.begin(), uniqueProxyMilos_.end(), m) == uniqueProxyMilos_.end()) {
            uniqueProxyMilos_.push_back(m);
            loadProxies(*m, depth + 1);
        }
    }
}

const scene::DirObj* Venue::worldDir() const {
    const auto& self = world().root().self;
    return self ? self->as<scene::DirObj>() : nullptr;
}

const Venue::Proxy* Venue::proxyOf(const scene::Object* o) const {
    for (const auto& p : proxies_)
        if (p.object == o) return &p;
    return nullptr;
}

scene::Object* Venue::findDeep(const std::string& name) const {
    if (scene::Object* o = find(name)) return o;
    for (const auto& p : parts_)
        if (scene::Object* o = p.milo->root().find(name)) return o;
    for (const scene::Milo* m : uniqueProxyMilos_)
        if (scene::Object* o = m->root().find(name)) return o;
    return nullptr;
}

scene::Object* Venue::find(const std::string& name) const {
    for (const auto& p : parts_)
        if (scene::Object* o = p.milo->root().get(name)) return o;
    for (const scene::Milo* m : uniqueProxyMilos_)
        if (scene::Object* o = m->root().get(name)) return o;
    return nullptr;
}
