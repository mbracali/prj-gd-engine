// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Rock Band's meta game, wave 02 (GD09-009): the profile (characters,
// bands, money, the tours' progress), the Solo Tour and the Band World
// Tour as RB's ui/tour*.dta scripts drive them.
//
// [C data] what comes from the disc: the tour blocks of config/band.dta
// (tour (solo (towns <town> <venue> <event> ...)) (band (tiers ...)
// (world ...) (buzz ...) (hints ...))), every event's songs, rewards,
// requirements and outfit unlocks, the hints' conditions and screens, the
// songs' ranks (songs.dtb). The messages and what the scripts do with them
// were listed from the scripts (docs/tour_and_shop.md).
// [C] the tours' rules read in the XEX (DECISIONS D75): the Solo Tour's
// TourCharLocal (songs from SongMgr's ranked lists, open events and towns,
// bonus unlocks), the Band World Tour's buzz and fans.
// [I] what the port still decides (D67, D75): a tier is the town of the
// same order in (world ...) (RB's 0x823FCED8 not re-read); fame is the
// stars earned; a band event is unlocked when its (fame (town N) (world M))
// and buzz are met; the band towns' own events (tour/<town>.dta) are not
// loaded.
#include "ui/rb_meta.h"
#include "ui/rb_char_preview.h"
#include "ui/rb_multifocus.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <ctime>
#include <random>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <sstream>

#include "data/dta.h"
#include "data/game_data.h"
#include "data/json.h"
#include "char/char_objects.h"
#include "char/patch.h"
#include "scene/milo.h"
#include "scene/world_objects.h"
#include "render/ui_view.h"
#include "game/camera_director.h"
#include "char/character.h"
#include "game/band.h"
#include "game/song_db.h"
#include "platform/paths.h"
#include "ui/natives.h"
#include "ui/ui_host.h"
#include "ui/ui_manager.h"
#include "ui/ui_objects.h"

namespace ui {

namespace {

std::string sArg(const std::vector<Value>& a, size_t i) {
    if (i >= a.size()) return {};
    if (a[i].type == Value::Type::Object && a[i].object) return a[i].object->name();
    return a[i].str();
}
int iArg(const std::vector<Value>& a, size_t i, int def = 0) { return i < a.size() && a[i].isNumber() ? a[i].integerValue() : def; }
std::string text(const DataNode* n, size_t i = 1) { return n && n->children.size() > i && n->children[i].isText() ? n->children[i].s : std::string(); }
int num(const DataNode* n, size_t i = 1, int def = 0) {
    if (!n || n->children.size() <= i) return def;
    const DataNode& c = n->children[i];
    return c.type == DataNode::Type::Int ? c.i : c.type == DataNode::Type::Float ? int(c.f) : def;
}
// A (key TRUE|FALSE|n) flag: a number's non-zero, TRUE; `def` without one.
bool flag(const DataNode* n, bool def) {
    if (!n || n->children.size() < 2) return def;
    const DataNode& c = n->children[1];
    if (c.type == DataNode::Type::Int) return c.i != 0;
    if (c.type == DataNode::Type::Float) return c.f != 0;
    return c.isText() ? c.s != "FALSE" : def;
}
// The children lists of `n` that start with a symbol (key, node).
std::vector<std::pair<std::string, const DataNode*>> entries(const DataNode* n) {
    std::vector<std::pair<std::string, const DataNode*>> v;
    if (!n) return v;
    for (size_t i = 1; i < n->children.size(); ++i) {
        const DataNode& c = n->children[i];
        if (c.isList() && !c.children.empty() && c.children[0].isText()) v.emplace_back(c.children[0].s, &c);
    }
    return v;
}
const char* const kDiffSyms[] = {"easy", "medium", "hard", "expert"};
// C26: the profile's gamertag as Rock Band 2's screens show it (the band
// list's "<gamertag>'s Bands", the band owner's row, the lobby's tag): the
// port has no Xbox profile, so its player's intro name (natives_game.cpp
// intro_name, "Player 1") [I].
std::string rbGamertag() { return "Player 1"; }

// C26: Rock Band 2's offered names (config/tour.dta (char_names
// ../ui/eng/locale_charnames.dta) ((male "Aaron" ...) (female ...)),
// (band_names ../ui/eng/locale_bandnames.dta) (("Boston" ... "Chewed-Up"
// ...) ("Byron" ... "Interface" ...))) [C data]: a rocker's one name of its
// gender's list, a band's a word of each list ("Chewed-Up Interface", the
// reference capture's) [I: the pick is random]. Empty when the data is not there.
std::string rb2OfferedName(UiManager& ui, const char* key, const std::string& gender) {
    const DataNode* boot = ui.bootTree();
    const DataNode* tour = boot ? boot->find("tour") : nullptr;
    const DataNode* ref = tour ? tour->find(key) : nullptr;
    if (!ref || ref->children.size() < 2 || !ref->children[1].isText()) return {};
    std::string path = ref->children[1].s;
    while (path.rfind("../", 0) == 0) path = path.substr(3);
    static std::map<std::string, DataNode> cache;
    auto it = cache.find(path);
    if (it == cache.end()) {
        try {
            ScriptLoader loader(ui.data());
            it = cache.emplace(path, loader.load(path)).first;
        } catch (const std::exception& e) {
            SDL_Log("rb meta: %s: %s", path.c_str(), e.what());
            return {};
        }
    }
    std::vector<const DataNode*> lists;
    for (const DataNode& c : it->second.children)
        if (c.isList()) lists.push_back(&c);
    static std::mt19937 rng{std::random_device{}()};
    auto pick = [](const DataNode& l, size_t first) -> std::string {
        if (l.children.size() <= first) return {};
        std::uniform_int_distribution<size_t> d(first, l.children.size() - 1);
        const DataNode& n = l.children[d(rng)];
        return n.isText() ? n.s : std::string();
    };
    if (std::string(key) == "char_names") {
        for (const DataNode* l : lists)
            if (!l->children.empty() && l->children[0].isText() && l->children[0].s == gender) return pick(*l, 1);
        return {};
    }
    if (lists.size() < 2) return {};
    const std::string a = pick(*lists[0], 0), b = pick(*lists[1], 0);
    return a.empty() || b.empty() ? std::string() : a + " " + b;
}

// config/scoring.dta (star_ratings (symbols (* ** *** **** ***** 66666
// 77777))) [C data]: n stars' label text (RB 0x82435678: symbols[n - 1]),
// none for 0 (as natives_game.cpp's starSymbol).
std::string starRatingText(const DataNode* boot, int stars) {
    if (stars <= 0) return {};
    std::vector<std::string> symbols{"*", "**", "***", "****", "*****", "66666", "77777"};
    if (const DataNode* sr = boot ? boot->find("star_ratings") : nullptr)
        if (const DataNode* sy = sr->find("symbols"); sy && sy->children.size() > 1) {
            symbols.clear();
            for (size_t k = 1; k < sy->children.size(); ++k) {
                const DataNode& e = sy->children[k];
                symbols.push_back(e.type == DataNode::Type::Int ? std::to_string(e.i) : e.s);
            }
        }
    return symbols[size_t(std::min<int>(stars, int(symbols.size())) - 1)];
}
// GD09_GIGROWS_LEGACY=1: the gig rows' event name only (D125).
bool makeSetlistLegacy() {
    static const bool l = SDL_getenv("GD09_MAKESETLIST_LEGACY") != nullptr;
    return l;
}

bool gigRowsLegacy() {
    static const bool l = SDL_getenv("GD09_GIGROWS_LEGACY") != nullptr;
    return l;
}

// ---------------------------------------------------------------- the data

struct TourEvent {
    std::string town, venue, name;  // the key: town/venue/name
    const DataNode* node = nullptr;
    // A Band World Tour event as a band plays it (RbMeta::bandInstances):
    // the town it is played in (GD09_BWTTOWNS_LEGACY: the swapped tier town)
    // and the data's town / venue it comes from (its locale token
    // <town>_<venue>_<name>, ui/eng/locale_events.dta) [C data].
    std::string place, dataTown, dataVenue;
    std::string key() const { return town + "/" + venue + "/" + name; }
    const std::string& where() const { return place.empty() ? town : place; }
};

// A Band World Tour town ((world (<town> (order n) (region a b) ...))) and
// the venues of its own file tour/<town>.dta ((<venue> <world> <events>...):
// the venue's kind and the venue it is played in) [C: RB 0x823FD338 /
// 0x823FDB20, the files loaded as 0x823FC400's content list].
struct BandTown {
    std::string name, region1, region2;
    int order = 0;
    std::vector<std::pair<std::string, std::string>> venues;  // kind, world
};

// A venue of a solo town with its events, and its kind (TourVenue: kTourVenueNormal 0,
// kTourVenueUnlock 1 when its events play (unlock N), kTourVenueDownload 2:
// RB 0x823FDB20) [C].
struct SoloVenue {
    std::string town, venue;
    int type = 0;
    std::vector<size_t> events;  // indices into TourData::soloEvents
};

struct TourData {
    std::vector<std::string> soloTowns, bandTowns;
    std::vector<SoloVenue> soloVenues;  // by town, in the data's order
    int initialUnlocks = 1;             // tour_solo.dta num_initial_unlock_songs (RB 0x823DC120) [C]
    int maxSong[4] = {45, 45, 45, 45};  // tour_solo.dta max_song per difficulty (RB 0x823DBED0) [C]
    std::vector<TourEvent> soloEvents, bandEvents;
    std::map<std::string, std::string> tierTown;  // band tier -> world town [I] (GD09_BWTTOWNS_LEGACY)
    // GD09-118: RB's towns. The world's towns in the data's order, the
    // tiers in theirs; bandEvents holds the tiers' events (town = the tier)
    // then the towns' own (town = the town).
    bool bwtLegacy = false;
    std::vector<BandTown> world;
    std::vector<std::string> tiers;
    std::vector<std::unique_ptr<DataNode>> townFiles;  // tour/<town>.dta, preprocessed (bandEvents point into them)
    const DataNode* solo = nullptr;
    const DataNode* band = nullptr;
    std::string hometown = "boston";
    int money = 100;
    // C26: Rock Band 2's one band tour (config/tour.dta (world #include
    // tour_world.dta): (tiers (<tier> (<group>...)...)) and (towns (<town>
    // (order n) (continent c) (venues <kind> <world> <events>...)...))) [C data].
    bool rb2 = false;
};

void loadEvents(const DataNode* towns, std::vector<std::string>& townNames, std::vector<TourEvent>& out) {
    for (const auto& [town, tn] : entries(towns)) {
        townNames.push_back(town);
        for (const auto& [venue, vn] : entries(tn))
            for (const auto& [ev, en] : entries(vn)) out.push_back({town, venue, ev, en, {}, {}, {}});
    }
}

// ------------------------------------------------------------ the profile

struct CharData {
    std::string name, gender = "male", instrument = "guitar", hometown = "boston", motto;
    int attitude = 256;  // kGenreRocker (config/macros.dta kGenre*: the scripts compare the values)
    std::map<std::string, std::string> outfit;  // category -> piece
    // A3-070: the colours picked in the shop (category -> primary / secondary
    // palette index, -1 the piece's default) (color_select_panel).
    std::map<std::string, std::pair<int, int>> colors;
    std::set<std::string> owned;                // pieces bought or won
    float weight = 0.5f, height = 0.5f;
    int skin = 0, eye = 0, eyebrow = 0;
    int money = 100;
    // Solo Tour.
    int difficulty = 1;
    std::map<std::string, int> stars;  // "<difficulty>:<event key>" -> stars
    std::set<std::string> seenHints, seenTowns;
    // Per difficulty (RB's 0x3c-byte records at TourCharLocal +0xd4): the
    // bonus songs unlocked (+0x2c, from num_initial_unlock_songs: RB
    // 0x823E54E8; one more for each event first completed whose song is a
    // bonus song: RB 0x823E1178) and the unlocks already announced (+0x30).
    int unlocks[4] = {-1, -1, -1, -1};  // -1: the data's initial count
    std::set<std::string> seenUnlocks[4];
    std::string town, venue, event, newTown;
    int score = 0;
    // The best score of each song at each difficulty ("<difficulty>:<song>"):
    // the solo gig list's score.lbl (RB 0x823FA578 column 6, FUN_823de4e8)
    // [C: shown; I: the port's record].
    std::map<std::string, int> songScores;
    // The patch creator's patches (GD09-084, D93): per set of ui.dta's
    // (patch (sets (general 10) (chest 5) (arm 5))) that many patches [I:
    // the counts read as the slots of the set], and the patch each tattoo
    // location wears ((tattoos (patch_chest chest ...) ...)): its index in
    // the location's set, -1 none.
    std::map<std::string, std::vector<chr::Patch>> patchSets;
    std::map<std::string, int> tattoos;
};

struct BandData {
    std::string name, hometown = "boston", motto;
    bool finalized = false;
    int fans = 0, money = 0, buzz = 0;
    std::map<std::string, int> stars;  // event key -> best stars (fame)
    // The difficulty each event was completed at (RB's event record +0x18,
    // the gig list's medal: RB 0x823EFAD0) [C: the record; I: the band's
    // lowest difficulty of the gig, the best kept].
    std::map<std::string, int> medals;
    std::set<std::string> items, seenHints;
    // The songs the band has played (RB's band record at +0x18c, RB
    // 0x82409D00 / 0x82409F18): quick play offers them (RB 0x823D43D0) [C].
    std::set<std::string> played;
    std::string town, venue, event, unlockedItem;
    int created[3] = {0, 0, 0};  // the day it was formed: year, month 1-12, day (the profile's "Formed on")
    // The last gig's unlock (TourBand +0x194: event_unlock, the gig
    // complete screen's newoutfit.lbl): win_instruments or none.
    std::string eventUnlock;
    // GD09-125: active rock moments (LocalTourBand +0x198, RB 0x8240A510 /
    // 0x8240A768): gigs until the next moment is offered (-1: not drawn
    // yet), the moments offered since the list was last cleared, the one
    // offered for the next gig, the one the band took (+0x74); the last
    // gig's buzz state (+0x160) and fans lost flag (+0x164).
    int momentCountdown = -1;
    std::vector<std::string> usedMoments;
    std::string nextMoment, activeMoment;
    int buzzState = 0;
    bool lostFans = false;
    int minDifficulty = 3;
    // The members' characters (their names, unique in the profile:
    // profile_mgr is_char_name_unique): the band's money is theirs.
    std::vector<std::string> members;
    // C26 (Rock Band 2): the gigs a gig opened and not played since (the
    // gig guide's NEW), each event's best score (the career score: their
    // sum), the town shirts given, the band's look-up of its leader's
    // difficulty letter.
    std::set<std::string> newEvents, shirts;
    std::map<std::string, int> scores;
    // Audit 3 rules 5 §3.1: each song's best band score (the profile's top
    // songs: init_from_band asks the band for its top 5) [C: the request; I:
    // the record].
    std::map<std::string, int> songScores;
    // GD09-118: a save made before RB's towns keys its events by the tier's
    // town of the same order and the tier's venue (rb_profile.json
    // "towns_v" 2 marks the new keys); RbMeta::migrateBandKeys moves them.
    bool legacyKeys = false;
};

}  // namespace

class RbMeta;
namespace {
const std::vector<std::array<float, 4>>* paletteColors(UiManager& ui, const std::string& pal);  // A3-070 (below)
}  // namespace

// A character of the profile (TourCharLocal / the solo performer).
class RbCharObj : public ScriptObject {
public:
    RbCharObj(RbMeta& m, const std::string& id) : ScriptObject(id, "TourCharLocal"), meta_(m) {}
    CharData d;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override;

private:
    RbMeta& meta_;
};

// A band (TourBand / the band performer).
class RbBandObj : public ScriptObject {
public:
    RbBandObj(RbMeta& m, const std::string& id) : ScriptObject(id, "TourBand"), meta_(m) {}
    BandData d;
    int lastBuzzChange = 0, lastFansChange = 0;  // the last gig's
    // C26: the last gig's results as Rock Band 2's gig complete screen
    // shows them (reward, fans gained, the city shirt, the gigs and venues
    // it opened), and the hint the band now sees.
    int lastReward = 0, lastUnlockedEvents = 0, lastUnlockedVenues = 0, lastUnlockedTowns = 0;
    std::string lastCharUnlock, hintNow;
    std::string newVenue;  // A3-120: the venue ("<town>/<venue>") the last gig opened, for the new_venue hint
    int eventType = 0;  // kTourEventWorld 0, kTourEventChallenge 1
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override;
    bool rb2Native(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r);

private:
    RbMeta& meta_;
};

// An event (get event_name / venue / award_item / min_difficulty ...).
class RbEventObj : public ScriptObject {
public:
    RbEventObj(RbMeta& m, const TourEvent& e, bool band)
        : ScriptObject("tour_event_" + e.town + "_" + e.venue + "_" + e.name, "TourEvent"), ev(e), band_(band), meta_(m) {}
    TourEvent ev;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override;

private:
    bool band_;
    RbMeta& meta_;
};

// A list of symbols with a label per row (the tour's and the profile's lists).
class RbList : public ListProvider {
public:
    RbList(const std::string& name) : ListProvider(name, "RbList") {}
    std::function<std::vector<std::string>()> build;
    std::function<std::string(const std::string&)> label;
    std::function<bool(const std::string&)> enabled;
    std::function<bool(Interp&, const std::string&, std::vector<Value>&, Value&)> extra;
    // A row's other labels (the list resource's: list_event.milo /
    // list_solo_event.milo name the gig's label event.lbl).
    std::function<void(const std::string&, gfx::UiView::ListRow&)> texts;
    std::vector<std::string> data;
    int selected = 0;
    std::function<void()> before;
    void refresh() {
        if (before) before();
        data = build ? build() : std::vector<std::string>{};
    }
    void initData() override { refresh(); }
    int numData() override { return int(data.size()); }
    std::string symbol(int i) override { return i >= 0 && i < int(data.size()) ? data[size_t(i)] : std::string(); }
    bool active(int i) override { return !enabled || enabled(symbol(i)); }
    void rows(std::vector<gfx::UiView::ListRow>& out, int sel, int& selRow) override {
        out.clear();
        for (size_t i = 0; i < data.size(); ++i) {
            gfx::UiView::ListRow r;
            const std::string t = label ? label(data[i]) : data[i];
            r.texts["list.lbl"] = t;
            r.texts["name.lbl"] = t;
            if (texts) texts(data[i], r);
            r.disabled = !active(int(i));
            out.push_back(std::move(r));
        }
        selRow = sel;
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (extra && extra(in, msg, args, r)) return true;
        if (msg == "refresh" || msg == "refresh_first_showing" || msg == "reload") return refresh(), true;
        if (msg == "num_data") return r = Value::integer(numData()), true;
        if (msg == "get_symbol" || msg == "data_symbol") return r = Value::symbol(symbol(iArg(args, 0))), true;
        if (msg == "get_pos" || msg == "pos_from_sym") return r = Value::integer(indexOf(sArg(args, 0))), true;
        return false;
    }
};

class RbMeta {
public:
    RbMeta(UiManager& ui, Interp& in, std::vector<std::unique_ptr<ScriptObject>>& owned) : ui_(ui), in_(in), owned_(owned) {}
    UiManager& ui() { return ui_; }
    Interp& in() { return in_; }
    TourData data;
    std::vector<RbCharObj*> chars;
    std::vector<RbBandObj*> bands;
    ScriptObject* performer = nullptr;
    RbEventObj* event = nullptr;
    std::unique_ptr<TourEvent> pendingGuideEvent;  // rules5 §10.2: the event the gig guide selects next
    int bwtmode = -1;
    std::string lastBandId;  // C26: the band list's default row
    std::map<std::string, Value> props;
    RbList *soloEvents = nullptr, *bandEvents = nullptr, *venues = nullptr, *towns = nullptr, *hometowns = nullptr, *eventSongList = nullptr,
           *requirements = nullptr, *charList = nullptr, *bandList = nullptr;
    // The current event's set list and its position.
    std::vector<std::string> setlist;
    std::vector<std::string> reqRows;  // A3-118: the requirement rows (met flag, icon kind, text)
    std::vector<size_t> picks;  // A3-116: the open slots filled, in order
    std::string setlistKey;  // A3-116: the event the set list (with its "any" slots being filled) is for
    size_t songIndex = 0;
    int lastStars = 0, lastScore = 0;
    // The stars of each song of the event played so far (RB's vector at
    // 0x8298F7D0: complete_song RB 0x823D0640 appends, num_completed is its
    // size) [C].
    std::vector<int> songStars;
    // The event's reward (TourPerformer reward, RB 0x823EEAE8) [C]: the
    // event's reward_per_star times each song's stars, summed.
    int reward() {
        const int per = event && event->ev.node ? num(event->ev.node->find("reward_per_star")) : 0;
        // GD09-125: the band's active moment's (reward_per_star ($stars
        // $event_reward) ...) gives each song's reward per star (RB
        // 0x823EEAE8: the moment's script on the song's stars and the
        // event's reward_per_star) [C].
        const DataNode* fn = nullptr;
        if (RbBandObj* b = bandPerf(); b && !momentsLegacy())
            if (const DataNode* mo = momentNode(b->d.activeMoment)) fn = mo->find("reward_per_star");
        int sum = 0;
        for (int st : songStars) sum += (fn ? callMoment(*fn, st, per) : per) * st;
        return sum;
    }
    // ---- GD09-125: active rock moments (config/tour_band.dta (moments
    // (frequency 2 5) (vehicles (<vehicle> <moment>...) ...))).
    static bool momentsLegacy() {
        static const bool l = SDL_getenv("GD09_MOMENTS_LEGACY") != nullptr;
        return l;
    }
    const DataNode* momentsBlock() const { return data.band ? data.band->find("moments") : nullptr; }
    // A moment by its symbol (tour_am_charity ...): its list in any vehicle's.
    const DataNode* momentNode(const std::string& name) const {
        const DataNode* v = momentsBlock() ? momentsBlock()->find("vehicles") : nullptr;
        for (size_t i = 1; v && !name.empty() && i < v->children.size(); ++i)
            if (v->children[i].isList())
                for (const DataNode& m : v->children[i].children)
                    if (m.isList() && !m.children.empty() && m.children[0].isText() && m.children[0].s == name) return &m;
        return nullptr;
    }
    // A moment's function ((name ($a $b) body...)): the body with $a, $b bound.
    int callMoment(const DataNode& fn, double a, double b) {
        if (fn.children.size() < 3 || !fn.children[1].isList()) return int(b);
        const DataNode& params = fn.children[1];
        std::vector<std::pair<std::string, Value>> saved;
        const double vals[2] = {a, b};
        for (size_t i = 0; i < params.children.size() && i < 2; ++i) {
            std::string n = params.children[i].s;
            if (!n.empty() && n[0] == '$') n = n.substr(1);
            saved.emplace_back(n, in_.var(n));
            in_.var(n) = Value::integer(int(vals[i]));
        }
        Value r = Value::integer(int(b));
        try {
            for (size_t i = 2; i < fn.children.size(); ++i) r = in_.eval(fn.children[i]);
        } catch (const std::exception& e) {
            SDL_Log("rb meta: moment %s: %s", fn.children[0].s.c_str(), e.what());
        }
        for (auto& [n, v] : saved) in_.var(n) = v;
        return int(r.number());
    }
    std::mt19937& momentRng() {
        static std::mt19937 rng(SDL_getenv("GD09_MOMENT_SEED") ? unsigned(std::atoi(SDL_getenv("GD09_MOMENT_SEED"))) : unsigned(time(nullptr)));
        return rng;
    }
    // Function_8238F590(a, b): a whole number in [a, b) [I: RB's generator].
    int randBelow(int a, int b) { return b <= a ? a : std::uniform_int_distribution<int>(a, b - 1)(momentRng()); }
    std::pair<int, int> momentFrequency() const {
        const DataNode* f = momentsBlock() ? momentsBlock()->find("frequency") : nullptr;
        return {num(f, 1, 2), num(f, 2, 5)};
    }
    // After a gig (RB 0x8240A768) [C]: when the count of gigs to the next
    // moment runs out it is drawn again (frequency min..max) and a moment
    // is offered: one of the band's vehicle's list (the vehicle level's
    // entry of (vehicles ...)) not offered since the list was last cleared
    // (cleared once all were); otherwise none is offered. No vehicle: none
    // [I: RB indexes the list by the level, 0 has no list].
    void stepMoments(RbBandObj& b);
    // The money a character is paid, up to config/tour_solo.dta's max_money [C data].
    void pay(RbCharObj& c, int amount);
    // The session's local players' characters (game get_player_config <p>
    // get_char), the band's members from now on.
    std::vector<RbCharObj*> localMembers(RbBandObj* band = nullptr);
    RbCharObj* charNamed(const std::string& name) {
        for (RbCharObj* c : chars)
            if (c->d.name == name) return c;
        return nullptr;
    }
    bool winning = false;

    std::function<void()> ensure;  // the tour data, once the boot scripts are loaded
    bool loaded = false;
    template <class T> T* own(std::unique_ptr<T> o) {
        T* raw = o.get();
        in_.registerObject(raw);
        owned_.push_back(std::move(o));
        return raw;
    }
    RbCharObj* newChar() {
        static int n = 0;
        auto* c = own(std::make_unique<RbCharObj>(*this, "rb_char" + std::to_string(n++)));
        c->d.hometown = data.hometown, c->d.money = data.money;
        return c;
    }
    RbBandObj* newBand() {
        static int n = 0;
        auto* b = own(std::make_unique<RbBandObj>(*this, "rb_band" + std::to_string(n++)));
        b->d.hometown = data.hometown;
        return b;
    }
    RbEventObj* eventObj(const TourEvent& e, bool band) {
        const std::string name = "tour_event_" + e.town + "_" + e.venue + "_" + e.name;
        if (ScriptObject* o = in_.findObject(name)) return dynamic_cast<RbEventObj*>(o);
        return own(std::make_unique<RbEventObj>(*this, e, band));
    }
    // A band event by name: at the band's town and venue, else its town, else anywhere.
    std::optional<TourEvent> bandEvent(const RbBandObj& b, const std::string& name) {
        const std::vector<TourEvent> all = bandInstances(b);
        for (int pass = 0; pass < 3; ++pass)
            for (const TourEvent& e : all)
                if (e.name == name && (pass == 2 || (e.where() == b.d.town && (pass == 1 || e.venue == b.d.venue)))) return e;
        return std::nullopt;
    }
    const TourEvent* findEvent(bool band, const std::string& town, const std::string& venue, const std::string& name) {
        for (const TourEvent& e : band ? data.bandEvents : data.soloEvents)
            if (e.name == name && (town.empty() || e.town == town) && (venue.empty() || e.venue == venue)) return &e;
        return nullptr;
    }
    RbCharObj* soloChar() { return dynamic_cast<RbCharObj*>(performer); }
    RbBandObj* bandPerf() { return dynamic_cast<RbBandObj*>(performer); }

    // SongMgr's ranked lists (RB 0x82434020) [C], cached per instrument.
    std::map<std::string, std::vector<std::string>> rankedCache[2];
    const std::vector<std::string>& ranked(const std::string& inst, bool unlockable) {
        auto& c = rankedCache[unlockable ? 1 : 0];
        auto it = c.find(inst);
        if (it == c.end()) it = c.emplace(inst, rankedSongs(ui_.host().songs(), inst, unlockable)).first;
        return it->second;
    }
    // One entry of an event's (songs ...) as RB resolves it (RB 0x823FE820)
    // [C]: N (or (leader N)) the Nth song of the performer's instrument's
    // ranked list, (unlock N) of its bonus songs, (<instrument> N) of that
    // instrument's (band: the band's rank); N < 0 counts from the end; out
    // of range clamps to the list. A song's name stands for itself; random
    // and any are left to the caller. "" when the entry is none of these.
    std::string resolveSong(const DataNode& s, const std::string& inst) {
        int n = 0;
        std::string listInst = inst;
        bool unlock = false;
        if (s.type == DataNode::Type::Int) {
            n = s.i;
        } else if (s.isList() && s.children.size() > 1) {
            const std::string head = text(&s, 0);
            n = num(&s, 1);
            unlock = head == "unlock";
            if (head != "leader" && head != "unlock") listInst = head;
        } else {
            return s.isText() ? s.s : std::string();
        }
        const std::vector<std::string>& l = ranked(listInst, unlock);
        if (l.empty()) return {};
        long idx = n < 0 ? long(l.size()) + n : long(n) - 1;
        idx = std::clamp<long>(idx, 0, long(l.size()) - 1);
        return l[size_t(idx)];
    }
    // An event's (songs ...) list for the performer's instrument.
    std::vector<std::string> eventSongs(const TourEvent& e, bool band, const std::string& inst) {
        std::vector<std::string> out;
        const DataNode* songs = e.node ? e.node->find("songs") : nullptr;
        if (!songs) return out;
        const std::string i = band ? "band" : inst;
        for (size_t k = 1; k < songs->children.size(); ++k) {
            const DataNode& s = songs->children[k];
            if (s.isText() && s.s == "random") {
                // tour_random_song: a song of the performer's ranked list [I: RB's pick].
                const std::vector<std::string>& l = ranked(i, false);
                if (!l.empty()) out.push_back(l[size_t(std::rand()) % l.size()]);
            } else {
                const std::string id = resolveSong(s, i);
                if (!id.empty()) out.push_back(id);
            }
        }
        return out;
    }
    // The first (songs ...) entry's number and whether it is (unlock N):
    // what the solo tour checks an event against (RB 0x823E46B0) [C].
    static int firstSongNumber(const TourEvent& e, bool& unlock, bool& symbol) {
        unlock = symbol = false;
        const DataNode* songs = e.node ? e.node->find("songs") : nullptr;
        if (!songs || songs->children.size() < 2) return 0;
        const DataNode& s = songs->children[1];
        if (s.type == DataNode::Type::Int) return s.i;
        if (s.isList()) return unlock = text(&s, 0) == "unlock", num(&s, 1);
        symbol = true;
        return 0;
    }
    // The bonus songs unlocked at a difficulty, and the most of the
    // difficulties from `from` up (RB 0x823DE708) [C].
    int unlocksAt(const CharData& c, int d) const { return c.unlocks[d] < 0 ? data.initialUnlocks : c.unlocks[d]; }
    int unlockProgress(const CharData& c, int from) const {
        int most = 0;
        for (int d = std::clamp(from, 0, 3); d < 4; ++d) most = std::max(most, unlocksAt(c, d));
        return most;
    }
    bool soloCompleted(const CharData& c, int diff, const TourEvent& e) const { return c.stars.count(std::to_string(diff) + ":" + e.key()) != 0; }
    // A venue's open events at the character's difficulty (RB 0x823E46B0)
    // [C]: (songs N) up to max_song of the difficulty, (unlock N) up to the
    // bonus songs unlocked, a named song only when downloaded (none).
    std::vector<size_t> soloOpenEvents(const CharData& c, int diff, const SoloVenue& v) const {
        std::vector<size_t> out;
        if (v.type == 2 && !SDL_getenv("GD09_DOWNLOADGIG_LEGACY")) return out;  // no downloaded songs (GD09-119)
        for (size_t i : v.events) {
            bool unlock = false, symbol = false;
            const int n = firstSongNumber(data.soloEvents[i], unlock, symbol);
            if (symbol) continue;
            if (unlock ? n <= unlockProgress(c, diff) : n <= data.maxSong[std::clamp(diff, 0, 3)]) out.push_back(i);
        }
        return out;
    }
    // The towns open at a difficulty (TourCharLocal vfunc +0x48, RB
    // 0x823E5BB8) [C]: in the data's order, a town with a normal venue is
    // open while the venues before it had every open event completed at
    // that difficulty or a harder one (RB 0x823DE560: the difficulty to
    // beat rises to the one they were completed at); unlock / download
    // venues are open whenever they have open events.
    std::vector<std::string> soloOpenTowns(const CharData& c, int diff) const {
        std::vector<std::string> out;
        int level = diff;
        for (const SoloVenue& v : data.soloVenues) {
            const std::vector<size_t> open = soloOpenEvents(c, diff, v);
            if (open.empty()) continue;
            if (v.type != 0) {
                out.push_back(v.town);
                continue;
            }
            if (level >= 4) continue;
            out.push_back(v.town);
            for (; level < 4; ++level) {
                bool all = true;
                for (size_t i : open) all = all && soloCompleted(c, level, data.soloEvents[i]);
                if (all) break;
            }
        }
        return out;
    }
    // Solo event_status (RB 0x823DBF80) [C]: kTourPlayed (1) once completed
    // at the character's difficulty, else kTourNew (2); the port answers
    // kTourLocked (0) for an event RB's lists leave out (its town not open
    // or the event not open, RB 0x823E5BB8 / 0x823E46B0).
    int soloStatus(const RbCharObj& c, const TourEvent& e);
    std::string newUnlock(const CharData& c);
    // Quick play's progress of a character (RB 0x823E0458) [C]: for the
    // ranked songs, the most over the difficulties of the song number of the
    // last event of the first venue of the last open town whose first venue
    // is normal; for the bonus songs, the bonus songs unlocked at any
    // difficulty.
    int soloQuickplayProgress(const CharData& c, bool bonus) const {
        if (bonus) return unlockProgress(c, 0);
        int most = 0;
        for (int d = 0; d < 4; ++d) {
            const std::vector<std::string> towns = soloOpenTowns(c, d);
            for (auto t = towns.rbegin(); t != towns.rend(); ++t) {
                const SoloVenue* first = nullptr;
                for (const SoloVenue& v : data.soloVenues)
                    if (v.town == *t && !v.events.empty()) {
                        first = &v;
                        break;
                    }
                if (!first || first->type != 0) continue;
                bool unlock = false, symbol = false;
                most = std::max(most, firstSongNumber(data.soloEvents[first->events.back()], unlock, symbol));
                break;
            }
        }
        return most;
    }
    std::string localizeOr(const std::string& tok) {
        const std::string l = ui_.localize(tok);
        return l.empty() ? tok : l;
    }
    std::string songName(const std::string& id) {
        for (const SongInfo& s : ui_.host().songs())
            if (s.id == id) return s.name;
        return id;
    }
    // A band's hometown plays the first tier's gigs, and the first tier's
    // town the hometown's [I: RB starts every band at home].
    std::string townOf(const TourEvent& e, const RbBandObj& b) const {
        const std::string first = data.bandTowns.empty() ? std::string() : data.bandTowns.front();
        if (e.town == first) return b.d.hometown;
        if (e.town == b.d.hometown) return first;
        return e.town;
    }
    // ---- GD09-118: the Band World Tour's towns as RB's (DECISIONS D123).
    const BandTown* worldTown(const std::string& name) const {
        for (const BandTown& t : data.world)
            if (t.name == name) return &t;
        return nullptr;
    }
    // The tier a town plays for a band from `home` (RB 0x823FCED8) [C]: none
    // for a town without a (region a b); the hometown the first tier; else
    // the index counts, over the regioned towns in the data's order: the
    // towns of the town's half (same region and part) before it, the
    // hometown when it lies after it in that half, every town of the other
    // half of the hometown's region when the town is in the hometown's
    // region but not its half, and every town of another region when the
    // town is not in the hometown's region.
    std::string tierFor(const std::string& home, const std::string& town) const {
        if (data.rb2) return rb2TierFor(home, town);
        const BandTown* t = worldTown(town);
        const BandTown* h = worldTown(home);
        if (!t || data.tiers.empty()) return {};
        if (t->region2.empty()) return {};
        size_t k = 0;
        if (home != town && h) {
            bool reached = false;
            for (const BandTown& w : data.world) {
                if (&w == t) reached = true;
                if (w.region2.empty()) break;
                if (w.region1 == t->region1) {
                    if (h->region1 == t->region1 && w.region2 != t->region2) {
                        if (h->region2 != t->region2) ++k;
                    } else if (!reached || &w == h) {
                        ++k;
                    }
                } else if (h->region1 != t->region1) {
                    ++k;
                }
            }
        }
        return k < data.tiers.size() ? data.tiers[k] : std::string();
    }
    // What a town needs to be travelled to from `home` (RB 0x823FD058) [C]:
    // 0 the hometown, 1 its region's half, 2 the other half of its region, 3
    // another region or a town without one; the band's vehicle level is the
    // last of (moments (vehicles <van> <bus> <jet>)) it owns, 1-based (RB
    // 0x823EE2B8) [C]; a town is open at its need or less (RB 0x823F2E20) [C].
    int travelNeed(const std::string& home, const std::string& town) const {
        const BandTown* h = worldTown(home);
        const BandTown* t = worldTown(town);
        // RB2 [I]: the hometown needs nothing, its continent the van (1),
        // another continent the bus (2), a town of no continent the jet (3)
        // (config/tour_world.dta (vehicles van bus jet ...)).
        if (data.rb2) {
            if (!h || !t) return 3;
            if (t == h) return 0;
            if (t->region1.empty()) return 3;
            return t->region1 == h->region1 ? 1 : 2;
        }
        if (!h || !t || t->region2.empty() || t->region1 != h->region1) return 3;
        if (t->region2 == h->region2) return t == h ? 0 : 1;
        return 2;
    }
    int vehicleLevel(const RbBandObj& b) const;
    // C26: Rock Band 2's tour data (config/tour.dta, tour_world.dta and the
    // 24 tour/<town>.dta its towns #include) into the band tour's tables.
    void loadRb2(const DataNode* tour, const DataNode* world);
    // RB2's tier of a town for a band from `home` [I: the hometown plays
    // tier1_1; the other towns, its continent's first by their (order)
    // distance from it, then the other continents', then the towns without
    // one, take the next tiers in the data's order (the last tier repeats)].
    std::string rb2TierFor(const std::string& home, const std::string& town) const;
    std::vector<std::string> openTowns(const RbBandObj& b) const;
    // The events a band plays in each town and venue (RB 0x823F3AD0) [C]:
    // a town's venues are its own file's; at each, the town's tier's events
    // of that venue (a tier's (last ...) venue is the town's last venue),
    // then the town's own. GD09_BWTTOWNS_LEGACY: the tiers as towns by order.
    std::vector<TourEvent> bandInstances(const RbBandObj& b) const;
    int bandFame(const RbBandObj& b, const std::string& town) {
        int f = 0;
        for (const TourEvent& e : bandInstances(b))
            if (auto it = b.d.stars.find(e.key()); it != b.d.stars.end() && (town.empty() || e.where() == town)) f += it->second;
        return f;
    }
    // A band event's status (RB 0x823EC890) [C]: locked while its buzz is
    // over the band's, its (item ...) is not owned, or the fame (stars) of
    // its town / the world is under its (fame (town n) (world m)); else
    // played or new. GD09_BWTTOWNS_LEGACY: no item check.
    int bandStatus(const RbBandObj& b, const TourEvent& e) {
        if (b.d.stars.count(e.key())) return 1 | (1 << (2 + b.d.minDifficulty));
        const DataNode* fame = e.node ? e.node->find("fame") : nullptr;
        const int townReq = num(fame ? fame->find("town") : nullptr), worldReq = num(fame ? fame->find("world") : nullptr);
        const int buzzReq = num(e.node ? e.node->find("buzz") : nullptr);
        const std::string item = text(e.node ? e.node->find("item") : nullptr);
        if (!data.bwtLegacy && !item.empty() && !b.d.items.count(item)) return 0;
        if (bandFame(b, e.where()) < townReq || bandFame(b, "") < worldReq || b.d.buzz < buzzReq) return 0;
        return 2;
    }
    // The name shown for a band event: its locale token
    // (<town>_<venue>_<name>, ui/eng/locale_events.dta), else its song
    // when (display_song TRUE), else its name [I: RB's event_display_name
    // not read].
    std::string bandEventLabel(const TourEvent& e) {
        if (!data.bwtLegacy && !e.dataTown.empty()) {
            const std::string tok = e.dataTown + "_" + e.dataVenue + "_" + e.name;
            const std::string l = ui_.localize(tok);
            if (!l.empty() && l != tok) return l;
            // RB2: a tier's event is named <tier>_<event> (tier1_1_random_easy
            // "Simple Mystery Setlist", ui/eng/locale_translationpackage1.dta) [C data].
            if (data.rb2) {
                const std::string tt = e.dataTown + "_" + e.name;
                const std::string lt = ui_.localize(tt);
                if (!lt.empty() && lt != tt) return lt;
            }
            if (flag(e.node ? e.node->find("display_song") : nullptr, false)) {
                const DataNode* songs = e.node->find("songs");
                const std::string id = songs && songs->children.size() > 1 ? resolveSong(songs->children[1], "band") : std::string();
                if (!id.empty()) return songName(id);
            }
        }
        return localizeOr(e.name);
    }

    // ---- the Band World Tour's buzz and fans (config/tour_band.dta (buzz ...)).
    const DataNode* buzzBlock() const { return data.band ? data.band->find("buzz") : nullptr; }
    // Fans for a buzz (buzz_to_fans, RB 0x823EE350) [C]: the line through
    // the (fans (<buzz> <fans>) ...) points around the buzz, from (0 0).
    int buzzToFans(int buzz) const {
        const DataNode* fans = buzzBlock() ? buzzBlock()->find("fans") : nullptr;
        double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        for (size_t i = 1; fans && i < fans->children.size(); ++i) {
            const DataNode& p = fans->children[i];
            if (!p.isList() || p.children.size() < 2) continue;
            x1 = p.children[0].type == DataNode::Type::Float ? p.children[0].f : p.children[0].i;
            y1 = p.children[1].type == DataNode::Type::Float ? p.children[1].f : p.children[1].i;
            if (buzz <= x1) break;
            x0 = x1, y0 = y1;
        }
        if (x1 == x0) return int(y0);
        const double slope = (y1 - y0) / (x1 - x0);
        return int(float(buzz) * float(slope) + float(y0 - slope * x0));
    }
    // The buzz a gig earns (RB 0x823EF7D0) [C]: the venue's performance
    // table, row (the event's stars before, or new_performance for a first
    // gig) - 1, column max(stars, 2) - 2, both clamped to the table.
    // [I] the row: RB reads the band's record of the event (+0x14), taken
    // here as its best average stars.
    int buzzChange(const std::string& venue, int before, int stars) {
        const DataNode* b = buzzBlock();
        int row = before;
        if (row < 0) {
            row = 2;
            if (const DataNode* np = b ? b->find("new_performance") : nullptr; np && np->children.size() > 1) {
                try {
                    row = in_.eval(np->children[1]).integerValue();
                } catch (const std::exception&) {
                }
            }
        }
        const DataNode* venues = b ? b->find("venues") : nullptr;
        const DataNode* vn = venues ? venues->find(venue) : nullptr;
        const DataNode* perf = vn ? vn->find("performance") : nullptr;
        if (!perf || perf->children.size() < 2) return 0;
        const size_t rows = perf->children.size() - 1;
        const size_t r = size_t(std::clamp<long>(long(row) - 1, 0, long(rows) - 1));
        const DataNode& line = perf->children[1 + r];
        if (!line.isList() || line.children.empty()) return 0;
        const size_t c = size_t(std::clamp<long>(long(std::max(stars, 2)) - 2, 0, long(line.children.size()) - 1));
        return line.children[c].type == DataNode::Type::Int ? line.children[c].i : int(line.children[c].f);
    }
    int losePenalty(const std::string& venue) const {
        const DataNode* venues = buzzBlock() ? buzzBlock()->find("venues") : nullptr;
        const DataNode* vn = venues ? venues->find(venue) : nullptr;
        return num(vn ? vn->find("lose_penalty") : nullptr);
    }
    // The buzz, 0 up to the band's cap (buzz_caps: none, van, bus, jet
    // [I: the order of the caps]); the fans follow it.
    void setBuzz(RbBandObj& b, int buzz);

    // A creator palette as a list of its colours (skin.lst / color.lst set_colors).
    std::map<std::string, RbList*> palettes;
    RbList* palette(const std::string& pal) {
        if (auto it = palettes.find(pal); it != palettes.end()) return it->second;
        int n = 0;
        // A3-070 / A3-100: the outfits' palettes too (char/gen/colorpalettes.milo:
        // hair.pal for the eyebrows), each row its colour on the swatch.
        const auto* cols = paletteColors(ui_, pal);
        n = cols ? int(cols->size()) : 0;
        RbList* l = own(std::make_unique<RbList>("rb_palette_" + pal));
        if (cols && !SDL_getenv("GD09_SWATCH_LEGACY"))
            l->texts = [cols](const std::string& sym, gfx::UiView::ListRow& row) {
                const size_t i = size_t(std::atoi(sym.c_str()));
                if (i < cols->size()) row.mats["color.mesh"] = "*", row.tints["color.mesh"] = {(*cols)[i][0], (*cols)[i][1], (*cols)[i][2]};
            };
        l->build = [n] {
            std::vector<std::string> v;
            for (int i = 0; i < n; ++i) v.push_back(std::to_string(i));
            return v;
        };
        l->label = [](const std::string&) { return std::string(); };
        l->refresh();
        return palettes[pal] = l;
    }

    // ---- the save (rb_profile.json, version 1)
    std::string path() const { return prefDir() + "rb_profile.json"; }
    void save();
    void load();

    // The hint: the first (hints ...) entry whose cond holds and that the
    // performer has not seen (ONEOFF hints are added by add_seen_hint) [I].
    std::string hint;
    bool advancingHint = false;
    std::string currentHint() {
        const DataNode* block = soloChar() ? data.solo : bandPerf() ? data.band : nullptr;
        const DataNode* hints = block ? block->find("hints") : nullptr;
        const std::set<std::string>* seen = soloChar() ? &soloChar()->d.seenHints : bandPerf() ? &bandPerf()->d.seenHints : nullptr;
        for (const auto& [name, h] : entries(hints)) {
            if (seen && seen->count(name)) continue;
            const DataNode* cond = h->find("cond");
            bool ok = false;
            try {
                ok = cond && cond->children.size() > 1 && in_.eval(cond->children[1]).truthy();
            } catch (const std::exception&) {
            }
            if (ok) return name;
        }
        return {};
    }

    // ---- C26: Rock Band 2's band tour.
    // The world venue of a band town's venue kind (boston small_club ->
    // small_club_01, tour/boston.dta) [C data].
    std::string worldVenue(const std::string& town, const std::string& kind) const {
        if (const BandTown* t = worldTown(town))
            for (const auto& [k, w] : t->venues)
                if (k == kind) return w;
        return {};
    }
    // The events of a town's venue as the gig guide lists them: the tier's
    // then the town's own [C data: the order of the original's list].
    std::vector<TourEvent> venueEvents(const RbBandObj& b, const std::string& town, const std::string& venue) const {
        std::vector<TourEvent> v;
        for (const TourEvent& e : bandInstances(b))
            if (e.where() == town && e.venue == venue) v.push_back(e);
        return v;
    }
    // The (money_per_star n) of an event: its own, else the tier's song's
    // default by its band rank (config/tour.dta default_money_per_star) [C data; I: the tier of a rank].
    int moneyPerStar(const TourEvent& e) {
        if (const DataNode* n = e.node ? e.node->find("money_per_star") : nullptr) return num(n);
        return 7;
    }
    // RB2's hints (config/tour_world.dta (hints ...): no conditions in the
    // data) [I: when each shows]: welcome on the band's first visit to the
    // gig guide (no stars yet), first_event once the first gig is played;
    // each once (seen when advanced).
    std::string rb2Hint(RbBandObj& b);
    // The statuses of every event of the band's open towns (the gig complete
    // screen's "New gigs available" counts the ones a gig opened).
    std::map<std::string, int> allStatuses(const RbBandObj& b) {
        std::map<std::string, int> st;
        const std::vector<std::string> open = openTowns(b);
        for (const TourEvent& e : bandInstances(b))
            if (std::find(open.begin(), open.end(), e.where()) != open.end()) st[e.key()] = bandStatus(b, e);
        return st;
    }

private:
    UiManager& ui_;
    Interp& in_;
    std::vector<std::unique_ptr<ScriptObject>>& owned_;
};

// ------------------------------------------------------------ characters

const DataNode* outfitCategory(UiManager& ui, const std::string& gender, const std::string& cat);
namespace {
// An instrument model's finishes: the category's (outfits ...) whose names
// contain the model's (has_group_selection, RB 0x823E0700: strstr) [C].
std::vector<std::string> modelFinishes(UiManager& ui, const std::string& gender, const std::string& cat, const std::string& model) {
    std::vector<std::string> v;
    const DataNode* c = model.empty() ? nullptr : outfitCategory(ui, gender, cat);
    // A3-103: the model itself or its name then "_" (make-up's head_4_eyes_1
    // is not a finish of head_4_eyes_10 .. _19: "CHOOSE FINISH head_4_eyes_1"
    // before). GD09_FINISH_LEGACY=1: any name containing the model's.
    static const bool legacy = SDL_getenv("GD09_FINISH_LEGACY") != nullptr;
    for (const auto& [o, n] : entries(c ? c->find("outfits") : nullptr))
        if (legacy ? o.find(model) != std::string::npos : (o == model || o.rfind(model + "_", 0) == 0)) v.push_back(o);
    return v;
}
// The finish chosen in group_select_panel for a model, until the outfit
// panel wears it (confirm_outfit).
std::map<std::string, std::string> gChosenFinish;
// The Rock Shop's try-on (RB2 shop.dta: the rocker wears the focused item
// while it is browsed; Back puts the old one back) per category, over the
// shopped character's own outfit in its preview only, so has_outfit /
// selected_outfit still see what is worn and owned.
std::map<std::string, std::string> gShopTryOn;
// A3-070: the colours being tried in color_select_panel (category -> primary / secondary index).
std::map<std::string, std::pair<int, int>> gShopTryOnColors;

// A3-070: a piece's colour slots, from its OutfitConfig (char/<gender>/outfits/
// <cat>/gen/<piece>.milo, char/instruments/<cat>/gen/<piece>.milo): the
// palette of its first colour ("primary": CHOOSE MAIN COLOR) and of its
// second ("secondary": CHOOSE DETAIL COLOR), each with its authored default
// index, as game/rb_band.cpp rbOutfitColors applies them [C data: the cfg].
struct PieceColors {
    std::string cfg, primary, secondary;
    int defPrimary = 0, defSecondary = 0;
};
PieceColors pieceColors(UiManager& ui, const std::string& gender, const std::string& cat, const std::string& piece) {
    static std::map<std::string, PieceColors> cache;
    const std::string inst = cat == "guitar" || cat == "bass" || cat == "mic" || cat == "drum" ? "char/instruments/" + cat + "/gen/" + piece + ".milo_xbox"
                                                                                                 : "char/" + gender + "/outfits/" + cat + "/gen/" + piece + ".milo_xbox";
    if (auto it = cache.find(inst); it != cache.end()) return it->second;
    PieceColors pc;
    try {
        if (!piece.empty() && ui.data().exists(inst)) {
            auto milo = scene::loadMilo(ui.data(), inst);
            milo->root().forEach([&](scene::Object& o) {
                const auto* cfg = o.as<scene::OutfitConfig>();
                if (!cfg) return;
                for (const auto& col : cfg->colors)
                    for (const auto& me : col.mats) {
                        if (pc.primary.empty() && !me.primaryPalette.empty()) pc.primary = me.primaryPalette, pc.defPrimary = int(col.index), pc.cfg = o.name;
                        if (pc.secondary.empty() && !me.secondaryPalette.empty()) pc.secondary = me.secondaryPalette, pc.defSecondary = int(col.index), pc.cfg = o.name;
                    }
            });
        }
    } catch (const std::exception& e) {
        SDL_Log("shop: %s: %s", inst.c_str(), e.what());
    }
    return cache[inst] = pc;
}
// char/gen/colorpalettes.milo's palettes (the outfits') and char/gen/skin.milo's (the creator's).
const std::vector<std::array<float, 4>>* paletteColors(UiManager& ui, const std::string& pal) {
    static std::map<std::string, std::vector<std::array<float, 4>>> pals;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        for (const char* f : {"char/gen/colorpalettes.milo_xbox", "char/gen/skin.milo_xbox"}) try {
                auto milo = scene::loadMilo(ui.data(), f);
                milo->root().forEach([&](scene::Object& o) {
                    if (auto* p = o.as<scene::ColorPalette>(); p && !pals.count(o.name)) pals[o.name] = p->colors;
                });
            } catch (const std::exception& e) {
                SDL_Log("shop: %s: %s", f, e.what());
            }
    }
    auto it = pals.find(pal);
    return it == pals.end() ? nullptr : &it->second;
}
}  // namespace

bool RbCharObj::handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) {
    (void)in;
    r = Value::integer(0);
    RbMeta& m = meta_;
    if (msg == "get_char_name" || msg == "char_name") return r = Value::string(d.name), true;
    if (msg == "set_char_name") return d.name = sArg(args, 0), m.save(), true;
    if (msg == "get_gender") return r = Value::symbol(d.gender), true;
    if (msg == "set_gender") return d.gender = sArg(args, 0), true;
    if (msg == "get_instrument") return r = Value::symbol(d.instrument), true;
    if (msg == "set_instrument") return d.instrument = sArg(args, 0), true;
    if (msg == "instrument_icon" || msg == "track_icon") {
        const std::string t = msg == "track_icon" && !sArg(args, 0).empty() ? sArg(args, 0) : d.instrument;
        return r = Value::string(t == "drum" ? "D" : t == "vocals" ? "V" : t == "bass" ? "B" : "G"), true;
    }
    if (msg == "get_attitude") return r = Value::integer(d.attitude), true;
    // The creator's setters take the CompositeCharacter being shown first
    // ({$tour_char set_skin_color $char {skin.lst selected_pos}},
    // charcreator.dta) [C data]: the value is the last argument.
    const size_t last = args.empty() ? 0 : args.size() - 1;
    if (msg == "set_attitude") return d.attitude = iArg(args, last, d.attitude), true;
    if (msg == "money") return r = Value::integer(d.money), true;
    if (msg == "cheat_add_money") return d.money += iArg(args, 0), true;
    if (msg == "set_money") return d.money = iArg(args, 0, d.money), m.save(), true;  // the shop pays (shop.dta) [C data]
    if (msg == "tour_score") return r = Value::integer(d.score), true;
    if (msg == "hometown") return r = Value::symbol(d.hometown), true;
    if (msg == "set_hometown") return d.hometown = sArg(args, 0), true;
    if ((msg == "set_weight" || msg == "set_height") && SDL_getenv("GD09_DEFORMLOG"))
        SDL_Log("char %s %s %.3f (%s)", d.name.c_str(), msg.c_str(), args.empty() ? -1.0 : double(args[last].number()), d.gender.c_str());
    if (msg == "set_weight") return d.weight = args.empty() ? d.weight : args[last].number(), true;
    if (msg == "set_height") return d.height = args.empty() ? d.height : args[last].number(), true;
    if (msg == "set_skin_color") return d.skin = iArg(args, last), true;
    if (msg == "set_eye_color") return d.eye = iArg(args, last), true;
    if (msg == "set_eyebrow_color") return d.eyebrow = iArg(args, last), true;
    // A3-100: ink_scissors.dta eyebrow_color_panel: {color.lst set_colors
    // {$char find hair.pal}}, {color.lst set_selected {$char get
    // eyebrow_color_index}} [C data]: the palette as a swatch list.
    if (msg == "find" && !args.empty() && sArg(args, 0).size() > 4 && sArg(args, 0).rfind(".pal") == sArg(args, 0).size() - 4 && !SDL_getenv("GD09_SHOPCOLOR_LEGACY"))
        return r = Value::obj(m.palette(sArg(args, 0))), true;
    // {{shop_char_panel get char} find OutfitLoader.outfit} (ink_scissors /
    // patch_select / instruments.dta outfit_loader): no loader object [I]
    // (the shop's force-patch calls had none before A3-100 either).
    if (msg == "find" && !SDL_getenv("GD09_SHOPCHAR_LEGACY")) return r = Value::integer(0), true;
    if (msg == "get_eyebrow_color_index" || (msg == "get" && sArg(args, 0) == "eyebrow_color_index")) return r = Value::integer(d.eyebrow), true;
    if (msg == "skin_color") return r = Value::integer(d.skin), true;
    // The tattoos (shop.dta tattoo_select_panel / facepaint_select_panel):
    // {$tour_char tattoo_patch <location>} the patch index, -1 none;
    // {$tour_char set_tattoo_patch $char <location> <index>} [C data: the
    // calls; I: RB's TourCharLocal patch records].
    if (msg == "tattoo_patch") {
        auto it = d.tattoos.find(sArg(args, 0));
        return r = Value::integer(it == d.tattoos.end() ? -1 : it->second), true;
    }
    if (msg == "set_tattoo_patch") {
        d.tattoos[sArg(args, args.size() >= 3 ? args.size() - 2 : 0)] = iArg(args, last, -1);
        return true;
    }
    if (msg == "patch") return r = Value::integer(-1), true;  // an outfit piece's patch (logos): none [I]
    // The character's properties the creator reads ({$char get weight},
    // skin_color_palette / _index, eye_color_palette / _index: band_objects.dta
    // Character) [C data]; the palettes are char/gen/skin.milo's skin.pal
    // and eyes.pal (the band's skin, game/rb_band.cpp).
    if (msg == "get") {
        const std::string k = sArg(args, 0);
        if (k == "weight") return r = Value::real(d.weight), true;
        if (k == "height") return r = Value::real(d.height), true;
        if (k == "skin_color_index") return r = Value::integer(d.skin), true;
        if (k == "eye_color_index") return r = Value::integer(d.eye), true;
        if (k == "skin_color_palette") return r = Value::obj(m.palette("skin.pal")), true;
        if (k == "eye_color_palette") return r = Value::obj(m.palette("eyes.pal")), true;
        return false;
    }
    if (msg == "deform" || msg == "update" || msg == "update_appearance" || msg == "print_guid" || msg == "set_dirty") return true;
    if (msg == "has_outfit") {
        // Owned, or worn: the piece itself, or an instrument model whose
        // finish (<model>_<finish>, char/instruments.dta) is worn [I].
        const std::string cat = sArg(args, 0), o = sArg(args, 1);
        const std::string worn = d.outfit.count(cat) ? d.outfit[cat] : std::string();
        return r = Value::integer(d.owned.count(o) || worn == o || (!o.empty() && worn.rfind(o + "_", 0) == 0) ? 1 : 0), true;
    }
    // More than one finish of the model in the category (RB 0x823E0700) [C].
    if (msg == "has_group_selection") return r = Value::integer(modelFinishes(m.ui(), d.gender, sArg(args, 0), sArg(args, 1)).size() > 1 ? 1 : 0), true;
    if (msg == "outfit_list") {
        std::vector<Value> v;
        for (const auto& [k, o] : d.outfit) v.push_back(Value::list({Value::symbol(k), Value::symbol(o)}));
        return r = Value::list(std::move(v)), true;
    }
    if (msg == "get_outfit" || msg == "selected_outfit") return r = Value::symbol(d.outfit.count(sArg(args, 0)) ? d.outfit[sArg(args, 0)] : "none"), true;
    // select_outfit <char> <category> <outfit>: the shown character's piece
    // (shop.dta's instrument preview) [I: no character drawn in the menus yet].
    if (msg == "select_outfit") return true;
    if (msg == "set_outfit") return d.outfit[sArg(args, 0)] = sArg(args, 1), true;
    // The solo performer.
    if (msg == "town") return r = Value::symbol(d.town), true;
    if (msg == "venue") return r = Value::symbol(d.venue), true;
    if (msg == "set_town") return d.town = sArg(args, 0), true;
    if (msg == "set_venue") return d.venue = sArg(args, 0), true;
    if (msg == "solo_difficulty") return r = Value::integer(d.difficulty), true;
    if (msg == "solo_difficulty_sym") return r = Value::symbol(kDiffSyms[std::clamp(d.difficulty, 0, 3)]), true;
    if (msg == "set_solo_difficulty") {
        const std::string s = sArg(args, 0);
        for (int k = 0; k < 4; ++k)
            if (s == kDiffSyms[k]) d.difficulty = k;
        if (!args.empty() && args[0].isNumber()) d.difficulty = std::clamp(args[0].integerValue(), 0, 3);
        return true;
    }
    if (msg == "world_fame" || msg == "total_world_fame") {
        int diff = d.difficulty;
        const std::string s = sArg(args, 0);
        for (int k = 0; k < 4; ++k)
            if (s == kDiffSyms[k]) diff = k;
        if (msg == "total_world_fame") return r = Value::integer(int(m.data.soloEvents.size())), true;
        int n = 0;
        for (const auto& [k, st] : d.stars) n += k.rfind(std::to_string(diff) + ":", 0) == 0;
        return r = Value::integer(n), true;
    }
    if (msg == "set_event") {
        if (const TourEvent* e = m.findEvent(false, "", "", sArg(args, 0))) {
            d.event = e->name, d.town = e->town, d.venue = e->venue;
            m.event = m.eventObj(*e, false);
            m.songStars.clear();
        }
        return true;
    }
    if (msg == "event_status") {
        const RbEventObj* e = args.empty() ? m.event : dynamic_cast<RbEventObj*>(args[0].object);
        if (!e && !args.empty())
            if (const TourEvent* te = m.findEvent(false, d.town, d.venue, sArg(args, 0))) return r = Value::integer(m.soloStatus(*this, *te)), true;
        return r = Value::integer(e ? m.soloStatus(*this, e->ev) : 0), true;
    }
    if (msg == "first_unplayed_event") {
        // Of the mode's venues (kTourVenueNormal / Unlock / Download: the
        // gig guide's mode, ui/tour_solo.dta select_first_unplayed) [C
        // data] (GD09_SOLOUNLOCK_LEGACY: any).
        const int mode = iArg(args, 0);
        static const bool legacy = SDL_getenv("GD09_SOLOUNLOCK_LEGACY") != nullptr;
        for (const SoloVenue& v : m.data.soloVenues) {
            if (!legacy && v.type != mode) continue;
            for (size_t i : v.events)
                if (m.soloStatus(*this, m.data.soloEvents[i]) == 2) return r = Value::obj(m.eventObj(m.data.soloEvents[i], false)), true;
        }
        return true;
    }
    if (msg == "set_random_songs") {
        m.setlist = m.event ? m.eventSongs(m.event->ev, false, d.instrument) : std::vector<std::string>{};
        m.songIndex = 0;
        m.songStars.clear();
        return true;
    }
    if (msg == "next_song") {
        if (m.setlist.empty() && m.event) m.setlist = m.eventSongs(m.event->ev, false, d.instrument);
        return r = Value::symbol(m.songIndex < m.setlist.size() ? m.setlist[m.songIndex] : std::string()), true;
    }
    if (msg == "complete_song") {
        m.lastStars = iArg(args, 0), m.lastScore = iArg(args, 1);
        m.songStars.push_back(m.lastStars);
        d.score += m.lastScore;
        if (m.songIndex < m.setlist.size()) {
            int& best = d.songScores[std::to_string(std::clamp(d.difficulty, 0, 3)) + ":" + m.setlist[m.songIndex]];
            best = std::max(best, m.lastScore);
        }
        ++m.songIndex;
        return true;
    }
    if (msg == "last_song") return r = Value::integer(m.songIndex + 1 >= m.setlist.size() ? 1 : 0), true;  // the song now playing is the set list's last (endgame.dta asks before complete_song) [C data]
    if (msg == "first_song") return r = Value::integer(m.songIndex == 0 ? 1 : 0), true;
    if (msg == "num_completed") return r = Value::integer(int(m.songIndex)), true;
    if (msg == "is_winning") {
        // TourCharLocal is_winning (vfunc +0x5c, RB 0x823E47E0 -> 0x823CFA58,
        // read in assembly) [C]: the last town, in the data's order, whose
        // first venue is a normal one with open events at the difficulty
        // (Easy: tier3_2, songs 26-30; else moscow, 41-45) is the
        // character's town, and the event playing is the only one of that
        // town's open events not yet completed: this gig ends the tour.
        // GD09_TOURWIN_LEGACY: the flag endgame.dta sets from it (never set).
        if (SDL_getenv("GD09_TOURWIN_LEGACY")) return r = Value::integer(m.winning ? 1 : 0), true;
        const int dd = std::clamp(d.difficulty, 0, 3);
        std::string last;
        for (auto t = m.data.soloTowns.rbegin(); t != m.data.soloTowns.rend() && last.empty(); ++t)
            for (const SoloVenue& v : m.data.soloVenues)
                if (v.town == *t) {
                    if (v.type == 0 && !m.soloOpenEvents(d, dd, v).empty()) last = *t;
                    break;  // the town's first venue
                }
        if (last.empty() || last != d.town || !m.event) return r = Value::integer(0), true;
        std::string unplayed;
        for (const SoloVenue& v : m.data.soloVenues) {
            if (v.town != last) continue;
            for (size_t i : m.soloOpenEvents(d, dd, v)) {
                if (m.soloCompleted(d, dd, m.data.soloEvents[i])) continue;
                if (!unplayed.empty()) return r = Value::integer(0), true;
                unplayed = m.data.soloEvents[i].key();
            }
        }
        return r = Value::integer(unplayed == m.event->ev.key() ? 1 : 0), true;
    }
    if (msg == "reward") return r = Value::integer(m.reward()), true;
    if (msg == "complete_event") {
        // TourCharLocal complete_event (RB 0x823E1178) [C]: the first time
        // at the difficulty, an event whose song is a bonus song unlocks the
        // next bonus song; the event's outfit; paid the reward.
        if (!m.event) return true;
        const std::string key = std::to_string(d.difficulty) + ":" + m.event->ev.key();
        const bool first = !d.stars.count(key);
        const int dd = std::clamp(d.difficulty, 0, 3);
        const std::vector<std::string> towns0 = m.soloOpenTowns(d, dd);
        if (first) {
            const std::vector<std::string> songs = m.eventSongs(m.event->ev, false, d.instrument);
            const SongInfo* si = nullptr;
            for (const SongInfo& s : m.ui().host().songs())
                if (!songs.empty() && s.id == songs[0]) si = &s;
            if (si && si->unlockable) d.unlocks[dd] = m.unlocksAt(d, dd) + 1;
        }
        d.stars[key] = std::max(d.stars[key], m.lastStars);
        m.pay(*this, m.reward());
        // The event's outfit for the instrument and gender (the reward).
        if (first)
            if (const DataNode* o = m.event->ev.node->find("outfit"))
                if (const DataNode* inst = o->find(d.instrument == "bass" ? "guitar" : d.instrument))
                    if (const DataNode* g = inst->find(d.gender)) d.owned.insert(text(g, 2));
        // A new town: one the event opened (RB 0x823E5BB8's list grew) and
        // not seen yet [I: RB's new_town is not read].
        d.newTown.clear();
        for (const std::string& t : m.soloOpenTowns(d, dd))
            if (std::find(towns0.begin(), towns0.end(), t) == towns0.end() && !d.seenTowns.count(t)) {
                d.newTown = t;
                break;
            }
        m.save();
        return true;
    }
    if (msg == "new_town") return r = Value::symbol(d.newTown), true;
    if (msg == "add_seen_town") return d.seenTowns.insert(sArg(args, 0)), d.newTown.clear(), true;
    if (msg == "unlock_town") return r = Value::symbol(d.newTown), true;
    if (msg == "new_unlock") return r = Value::symbol(m.newUnlock(d)), true;
    if (msg == "advance_new_unlock") {
        // The announced unlock is seen (RB 0x823E6AF0's record +0x30) [I: the record written].
        const std::string u = m.newUnlock(d);
        if (!u.empty()) d.seenUnlocks[std::clamp(d.difficulty, 0, 3)].insert(u);
        return m.save(), true;
    }
    if (msg == "add_seen_hint") return d.seenHints.insert(sArg(args, 0)), true;
    if (msg == "is_venue_type_unlocked") {
        // An open town has a normal venue of that kind (RB 0x823E0010) [C].
        const int dd = std::clamp(d.difficulty, 0, 3);
        for (const std::string& t : m.soloOpenTowns(d, dd))
            for (const SoloVenue& v : m.data.soloVenues)
                if (v.town == t && v.type == 0 && !v.events.empty() && v.venue == sArg(args, 0)) return r = Value::integer(1), true;
        return true;
    }
    if (msg == "is_local") return r = Value::integer(1), true;
    if (msg == "next_any_index") return r = Value::integer(-1), true;
    return false;
}

int RbMeta::soloStatus(const RbCharObj& c, const TourEvent& e) {
    const int dd = std::clamp(c.d.difficulty, 0, 3);
    const std::vector<std::string> towns = soloOpenTowns(c.d, dd);
    if (std::find(towns.begin(), towns.end(), e.town) == towns.end()) return 0;
    for (const SoloVenue& v : data.soloVenues) {
        if (v.town != e.town || v.venue != e.venue) continue;
        for (size_t i : soloOpenEvents(c.d, dd, v))
            if (data.soloEvents[i].key() == e.key()) return soloCompleted(c.d, dd, e) ? 1 : 2;
    }
    return 0;
}

std::string RbMeta::newUnlock(const CharData& c) {
    // new_unlock (RB 0x823DE7F8) [C]: with more bonus songs unlocked than
    // num_initial_unlock_songs, the newest one of the instrument's bonus
    // list (index unlocked - initial), unless already announced at the
    // difficulty or a harder one (RB 0x823DE770).
    const int dd = std::clamp(c.difficulty, 0, 3);
    const int have = unlockProgress(c, dd);
    if (have == data.initialUnlocks) return {};
    const std::vector<std::string>& l = ranked(c.instrument, true);
    const long k = long(have) - data.initialUnlocks;
    if (k < 0 || k >= long(l.size())) return {};
    for (int d = dd; d < 4; ++d)
        if (c.seenUnlocks[d].count(l[size_t(k)])) return {};
    return l[size_t(k)];
}

void RbMeta::pay(RbCharObj& c, int amount) {
    const DataNode* most = data.solo ? data.solo->find("max_money") : nullptr;
    c.d.money = int(std::min<long long>(most ? num(most) : 999999999, (long long)c.d.money + amount));
}

void RbMeta::setBuzz(RbBandObj& b, int buzz) {
    // GD09_BUZZCAP_LEGACY=1: capped by the vehicle [I]. Else the cap is
    // applied to a gig's gain (buzzGain, RB 0x8240A088) and here only kept
    // at 0 or more [I: RB 0x823EE188 not read].
    if (SDL_getenv("GD09_BUZZCAP_LEGACY")) {
        const DataNode* caps = buzzBlock() ? buzzBlock()->find("buzz_caps") : nullptr;
        const int k = b.d.items.count("tour_vehicle_jet") ? 4 : b.d.items.count("tour_vehicle_bus") ? 3 : b.d.items.count("tour_vehicle_van") ? 2 : 1;
        const int cap = num(caps, size_t(k), 999999999);
        b.d.buzz = std::clamp(buzz, 0, cap);
    } else {
        b.d.buzz = std::max(0, buzz);
    }
    b.d.fans = buzzToFans(b.d.buzz);
}

// The band's difficulty: the lowest of its players' (RB 0x823EDED8 over
// the members) [C; I: the session's joined players].
int bandMinDifficulty(UiManager& ui) {
    int d = 3;
    const Session& s = ui.session();
    for (int p = 0; p < 4; ++p)
        if (s.joined(p)) d = std::min(d, std::clamp(s.players[size_t(p)].difficulty, 0, 3));
    return d;
}

void RbMeta::stepMoments(RbBandObj& b) {
    b.d.nextMoment.clear();
    const auto [lo, hi] = momentFrequency();
    if (b.d.momentCountdown < 0) b.d.momentCountdown = randBelow(lo, hi + 1);
    if (b.d.momentCountdown == 0 || --b.d.momentCountdown != 0) return;
    b.d.momentCountdown = randBelow(lo, hi + 1);
    const int level = vehicleLevel(b);
    const DataNode* v = momentsBlock() ? momentsBlock()->find("vehicles") : nullptr;
    if (!v || level < 1 || size_t(level) >= v->children.size() || !v->children[size_t(level)].isList()) return;
    const DataNode& list = v->children[size_t(level)];
    const int n = int(list.children.size()) - 1;
    if (n < 1) return;
    if (int(b.d.usedMoments.size()) >= n) b.d.usedMoments.clear();
    std::string pick;
    for (int guard = 0; guard < 1000; ++guard) {
        const DataNode& m = list.children[size_t(randBelow(1, n + 1))];
        pick = m.isList() && !m.children.empty() ? m.children[0].s : std::string();
        if (std::find(b.d.usedMoments.begin(), b.d.usedMoments.end(), pick) == b.d.usedMoments.end()) break;
    }
    b.d.usedMoments.push_back(pick);
    b.d.nextMoment = pick;
}

int RbMeta::vehicleLevel(const RbBandObj& b) const {
    const DataNode* moments = data.band ? data.band->find("moments") : nullptr;
    const DataNode* vehicles = moments ? moments->find("vehicles") : nullptr;
    // RB2: (vehicles tour_vehicle_van tour_vehicle_bus tour_vehicle_jet ...) at the top [C data].
    if (data.rb2) vehicles = data.band ? data.band->find("vehicles") : nullptr;
    int level = 0;
    for (size_t i = 1; vehicles && i < vehicles->children.size(); ++i) {
        const DataNode& v = vehicles->children[i];
        const std::string name = v.isList() ? text(&v, 0) : v.isText() ? v.s : std::string();
        if (b.d.items.count(name)) level = int(i);
    }
    return level;
}

std::vector<std::string> RbMeta::openTowns(const RbBandObj& b) const {
    std::vector<std::string> v;
    if (data.bwtLegacy) return data.bandTowns;
    const int level = vehicleLevel(b);
    for (const BandTown& t : data.world)
        if (travelNeed(b.d.hometown, t.name) <= level) v.push_back(t.name);
    return v;
}

std::vector<TourEvent> RbMeta::bandInstances(const RbBandObj& b) const {
    std::vector<TourEvent> out;
    if (data.bwtLegacy) {
        for (TourEvent e : data.bandEvents) {
            e.place = townOf(e, b);
            out.push_back(std::move(e));
        }
        return out;
    }
    for (const BandTown& t : data.world) {
        const std::string tier = tierFor(b.d.hometown, t.name);
        for (size_t v = 0; v < t.venues.size(); ++v) {
            const std::string& kind = t.venues[v].first;
            const bool last = v + 1 == t.venues.size();
            for (const TourEvent& e : data.bandEvents) {
                const bool fromTier = !tier.empty() && e.town == tier && (e.venue == kind || (last && e.venue == "last"));
                const bool own = e.town == t.name && e.venue == kind;
                if (!fromTier && !own) continue;
                TourEvent x = e;
                x.dataTown = e.town, x.dataVenue = e.venue;
                x.town = x.place = t.name, x.venue = kind;
                out.push_back(std::move(x));
            }
        }
    }
    return out;
}

// C26: Rock Band 2's tour_world.dta keeps its macros as symbols in the
// boot data ((random_easy (songs RANDOM_EASY RANDOM_EASY)
// PREREQ_GENERIC_SMALL_CLUB), #define PREREQ_GENERIC_SMALL_CLUB ((fame
// (world 3)) (money_per_star 5))) [C data]; a macro's use stands for its
// value's elements (DTA's #define) [I: as the script loader expands them].
static void collectDefines(const DataNode& n, std::map<std::string, const DataNode*>& out) {
    for (size_t i = 0; i < n.children.size(); ++i) {
        const DataNode& c = n.children[i];
        if (c.type == DataNode::Type::Define && i + 1 < n.children.size()) out[c.s] = &n.children[i + 1];
        else if (c.isList()) collectDefines(c, out);
    }
}
static void expandDefines(DataNode& n, const std::map<std::string, const DataNode*>& defs, int depth = 0) {
    if (depth > 8) return;
    std::vector<DataNode> kids;
    kids.reserve(n.children.size());
    for (DataNode& c : n.children) {
        if (c.type == DataNode::Type::Symbol)
            if (auto it = defs.find(c.s); it != defs.end()) {
                if (it->second->isList())
                    for (const DataNode& v : it->second->children) {
                        DataNode copy = v;
                        if (copy.isList()) expandDefines(copy, defs, depth + 1);
                        kids.push_back(std::move(copy));
                    }
                else kids.push_back(*it->second);
                continue;
            }
        if (c.isList()) expandDefines(c, defs, depth);
        kids.push_back(std::move(c));
    }
    n.children = std::move(kids);
}

void RbMeta::loadRb2(const DataNode* tour, const DataNode* world) {
    data.rb2 = true;
    {
        // The boot tree drops the file's #defines: the file again, through
        // the script loader (config/macros.dta first), gives them.
        std::map<std::string, const DataNode*> defs;
        ScriptLoader loader(ui_.data());
        try {
            loader.load("config/macros.dta");
            loader.load("config/tour_world.dta");
        } catch (const std::exception& e) {
            SDL_Log("rb meta: config/tour_world.dta: %s", e.what());
        }
        for (const auto& [k, v] : loader.macros) defs[k] = &v;
        if (const DataNode* boot = ui_.bootTree()) collectDefines(*boot, defs);
        SDL_Log("rb meta: rb2 tour macros %zu", defs.size());
        if (!defs.empty()) {
            auto copy = std::make_unique<DataNode>(*world);
            expandDefines(*copy, defs);
            world = copy.get();
            data.townFiles.push_back(std::move(copy));
        }
    }
    data.band = world;
    if (const DataNode* h = tour->find("default_hometown")) data.hometown = text(h);
    if (const DataNode* mo = tour->find("default_money")) data.money = num(mo);
    // The tiers: each a list of groups, a group per venue of the town that
    // plays the tier (small club, big club ...), the last group the town's
    // last venue (PREREQ_GENERIC_LAST) [C data; I: the groups' venues].
    static const char* const kKinds[] = {"small_club", "big_club", "theater", "arena"};
    for (const auto& [tier, tn] : entries(world->find("tiers"))) {
        data.tiers.push_back(tier);
        std::vector<const DataNode*> groups;
        for (size_t i = 1; i < tn->children.size(); ++i)
            if (tn->children[i].isList()) groups.push_back(&tn->children[i]);
        for (size_t g = 0; g < groups.size(); ++g) {
            const std::string venue = g + 1 == groups.size() && groups.size() > 1 ? std::string("last") : std::string(kKinds[std::min<size_t>(g, 3)]);
            for (const DataNode& en : groups[g]->children)
                if (en.isList() && !en.children.empty() && en.children[0].isText()) data.bandEvents.push_back({tier, venue, en.children[0].s, &en, {}, {}, {}});
        }
    }
    // The towns, each with its own venues ((venues #include ../tour/<town>.dta):
    // (<kind> <world venue> (<event> ...) ...)) [C data].
    for (const auto& [t, tn] : entries(world->find("towns"))) {
        BandTown bt;
        bt.name = t, bt.order = num(tn->find("order"));
        bt.region1 = text(tn->find("continent"));
        if (const DataNode* vs = tn->find("venues"))
            for (size_t i = 1; i < vs->children.size(); ++i) {
                const DataNode& vn = vs->children[i];
                if (!vn.isList() || vn.children.empty() || !vn.children[0].isText()) continue;
                const std::string kind = vn.children[0].s;
                bt.venues.emplace_back(kind, vn.children.size() > 1 && vn.children[1].isText() ? vn.children[1].s : std::string());
                for (size_t k = 2; k < vn.children.size(); ++k) {
                    const DataNode& en = vn.children[k];
                    if (en.isList() && !en.children.empty() && en.children[0].isText()) data.bandEvents.push_back({t, kind, en.children[0].s, &en, {}, {}, {}});
                }
            }
        data.bandTowns.push_back(t);
        data.world.push_back(std::move(bt));
    }
}

std::string RbMeta::rb2TierFor(const std::string& home, const std::string& town) const {
    const BandTown* h = worldTown(home);
    if (!worldTown(town) || data.tiers.empty()) return {};
    if (!h || home == town) return data.tiers.front();
    std::vector<const BandTown*> rest;
    for (const BandTown& t : data.world)
        if (&t != h) rest.push_back(&t);
    auto rank = [h](const BandTown* t) { return t->region1 == h->region1 && !t->region1.empty() ? 0 : t->region1.empty() ? 2 : 1; };
    std::stable_sort(rest.begin(), rest.end(), [&](const BandTown* a, const BandTown* b) {
        if (rank(a) != rank(b)) return rank(a) < rank(b);
        return std::abs(a->order - h->order) < std::abs(b->order - h->order);
    });
    for (size_t k = 0; k < rest.size(); ++k)
        if (rest[k]->name == town) return data.tiers[std::min(k + 1, data.tiers.size() - 1)];
    return {};
}

std::vector<RbCharObj*> RbMeta::localMembers(RbBandObj* band) {
    std::vector<RbCharObj*> v;
    RbBandObj* b = band ? band : bandPerf();
    for (int p = 0; p < 4; ++p) {
        if (!ui_.session().players[size_t(p)].participating) continue;
        const Value pc = in_.send("game", "get_player_config", {Value::integer(p)});
        auto* c = pc.object ? dynamic_cast<RbCharObj*>(in_.send(pc.object, "get_char", {}).object) : nullptr;
        if (!c || std::find(v.begin(), v.end(), c) != v.end()) continue;
        v.push_back(c);
        if (b && std::find(b->d.members.begin(), b->d.members.end(), c->d.name) == b->d.members.end()) b->d.members.push_back(c->d.name);
    }
    return v;
}

// ----------------------------------------------------------------- bands

// Audit 3 batch 4 (A3-095, rules2 8.1 / 8.2): PLAY CHALLENGE's data
// (config/tour_challenge.dta: (<name> (diff_tier n) (songs ...) (prereqs
// (all|any ...)) (min_players n) (instruments (...)) (show_list_name)
// (char_unlock (token ..))) [C data]; the tier names are band.dta's
// (song_groupings (rank ((band generic_tierN)) ...)) as
// tour_challenge_generic_tierN [C data: the tokens; I: the pairing].
// GD09_CHALLENGE_LEGACY=1: PLAY CHALLENGE goes where CONTINUE TOUR goes.
bool challengeLegacy() {
    static const bool l = SDL_getenv("GD09_CHALLENGE_LEGACY") != nullptr;
    return l;
}
struct ChallengeInfo {
    std::string name;
    int tier = 0;
    std::vector<std::string> songs;
    std::string prereqMode;  // all / any / '' none
    std::vector<std::string> prereqs;
    int minPlayers = 1;
    std::vector<std::string> instruments;
    bool showListName = false;
    std::string charUnlock;
    std::string coverArt;  // rules4 §4.1: (cover_art "band0")
};
const std::vector<ChallengeInfo>& challenges(UiManager& ui) {
    static std::vector<ChallengeInfo> out;
    static bool loaded = false;
    if (loaded) return out;
    loaded = true;
    try {
        const DataNode root = parseDtb(ui.data().read("config/gen/tour_challenge.dtb"));
        for (const DataNode& c : root.children) {
            if (!c.isList() || c.children.empty() || !c.children[0].isText() || !c.find("diff_tier")) continue;
            ChallengeInfo ci;
            ci.name = c.children[0].s;
            ci.tier = num(c.find("diff_tier"));
            if (const DataNode* sg = c.find("songs"))
                for (size_t i = 1; i < sg->children.size(); ++i)
                    if (sg->children[i].isText()) ci.songs.push_back(sg->children[i].s);
            if (const DataNode* pr = c.find("prereqs"))
                for (size_t i = 1; i < pr->children.size(); ++i)
                    if (const DataNode& q = pr->children[i]; q.isList() && !q.children.empty()) {
                        ci.prereqMode = q.children[0].s;
                        for (size_t k = 1; k < q.children.size(); ++k)
                            if (q.children[k].isText()) ci.prereqs.push_back(q.children[k].s);
                    }
            if (const DataNode* mp = c.find("min_players")) ci.minPlayers = num(mp);
            if (const DataNode* ins = c.find("instruments"))
                for (size_t i = 1; i < ins->children.size(); ++i) {
                    const DataNode& q = ins->children[i];
                    if (q.isText()) ci.instruments.push_back(q.s);
                    else if (q.isList())
                        for (const DataNode& w : q.children)
                            if (w.isText()) ci.instruments.push_back(w.s);
                }
            ci.showListName = flag(c.find("show_list_name"), false);
            if (const DataNode* ca = c.find("cover_art")) ci.coverArt = text(ca);
            if (const DataNode* cu = c.find("char_unlock"))
                if (const DataNode* t = cu->find("token")) ci.charUnlock = text(t);
            out.push_back(ci);
        }
    } catch (const std::exception& e) {
        SDL_Log("rb meta: tour_challenge.dtb: %s", e.what());
    }
    return out;
}
const ChallengeInfo* challengeInfo(UiManager& ui, const std::string& n) {
    for (const ChallengeInfo& c : challenges(ui))
        if (c.name == n) return &c;
    return nullptr;
}
int challengeTiers(UiManager& ui) {
    int n = 0;
    for (const ChallengeInfo& c : challenges(ui)) n = std::max(n, c.tier + 1);
    return n;
}
std::string challengeTierToken(UiManager& ui, int tier) {
    if (const DataNode* boot = ui.bootTree())
        if (const DataNode* sg = boot->find("song_groupings"))
            if (const DataNode* rank = sg->find("rank"); rank && tier >= 0 && size_t(tier + 1) < rank->children.size())
                if (const DataNode* b = rank->children[size_t(tier + 1)].find("band")) return "tour_challenge_" + text(b);
    return "tour_challenge_generic_tier" + std::to_string(tier + 1);
}
// The challenge being looked at (the challenge list's focus, {tour event}
// on the challenge screens).
std::string gChallenge;
// {tour event} on the challenge screens.
class RbChallengeEventObj : public ScriptObject {
public:
    RbChallengeEventObj(UiManager& ui) : ScriptObject("challenge_event", "TourChallengeEvent"), ui_(ui) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        const ChallengeInfo* c = challengeInfo(ui_, gChallenge);
        r = Value::integer(0);
        if (msg == "name") return r = Value::symbol(gChallenge), true;
        if (msg == "display_name") return r = Value::string(c ? ui_.localize(c->name) : std::string()), true;
        if (msg == "description") {
            // "%i Songs, %s" (tour_challenge_description): the songs, the tier [C data].
            if (!c) return r = Value::string(""), true;
            std::string f = ui_.localize("tour_challenge_description");
            char buf[256];
            SDL_snprintf(buf, sizeof buf, f.empty() ? "%i Songs, %s" : f.c_str(), int(c->songs.size()), ui_.localize(challengeTierToken(ui_, c->tier)).c_str());
            return r = Value::string(buf), true;
        }
        if (msg == "total_stars") return r = Value::integer(c ? int(c->songs.size()) * 5 : 0), true;
        if (msg == "char_unlock_token") return r = Value::symbol(c ? c->charUnlock : std::string()), true;
        if (msg == "num_songs") return r = Value::integer(c ? int(c->songs.size()) : 0), true;
        if (msg == "is_battle" || msg == "is_expired") return true;
        if (msg == "get") return r = Value::symbol(""), true;
        (void)in, (void)args;
        return false;
    }

private:
    UiManager& ui_;
};

bool RbBandObj::handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) {
    (void)in;
    r = Value::integer(0);
    RbMeta& m = meta_;
    if (m.data.rb2 && rb2Native(in, msg, args, r)) return true;
    r = Value::integer(0);
    if (msg == "band_name") return r = Value::string(d.name), true;
    if (msg == "set_band_name") return d.name = sArg(args, 0), true;
    if (msg == "motto") return r = Value::string(d.motto), true;
    if (msg == "set_motto") return d.motto = sArg(args, 0), true;
    if (msg == "hometown") return r = Value::symbol(d.hometown), true;
    if (msg == "set_hometown") return d.hometown = sArg(args, 0), true;
    if (msg == "init") {
        if (!d.created[0]) {
            const time_t now = time(nullptr);
            const tm* lt = localtime(&now);
            if (lt) d.created[0] = lt->tm_year + 1900, d.created[1] = lt->tm_mon + 1, d.created[2] = lt->tm_mday;
        }
        return d.finalized = true, d.town = d.hometown, m.localMembers(this), m.save(), true;
    }
    if (msg == "is_finalized") return r = Value::integer(d.finalized ? 1 : 0), true;
    if (msg == "is_local") return r = Value::integer(1), true;
    if (msg == "update_members" || msg == "update_data" || msg == "set_dirty" || msg == "print_guid") return true;
    if (msg == "has_logo_patch") return true;
    if (msg == "logo_patch" || msg == "edit_logo_patch") return true;  // no band logo yet (the patch creator, GD09-022)
    if (msg == "win_difficulty" || msg == "min_difficulty") return r = Value::integer(d.minDifficulty), true;
    if (msg == "min_difficulty_sym") return r = Value::symbol(kDiffSyms[std::clamp(d.minDifficulty, 0, 3)]), true;
    // The band's leader's character (its first member [I]): session_mgr update_band_leader.
    if (msg == "leader_char_name") return r = d.members.empty() ? Value::integer(0) : Value::string(d.members.front()), true;
    if (msg == "get_band_member_for_slot") {
        return r = Value::list({Value::integer(0), Value::string(""), Value::integer(0)}), true;
    }
    if (msg == "world_fame" || msg == "total_fame_stars") return r = Value::integer(m.bandFame(*this, "")), true;
    if (msg == "fans") return r = Value::integer(d.fans), true;
    if (msg == "money") {
        // The members' characters' money summed (TourBand money, RB 0x823EDAA0) [C].
        int sum = 0;
        for (const std::string& n : d.members)
            if (RbCharObj* c = m.charNamed(n)) sum += c->d.money;
        return r = Value::integer(sum), true;
    }
    if (msg == "cheat_add_money") return d.money += iArg(args, 0), true;
    if (msg == "buzz") return r = Value::integer(d.buzz), true;
    if (msg == "buzz_achievement") {
        const DataNode* buzz = m.data.band ? m.data.band->find("buzz") : nullptr;
        return r = Value::integer(num(buzz ? buzz->find("buzz_achievement") : nullptr, 1, 1000)), true;
    }
    if (msg == "buzz_to_fans") return r = Value::integer(m.buzzToFans(iArg(args, 0))), true;
    if (msg == "adjust_buzz") return m.setBuzz(*this, d.buzz + iArg(args, 0)), true;
    if (msg == "town_fame") return r = Value::integer(m.bandFame(*this, args.empty() ? d.town : sArg(args, 0))), true;
    if (msg == "total_town_fame" || msg == "total_venue_fame") {
        // The stars a town's (venue's) events can give: [I] (RB 0x823F01A8
        // sums its events, not read): max_stars_per_song x the songs of each
        // (GD09_BWTTOWNS_LEGACY: 5 an event).
        int n = 0;
        const std::string t = args.empty() ? d.town : sArg(args, 0);
        const int per = num(m.data.band ? m.data.band->find("max_stars_per_song") : nullptr, 1, 5);
        for (const TourEvent& e : m.bandInstances(*this)) {
            if (e.where() != t || (msg == "total_venue_fame" && e.venue != d.venue)) continue;
            const DataNode* songs = e.node ? e.node->find("songs") : nullptr;
            n += m.data.bwtLegacy ? 5 : per * std::max(1, songs ? int(songs->children.size()) - 1 : 1);
        }
        return r = Value::integer(n), true;
    }
    if (msg == "venue_fame") {
        int f = 0;
        for (const auto& [k, s] : d.stars) f += k.rfind(d.town + "/" + d.venue + "/", 0) == 0 ? s : 0;
        return r = Value::integer(f), true;
    }
    if (msg == "town") return r = Value::symbol(d.town), true;
    if (msg == "venue") return r = Value::symbol(d.venue), true;
    if (msg == "set_town") return d.town = sArg(args, 0), true;
    if (msg == "set_venue") return d.venue = sArg(args, 0), true;
    // Leaving home: another town open (RB 0x823CE850 asks the open towns,
    // vfunc +0x48) [C; I: more than the hometown] (GD09_BWTTOWNS_LEGACY:
    // the van); another venue at home, a first gig [I].
    if (msg == "can_leave_hometown") {
        if (m.data.bwtLegacy) return r = Value::integer(d.items.count("tour_vehicle_van") ? 1 : 0), true;
        return r = Value::integer(m.openTowns(*this).size() > 1 ? 1 : 0), true;
    }
    if (msg == "can_leave_home_venue") return r = Value::integer(d.stars.empty() ? 0 : 1), true;
    if (msg == "venue_status") {
        for (const TourEvent& e : m.bandInstances(*this))
            if (e.where() == d.town && e.venue == sArg(args, 0) && m.bandStatus(*this, e) != 0) return r = Value::integer(2), true;
        return true;
    }
    if (msg == "num_new_town_events" || msg == "num_new_venue_events") {
        int n = 0;
        for (const TourEvent& e : m.bandInstances(*this))
            if (e.where() == d.town && (msg == "num_new_town_events" || e.venue == d.venue) && m.bandStatus(*this, e) == 2) ++n;
        return r = Value::integer(n), true;
    }
    if (msg == "set_event") {
        if (const std::optional<TourEvent> e = m.bandEvent(*this, sArg(args, 0))) {
            d.event = e->name;
            m.event = m.eventObj(*e, true);
            m.setlist = m.eventSongs(*e, true, "band");
            m.songIndex = 0;
            m.lastStars = m.lastScore = 0;
            m.songStars.clear();
            if (SDL_getenv("GD09_UILOG")) {
                std::string l;
                for (const std::string& x : m.setlist) l += " " + x;
                SDL_Log("tour: band event %s/%s/%s:%s", e->town.c_str(), e->venue.c_str(), e->name.c_str(), l.c_str());
            }
        }
        return true;
    }
    if (msg == "event_status") {
        const RbEventObj* e = args.empty() ? m.event : dynamic_cast<RbEventObj*>(args[0].object);
        if (!e && !args.empty())
            if (const std::optional<TourEvent> te = m.bandEvent(*this, sArg(args, 0))) return r = Value::integer(m.bandStatus(*this, *te)), true;
        return r = Value::integer(e ? m.bandStatus(*this, e->ev) : 0), true;
    }
    if (msg == "next_any_index") {
        for (size_t i = m.songIndex; i < m.setlist.size(); ++i)
            if (m.setlist[i] == "any") return r = Value::integer(int(i)), true;
        return r = Value::integer(-1), true;
    }
    if (msg == "set_any_song") {
        for (std::string& s : m.setlist)
            if (s == "any") return s = sArg(args, 0), true;
        return true;
    }
    if (msg == "set_random_songs") return true;
    if (msg == "next_song") return r = Value::symbol(m.songIndex < m.setlist.size() ? m.setlist[m.songIndex] : std::string()), true;
    if (msg == "complete_song") {
        if (m.songIndex < m.setlist.size() && m.setlist[m.songIndex] != "any") {
            d.played.insert(m.setlist[m.songIndex]);
            int& best = d.songScores[m.setlist[m.songIndex]];
            best = std::max(best, iArg(args, 1));
        }
        m.lastStars += iArg(args, 0), m.lastScore += iArg(args, 1);
        m.songStars.push_back(iArg(args, 0));
        ++m.songIndex;
        return true;
    }
    if (msg == "last_song") return r = Value::integer(m.songIndex + 1 >= m.setlist.size() ? 1 : 0), true;  // the song now playing is the set list's last (endgame.dta asks before complete_song) [C data]
    if (msg == "first_song") return r = Value::integer(m.songIndex == 0 ? 1 : 0), true;
    if (msg == "num_completed") return r = Value::integer(int(m.songIndex)), true;
    if (msg == "is_winning" || msg == "is_hardcore_winning") {
        // TourBand is_winning (vfunc +0x5c, RB 0x823EDB00) [C]: the event
        // awards win_item (tour_halloffame_complete) not yet owned, or is
        // hardcore winning: it awards hardcore_item (tour_bwt_complete, RB
        // 0x823EC428). GD09_TOURWIN_LEGACY: the flag endgame.dta sets from it.
        if (SDL_getenv("GD09_TOURWIN_LEGACY")) return r = Value::integer(m.winning ? 1 : 0), true;
        const std::string award = m.event && m.event->ev.node ? text(m.event->ev.node->find("award_item")) : std::string();
        const std::string win = text(m.data.band ? m.data.band->find("win_item") : nullptr);
        const std::string hard = text(m.data.band ? m.data.band->find("hardcore_item") : nullptr);
        const bool hardcore = !award.empty() && award == hard;
        const bool winning = (!award.empty() && award == win && !d.items.count(win)) || hardcore;
        return r = Value::integer((msg == "is_winning" ? winning : hardcore) ? 1 : 0), true;
    }
    if (msg == "reward") return r = Value::integer(m.reward()), true;
    if (msg == "complete_event") {
        // Audit 3 batch 4 (A3-095): a challenge keeps its best stars
        // ("challenge:<name>": played) and pays (money_per_star) a star
        // to each local member [C data: TC_MONEY_TIERn; I: the payment rule].
        if (eventType == 1 && !gChallenge.empty() && !challengeLegacy()) {
            const std::string key = "challenge:" + gChallenge;
            const bool first = !d.stars.count(key);
            d.stars[key] = std::max(first ? 0 : d.stars[key], m.lastStars);
            int perStar = 0;
            try {
                const DataNode root = parseDtb(m.ui().data().read("config/gen/tour_challenge.dtb"));
                if (const DataNode* c = root.find(gChallenge)) perStar = num(c->find("money_per_star"));
            } catch (const std::exception&) {
            }
            if (perStar > 0 && first)
                for (RbCharObj* c : m.localMembers()) m.pay(*c, perStar * m.lastStars);
            return m.save(), true;
        }
        if (!m.event) return true;
        const int songs = std::max<int>(1, int(m.setlist.size()));
        const int stars = m.lastStars / songs;
        // Every local member's character is paid the whole reward (pay,
        // RB 0x823EE4A0: each member's character's own pay) [C].
        const int reward = m.reward();
        for (RbCharObj* c : m.localMembers()) m.pay(*c, reward);
        // Buzz (RB 0x823EF7D0) [C]: the venue's (buzz (venues (<venue>
        // (performance (row) ...)))): the row the event's last performance
        // (new_performance for a first gig), the column the average stars
        // (2 at least) - 2, each clamped to the table; fans follow the buzz
        // (RB 0x823EE350).
        const int before = d.stars.count(m.event->ev.key()) ? d.stars[m.event->ev.key()] / songs : -1;
        int change = m.buzzChange(m.event->ev.venue, before, stars);
        const int fans0 = d.fans;
        if (!RbMeta::momentsLegacy()) {
            // GD09-125 (RB 0x8240A088) [C]: the active moment's (buzz_change
            // ($avg_stars $buzz_change) ...) changes the gain; a gain is
            // capped at buzz_caps of the band's difficulty (a gain past it
            // only up to it, none when already over); a loss from a band
            // with buzz sets have_lost_fans; buzz_state is kTourBuzzCap (1)
            // when a gain reached the cap, kTourBuzzMaxCap (2) at Expert's.
            d.lostFans = false;
            if (const DataNode* mo = m.momentNode(d.activeMoment))
                if (const DataNode* fn = mo->find("buzz_change")) change = m.callMoment(*fn, stars, change);
            const DataNode* caps = m.buzzBlock() ? m.buzzBlock()->find("buzz_caps") : nullptr;
            const int diff = bandMinDifficulty(m.ui());
            const int cap = num(caps, size_t(diff + 1), 999999999), maxCap = num(caps, 4, 999999999);
            const int gain = change;
            if (change >= 1 && cap < d.buzz + change) change = std::max(0, std::min(change, cap - d.buzz));
            if (d.buzz != 0 && change < 0) d.lostFans = true;
            m.setBuzz(*this, d.buzz + change);
            d.buzzState = gain < 1 || d.buzz < cap ? 0 : (d.buzz == maxCap ? 2 : 1);
            if (SDL_getenv("GD09_MOMENTLOG"))
                SDL_Log("rb meta: gig %s: moment '%s', buzz %+d (gain %d, cap %d at difficulty %d) -> %d, state %d, lost fans %d",
                        m.event->ev.key().c_str(), d.activeMoment.c_str(), change, gain, cap, diff, d.buzz, d.buzzState, int(d.lostFans));
        } else {
            m.setBuzz(*this, d.buzz + change);
        }
        lastFansChange = d.fans - fans0;
        lastBuzzChange = change;
        d.stars[m.event->ev.key()] = std::max(d.stars[m.event->ev.key()], m.lastStars);
        // The medal: the lowest difficulty the band's players played the gig
        // at, the best kept [I: RB's record +0x18 writer not read].
        {
            int medal = 3;
            const Session& s = m.ui().session();
            for (int p = 0; p < 4; ++p)
                if (s.joined(p)) medal = std::min(medal, std::clamp(s.players[size_t(p)].difficulty, 0, 3));
            auto it = d.medals.find(m.event->ev.key());
            d.medals[m.event->ev.key()] = it == d.medals.end() ? medal : std::max(it->second, medal);
        }
        const std::string award = text(m.event->ev.node->find("award_item"));
        // GD09-122: TourBand complete_event (RB 0x823EF0F0) [C]: the gig
        // that awards win_item gives each local member's character its
        // instrument's (win_instruments (<instrument> <item>)) item, the
        // category the instrument's (mic for vocals), when not owned, and
        // the gig's unlock is then win_instruments (the gig complete
        // screen's "You have been awarded clear instruments!") [C; I: a
        // member playing bass takes the bass entry]. GD09_WININSTR_LEGACY=1:
        // nothing awarded.
        d.eventUnlock.clear();
        static const bool winLegacy = SDL_getenv("GD09_WININSTR_LEGACY") != nullptr;
        const std::string winItem = text(m.data.band ? m.data.band->find("win_item") : nullptr);
        if (!winLegacy && !award.empty() && award == winItem)
            if (const DataNode* wi = m.data.band ? m.data.band->find("win_instruments") : nullptr) {
                const Session& s = m.ui().session();
                for (RbCharObj* c : m.localMembers()) {
                    std::string inst = c->d.instrument;
                    for (int p = 0; p < 4; ++p)
                        if (s.joined(p) && s.players[size_t(p)].character == c->name() && s.players[size_t(p)].trackType == 1) inst = "bass";
                    const std::string item = text(wi->find(inst));
                    if (item.empty() || c->d.owned.count(item)) continue;
                    c->d.owned.insert(item);
                    d.eventUnlock = "win_instruments";
                    SDL_Log("rb meta: %s (%s) awarded %s %s", c->d.name.c_str(), inst.c_str(), inst == "vocals" ? "mic" : inst.c_str(), item.c_str());
                }
            }
        if (!award.empty() && !d.items.count(award)) d.items.insert(award), d.unlockedItem = award;
        if (!RbMeta::momentsLegacy()) {
            // The moment was spent on this gig [I: where RB clears +0x74],
            // then the next one is drawn (RB 0x8240A768 after each gig).
            d.activeMoment.clear();
            m.stepMoments(*this);
            if (SDL_getenv("GD09_MOMENTLOG"))
                SDL_Log("rb meta: moments: %d gigs to the next, offered '%s' (vehicle level %d)", d.momentCountdown, d.nextMoment.c_str(), m.vehicleLevel(*this));
        }
        m.save();
        return true;
    }
    // A failed song costs the venue's lose_penalty in buzz (config/tour_band.dta
    // (buzz (venues (<venue> (lose_penalty n))))) [C data; I: when RB applies it].
    if (msg == "lose_song") {
        const int before = d.fans;
        if (!RbMeta::momentsLegacy() && d.buzz != 0 && m.losePenalty(d.venue.empty() && m.event ? m.event->ev.venue : d.venue) < 0) d.lostFans = true;
        m.setBuzz(*this, d.buzz + m.losePenalty(d.venue.empty() && m.event ? m.event->ev.venue : d.venue));
        lastFansChange = d.fans - before;
        return m.save(), true;
    }
    if (msg == "fans_lost_on_fail") return r = Value::integer(m.buzzToFans(d.buzz) - m.buzzToFans(std::max(0, d.buzz + m.losePenalty(d.venue)))), true;
    if (msg == "fans_change") return r = Value::integer(lastFansChange), true;
    if (msg == "fans_update_str") return r = Value::string(std::to_string(d.fans)), true;
    if (msg == "has_item") return r = Value::integer(d.items.count(sArg(args, 0)) ? 1 : 0), true;
    if (msg == "item_to_str") return r = Value::string("*"), true;
    if (msg == "can_win_item") {
        // An open gig awards it (award_item) [I].
        if (d.items.count(sArg(args, 0))) return true;
        for (const TourEvent& e : m.bandInstances(*this))
            if (text(e.node->find("award_item")) == sArg(args, 0) && m.bandStatus(*this, e) == 2) return r = Value::integer(1), true;
        return true;
    }
    if (msg == "have_lost_fans") return r = Value::integer(!RbMeta::momentsLegacy() && d.lostFans ? 1 : 0), true;
    if (msg == "unlocked_item") return r = Value::symbol(d.unlockedItem), true;
    if (msg == "clear_unlocked_item") return d.unlockedItem.clear(), true;
    if (msg == "add_seen_hint") return d.seenHints.insert(sArg(args, 0)), true;
    // GD09-125: the moment offered for the next gig (next_moment, RB's
    // LocalTourBand vfunc +0x8c; has_next_moment its != 0, RB 0x823F1550),
    // taken with set_active_moment <moment> | 0 (tour_active_moment_panel,
    // RB 0x824099B8); buzz_state (+0x160). GD09_MOMENTS_LEGACY=1: none.
    if (msg == "has_next_moment") return r = Value::integer(!RbMeta::momentsLegacy() && !d.nextMoment.empty() ? 1 : 0), true;
    if (msg == "next_moment") {
        if (RbMeta::momentsLegacy() || d.nextMoment.empty()) return true;
        return r = Value::list({Value::symbol(d.nextMoment)}), true;
    }
    if (msg == "set_active_moment") {
        const Value v = args.empty() ? Value::integer(0) : args[0];
        d.activeMoment = v.type == Value::Type::Array && v.array && !v.array->empty() ? (*v.array)[0].str() : std::string();
        if (SDL_getenv("GD09_MOMENTLOG")) SDL_Log("rb meta: active moment '%s'", d.activeMoment.c_str());
        return true;
    }
    if (msg == "buzz_state") return r = Value::integer(RbMeta::momentsLegacy() ? 0 : d.buzzState), true;
    if (msg == "event_unlock") return r = Value::symbol(d.eventUnlock), true;
    if (msg == "unlocked_venue_token" || msg == "unlocked_venue_town") return r = Value::symbol(""), true;
    if (msg == "is_town_complete") {
        for (const TourEvent& e : m.bandInstances(*this))
            if (e.where() == d.town && !d.stars.count(e.key())) return true;
        return r = Value::integer(1), true;
    }
    if (msg == "num_unlocked_events" || msg == "num_unlocked_venues" || msg == "num_unlocked_towns") return true;
    if (msg == "next_item_event" || msg == "find_event_town") return true;
    return false;
}

// C26: Rock Band 2's TourBand messages (ui/tour/*.dta, ui/tour_world/*.dta,
// ui/endgame/endgame.dta, ui/practice/practice_space's practice_space_panel)
// [C data: the messages and what the scripts do with them; I: the rules
// the original's code applies, each said below].
std::string RbMeta::rb2Hint(RbBandObj& b) {
    if (!b.d.finalized) return {};
    if (!b.d.seenHints.count("welcome") && bandFame(b, "") == 0 && b.d.stars.empty()) return "welcome";
    if (!b.d.seenHints.count("first_event") && !b.d.stars.empty()) return "first_event";
    // Audit 3 batch 5 (A3-120, rules2 8.4): tour_world.dta's new_venue hint
    // (one_off, tour_world_firstvenue_screen: "Congratulations!" and the
    // booker's invitation, tour_band_firstvenue with the venue's name) when a
    // gig has opened a venue; CONTINUE then goes on to CHOOSE VENUE [I:
    // measured, fa/sbs/nD_orig_gig2_done_offer.jpg]. GD09_NEWVENUEHINT_LEGACY=1: none.
    static const bool venueLegacy = SDL_getenv("GD09_NEWVENUEHINT_LEGACY") != nullptr;
    if (!venueLegacy && !b.d.seenHints.count("new_venue") && !b.newVenue.empty()) return "new_venue";
    return {};
}

// C26: Rock Band 2's tour moment (TourMoment: {{tour band} next_moment}
// is_null / moment_name / opportunity, seldiff.dta start_loading: a moment
// offered goes to tour_world_moment_screen first) [C data: the messages].
// The port offers none yet (the original's first gig has none: (moment_freq
// 2 3), config/tour_world.dta) [I]: the null moment.
class RbMomentObj : public ScriptObject {
public:
    RbMomentObj() : ScriptObject("tour_null_moment", "TourMoment") {}
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>&, Value& r) override {
        if (msg == "is_null") return r = Value::integer(1), true;
        if (msg == "moment_name") return r = Value::symbol(""), true;
        if (msg == "opportunity") return r = Value::integer(0), true;
        return false;
    }
};

bool RbBandObj::rb2Native(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) {
    RbMeta& m = meta_;
    r = Value::integer(0);
    if (msg == "next_moment" || msg == "moment") {
        static RbMomentObj nullMoment;
        return r = Value::obj(&nullMoment), true;
    }
    if (msg == "set_moment") return true;
    // An event: the object, or the event of that name at the band's town and venue.
    auto eventArg = [&](size_t i) -> std::optional<TourEvent> {
        if (i < args.size())
            if (auto* eo = dynamic_cast<RbEventObj*>(args[i].object)) return eo->ev;
        if (i < args.size() && !sArg(args, i).empty()) return m.bandEvent(*this, sArg(args, i));
        if (m.event) return m.event->ev;
        return std::nullopt;
    };
    // kTourLocked 0, kTourUnlocked 1, kTourPlayed 2, kTourNew 3 (config/macros.dta) [C data].
    auto status = [&](const TourEvent& e) {
        const int s = m.bandStatus(*this, e);
        if (s == 0) return 0;
        if (d.stars.count(e.key())) return 2;
        return d.newEvents.count(e.key()) ? 3 : 1;
    };
    if (msg == "event_type") return r = Value::integer(eventType), true;
    if (msg == "set_event_type") return eventType = iArg(args, 0), true;
    if (msg == "has_write_permission" || msg == "is_local") return r = Value::integer(1), true;
    if (msg == "get_owner") return r = in.send("user_mgr", "get_band_user", {Value::integer(0)}), true;
    // The band's win (practice_space_panel refresh: its win_<difficulty>.grp):
    // none until the tour is won [I].
    if (msg == "win_difficulty") return r = Value::integer(d.items.count(text(m.data.band ? m.data.band->find("win_item") : nullptr)) ? d.minDifficulty : -1), true;
    if (msg == "has_logo_patch") return r = Value::integer(0), true;
    // The band profile's line (tour.dta: band_profile_creation_info "Formed
    // on %s in %s by %s"): the date it was made, its hometown, its owner
    // [C data: the token; I: the date's form, the owner the gamertag].
    if (msg == "get_creation_info") {
        static const char* const kMonths[] = {"january", "february", "march", "april", "may", "june",
                                              "july", "august", "september", "october", "november", "december"};
        std::string date;
        if (d.created[0]) {
            char db[96];
            std::snprintf(db, sizeof db, "%s %d, %d", m.localizeOr(std::string("month_") + kMonths[std::clamp(d.created[1], 1, 12) - 1]).c_str(), d.created[2], d.created[0]);
            date = db;
        }
        char buf[256];
        std::snprintf(buf, sizeof buf, m.localizeOr("band_profile_creation_info").c_str(), date.c_str(), m.localizeOr(d.hometown).c_str(), rbGamertag().c_str());
        return r = Value::string(buf), true;
    }
    if (msg == "logo_patch") return true;
    if (msg == "init") {
        if (!d.created[0]) {
            const time_t now = time(nullptr);
            if (const tm* lt = localtime(&now)) d.created[0] = lt->tm_year + 1900, d.created[1] = lt->tm_mon + 1, d.created[2] = lt->tm_mday;
        }
        d.finalized = true;
        if (d.town.empty()) d.town = d.hometown;
        if (d.venue.empty())
            if (const BandTown* t = m.worldTown(d.town); t && !t->venues.empty()) d.venue = t->venues.front().first;
        m.localMembers(this);
        if (std::find(m.bands.begin(), m.bands.end(), this) == m.bands.end()) m.bands.push_back(this);
        return m.save(), true;
    }
    // init_tour <botb>: into the tour at the band's town and its first open
    // venue (the hometown's first venue for a new band) [I].
    if (msg == "init_tour") {
        if (d.town.empty() || !m.worldTown(d.town)) d.town = d.hometown;
        const BandTown* t = m.worldTown(d.town);
        if (t && (d.venue.empty() || m.worldVenue(d.town, d.venue).empty()) && !t->venues.empty()) d.venue = t->venues.front().first;
        m.event = nullptr;
        return true;
    }
    // Audit 3 batch 4 (A3-095, rules2 8.2): the challenges' state: locked
    // (0) while its prereqs are not played ((all ...) every one, (any ...)
    // one), played (2) once completed (its stars kept as "challenge:<name>"),
    // else new (3) [I: new until played]; the requirements: the band's
    // members against (min_players n) [I: the instruments not checked].
    if (!challengeLegacy() && (msg == "challenge_status" || msg == "challenge_event_reqs" || msg == "num_new_challenges" ||
                               msg == "challenge_max_players" || msg == "challenge_max_diff" || msg == "challenge_stars")) {
        std::string n = args.empty() ? gChallenge : in.evalValue(args[0]).type == Value::Type::Object ? gChallenge : sArg(args, 0);
        const ChallengeInfo* c = challengeInfo(m.ui(), n);
        auto played = [&](const std::string& k) { return d.stars.count("challenge:" + k) > 0; };
        auto unlocked = [&](const ChallengeInfo& ci) {
            if (ci.prereqs.empty()) return true;
            bool all = true, any = false;
            for (const std::string& q : ci.prereqs) (played(q) ? any : all) = played(q) ? true : false;
            return ci.prereqMode == "any" ? any : all;
        };
        // Audit 3 rules 5 §4.1: kTourPlayed (2) once played, else kTourNew (3)
        // when in the band's new list, else kTourUnlocked (1) when its
        // prerequisites are met, else kTourLocked (0) [C]. A challenge enters
        // the new list when a completion unlocks it [I]: one with
        // prerequisites, all met and not played; the open-from-the-start ones
        // (no prerequisites) are unlocked, not new (the original's first tier
        // shows no NEW after the first gig, r63 x/c4). GD09_CHALLENGENEW_LEGACY=1:
        // every unlocked challenge new.
        static const bool newLegacy = SDL_getenv("GD09_CHALLENGENEW_LEGACY") != nullptr;
        if (msg == "challenge_status")
            return r = Value::integer(!c ? 0 : played(c->name) ? 2 : !unlocked(*c) ? 0 : (newLegacy || !c->prereqs.empty()) ? 3 : 1), true;
        if (msg == "challenge_event_reqs") {
            bool ok = c && unlocked(*c) && int(d.members.size()) >= c->minPlayers;
            // (instruments (drum)): a member's character plays it [I: the members' instruments].
            for (const std::string& want : c ? c->instruments : std::vector<std::string>{}) {
                bool have = false;
                for (RbCharObj* ch : m.chars)
                    if (std::find(d.members.begin(), d.members.end(), ch->d.name) != d.members.end())
                        have = have || ch->d.instrument == want || (want == "mic" && ch->d.instrument == "vocals");
                ok = ok && have;
            }
            return r = Value::integer(ok ? 1 : 0), true;
        }
        if (msg == "num_new_challenges") {
            int k = 0;
            for (const ChallengeInfo& o : challenges(m.ui()))
                if (c && std::find(o.prereqs.begin(), o.prereqs.end(), c->name) != o.prereqs.end() && !unlocked(o)) ++k;
            return r = Value::integer(k), true;
        }
        if (msg == "challenge_stars") return r = Value::integer(c && d.stars.count("challenge:" + c->name) ? d.stars.at("challenge:" + c->name) : 0), true;
        return r = Value::integer(0), true;
    }
    if (msg == "hint_advance") {
        if (!hintNow.empty()) d.seenHints.insert(hintNow);
        else if (std::string h = m.rb2Hint(*this); !h.empty()) d.seenHints.insert(h);
        hintNow.clear();
        return m.save(), true;
    }
    if (msg == "find_hint") return r = Value::integer(0), true;  // new_item: no item hint yet [I]
    if (msg == "can_leave_hometown") return r = Value::integer(m.openTowns(*this).size() > 1 ? 1 : 0), true;
    // Another venue of the town open [I: RB's rule not read].
    if (msg == "can_leave_home_venue") {
        int open = 0;
        if (const BandTown* t = m.worldTown(d.town))
            for (const auto& v : t->venues)
                for (const TourEvent& e : m.venueEvents(*this, d.town, v.first))
                    if (m.bandStatus(*this, e) != 0) {
                        ++open;
                        break;
                    }
        return r = Value::integer(open > 1 ? 1 : 0), true;
    }
    if (msg == "town_status" || msg == "venue_status") {
        const std::string town = msg == "town_status" && !args.empty() ? sArg(args, 0) : d.town;
        const std::string venue = msg == "venue_status" && !args.empty() ? sArg(args, 0) : std::string();
        int best = 0;
        for (const TourEvent& e : m.bandInstances(*this))
            if (e.where() == town && (venue.empty() || e.venue == venue)) best = std::max(best, status(e) ? 1 : 0);
        return r = Value::integer(best), true;
    }
    if (msg == "find_world_event") {
        if (const std::optional<TourEvent> e = m.bandEvent(*this, sArg(args, 0))) return r = Value::obj(m.eventObj(*e, true)), true;
        return true;
    }
    if (msg == "set_event") {
        const std::optional<TourEvent> e = eventArg(0);
        if (!e) return m.event = nullptr, true;
        d.event = e->name;
        m.event = m.eventObj(*e, true);
        if (!makeSetlistLegacy() && m.setlistKey != e->key()) m.setlistKey.clear();
        return true;
    }
    if (msg == "world_event_status") {
        const std::optional<TourEvent> e = eventArg(0);
        return r = Value::integer(e ? status(*e) : 0), true;
    }
    // confirm_event: the gig's set list for the songs to play (meta_performer)
    // [I: (songs any ...) left for song_select_tour_screen, random picks].
    if (msg == "confirm_event") {
        // Audit 3 batch 4 (A3-095): a challenge's set list is its songs, at
        // the band's current venue [I: the challenge's stage].
        if (eventType == 1 && !gChallenge.empty() && !challengeLegacy())
            if (const ChallengeInfo* c = challengeInfo(m.ui(), gChallenge)) {
                m.setlist = c->songs;
                m.setlistKey.clear();
                m.songIndex = 0, m.lastStars = m.lastScore = 0;
                m.songStars.clear();
                std::vector<Value> songs;
                for (const std::string& x : m.setlist) songs.push_back(Value::symbol(x));
                in.send("meta_performer", "set_tour_songs", {Value::list(songs)}, false);
                if (const std::string w = m.worldVenue(d.town, d.venue); !w.empty()) in.send("game", "set_venue", {Value::symbol(w)}, false);
                SDL_Log("tour: challenge %s (%zu songs)", gChallenge.c_str(), m.setlist.size());
                return true;
            }
        if (!m.event) return true;
        // A3-116: a "Make a Setlist" gig keeps the songs chosen into its open slots.
        const bool picked = !makeSetlistLegacy() && m.setlistKey == m.event->ev.key() &&
                            std::find(m.setlist.begin(), m.setlist.end(), "any") == m.setlist.end() && !m.setlist.empty();
        if (!picked) m.setlist = m.eventSongs(m.event->ev, true, "band");
        m.setlistKey.clear();
        m.songIndex = 0, m.lastStars = m.lastScore = 0;
        m.songStars.clear();
        std::vector<Value> songs;
        for (const std::string& x : m.setlist) songs.push_back(Value::symbol(x));
        in.send("meta_performer", "set_tour_songs", {Value::list(songs)}, false);
        // The gig's stage: the town's venue of its kind (Charles Pub,
        // boston small_club -> world small_club_01) [C data: tour/<town>.dta].
        if (const std::string w = m.worldVenue(d.town, d.venue); !w.empty()) in.send("game", "set_venue", {Value::symbol(w)}, false);
        SDL_Log("tour: gig %s:%s", m.event->ev.key().c_str(), [&] {
            std::string l;
            for (const std::string& x : m.setlist) l += " " + x;
            return l;
        }().c_str());
        return true;
    }
    // A3-116 (rules2 8.4/8.5): the current gig's next open ("any") slot,
    // -1 when it has none, asked before the gig is confirmed (the gig
    // guide's start_event_select goes to the song list in setlist mode
    // then); its set list is prepared for the picks. set_any_song fills the
    // next open slot; revert_song_selection empties the last filled one.
    // GD09_MAKESETLIST_LEGACY=1: the set list confirmed last.
    if (msg == "next_any_index") {
        if (!makeSetlistLegacy()) {
            if (!m.event) return r = Value::integer(-1), true;
            if (m.setlistKey != m.event->ev.key()) {
                m.setlist = m.eventSongs(m.event->ev, true, "band");
                m.setlistKey = m.event->ev.key();
                m.picks.clear();
            }
        }
        for (size_t i = 0; i < m.setlist.size(); ++i)
            if (m.setlist[i] == "any") return r = Value::integer(int(i)), true;
        return r = Value::integer(-1), true;
    }
    if (!makeSetlistLegacy() && msg == "set_any_song") {
        for (size_t i = 0; i < m.setlist.size(); ++i)
            if (m.setlist[i] == "any") return m.setlist[i] = sArg(args, 0), m.picks.push_back(i), true;
        return true;
    }
    if (!makeSetlistLegacy() && msg == "revert_song_selection") {
        if (m.picks.empty()) return r = Value::symbol(""), true;
        const size_t i = m.picks.back();
        m.picks.pop_back();
        const std::string was = i < m.setlist.size() ? m.setlist[i] : std::string();
        if (i < m.setlist.size()) m.setlist[i] = "any";
        return r = Value::symbol(was), true;
    }
    if (!makeSetlistLegacy() && msg == "previous_song_selection") return r = Value::integer(m.picks.empty() ? -1 : int(m.picks.back())), true;
    if (!makeSetlistLegacy() && msg == "setlist_songs") {
        std::vector<Value> v;
        for (const std::string& x : m.setlist) v.push_back(Value::symbol(x));
        return r = Value::list(v), true;
    }
    if (msg == "num_new_venue_events" || msg == "num_new_town_events") {
        int n = 0;
        for (const TourEvent& e : m.bandInstances(*this))
            if (e.where() == d.town && (msg == "num_new_town_events" || e.venue == d.venue) && status(e) == 3) ++n;
        return r = Value::integer(n), true;
    }
    if (msg == "num_unlocked_events") return r = Value::integer(lastUnlockedEvents), true;
    if (msg == "num_unlocked_venues") return r = Value::integer(lastUnlockedVenues), true;
    if (msg == "num_unlocked_towns") return r = Value::integer(lastUnlockedTowns), true;
    // The next gig that awards an item the band lacks, in (vehicles ...)'s
    // order (the carrot: "To become locally known ...") [I].
    if (msg == "next_item_event" || msg == "next_item_town") {
        const DataNode* vehicles = m.data.band ? m.data.band->find("vehicles") : nullptr;
        for (size_t i = 1; vehicles && i < vehicles->children.size(); ++i) {
            const std::string item = vehicles->children[i].isText() ? vehicles->children[i].s : std::string();
            if (item.empty() || d.items.count(item)) continue;
            const std::vector<std::string> open = m.openTowns(*this);
            for (const TourEvent& e : m.bandInstances(*this))
                if (text(e.node ? e.node->find("award_item") : nullptr) == item &&
                    std::find(open.begin(), open.end(), e.where()) != open.end()) {
                    if (msg == "next_item_town") return r = Value::symbol(e.where()), true;
                    return r = Value::obj(m.eventObj(e, true)), true;
                }
            break;
        }
        return true;
    }
    if (msg == "find_event_town") {
        if (auto* eo = args.empty() ? nullptr : dynamic_cast<RbEventObj*>(args[0].object)) return r = Value::symbol(eo->ev.where()), true;
        return r = Value::symbol(d.town), true;
    }
    if (msg == "has_all_items") {
        const DataNode* vehicles = m.data.band ? m.data.band->find("vehicles") : nullptr;
        for (size_t i = 1; vehicles && i < vehicles->children.size(); ++i)
            if (vehicles->children[i].isText() && !d.items.count(vehicles->children[i].s)) return r = Value::integer(0), true;
        return r = Value::integer(1), true;
    }
    if (msg == "item_to_str") {
        const DataNode* items = m.data.band ? m.data.band->find("items") : nullptr;
        const DataNode* it = items ? items->find(sArg(args, 0)) : nullptr;
        return r = Value::string(text(it ? it->find("icon") : nullptr)), true;
    }
    if (msg == "staff") return true;
    if (msg == "moment") return true;
    if (msg == "is_iron_bladder" || msg == "just_played_all_venues" || msg == "icons_upgraded") return r = Value::integer(0), true;
    if (msg == "fail_iron_bladder" || msg == "reset_iron_bladder" || msg == "submit_band_achievement" || msg == "update_challenge_achievements" ||
        msg == "unlock_new_challenge_songs" || msg == "update_live_battles" || msg == "revert_staff" || msg == "set_staff")
        return true;
    if (msg == "item_achievement" || msg == "region_achievement") return r = Value::symbol(""), true;
    if (msg == "total_stars") {
        int n = 0;
        for (const auto& [k, v] : d.stars) n += v;
        // TRUE: the stars of the gig just played.
        if (!args.empty() && args[0].truthy() && m.event) n = d.stars.count(m.event->ev.key()) ? m.lastStars : 0;
        return r = Value::integer(n), true;
    }
    // The career score: the band's best scores of its gigs summed (the hub's
    // "107,118 Career Score") [I: RB's sum not read].
    if (msg == "tour_score" || msg == "career_score") {
        long n = 0;
        for (const auto& [k, v] : d.scores) n += v;
        return r = Value::integer(int(n)), true;
    }
    if (msg == "star_rating_formatted") return r = Value::string(starRatingText(m.ui().bootTree(), 0)), true;
    // C31 (GAP-040): before its first gig the band rates "E" (the hub's
    // bottom bar, reference 19); after the Expert gig "X" (30) [I: RB's rule].
    if (msg == "difficulty_rating") return r = Value::integer(d.stars.empty() ? 0 : d.minDifficulty), true;
    if (msg == "roster_size") return r = Value::integer(int(std::max<size_t>(1, d.members.size()))), true;
    // A3-112: whether a character (by name) is one of the band's members (the lobby's MY BAND MEMBERS).
    if (msg == "has_member") {
        const std::string n = args.empty() ? std::string() : in.evalValue(args[0]).str();
        return r = Value::integer(std::find(d.members.begin(), d.members.end(), n) != d.members.end() ? 1 : 0), true;
    }
    // A3-073 (rules2 8.3): "[No quote entered]" while the band has none.
    // GD09_BANDPROFILE_TABS_LEGACY=1: empty.
    if (msg == "get_motto")
        return r = Value::string(d.motto.empty() && !SDL_getenv("GD09_BANDPROFILE_TABS_LEGACY") ? m.localizeOr("band_profile_default_motto") : d.motto), true;
    // The gig's money (tour_world_complete_panel: {$band reward TRUE|FALSE},
    // before / after a rock moment) and fans ({$band fans_change ...},
    // fans_update_token, fans_update_sfx) [C data: the messages].
    if (msg == "reward") return r = Value::integer(lastReward), true;
    if (msg == "fans_change") return r = Value::integer(lastFansChange), true;
    if (msg == "fans_update_token") return r = Value::symbol(lastFansChange > 0 ? "tour_band_fans_gained" : lastFansChange < 0 ? "tour_band_fans_lost" : "tour_band_fans_nochange"), true;
    if (msg == "fans_update_sfx") return r = Value::symbol(lastFansChange >= 0 ? "get_fans.cue" : "lose_fans.cue"), true;
    if (msg == "char_unlock") return r = Value::symbol(lastCharUnlock), true;
    if (msg == "complete_event") {
        if (!m.event) return true;
        const TourEvent ev = m.event->ev;
        const std::map<std::string, int> before = m.allStatuses(*this);
        std::set<std::string> venuesBefore;
        for (const auto& [k, st] : before)
            if (st) venuesBefore.insert(k.substr(0, k.rfind('/')));
        const std::vector<std::string> townsBefore = m.openTowns(*this);
        // The songs' stars (meta_performer complete_song per song) and score.
        std::vector<int> stars;
        const Value sv = in.send("meta_performer", "tour_song_stars", {}, false);
        if (sv.type == Value::Type::Array && sv.array)
            for (const Value& x : *sv.array) stars.push_back(x.integerValue());
        int score = in.send("meta_performer", "tour_score", {}, false).integerValue();
        if (stars.empty()) {
            ScriptObject* mp = in.send("beatmatch", "main_performer", {}, false).object;
            stars.push_back(mp ? in.send(mp, "num_stars", {}, false).integerValue() : 0);
            if (mp) score = in.send(mp, "score", {}, false).integerValue();
        }
        int total = 0;
        for (int st : stars) total += std::min(st, 5);
        // Money: money_per_star x the stars of each song (config/tour.dta
        // (max_stars_per_song 5)) [C data: "You earned $25" for 5 stars at 5].
        lastReward = m.moneyPerStar(ev) * total;
        for (RbCharObj* c : m.localMembers(this)) m.pay(*c, lastReward);
        d.money += lastReward;
        // Buzz (config/tour_world.dta (buzz (venue_diff (<venue> e m h x))
        // (win_modifiers (stars ...) (event_replayed 0.7)) (caps ...))) and
        // the fans it makes ((fans (15 210) ...), from (0 0)) [C data; I: the
        // gain the venue's number at the band's lowest difficulty times the
        // modifiers, whole; the original's 98 fans for a 5-star Expert gig
        // at a small club: 7 buzz].
        const int diff = bandMinDifficulty(m.ui());
        const DataNode* buzz = m.buzzBlock();
        const DataNode* vd = buzz ? buzz->find("venue_diff") : nullptr;
        const int base = num(vd ? vd->find(ev.venue) : nullptr, size_t(diff + 1), 5);
        const int avg = stars.empty() ? 0 : int(std::lround(double(total) / double(stars.size())));
        double mod = 1;
        if (const DataNode* wm = buzz ? buzz->find("win_modifiers") : nullptr) {
            if (const DataNode* fs = wm->find("stars"); fs && fs->children.size() > 2) {
                Value saved = in.var("num_stars");
                in.var("num_stars") = Value::integer(avg);
                try {
                    mod = in.eval(fs->children[2]).number();
                } catch (const std::exception&) {
                }
                in.var("num_stars") = saved;
            }
            if (d.stars.count(ev.key())) mod *= double(wm->find("event_replayed") ? wm->find("event_replayed")->floatAt(1) : 1.0f);
        }
        int gain = int(double(base) * mod);
        if (const DataNode* caps = buzz ? buzz->find("caps") : nullptr) {
            const DataNode* c = caps->find(std::string("kDifficulty") + (diff == 0 ? "Easy" : diff == 1 ? "Medium" : diff == 2 ? "Hard" : "Expert"));
            if (!c && size_t(diff + 1) < caps->children.size()) c = &caps->children[size_t(diff + 1)];
            const int cap = num(c ? c->find("cap") : nullptr, 1, 999999999);
            if (d.buzz + gain > cap) gain = std::max(0, cap - d.buzz);
        }
        const int fans0 = d.fans;
        d.buzz = std::max(0, d.buzz + gain);
        d.fans = m.buzzToFans(d.buzz);
        lastFansChange = d.fans - fans0, lastBuzzChange = gain;
        d.stars[ev.key()] = std::max(d.stars[ev.key()], total);
        d.scores[ev.key()] = std::max(d.scores[ev.key()], score);
        // rules5 §3.1: the top songs' record. The band's complete_song is not
        // reached in Rock Band 2's flow (meta_performer answers it), so a
        // one-song gig records its score here.
        if (m.setlist.size() == 1 && m.setlist[0] != "any") d.songScores[m.setlist[0]] = std::max(d.songScores[m.setlist[0]], score);
        d.newEvents.erase(ev.key());
        d.minDifficulty = std::min(d.stars.size() == 1 ? 3 : d.minDifficulty, diff);
        {
            auto it = d.medals.find(ev.key());
            d.medals[ev.key()] = it == d.medals.end() ? diff : std::max(it->second, diff);
        }
        for (const std::string& x : m.setlist)
            if (x != "any") d.played.insert(x);
        // The town's shirt on the band's first gig there (config/tour_world.dta
        // (towns (<town> (unlocks (played (male <outfit>) (female <outfit>)))))):
        // each member's character owns its gender's [C data; I: when].
        lastCharUnlock.clear();
        if (!d.shirts.count(ev.where())) {
            const DataNode* towns = m.data.band ? m.data.band->find("towns") : nullptr;
            const DataNode* t = towns ? towns->find(ev.where()) : nullptr;
            const DataNode* un = t ? t->find("unlocks") : nullptr;
            if (const DataNode* pl = un ? un->find("played") : nullptr) {
                d.shirts.insert(ev.where());
                for (RbCharObj* c : m.localMembers(this))
                    if (std::string o = text(pl->find(c->d.gender)); !o.empty()) c->d.owned.insert(o);
                lastCharUnlock = "tour_band_city_shirt";
            }
        }
        const std::string award = text(ev.node ? ev.node->find("award_item") : nullptr);
        if (!award.empty() && !d.items.count(award)) d.items.insert(award), d.unlockedItem = award;
        // What the gig opened: gigs (locked before, open now: NEW), venues, towns.
        lastUnlockedEvents = lastUnlockedVenues = 0;
        const std::map<std::string, int> after = m.allStatuses(*this);
        std::set<std::string> venuesAfter;
        // Audit 3 rules 5 §10.1 (A3-121 / A3-122): two events of the same
        // symbol in the same block (a tier of config/tour_world.dta, or a
        // venue-size block of the town's file) are one event: the second
        // copy opening is not new when the first was already open (tier1_1's
        // random_easy at Charles Pub, then at The Establishment: 4 new gigs,
        // not 5) [I: fits every observation]. GD09_NEWDEDUP_LEGACY=1: each
        // copy counted.
        static const bool dedupLegacy = SDL_getenv("GD09_NEWDEDUP_LEGACY") != nullptr;
        std::map<std::string, std::string> identity;  // key -> block/name
        if (!dedupLegacy)
            for (const TourEvent& e : m.bandInstances(*this))
                identity[e.key()] = (e.dataTown.rfind("tier", 0) == 0 ? e.dataTown : e.dataTown + "/" + e.dataVenue) + "#" + e.name;
        std::set<std::string> openBefore;
        for (const auto& [k, st] : before)
            if (st)
                if (auto it = identity.find(k); it != identity.end()) openBefore.insert(it->second);
        std::vector<std::string> newKeys;
        for (const auto& [k, st] : after) {
            if (!st) continue;
            venuesAfter.insert(k.substr(0, k.rfind('/')));
            auto b = before.find(k);
            if (b == before.end() || b->second == 0) {
                if (auto it = identity.find(k); it != identity.end() && openBefore.count(it->second)) continue;
                ++lastUnlockedEvents, d.newEvents.insert(k), newKeys.push_back(k);
            }
        }
        // §10.2 (A3-117): back on the gig guide after a gig that opened
        // events, the band's current event is the venue's last NEW one (its
        // row selected, scrolled into view at the bottom) [I: the original
        // lands on Make a Setlist after the first gig]. GD09_GIGFOCUS_LEGACY=1:
        // the gig played stays current.
        // Audit 3 rules6 §6.5 [M: r65 guide_after_gig_venues.png /
        // guide_after_gig_setlists.png] replaces it: after a gig that opened
        // a venue the guide opens on CHOOSE VENUE with the focus on the venue
        // just played, and inside it on the gig just played (Make a Setlist,
        // now 10/10); new venues / gigs only get NEW tags. So the gig played
        // stays current. GD09_GIGFOCUS_B7=1: batch 7's last-NEW-row rule.
        static const bool gigFocusB7 = SDL_getenv("GD09_GIGFOCUS_B7") != nullptr;
        if (gigFocusB7 && !SDL_getenv("GD09_GIGFOCUS_LEGACY") && !newKeys.empty()) {
            const std::set<std::string> fresh(newKeys.begin(), newKeys.end());
            std::optional<TourEvent> last;
            for (const TourEvent& e : m.bandInstances(*this))
                if (e.where() == ev.where() && e.venue == ev.venue && fresh.count(e.key())) last = e;
            if (last) m.pendingGuideEvent = std::make_unique<TourEvent>(*last);  // applied when the guide asks for its rows (the results still show this gig)
        }
        for (const std::string& v : venuesAfter)
            if (!venuesBefore.count(v)) ++lastUnlockedVenues, newVenue = v;
        lastUnlockedTowns = std::max(0, int(m.openTowns(*this).size()) - int(townsBefore.size()));
        SDL_Log("tour: gig %s complete: %d stars, score %d, $%d, buzz +%d -> %d, fans %+d -> %d, %d new gigs, %d new venues, unlock '%s'", ev.key().c_str(),
                total, score, lastReward, gain, d.buzz, lastFansChange, d.fans, lastUnlockedEvents, lastUnlockedVenues, lastCharUnlock.c_str());
        m.save();
        return true;
    }
    if (msg == "lose_song") {
        const DataNode* lm = m.buzzBlock() ? m.buzzBlock()->find("lose_modifiers") : nullptr;
        const double f = lm && lm->find(d.venue) ? lm->find(d.venue)->floatAt(1) : 0.3;
        const int fans0 = d.fans;
        d.buzz = std::max(0, int(double(d.buzz) * (1.0 - f * 0.1)));
        d.fans = m.buzzToFans(d.buzz);
        lastFansChange = d.fans - fans0;
        return m.save(), true;
    }
    return false;
}

bool RbEventObj::handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) {
    (void)in;
    r = Value::integer(0);
    if (meta_.data.rb2 && msg == "get" && sArg(args, 0) == "money_per_star") return r = Value::integer(meta_.moneyPerStar(ev)), true;
    if (msg == "get") {
        const std::string k = sArg(args, 0);
        if (k == "event_name") return r = Value::symbol(ev.name), true;
        if (k == "venue") return r = Value::symbol(ev.venue), true;
        if (k == "town") return r = Value::symbol(ev.town), true;
        if (k == "data_town") return r = Value::symbol(ev.dataTown.empty() ? ev.town : ev.dataTown), true;  // the walks' (GD09-118)
        if (k == "award_item") return r = Value::symbol(text(ev.node->find("award_item"))), true;
        if (k == "min_difficulty") return r = Value::integer(num(ev.node->find("min_difficulty"))), true;
        if (k == "reward_per_star") return r = Value::integer(num(ev.node->find("reward_per_star"))), true;
        if (k == "warning_screen") return r = Value::symbol(""), true;
        if (k == "sellout") return true;
        if (k == "world_fame_required" || k == "town_fame_required") {
            const DataNode* fame = ev.node->find("fame");
            return r = Value::integer(num(fame ? fame->find(k == "world_fame_required" ? "world" : "town") : nullptr)), true;
        }
        if (k == "buzz_required") return r = Value::integer(num(ev.node->find("buzz"))), true;
        return true;
    }
    if (msg == "num_songs") {
        const DataNode* s = ev.node->find("songs");
        return r = Value::integer(s ? int(s->children.size()) - 1 : 1), true;
    }
    if (msg == "total_fame") return r = Value::integer(5), true;
    // C26 (RB2): the gig's name, its one named song (song_preview), its stars
    // possible (max_stars_per_song x songs), no battles / opportunities [C data: the messages].
    if (meta_.data.rb2) {
        if (msg == "display_name") return r = Value::string(meta_.bandEventLabel(ev)), true;
        // The gig's by-line (seldiff's "EYE OF THE TIGER / SURVIVOR"): a
        // one-song gig's artist, else "%i Song Set" [reference captures; I].
        if (msg == "description") {
            const DataNode* songs = ev.node ? ev.node->find("songs") : nullptr;
            const int n = songs ? int(songs->children.size()) - 1 : 1;
            if (n > 1) {
                char buf[96];
                std::snprintf(buf, sizeof buf, meta_.localizeOr("tour_song_set").c_str(), n);
                return r = Value::string(buf), true;
            }
            const std::vector<std::string> set = meta_.eventSongs(ev, true, "band");
            for (const SongInfo& si : meta_.ui().host().songs())
                if (!set.empty() && si.id == set[0]) return r = Value::string(si.artist), true;
            return r = Value::string(""), true;
        }
        if (msg == "first_concrete_song") {
            const DataNode* songs = ev.node ? ev.node->find("songs") : nullptr;
            for (size_t i = 1; songs && i < songs->children.size(); ++i) {
                const DataNode& sn = songs->children[i];
                if (sn.isList() && text(&sn, 0) == "random") continue;
                const std::string id = meta_.resolveSong(sn, "band");
                if (!id.empty() && id != "any") return r = Value::symbol(id), true;
            }
            return r = Value::symbol(""), true;
        }
        if (msg == "total_stars") {
            const DataNode* songs = ev.node ? ev.node->find("songs") : nullptr;
            return r = Value::integer(5 * std::max(1, songs ? int(songs->children.size()) - 1 : 1)), true;
        }
        if (msg == "is_battle" || msg == "is_expired" || msg == "is_opportunity" || msg == "is_battle_brand_new") return r = Value::integer(0), true;
        if (msg == "char_unlock_token") return r = Value::symbol(""), true;
        if (msg == "get" && sArg(args, 0) == "money_per_star") return r = Value::integer(meta_.moneyPerStar(ev)), true;
        if (msg == "get" && sArg(args, 0) == "buzz_required") return r = Value::integer(num(ev.node ? ev.node->find("buzz") : nullptr)), true;
    }
    if (msg == "unlock_category" || msg == "unlock_outfit") {
        const DataNode* o = ev.node->find("outfit");
        const std::string inst = sArg(args, 0) == "bass" ? "guitar" : sArg(args, 0);
        const DataNode* g = o && o->find(inst) ? o->find(inst)->find(sArg(args, 1)) : nullptr;
        return r = Value::symbol(text(g, msg == "unlock_category" ? 1 : 2)), true;
    }
    (void)band_;
    (void)meta_;
    return false;
}

// ------------------------------------------------------------ the save

void RbMeta::save() {
    Json root = Json::object();
    root.set("version", Json::number(1));
    Json cs = Json::array();
    for (const RbCharObj* c : chars) {
        Json j = Json::object();
        j.set("name", Json::string(c->d.name)), j.set("gender", Json::string(c->d.gender)), j.set("instrument", Json::string(c->d.instrument));
        j.set("hometown", Json::string(c->d.hometown)), j.set("money", Json::number(c->d.money)), j.set("score", Json::number(c->d.score));
        if (!c->d.motto.empty()) j.set("motto", Json::string(c->d.motto));
        j.set("difficulty", Json::number(c->d.difficulty)), j.set("skin", Json::number(c->d.skin));
        j.set("eye", Json::number(c->d.eye)), j.set("eyebrow", Json::number(c->d.eyebrow));
        j.set("weight", Json::number(c->d.weight)), j.set("height", Json::number(c->d.height));
        j.set("attitude", Json::number(c->d.attitude)), j.set("town", Json::string(c->d.town)), j.set("venue", Json::string(c->d.venue));
        Json seenTowns = Json::array();
        for (const std::string& s : c->d.seenTowns) seenTowns.a.push_back(Json::string(s));
        j.set("seen_towns", seenTowns);
        if (!c->d.colors.empty()) {
            Json co = Json::object();
            for (const auto& [k, v] : c->d.colors) {
                Json pr = Json::array();
                pr.a.push_back(Json::number(v.first)), pr.a.push_back(Json::number(v.second));
                co.set(k, pr);
            }
            j.set("colors", co);
        }
        Json o = Json::object();
        for (const auto& [k, v] : c->d.outfit) o.set(k, Json::string(v));
        j.set("outfit", o);
        Json ps = Json::object();
        for (const auto& [set, patches] : c->d.patchSets) {
            Json pa = Json::array();
            for (const chr::Patch& patch : patches) {
                Json la = Json::array();
                for (const chr::PatchLayer& l : patch) {
                    Json lj = Json::object();
                    lj.set("category", Json::string(l.category)), lj.set("sticker", Json::number(l.sticker)), lj.set("color", Json::number(l.color));
                    lj.set("x", Json::number(l.x)), lj.set("y", Json::number(l.y)), lj.set("sx", Json::number(l.sx)), lj.set("sy", Json::number(l.sy));
                    lj.set("rot", Json::number(l.rot)), lj.set("flip_x", Json::number(l.flipX)), lj.set("flip_y", Json::number(l.flipY));
                    la.a.push_back(lj);
                }
                pa.a.push_back(la);
            }
            ps.set(set, pa);
        }
        j.set("patches", ps);
        Json tt = Json::object();
        for (const auto& [loc, i] : c->d.tattoos) tt.set(loc, Json::number(i));
        j.set("tattoos", tt);
        Json st = Json::object();
        for (const auto& [k, v] : c->d.stars) st.set(k, Json::number(v));
        j.set("stars", st);
        Json sc = Json::object();
        for (const auto& [k, v] : c->d.songScores) sc.set(k, Json::number(v));
        j.set("song_scores", sc);
        Json ow = Json::array();
        for (const std::string& s : c->d.owned) ow.a.push_back(Json::string(s));
        j.set("owned", ow);
        Json sh = Json::array();
        for (const std::string& s : c->d.seenHints) sh.a.push_back(Json::string(s));
        j.set("seen_hints", sh);
        Json un = Json::array(), su = Json::array();
        for (int d = 0; d < 4; ++d) {
            un.a.push_back(Json::number(c->d.unlocks[d]));
            Json x = Json::array();
            for (const std::string& s : c->d.seenUnlocks[d]) x.a.push_back(Json::string(s));
            su.a.push_back(x);
        }
        j.set("unlocks", un), j.set("seen_unlocks", su);
        cs.a.push_back(j);
    }
    root.set("characters", cs);
    Json bs = Json::array();
    for (const RbBandObj* b : bands) {
        if (!b->d.finalized) continue;
        Json j = Json::object();
        j.set("name", Json::string(b->d.name)), j.set("hometown", Json::string(b->d.hometown)), j.set("fans", Json::number(b->d.fans));
        j.set("money", Json::number(b->d.money)), j.set("buzz", Json::number(b->d.buzz)), j.set("town", Json::string(b->d.town));
        j.set("motto", Json::string(b->d.motto)), j.set("venue", Json::string(b->d.venue)), j.set("min_difficulty", Json::number(b->d.minDifficulty));
        Json st = Json::object();
        for (const auto& [k, v] : b->d.stars) st.set(k, Json::number(v));
        j.set("stars", st);
        Json md = Json::object();
        for (const auto& [k, v] : b->d.medals) md.set(k, Json::number(v));
        j.set("medals", md);
        j.set("moment_countdown", Json::number(b->d.momentCountdown));
        j.set("next_moment", Json::string(b->d.nextMoment)), j.set("active_moment", Json::string(b->d.activeMoment));
        {
            Json um = Json::array();
            for (const std::string& x : b->d.usedMoments) um.a.push_back(Json::string(x));
            j.set("used_moments", um);
        }
        if (b->d.created[0]) {
            Json cr = Json::array();
            for (int x : b->d.created) cr.a.push_back(Json::number(x));
            j.set("created", cr);
        }
        Json it = Json::array();
        for (const std::string& s : b->d.items) it.a.push_back(Json::string(s));
        j.set("items", it);
        Json mem = Json::array();
        for (const std::string& s : b->d.members) mem.a.push_back(Json::string(s));
        j.set("members", mem);
        Json pl = Json::array();
        for (const std::string& s : b->d.played) pl.a.push_back(Json::string(s));
        j.set("played", pl);
        Json sh = Json::array();
        for (const std::string& s : b->d.seenHints) sh.a.push_back(Json::string(s));
        j.set("seen_hints", sh);
        {
            Json ne = Json::array(), shirts = Json::array(), sc = Json::object();
            for (const std::string& s : b->d.newEvents) ne.a.push_back(Json::string(s));
            for (const std::string& s : b->d.shirts) shirts.a.push_back(Json::string(s));
            for (const auto& [k, v] : b->d.scores) sc.set(k, Json::number(v));
            j.set("new_events", ne), j.set("shirts", shirts), j.set("scores", sc);
            Json ss = Json::object();
            for (const auto& [k, v] : b->d.songScores) ss.set(k, Json::number(v));
            j.set("song_scores", ss);
        }
        if (!data.bwtLegacy && !b->d.legacyKeys) j.set("towns_v", Json::number(2));
        bs.a.push_back(j);
    }
    root.set("bands", bs);
    // C26: the band last chosen (SELECT YOUR BAND's default row after a restart).
    if (!lastBandId.empty()) root.set("last_band", Json::string(lastBandId));
    SDL_IOStream* io = SDL_IOFromFile(path().c_str(), "wb");
    if (!io) return;
    const std::string s = root.dump(1);
    SDL_WriteIO(io, s.data(), s.size());
    SDL_CloseIO(io);
}

void RbMeta::load() {
    size_t size = 0;
    void* raw = SDL_LoadFile(path().c_str(), &size);
    if (!raw) return;
    std::string textData(static_cast<char*>(raw), size);
    SDL_free(raw);
    Json root;
    try {
        root = Json::parse(textData);
    } catch (const std::exception& e) {
        SDL_Log("rb profile: %s", e.what());
        return;
    }
    if (root["last_band"].type == Json::Type::String) lastBandId = root["last_band"].s;
    for (const Json& j : root["characters"].a) {
        RbCharObj* c = newChar();
        c->d.name = j["name"].str(), c->d.gender = j["gender"].str(), c->d.instrument = j["instrument"].str();
        c->d.hometown = j["hometown"].str(), c->d.money = int(j["money"].num(100)), c->d.score = int(j["score"].num());
        c->d.motto = j["motto"].str();
        c->d.difficulty = int(j["difficulty"].num(1)), c->d.skin = int(j["skin"].num());
        c->d.eye = int(j["eye"].num()), c->d.eyebrow = int(j["eyebrow"].num());
        c->d.weight = float(j["weight"].num(0.5)), c->d.height = float(j["height"].num(0.5));
        c->d.attitude = int(j["attitude"].num(256));
        c->d.town = j["town"].str(), c->d.venue = j["venue"].str();
        for (const Json& s : j["seen_towns"].a) c->d.seenTowns.insert(s.str());
        for (const auto& [k, v] : j["outfit"].o) c->d.outfit[k] = v.str();
        for (const auto& [k, v] : j["colors"].o)
            if (v.a.size() == 2) c->d.colors[k] = {int(v.a[0].num(-1)), int(v.a[1].num(-1))};
        for (const auto& [set, pa] : j["patches"].o)
            for (const Json& la : pa.a) {
                chr::Patch patch;
                for (const Json& lj : la.a) {
                    chr::PatchLayer l;
                    l.category = lj["category"].str(), l.sticker = int(lj["sticker"].num(-1)), l.color = int(lj["color"].num(-1));
                    l.x = float(lj["x"].num()), l.y = float(lj["y"].num()), l.sx = float(lj["sx"].num(1)), l.sy = float(lj["sy"].num(1));
                    l.rot = float(lj["rot"].num()), l.flipX = lj["flip_x"].num() != 0, l.flipY = lj["flip_y"].num() != 0;
                    patch.push_back(l);
                }
                c->d.patchSets[set].push_back(patch);
            }
        for (const auto& [loc, v] : j["tattoos"].o) c->d.tattoos[loc] = int(v.num(-1));
        for (const auto& [k, v] : j["stars"].o) c->d.stars[k] = int(v.num());
        for (const auto& [k, v] : j["song_scores"].o) c->d.songScores[k] = int(v.num());
        for (const Json& s : j["owned"].a) c->d.owned.insert(s.str());
        for (const Json& s : j["seen_hints"].a) c->d.seenHints.insert(s.str());
        for (size_t d = 0; d < 4 && d < j["unlocks"].a.size(); ++d) c->d.unlocks[d] = int(j["unlocks"].a[d].num(-1));
        for (size_t d = 0; d < 4 && d < j["seen_unlocks"].a.size(); ++d)
            for (const Json& s : j["seen_unlocks"].a[d].a) c->d.seenUnlocks[d].insert(s.str());
        chars.push_back(c);
    }
    for (const Json& j : root["bands"].a) {
        RbBandObj* b = newBand();
        b->d.name = j["name"].str(), b->d.hometown = j["hometown"].str(), b->d.fans = int(j["fans"].num());
        b->d.money = int(j["money"].num()), b->d.buzz = int(j["buzz"].num()), b->d.town = j["town"].str(), b->d.finalized = true;
        b->d.motto = j["motto"].str(), b->d.venue = j["venue"].str(), b->d.minDifficulty = int(j["min_difficulty"].num(3));
        for (const auto& [k, v] : j["stars"].o) b->d.stars[k] = int(v.num());
        for (const auto& [k, v] : j["medals"].o) b->d.medals[k] = int(v.num());
        for (size_t i = 0; i < 3 && i < j["created"].a.size(); ++i) b->d.created[i] = int(j["created"].a[i].num());
        b->d.momentCountdown = int(j["moment_countdown"].num(-1));
        b->d.nextMoment = j["next_moment"].str(), b->d.activeMoment = j["active_moment"].str();
        for (const Json& x : j["used_moments"].a) b->d.usedMoments.push_back(x.str());
        for (const Json& s : j["items"].a) b->d.items.insert(s.str());
        for (const Json& s : j["members"].a) b->d.members.push_back(s.str());
        for (const Json& s : j["played"].a) b->d.played.insert(s.str());
        for (const Json& s : j["seen_hints"].a) b->d.seenHints.insert(s.str());
        for (const Json& s : j["new_events"].a) b->d.newEvents.insert(s.str());
        for (const Json& s : j["shirts"].a) b->d.shirts.insert(s.str());
        for (const auto& [k, v] : j["scores"].o) b->d.scores[k] = int(v.num());
        for (const auto& [k, v] : j["song_scores"].o) b->d.songScores[k] = int(v.num());
        b->d.legacyKeys = j["towns_v"].num() < 2;
        bands.push_back(b);
    }
}

// ------------------------------------------------------------- the tour

class RbTourObj : public ScriptObject {
public:
    explicit RbTourObj(RbMeta& m) : ScriptObject("tour", "Tour"), m_(m) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        (void)in;
        r = Value::integer(0);
        m_.ensure();
        if (m_.data.rb2 && rb2(in, msg, args, r)) return true;
        r = Value::integer(0);
        if (msg == "performer") return r = m_.performer ? Value::obj(m_.performer) : Value::integer(0), true;
        if (msg == "set_performer") {
            m_.performer = args.empty() ? nullptr : args[0].object;
            if (RbCharObj* c = m_.soloChar(); c && c->d.town.empty() && !m_.data.soloEvents.empty())
                c->d.town = m_.data.soloEvents[0].town, c->d.venue = m_.data.soloEvents[0].venue;
            return true;
        }
        if (msg == "clear_performer") return m_.performer = nullptr, m_.event = nullptr, true;
        if (msg == "create_new_band") return r = Value::obj(m_.newBand()), true;
        if (msg == "give_new_band_to_profile") {
            if (RbBandObj* b = m_.bandPerf(); b && std::find(m_.bands.begin(), m_.bands.end(), b) == m_.bands.end()) m_.bands.push_back(b);
            return m_.save(), true;
        }
        if (msg == "bwtmode") return r = Value::integer(m_.bwtmode), true;
        if (msg == "set_bwtmode") return m_.bwtmode = iArg(args, 0), true;
        if (msg == "event" && !gChallenge.empty() && !challengeLegacy()) {
            if (!challengeEvent_) challengeEvent_ = m_.own(std::make_unique<RbChallengeEventObj>(m_.ui()));
            return r = Value::obj(challengeEvent_), true;
        }
        if (msg == "event") return r = m_.event ? Value::obj(m_.event) : Value::integer(0), true;
        if (msg == "event_display_name") {
            const RbEventObj* e = args.empty() ? m_.event : dynamic_cast<RbEventObj*>(args[0].object);
            return r = Value::string(e ? m_.localizeOr(e->ev.name) : std::string()), true;
        }
        if (msg == "event_description") {
            if (!m_.event) return r = Value::string(""), true;
            std::string s;
            for (const std::string& song : m_.setlist) s += (s.empty() ? "" : ", ") + (song == "any" ? std::string("?") : m_.songName(song));
            return r = Value::string(s), true;
        }
        if (msg == "event_concrete_song") return r = Value::symbol(!m_.setlist.empty() && m_.setlist[0] != "any" ? m_.setlist[0] : std::string()), true;
        if (msg == "hint") {
            // While a hint's (advance ...) runs, {tour hint} is that hint
            // (ONEOFF_HINT: add_seen_hint {{tour hint} get_type}, tour.dta).
            if (m_.advancingHint) return r = Value::obj(hintObj_), true;
            m_.hint = m_.currentHint();
            if (m_.hint.empty()) return true;
            return r = Value::obj(hintObj_), true;
        }
        if (msg == "town") return r = Value::symbol(m_.soloChar() ? m_.soloChar()->d.town : m_.bandPerf() ? m_.bandPerf()->d.town : std::string()), true;
        if (msg == "venue" || msg == "venue_variant") {
            std::string v = m_.soloChar() ? m_.soloChar()->d.venue : m_.bandPerf() ? m_.bandPerf()->d.venue : std::string();
            if (msg == "venue_variant") {
                // A band town's venue is its file's (RB 0x823F4C00: the town
                // record's venue +8, e.g. seattle's big_club big_club_07) [C].
                if (RbBandObj* b = m_.bandPerf(); b && !m_.data.bwtLegacy)
                    if (const BandTown* t = m_.worldTown(b->d.town))
                        for (const auto& [kind, world] : t->venues)
                            if (kind == v && !world.empty()) return r = Value::symbol(world), true;
                // The venue's kind -> one of its venues (config/macros.dta VENUES) [I: the original's pick].
                const std::string kind = v.empty() ? "small_club" : v;
                static const std::map<std::string, int> counts = {{"small_club", 12}, {"big_club", 12}, {"theater", 9}, {"arena", 8}};
                const int n = counts.count(kind) ? counts.at(kind) : 1;
                char b[48];
                std::snprintf(b, sizeof b, "%s_%02d", counts.count(kind) ? kind.c_str() : "small_club", 1 + std::rand() % n);
                return r = Value::symbol(b), true;
            }
            return r = Value::symbol(v), true;
        }
        if (msg == "venue_token" || msg == "venue_desc_token") return r = Value::symbol(args.size() > 1 ? sArg(args, 1) : m_.bandPerf() ? m_.bandPerf()->d.venue : ""), true;
        if (msg == "solo_event_provider") return r = Value::obj(m_.soloEvents), true;
        if (msg == "event_provider") {
            if (m_.pendingGuideEvent) {  // rules5 §10.2: the gig guide after a gig
                m_.event = m_.eventObj(*m_.pendingGuideEvent, true);
                m_.pendingGuideEvent.reset();
            }
            return r = Value::obj(m_.bandEvents), true;
        }
        if (msg == "venue_provider") return r = Value::obj(m_.venues), true;
        if (msg == "town_provider") return r = Value::obj(m_.towns), true;
        if (msg == "hometown_provider") return r = Value::obj(m_.hometowns), true;
        if (msg == "event_song_provider") return r = Value::obj(m_.eventSongList), true;
        if (msg == "requirement_provider") return r = Value::obj(m_.requirements), true;
        if (msg == "get") return r = m_.props.count(sArg(args, 0)) ? m_.props[sArg(args, 0)] : Value::integer(0), true;
        if (msg == "set") {
            if (args.size() > 1) m_.props[sArg(args, 0)] = args[1];
            if (sArg(args, 0) == "win_sequence") m_.winning = args.size() > 1 && args[1].truthy();
            return true;
        }
        if (msg == "create_test_event" || msg == "cheat_win_event") return true;
        // RB2 loading.dta: {tour loading_screen}, the tour event's loading
        // photo; "" outside a tour event (quickplay), so the loading screen
        // takes its tip or a random photo (C17: unhandled, the loading
        // screen asked for the milo "kdataunhandled" and drew nothing over
        // its bar) [I: the tour's own photo is not wired].
        if (msg == "loading_screen" && !m_.event) return r = Value::string(""), true;
        return false;
    }
    ScriptObject* hintObj_ = nullptr;
    RbList* staff_ = nullptr;

    // C26: Rock Band 2's Tour (ui/tour/*.dta, ui/tour_world/*.dta,
    // ui/matchmaking/matchmaking.dta, config/modes.dta TOUR_MODE_PROPERTIES)
    // [C data: the messages; I: what each answers, said below].
    bool rb2(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) {
        (void)in;
        RbBandObj* b = m_.bandPerf();
        if (msg == "band") return r = b ? Value::obj(b) : Value::integer(0), true;
        if (msg == "set_band") {
            m_.performer = args.empty() ? nullptr : dynamic_cast<RbBandObj*>(args[0].object);
            m_.event = nullptr;
            // C26: the band chosen is SELECT YOUR BAND's default row next time (saved).
            if (m_.performer && std::find(m_.bands.begin(), m_.bands.end(), m_.performer) != m_.bands.end()) m_.lastBandId = m_.performer->name();
            if (RbBandObj* nb = m_.bandPerf(); nb && nb->d.town.empty()) nb->d.town = nb->d.hometown;
            return true;
        }
        if (msg == "clear_band") return m_.performer = nullptr, m_.event = nullptr, true;
        // kMetaTour_Nil -1 with no band, kMetaTour_StartNew 0 for one being
        // made, kMetaTour_KnownLocal 2 for a band of the profile (config/macros.dta) [C data].
        if (msg == "mode") {
            if (!b) return r = Value::integer(-1), true;
            return r = Value::integer(std::find(m_.bands.begin(), m_.bands.end(), b) == m_.bands.end() ? 0 : 2), true;
        }
        if (msg == "create_new_band") {
            RbBandObj* nb = m_.newBand();
            nb->d.hometown = m_.data.hometown;
            return r = Value::obj(nb), true;
        }
        if (msg == "give_new_band_to_user") {
            if (b && std::find(m_.bands.begin(), m_.bands.end(), b) == m_.bands.end()) m_.bands.push_back(b);
            if (b) m_.lastBandId = b->name();
            return m_.save(), true;
        }
        if (msg == "set_remote_band" || msg == "set_shared_battles" || msg == "send_shared_battles" || msg == "toggle_all_live" ||
            msg == "toggle_all_expired")
            return true;
        if (msg == "has_botb_challenges") return r = Value::integer(0), true;
        if (msg == "staff_provider") {
            if (!staff_) {
                staff_ = m_.own(std::make_unique<RbList>("tour_staff_provider"));
                staff_->build = [] { return std::vector<std::string>{}; };
            }
            return r = Value::obj(staff_), true;
        }
        // The screen the tour goes on to ({tour tour_screen <after a gig>}:
        // TOUR_HINT_PANEL_HANDLERS, tour_waiting_screen advance, modes.dta
        // continue_screen): a hint's screen while one is due, else the gig
        // guide at the deepest level the band can choose from - the towns
        // when it can travel, the venues when its town has more than one
        // open, else its venue's gigs [I].
        if (msg == "tour_screen") {
            if (!b) return r = Value::symbol("tour_band_sel_screen"), true;
            // Audit 3 batch 4 (A3-095, rules2 8.1): PLAY CHALLENGE: the
            // welcome page the first time, else the tier list.
            if (b->eventType == 1 && !challengeLegacy()) {
                if (!b->d.seenHints.count("challenge_welcome")) return b->hintNow = "challenge_welcome", r = Value::symbol("tour_challenge_welcome_screen"), true;
                return r = Value::symbol("tour_challenge_tier_screen"), true;
            }
            gChallenge.clear();
            b->hintNow = m_.rb2Hint(*b);
            if (!b->hintNow.empty()) {
                const DataNode* hints = m_.data.band ? m_.data.band->find("hints") : nullptr;
                const DataNode* h = hints ? hints->find(b->hintNow) : nullptr;
                if (std::string sc = text(h ? h->find("screen") : nullptr); !sc.empty()) return r = Value::symbol(sc), true;
            }
            std::vector<Value> none;
            Value v;
            b->rb2Native(in, "can_leave_hometown", none, v);
            if (v.truthy()) return r = Value::symbol("tour_world_town_screen"), true;
            b->rb2Native(in, "can_leave_home_venue", none, v);
            return r = Value::symbol(v.truthy() ? "tour_world_venue_screen" : "tour_world_event_screen"), true;
        }
        if (msg == "hint") {
            if (!b) return true;
            b->hintNow = m_.rb2Hint(*b);
            m_.hint = b->hintNow;
            return r = b->hintNow.empty() ? Value::integer(0) : Value::obj(hintObj_), true;
        }
        if (msg == "town") return r = Value::symbol(b ? b->d.town : std::string()), true;
        if (msg == "venue") return r = Value::symbol(b ? b->d.venue : std::string()), true;
        // The venue's name and address: its world venue (small_club_01
        // "Charles Pub") and <town>_<venue>_desc ("243 Beacon St,
        // Somerville") (ui/eng/locale_translationpackage1.dta) [C data].
        // The gig awards the tour's (win_item) (tour_halloffame_complete) [C data].
        if (msg == "is_winning_event") {
            const std::string win = text(m_.data.band ? m_.data.band->find("win_item") : nullptr);
            const std::string award = m_.event && m_.event->ev.node ? text(m_.event->ev.node->find("award_item")) : std::string();
            return r = Value::integer(!win.empty() && award == win ? 1 : 0), true;
        }
        if (msg == "venue_token") {
            const std::string town = args.size() > 1 ? sArg(args, 0) : b ? b->d.town : "";
            const std::string venue = args.size() > 1 ? sArg(args, 1) : args.size() == 1 ? sArg(args, 0) : b ? b->d.venue : "";
            const std::string w = m_.worldVenue(town, venue);
            return r = Value::symbol(w.empty() ? venue : w), true;
        }
        if (msg == "venue_desc_token") {
            const std::string town = b ? b->d.town : "";
            const std::string venue = args.empty() ? (b ? b->d.venue : "") : sArg(args, 0);
            return r = Value::symbol(town + "_" + venue + "_desc"), true;
        }
        // The tour event's loading screen: none, the loading screen's own
        // photo [I: RB2's per-venue tour photos not wired].
        if (msg == "loading_screen") return r = Value::string(""), true;
        return false;
    }

private:
    ScriptObject* challengeEvent_ = nullptr;
    RbMeta& m_;
};

class RbHintObj : public ScriptObject {
public:
    explicit RbHintObj(RbMeta& m) : ScriptObject("tour_hint", "TourHint"), m_(m) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        const DataNode* block = m_.soloChar() ? m_.data.solo : m_.data.band;
        const DataNode* hints = block ? block->find("hints") : nullptr;
        const DataNode* h = hints ? hints->find(m_.hint) : nullptr;
        if (msg == "get_type") return r = Value::symbol(m_.hint), true;
        if (msg == "get" && sArg(args, 0) == "screen") return r = Value::symbol(text(h ? h->find("screen") : nullptr)), true;
        // RB2: {{tour hint} screen} (tour_world_event_panel refresh), the
        // hint's venue / town (tour_world_firstvenue_panel) [C data].
        if (msg == "screen") return r = Value::symbol(text(h ? h->find("screen") : nullptr)), true;
        // A3-120: the new_venue hint names the venue the gig opened.
        if (msg == "venue_token" && m_.hint == "new_venue" && m_.bandPerf() && !m_.bandPerf()->newVenue.empty()) {
            const std::string& v = m_.bandPerf()->newVenue;
            const size_t slash = v.rfind('/');
            const std::string town = slash == std::string::npos ? m_.bandPerf()->d.town : v.substr(0, slash);
            const std::string venue = slash == std::string::npos ? v : v.substr(slash + 1);
            return r = in.send("tour", "venue_token", {Value::symbol(town), Value::symbol(venue)}), true;
        }
        if (msg == "venue_token") return in.send("tour", "venue_token", {}, false).type == Value::Type::Int ? true : (r = in.send("tour", "venue_token", {}), true);
        if (msg == "town") return r = Value::symbol(m_.bandPerf() ? m_.bandPerf()->d.town : std::string()), true;
        if (msg == "advance") {
            // ONEOFF hints: seen once; every hint's (advance ...) script.
            if (RbCharObj* c = m_.soloChar()) c->d.seenHints.insert(m_.hint);
            if (RbBandObj* b = m_.bandPerf()) b->d.seenHints.insert(m_.hint);
            m_.advancingHint = true;
            try {
                if (const DataNode* a = h ? h->find("advance") : nullptr)
                    for (size_t i = 1; i < a->children.size(); ++i) in.eval(a->children[i]);
            } catch (...) {
                m_.advancingHint = false;
                throw;
            }
            m_.advancingHint = false;
            return true;
        }
        return false;
    }

private:
    RbMeta& m_;
};

namespace {
RbMeta* gMeta = nullptr;

// CharCreatorPanel (ui/charcreator.dta): the character being made, for the
// player of char_player_num. request / free load the preview [I: no
// preview drawn yet]; add_char_to_profile keeps it.
class CharCreatorPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    RbCharObj* creating = nullptr;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (gMeta) gMeta->ensure();
        // C26: Rock Band 2's rocker maker (ui/shop/charcreator.dta): its user
        // ({input_mgr set_user} before it: the lobby's player), request
        // <gender> (the gender buttons' focus), the name check.
        if (msg == "input_user") {
            Value u = in.send("input_mgr", "get_user", {}, false);
            if (u.type != Value::Type::Object) u = in.send("game", "get_player_config", {Value::integer(0)});
            return r = u, true;
        }
        if (msg == "request" && args.size() == 1 && (sArg(args, 0) == "male" || sArg(args, 0) == "female")) {
            const Value u = handleNative(in, "input_user", args, r) ? r : Value::integer(0);
            const int pn = u.object ? in.send(u.object, "player_num", {}, false).integerValue() : 0;
            std::vector<Value> a{Value::integer(pn), Value::symbol(sArg(args, 0))};
            // Audit 3 batch 4 (A3-087, rules2 6): every request (each focus
            // of MALE / FEMALE) is a new template rocker.
            // GD09_CREATOR_RANDOM_LEGACY=1: kept while the gender stays.
            if (creating && (creating->d.gender != sArg(args, 0) || !SDL_getenv("GD09_CREATOR_RANDOM_LEGACY"))) creating->d.outfit.clear();
            return handleNative(in, "request", a, r);
        }
        if (msg == "is_char_name_unique") {
            const std::string n = sArg(args, 0);
            for (RbCharObj* c : gMeta ? gMeta->chars : std::vector<RbCharObj*>{})
                if (c != creating && c->d.name == n) return r = Value::integer(0), true;
            return r = Value::integer(1), true;
        }
        if (msg == "request") {
            if (gMeta && (!creating || std::find(gMeta->chars.begin(), gMeta->chars.end(), creating) != gMeta->chars.end())) creating = gMeta->newChar();
            if (creating) {
                if (args.size() > 1) creating->d.gender = sArg(args, 1);
                const int pn = iArg(args, 0);
                creating->d.instrument = ui.interp().send("game", "get_player_config", {Value::integer(pn)}).object
                                             ? ui.interp().send(ui.interp().send("game", "get_player_config", {Value::integer(pn)}).object, "get_controller_sym", {}).str()
                                             : "guitar";
                // The premade look of the instrument and gender (characters.dtb (creator ...)) [C data].
                if (const DataNode* boot = ui.bootTree())
                    if (const DataNode* chs = boot->find("characters"))
                        if (const DataNode* cr = chs->find("creator"))
                            if (const DataNode* g = cr->find(creating->d.gender)) {
                                if (const DataNode* ins = g->find(creating->d.instrument == "bass" ? "guitar" : creating->d.instrument))
                                    if (const DataNode* o = ins->find("outfit"))
                                        for (const auto& [cat, n] : entries(o)) creating->d.outfit[cat] = text(n);
                                // C26: Rock Band 2's (creator (<gender> (contestant_number_one
                                // (attitude) (skin_color_index) (eye_color_index)
                                // (eyebrow_color_index) (height) (weight) (outfit ...)) ...))
                                // (config/characters.dta) [C data]: one of them [I: at random].
                                std::vector<const DataNode*> cs;
                                for (const DataNode& c : g->children)
                                    if (c.isList() && !c.children.empty() && c.children[0].isText() && c.children[0].s.rfind("contestant_", 0) == 0) cs.push_back(&c);
                                if (!cs.empty() && creating->d.outfit.empty()) {
                                    // C31 (GAP-044): the reference's new male rocker is
                                    // contestant_number_three (ATTITUDE Metal = kGenreBanger,
                                    // featheredshort hair colour 13, the white tank top:
                                    // xref round5/tour 09, 10, 19) [I: the original's pick
                                    // rule; the third of the gender's list here, not at random].
                                    // GD09_CREATOR_RANDOM=1: one at random (the "before").
                                    // Audit 3 batch 4 (A3-087, rules2 6): entry (stored random
                                    // index mod n), then a new random index on every request,
                                    // so consecutive rockers differ [C rules2]. The stored index
                                    // starts on 2 (the reference's first rocker, above) [I: the
                                    // original's starts random]. GD09_CREATOR_RANDOM_LEGACY=1:
                                    // always the third.
                                    static size_t stored = 2;
                                    size_t pick = std::min<size_t>(2, cs.size() - 1);
                                    if (SDL_getenv("GD09_CREATOR_RANDOM")) pick = size_t(std::rand()) % cs.size();
                                    else if (!SDL_getenv("GD09_CREATOR_RANDOM_LEGACY")) {
                                        pick = stored % cs.size();
                                        size_t next = size_t(std::rand());
                                        if (next % cs.size() == pick) next += 1;  // [I] consecutive differ
                                        stored = next;
                                    }
                                    const DataNode* c = cs[pick];
                                    if (const DataNode* o = c->find("outfit"))
                                        for (const auto& [cat, n] : entries(o)) creating->d.outfit[cat] = text(n);
                                    auto f = [&](const char* k, float def) {
                                        const DataNode* n = c->find(k);
                                        return n && n->children.size() > 1 ? n->floatAt(1) : def;
                                    };
                                    creating->d.height = f("height", 0.5f), creating->d.weight = f("weight", 0.5f);
                                    if (SDL_getenv("GD09_DEFORMLOG"))
                                        SDL_Log("creator: %s contestant %s weight %.2f height %.2f", creating->d.gender.c_str(), c->children[0].s.c_str(), double(creating->d.weight),
                                                double(creating->d.height));
                                    creating->d.skin = int(f("skin_color_index", 0)), creating->d.eye = int(f("eye_color_index", 0));
                                    creating->d.eyebrow = int(f("eyebrow_color_index", 0));
                                    if (const DataNode* a = c->find("attitude"); a && a->children.size() > 1) {
                                        try {
                                            creating->d.attitude = ui.interp().eval(a->children[1]).integerValue();
                                        } catch (const std::exception&) {
                                        }
                                    }
                                }
                            }
            }
            return r = Value::integer(0), true;
        }
        if (msg == "free" || msg == "free_all") return r = Value::integer(0), true;
        if (msg == "get_char" || msg == "get_tour_char") {
            if (!creating && gMeta) {
                creating = gMeta->newChar();
                std::vector<Value> a{Value::integer(getProp(in, "char_player_num").integerValue()), Value::symbol("male")};
                handleNative(in, "request", a, r);
            }
            if (creating && creating->d.outfit.empty()) {
                std::vector<Value> a{Value::integer(getProp(in, "char_player_num").integerValue()), Value::symbol(creating->d.gender)};
                handleNative(in, "request", a, r);
            }
            return r = Value::obj(creating), true;
        }
        if (msg == "random_char_name") {
            if (const std::string n = rb2OfferedName(ui, "char_names", creating && !creating->d.gender.empty() ? creating->d.gender : "male"); !n.empty())
                return r = Value::string(n), true;
            static const char* const kNames[] = {"Sid Vicious Jr", "Ziggy", "Roxy", "Jett", "Axl", "Joan", "Nikki", "Lux", "Stiv", "Wendy"};
            return r = Value::string(kNames[std::rand() % 10]), true;
        }
        if (msg == "add_char_to_profile") {
            if (gMeta && creating && std::find(gMeta->chars.begin(), gMeta->chars.end(), creating) == gMeta->chars.end()) {
                if (creating->d.name.empty()) creating->d.name = "Rocker";
                gMeta->chars.push_back(creating);
                gMeta->save();
                gMeta->charList->refresh();
            }
            return r = Value::integer(0), true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
};

// Panels whose own natives only steer what the port does not draw yet (the
// practice space's cameras, the world map's zoom): answered, logged once [I].
class QuietPanelObj : public PanelObj {
public:
    QuietPanelObj(UiManager& u, const std::string& name, const std::string& cls, std::set<std::string> quiet)
        : PanelObj(u, name, cls), quiet_(std::move(quiet)) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (quiet_.count(msg)) return ui.logOnce("STUB-quiet " + className() + " " + msg), r = Value::integer(0), true;
        return PanelObj::handleNative(in, msg, args, r);
    }

private:
    std::set<std::string> quiet_;
};

// C26: Rock Band 2's gig results (tour_world_complete.milo, an
// EventCompleteDir; ui/tour_world/tour_world.dta tour_world_complete_panel):
// add_item <icon glyph> <text> <cue> [<from> <to>] fills the next row
// (icon<N>.lbl, text<N>.lbl: the text's %s / %d the number, -1 none),
// set_moment <name> <text> <value> <cue> <good> a moment's line
// (moment_success0 / moment_fail0), play shows them, skip ends the count
// (FALSE: nothing left, the script moves on) [C data: the messages, the
// milo's labels; reference capture 26: "You earned $25", "You gained 98
// fans", "A city shirt is now in your closet!", "New gigs available: 2";
// I: the rows show their end values at once, no count-up or cues].
class TourCompletePanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "add_item") {
            Item it;
            it.icon = args.size() > 0 ? in.evalValue(args[0]).str() : std::string();
            it.text = args.size() > 1 ? in.evalValue(args[1]).str() : std::string();
            it.value = args.size() > 4 ? in.evalValue(args[4]).integerValue() : -1;
            if (args.size() <= 4) it.value = -2;  // no number
            items_.push_back(it);
            return true;
        }
        if (msg == "set_moment") {
            Item it;
            it.text = args.size() > 1 ? in.evalValue(args[1]).str() : std::string();
            it.value = args.size() > 2 ? in.evalValue(args[2]).integerValue() : -1;
            it.good = args.size() > 4 && in.evalValue(args[4]).truthy();
            moments_.push_back(it);
            return true;
        }
        if (msg == "play") return show(in), true;
        if (msg == "skip") return true;  // shown whole at play: nothing to skip
        return PanelObj::handleNative(in, msg, args, r);
    }
    void nativeEnter() {}

private:
    struct Item {
        std::string icon, text;
        int value = -2;
        bool good = true;
    };
    std::vector<Item> items_, moments_;
    static std::string format(const Item& it) {
        if (it.value == -2 || it.value < 0) {
            if (it.text.find('%') == std::string::npos) return it.text;
        }
        std::string out;
        for (size_t i = 0; i < it.text.size(); ++i) {
            if (it.text[i] == '%' && i + 1 < it.text.size() && (it.text[i + 1] == 's' || it.text[i + 1] == 'd' || it.text[i + 1] == 'i')) {
                if (it.value >= 0) {
                    const std::string d = std::to_string(it.value);
                    for (size_t k = 0; k < d.size(); ++k) out += (k && (d.size() - k) % 3 == 0 ? "," : "") + std::string(1, d[k]);
                }
                ++i;
                continue;
            }
            out += it.text[i];
        }
        return out;
    }
    void set(Interp& in, const std::string& comp, const std::string& text, bool showing) {
        if (ComponentObj* c = component(comp)) {
            if (showing) in.send(c, "set_localized", {Value::string(text)}, false);
            in.send(c, "set_showing", {Value::integer(showing ? 1 : 0)}, false);
        }
    }
    void show(Interp& in) {
        for (int i = 0; i < 5; ++i) {
            const bool on = i < int(items_.size());
            set(in, "icon" + std::to_string(i) + ".lbl", on ? items_[size_t(i)].icon : std::string(), on);
            set(in, "text" + std::to_string(i) + ".lbl", on ? format(items_[size_t(i)]) : std::string(), on);
        }
        for (const char* kind : {"success", "fail"})
            for (int i = 0; i < 2; ++i) {
                const std::string base = std::string("moment_") + kind + std::to_string(i);
                int k = -1, seen = 0;
                for (size_t m = 0; m < moments_.size(); ++m)
                    if (moments_[m].good == (kind[0] == 's') && seen++ == i) k = int(m);
                set(in, base + ".lbl", k >= 0 ? format(moments_[size_t(k)]) : std::string(), k >= 0);
                if (ComponentObj* g = component(base + ".grp")) in.send(g, "set_showing", {Value::integer(k >= 0 ? 1 : 0)}, false);
            }
        if (SDL_getenv("GD09_UILOG"))
            for (const Item& it : items_) SDL_Log("ui: gig complete item '%s' %s", it.icon.c_str(), format(it).c_str());
        items_.clear(), moments_.clear();
    }
};

// A tattoo location's set (ui.dta (patch (tattoos (<location> <set> <proxy>)))) [C data].
std::string patchSetOf(UiManager& ui, const std::string& location) {
    const DataNode* cfg = Band::rbPatchConfig(ui.data());
    const DataNode* t = cfg ? cfg->find("tattoos") : nullptr;
    const DataNode* e = t ? t->find(location) : nullptr;
    return e && e->children.size() > 1 ? e->children[1].s : std::string();
}

std::map<std::string, chr::Patch> wornPatches(UiManager& ui, const CharData& d) {
    std::map<std::string, chr::Patch> out;
    for (const auto& [loc, i] : d.tattoos) {
        auto it = d.patchSets.find(patchSetOf(ui, loc));
        if (i >= 0 && it != d.patchSets.end() && size_t(i) < it->second.size()) out[loc] = it->second[size_t(i)];
    }
    return out;
}

// A profile character's look for its menu preview (ui/rb_char_preview.h).
RbCharPreview::Look previewLook(const RbCharObj& c) {
    RbCharPreview::Look l;
    l.gender = c.d.gender.empty() ? "male" : c.d.gender;
    l.instrument = c.d.instrument.empty() ? "guitar" : c.d.instrument;
    l.outfit = c.d.outfit;
    for (const auto& [cat, o] : gShopTryOn) l.outfit[cat] = o;
    // A3-070: the picked colours, the ones being tried over them (a new
    // piece tried on drops the colours of the one worn) [I].
    {
        std::map<std::string, std::pair<int, int>> cols = c.d.colors;
        for (const auto& [cat, o] : gShopTryOn) cols.erase(cat);
        for (const auto& [cat, pc] : gShopTryOnColors) cols[cat] = pc;
        for (const auto& [cat, pc] : cols) l.colors.push_back({cat, pc});
    }
    l.skin = c.d.skin, l.attitude = uint32_t(c.d.attitude), l.weight = c.d.weight, l.height = c.d.height;
    if (gMeta) l.patches = wornPatches(gMeta->ui(), c.d);
    return l;
}

// C61: the look of a lobby slot's character, the player config's get_char:
// a profile character (RbCharObj), or the instrument's premade stand-in
// prefab_<instrument> (the lobby's "prefab" row, show_prefab_chars) drawn
// as the premade Band::rbLobbyPrefab picks for the player (prefabs.dtb's
// look, colours included) [C data: the look; I: which premade]. Before:
// only profile characters, the Band Quickplay lobby's slots stayed empty.
// GD09_LOBBY_PREFAB_LEGACY=1: profile characters only.
bool slotLook(UiManager& ui, ScriptObject* ch, int player, RbCharPreview::Look& out) {
    if (auto* c = dynamic_cast<RbCharObj*>(ch)) return out = previewLook(*c), true;
    static const bool legacy = SDL_getenv("GD09_LOBBY_PREFAB_LEGACY") != nullptr;
    if (legacy || !ch || ch->name().rfind("prefab_", 0) != 0) return false;
    const std::string inst = ch->name().substr(7);
    const std::string name = Band::rbLobbyPrefab(ui.data(), inst, player);
    Band::Config::RbLook l;
    std::vector<std::pair<std::string, std::pair<int, int>>> cols;
    if (name.empty() || !Band::rbPrefabLook(ui.data(), name, l, &cols)) return false;
    out = RbCharPreview::Look();
    out.gender = l.gender, out.instrument = inst, out.outfit = l.outfit, out.skin = l.skin, out.attitude = l.attitude;
    out.weight = l.weight, out.height = l.height, out.colors = cols;
    if (SDL_getenv("GD09_SHOTLOG")) {
        static std::string lastLogged[4];
        if (player >= 0 && player < 4 && lastLogged[player] != name) lastLogged[player] = name, SDL_Log("practice space: player %d %s <- premade %s", player, ch->name().c_str(), name.c_str());
    }
    return true;
}

// C39 (GAP-043): the Environ of the group holding a character's proxy
// (practice_space.milo: creator.pxy in chars_head.grp, coop0..3.pxy in a
// group, both environ band.env) [C data]; the panel's own environ is none,
// so the characters were drawn flat white. GD09_CHARENV_LEGACY=1: the
// panel's.
std::string proxyEnviron(const gfx::UiView& v, const std::string& proxy) {
    static const bool legacy = SDL_getenv("GD09_CHARENV_LEGACY") != nullptr;
    if (legacy || !v.milo()) return {};
    for (const auto& o : v.milo()->root().objects)
        if (const auto* g = o->as<scene::Group>(); g && !g->environment.empty())
            if (std::find(g->objects.begin(), g->objects.end(), proxy) != g->objects.end()) return g->environment;
    return {};
}

// RB's select_cam on a menu's WorldDir panel (practice_space_panel,
// shop_char_panel): the panel draws through its <name>.shot, a BandCamShot
// of its milo (practice_space.milo creator / creator_heads, store.milo
// idle / makeup / tattoo_* ...) [C data]. The camera is the shot framed by
// CameraDirector::evaluate over the panel's objects (targets, parents,
// path); a target naming the character's slot is the previewed
// character's bone (its subpart), else its place [I: RB's targets on a
// shell character]. The shot plays from its selection (C60), no blend from the last [I].
class PanelShotCamera {
public:
    void select(const std::string& shot) {
        if (shot != shot_) shot_ = shot, at_ = double(SDL_GetTicks());
    }
    const std::string& shot() const { return shot_; }
    // The selected BandCamShot's teleport of `object` (its band targets'
    // (target, teleport, xfm): RB's BandCamShot rev 14, RB 0x822D9640)
    // [C data]: practice_space.milo's coop_hub moves coop0..3.pxy to
    // where the hub's camera frames the band; false when it does not.
    bool teleport(const gfx::UiView& view, const std::string& object, scene::Xfm& out) const {
        const auto* b = shot_.empty() ? nullptr : dynamic_cast<const scene::BandCamShot*>(view.find(shot_ + ".shot"));
        if (b)
            for (const auto& t : b->bandTargets)
                if (t.teleport && t.target == object) return out = t.to, true;
        return false;
    }
    // The selected BandCamShot's clip group for `object` (its band target's
    // anim: store.milo's enter -> shell_idle, guitar -> hold_instrument ...)
    // [C data]; empty when none.
    std::string targetAnim(const gfx::UiView& view, const std::string& object) const {
        const auto* b = shot_.empty() ? nullptr : dynamic_cast<const scene::BandCamShot*>(view.find(shot_ + ".shot"));
        if (b)
            for (const auto& t : b->bandTargets)
                if (t.target == object) return t.anim;
        return {};
    }
    // Sets (or clears) the view's camera; `slot` / `ch`: the character's slot and the preview.
    void apply(gfx::UiView& view, const std::string& slot, chr::Character* ch) {
        if (legacy()) return view.clearCameraOverride();
        const auto* cs = shot_.empty() ? nullptr : dynamic_cast<const scene::CamShot*>(view.find(shot_ + ".shot"));
        applyShowLists(view, cs);
        if (!cs || cs->keyframes.empty()) return view.clearCameraOverride();
        Scene scene(view, slot, ch);
        // C57 (docs/spec/gd09_ui_camshot.md §3) [C]: while the creator's
        // character is loaded, the practice-space panel copies its bone_head
        // world transform onto creator.trans every update, so creator,
        // creator01..03 and creator_heads aim at the head (the yaw follows
        // the idle sway) instead of the authored point. A character not yet
        // placed (drawn) keeps the authored transform.
        // GD09_CREATOR_HEAD_LEGACY=1: the authored creator.trans.
        static const bool headLegacy = SDL_getenv("GD09_CREATOR_HEAD_LEGACY") != nullptr;
        if (!headLegacy && ch && ch != headPlaced_) {
            // The character's transform is set at its first draw (after this
            // frame's camera): from the next frame on its head is in place.
            headPlaced_ = ch;
        } else if (!headLegacy && ch && view.find("creator.trans")) {
            scene::Xfm head;
            if (ch->worldOf("bone_head.mesh", head) || ch->worldOf("bone_head.trans", head)) scene.overrideXfm("creator.trans", head);
        }
        if (!ch) headPlaced_ = nullptr;
        CameraDirector::Dof dof;
        // C60: the shot plays from its selection at 30 frames a second
        // (CamShot frames), so a moving shot moves: practice_space.milo's
        // createband (the band-name panel) is four keyframes, looping: a
        // 400-frame dolly past the drums, a cut, a 400-frame dolly past the
        // couch [C data]; the original's band-name background drifts and
        // alternates between the drums and the couch (xref/round5/tour
        // m16_*, 16_after_start, 18_band_named, m19_*). Single-keyframe
        // shots (creator, coop_enter, coop_hub) are unchanged.
        // GD09_PANELSHOT_STILL_LEGACY=1: the first frame only (before).
        static const bool stillLegacy = SDL_getenv("GD09_PANELSHOT_STILL_LEGACY") != nullptr;
        const float frame = stillLegacy ? 0.0f : float(std::max(0.0, double(SDL_GetTicks()) - at_) * 0.03);
        const gfx::Camera cam = CameraDirector::evaluate(scene, *cs, frame, &dof);
        view.setCameraOverride(cam);
        // C39's panel depth of field (the shot's DOF, focal target or its
        // first target, min blur): C57 dropped this call by accident, so
        // Choose Gender / Rocker Maker / band name drew a sharp room (C60).
        view.setPanelDof(dof.on, dof.focus, dof.blurDepth, dof.maxBlur, dof.minBlur);
        static const bool log = SDL_getenv("GD09_SHOTLOG") != nullptr;
        if (log) {
            static std::string last;
            if (last != shot_) {
                last = shot_;
                SDL_Log("select_cam %s: camera at %.1f %.1f %.1f, forward %.2f %.2f %.2f, fov %.3f, dof %d focus %.1f depth %.2f max %.2f min %.2f", shot_.c_str(), cam.world.m[12], cam.world.m[13],
                        cam.world.m[14], cam.world.m[4], cam.world.m[5], cam.world.m[6], cam.yFov, int(dof.on), double(dof.focus), double(dof.blurDepth), double(dof.maxBlur), double(dof.minBlur));
                for (const auto& k : cs->keyframes) {
                    std::string tg;
                    for (const auto& t : k.targets) tg += " " + t.object + (t.subpart.empty() ? "" : ":" + t.subpart);
                    SDL_Log("select_cam %s: keyframe dur %.0f blend %.0f ease %.2f pos %.1f %.1f %.1f fwd %.2f %.2f %.2f fov %.3f so %.3f %.3f parent '%s' upr %d targets%s focal '%s' path '%s' (looping %d loop_kf %d rate %d)", shot_.c_str(), double(k.duration), double(k.blend), double(k.blendEase),
                            double(k.xfm.pos[0]), double(k.xfm.pos[1]), double(k.xfm.pos[2]), double(k.xfm.rot[3]), double(k.xfm.rot[4]), double(k.xfm.rot[5]), double(k.fieldOfView),
                            double(k.screenOffset[0]), double(k.screenOffset[1]), k.parent.object.c_str(), int(k.useParentRotation), tg.c_str(), k.focalTarget.object.c_str(), cs->path.c_str(), int(cs->looping), cs->loopKeyframe, int(cs->anim.rate));
                    std::array<float, 3> tp{};
                    scene::Xfm tx;
                    if (!k.targets.empty() && scene.targetPoint(k.targets[0], tp)) SDL_Log("select_cam %s:   target point %.1f %.1f %.1f", shot_.c_str(), double(tp[0]), double(tp[1]), double(tp[2]));
                    (void)tx;
                }
                if (const auto* b = dynamic_cast<const scene::BandCamShot*>(cs))
                    for (const auto& t : b->bandTargets)
                        SDL_Log("select_cam %s: target %s teleport %d to %.1f %.1f %.1f anim '%s'", shot_.c_str(), t.target.c_str(), int(t.teleport),
                                t.to.pos[0], t.to.pos[1], t.to.pos[2], t.anim.c_str());
            }
        }
    }

    // C31 (GAP-039): the selected shot's hide and show lists (the CamShot's
    // hide_list / show_list [C data], as the venue director's
    // applyShowLists): practice_space.milo's coop_hub and
    // coop_select_sel_dif hide beam_A.mesh (the light cone, a big white
    // surface in front of the hub camera), PS_light_pole_A.mesh,
    // master_can04.mesh and lantern06.mesh; only the objects the shot
    // changed are set back when another shot is selected.
    void applyShowLists(gfx::UiView& view, const scene::CamShot* cs) {
        if (&view != listedView_) hid_.clear(), shown_.clear(), listed_ = nullptr, listedView_ = &view;
        if (cs == listed_) {
            if (cs)  // the panel's scripts may have shown one again
                for (const std::string& h : cs->hideList)
                    if (const scene::Object* o = view.find(h); o && view.showing(o)) {
                        view.setShowing(o, false);
                        if (std::find(hid_.begin(), hid_.end(), o) == hid_.end()) hid_.push_back(o);
                    }
            return;
        }
        for (const scene::Object* o : shown_) view.setShowing(o, false);
        for (const scene::Object* o : hid_) view.setShowing(o, true);
        hid_.clear(), shown_.clear();
        listed_ = cs;
        if (!cs || showListsOff()) return;
        for (const std::string& h : cs->hideList)
            if (const scene::Object* o = view.find(h); o && view.showing(o)) view.setShowing(o, false), hid_.push_back(o);
        for (const std::string& n : cs->showList)
            if (const scene::Object* o = view.find(n); o && !view.showing(o)) view.setShowing(o, true), shown_.push_back(o);
    }
    // GD09_PANELSHOT_LISTS_OFF=1: the shots' hide / show lists not applied (the "before").
    static bool showListsOff() {
        static const bool l = SDL_getenv("GD09_PANELSHOT_LISTS_OFF") != nullptr;
        return l;
    }

    // GD09_SHOTCAM_LEGACY=1: the panels' own cameras and D83's creator.trans (the walks' "before").
    static bool legacy() {
        static const bool l = SDL_getenv("GD09_SHOTCAM_LEGACY") != nullptr;
        return l;
    }

private:
    class Scene : public ShotScene {
    public:
        Scene(const gfx::UiView& v, const std::string& slot, chr::Character* ch) : v_(v), slot_(slot), ch_(ch) {}
        bool targetPoint(const scene::CamTarget& t, std::array<float, 3>& out) const override {
            scene::Xfm x;
            if (!parentXfm(t, x)) return false;
            out = x.pos;
            return true;
        }
        bool parentXfm(const scene::CamTarget& t, scene::Xfm& out) const override {
            if (t.object.empty()) return false;
            if (!overName_.empty() && t.object == overName_) return out = over_, true;
            if (ch_ && t.object == slot_) {
                if (!t.subpart.empty() && ch_->worldOf(t.subpart, out)) return true;
                out = ch_->xfm();
                return true;
            }
            return v_.worldXfm(t.object, out);
        }
        const scene::TransAnim* path(const std::string& name) const override { return dynamic_cast<const scene::TransAnim*>(v_.find(name)); }
        // An object's world transform set for this evaluation (creator.trans on the head).
        void overrideXfm(const std::string& name, const scene::Xfm& x) { overName_ = name, over_ = x; }

    private:
        const gfx::UiView& v_;
        std::string slot_;
        chr::Character* ch_;
        std::string overName_;
        scene::Xfm over_;
    };
    const chr::Character* headPlaced_ = nullptr;
    std::string shot_;
    double at_ = 0;
    const scene::CamShot* listed_ = nullptr;
    const gfx::UiView* listedView_ = nullptr;
    std::vector<const scene::Object*> hid_, shown_;
};

// C31 (GAP-045): Rock Band 2's tour map background (tour_world_bg_panel, a
// WorldMapPanel; ui/tour_world/tour_world.dta, tour_world_map.milo, a
// WorldMapDir) [C data: the scripts' sync <town> <venue> <zoomed>; the
// milo's world_all.trans note "This object is rotated in order to move the
// target city to the front of the globe. Everything that should rotate with
// the world (buildings, city & building markers, etc) should be underneath
// it", zoom.grp's "This group is animated to zoom the camera in and out"
// (ocean_mask.tnm, cloud_hide.anim, world_zoom.shot), world_zoom.shot's two
// keyframes (the globe; the city close: both aim at the globe's front, -y)].
// I: how the original turns the globe (here: the town's centre, its
// <town>.grp meshes, to the front with the globe's north kept up) and the
// zoom's pace (zoom.grp's frames at 30 a second; the screens entered
// zoomed show the end at once, as reference capture m21 does).
class WorldMapPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "sync") {
            r = Value::integer(0);
            town_ = args.size() > 0 ? in.evalValue(args[0]).str() : std::string();
            venue_ = args.size() > 1 ? in.evalValue(args[1]).str() : std::string();
            zoomed_ = args.size() > 2 && in.evalValue(args[2]).truthy();
            if (log()) SDL_Log("world map: sync %s %s %d", town_.c_str(), venue_.c_str(), int(zoomed_));
            return true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
    void enter() override {
        PanelObj::enter();
        snap_ = true;
    }
    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        dt_ += dtMs;
    }
    void draw() override {
        if (view && !legacy()) place(*view);
        PanelObj::draw();
    }

private:
    static bool legacy() {
        static const bool l = SDL_getenv("GD09_WORLDMAP_LEGACY") != nullptr;
        return l;
    }
    static bool log() {
        static const bool l = SDL_getenv("GD09_WORLDMAP_LOG") != nullptr;
        return l;
    }
    static bool markerOff() {
        static const bool l = SDL_getenv("GD09_WORLDMAP_MARKER_OFF") != nullptr;
        return l;
    }
    static bool textUpOff() {
        static const bool l = SDL_getenv("GD09_WORLDMAP_TEXTUP_OFF") != nullptr;
        return l;
    }
    class NoTargets : public ShotScene {
    public:
        explicit NoTargets(const gfx::UiView& v) : v_(v) {}
        bool targetPoint(const scene::CamTarget& t, std::array<float, 3>& out) const override {
            scene::Xfm x;
            if (!parentXfm(t, x)) return false;
            return out = x.pos, true;
        }
        bool parentXfm(const scene::CamTarget& t, scene::Xfm& out) const override { return !t.object.empty() && v_.worldXfm(t.object, out); }
        const scene::TransAnim* path(const std::string& name) const override { return dynamic_cast<const scene::TransAnim*>(v_.find(name)); }

    private:
        const gfx::UiView& v_;
    };
    // The town's centre in world_all's own frame (its <town>.grp meshes'
    // vertices), cached per town.
    bool townDir(gfx::UiView& v, const scene::Object* world, std::array<float, 3>& out) {
        const std::string key = SDL_getenv("GD09_WORLDMAP_VENUE") && !venue_.empty() ? town_ + "_" + venue_ : town_;
        if (auto it = dirs_.find(key); it != dirs_.end()) return out = it->second, true;
        const auto* g = dynamic_cast<const scene::Group*>(v.find(key + ".grp"));
        if (!g) return false;
        const scene::Xfm wa = v.pose().world(world);
        double sum[3] = {0, 0, 0};
        size_t n = 0;
        std::vector<std::string> names = g->objects;
        if (log()) names.push_back("marker_" + town_ + ".mesh"), names.push_back(town_ + "_text.mesh"), names.push_back("land_" + town_ + ".mesh");
        for (const std::string& name : names) {
            const auto* m = dynamic_cast<const scene::Mesh*>(v.find(name));
            if (!m || m->verts.empty()) continue;
            if (log()) {
                const scene::Xfm mw = v.pose().world(m);
                double c[3] = {0, 0, 0};
                for (const auto& vx : m->verts)
                    for (int j = 0; j < 3; ++j) c[j] += vx.pos[0] * mw.rot[0 * 3 + j] + vx.pos[1] * mw.rot[1 * 3 + j] + vx.pos[2] * mw.rot[2 * 3 + j] + mw.pos[j];
                SDL_Log("world map: %s %s world centre %.1f %.1f %.1f (%zu)", town_.c_str(), name.c_str(), c[0] / double(m->verts.size()), c[1] / double(m->verts.size()),
                        c[2] / double(m->verts.size()), m->verts.size());
            }
            const scene::Xfm mw = v.pose().world(m);
            for (const auto& vx : m->verts) {
                float p[3];
                for (int j = 0; j < 3; ++j)
                    p[j] = vx.pos[0] * mw.rot[0 * 3 + j] + vx.pos[1] * mw.rot[1 * 3 + j] + vx.pos[2] * mw.rot[2 * 3 + j] + mw.pos[j];
                // into world_all's frame: (p - pos) R^T
                for (int i = 0; i < 3; ++i)
                    sum[i] += (p[0] - wa.pos[0]) * wa.rot[i * 3 + 0] + (p[1] - wa.pos[1]) * wa.rot[i * 3 + 1] + (p[2] - wa.pos[2]) * wa.rot[i * 3 + 2];
                ++n;
            }
        }
        if (log())
            for (const char* gname : {"boston.grp", "boston_small_club.grp", "newyork.grp", "markers.grp", "text.grp", "everything.grp", "world_main.grp", "east_coast.grp", "boston_anims.grp"})
                if (const auto* gg = dynamic_cast<const scene::Group*>(v.find(gname)))
                    SDL_Log("world map: %s authored showing %d, now %d, %zu objects", gname, int(gg->draw.showing), int(v.showing(gg)), gg->objects.size());
        if (!n) return false;
        out = {float(sum[0] / double(n)), float(sum[1] / double(n)), float(sum[2] / double(n))};
        if (const char* mode = SDL_getenv("GD09_WORLDMAP_TARGET"); mode && std::string(mode) == "marker") {
            scene::Xfm mx;
            if (v.worldXfm("marker_" + town_ + ".mesh", mx))
                for (int i = 0; i < 3; ++i)
                    out[size_t(i)] = (mx.pos[0] - wa.pos[0]) * wa.rot[size_t(i * 3 + 0)] + (mx.pos[1] - wa.pos[1]) * wa.rot[size_t(i * 3 + 1)] + (mx.pos[2] - wa.pos[2]) * wa.rot[size_t(i * 3 + 2)];
        }
        dirs_[key] = out;
        if (log()) SDL_Log("world map: %s centre %.1f %.1f %.1f (%zu vertices)", town_.c_str(), out[0], out[1], out[2], n);
        return true;
    }
    static std::array<float, 3> norm(std::array<float, 3> a) {
        const float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
        if (l > 1e-6f) a[0] /= l, a[1] /= l, a[2] /= l;
        return a;
    }
    // world_all turned so the town faces the front (-y) with the globe's
    // north (world +z under the milo's own world_all) up.
    bool townRotation(gfx::UiView& v, const scene::Object* world, std::array<float, 9>& rot) {
        // The town's marker (markers.grp's marker_<town>.mesh, a pin on the
        // globe: its z the globe's outward normal there, its x along the
        // town) turned to face the camera: z to the front (-y), x to the
        // screen's right (+x), y up (+z) [C data: the markers' axes; the
        // shot's camera looks along +y with +x right].
        if (!markerOff()) {
            scene::Xfm mx;
            if (v.worldXfm("marker_" + town_ + ".mesh", mx)) {
                const scene::Xfm wa = v.pose().world(world);
                std::array<std::array<float, 3>, 3> M;  // the marker's axes in world_all's frame
                for (int r = 0; r < 3; ++r) {
                    for (int i = 0; i < 3; ++i)
                        M[size_t(r)][size_t(i)] = mx.rot[size_t(r * 3 + 0)] * wa.rot[size_t(i * 3 + 0)] + mx.rot[size_t(r * 3 + 1)] * wa.rot[size_t(i * 3 + 1)] +
                                                  mx.rot[size_t(r * 3 + 2)] * wa.rot[size_t(i * 3 + 2)];
                    M[size_t(r)] = norm(M[size_t(r)]);
                }
                const std::array<std::array<float, 3>, 3> W = {{{1, 0, 0}, {0, 0, 1}, {0, -1, 0}}};
                for (int i = 0; i < 3; ++i)
                    for (int j = 0; j < 3; ++j)
                        rot[size_t(i * 3 + j)] = M[0][size_t(i)] * W[0][size_t(j)] + M[1][size_t(i)] * W[1][size_t(j)] + M[2][size_t(i)] * W[2][size_t(j)];
                return true;
            }
        }
        std::array<float, 3> d;
        if (!townDir(v, world, d)) return false;
        const auto* t = dynamic_cast<const scene::TransObj*>(world);
        if (!t) return false;
        const auto& a = t->trans.local.rot;
        const std::array<float, 3> e1 = norm(d);
        std::array<float, 3> nl = {a[0 * 3 + 2], a[1 * 3 + 2], a[2 * 3 + 2]};  // world +z in world_all's frame
        // Which way the city faces: the town's title (<town>_text.mesh, the
        // glowing 3D name standing behind the city) reads left to right on
        // the screen (its own x axis to the camera's right, +x) [C data: the
        // mesh's axes; the camera's right is world_zoom.shot's +x].
        std::array<float, 3> right = {0, 0, 0};
        static const std::map<std::string, std::string> kTextName = {
            {"losangeles", "los_angeles"}, {"newyork", "nyc"}, {"sanfrancisco", "san_fran"}};
        const auto tn = kTextName.find(town_);
        bool haveRight = false;
        if (const scene::Object* tx = v.find((tn != kTextName.end() ? tn->second : town_) + "_text.mesh"); tx && !textUpOff()) {
            const scene::Xfm tw = v.pose().world(tx), wa = v.pose().world(world);
            const float* ax = &tw.rot[0];
            // into world_all's frame (R^T of its world xfm now)
            for (int i = 0; i < 3; ++i) right[size_t(i)] = ax[0] * wa.rot[size_t(i * 3 + 0)] + ax[1] * wa.rot[size_t(i * 3 + 1)] + ax[2] * wa.rot[size_t(i * 3 + 2)];
            haveRight = true;
        }
        if (!haveRight) {  // north (world +z under the milo's world_all) up instead
            const std::array<float, 3> up = norm(nl);
            right = {e1[1] * up[2] - e1[2] * up[1], e1[2] * up[0] - e1[0] * up[2], e1[0] * up[1] - e1[1] * up[0]};
            right = {-right[0], -right[1], -right[2]};
        }
        if (log()) {
            static bool once = false;
            scene::Xfm mx;
            if (!once && v.worldXfm("marker_" + town_ + ".mesh", mx)) {
                once = true;
                const scene::Xfm wa = v.pose().world(world);
                for (int r = 0; r < 3; ++r) {
                    float ax[3];
                    for (int i = 0; i < 3; ++i) ax[i] = mx.rot[size_t(r * 3 + 0)] * wa.rot[size_t(i * 3 + 0)] + mx.rot[size_t(r * 3 + 1)] * wa.rot[size_t(i * 3 + 1)] + mx.rot[size_t(r * 3 + 2)] * wa.rot[size_t(i * 3 + 2)];
                    SDL_Log("world map: marker axis %d %.3f %.3f %.3f", r, ax[0], ax[1], ax[2]);
                }
                SDL_Log("world map: text right %.3f %.3f %.3f, dir %.3f %.3f %.3f", right[0], right[1], right[2], e1[0], e1[1], e1[2]);
            }
        }
        const float k = right[0] * e1[0] + right[1] * e1[1] + right[2] * e1[2];
        const std::array<float, 3> e2 = norm({right[0] - k * e1[0], right[1] - k * e1[1], right[2] - k * e1[2]});
        const std::array<float, 3> e3 = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
        const std::array<std::array<float, 3>, 3> E = {e1, e2, e3};
        const std::array<std::array<float, 3>, 3> W = {{{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}};  // front, right, front x right
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) rot[size_t(i * 3 + j)] = E[0][size_t(i)] * W[0][size_t(j)] + E[1][size_t(i)] * W[1][size_t(j)] + E[2][size_t(i)] * W[2][size_t(j)];
        return true;
    }
    void place(gfx::UiView& v) {
        const double dt = dt_;
        dt_ = 0;
        const scene::Object* world = v.find("world_all.trans");
        // The towns' own groups (<town>.grp: the buildings, the venues'
        // groups, the street lights) are hidden in the milo; the map shows
        // them (the towns from markers.grp's marker_<town>.mesh) [I: which
        // the original shows; reference 23 shows Boston and a neighbour].
        if (!townsShown_ && log()) {
            const scene::Xfm wa = v.pose().world(world);
            if (const auto* mk = dynamic_cast<const scene::Group*>(v.find("markers.grp")))
                for (const std::string& m : mk->objects) {
                    const std::string t = m.substr(7, m.size() - 12);
                    const auto* g = dynamic_cast<const scene::Group*>(v.find(t + ".grp"));
                    double c[3] = {0, 0, 0};
                    size_t n = 0;
                    for (const std::string& name : g ? g->objects : std::vector<std::string>{}) {
                        const auto* me = dynamic_cast<const scene::Mesh*>(v.find(name));
                        if (!me) continue;
                        const scene::Xfm mw = v.pose().world(me);
                        for (const auto& vx : me->verts) {
                            for (int j = 0; j < 3; ++j) c[j] += vx.pos[0] * mw.rot[0 * 3 + j] + vx.pos[1] * mw.rot[1 * 3 + j] + vx.pos[2] * mw.rot[2 * 3 + j] + mw.pos[j];
                            ++n;
                        }
                    }
                    scene::Xfm mx;
                    const bool hm = v.worldXfm(m, mx);
                    if (n) SDL_Log("world map: town %s world %.1f %.1f %.1f r %.1f marker %d %.1f %.1f %.1f (wa pos %.1f)", t.c_str(), c[0] / n, c[1] / n, c[2] / n,
                                   std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]) / n, int(hm), mx.pos[0], mx.pos[1], mx.pos[2], wa.pos[0]);
                }
        }
        if (!townsShown_) {
            townsShown_ = true;
            if (const auto* mk = dynamic_cast<const scene::Group*>(v.find("markers.grp")))
                for (const std::string& m : mk->objects)
                    if (m.rfind("marker_", 0) == 0 && m.size() > 12) {
                        const std::string t = m.substr(7, m.size() - 12);
                        if (const scene::Object* g = v.find(t + ".grp")) v.setShowing(g, true);
                    }
        }
        if (world && !town_.empty()) {
            std::array<float, 9> want;
            if (townRotation(v, world, want)) {
                // A town change while up turns the globe there (I: pace).
                if (snap_ || !hasRot_) rot_ = want;
                else {
                    const float f = std::clamp(float(dt / 400.0), 0.0f, 1.0f);
                    for (size_t i = 0; i < 9; ++i) rot_[i] += (want[i] - rot_[i]) * f;
                    // re-orthonormalize the rows
                    std::array<float, 3> r0 = norm({rot_[0], rot_[1], rot_[2]}), r1 = {rot_[3], rot_[4], rot_[5]};
                    const float k = r0[0] * r1[0] + r0[1] * r1[1] + r0[2] * r1[2];
                    r1 = norm({r1[0] - k * r0[0], r1[1] - k * r0[1], r1[2] - k * r0[2]});
                    const std::array<float, 3> r2 = {r0[1] * r1[2] - r0[2] * r1[1], r0[2] * r1[0] - r0[0] * r1[2], r0[0] * r1[1] - r0[1] * r1[0]};
                    rot_ = {r0[0], r0[1], r0[2], r1[0], r1[1], r1[2], r2[0], r2[1], r2[2]};
                }
                hasRot_ = true;
                scene::Xfm x = dynamic_cast<const scene::TransObj*>(world)->trans.local;
                x.rot = rot_;
                v.pose().setLocal(world, x);
            }
        }
        // The zoom: zoom.grp's frames (world_zoom.shot, the ocean mask, the
        // clouds) toward its end when zoomed, toward 0 when not.
        const float end = std::max(v.endFrame("zoom.grp"), 0.0f);
        const float target = zoomed_ ? end : 0.0f;
        if (snap_) zoomFrame_ = target;
        else {
            const float step = float(dt / 1000.0 * 30.0);
            zoomFrame_ = zoomFrame_ < target ? std::min(target, zoomFrame_ + step) : std::max(target, zoomFrame_ - step);
        }
        snap_ = false;
        v.setFrame("zoom.grp", zoomFrame_);
        // The town's title fades in with the zoom: <town>_anims.grp's
        // TEXT_<town>.mnm (alpha 0 at frame 0, 1 from 15 to 30, 0 at 45) [C
        // data; I: the frames the zoom plays].
        if (!town_.empty()) {
            const float tf = end > 0 ? zoomFrame_ / end * 15.0f : 0.0f;
            if (!lastTown_.empty() && lastTown_ != town_) v.setFrame(lastTown_ + "_anims.grp", 0);
            lastTown_ = town_;
            v.setFrame(town_ + "_anims.grp", tf);
        }
        if (const auto* shot = dynamic_cast<const scene::CamShot*>(v.find("world_zoom.shot")); shot && !shot->keyframes.empty()) {
            const float len = shot->lengthFrames();
            const float f = end > 0 ? zoomFrame_ / end * len : (zoomed_ ? len : 0.0f);
            v.setCameraOverride(CameraDirector::evaluate(NoTargets(v), *shot, f));
            if (log()) {
                static bool once = false;
                if (!once) {
                    once = true;
                    for (const auto& k : shot->keyframes)
                        SDL_Log("world map: shot key dur %.1f blend %.1f ease %.1f fov %.3f zoomfov %.3f off %.2f %.2f pos %.1f %.1f %.1f parent '%s' targets %zu focal '%s'",
                                k.duration, k.blend, k.blendEase, k.fieldOfView, k.zoomFov, k.screenOffset[0], k.screenOffset[1], k.xfm.pos[0], k.xfm.pos[1], k.xfm.pos[2],
                                k.parent.object.c_str(), k.targets.size(), k.focalTarget.object.c_str());
                    const gfx::Camera c = CameraDirector::evaluate(NoTargets(v), *shot, f);
                    SDL_Log("world map: camera %.1f %.1f %.1f fov %.3f near %.1f far %.1f", c.world.m[12], c.world.m[13], c.world.m[14], c.yFov, c.nearPlane, c.farPlane);
                }
            }
            if (log()) {
                static float lastF = -1;
                if (f != lastF) lastF = f, SDL_Log("world map: zoom frame %.1f of %.1f, shot frame %.1f of %.1f", zoomFrame_, end, f, len);
            }
        }
    }
    std::string town_, venue_, lastTown_;
    bool zoomed_ = false, snap_ = true, hasRot_ = false, townsShown_ = false;
    double dt_ = 0;
    float zoomFrame_ = 0;
    std::array<float, 9> rot_{1, 0, 0, 0, 1, 0, 0, 0, 1};
    std::map<std::string, std::array<float, 3>> dirs_;
};

// The practice space (practice_space_panel, a CharSelectPanel:
// matchmaking.dta, practice_space.milo) [C data: the milo's objects]:
// - the creator (charcreator.dta: set_creator_player_num <n>, then
//   select_cam creator): the character being made stands at creator.pxy,
//   the UIProxy RB loads it into (creator.trans is the shots' target; D83
//   placed it at creator.trans, in the air);
// - a screen with player slots (the lobbies' player_panels): each slot's
//   player's character (its player config's get_char) at the slot's proxy
//   (coop0..3.pxy for four slots, hth0..1 for two, solo0 for one [I: RB's
//   CharSelectPanel 0x82827000.. not read]) while the slot's show_char
//   (matchmaking.dta MATCHMAKING_LOAD_CHAR_METHODS) is true;
// select_cam frames them (PanelShotCamera). GD09-083.
class PracticeSpacePanelObj : public QuietPanelObj {
public:
    using QuietPanelObj::QuietPanelObj;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "select_cam") {
            camBase_ = args.empty() ? std::string() : in.evalValue(args[0]).str(), camIndex_ = 0;
            return cam_.select(camBase_), r = Value::integer(0), true;
        }
        // Audit 3 batch 4 (A3-088 / A3-107, rules2 6): CHANGE CAMERA ANGLE
        // cycles the category's shots with the shop's next-shot rule (2.1):
        // creator, creator01, creator02, creator03, creator (4, measured).
        // GD09_CREATORCAM_LEGACY=1: unhandled.
        if ((msg == "select_next_cam" || msg == "has_multiple_cameras") && view && !camBase_.empty() && !SDL_getenv("GD09_CREATORCAM_LEGACY")) {
            auto nextShot = [&](int n) -> std::string {
                const std::string k = std::to_string(n);
                for (const std::string& c : {camBase_ + "_" + k, camBase_ + k, camBase_ + "0" + k, camBase_ + "_0" + k})
                    if (view->find(c + ".shot")) return c;
                return {};
            };
            if (msg == "has_multiple_cameras") return r = Value::integer(camIndex_ >= 1 || !nextShot(camIndex_ + 1).empty() ? 1 : 0), true;
            const std::string n = nextShot(camIndex_ + 1);
            if (!n.empty()) ++camIndex_, cam_.select(n);
            else camIndex_ = 0, cam_.select(camBase_);
            if (SDL_getenv("GD09_UILOG")) SDL_Log("creator camera: %s", cam_.shot().c_str());
            return r = Value::integer(0), true;
        }
        // RB2: set_creator_user <user> (charcreator.dta) [C data].
        if (msg == "set_creator_user") {
            const Value u = args.empty() ? Value::integer(0) : in.evalValue(args[0]);
            return creator_ = u.object ? in.send(u.object, "player_num", {}, false).integerValue() : -1, r = Value::integer(0), true;
        }
        if (msg == "set_creator_player_num") return creator_ = args.empty() ? -1 : in.evalValue(args[0]).integerValue(), r = Value::integer(0), true;
        return QuietPanelObj::handleNative(in, msg, args, r);
    }
    void poll(double dtMs) override {
        QuietPanelObj::poll(dtMs);
        preview_.poll(dtMs);
        for (auto& p : slots_) p->poll(dtMs);
    }
    void draw() override {
        PanelObj* cc = ui.panel("charcreator_panel");
        auto* c = cc && cc->up ? dynamic_cast<RbCharObj*>(ui.interp().send(cc, "get_tour_char", {}).object) : nullptr;
        scene::Xfm at;
        const bool legacy = PanelShotCamera::legacy();
        const bool shown = showing && view && c && view->worldXfm(legacy ? "creator.trans" : "creator.pxy", at);
        if (shown) preview_.set(ui, previewLook(*c));
        // The slots' characters (not while the creator shows its own).
        struct Shown {
            RbCharPreview* p;
            scene::Xfm at;
            std::string environName;
        };
        std::vector<Shown> slotChars;
        auto& slots = ui.playerSlots();
        if (showing && view && !shown && !legacy && !slots.empty()) {
            const char* kind = slots.size() >= 4 ? "coop" : slots.size() == 2 ? "hth" : "solo";
            while (slots_.size() < slots.size()) slots_.push_back(std::make_unique<RbCharPreview>());
            for (size_t i = 0; i < slots.size(); ++i) {
                PlayerSlotObj* sl = slots[i].get();
                const int pn = sl ? sl->playerNum() : -1;
                if (pn < 0 || !sl->dispatch("show_char").truthy()) continue;
                const Value cfg = ui.interp().send("game", "get_player_config", {Value::integer(pn)});
                RbCharPreview::Look look;
                const bool hasLook = cfg.object && slotLook(ui, ui.interp().send(cfg.object, "get_char", {}).object, pn, look);
                scene::Xfm sat;
                if (!hasLook || !view->worldXfm(std::string(kind) + std::to_string(i) + ".pxy", sat)) continue;
                // C50: the selected shot's teleport of the slot's proxy, as
                // on the hub (BandCamShot band targets) [I: the lobby's
                // rocker stood further back and right of the original's].
                // GD09_SLOT_TELEPORT_LEGACY=1: the proxy's own place.
                static const bool slotTeleportLegacy = SDL_getenv("GD09_SLOT_TELEPORT_LEGACY") != nullptr;
                if (!slotTeleportLegacy) cam_.teleport(*view, std::string(kind) + std::to_string(i) + ".pxy", sat);
                if (SDL_getenv("GD09_SHOTLOG"))
                    SDL_Log("practice space %s: slot %s%zu.pxy player %d at %.1f %.1f %.1f", ui.currentScreen().c_str(), kind, i, pn, double(sat.pos[0]), double(sat.pos[1]), double(sat.pos[2]));
                if (slots_[i]->set(ui, look)) slotChars.push_back({slots_[i].get(), sat, proxyEnviron(*view, std::string(kind) + std::to_string(i) + ".pxy")});
            }
        } else if (static const bool bandSelLegacy = SDL_getenv("GD09_BANDSELCHAR_LEGACY") != nullptr;
                   !bandSelLegacy && ui.currentScreen().rfind("tour_band_sel", 0) == 0) {
            // A3-076: SELECT YOUR BAND shows the empty practice space, with
            // and without a saved band [M fa/orig/nC/t02_local, xref round5
            // tour 05]: no band is chosen yet, so no player's character is
            // placed [I: the reason]. GD09_BANDSELCHAR_LEGACY=1: shown.
        } else if (showing && view && !shown && !legacy && !hubLegacy()) {
            // A screen without player slots (the band hub, its profile and
            // roster screens): RB's CharSelectPanel poll (RB 0x828433C0) [C]
            // shows, for each of the mode's max_players slots (proxies
            // "<coop|hth|solo><i>.pxy" by max_players 4 / 2 / else, RB
            // 0x82842860 / 0x82843910), the character of the player in it
            // (gamecfg get_player_num_from_slot_num) unless the screen's
            // show_char <player> answers FALSE (unhandled: shown).
            const int n = std::clamp(gameCfgValue(ui, "max_players").integerValue(), 1, 4);
            const char* kind = n == 4 ? "coop" : n == 2 ? "hth" : "solo";
            while (slots_.size() < size_t(n)) slots_.push_back(std::make_unique<RbCharPreview>());
            ScreenObj* sc = ui.current();
            for (int i = 0; i < n; ++i) {
                const int pn = ui.interp().send("gamecfg", "get_player_num_from_slot_num", {Value::integer(i)}, false).integerValue();
                if (pn < 0 || pn > 3 || !ui.session().joined(pn)) continue;
                if (sc && sc->handler("show_char") && !ui.interp().send(sc, "show_char", {Value::integer(pn)}, false).truthy()) continue;
                const Value cfg = ui.interp().send("game", "get_player_config", {Value::integer(pn)});
                RbCharPreview::Look look;
                const bool hasLook = cfg.object && slotLook(ui, ui.interp().send(cfg.object, "get_char", {}).object, pn, look);
                scene::Xfm sat;
                const std::string pxy = std::string(kind) + std::to_string(i) + ".pxy";
                if (!hasLook || !view->worldXfm(pxy, sat)) continue;
                cam_.teleport(*view, pxy, sat);
                if (SDL_getenv("GD09_SHOTLOG"))
                    SDL_Log("practice space %s: %s%d.pxy player %d at %.1f %.1f %.1f", ui.currentScreen().c_str(), kind, i, pn, sat.pos[0], sat.pos[1], sat.pos[2]);
                if (slots_[size_t(i)]->set(ui, look)) slotChars.push_back({slots_[size_t(i)].get(), sat, proxyEnviron(*view, pxy)});
            }
        }
        // The CharLoadingPanel's loading<i>.lbl (tour_band_hub.milo): RB's
        // poll shows one only while the slot's character is still loading
        // (RB 0x828433C0: the player's character not there yet) [C]; the
        // port's characters load at once, so they stay hidden (the milo
        // shows them: four "Loading" over the practice space).
        // GD09_HUBCHARS_LEGACY=1: the milo's labels and no characters.
        if (showing && !hubLegacy())
            if (ScreenObj* sc = ui.current())
                for (PanelObj* p : sc->panels())
                    if (p->view && p->className() == "CharLoadingPanel") {
                        for (int i = 0; i < 4; ++i) p->view->setShowing("loading" + std::to_string(i) + ".lbl", false);
                        // RB2's matchmaking.milo: loading0..3.grp, each a
                        // spinner (loading_spinner, loading_spinner01..03) [C data] (C26).
                        for (int i = 0; i < 4; ++i) {
                            p->view->setShowing("loading" + std::to_string(i) + ".grp", false);
                            p->view->setShowing(i == 0 ? std::string("loading_spinner") : "loading_spinner0" + std::to_string(i), false);
                        }
                    }
        if (view) cam_.apply(*view, "creator.pxy", shown ? preview_.character() : nullptr);
        // C46 (GAP-043/059): the preview characters inside the panel's
        // PostProc (its depth of field, bloom and grade), drawn right after
        // the room (gfx::UiView::worldExtras); they were drawn after it, sharp
        // and ungraded over the blurred room. GD09_PREVIEW_POST_LEGACY=1: after.
        static const bool previewPostLegacy = SDL_getenv("GD09_PREVIEW_POST_LEGACY") != nullptr;
        auto drawChars = [&, shown, legacy] {
            if (shown) {
                const int n = preview_.draw(ui, *view, at, proxyEnviron(*view, legacy ? "creator.trans" : "creator.pxy"));
                static int logged = 0;
                if (SDL_getenv("GD09_SHOTLOG") && logged++ % 120 == 0)
                {
                    scene::Xfm t, c0;
                    const bool ht = view->worldXfm("creator.trans", t), hc = view->worldXfm("coop0.pxy", c0);
                    SDL_Log("practice space creator: %d meshes at %.1f %.1f %.1f (creator.trans %d %.1f %.1f %.1f, coop0 %d %.1f %.1f %.1f)", n, double(at.pos[0]),
                            double(at.pos[1]), double(at.pos[2]), ht, double(t.pos[0]), double(t.pos[1]), double(t.pos[2]), hc, double(c0.pos[0]), double(c0.pos[1]),
                            double(c0.pos[2]));
                }
            } else if (SDL_getenv("GD09_SHOTLOG") && c) {
                static int logged2 = 0;
                if (logged2++ % 120 == 0) SDL_Log("practice space creator not shown (showing %d view %d)", showing ? 1 : 0, view ? 1 : 0);
            }
            for (const Shown& sc : slotChars) {
                const int n = sc.p->draw(ui, *view, sc.at, sc.environName);
                static int logged3 = 0;
                if (SDL_getenv("GD09_SHOTLOG") && logged3++ % 120 == 0) SDL_Log("practice space slot char: %d meshes", n);
            }
        };
        if (view && !previewPostLegacy) view->worldExtras = drawChars;
        QuietPanelObj::draw();
        if (view) view->worldExtras = nullptr;
        if (previewPostLegacy) drawChars();
    }

private:
    std::string camBase_;
    int camIndex_ = 0;
    static bool hubLegacy() {
        static const bool l = SDL_getenv("GD09_HUBCHARS_LEGACY") != nullptr;
        return l;
    }
    RbCharPreview preview_;
    std::vector<std::unique_ptr<RbCharPreview>> slots_;
    PanelShotCamera cam_;
    int creator_ = -1;
};

// Rock Band's tutorial main panels (GuitarTutorialPanel, DrumTutorialPanel,
// VocalsTutorialPanel; tutorial/*.dta) [C data: the messages; I: the
// natives]: the voice-over plays tutorial/streams/<vo>.mogg through the
// host's voice stream (tutorial_vo.dta's aliases), is_vo_playing follows
// it; the tutorial player is player0; the lesson's ambience, controller
// locks, fades, metronome and autoplayed endings are not done (quiet).
class RbTutorialPanelObj : public PanelObj {
public:
    RbTutorialPanelObj(UiManager& u, const std::string& name, const std::string& cls) : PanelObj(u, name, cls) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (SDL_getenv("GD09_TUTLOG")) SDL_Log("tutorial: %s %s", name().c_str(), msg.c_str());
        if (msg == "play_vo" && !args.empty()) {
            std::string vo = in.evalValue(args[0]).str();
            if (aliases_.empty()) {
                try {
                    ScriptLoader loader(ui.data());
                    const DataNode& t = in.keep(loader.load("tutorial/tutorial_vo.dta"));
                    for (const DataNode& e : t.children)
                        if (e.isList() && e.children.size() >= 2 && e.children[0].isText() && e.children[1].isText()) aliases_[e.children[0].s] = e.children[1].s;
                } catch (const std::exception& e) {
                    ui.logOnce(std::string("tutorial: tutorial_vo.dta: ") + e.what());
                }
                aliases_[""] = "";
            }
            if (auto it = aliases_.find(vo); it != aliases_.end() && !it->second.empty()) vo = it->second;
            const bool ok = ui.host().playVoice("tutorial/streams/" + vo + ".mogg", 0.0f);
            if (!ok) ui.logOnce("tutorial: no voice-over " + vo);
            static const bool log = SDL_getenv("GD09_TUTLOG") != nullptr;
            if (log) SDL_Log("tutorial: voice-over %s%s", vo.c_str(), ok ? "" : " (missing)");
            return true;
        }
        if (msg == "is_vo_playing") return r = Value::integer(ui.host().voicePlaying() ? 1 : 0), true;
        if (msg == "reset_vo") return ui.host().stopVoice(), true;
        if (msg == "pause_vo" || msg == "unpause_vo") return ui.host().pauseVoice(msg == "pause_vo"), true;
        // A3-012: the tutorial player's number (tutorial_base.dta compares it
        // with $player_num for Start, tutorial_state.dta passes it to
        // joypad_get_players_padnum); as the player object Start never paused
        // the lesson. GD09_TUTPANELS_LEGACY=1: the object.
        if (msg == "get_tutorial_player") {
            if (!legacy()) return r = Value::integer(player_), true;
            ScriptObject* p = in.findObject("player" + std::to_string(player_));
            return r = p ? Value::obj(p) : Value::integer(0), true;
        }
        if (!legacy()) {
            // rules2 1.3: the player's input on / off.
            if (msg == "enable_controller" || msg == "disable_controller")
                return ui.host().setPlayerSwitch(player_, "controller", msg == "enable_controller"), true;
            // start_ambient_loop plays tutorial_amb.cue; stop / pause stop it.
            if (msg == "start_ambient_loop") return ui.host().stopSfx("tutorial_amb.cue"), ui.host().playSfx("tutorial_amb.cue"), true;
            if (msg == "stop_ambient_loop") return ui.host().stopSfx("tutorial_amb.cue"), true;
            // fade_song_out sec: to -30 dB over sec; fade_song_in [sec]: back to 0 dB.
            if (msg == "fade_song_out")
                return ui.host().setMusicVolume(-30.0f, args.empty() ? 0.0f : float(in.evalValue(args[0]).number()) * 1000.0f), true;
            if (msg == "fade_song_in")
                return ui.host().setMusicVolume(0.0f, args.empty() ? 0.0f : float(in.evalValue(args[0]).number()) * 1000.0f), true;
            if (msg == "set_song_volume") return ui.host().setMusicVolume(args.empty() ? 0.0f : float(in.evalValue(args[0]).number()), 0.0f), true;
            // start_autoplay_bre period flag: each of the 5 lanes is struck at
            // now + uniform(0, period), then again; stop_autoplay_bre ends it.
            if (msg == "start_autoplay_bre") {
                brePeriod_ = args.empty() ? 0.2 : in.evalValue(args[0]).number();
                breSound_ = args.size() > 1 && in.evalValue(args[1]).truthy();
                breOn_ = true, breHits_ = 5;
                const double now = ui.host().gameTimeMs() * 0.001;
                for (double& t : breNext_) t = now + brePeriod_ * double(std::rand()) / double(RAND_MAX);
                return true;
            }
            if (msg == "stop_autoplay_bre") return breOn_ = false, true;
            if (msg == "get_bre_hits") return r = Value::integer(breHits_), true;
        }
        if (msg == "set_tutorial_player") return player_ = args.empty() ? 0 : std::clamp(in.evalValue(args[0]).integerValue(), 0, 3), true;
        // The guitar lesson's tuning (frets.dta): every fret pressed once
        // ends it [I: RB's tuning rules not read; the frets held come from the host].
        if (msg == "start_tuning_mode") return tuning_ = true, tuned_ = 0, true;
        if (msg == "end_tuning_mode") return tuning_ = false, true;
        if (msg == "is_tuning") {
            if (tuning_) {
                tuned_ |= ui.host().playerFrets(player_);
                if ((tuned_ & 0x1F) == 0x1F) tuning_ = false;
            }
            return r = Value::integer(tuning_ ? 1 : 0), true;
        }
        if (msg == "all_frets_off") return true;
        static const std::set<std::string> kQuiet = {
            "add_names", "start_ambient_loop", "stop_ambient_loop", "pause_ambient_loop", "start_autoplay_bre", "stop_autoplay_bre",
            "mute_all_tracks", "disable_controller", "enable_controller", "reset_controller", "set_sfx_volume", "set_paused", "pause",
            "unpause", "hide_all_ui", "fade_song_in", "fade_song_out", "fade_top_in", "fade_top_out", "set_top_visible",
            "set_top_invisible", "set_metronome", "set_inc_dec", "end_hopo_train", "is_hopo_training",
            "beat_callback"};
        if (kQuiet.count(msg)) return ui.logOnce("STUB-quiet " + className() + " " + msg), true;
        return PanelObj::handleNative(in, msg, args, r);
    }

    void enter() override {
        PanelObj::enter();
        if (!legacy()) source() = this;
    }
    void exit() override {
        if (source() == this) source() = nullptr;
        breOn_ = false;
        if (!legacy()) ui.host().setPlayerSwitch(player_, "controller", true), ui.host().stopSfx("tutorial_amb.cue");
        PanelObj::exit();
    }
    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        if (!breOn_ || paused) return;
        const double now = ui.host().gameTimeMs() * 0.001;
        for (int lane = 0; lane < 5; ++lane)
            if (now >= breNext_[size_t(lane)]) {
                ui.host().tutorialBreStrike(player_, lane, breSound_);
                ++breHits_;
                breNext_[size_t(lane)] = now + brePeriod_ * double(std::rand()) / double(RAND_MAX);
            }
    }
    // rules2 1.1: the three tutorial panels draw named groups of this
    // panel's directory; the panel itself draws the rest of it.
    void draw() override {
        if (view && !legacy()) view->setDrawExclude(groupNames());
        PanelObj::draw();
    }
    static std::set<std::string> groupNames() {
        return {"background.grp", "tv_screen_specific.grp", "tv_screen.grp", "tv_screen_generic.grp", "tv_ui_overlay_specific.grp",
                "tv_ui_overlay.grp", "tv_ui_overlay_generic.grp", "tv_overlay.grp"};
    }
    static PanelObj*& source() {
        static PanelObj* s = nullptr;
        return s;
    }
    static bool legacy() {
        static const bool l = SDL_getenv("GD09_TUTPANELS_LEGACY") != nullptr;
        return l;
    }

private:
    int player_ = 0;
    bool tuning_ = false;
    unsigned tuned_ = 0;
    std::map<std::string, std::string> aliases_;
    bool breOn_ = false, breSound_ = false;
    double brePeriod_ = 0.2;
    int breHits_ = 5;
    std::array<double, 5> breNext_{};
};

// A3-012 (rules2 1.1): TutorialBackgroundPanel, TutorialTVScreenPanel and
// TutorialTVOverlayPanel hold no scene of their own: each draws, in order,
// the named groups it finds in the entered main tutorial panel's directory
// (a missing one skipped). GD09_TUTPANELS_LEGACY=1: plain (empty) panels.
class RbTutorialSourcePanelObj : public PanelObj {
public:
    RbTutorialSourcePanelObj(UiManager& u, const std::string& name, const std::string& cls) : PanelObj(u, name, cls) {
        if (cls == "TutorialBackgroundPanel") groups_ = {"background.grp"};
        else if (cls == "TutorialTVScreenPanel") groups_ = {"tv_screen_specific.grp", "tv_screen.grp", "tv_screen_generic.grp"};
        else groups_ = {"tv_ui_overlay_specific.grp", "tv_ui_overlay.grp", "tv_ui_overlay_generic.grp", "tv_overlay.grp"};
        // Development aid: GD09_TUTDRAW=a,b draws those objects in the background panel instead.
        if (const char* e = SDL_getenv("GD09_TUTDRAW"); e && cls == "TutorialBackgroundPanel") {
            groups_.clear();
            std::string l = e;
            for (size_t p = 0; p <= l.size();) {
                const size_t q = std::min(l.find(',', p), l.size());
                if (q > p) groups_.push_back(l.substr(p, q - p));
                p = q + 1;
            }
        }
    }
    void draw() override {
        PanelObj* src = RbTutorialPanelObj::source();
        if (!showing || !src || !src->view || !src->showing) return;
        src->view->setDrawOnly(groups_);
        ui.drawView(*src->view);
        src->view->setDrawOnly({});
    }

private:
    std::vector<std::string> groups_;
};

}  // namespace

// The band create panel's random_band_name (tour_band.dta) [I: RB's list of names is not read].
class BandCreatePanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "random_band_name") {
            if (const std::string n = rb2OfferedName(ui, "band_names", ""); !n.empty()) return r = Value::string(n), true;
            static const char* const kNames[] = {"The Glitches", "Port Authority", "The Pixel Pushers", "Dream Machine", "The Offscreens"};
            return r = Value::string(kNames[std::rand() % 5]), true;
        }
        // C26: RB2's {tour_band_create_panel get_band_data} (tour.dta's band name check): the tour's band [I].
        if (msg == "get_band_data") {
            const Value b = in.send("tour", "band", {}, false);
            return r = b.object ? b : Value::integer(0), true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
};

// The outfit catalog (char/outfitloader.dta, the boot tree's (outfit_loader
// (types (<gender> (category (<cat> (outfits (<name> (cost n) (genre g)
// ...))))))) [C data]: what the shop sells and the creator offers.
const DataNode* outfitCategory(UiManager& ui, const std::string& gender, const std::string& cat) {
    // char/char_objects.dta #includes it (outfitloader.dta) [C data].
    static DataNode objects;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        try {
            ScriptLoader loader(ui.data());
            objects = loader.load("char/char_objects.dta");
        } catch (const std::exception& e) {
            SDL_Log("rb meta: char_objects.dta: %s", e.what());
        }
    }
    const DataNode* boot = &objects;
    std::function<const DataNode*(const DataNode&)> findTypes = [&](const DataNode& n) -> const DataNode* {
        for (const DataNode& c : n.children)
            if (c.isList() && !c.children.empty()) {
                if (c.children[0].isText() && c.children[0].s == "types" && c.find(gender)) return &c;
                if (const DataNode* f = findTypes(c)) return f;
            }
        return nullptr;
    };
    const DataNode* types = boot ? findTypes(*boot) : nullptr;
    const DataNode* g = types ? types->find(gender) : nullptr;
    const DataNode* cats = g ? g->find("category") : nullptr;
    return cats ? cats->find(cat) : nullptr;
}

// The shopped character: Rock Band 2's shop is the shopping user's
// ({input_mgr get_user} get_char: shop.dta shop_money_panel refresh) [C data];
// RB1's the player config of shop_char_panel's char_player_num.
RbCharObj* shopChar(Interp& in) {
    if (gMeta && gMeta->data.rb2) {
        const Value u = in.send("input_mgr", "get_user", {}, false);
        if (u.object)
            if (auto* c = dynamic_cast<RbCharObj*>(in.send(u.object, "get_char", {}, false).object)) return c;
    }
    const int pn = in.send("shop_char_panel", "get", {Value::symbol("char_player_num")}).integerValue();
    const Value cfg = in.send("game", "get_player_config", {Value::integer(std::max(0, pn))});
    return cfg.object ? dynamic_cast<RbCharObj*>(in.send(cfg.object, "get_char", {}).object) : nullptr;
}

// A category's outfits as a list (focus_provider): cost / token per outfit.
class OutfitList : public RbList {
public:
    using RbList::RbList;
    const DataNode* cat = nullptr;
    // rules2 3.2 (measured, drum shop): the item list wraps (Up from Hobo
    // Crate Kit $13 to Baroque Stage Kit $19,798). GD09_SHOPWRAP_LEGACY=1: clamped.
    bool wrapsNav() const override { return !SDL_getenv("GD09_SHOPWRAP_LEGACY"); }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "cost") return r = Value::integer(cost(sArg(args, 0))), true;
        if (msg == "token") return r = Value::symbol(token(sArg(args, 0))), true;  // the outfit's own name token [C data: locale]
        if (msg == "is_closet_category") return r = Value::integer(0), true;
        return RbList::handleNative(in, msg, args, r);
    }
    // The piece's name token: its (ui_name <token>), else its own name
    // (outfitloader.dta (none (cost 5) (ui_name bald))) [C data].
    std::string token(const std::string& o) const {
        const DataNode* outs = cat ? cat->find("outfits") : nullptr;
        const DataNode* e = outs ? outs->find(o) : nullptr;
        if (const DataNode* g = group(o)) e = g;
        const DataNode* u = e ? e->find("ui_name") : nullptr;
        return u ? text(u) : o;
    }
    int cost(const std::string& o) const {
        if (const DataNode* g = group(o)) return num(g->find("cost"));
        const DataNode* outs = cat ? cat->find("outfits") : nullptr;
        const DataNode* e = outs ? outs->find(o) : nullptr;
        return num(e ? e->find("cost") : nullptr);
    }
    // An instrument category's (groups (<model> (cost n) (default_outfit
    // <finish>)) ...) (char/instruments.dta) [C data]: the shop lists and
    // sells the models (OutfitProvider RB 0x82859E08: each group, its
    // cost; a group without a cost only when owned) [C].
    const DataNode* groups() const { return cat ? cat->find("groups") : nullptr; }
    static std::string key(const DataNode& n) {
        if (n.children.empty()) return {};
        const DataNode& k = n.children[0];
        return k.isText() ? k.s : k.type == DataNode::Type::Int ? std::to_string(k.i) : std::string();
    }
    const DataNode* group(const std::string& g) const {
        const DataNode* gs = groups();
        for (size_t i = 1; gs && i < gs->children.size(); ++i)
            if (gs->children[i].isList() && key(gs->children[i]) == g) return &gs->children[i];
        return nullptr;
    }
    // What a chosen symbol puts on the character: the finish chosen in
    // group_select_panel (a model's, or a piece with finishes: the mic's
    // mic1_silver, has_group_selection RB 0x823E0700), else a model's
    // default finish.
    std::string wear(const std::string& o) const {
        if (auto it = gChosenFinish.find(o); it != gChosenFinish.end()) return it->second;
        const DataNode* g = group(o);
        return g && g->find("default_outfit") ? text(g->find("default_outfit")) : o;
    }
};

// OutfitPanel (ui/shop.dta, charcreator.dta): the shop's and the creator's
// outfit lists. A focused <category>.lst lists the category's outfits for
// the character's gender (the store's genre, or the character's own in
// the closet); store_outfit wears the focused one, buying it first when it
// is not owned [I: RB's purchase point; the price is the catalog's].
class OutfitPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    std::map<std::string, OutfitList*> lists;
    RbCharObj* tourChar() {
        if (!gMeta) return nullptr;
        const Value oc = getProp(ui.interp(), "outfit_char");
        const std::string who = oc.type == Value::Type::Object && oc.object ? oc.object->name() : oc.str();
        if (who == "charcreator_panel") return dynamic_cast<RbCharObj*>(ui.interp().send("charcreator_panel", "get_tour_char", {}).object);
        return shopChar(ui.interp());
    }
    std::string base(const std::string& n) const {
        const size_t d = n.rfind('.');
        return d == std::string::npos ? n : n.substr(0, d);
    }
    // The catalog's categories (hair, torso ...); the creator's skin.lst
    // and the sliders are the script's own (charcreator.dta set_colors).
    bool isOutfitCategory(const std::string& cat) {
        RbCharObj* c = tourChar();
        return outfitCategory(ui, c ? c->d.gender : "male", cat) != nullptr;
    }
    OutfitList* listFor(const std::string& cat) {
        RbCharObj* c = tourChar();
        const std::string gender = c ? c->d.gender : "male";
        auto& l = lists[cat];
        if (!l) {
            l = gMeta->own(std::make_unique<OutfitList>(name() + "_" + cat + "_provider"));
        }
        l->cat = outfitCategory(ui, gender, cat);
        const Value g = getProp(ui.interp(), "genre");
        const std::string genre = g.isText() ? g.str() : std::string();
        const bool closet = getProp(ui.interp(), "closet").truthy();
        const Value oc = getProp(ui.interp(), "outfit_char");
        const bool creator = (oc.type == Value::Type::Object && oc.object ? oc.object->name() : oc.str()) == "charcreator_panel";
        OutfitList* raw = l;
        // RB2's MY CLOSET: the pieces owned and the one worn (the original's
        // closet opens on the worn top, "Stella Singlet", no price; the
        // instruments' card on the owned guitar) [I: fa/orig/nC d72..d83].
        // GD09_CLOSET_LEGACY=1: every free piece too, no worn model.
        static const bool closetLegacy = SDL_getenv("GD09_CLOSET_LEGACY") != nullptr;
        const bool rb2Closet = closet && gMeta && gMeta->data.rb2 && !closetLegacy;
        const std::string worn = c && c->d.outfit.count(cat) ? c->d.outfit.at(cat) : std::string();
        UiManager* uip = &ui;
        l->build = [raw, genre, closet, creator, c, rb2Closet, worn, cat, uip] {
            std::vector<std::string> v;
            static const bool sort2Legacy = SDL_getenv("GD09_SHOPSORT2_LEGACY") != nullptr;
            if (const DataNode* gs = raw->groups()) {
                for (size_t i = 1; i < gs->children.size(); ++i) {
                    if (!gs->children[i].isList()) continue;
                    const std::string g = OutfitList::key(gs->children[i]);
                    const bool owned = (c && c->d.owned.count(g)) || (rb2Closet && (worn == g || worn.rfind(g + "_", 0) == 0));
                    if (g.empty() || (closet && !owned) || (num(gs->children[i].find("cost")) == 0 && !owned)) continue;
                    v.push_back(g);
                }
                // Audit 3 batch 4 (rules2 3.2): the instrument groups by cost
                // then name too (drum shop: Hobo Crate Kit $13 .. Baroque Stage Kit $19,798).
                if (!sort2Legacy && gMeta && gMeta->data.rb2) {
                    std::map<std::string, std::string> names;
                    for (const std::string& o : v) {
                        std::string t = uip->localize(raw->token(o));
                        for (char& ch : t) ch = char(std::tolower(static_cast<unsigned char>(ch)));
                        names[o] = t;
                    }
                    std::stable_sort(v.begin(), v.end(), [&](const std::string& a, const std::string& b) {
                        const int ca = raw->cost(a), cb = raw->cost(b);
                        return ca != cb ? ca < cb : names[a] < names[b];
                    });
                }
                return v;
            }
            // OutfitProvider's outfits (RB 0x82859E08) [C]: no (exclude TRUE)
            // piece; none only with the category's allow_none (default
            // TRUE); in the creator not a (creator FALSE) piece; the genre's;
            // with (filter <category>) only the pieces named after the
            // character's piece of that category (eyes of its head) [C];
            // the closet's owned ones [I: the port's rule for the free ones].
            const DataNode* outs = raw->cat ? raw->cat->find("outfits") : nullptr;
            const bool allowNone = flag(raw->cat ? raw->cat->find("allow_none") : nullptr, true);
            std::string prefix;
            if (const DataNode* f = raw->cat ? raw->cat->find("filter") : nullptr; f && c)
                if (auto it = c->d.outfit.find(text(f)); it != c->d.outfit.end()) prefix = it->second;
            // C47 development aid: GD09_OUTFITLOG=1 names the filter.
            if (SDL_getenv("GD09_OUTFITLOG")) {
                const DataNode* f = raw->cat ? raw->cat->find("filter") : nullptr;
                std::string have;
                if (c)
                    for (const auto& [k, v] : c->d.outfit) have += " " + k + "=" + v;
                SDL_Log("outfit list: filter %s prefix '%s' (character:%s)", f ? text(f).c_str() : "-", prefix.c_str(), have.c_str());
            }
            for (const auto& [o, n] : entries(outs)) {
                const bool none = o == "none";
                if (flag(n->find("exclude"), false) || (none && !allowNone)) continue;
                if (creator && !flag(n->find("creator"), true)) continue;
                const std::string og = text(n->find("genre"));
                if (!genre.empty() && og != genre) continue;
                // C47: the piece's whole name then "_" (head_1's facial hair is
                // head_1_*, not head_10_* .. head_14_*: 212 listed on head_1,
                // other heads' beards worn on it). GD09_FILTER_LEGACY=1: a bare prefix.
                static const bool filterLegacy = SDL_getenv("GD09_FILTER_LEGACY") != nullptr;
                if (!none && !prefix.empty() && o.rfind(filterLegacy ? prefix : prefix + "_", 0) != 0) continue;
                // Audit 3 batch 4 (rules2 3.2): (shop_category X) must be the
                // panel's category (facehair's bandanas are the BANDANAS
                // list's) [C data]. GD09_SHOPSORT2_LEGACY=1: not checked.
                if (!sort2Legacy)
                    if (const DataNode* sc = n->find("shop_category"); sc && text(sc) != cat) continue;
                if (rb2Closet && !(c && c->d.owned.count(o)) && o != worn) continue;
                if (!rb2Closet && closet && c && !c->d.owned.count(o) && num(n->find("cost")) > 0) continue;
                // RB2's store: a piece without a price (hair's parkinglot_aviatorcap,
                // torso's naked) is not sold, as the instrument models without a
                // cost [I: as the groups' rule above; whether such pieces are
                // unlock rewards listed once won: needs research].
                // A3-103: not the make-up's (eyes / lips: (filter heads), no prices
                // at all; the original's MAKE-UP > EYES opens on "[none]" then the
                // head's eye make-ups) [C data; I: the original's frames].
                // Audit 3 batch 4 (rules2 3.2): every entry is listed whatever
                // its price (no cost rule for outfits) [C]; GD09_SHOPSORT2_LEGACY=1: as batch 1.
                if (sort2Legacy && gMeta && gMeta->data.rb2 && !creator && !closet && num(n->find("cost")) == 0 && !(c && c->d.owned.count(o)) &&
                    !(raw->cat && raw->cat->find("filter")) && !SDL_getenv("GD09_SHOPSORT_LEGACY"))
                    continue;
                v.push_back(o);
            }
            // RB2's store lists a category by price, cheapest first (the
            // original's PUNK PIECES tops: $39, $79, $99 ...; the catalog is
            // alphabetical) [I: the reference frames; the order of equal
            // prices is the catalog's: needs research].
            // GD09_SHOPSORT_LEGACY=1: the catalog's order.
            static const bool sortLegacy = SDL_getenv("GD09_SHOPSORT_LEGACY") != nullptr;
            // Audit 3 batch 4 (rules2 3.2 / 6): unless the category has (sort
            // FALSE) (heads), cost ascending then the shown name (ui_name, else
            // the outfit token, localized), case-insensitive; in the shop, the
            // creator and the closet alike.
            if (gMeta && gMeta->data.rb2 && !sortLegacy && !sort2Legacy && flag(raw->cat ? raw->cat->find("sort") : nullptr, true)) {
                auto shown = [&](const std::string& o) {
                    std::string t = uip->localize(raw->token(o));
                    for (char& ch : t) ch = char(std::tolower(static_cast<unsigned char>(ch)));
                    return t;
                };
                std::map<std::string, std::string> names;
                for (const std::string& o : v) names[o] = shown(o);
                std::stable_sort(v.begin(), v.end(), [&](const std::string& a, const std::string& b) {
                    const int ca = raw->cost(a), cb = raw->cost(b);
                    return ca != cb ? ca < cb : names[a] < names[b];
                });
            } else if (gMeta && gMeta->data.rb2 && !creator && !closet && !sortLegacy)
                std::stable_sort(v.begin(), v.end(), [raw](const std::string& a, const std::string& b) { return raw->cost(a) < raw->cost(b); });
            return v;
        };
        // Audit 3 batch 4 (A3-082 / A3-108, rules2 6): a row reads the
        // piece's localized ui_name, else its name token (male_head_13
        // "Hero", none_facehair "Clean Shave"). GD09_CREATORNAMES_LEGACY=1: the id.
        if (gMeta && gMeta->data.rb2 && !SDL_getenv("GD09_CREATORNAMES_LEGACY"))
            l->label = [raw, uip](const std::string& o) {
                const std::string t = uip->localize(raw->token(o));
                return t.empty() ? o : t;
            };
        l->refresh();
        return l;
    }
    // Audit 3 batch 4 (A3-082 / A3-108): the creator's rows show their value
    // at all times: each outfit list of the milo gets its provider on entry,
    // on the piece worn. GD09_CREATORNAMES_LEGACY=1: only once edited.
    void enter() override {
        PanelObj::enter();
        const Value oc = getProp(ui.interp(), "outfit_char");
        const bool creator = (oc.type == Value::Type::Object && oc.object ? oc.object->name() : oc.str()) == "charcreator_panel";
        RbCharObj* c = tourChar();
        if (!creator || !c || !view || !gMeta || !gMeta->data.rb2 || SDL_getenv("GD09_CREATORNAMES_LEGACY")) return;
        for (const auto& [cat, worn] : c->d.outfit) {
            if (!view->find(cat + ".lst") || !isOutfitCategory(cat)) continue;
            ComponentObj* comp = component(cat + ".lst");
            if (!comp) continue;
            OutfitList* ol = listFor(cat);
            ui.interp().send(comp, "set_provider", {Value::obj(ol)}, false);
            int at = 0;
            for (int k = 0; k < ol->numData(); ++k)
                if (ol->symbol(k) == worn || worn.rfind(ol->symbol(k) + "_", 0) == 0) at = k;
            ui.interp().send(comp, "set_selected", {Value::integer(at)}, false);
        }
    }
    // Rock Band 2's OutfitPanel update (outfit.dta SHOP_OUTFIT_HANDLERS:
    // TRANSITION_COMPLETE_MSG, SCROLL_MSG, change_char_config) [C data: the
    // calls; I: what it does, from the original's frames (fa/orig/nC s03..s12)]:
    // on a category button the category menu (TORSO / LEGS / FEET, helpbar
    // SELECT CATEGORY) without the item card (outfit.grp); on a category's
    // list the card instead of the buttons: the item's name (outfit.lbl),
    // its price (outfit_cost.lbl, "$39") or "Purchased" (outfit_bought.lbl)
    // when owned, its description (outfit_desc.lbl, <item>_desc), all three
    // red with shop_cant_afford_text when the rocker cannot pay; helpbar
    // BACK / CHANGE CAMERA ANGLE / PURCHASE (owned: CHOOSE COLOR, ADD ART
    // when the piece takes art); the rocker wears the focused item.
    // GD09_SHOPCARD_LEGACY=1: unhandled (the card over the menu).
    void rb2Update() {
        if (!view || !view->milo()) return;
        Interp& in = ui.interp();
        // Audit 3 batch 4 (A3-085): the creator's panels keep their labels
        // while a row is edited (label white, value yellow): the shop card
        // is the shop's and the closet's only. GD09_CREATORCARD_LEGACY=1: as batch 1.
        {
            const Value oc0 = getProp(in, "outfit_char");
            if ((oc0.type == Value::Type::Object && oc0.object ? oc0.object->name() : oc0.str()) == "charcreator_panel" && !SDL_getenv("GD09_CREATORCARD_LEGACY")) return;
        }
        RbCharObj* c = tourChar();
        const bool closet = getProp(in, "closet").truthy();
        const Value oc = getProp(in, "outfit_char");
        const bool shop = (oc.type == Value::Type::Object && oc.object ? oc.object->name() : oc.str()) == "shop_char_panel";
        const std::string cat = base(focus);
        const bool onList = focus.size() > 4 && focus.compare(focus.size() - 4, 4, ".lst") == 0 && isOutfitCategory(cat);
        // Every button goes while the card shows (HAIR SALON's EYEBROWS has
        // no list of its own); back on the menu the ones hidden come back.
        bool anyList = false;
        for (const auto& o : view->milo()->root().objects) {
            const std::string& n = o->name;
            if (n.size() <= 4 || n.compare(n.size() - 4, 4, ".btn") != 0) continue;
            if (view->find(base(n) + ".lst")) anyList = true;
            if (onList && view->showing(o.get())) view->setShowing(n, false), hiddenBtns_.insert(n);
            else if (!onList && hiddenBtns_.erase(n)) view->setShowing(n, true);
        }
        if (view->find("outfit.grp")) view->setShowing("outfit.grp", onList);
        auto item = [](const char* a, const char* b) { return Value::list({Value::symbol(a), Value::symbol(b)}); };
        std::vector<Value> hb{item("cancel", "helpbar_back")};
        if (!onList) {
            hb.push_back(item("confirm", anyList ? "shop_hb_category" : "helpbar_select"));
            in.send("helpbar", "set_config", {Value::list(std::move(hb))}, false);
            return;
        }
        OutfitList* l = listFor(cat);
        ComponentObj* comp = component(focus);
        if (comp && comp->provider != l) in.send(comp, "set_provider", {Value::obj(l)});
        const std::string o = l->symbol(comp ? comp->selected : 0);
        const int cost = l->cost(o);
        if (SDL_getenv("GD09_UILOG")) SDL_Log("shop card %s: %d/%d %s $%d", focus.c_str(), comp ? comp->selected : -1, l->numData(), o.c_str(), cost);
        const bool has = c && in.send(c, "has_outfit", {Value::symbol(cat), Value::symbol(o)}, false).truthy();
        const bool poor = !has && c && cost > c->d.money;
        const std::string name = o.empty() ? std::string() : ui.localize(l->token(o));
        std::string desc = o.empty() ? std::string() : ui.localize(o + "_desc");
        if (desc == o + "_desc") desc.clear();
        view->setText("outfit.lbl", name);
        view->setText("outfit_desc.lbl", poor ? ui.localize("shop_cant_afford_text") : desc);
        std::string digits = std::to_string(cost), money = "$";
        for (size_t k = 0; k < digits.size(); ++k) money += std::string(k && (digits.size() - k) % 3 == 0 ? "," : "") + digits[k];
        view->setText("outfit_cost.lbl", money);
        // Audit 3 batch 4 (rules2 3.3): the price only when not owned and the
        // item has a cost (free items: no price line); "Purchased" only when
        // owned and it has a cost. GD09_SHOPCARD2_LEGACY=1: as batch 1.
        static const bool card2Legacy = SDL_getenv("GD09_SHOPCARD2_LEGACY") != nullptr;
        view->setShowing("outfit_cost.lbl", !has && !closet && !o.empty() && (card2Legacy || cost > 0));
        view->setShowing("outfit_bought.lbl", has && !closet && (card2Legacy || cost > 0));
        // The red, measured in the original (fa/orig/nC/s10.jpg at 1280x720,
        // the brightest red pixel): the name 177/0/8, the price 174/3/12, the
        // description 213/0/0; 0.78 drew 255/13/1 (the labels' own colour
        // brightens it), 0.5 / 0.62 drew 216 / 208 / 233; set to those
        // ratios [I: measured, f1/sbs A3-069].
        for (const char* lbl : {"outfit.lbl", "outfit_cost.lbl", "outfit_desc.lbl"}) {
            const float red = std::string(lbl) == "outfit_desc.lbl" ? 0.57f : std::string(lbl) == "outfit_cost.lbl" ? 0.42f : 0.41f;
            if (poor) view->setLabelColor(lbl, red, 0.0f, 0.0f);
            else view->clearLabelColor(lbl);
        }
        // rules2 3.3 helpbar: CHANGE CAMERA ANGLE when the category has more
        // than one camera; ADD ART when owned and the item takes art; then a
        // finish choice -> CHOOSE FINISH, not owned -> PURCHASE, owned with a
        // colour configuration -> CHOOSE COLOR, else SELECT.
        if (shop && !o.empty()) gShopTryOn[cat] = l->wear(o);  // find_outfit_config reads the focused piece
        PanelObj* camPanel = shop ? ui.panel("shop_char_panel") : nullptr;
        if (shop && (card2Legacy || !camPanel || in.send(camPanel, "has_multiple_cameras", {}, false).truthy())) hb.push_back(item("view_modify", "shop_hb_change_camera"));
        if (has && in.send(this, "find_patch_renderer", {}, false).str() != "") hb.push_back(item("option", "shop_hb_patch"));
        const bool group = c && in.send(c, "has_group_selection", {Value::symbol(cat), Value::symbol(o)}, false).truthy();
        if (card2Legacy) {
            if (!has && !closet) hb.push_back(item("confirm", "shop_hb_purchase"));
            else if (group) hb.push_back(item("confirm", "shop_hb_choosegroup"));
            else hb.push_back(item("confirm", "shop_hb_choosecolor"));
        } else if (group) {
            hb.push_back(item("confirm", "shop_hb_choosegroup"));
        } else if (!has && !closet) {  // free make-up too (measured: r61 p7 "PURCHASE")
            hb.push_back(item("confirm", "shop_hb_purchase"));
        } else {
            const std::string conf = in.send(this, "find_outfit_config", {}, false).str();
            hb.push_back(item("confirm", !conf.empty() && conf != "0" ? "shop_hb_choosecolor" : "helpbar_select"));
        }
        in.send("helpbar", "set_config", {Value::list(std::move(hb))}, false);
        // The try-on, and the category's camera ((cam <shot>), else the
        // category's own <category>.shot in store.milo) [C data: the shots].
        if (shop && !o.empty()) gShopTryOn[cat] = l->wear(o);
        if (shop) {
            std::string cam = l->cat && l->cat->find("cam") ? text(l->cat->find("cam")) : cat;
            if (PanelObj* cp = ui.panel("shop_char_panel"); cp && cp->view && cp->view->find(cam + ".shot") && cam != lastCam_) {
                lastCam_ = cam;
                in.send(cp, "select_cam", {Value::string(cam)}, false);
            }
        }
    }
    void exit() override {
        PanelObj::exit();
        gShopTryOn.clear();
        gShopTryOnColors.clear();
        lastCam_.clear();
    }
    // The piece the focused row puts on (the model's chosen finish).
    std::string focusPiece() {
        if (focus.rfind(".lst") == std::string::npos || !isOutfitCategory(base(focus))) return {};
        const std::string cat = base(focus);
        if (auto it = gShopTryOn.find(cat); it != gShopTryOn.end()) return it->second;
        OutfitList* l = listFor(cat);
        ComponentObj* c = component(focus);
        const std::string o = l ? l->symbol(c ? c->selected : 0) : std::string();
        return o.empty() ? o : l->wear(o);
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (gMeta) gMeta->ensure();
        r = Value::integer(0);
        static const bool cardLegacy = SDL_getenv("GD09_SHOPCARD_LEGACY") != nullptr;
        if (msg == "update" && gMeta && gMeta->data.rb2 && !cardLegacy) return rb2Update(), true;
        if (msg == "focus_category") {
            const std::string b = base(focus);
            return r = Value::symbol(focus.size() > 4 && (focus.rfind(".lst") == focus.size() - 4 || focus.rfind(".btn") == focus.size() - 4) &&
                                             b != "weight" && b != "height" && b != "skin" && b != "accessories"
                                         ? b
                                         : std::string()),
                   true;
        }
        if (msg == "focus_outfit") {
            if (focus.rfind(".lst") == std::string::npos || !isOutfitCategory(base(focus))) return r = Value::symbol(""), true;
            OutfitList* l = listFor(base(focus));
            ComponentObj* c = component(focus);
            if (c && c->provider != l) in.send(c, "set_provider", {Value::obj(l)});
            return r = Value::symbol(l->symbol(c ? c->selected : 0)), true;
        }
        if (msg == "focus_provider") return r = Value::obj(listFor(base(focus))), true;
        if (msg == "focus_piece") return r = Value::symbol(focusPiece()), true;  // A3-070 (color_select_panel)
        if (msg == "tour_char") return r = Value::obj(tourChar()), true;
        if (msg == "selected_outfit") {
            RbCharObj* c = tourChar();
            const std::string cat = base(focus);
            return r = Value::symbol(c && c->d.outfit.count(cat) ? c->d.outfit[cat] : std::string()), true;
        }
        if (msg == "store_outfit") {
            // Remembered for undo_outfit.
            RbCharObj* c = tourChar();
            const std::string cat = base(focus);
            stored_[cat] = c && c->d.outfit.count(cat) ? c->d.outfit[cat] : std::string("none");
            return true;
        }
        if (msg == "confirm_outfit" || msg == "undo_outfit") {
            // Native first, then the script's camera: wear (buying when not
            // owned, at the catalog's price) or put back, and the focus
            // back on the category's button.
            RbCharObj* c = tourChar();
            const std::string cat = base(focus);
            if (focus.rfind(".lst") != std::string::npos && c) {
                if (msg == "confirm_outfit") {
                    OutfitList* l = listFor(cat);
                    ComponentObj* comp = component(focus);
                    const std::string o = l->symbol(comp ? comp->selected : 0);
                    // The script pays (set_money, shop_confirm_screen); this
                    // keeps it owned (an instrument model: with its finish).
                    if (!o.empty()) c->d.owned.insert(o), c->d.owned.insert(l->wear(o));
                    if (!o.empty() && (c->d.owned.count(o) || l->cost(o) == 0)) c->d.outfit[cat] = l->wear(o), ++bought_;
                    gChosenFinish.erase(o);
                    // A3-070: the colours picked for it (else the piece's own defaults).
                    if (auto it = gShopTryOnColors.find(cat); it != gShopTryOnColors.end()) c->d.colors[cat] = it->second;
                    else if (gMeta->data.rb2) c->d.colors.erase(cat);
                } else if (stored_.count(cat)) {
                    c->d.outfit[cat] = stored_[cat];
                }
                gShopTryOn.erase(cat);
                gShopTryOnColors.erase(cat);
                lastCam_.clear();
                gMeta->save();
                // The focus back on the category's button; a panel of lists
                // only (shop_instrument.milo: guitar / bass / drum / mic.lst)
                // keeps none, so its screen's back works again (RB
                // 0x8283EAD0 / 0x8283EC08 -> 0x8283E638) [I: 0x8283E638 not read].
                if (component(cat + ".btn")) setFocus(cat + ".btn", true);
                else setFocus("", true);
                if (gMeta->data.rb2 && !handler("update")) rb2Update();
            }
            return handler(msg) == nullptr;  // the script's camera runs next when it has one
        }
        // A3-070: the focused piece's OutfitConfig when it has a colour to
        // pick (shop.dta / outfit.dta: then color_select_screen, CHOOSE MAIN
        // COLOR / CHOOSE DETAIL COLOR) [C data: the piece's cfg]; '' none.
        // GD09_SHOPCOLOR_LEGACY=1: '' always (no colour pickers).
        if (msg == "find_outfit_config" && gMeta && gMeta->data.rb2 && !SDL_getenv("GD09_SHOPCOLOR_LEGACY")) {
            const std::string piece = focusPiece();
            RbCharObj* c = tourChar();
            if (piece.empty() || !c) return r = Value::symbol(""), true;
            const PieceColors pc = pieceColors(ui, c->d.gender, base(focus), piece);
            return r = Value::symbol(pc.primary.empty() && pc.secondary.empty() ? std::string() : pc.cfg), true;
        }
        if (msg == "find_outfit_config" || msg == "find_patch_renderer" || msg == "find_patch_color") return r = Value::symbol(""), true;
        if (msg == "num_bought") return r = Value::integer(bought_), true;
        // Lists' providers when a list gets the focus.
        if (msg == "set_focus") {
            const bool done = PanelObj::handleNative(in, msg, args, r);
            if (focus.rfind(".lst") != std::string::npos && isOutfitCategory(base(focus)))
                if (ComponentObj* c = component(focus)) in.send(c, "set_provider", {Value::obj(listFor(base(focus)))});
            return done;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
    bool nativeFirst(const std::string& msg) const override { return msg == "confirm_outfit" || msg == "undo_outfit"; }
    // A category button opens its list (X); back on a list puts the outfit
    // back (undo_outfit) [I: OutfitPanel's own navigation].
    bool buttonDown(int button, int player) override {
        const std::string before = focus;
        const bool onBtn = before.size() > 4 && before.rfind(".btn") == before.size() - 4;
        const bool r = PanelObj::buttonDown(button, player);
        if (button == kPad_X && onBtn && focus == before && component(base(before) + ".lst") && isOutfitCategory(base(before))) {
            ComponentObj* l = component(base(before) + ".lst");
            ui.interp().send(l, "set_provider", {Value::obj(listFor(base(before)))});
            // RB2: the card opens on the category's first (cheapest) item [I: the original's PUNK PIECES tops].
            if (gMeta && gMeta->data.rb2 && !SDL_getenv("GD09_SHOPCARD_LEGACY")) {
                l->selected = 0;
                // The closet opens on the piece worn.
                if (getProp(ui.interp(), "closet").truthy())
                    if (RbCharObj* ch = tourChar(); ch && ch->d.outfit.count(base(before))) {
                        OutfitList* ol = listFor(base(before));
                        const std::string w = ch->d.outfit[base(before)];
                        for (int k = 0; k < ol->numData(); ++k)
                            if (ol->symbol(k) == w || w.rfind(ol->symbol(k) + "_", 0) == 0) l->selected = k;
                    }
            }
            ui.interp().send(this, "store_outfit", {});
            setFocus(base(before) + ".lst", true);
            ui.callScript(this, "update");
            if (gMeta && gMeta->data.rb2 && !handler("update")) ui.interp().send(this, "update", {}, false);
            return true;
        }
        if (button == kPad_Tri && before.rfind(".lst") != std::string::npos && before.rfind(".lst") == before.size() - 4) {
            ui.interp().send(this, "undo_outfit", {});
            ui.callScript(this, "update");
            if (gMeta && gMeta->data.rb2 && !handler("update")) ui.interp().send(this, "update", {}, false);
            return true;
        }
        return r;
    }

private:
    std::map<std::string, std::string> stored_;
    std::string lastCam_;
    std::set<std::string> hiddenBtns_;
    int bought_ = 0;
};

// CharPanel shop_char_panel: the shopped character's view [I: no 3D view of
// the character in the menus yet; the camera and appearance messages are
// answered].
class CharPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    // The shopped character at the store's char0 (stores/store.milo's
    // CompositeCharacter slot) in its look (GD09-083, ui/rb_char_preview.h).
    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        preview_.poll(dtMs);
    }
    void draw() override {
        auto* c = dynamic_cast<RbCharObj*>(ui.interp().send(this, "get_tour_char", {}).object);
        scene::Xfm at;
        const bool shown = showing && view && c && view->worldXfm("char0", at);
        // The selected shot's teleport of char0 (store.milo's shots: enter.shot
        // moves it to 42.8 -433.7 89.1, in front of the shop's mirror) [C data],
        // as the hub's (C50); at the milo's own place the camera looked at it
        // through the back wall. GD09_SLOT_TELEPORT_LEGACY=1: the milo's place.
        static const bool teleportLegacy = SDL_getenv("GD09_SLOT_TELEPORT_LEGACY") != nullptr;
        // A shot without a teleport (torso.shot) keeps the rocker where the last one put it.
        if (shown && !teleportLegacy) {
            if (cam_.teleport(*view, "char0", at)) placed_ = at, hasPlaced_ = true;
            else if (hasPlaced_) at = placed_;
        }
        if (shown) {
            // The original's shop rocker holds no instrument but on the
            // INSTRUMENTS screens (fa/orig/nC h02_shop / s03 vs s41_instr):
            // elsewhere it stands as the singer's shell without the mic [I:
            // which clips the original plays: needs research].
            // GD09_SHOPINSTR_LEGACY=1: the rocker's own instrument everywhere.
            RbCharPreview::Look look = previewLook(*c);
            static const bool instrLegacy = SDL_getenv("GD09_SHOPINSTR_LEGACY") != nullptr;
            const std::string sc = ui.currentScreen();
            if (!instrLegacy && sc.find("instrument") == std::string::npos && sc.find("guitarbass") == std::string::npos) {
                for (const char* k : {"guitar", "bass", "drum", "mic"}) look.outfit.erase(k);
                look.instrument = "vocals";
            }
            preview_.set(ui, look);
            // Placed before the camera aims at it: a rebuilt rocker (each
            // try-on) stood at the origin for its first frame, and the
            // item shot (torso.shot) aimed through the wall from there.
            if (chr::Character* ch = preview_.character()) ch->setXfm(at);
        }
        // Audit 3 batch 4 (rules2 2.2, A3-072): the rocker plays the clip
        // group the selected shot's char0 target names (shell_idle,
        // hold_instrument, show_shoes, tattoo_chest ...) [C data].
        // GD09_SHOPCLIP_LEGACY=1: the shell idle throughout.
        static const bool shopClipLegacy = SDL_getenv("GD09_SHOPCLIP_LEGACY") != nullptr;
        // The tattoo_* groups (hair, face, tattoo shots) turned the rocker's
        // back to the camera (tattoo_hair -> tattoo_face_01), where the
        // original shows the face (fa/orig/nC d48): those keep the idle
        // [I: needs research: how the original places those clips].
        if (view && shown && !shopClipLegacy) {
            const std::string g = cam_.targetAnim(*view, "char0");
            // Audit 3 rules 4 §2: the shot teleports char0 with its authored
            // rotation and the tattoo_* clips carry absolute facing (no
            // facing delta), so they play as the others: the root stays at
            // the shot's target. GD09_SHOPTATTOO_LEGACY=1: those keep the idle.
            static const bool tattooLegacy = SDL_getenv("GD09_SHOPTATTOO_LEGACY") != nullptr;
            if (!tattooLegacy || g.rfind("tattoo_", 0) != 0) preview_.playGroup(g);
        }
        if (view) cam_.apply(*view, "char0", shown ? preview_.character() : nullptr);
        // The rocker inside the room's PostProc (store_film.pp: its grade and
        // depth of field), drawn right after the room as the practice space
        // does (C46). GD09_PREVIEW_POST_LEGACY=1: over the finished room.
        static const bool previewPostLegacy = SDL_getenv("GD09_PREVIEW_POST_LEGACY") != nullptr;
        if (view && shown && !previewPostLegacy) view->worldExtras = [this, at] { preview_.draw(ui, *view, at); };
        PanelObj::draw();
        if (view) view->worldExtras = nullptr;
        if (shown && previewPostLegacy) preview_.draw(ui, *view, at);
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "select_cam") {
            camBase_ = args.empty() ? std::string() : in.evalValue(args[0]).str(), camIndex_ = 0;
            return cam_.select(camBase_), r = Value::integer(0), true;
        }
        // Audit 3 batch 4 (rules2 2.1): select_next_cam: index + 1, the first
        // of <cat>_<n>, <cat><n>, <cat>0<n>, <cat>_0<n> that exists, else
        // back to <cat> (index 0); has_multiple_cameras: index >= 1 or a next
        // shot exists [C data: the shots; measured: drum, drum01..04, drum].
        // GD09_SHOPCAM2_LEGACY=1: the batch-1 two-digit cycle.
        static const bool cam2Legacy = SDL_getenv("GD09_SHOPCAM2_LEGACY") != nullptr;
        auto nextShot = [&](int n) -> std::string {
            if (!view || camBase_.empty()) return {};
            const std::string k = std::to_string(n);
            for (const std::string& c : {camBase_ + "_" + k, camBase_ + k, camBase_ + "0" + k, camBase_ + "_0" + k})
                if (view->find(c + ".shot")) return c;
            return {};
        };
        if (!cam2Legacy && msg == "select_next_cam" && view && !SDL_getenv("GD09_SHOPCAM_LEGACY")) {
            const std::string n = nextShot(camIndex_ + 1);
            if (!n.empty()) ++camIndex_, cam_.select(n);
            else camIndex_ = 0, cam_.select(camBase_);
            return r = Value::integer(0), true;
        }
        if (!cam2Legacy && msg == "has_multiple_cameras") return r = Value::integer(camIndex_ >= 1 || !nextShot(camIndex_ + 1).empty() ? 1 : 0), true;
        // select_next_cam (outfit.dta kAction_ViewModify: CHANGE CAMERA ANGLE):
        // the next of the category's shots <cam>, <cam>01, <cam>02 ... in
        // store.milo, round [I: the original cycles at least 4 cameras on the
        // tops card, front close-up, back, full body in the mirror, side
        // (fa/orig/nC s12..s15); which shots and in what order: needs research].
        // GD09_SHOPCAM_LEGACY=1: unhandled.
        if (msg == "select_next_cam" && view && !SDL_getenv("GD09_SHOPCAM_LEGACY")) {
            std::string b = cam_.shot();
            while (!b.empty() && std::isdigit(static_cast<unsigned char>(b.back()))) b.pop_back();
            const std::string cur = cam_.shot();
            const int at = cur.size() > b.size() ? std::atoi(cur.c_str() + b.size()) : 0;
            auto name = [&b](int k) { char t[8]; SDL_snprintf(t, sizeof t, "%02d", k); return k == 0 ? b : b + t; };
            if (!b.empty() && view->find(name(1) + ".shot")) cam_.select(view->find(name(at + 1) + ".shot") ? name(at + 1) : b);
            return r = Value::integer(0), true;
        }
        if (msg == "update_appearance" || msg == "load_char") return r = Value::integer(0), true;
        // {shop_char_panel save} (shop.dta: a patch confirmed or deleted): the profile [I: RB saves the character].
        if (msg == "save") {
            if (gMeta) gMeta->save();
            return r = Value::integer(0), true;
        }
        // get_tour_char, or the property ({shop_char_panel get tour_char}: shop.dta's back of shop_instrument_screen).
        // Audit 3 batch 4 (A3-100): {shop_char_panel get char} (eyebrow_color_panel:
        // {$char find hair.pal}, {$char get eyebrow_color_index}; patch_panel's
        // skin palette): the rocker's record answers for the character [I].
        // GD09_SHOPCHAR_LEGACY=1: unhandled (no swatches).
        if (msg == "get" && sArg(args, 0) == "char" && !SDL_getenv("GD09_SHOPCHAR_LEGACY")) {
            RbCharObj* c = shopChar(in);
            return r = c ? Value::obj(c) : Value::integer(0), true;
        }
        if (msg == "get_tour_char" || (msg == "get" && sArg(args, 0) == "tour_char")) {
            RbCharObj* c = shopChar(in);
            return r = c ? Value::obj(c) : Value::integer(0), true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }

private:
    RbCharPreview preview_;
    PanelShotCamera cam_;
    std::string camBase_;
    int camIndex_ = 0;
    scene::Xfm placed_;
    bool hasPlaced_ = false;
};

// ------------------------------------------------------------ the patch creator
class PatchPanelObj;
//
// GD09-084, DECISIONS D93. Rock Band's patches (char/patch.h): the shop's
// tattoo / face paint pickers (PatchSelectPanel tattoo_select_panel /
// facepaint_select_panel, shop.dta PATCH_SELECT_PANEL_HANDLERS) list the
// set's patches (patch.lst: none, then the set's slots), edit_patch opens
// the creator (PatchPanel patch_panel, patchcreator.dta) on the selected
// one. The scripts drive the modes (on_set_mode, BUTTON_DOWN_MSG,
// SELECT_START_MSG) [C data]; the natives below are the port's [I: RB's
// PatchPanel / PatchSelectPanel (RB 0x8282B4E0 / 0x8282B600 ..., layer
// records RB 0x823CB348) not read]: kLayers layers a patch, a d-pad press
// in move / rotate / scale steps the layer once (RB moves it while held,
// with velocities), warp does nothing, the creator's own preview of the
// patch (patch.milo patch.rndtex) is not drawn.
namespace {

// Audit 3 rules 4 §3: every patch is made with 50 layer slots [C] (the 13
// of batch 4 was where the emulator froze). GD09_PATCHLAYERS_LEGACY=1: 13.
static const int kPatchLayers = SDL_getenv("GD09_PATCHLAYERS_LEGACY") ? 13 : 50;

// The stickers of a category (ui.dta (patch (stickers ...))): the milo's Tex
// objects of type sticker, in order, with their properties [C data].
struct StickerInfo {
    std::string name, display;
    float sizex = 1, sizey = 1;
    int palette = 0;
    bool allowColor = false;
};
const std::vector<StickerInfo>& stickersOf(UiManager& ui, const std::string& category) {
    static std::map<std::string, std::vector<StickerInfo>> cache;
    auto it = cache.find(category);
    if (it != cache.end()) return it->second;
    std::vector<StickerInfo>& out = cache[category];
    const std::string path = Band::rbStickerMilo(ui.data(), category);
    if (path.empty() || !ui.data().exists(path)) return out;
    try {
        auto milo = scene::loadMilo(ui.data(), path);
        for (const auto& o : milo->root().objects) {
            const auto* t = o->as<scene::Tex>();
            if (!t || t->header.type != "sticker") continue;
            StickerInfo si;
            si.name = t->name, si.display = t->name;
            if (t->header.hasProps)
                for (const auto& kv : t->header.props.children) {
                    if (kv.children.size() < 2) continue;
                    const std::string& k = kv.children[0].str;
                    if (k == "sizex") si.sizex = kv.children[1].asFloat();
                    else if (k == "sizey") si.sizey = kv.children[1].asFloat();
                    else if (k == "palette_index") si.palette = int(kv.children[1].asFloat());
                    else if (k == "allow_color") si.allowColor = kv.children[1].asFloat() != 0;
                    else if (k == "display_name") si.display = kv.children[1].str;
                }
            out.push_back(si);
        }
    } catch (const std::exception& e) {
        ui.logOnce("patch: " + path + ": " + e.what());
    }
    return out;
}

// The categories a set offers ((stickers (<category> <milo> <preview> (sets ...)))), in the data's order.
std::vector<std::string> patchCategories(UiManager& ui, const std::string& set) {
    std::vector<std::string> out;
    const DataNode* cfg = Band::rbPatchConfig(ui.data());
    const DataNode* st = cfg ? cfg->find("stickers") : nullptr;
    if (!st) return out;
    for (size_t i = 1; i < st->children.size(); ++i) {
        const DataNode& c = st->children[i];
        if (!c.isList() || c.children.empty()) continue;
        const DataNode* sets = c.find("sets");
        bool in = set.empty();
        for (size_t k = 1; sets && k < sets->children.size(); ++k) in = in || sets->children[k].s == set;
        if (in) out.push_back(c.children[0].s);
    }
    return out;
}

// How many patches a set holds ((patch (sets (general 10) (chest 5) (arm 5)))) [C data; I: the meaning].
int patchSlots(UiManager& ui, const std::string& set) {
    const DataNode* cfg = Band::rbPatchConfig(ui.data());
    const DataNode* sets = cfg ? cfg->find("sets") : nullptr;
    // Audit 3 batch 4 (A3-101): Rock Band 2 keeps (patch (sets (general 10)
    // (chest 5) (arm 5)) ...) under (CompositeCharacter ...) in
    // char/gen/char_objects.dtb [C data]; ui.dtb's had none: 0 slots.
    if (!sets && !SDL_getenv("GD09_ARTMAKER_LEGACY")) {
        static DataNode objs;
        static bool loaded = false;
        if (!loaded) {
            loaded = true;
            try {
                objs = parseDtb(ui.data().read("char/gen/char_objects.dtb"));
            } catch (const std::exception& e) {
                SDL_Log("patch: char_objects.dtb: %s", e.what());
            }
        }
        const DataNode* cc = objs.find("CompositeCharacter");
        const DataNode* pc = cc ? cc->find("patch") : nullptr;
        sets = pc ? pc->find("sets") : nullptr;
    }
    const DataNode* e = sets ? sets->find(set) : nullptr;
    return e && e->children.size() > 1 ? e->children[1].i : 0;
}

// One patch of a character's set (patch_dir): has_layers, clear.
class RbPatchRef : public ScriptObject {
public:
    RbPatchRef(const std::string& name) : ScriptObject(name, "RbPatch") {}
    RbCharObj* ch = nullptr;
    std::string set;
    int index = -1;
    chr::Patch* patch() {
        if (!ch || index < 0) return nullptr;
        std::vector<chr::Patch>& v = ch->d.patchSets[set];
        if (v.size() <= size_t(index)) v.resize(size_t(index) + 1);
        chr::Patch& p = v[size_t(index)];
        if (p.size() < size_t(kPatchLayers)) p.resize(size_t(kPatchLayers));
        return &p;
    }
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>&, Value& r) override {
        r = Value::integer(0);
        chr::Patch* p = patch();
        if (msg == "has_layers") {
            bool any = false;
            for (const chr::PatchLayer& l : p ? *p : chr::Patch{}) any = any || !l.category.empty();
            return r = Value::integer(any ? 1 : 0), true;
        }
        if (msg == "clear") {
            if (p) *p = chr::Patch(size_t(kPatchLayers));
            return true;
        }
        return false;
    }
};

// The layer being edited ({$this edit_layer}).
class RbLayerRef : public ScriptObject {
public:
    RbLayerRef(UiManager& u, PatchPanelObj& panel) : ScriptObject("patch_edit_layer", "PatchLayer"), ui_(u), panel_(panel) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override;
    Value getProp(Interp& in, const std::string& key) override;
    void setProp(Interp& in, const std::string& key, const Value& v) override;

private:
    chr::PatchLayer* layer();
    const StickerInfo* sticker();
    UiManager& ui_;
    PatchPanelObj& panel_;
};

}  // namespace

// PatchSelectPanel (tattoo_select_panel, facepaint_select_panel, patch_select_panel).
class PatchSelectPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    // The type's (set <name>) property (PATCH_SELECT_PANEL_HANDLERS: the
    // patch set) is not the set message: {tattoo_select_panel set location
    // ...} (shop.dta) sets the property [C data: the scripts rely on it].
    bool nativeFirst(const std::string& msg) const override { return msg == "set" || PanelObj::nativeFirst(msg); }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "set" && args.size() >= 2) return setProp(in, args[0].str(), in.evalValue(args[1])), r = args[1], true;
        if (msg == "patch_dir") {
            const int pos = iArg(args, 0);
            RbPatchRef* p = ref(in, pos - 1);
            return r = p ? Value::obj(p) : Value::integer(0), true;
        }
        // Audit 3 batch 4 (A3-101): has_any_patches (finish_load): any patch
        // of the set with a layer [I: the native's rule, by its use].
        if (msg == "has_any_patches" && !SDL_getenv("GD09_ARTMAKER_LEGACY")) {
            bool any = false;
            const int n = patchSlots(ui, set(in));
            std::vector<Value> none;
            for (int i = 0; i < n && !any; ++i)
                if (RbPatchRef* p = ref(in, i)) {
                    Value has = Value::integer(0);
                    p->handleNative(in, "has_layers", none, has);
                    any = has.truthy();
                }
            return r = Value::integer(any ? 1 : 0), true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
    void enter() override {
        PanelObj::enter();
        attach(ui.interp());
    }

private:
    // Audit 3 batch 4 (A3-101): tattoo_select_panel's (set {if_else {==
    // location patch_chest} chest arm}) is an expression: evaluated (before,
    // its text was empty: no slots, only the NONE tile).
    std::string set(Interp& in) {
        Value v = getProp(in, "set");
        if (!v.isText() && !SDL_getenv("GD09_ARTMAKER_LEGACY")) v = in.evalValue(v);
        return v.str();
    }
    RbCharObj* tourChar(Interp& in) { return dynamic_cast<RbCharObj*>(in.send("shop_char_panel", "get", {Value::symbol("tour_char")}).object); }
    RbPatchRef* ref(Interp& in, int index) {
        if (index < 0 || !gMeta) return nullptr;
        if (refs_.size() <= size_t(index)) refs_.resize(size_t(index) + 1, nullptr);
        RbPatchRef*& p = refs_[size_t(index)];
        if (!p) p = gMeta->own(std::make_unique<RbPatchRef>(name() + "_patch" + std::to_string(index)));
        p->ch = tourChar(in), p->set = set(in), p->index = index;
        return p;
    }
    void attach(Interp& in) {
        if (!gMeta) return;
        if (!list_) list_ = gMeta->own(std::make_unique<RbList>(name() + "_patches"));
        const int n = patchSlots(ui, set(in));
        if (SDL_getenv("GD09_UILOG")) SDL_Log("patch select %s: set '%s' (prop type %d), %d slots", name().c_str(), set(in).c_str(), int(getProp(in, "set").type), n);
        list_->build = [n] {
            std::vector<std::string> v{"patch_none"};
            for (int i = 0; i < n; ++i) v.push_back("patch_" + std::to_string(i + 1));
            return v;
        };
        list_->label = [this, &in](const std::string& sym) {
            if (sym == "patch_none") return std::string("None");
            const int i = std::atoi(sym.c_str() + 6) - 1;
            RbPatchRef* p = ref(in, i);
            Value has = Value::integer(0);
            std::vector<Value> none;
            if (p) p->handleNative(in, "has_layers", none, has);
            // A3-101 (measured, r61 p9): the empty slots read "NEW" [I: the token].
            if (!has.truthy() && !SDL_getenv("GD09_ARTMAKER_LEGACY")) return ui.localize("tour_new");
            return std::string(has.truthy() ? "Patch " : "Empty patch ") + std::to_string(i + 1);
        };
        list_->refresh();
        if (ComponentObj* c = component("patch.lst"); c && c->provider != list_) in.send(c, "set_provider", {Value::obj(list_)});
    }
    RbList* list_ = nullptr;
    std::vector<RbPatchRef*> refs_;
};

// PatchPanel patch_panel (patchcreator.dta).
class PatchPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    chr::Patch* patch(Interp& in) {
        auto* p = dynamic_cast<RbPatchRef*>(getProp(in, "patch").object);
        return p ? p->patch() : nullptr;
    }
    chr::PatchLayer* editLayer(Interp& in) {
        chr::Patch* p = patch(in);
        const int i = getProp(in, "edit_layer_idx").integerValue();
        return p && i >= 0 && size_t(i) < p->size() ? &(*p)[size_t(i)] : nullptr;
    }
    std::string setName(Interp& in) { return getProp(in, "set").str(); }
    std::vector<std::string> categories;

    bool nativeFirst(const std::string& msg) const override { return msg == "set" || PanelObj::nativeFirst(msg); }
    void setProp(Interp& in, const std::string& key, const Value& v) override {
        PanelObj::setProp(in, key, v);
        // RB's PatchPanel runs on_set_mode when the mode changes (the script's
        // {$this set mode ...} expects it) [I].
        if (key == "mode") in.send(this, "on_set_mode", {}, false);
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "set" && args.size() >= 2) return setProp(in, args[0].str(), in.evalValue(args[1])), r = args[1], true;
        if (!gMeta) return PanelObj::handleNative(in, msg, args, r);
        if (msg == "edit_layer") {
            if (!layerRef_) layerRef_ = gMeta->own(std::make_unique<RbLayerRef>(ui, *this));
            return r = Value::obj(layerRef_), true;
        }
        if (msg == "category_provider") {
            if (!cats_) cats_ = gMeta->own(std::make_unique<RbList>("patch_categories"));
            categories = patchCategories(ui, setName(in));
            const std::vector<std::string> c = categories;
            cats_->build = [c] { return c; };
            cats_->label = [this](const std::string& sym) {
                const std::string l = ui.localize(sym);
                return l.empty() ? sym : l;
            };
            cats_->refresh();
            return r = Value::obj(cats_), true;
        }
        if (msg == "sticker_provider") {
            if (!stickers_) stickers_ = gMeta->own(std::make_unique<RbList>("patch_stickers"));
            const int pos = iArg(args, 0);
            const std::string cat = pos >= 0 && size_t(pos) < categories.size() ? categories[size_t(pos)] : std::string();
            std::vector<std::string> names;
            std::map<std::string, std::string> labels;
            for (const StickerInfo& si : stickersOf(ui, cat)) names.push_back(si.name), labels[si.name] = si.display;
            stickers_->build = [names] { return names; };
            stickers_->label = [labels](const std::string& n) {
                auto it = labels.find(n);
                return it != labels.end() ? it->second : n;
            };
            stickers_->refresh();
            return r = Value::obj(stickers_), true;
        }
        // Audit 3 batch 4 (A3-101, rules2 3.4, measured): the layer list is
        // "(NEW)" while a layer slot is free, then one row per used layer,
        // newest first, "<n>) <STICKER NAME>"; empty_layer_ix the first slot
        // without a sticker (-1 none); convert_to_layer_index <row> and
        // get_edit_layer_list_index map rows and slots.
        // GD09_ARTMAKER_LEGACY=1: one row per slot, as before.
        static const bool layersLegacy = SDL_getenv("GD09_ARTMAKER_LEGACY") != nullptr;
        // The rows follow the patch (a sticker chosen adds its row before
        // layer-menu.lst reads layer.lst's position).
        if (!layersLegacy && layers_ && (msg == "empty_layer_ix" || msg == "convert_to_layer_index" || msg == "get_edit_layer_list_index")) layers_->refresh();
        if (!layersLegacy && (msg == "empty_layer_ix" || msg == "convert_to_layer_index" || msg == "get_edit_layer_list_index")) {
            const std::vector<int> rows = layerRows(in);
            if (msg == "empty_layer_ix") return r = Value::integer(emptyLayer(in)), true;
            if (msg == "convert_to_layer_index") {
                const int pos = iArg(args, 0);
                const int v = pos >= 0 && size_t(pos) < rows.size() ? rows[size_t(pos)] : -1;
                return r = Value::integer(v == -2 ? emptyLayer(in) : v), true;
            }
            const int e = getProp(in, "edit_layer_idx").integerValue();
            int at = 0;
            for (size_t k = 0; k < rows.size(); ++k)
                if (rows[k] == e || (rows[k] == -2 && e == emptyLayer(in))) at = int(k);
            return r = Value::integer(at), true;
        }
        if (msg == "layer_provider" && !layersLegacy) {
            if (!layers_) layers_ = gMeta->own(std::make_unique<RbList>("patch_layers"));
            layers_->build = [this, &in] {
                std::vector<std::string> v;
                for (int k : layerRows(in)) v.push_back(k == -2 ? std::string("layer_new") : "layer_" + std::to_string(k + 1));
                return v;
            };
            layers_->label = [this, &in](const std::string& sym) {
                if (sym == "layer_new") return ui.localize("patch_new");
                const int i = std::atoi(sym.c_str() + 6) - 1;
                chr::Patch* p = patch(in);
                std::string nm;
                if (p && size_t(i) < p->size()) {
                    const chr::PatchLayer& l = (*p)[size_t(i)];
                    const std::vector<StickerInfo>& st = stickersOf(ui, l.category);
                    if (l.sticker >= 0 && size_t(l.sticker) < st.size()) nm = st[size_t(l.sticker)].display;
                }
                for (char& ch : nm) ch = char(std::toupper(static_cast<unsigned char>(ch)));
                return std::to_string(i + 1) + ") " + nm;
            };
            layers_->refresh();
            return r = Value::obj(layers_), true;
        }
        if (msg == "layer_provider") {
            if (!layers_) layers_ = gMeta->own(std::make_unique<RbList>("patch_layers"));
            layers_->build = [] {
                std::vector<std::string> v;
                for (int i = 0; i < kPatchLayers; ++i) v.push_back("layer_" + std::to_string(i + 1));
                return v;
            };
            layers_->label = [this, &in](const std::string& sym) {
                const int i = std::atoi(sym.c_str() + 6) - 1;
                chr::Patch* p = patch(in);
                const bool used = p && size_t(i) < p->size() && !(*p)[size_t(i)].category.empty();
                return std::string(used ? "Layer " : "Empty layer ") + std::to_string(i + 1);
            };
            layers_->refresh();
            return r = Value::obj(layers_), true;
        }
        if (msg == "cache_patch") {
            if (chr::Patch* p = patch(in)) cached_ = *p;
            return true;
        }
        if (msg == "restore_patch") {
            if (chr::Patch* p = patch(in); p && !cached_.empty()) *p = cached_;
            return true;
        }
        if (msg == "store_undo") {
            if (chr::PatchLayer* l = editLayer(in)) undo_ = *l;
            return true;
        }
        if (msg == "restore_undo") {
            if (chr::PatchLayer* l = editLayer(in)) *l = undo_;
            return true;
        }
        if (msg == "clear_layer" || msg == "dupe_layer") {
            chr::Patch* p = patch(in);
            const int i = iArg(args, 0);
            if (!p || i < 0 || size_t(i) >= p->size()) return true;
            if (msg == "clear_layer") (*p)[size_t(i)] = chr::PatchLayer{};
            else
                for (size_t k = 0; k < p->size(); ++k)
                    if ((*p)[k].category.empty()) {
                        (*p)[k] = (*p)[size_t(i)];
                        break;
                    }
            return true;
        }
        if (msg == "swap_layers") {
            chr::Patch* p = patch(in);
            const int a = iArg(args, 0), b = iArg(args, 1);
            if (!p || a < 0 || b < 0 || size_t(a) >= p->size() || size_t(b) >= p->size()) return r = Value::integer(0), true;
            std::swap((*p)[size_t(a)], (*p)[size_t(b)]);
            return r = Value::integer(1), true;
        }
        // Audit 3 batch 4 (A3-101, rules2 3.4): set_base_size x y (the scale
        // clamps are 0.3 / base .. 5.0 / base); set_size (the arm's 1 4 10).
        if (msg == "set_base_size") {
            baseX_ = args.empty() ? 1.0f : std::max(0.001f, in.evalValue(args[0]).number());
            baseY_ = args.size() > 1 ? std::max(0.001f, in.evalValue(args[1]).number()) : baseX_;
            return true;
        }
        if (msg == "set_size") return true;
        if (msg == "reset_velocities" || msg == "reset_directions") return vel_ = {}, true;
        return PanelObj::handleNative(in, msg, args, r);
    }
    // The d-pad in move / rotate / scale (flip: the script's): the script's
    // BUTTON_DOWN_MSG takes the press, RB's panel moves the layer in its
    // poll [I: one step a press, RB moves it while held].
    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        Interp& in = ui.interp();
        const std::string mode = up ? getProp(in, "mode").str() : std::string();
        // Audit 3 batch 4 (rules2 3.4, measured): per frame (dt at most 1/30
        // s) each axis' velocity v: no input: v *= 1 - 30 dt; input against v:
        // v = 0; from rest: v = +-0.1; held: v *= 1 + 8 dt; |v| <= 1. Move
        // += 6 v (x in [-250, 250], y in [-200, 200], the patch's 512 units
        // [I: the unit]); rotate += 6 v degrees; scale += 0.15 v within
        // 0.3 / base .. 5.0 / base. The d-pad is the stick (+-1).
        // GD09_ARTMAKER_LEGACY=1: a step a press, as before.
        if (!SDL_getenv("GD09_ARTMAKER_LEGACY")) {
            const float dt = std::min(float(dtMs) / 1000.0f, 1.0f / 30.0f);
            const float ax = (ui.isDown(kPad_DRight) ? 1.0f : 0.0f) - (ui.isDown(kPad_DLeft) ? 1.0f : 0.0f);
            const float ay = (ui.isDown(kPad_DUp) ? 1.0f : 0.0f) - (ui.isDown(kPad_DDown) ? 1.0f : 0.0f);
            auto step = [&](float& v, float a) {
                if (std::fabs(a) < 0.1f) v *= std::max(0.0f, 1.0f - 30.0f * dt);
                else if (v != 0 && (a > 0) != (v > 0)) v = 0;
                else if (v == 0) v = a > 0 ? 0.1f : -0.1f;
                else v *= 1.0f + 8.0f * dt;
                v = std::clamp(v, -1.0f, 1.0f);
            };
            const bool active = mode == "move" || mode == "rotate" || mode == "scale";
            if (!active) vel_ = {};
            chr::PatchLayer* l = active ? editLayer(in) : nullptr;
            if (l) {
                step(vel_[0], ax), step(vel_[1], ay);
                constexpr float kUnit = 1.0f / 256.0f;
                if (mode == "move") {
                    l->x = std::clamp(l->x / kUnit + 6.0f * vel_[0], -250.0f, 250.0f) * kUnit;
                    l->y = std::clamp(l->y / kUnit + 6.0f * vel_[1], -200.0f, 200.0f) * kUnit;
                } else if (mode == "rotate") {
                    l->rot += 6.0f * (vel_[0] != 0 ? -vel_[0] : vel_[1]) * 0.0174533f;
                } else {
                    l->sx = std::clamp(l->sx + 0.15f * vel_[0], 0.3f / baseX_, 5.0f / baseX_);
                    l->sy = std::clamp(l->sy + 0.15f * vel_[1], 0.3f / baseY_, 5.0f / baseY_);
                }
            }
            for (const int b : {kPad_DUp, kPad_DDown, kPad_DLeft, kPad_DRight}) seen_[size_t(b - kPad_DUp)] = ui.pressCount(b);
            return;
        }
        for (const int b : {kPad_DUp, kPad_DDown, kPad_DLeft, kPad_DRight}) {
            const int n = ui.pressCount(b), d = n - seen_[size_t(b - kPad_DUp)];
            seen_[size_t(b - kPad_DUp)] = n;
            if (d <= 0 || (mode != "move" && mode != "rotate" && mode != "scale")) continue;
            chr::PatchLayer* l = editLayer(in);
            if (!l) continue;
            const int dx = b == kPad_DRight ? 1 : b == kPad_DLeft ? -1 : 0, dy = b == kPad_DUp ? 1 : b == kPad_DDown ? -1 : 0;
            for (int k = 0; k < d; ++k) {
                if (mode == "move") l->x = std::clamp(l->x + 0.05f * float(dx), -1.0f, 1.0f), l->y = std::clamp(l->y + 0.05f * float(dy), -1.0f, 1.0f);
                if (mode == "rotate") l->rot += 0.0872665f * float(dx ? -dx : dy);  // 5 degrees
                if (mode == "scale") {
                    const float f = (dx + dy) > 0 ? 1.1f : 1 / 1.1f;
                    l->sx = std::clamp(l->sx * f, 0.1f, 8.0f), l->sy = std::clamp(l->sy * f, 0.1f, 8.0f);
                }
            }
        }
    }

private:
    int emptyLayer(Interp& in) {
        chr::Patch* p = patch(in);
        for (size_t k = 0; p && k < p->size(); ++k)
            if ((*p)[k].category.empty()) return int(k);
        return -1;
    }
    // The list's rows: -2 the (NEW) row, else a used layer's slot (newest first).
    std::vector<int> layerRows(Interp& in) {
        std::vector<int> rows;
        chr::Patch* p = patch(in);
        if (emptyLayer(in) >= 0) rows.push_back(-2);
        for (int k = p ? int(p->size()) - 1 : -1; k >= 0; --k)
            if (!(*p)[size_t(k)].category.empty()) rows.push_back(k);
        return rows;
    }
    RbLayerRef* layerRef_ = nullptr;
    RbList *cats_ = nullptr, *stickers_ = nullptr, *layers_ = nullptr;
    chr::Patch cached_;
    chr::PatchLayer undo_;
    std::array<int, 4> seen_{};
    std::array<float, 2> vel_{};
    float baseX_ = 1, baseY_ = 1;
};

namespace {

chr::PatchLayer* RbLayerRef::layer() { return panel_.editLayer(ui_.interp()); }

const StickerInfo* RbLayerRef::sticker() {
    chr::PatchLayer* l = layer();
    if (!l || l->category.empty() || l->sticker < 0) return nullptr;
    const std::vector<StickerInfo>& v = stickersOf(ui_, l->category);
    return size_t(l->sticker) < v.size() ? &v[size_t(l->sticker)] : nullptr;
}

bool RbLayerRef::handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) {
    r = Value::integer(0);
    chr::PatchLayer* l = layer();
    if (msg == "has_sticker") return r = Value::integer(l && !l->category.empty() && l->sticker >= 0 ? 1 : 0), true;
    if (msg == "allow_color") {
        const StickerInfo* s = sticker();
        return r = Value::integer(s && s->allowColor ? 1 : 0), true;
    }
    if (msg == "color_palette") return true;
    if (msg == "set_scale") {
        if (l) l->sx = args.empty() ? 1 : in.evalValue(args[0]).number(), l->sy = args.size() > 1 ? in.evalValue(args[1]).number() : l->sx;
        return true;
    }
    if (msg == "set_default_color") {
        if (const StickerInfo* s = sticker(); s && l) l->color = s->allowColor ? s->palette : -1;
        return true;
    }
    if (msg == "flip_x" || msg == "flip_y") {
        if (l) (msg == "flip_x" ? l->flipX : l->flipY) = !(msg == "flip_x" ? l->flipX : l->flipY);
        return true;
    }
    if (msg == "select_fx") return true;
    return false;
}

Value RbLayerRef::getProp(Interp& in, const std::string& key) {
    chr::PatchLayer* l = layer();
    if (key == "color_idx") return Value::integer(l ? std::max(0, l->color) : 0);
    if (key == "sticker_idx") return Value::integer(l ? l->sticker : -1);
    if (key == "sticker_category") return Value::symbol(l ? l->category : std::string());
    return ScriptObject::getProp(in, key);
}

void RbLayerRef::setProp(Interp& in, const std::string& key, const Value& v) {
    chr::PatchLayer* l = layer();
    if (!l) return ScriptObject::setProp(in, key, v);
    if (key == "color_idx") l->color = v.integerValue();
    else if (key == "sticker_idx") l->sticker = v.integerValue();
    else if (key == "sticker_category") {
        if (l->category != v.str()) l->sticker = -1;
        l->category = v.str();
        if (l->sticker < 0 && !stickersOf(ui_, l->category).empty()) l->sticker = 0;
    } else ScriptObject::setProp(in, key, v);
}

}  // namespace

// Audit 3 batch 4 (A3-095, rules2 8.2): PLAY CHALLENGE's panels.
// TourChallengeTierPanel (tiers.lst): a row per difficulty tier: its name
// when a challenge in it is unlocked, else "(LOCKED!)"; "%i of %i
// completed" or the locked line; "NEW" when one of its challenges is new.
// has_available <tier>. The selected tier is remembered for the list.
int gChallengeTier = 0;
namespace {
int challengeStatusOf(Interp& in, const std::string& name) {
    if (!gMeta || !gMeta->bandPerf()) return 0;
    std::vector<Value> a{Value::symbol(name)};
    Value r;
    gMeta->bandPerf()->rb2Native(in, "challenge_status", a, r);
    return r.integerValue();
}
void logMiloNames(PanelObj& p) {
    if (!SDL_getenv("GD09_UILOG") || !p.view || !p.view->milo()) return;
    std::string l;
    for (const auto& o : p.view->milo()->root().objects) l += " " + o->name;
    SDL_Log("challenge panel %s objects:%s", p.name().c_str(), l.c_str());
}
}  // namespace
class TourChallengeTierPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    void enter() override {
        Interp& in = ui.interp();
        if (!list_) list_ = gMeta->own(std::make_unique<RbList>("tour_challenge_tiers"));
        const int n = challengeTiers(ui);
        list_->build = [n] {
            std::vector<std::string> v;
            for (int i = 0; i < n; ++i) v.push_back(std::to_string(i));
            return v;
        };
        list_->label = [this, &in](const std::string& t) {
            const int tier = std::atoi(t.c_str());
            return open(in, tier) ? ui.localize(challengeTierToken(ui, tier)) : ui.localize("tour_challenge_tier_locked");
        };
        list_->texts = [this, &in](const std::string& t, gfx::UiView::ListRow& row) {
            const int tier = std::atoi(t.c_str());
            int total = 0, played = 0;
            bool anyNew = false;
            for (const ChallengeInfo& c : challenges(ui))
                if (c.tier == tier) {
                    ++total;
                    const int st = challengeStatusOf(in, c.name);
                    played += st == 2, anyNew = anyNew || st == 3;
                }
            std::string status;
            if (open(in, tier)) {
                char buf[128];
                const std::string f = ui.localize("tour_challenge_completed");
                SDL_snprintf(buf, sizeof buf, f.empty() ? "%i of %i completed" : f.c_str(), played, total);
                status = buf;
            } else status = ui.localize("tour_challenge_tier_locked_desc");
            row.texts["available.lbl"] = status;  // list_challenge_tier.milo: tier.lbl, available.lbl, new.lbl [C data]
            row.texts["tier.lbl"] = row.texts["name.lbl"];
            if (anyNew) row.texts["new.lbl"] = ui.localize("tour_new");
        };
        list_->enabled = [this, &in](const std::string& t) { return open(in, std::atoi(t.c_str())); };
        list_->refresh();
        PanelObj::enter();
        logMiloNames(*this);
        if (ComponentObj* c = component("tiers.lst")) {
            in.send(c, "set_provider", {Value::obj(list_)}, false);
            in.send(c, "set_selected", {Value::integer(gChallengeTier)}, false);
        }
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "has_available") return r = Value::integer(open(in, iArg(args, 0)) ? 1 : 0), true;
        if (msg == "selected_tier") return r = Value::integer(gChallengeTier), true;
        return PanelObj::handleNative(in, msg, args, r);
    }
    bool buttonDown(int button, int player) override {
        if (ComponentObj* c = component("tiers.lst")) gChallengeTier = c->selected;
        const bool r = PanelObj::buttonDown(button, player);
        if (ComponentObj* c = component("tiers.lst")) gChallengeTier = c->selected;
        return r;
    }

private:
    bool open(Interp& in, int tier) {
        for (const ChallengeInfo& c : challenges(ui))
            if (c.tier == tier && challengeStatusOf(in, c.name) != 0) return true;
        return false;
    }
    RbList* list_ = nullptr;
};

// TourChallengePanel (challenges.lst, title = the tier's name): the tier's
// challenges: the name when unlocked and (show_list_name TRUE), "NEW" when
// new; selected_event; the focus is {tour event}'s challenge.
class TourChallengePanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    void enter() override {
        Interp& in = ui.interp();
        if (!list_) list_ = gMeta->own(std::make_unique<RbList>(name() + "_challenges"));
        const int tier = gChallengeTier;
        UiManager* uip = &ui;
        list_->build = [uip, tier] {
            std::vector<std::string> v;
            for (const ChallengeInfo& c : challenges(*uip))
                if (c.tier == tier) v.push_back(c.name);
            return v;
        };
        list_->label = [this, &in](const std::string& n) {
            const ChallengeInfo* c = challengeInfo(ui, n);
            std::string t = c && c->showListName && challengeStatusOf(in, n) != 0 ? ui.localize(n) : std::string();
            // Audit 3 rules 5 §4.3: the locale's <sup>TM</sup> stays, laid out
            // by the text's markup (0.42 of the size at the line's top), as
            // the original's "Fender™ Warmups" (r63 x/c4). GD09_CHALLENGESUP_LEGACY=1:
            // the tags stripped (drawn flat).
            static const bool supLegacy = SDL_getenv("GD09_CHALLENGESUP_LEGACY") != nullptr;
            if (supLegacy)
                for (const char* tag : {"<sup>", "</sup>"})
                    for (size_t at; (at = t.find(tag)) != std::string::npos;) t.erase(at, std::strlen(tag));
            return t;
        };
        list_->texts = [this, &in](const std::string& n, gfx::UiView::ListRow& row) {
            // list_challenge.milo: challenge.lbl, in_progress.lbl, new.lbl, icon.lbl [C data].
            row.texts["challenge.lbl"] = row.texts["name.lbl"];
            const int status = challengeStatusOf(in, n);
            // Audit 3 rules 5 §4.1: new.lbl "NEW" and newburst.mesh only when
            // the challenge is kTourNew and not in progress; in_progress.lbl
            // "IN PROGRESS" when in progress and not locked (in progress: some
            // of its songs played, not all) [C]. The port keeps no part-played
            // challenge, so none is in progress. GD09_CHALLENGENEW_LEGACY=1:
            // NEW alone.
            const bool inProgress = false;
            static const bool newLegacy = SDL_getenv("GD09_CHALLENGENEW_LEGACY") != nullptr;
            if (status == 3 && !inProgress) {
                row.texts["new.lbl"] = ui.localize("tour_new");
                if (!newLegacy) row.mats["newburst.mesh"] = "*";
            }
            if (!newLegacy && inProgress && status != 0) row.texts["in_progress.lbl"] = ui.localize("tour_challenge_in_progress");
            // Audit 3 rules 4 §4.1: the tile's album.mesh shows the cover art
            // ui/tour_challenge/cover_art/<cover_art>_keep.png; a locked
            // challenge its locked.mat (the round padlock badge) [C data].
            // GD09_CHALLENGETILES_LEGACY=1: no tile art.
            static const bool tilesLegacy = SDL_getenv("GD09_CHALLENGETILES_LEGACY") != nullptr;
            if (!tilesLegacy) {
                const ChallengeInfo* c = challengeInfo(ui, n);
                if (status == 0) row.mats["album.mesh"] = "locked.mat";
                else if (c && !c->coverArt.empty()) {
                    row.mats["album.mesh"] = "*";
                    row.texFiles["album.mesh"] = "ui/tour_challenge/cover_art/" + c->coverArt + "_keep.png";
                }
            }
        };
        list_->refresh();
        PanelObj::enter();
        logMiloNames(*this);
        if (view) {
            const std::string title = ui.localize(challengeTierToken(ui, tier));
            for (const char* l : {"title.lbl", "tier.lbl"})
                if (view->find(l)) view->setText(l, title);
        }
        if (ComponentObj* c = component("challenges.lst")) {
            in.send(c, "set_provider", {Value::obj(list_)}, false);
            int at = 0;
            for (int k = 0; k < list_->numData(); ++k)
                if (list_->symbol(k) == gChallenge) at = k;
            in.send(c, "set_selected", {Value::integer(at)}, false);
        }
        sync();
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "selected_event") return sync(), r = Value::symbol(gChallenge), true;
        return PanelObj::handleNative(in, msg, args, r);
    }
    bool buttonDown(int button, int player) override {
        sync();
        const bool r = PanelObj::buttonDown(button, player);
        sync();
        return r;
    }

private:
    void sync() {
        if (ComponentObj* c = component("challenges.lst"); c && list_) gChallenge = list_->symbol(c->selected);
    }
    RbList* list_ = nullptr;
};

// TourChallengeDetailsPanel: song_provider (the challenge's songs).
class TourChallengeDetailsPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    void enter() override {
        PanelObj::enter();
        logMiloNames(*this);
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "song_provider") {
            if (!songs_) songs_ = gMeta->own(std::make_unique<RbList>("tour_challenge_songs"));
            UiManager* uip = &ui;
            songs_->build = [uip] {
                const ChallengeInfo* c = challengeInfo(*uip, gChallenge);
                return c ? c->songs : std::vector<std::string>{};
            };
            songs_->label = [](const std::string& id) { return gMeta->songName(id); };
            // list_challenge_song.milo: song.lbl, artist.lbl, track.lbl [C data].
            songs_->texts = [uip](const std::string& id, gfx::UiView::ListRow& row) {
                row.texts["song.lbl"] = row.texts["name.lbl"];
                for (const SongInfo& si : uip->host().songs())
                    if (si.id == id) row.texts["artist.lbl"] = si.artist;
                const ChallengeInfo* c = challengeInfo(*uip, gChallenge);
                for (size_t k = 0; c && k < c->songs.size(); ++k)
                    if (c->songs[k] == id) row.texts["track.lbl"] = std::to_string(k + 1) + ".";
            };
            songs_->refresh();
            return r = Value::obj(songs_), true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }

private:
    RbList* songs_ = nullptr;
};

// AudioLatencyPanel (ui/options.dta, the A/V calibration): its click track
// [I: the port's calibration is Enhanced Options' (GDALL-038); the panel's
// audio is answered with the time since start_audio].
class AudioLatencyPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "preload_audio" || msg == "stop_audio") return r = Value::integer(0), true;
        if (msg == "start_audio") return startMs_ = double(SDL_GetTicks()), r = Value::integer(0), true;
        if (msg == "get_audio_time") return r = Value::real(startMs_ > 0 ? float(double(SDL_GetTicks()) - startMs_) : 0.0f), true;
        return PanelObj::handleNative(in, msg, args, r);
    }

private:
    double startMs_ = 0;
};

// Rock Band 2's CalibrationPanel (calibration.dta CAL_AUTO_PANEL: cal_audio_panel,
// cal_visuals_panel ...) [C data: the messages and the panel's properties
// num_hits 32, cycle_time_ms 605, bottom_outliers 8, top_outliers 4]: start_test
// runs num_hits beats cycle_time_ms apart, a "click" on each for the audio test
// [I: the original's drum hit sample: needs research], and keeps when the player
// strums (Green / Up / Down); is_processing_input turns true once the beats are
// over; get_test_quality is true with enough presses, get_test_result the mean
// offset of the presses from their beats without the outliers, ms [I: the
// original's rule]. The countdown, the reps label and the needle are not drawn
// (needs research). GD09_CALPANEL_LEGACY=1: unhandled, as before.
class CalibrationPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        static const bool legacy = SDL_getenv("GD09_CALPANEL_LEGACY") != nullptr;
        if (legacy) return PanelObj::handleNative(in, msg, args, r);
        r = Value::integer(0);
        if (msg == "initialize_content") {
            // cal_auto.milo holds both tests: the audio one shows cal_audio.grp
            // and the speaker (audio_anim.grp), the video one cal_visuals.grp
            // (the needle meter) and visuals_anim.grp; the Calbert guitar's
            // pictures only for the hardware tests; the countdown, the reps
            // and the start bar not before a test (the original's AUDIO
            // CALIBRATION: title, text, CURRENT DELAY, speaker) [I: fa/sbs/nA_calibration].
            running_ = false;
            if (view) {
                const bool video = getProp(in, "is_video").truthy(), hw = getProp(in, "is_hardware").truthy();
                view->setShowing("cal_audio.grp", !video);
                view->setShowing("audio_anim.grp", !video);
                view->setShowing("cal_visuals.grp", video);
                view->setShowing("visuals_anim.grp", video);
                for (const char* g : {"cal_hardware.grp", "cal_hardware_darkness.grp", "cal_hardware_audio_illustration.grp", "cal_hardware_video_illustration.grp"})
                    view->setShowing(g, false);
                if (hw) view->setShowing(video ? "cal_hardware_video_illustration.grp" : "cal_hardware_audio_illustration.grp", true);
                for (const char* g : {"cal_countdown.lbl", "cal_reps.lbl", "start.grp", "prog_bar.grp"}) view->setShowing(g, false);
            }
            return true;
        }
        if (msg == "start_test") {
            hits_ = std::max(1, getProp(in, "num_hits").integerValue());
            cycle_ = std::max(100, getProp(in, "cycle_time_ms").integerValue());
            presses_.clear();
            startMs_ = double(SDL_GetTicks()) + kLeadMs;
            next_ = 0, running_ = true;
            if (view) view->setShowing("cal_reps.lbl", true);
            return true;
        }
        if (msg == "is_processing_input") return r = Value::integer(!running_ || double(SDL_GetTicks()) >= endMs() ? 1 : 0), true;
        // Audit 3 batch 4 (rules2 4): pass when the hits counted reach
        // num_hits - top - bottom and the kept samples spread less than
        // [max_slack] (75 ms); the result floor(mean of the kept + 0.5).
        // GD09_CALRULES_LEGACY=1: any kept sample passes, the plain mean.
        static const bool calRulesLegacy = SDL_getenv("GD09_CALRULES_LEGACY") != nullptr;
        if (msg == "get_test_quality") {
            const std::vector<double> o = offsets(in);
            if (calRulesLegacy) return r = Value::integer(!o.empty() ? 1 : 0), true;
            const int lo = std::max(0, getProp(in, "bottom_outliers").integerValue()), hi = std::max(0, getProp(in, "top_outliers").integerValue());
            const Value ms = getProp(in, "max_slack");
            const double slack = ms.isNumber() && ms.number() > 0 ? ms.number() : 75.0;
            const bool ok = !o.empty() && int(o.size()) + lo + hi >= hits_ - lo - hi && o.back() - o.front() < slack;  // the count before the drop
            return r = Value::integer(ok ? 1 : 0), true;
        }
        if (msg == "get_test_result") {
            const std::vector<double> o = offsets(in);
            double sum = 0;
            for (double x : o) sum += x;
            running_ = false;
            if (!calRulesLegacy) return r = Value::real(o.empty() ? 0.0f : float(std::floor(sum / double(o.size()) + 0.5))), true;
            return r = Value::real(o.empty() ? 0.0f : float(sum / double(o.size()))), true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        if (!running_) return;
        const double now = double(SDL_GetTicks());
        while (next_ < hits_ && now >= startMs_ + double(next_) * cycle_) {
            // Audit 3 rules 4 §8: the beat is the stream sfx/streams/sync_clap
            // (the hardware sensor test: sync_beep), one clap a cycle [C: the
            // streams; I: restarted on each beat, the [Q] of the rule].
            // GD09_CALCLAP_LEGACY=1: the synth's click.
            static const bool clapLegacy = SDL_getenv("GD09_CALCLAP_LEGACY") != nullptr;
            if (!getProp(ui.interp(), "is_video").truthy()) {
                const bool hw = getProp(ui.interp(), "is_hardware").truthy();
                if (clapLegacy || !ui.host().playVoice(hw ? "sfx/streams/sync_beep.mogg" : "sfx/streams/sync_clap.mogg", 0.0f))
                    ui.interp().send("synth", "play", {Value::symbol("click")}, false);
                if (SDL_getenv("GD09_SFXLOG")) SDL_Log("calibration beat %d: %s", next_, clapLegacy ? "click" : hw ? "sync_beep" : "sync_clap");
            }
            ++next_;
            // The beats left [I: the label's text format: needs research].
            if (view) view->setText("cal_reps.lbl", std::to_string(hits_ - next_));
        }
    }
    bool buttonDown(int button, int player) override {
        if (running_ && (button == kPad_X || button == kPad_DUp || button == kPad_DDown)) {
            presses_.push_back(double(SDL_GetTicks()));
            return true;
        }
        return PanelObj::buttonDown(button, player);
    }

private:
    static constexpr double kLeadMs = 1000;
    double endMs() const { return startMs_ + double(hits_) * cycle_ + double(cycle_) * 0.5; }
    std::vector<double> offsets(Interp& in) {
        std::vector<double> o;
        for (double t : presses_) {
            const double k = std::round((t - startMs_) / cycle_);
            if (k < 0 || k >= hits_) continue;
            o.push_back(t - (startMs_ + k * cycle_));
        }
        std::sort(o.begin(), o.end());
        const int lo = std::max(0, getProp(in, "bottom_outliers").integerValue()), hi = std::max(0, getProp(in, "top_outliers").integerValue());
        if (int(o.size()) <= lo + hi) return {};
        return std::vector<double>(o.begin() + lo, o.end() - hi);
    }
    std::vector<double> presses_;
    double startMs_ = 0;
    int hits_ = 32, cycle_ = 605, next_ = 0;
    bool running_ = false;
};

// OutfitGroupPanel group_select_panel (ui/shop.dta): init <outfit panel>
// lists the focused model's finishes in outfit.lst (the outfits that
// has_group_selection counts, RB 0x823E0700 [C]; the list's order the
// catalog's [I: RB's OutfitGroupPanel 0x8282AD38 not read]); X keeps the
// chosen finish for the outfit panel's confirm_outfit (the script then
// buys it through shop_confirm_screen or wears it).
class OutfitGroupPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        // RB2 shop.dta group_select_panel SELECT_MSG {$this is_loading}: the
        // panel's milo is loaded with the screen (the port loads it whole) [I].
        if (msg == "is_loading") return r = Value::integer(0), true;
        if (msg == "init") {
            props["outfit_panel"] = args.empty() ? Value::integer(0) : args[0];
            ScriptObject* op = args.empty() ? nullptr : args[0].object;
            model_ = op ? in.send(op, "focus_outfit", {}).str() : std::string();
            const std::string cat = op ? in.send(op, "focus_category", {}).str() : std::string();
            auto* c = op ? dynamic_cast<RbCharObj*>(in.send(op, "tour_char", {}).object) : nullptr;
            if (!list_ && gMeta) list_ = gMeta->own(std::make_unique<RbList>(name() + "_provider"));
            if (list_) {
                const std::vector<std::string> f = modelFinishes(ui, c ? c->d.gender : "male", cat, model_);
                list_->build = [f] { return f; };
                list_->label = [this](const std::string& o) {
                    const std::string l = ui.localize(o);
                    return l.empty() ? o : l;
                };
                list_->refresh();
                attach();
            }
            return r = Value::integer(0), true;
        }
        if (msg == "selected_outfit" || msg == "focus_outfit") return r = Value::symbol(selected()), true;
        return PanelObj::handleNative(in, msg, args, r);
    }
    void enter() override {
        PanelObj::enter();
        attach();
    }
    bool buttonDown(int button, int player) override {
        if (button == kPad_X && !model_.empty() && !selected().empty()) {
            gChosenFinish[model_] = selected();
            // The SELECT_MSG buys when {&& {! has_outfit} $cost}: RB's
            // script reads the $cost the outfit panel's handlers left (its
            // do's locals); the port's do restores them, so the model's
            // price is set here [I: RB's do semantics].
            const Value op = getProp(ui.interp(), "outfit_panel");
            const Value prov = op.object ? ui.interp().send(op.object, "focus_provider", {}) : Value::integer(0);
            ui.interp().var("cost") = prov.object ? ui.interp().send(prov.object, "cost", {Value::symbol(model_)}) : Value::integer(0);
        }
        return PanelObj::buttonDown(button, player);
    }

private:
    void attach() {
        if (ComponentObj* c = component("outfit.lst"); c && list_ && c->provider != list_) ui.interp().send(c, "set_provider", {Value::obj(list_)});
    }
    std::string selected() {
        ComponentObj* c = component("outfit.lst");
        return list_ ? list_->symbol(c ? c->selected : 0) : std::string();
    }
    RbList* list_ = nullptr;
    std::string model_;
};

// OutfitConfigPanel color_select_panel (ui/shop.dta): init <outfit panel>
// keeps the panel the confirm screen answers to [C data: the uses; I: no
// colour choice yet].
// A3-070 / A3-100: Rock Band 2's colour picker (color_select.milo: color.lst a
// BandSwatch, title.lbl; shop.dta enter sets the title from [color_idx]: 0
// CHOOSE MAIN COLOR, 1 CHOOSE DETAIL COLOR) [C data]. The swatches are the
// focused piece's palettes (its OutfitConfig: pieceColors); moving along them
// recolours the rocker (gShopTryOnColors, the preview); X on the main colour
// goes on to the detail colour when the piece has one, then to Purchase?
// (shop_confirm_screen) for a piece not owned that costs, else the piece is
// worn (confirm_outfit) [C data: shop.dta's conditions; I: the native order].
// Back drops the tried colours. GD09_SHOPCOLOR_LEGACY=1: the panel as before
// (init only; find_outfit_config '' so it is not reached).
class PaletteListObj : public ListProvider {
public:
    explicit PaletteListObj(const std::string& n) : ListProvider(n, "PaletteProvider") {}
    std::vector<std::array<float, 4>> colors;
    int numData() override { return int(colors.size()); }
    std::string symbol(int i) override { return std::to_string(i); }
    void rows(std::vector<gfx::UiView::ListRow>& out, int sel, int& selRow) override {
        out.assign(colors.size(), {});
        for (size_t i = 0; i < colors.size(); ++i) {
            out[i].mats["color.mesh"] = "*";
            out[i].tints["color.mesh"] = {colors[i][0], colors[i][1], colors[i][2]};
        }
        selRow = sel;
    }
};

class OutfitConfigPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "init") return props["outfit_panel"] = args.empty() ? Value::integer(0) : args[0], props["color_idx"] = Value::integer(0), true;
        if (msg == "clear") return props["color_idx"] = Value::integer(0), true;
        if (msg == "store" || msg == "undo") return true;
        return PanelObj::handleNative(in, msg, args, r);
    }
    void enter() override {
        static const bool legacy = SDL_getenv("GD09_SHOPCOLOR_LEGACY") != nullptr;
        if (!legacy) setup(true);
        PanelObj::enter();
        if (!legacy) fill();
    }
    bool buttonDown(int button, int player) override {
        static const bool legacy = SDL_getenv("GD09_SHOPCOLOR_LEGACY") != nullptr;
        if (legacy || !list_) return PanelObj::buttonDown(button, player);
        if (button == kPad_X) {
            Interp& in = ui.interp();
            ui.interp().send("synth", "play", {Value::symbol("button_select")}, false);
            if (idx() == 0 && !pc_.secondary.empty()) {
                props["color_idx"] = Value::integer(1);
                ui.callScript(this, "enter");  // the title: CHOOSE DETAIL COLOR
                fill();
                return true;
            }
            ScriptObject* op = getProp(in, "outfit_panel").object;
            ScriptObject* ch = op ? in.send(op, "tour_char", {}).object : nullptr;
            ScriptObject* prov = op ? in.send(op, "focus_provider", {}).object : nullptr;
            const std::string sel = op ? in.send(op, "focus_outfit", {}).str() : std::string();
            const bool has = ch && in.send(ch, "has_outfit", {Value::symbol(cat_), Value::symbol(sel)}).truthy();
            const int cost = prov ? in.send(prov, "cost", {Value::symbol(sel)}).integerValue() : 0;
            if (!has && cost > 0) {
                in.send("ui", "goto_screen", {Value::symbol("shop_confirm_screen")});
            } else {
                in.send("ui", "pop_screen", {});
                if (op) in.send(op, "confirm_outfit", {});
            }
            return true;
        }
        if (button == kPad_Tri) gShopTryOnColors.erase(cat_);  // back: the tried colours dropped
        const bool r = PanelObj::buttonDown(button, player);
        track();
        return r;
    }

private:
    int idx() { return getProp(ui.interp(), "color_idx").integerValue(); }
    // The piece and its palettes; the main colour skipped when the piece has
    // only a detail one [I].
    void setup(bool fromEnter) {
        Interp& in = ui.interp();
        ScriptObject* op = getProp(in, "outfit_panel").object;
        cat_ = op ? in.send(op, "focus_category", {}).str() : std::string();
        const std::string piece = op ? in.send(op, "focus_piece", {}).str() : std::string();
        auto* c = op ? dynamic_cast<RbCharObj*>(in.send(op, "tour_char", {}).object) : nullptr;
        pc_ = c ? pieceColors(ui, c->d.gender, cat_, piece) : PieceColors{};
        worn_ = c && c->d.outfit.count(cat_) && c->d.outfit[cat_] == piece && c->d.colors.count(cat_) ? c->d.colors[cat_] : std::pair<int, int>{-1, -1};
        if (fromEnter && idx() == 0 && pc_.primary.empty() && !pc_.secondary.empty()) props["color_idx"] = Value::integer(1);
    }
    void fill() {
        if (!list_ && gMeta) list_ = gMeta->own(std::make_unique<PaletteListObj>(name() + "_palette"));
        if (!list_) return;
        const bool second = idx() != 0;
        const std::string pal = second ? pc_.secondary : pc_.primary;
        const auto* cols = paletteColors(ui, pal);
        list_->colors = cols ? *cols : std::vector<std::array<float, 4>>{};
        auto it = gShopTryOnColors.find(cat_);
        std::pair<int, int> cur = it != gShopTryOnColors.end() ? it->second : worn_;
        if (cur.first < 0) cur.first = pc_.defPrimary;
        if (cur.second < 0) cur.second = pc_.defSecondary;
        gShopTryOnColors[cat_] = cur;
        const int sel = std::clamp(second ? cur.second : cur.first, 0, std::max(0, list_->numData() - 1));
        if (ComponentObj* lst = component("color.lst")) {
            ui.interp().send(lst, "set_provider", {Value::obj(list_)});
            ui.interp().send(lst, "set_selected", {Value::integer(sel)});
        }
        if (SDL_getenv("GD09_UILOG")) SDL_Log("shop color %s: %s %s, %d swatches, at %d", cat_.c_str(), second ? "detail" : "main", pal.c_str(), list_->numData(), sel);
    }
    // The swatch under the cursor tried on.
    void track() {
        ComponentObj* lst = component("color.lst");
        if (!lst || !list_ || list_->numData() == 0) return;
        auto& cur = gShopTryOnColors[cat_];
        (idx() != 0 ? cur.second : cur.first) = lst->selected;
    }
    PaletteListObj* list_ = nullptr;
    PieceColors pc_;
    std::string cat_;
    std::pair<int, int> worn_{-1, -1};
};

// GD09-124: CharProfilePanel (tour_char_profile_panel, ui/tour_solo.dta /
// tour_band_sel.dta; its handler RB 0x82841A00 answers get_band_count,
// get_char_band_provider, get_money, get_gamertag, get_instrument_icon ...)
// [C: the messages; I: the answers from the port's profile]. The port had
// none of them: the character profile screen showed "kDataUnhandled" as the
// name and no cash, quote or instrument. set_char picks the character;
// get_char_band_provider lists the profile's bands it is a member of;
// get_top_five_provider its five best-scored songs [I]; get_gamertag the
// player's intro name (no Xbox Live gamertag in the port) [I].
// GD09_CHARPROFILE_LEGACY=1: the earlier panel (none answered).
class CharProfilePanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        static const bool legacy = SDL_getenv("GD09_CHARPROFILE_LEGACY") != nullptr;
        if (legacy || !gMeta) return PanelObj::handleNative(in, msg, args, r);
        gMeta->ensure();
        r = Value::integer(0);
        RbCharObj* c = dynamic_cast<RbCharObj*>(char_);
        if (msg == "set_char") return char_ = args.empty() ? nullptr : in.evalValue(args[0]).object, true;
        if (msg == "is_local") return r = Value::integer(1), true;
        if (msg == "get_char_name") return r = Value::string(c ? c->d.name : std::string()), true;
        if (msg == "get_money") return r = Value::integer(c ? c->d.money : 0), true;
        if (msg == "get_motto") return r = Value::string(c && !c->d.motto.empty() ? c->d.motto : gMeta->localizeOr("band_profile_default_motto")), true;
        if (msg == "set_motto") return c ? (c->d.motto = args.empty() ? std::string() : in.evalValue(args[0]).str(), gMeta->save(), true) : true;
        if (msg == "get_instrument_icon") return char_ ? (r = in.send(char_, "instrument_icon", {}), true) : true;
        if (msg == "get_gamertag") {
            const int pn = getProp(in, "profile_player_num").integerValue();
            const Value cfg = in.send("gamecfg", "get_player_config", {Value::integer(std::clamp(pn, 0, 3))});
            return r = cfg.object ? in.send(cfg.object, "intro_name", {}) : Value::string(""), true;
        }
        if (msg == "get_band_count") return r = Value::integer(int(bandsOf(c).size())), true;
        if (msg == "get_char_band_provider") {
            if (!bands_) {
                bands_ = gMeta->own(std::make_unique<RbList>("char_profile_band_provider"));
                bands_->build = [this] { return bandsOf(dynamic_cast<RbCharObj*>(char_)); };
                bands_->label = [](const std::string& b) {
                    for (RbBandObj* x : gMeta->bands)
                        if (x->name() == b) return x->d.name;
                    return b;
                };
            }
            bands_->refresh();
            return r = Value::obj(bands_), true;
        }
        if (msg == "get_top_five_provider") {
            if (!top_) {
                top_ = gMeta->own(std::make_unique<RbList>("char_profile_top_five_provider"));
                top_->build = [this] {
                    std::vector<std::pair<int, std::string>> v;
                    if (auto* ch = dynamic_cast<RbCharObj*>(char_))
                        for (const auto& [k, sc] : ch->d.songScores) v.emplace_back(-sc, k.substr(k.find(':') + 1));
                    std::sort(v.begin(), v.end());
                    std::vector<std::string> out;
                    for (const auto& [sc, id] : v)
                        if (out.size() < 5 && std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
                    return out;
                };
                top_->label = [](const std::string& id) { return gMeta->songName(id); };
            }
            top_->refresh();
            return r = Value::obj(top_), true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }

private:
    static std::vector<std::string> bandsOf(const RbCharObj* c) {
        std::vector<std::string> v;
        if (c)
            for (RbBandObj* b : gMeta->bands)
                if (std::find(b->d.members.begin(), b->d.members.end(), c->d.name) != b->d.members.end()) v.push_back(b->name());
        return v;
    }
    ScriptObject* char_ = nullptr;
    RbList* bands_ = nullptr;
    RbList* top_ = nullptr;
};

// A number with thousands separators (RB 0x82280D60's score text) [I: the separator].
std::string fmtThousands(int n) {
    std::string d = std::to_string(std::abs(n)), out;
    for (size_t i = 0; i < d.size(); ++i) {
        if (i && (d.size() - i) % 3 == 0) out += ',';
        out += d[i];
    }
    return (n < 0 ? "-" : "") + out;
}

// GD09-124: BandProfilePanel (tour_band_profile_panel, ui/tour_band.dta;
// its handler RB 0x828388C0) [C: the messages, the strings' tokens; I: the
// answers from the port's band]: the name, "Formed on <day> <month> <year>"
// (band_profile_formed_date_fmt, RB 0x82838658), "in <hometown>"
// (band_profile_hometown_fmt, RB 0x828386D0), the fans (tour_band_fans),
// the world fame (RB 0x828382C0: the score text), the quote, the members.
// GD09_BANDPROFILE_LEGACY=1: none answered ("kDataUnhandled" everywhere).
class BandProfilePanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        static const bool legacy = SDL_getenv("GD09_BANDPROFILE_LEGACY") != nullptr;
        if (legacy || !gMeta) return PanelObj::handleNative(in, msg, args, r);
        gMeta->ensure();
        r = Value::integer(0);
        RbBandObj* b = dynamic_cast<RbBandObj*>(band_);
        RbMeta& m = *gMeta;
        if (msg == "set_band") return band_ = args.empty() ? nullptr : in.evalValue(args[0]).object, true;
        // C26: Rock Band 2's band profile (ui/tour/tour.dta tour_profile_panel,
        // the band hub's bottom bar: band_name.btn, rating.pdiff,
        // career_score.lbl) [C data: the messages]: the tour's band; its
        // lists (lineup, stand-ins, top songs, battles) empty [I: not yet].
        if (m.data.rb2) {
            // A3-073 / A3-074 (rules2 8.3): the band shown is the one set
            // (VIEW PROFILE on the band select screen), else the tour's; the
            // tab focused (summary / roster / stats / battle_history) shows
            // its page group <tab>.grp and select_<tab>.grp, runs its
            // (on_focus) and takes its (helpbar). GD09_BANDPROFILE_TABS_LEGACY=1:
            // the tour's band, summary, no pages.
            if (!tabsLegacy()) {
                if (msg == "set_band_data") return band_ = args.empty() ? nullptr : in.evalValue(args[0]).object, true;
                if (msg == "update_tab_focus") return tab_.clear(), updateTabs(), true;
                if (msg == "current_tab") return updateTabs(), r = Value::symbol(tab_.empty() ? "summary" : tab_), true;
                if (msg == "displaying_tour_band") {
                    ScriptObject* tb = in.send("tour", "band", {}, false).object;
                    return r = Value::integer(!band_ || band_ == tb ? 1 : 0), true;
                }
            }
            if (msg == "get_band_data") {
                if (band_ && !tabsLegacy()) return r = Value::obj(band_), true;
                ScriptObject* tb = in.send("tour", "band", {}).object;
                return r = tb ? Value::obj(tb) : Value::integer(0), true;
            }
            if (msg == "current_tab") return r = Value::symbol("summary"), true;
            if (msg == "displaying_tour_band") return r = Value::integer(1), true;
            if (msg == "has_battle_data" || msg == "has_selectable_battle_data" || msg == "is_roster_selectable") return r = Value::integer(0), true;
            if (msg == "refresh_tab" || msg == "set_roster_helpbar") return true;
            if (msg == "get_lineup_provider" || msg == "get_standin_provider" || msg == "get_top_songs_provider" || msg == "get_battle_history_provider" ||
                msg == "get_standin_char_provider") {
                RbList*& l = rb2Lists_[msg];
                // Audit 3 rules 4 §7 (A3-073): lineup.lst lists the band's
                // members (init_from_band <band>: the lineup provider's rows,
                // each the member's name) [C script; I: the row's other
                // labels]. GD09_PROFILE_LINEUP_LEGACY=1: empty.
                static const bool lineupLegacy = SDL_getenv("GD09_PROFILE_LINEUP_LEGACY") != nullptr;
                if (!l && msg == "get_lineup_provider" && !lineupLegacy) {
                    l = m.own(std::make_unique<RbList>(name() + "_" + msg));
                    auto* bandOf = &lineupBand_;
                    l->build = [bandOf] {
                        std::vector<std::string> v;
                        if (auto* bb = dynamic_cast<RbBandObj*>(*bandOf))
                            for (const std::string& n : bb->d.members) v.push_back(n);
                        return v;
                    };
                    // Audit 3 rules 5 §3.2: each row's char_name (the member's
                    // character), user_name (the member's user name), icon
                    // (the instrument code: 0 none, 1 G, 2 D, 3 V), status
                    // (empty for a regular member, else band_profile_sub "Sub",
                    // with black_bar.mesh) [C]. The port's members are the
                    // local regular members with no instrument code and no
                    // stored user name (the original's capture: "Ady" alone):
                    // char_name only. GD09_PROFILE_ROWS_LEGACY=1: as before.
                    static const bool rowsLegacy = SDL_getenv("GD09_PROFILE_ROWS_LEGACY") != nullptr;
                    l->texts = [](const std::string& n, gfx::UiView::ListRow& row) {
                        row.texts["char_name.lbl"] = n;
                        if (!rowsLegacy) row.texts["user_name.lbl"] = "", row.texts["icon.lbl"] = "", row.texts["status.lbl"] = "";
                    };
                    l->extra = [bandOf, l](Interp& i2, const std::string& x, std::vector<Value>& a, Value& rr) {
                        if (x == "init_from_band") {
                            *bandOf = a.empty() ? nullptr : i2.evalValue(a[0]).object;
                            l->refresh();
                            return rr = Value::integer(0), true;
                        }
                        return false;
                    };
                }
                // Audit 3 rules 5 §3.1 (A3-073): top_songs.lst, the band's top 5
                // songs, highest score first [C: init_from_band; I: the order]:
                // name.lbl the title (the stored id when the library lacks it,
                // else unknown_song), score.lbl with "," every 3 digits; none:
                // one row tour_profile_no_songs_played, score blank. §3.2: the
                // stand-ins box's four "No Stand-In" rows
                // (band_profile_choose_standin) with the instrument icons
                // (guitar, drums, vocals, bass) [M prof.jpg; C data: the
                // locale]. GD09_PROFILE_ROWS_LEGACY=1: both empty.
                static const bool profRowsLegacy = SDL_getenv("GD09_PROFILE_ROWS_LEGACY") != nullptr;
                if (!l && msg == "get_top_songs_provider" && !profRowsLegacy) {
                    l = m.own(std::make_unique<RbList>(name() + "_" + msg));
                    auto* bandOf = &topSongsBand_;
                    l->build = [bandOf] {
                        std::vector<std::pair<int, std::string>> v;
                        if (auto* bb = dynamic_cast<RbBandObj*>(*bandOf))
                            for (const auto& [id, sc] : bb->d.songScores) v.push_back({sc, id});
                        std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
                        std::vector<std::string> out;
                        for (size_t i = 0; i < v.size() && i < 5; ++i) out.push_back(v[i].second);
                        if (out.empty()) out.push_back("@none");
                        return out;
                    };
                    l->texts = [&m, bandOf](const std::string& id, gfx::UiView::ListRow& row) {
                        row.texts.erase("list.lbl");
                        if (id == "@none") {
                            row.texts["name.lbl"] = m.localizeOr("tour_profile_no_songs_played"), row.texts["score.lbl"] = "";
                            return;
                        }
                        std::string n = m.songName(id);
                        if (n.empty()) n = id.empty() ? m.localizeOr("unknown_song") : id;
                        row.texts["name.lbl"] = n;
                        int sc = 0;
                        if (auto* bb = dynamic_cast<RbBandObj*>(*bandOf))
                            if (auto it = bb->d.songScores.find(id); it != bb->d.songScores.end()) sc = it->second;
                        row.texts["score.lbl"] = fmtThousands(sc);
                    };
                    l->label = [&m](const std::string& id) { return id == "@none" ? m.localizeOr("tour_profile_no_songs_played") : m.songName(id); };
                    l->extra = [bandOf, l](Interp& i2, const std::string& x, std::vector<Value>& a, Value& rr) {
                        if (x == "init_from_band") {
                            *bandOf = a.empty() ? nullptr : i2.evalValue(a[0]).object;
                            l->refresh();
                            return rr = Value::integer(0), true;
                        }
                        return false;
                    };
                }
                if (!l && msg == "get_standin_provider" && !profRowsLegacy) {
                    l = m.own(std::make_unique<RbList>(name() + "_" + msg));
                    l->build = [] { return std::vector<std::string>{"G", "D", "V", "B"}; };
                    l->texts = [&m](const std::string& icon, gfx::UiView::ListRow& row) {
                        row.texts.erase("list.lbl");
                        row.texts["icon.lbl"] = icon, row.texts["char_name.lbl"] = m.localizeOr("band_profile_choose_standin");
                    };
                    l->label = [&m](const std::string&) { return m.localizeOr("band_profile_choose_standin"); };
                    l->extra = [](Interp&, const std::string& x, std::vector<Value>&, Value& rr) {
                        if (x == "init_from_band") return rr = Value::integer(0), true;
                        if (x == "is_absent" || x == "is_band_member") return rr = Value::integer(0), true;
                        return false;
                    };
                }
                if (!l) {
                    l = m.own(std::make_unique<RbList>(name() + "_" + msg));
                    l->build = [] { return std::vector<std::string>{}; };
                    l->extra = [](Interp&, const std::string& x, std::vector<Value>&, Value& rr) {
                        if (x == "init_from_band" || x == "get_battle_id_pos") return rr = Value::integer(0), true;
                        return false;
                    };
                }
                return r = Value::obj(l), true;
            }
        }
        if (!b) return PanelObj::handleNative(in, msg, args, r);
        if (msg == "get_band_name") return r = Value::string(b->d.name), true;
        if (msg == "set_band_name") return b->d.name = args.empty() ? b->d.name : in.evalValue(args[0]).str(), m.save(), true;
        if (msg == "get_motto") return r = Value::string(b->d.motto.empty() ? m.localizeOr("band_profile_default_motto") : b->d.motto), true;
        if (msg == "set_motto") return b->d.motto = args.empty() ? std::string() : in.evalValue(args[0]).str(), m.save(), true;
        if (msg == "get_create_date_string") {
            static const char* const kMonths[] = {"january", "february", "march", "april", "may", "june",
                                                  "july", "august", "september", "october", "november", "december"};
            if (!b->d.created[0]) return r = Value::string(""), true;
            char buf[160];
            std::snprintf(buf, sizeof buf, m.localizeOr("band_profile_formed_date_fmt").c_str(), b->d.created[2],
                          m.localizeOr(std::string("month_") + kMonths[std::clamp(b->d.created[1], 1, 12) - 1]).c_str(), b->d.created[0]);
            return r = Value::string(buf), true;
        }
        if (msg == "get_hometown_string") {
            char buf[160];
            std::snprintf(buf, sizeof buf, m.localizeOr("band_profile_hometown_fmt").c_str(), m.localizeOr(b->d.hometown).c_str());
            return r = Value::string(buf), true;
        }
        if (msg == "get_fans_string") {
            char buf[160];
            std::snprintf(buf, sizeof buf, m.localizeOr("tour_band_fans").c_str(), fmtThousands(b->d.fans).c_str());
            return r = Value::string(buf), true;
        }
        if (msg == "get_fame_string") return r = Value::string(fmtThousands(m.bandFame(*b, ""))), true;
        if (msg == "get_logo_patch") return true;
        if (msg == "get_member_provider" || msg == "get_top_five_provider") {
            RbList*& l = msg == "get_member_provider" ? members_ : top_;
            if (!l) {
                l = m.own(std::make_unique<RbList>(msg == "get_member_provider" ? "band_profile_member_provider" : "band_profile_top_five_provider"));
                if (msg == "get_member_provider") l->build = [this] {
                    auto* bb = dynamic_cast<RbBandObj*>(band_);
                    return bb ? bb->d.members : std::vector<std::string>{};
                };
                else {
                    // The band's songs played (its record of played songs) [I: RB's top five by score].
                    l->build = [this] {
                        std::vector<std::string> v;
                        if (auto* bb = dynamic_cast<RbBandObj*>(band_))
                            for (const std::string& s : bb->d.played)
                                if (v.size() < 5) v.push_back(s);
                        return v;
                    };
                    l->label = [](const std::string& id) { return gMeta->songName(id); };
                }
            }
            l->refresh();
            return r = Value::obj(l), true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }

    void enter() override {
        PanelObj::enter();
        tab_.clear();
    }
    void exit() override {
        PanelObj::exit();
        // The band select's VIEW PROFILE band is for that visit only.
        if (!tabsLegacy() && ui.interp().findObject("tour") && !ui.interp().send("tour", "band", {}, false).object) band_ = nullptr;
    }
    void poll(double dtMs) override {
        PanelObj::poll(dtMs);
        if (!tabsLegacy() && gMeta && gMeta->data.rb2) updateTabs();
    }

private:
    ScriptObject* lineupBand_ = nullptr;
    ScriptObject* topSongsBand_ = nullptr;
    static bool tabsLegacy() {
        static const bool l = SDL_getenv("GD09_BANDPROFILE_TABS_LEGACY") != nullptr;
        return l;
    }
    // The tab whose button has the focus (a page's own component keeps the tab).
    void updateTabs() {
        static const char* const kTabs[] = {"summary", "roster", "stats", "battle_history"};
        std::string now = tab_.empty() ? "summary" : tab_;
        for (const char* t : kTabs)
            if (focus == std::string(t) + ".btn") now = t;
        if (now == tab_ || !view) return;
        tab_ = now;
        for (const char* t : kTabs) {
            view->setShowing(std::string(t) + ".grp", tab_ == t);
            view->setShowing(std::string("select_") + t + ".grp", tab_ == t);
        }
        // The tab's (on_focus) and (helpbar) from the panel's (tabs ...).
        const DataNode* tabs = handler("tabs");
        const DataNode* tab = tabs ? tabs->find(tab_) : nullptr;
        if (!tab) return;
        Interp& in = ui.interp();
        const Value saved = in.var("this");
        in.var("this") = Value::obj(this);
        try {
            if (const DataNode* hb = tab->find("helpbar"); hb && hb->children.size() > 1) {
                const Value cfg = hb->children[1].type == DataNode::Type::Command ? in.eval(hb->children[1]) : in.toValue(hb->children[1]);
                in.send("helpbar", "set_config", {cfg}, false);
            }
            if (const DataNode* f = tab->find("on_focus"))
                for (size_t i = 1; i < f->children.size(); ++i) in.eval(f->children[i]);
        } catch (const std::exception& e) {
            ui.logOnce(std::string("band profile tab: ") + e.what());
        }
        in.var("this") = saved;
    }
    ScriptObject* band_ = nullptr;
    RbList* members_ = nullptr;
    RbList* top_ = nullptr;
    std::map<std::string, RbList*> rb2Lists_;
    std::string tab_;
};

// GD09-124: BandLineupPanel (tour_band_lineup_panel, ui/tour_band_sel.dta)
// [C: the messages and get_row's (leader instrument_icon name status sub)
// as the script reads it, kMetaLineup* (macros.dta); I: the rows from the
// port's band]: a row per member of the band (the profile's character
// names), the leader the session leader's character, Playing when the
// member's character is in the session, else Absent; Empty after the
// members. GD09_BANDPROFILE_LEGACY=1: none answered (no rows).
class BandLineupPanelObj : public PanelObj {
public:
    using PanelObj::PanelObj;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        static const bool legacy = SDL_getenv("GD09_BANDPROFILE_LEGACY") != nullptr;
        if (legacy || !gMeta) return PanelObj::handleNative(in, msg, args, r);
        gMeta->ensure();
        r = Value::integer(0);
        if (msg == "build_resolution_list") return true;
        if (msg == "get_row") {
            const int i = args.empty() ? 0 : in.evalValue(args[0]).integerValue();
            RbBandObj* b = gMeta->bandPerf();
            std::vector<Value> row{Value::integer(0), Value::string(""), Value::string(""), Value::integer(0), Value::string("")};
            if (b && i >= 0 && i < int(b->d.members.size())) {
                const std::string& name = b->d.members[size_t(i)];
                RbCharObj* c = gMeta->charNamed(name);
                const Session& s = ui.session();
                bool playing = false, leader = false;
                const int lead = gameCfgValue(ui, "leader_num").integerValue();
                for (int p = 0; p < 4; ++p) {
                    if (!s.joined(p) || !c || s.players[size_t(p)].character != c->name()) continue;
                    playing = true;
                    leader |= p == lead;
                }
                row[0] = Value::integer(leader ? 1 : 0);
                row[1] = c ? in.send(c, "instrument_icon", {}) : Value::string("");
                row[2] = Value::string(name);
                row[3] = Value::integer(playing ? 1 : 2);  // kMetaLineupPlaying / kMetaLineupOffline
            }
            return r = Value::list(row), true;
        }
        return PanelObj::handleNative(in, msg, args, r);
    }
};

// C26: Rock Band 2's band lobby (MatchmakingScreen matchmaking_screen,
// ui/matchmaking/matchmaking.dta over matchmaking.milo: slot0..slot3, each
// a copy of matchmaking_player.milo) [C data: the slots (COOP_SLOTS_ORDER:
// guitar drum vocals guitar), the states (options: remote_only no_instrument
// sign_in guest_not_first join choose_part choose_char ready), each state's
// group (type: ui_join join.grp ...), the callbacks (on_user_joined,
// on_choose_char_create_new, on_state_changed, update_top / update_bottom /
// update_names / update_instrument_icons / update_join_icons,
// on_start, lock_step_complete); the original's lobby: 07_after_owner (Join
// over the guitar slot, Connect Controller over the others, the profile's
// tag box over slot 1), 08_after_join (CHOOSE CHARACTER, [Create New]),
// 15_after_yes (the rocker in slot 1, "PRESS START TO CONTINUE")]. The
// rules [I: RB2's MatchmakingScreen code not read]: a slot is join while a
// local pad of its instrument is free (one slot per pad, the first of the
// kind), else no_instrument; a joined player chooses a character (its
// profile's, or a new one through the rocker maker), then is ready; Start
// (Enter on the keyboard, which has no Start) once every joined player is
// ready runs on_start; Back leaves a slot's state for the one before, and
// with nobody joined goes to the screen's (back ...).
class MatchmakingScreenObj : public ScreenObj, public SlotScreenHooks {
public:
    MatchmakingScreenObj(UiManager& u, const std::string& name, const std::string& cls) : ScreenObj(u, name, cls) {}

    void nativeEnter() override {
        // matchmaking.dta enter: {gamecfg set_joining_allowed TRUE}: the lobby's session.
        ui.interp().send("game", "set_joining_allowed", {Value::integer(1)}, false);
    }
    void nativeEntered() override {
        for (auto& sl : ui.playerSlots()) apply(*sl);
        ui.updateHelpbar();
    }

    bool routeNative(const std::string& msg, std::vector<Value>& /*args*/, Value& r) override {
        // Beatles (matchmaking.dta update_start_banner): {matchmaking_screen
        // all_ready}: enough players joined and none still choosing [I: the rule].
        if (msg == "all_ready") {
            bool choosing = false, any = false;
            for (auto& sl : ui.playerSlots()) {
                const std::string st = state(*sl);
                choosing |= st == "choose_char" || st == "choose_part";
                any |= st == "ready";
            }
            return r = Value::integer(any && !choosing && enoughPlayers() ? 1 : 0), true;
        }
        if (msg == "native_helpbar") {
            auto item = [](const char* slot, const char* token) { return Value::list({Value::symbol(slot), Value::symbol(token)}); };
            bool anyReady = false, choosing = false;
            for (auto& sl : ui.playerSlots()) {
                const std::string st = state(*sl);
                anyReady |= st == "ready", choosing |= st == "choose_char" || st == "choose_part";
            }
            if (anyReady && !choosing && enoughPlayers()) r = Value::list({item("cancel", "helpbar_back"), item("start", "matchmaking_pressstart")});
            else r = Value::list({item("cancel", "helpbar_back"), item("confirm", "helpbar_select")});
            // Card C6: with a player in, BACK's no-fail toggle (toggle_no_fail_off
            // while it is on, _on while off) [C data: the locale tokens; the
            // reference's 15_join_nofail: "BACK: TURN NO-FAIL MODE OFF" at the
            // right]. GD09_NOFAILBACK_LEGACY=1: not listed.
            // C15: only in quick play: matchmaking.dta shows no_fail.grp only
            // {gamemode in_mode qp_coop} [C data]; the story lobby has no
            // hint (xref2 35/36; audit a2 D15). GD09_STORYNOFAIL_LEGACY=1: every mode.
            if (anyReady && noChars() && !SDL_getenv("GD09_NOFAILBACK_LEGACY") && noFailMode()) {
                const bool on = ui.interp().send("meta_performer", "is_no_fail_active", {}, false).truthy();
                if (r.type == Value::Type::Array && r.array) r.array->push_back(item("view_modify", on ? "toggle_no_fail_off" : "toggle_no_fail_on"));
            }
            return true;
        }
        return false;
    }

    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        if (msg == "all_ready" && routeNative(msg, args, r)) return true;
        // Beatles (matchmaking.dta on_start): {$this start_continue_lock}: the
        // session's lock step; local only, it is released at once with success
        // (releasing_lock_step TRUE) [C data: the handler; I: no network].
        if (msg == "start_continue_lock") {
            in.send("gamecfg", "set_joining_allowed", {Value::integer(0)}, false);
            ui.callScript(this, "releasing_lock_step", {Value::integer(1)});
            return r = Value::integer(0), true;
        }
        return ScreenObj::handleNative(in, msg, args, r);
    }

    bool slotMessage(PlayerSlotObj& sl, const std::string& msg, std::vector<Value>& args, Value& r) override {
        Interp& in = ui.interp();
        if (msg == "update") return apply(sl), ui.updateHelpbar(), r = Value::integer(0), true;
        if (msg == "current_option" || msg == "option") return r = Value::symbol(state(sl)), true;
        if (msg == "show_char") return r = Value::integer(state(sl) == "ready" ? 1 : 0), true;
        if (msg == "is_ready") {
            const std::string st = state(sl);
            return r = Value::integer(st == "choose_char" || st == "choose_part" ? 0 : 1), true;
        }
        if (msg == "allow_button_msg") {
            const int p = args.empty() ? -1 : args[0].integerValue();
            return r = Value::integer(freeSlotFor(p) == &sl ? 1 : 0), true;
        }
        if (msg == "is_local") return r = Value::integer(1), true;
        if (msg == "is_user_state") {
            const std::string st = args.empty() ? std::string() : args[0].str();
            return r = Value::integer(st == "choose_part" || st == "choose_char" || st == "ready" ? 1 : 0), true;
        }
        if (msg == "get_user_num") return r = Value::integer(sl.playerNum()), true;
        if (msg == "load_char_from_list" || msg == "preserve_last_button" || msg == "verify_controller_types") return r = Value::integer(0), true;
        if (msg == "component_select") {
            auto* c = args.empty() ? nullptr : dynamic_cast<ComponentObj*>(args[0].object);
            if (!c || c->name() != "char.lst" || state(sl) != "choose_char") return false;
            const std::string sym = in.send(c, "selected_sym", {}).str();
            if (sym == "create_new") {
                ui.callScript(&sl, "on_choose_char_create_new");
                return r = Value::integer(1), true;
            }
            if (sym.rfind("hdr:", 0) == 0) return r = Value::integer(1), true;  // a section header
            ScriptObject* ch = in.findObject(sym);
            if (sym == "prefab" || sym.rfind("pf:", 0) == 0) {  // C60: the instrument's premade rocker
                const int k = ui.host().controllerType(sl.playerNum());
                ch = in.findObject(std::string("prefab_") + (k == 0 ? "drum" : k == 2 ? "vocals" : "guitar"));
                // A3-112: the session musician picked by name; (random) the pick by slot.
                if (sym == "prefab") Band::rbChosenPrefab().erase(sl.playerNum());
                else Band::rbChosenPrefab()[sl.playerNum()] = sym.substr(3);
            }
            if (ch) {
                const Value cfg = in.send("game", "get_player_config", {Value::integer(sl.playerNum())});
                if (cfg.object) in.send(cfg.object, "set_char", {Value::obj(ch)});
                change(sl, "choose_char", "ready");
            }
            return r = Value::integer(1), true;
        }
        if (msg != "button_down") return false;
        const int button = UiManager::buttonArgRaw(args);
        const int player = UiManager::buttonArgPlayer(args);
        const std::string st = state(sl);
        if (button == kPad_Tri) {
            if (st == "choose_char" || st == "choose_part") {
                in.send("session_mgr", "remove_local_player", {Value::integer(sl.playerNum())});
                Session& s = ui.session();
                if (player >= 0 && player < 4) s.players[size_t(player)].slot = -1;
                change(sl, st, "join");
                return r = Value::integer(1), true;
            }
            if (st == "ready" && noChars()) {  // Beatles: back out of the band
                in.send("session_mgr", "remove_local_player", {Value::integer(sl.playerNum())});
                if (player >= 0 && player < 4) ui.session().players[size_t(player)].slot = -1;
                change(sl, st, "join");
                return r = Value::integer(1), true;
            }
            if (st == "ready") {
                const Value cfg = in.send("game", "get_player_config", {Value::integer(sl.playerNum())});
                if (cfg.object) in.send(cfg.object, "set_char", {Value::integer(0)});
                if (player >= 0 && player < 4) ui.session().players[size_t(player)].hasChar = false;
                change(sl, st, "choose_char");
                return r = Value::integer(1), true;
            }
            for (auto& o : ui.playerSlots())
                if (o.get() != &sl && state(*o) != "join" && state(*o) != "no_instrument") return r = Value::integer(1), true;
            ScreenObj::nativeButtonDown(kPad_Tri, player);
            return r = Value::integer(1), true;
        }
        // Card C6: the Beatles' lobby: BACK (kPad_Select) on a joined slot
        // toggles no-fail (meta_performer use_no_fail; matchmaking.dta
        // update_no_fail: the banner's enable / disable triggers and text)
        // [C data: the handlers, toggle_no_fail_on / _off; I: the button's
        // owner]. GD09_NOFAILBACK_LEGACY=1: not handled.
        if (button == kPad_Select && st == "ready" && noChars() && !SDL_getenv("GD09_NOFAILBACK_LEGACY") && noFailMode()) {
            const bool on = in.send("meta_performer", "is_no_fail_active", {}, false).truthy();
            in.send("meta_performer", "use_no_fail", {Value::integer(on ? 0 : 1)}, false);
            if (ScriptObject* mp = in.findObject("matchmaking_panel")) ui.callScript(mp, "update_no_fail", {});
            ui.updateHelpbar();
            return r = Value::integer(1), true;
        }
        if (button == kPad_X && st == "join") {
            in.send("gamecfg", "set_player_slot_num", {Value::integer(player), Value::integer(sl.props["slot_num"].integerValue())}, false);
            ui.session().players[size_t(std::clamp(player, 0, 3))].controllerType = ui.host().controllerType(player);
            const Value user = in.send("game", "get_player_config", {Value::integer(player)});
            ui.callScript(&sl, "on_user_joined", {user});
            change(sl, "join", ui.session().joined(player) ? (noChars() ? "ready" : "choose_char") : "join");
            return r = Value::integer(1), true;
        }
        if ((button == kPad_Start || button == kPad_X) && st == "ready") {
            for (auto& o : ui.playerSlots())
                if (state(*o) == "choose_char" || state(*o) == "choose_part") return r = Value::integer(1), true;
            // Audit 3 batch 4 (A3-043, rules2 7.2): not before the mode's
            // (min_players n) are in (Tug of War / Score Duel: 2), and only
            // the session leader's press goes on. GD09_LOBBYSTART_LEGACY=1: any.
            if (!SDL_getenv("GD09_LOBBYSTART_LEGACY")) {
                if (!enoughPlayers()) return r = Value::integer(1), true;
                const Value lead = in.send("session_mgr", "get_leader_num", {}, false);
                if (lead.isNumber() && lead.integerValue() >= 0 && lead.integerValue() != player) return r = Value::integer(1), true;
            }
            ui.callScript(this, "on_start");
            return r = Value::integer(1), true;
        }
        return false;  // the slot's focus (char.lst) takes the rest
    }

private:
    // The joined players reach the mode's (min_players n) (config/modes.dta) [C data].
    bool enoughPlayers() {
        if (SDL_getenv("GD09_LOBBYSTART_LEGACY")) return true;
        const Value mp = ui.interp().send("gamemode", "get", {Value::symbol("min_players")}, false);
        const int need = mp.isNumber() ? mp.integerValue() : 1;
        int in = 0;
        for (auto& o : ui.playerSlots()) in += state(*o) == "ready" || state(*o) == "choose_char" || state(*o) == "choose_part";
        return in >= need;
    }
    bool noChars() {
        if (noChars_ < 0) {
            noChars_ = 0;
            if (const DataNode* pp = handler("player_panels"))
                if (const DataNode* o = pp->find("options")) noChars_ = o->find("choose_char") ? 0 : 1;
        }
        return noChars_ == 1;
    }
    int noChars_ = -1;
    bool noFailMode() {
        static const bool legacy = SDL_getenv("GD09_STORYNOFAIL_LEGACY") != nullptr;
        return legacy || ui.interp().send("gamemode", "in_mode", {Value::symbol("qp_coop")}, false).truthy();
    }
    static const char* kind(const PlayerSlotObj& sl) {
        const auto it = sl.props.find("slot");
        const std::string k = it == sl.props.end() ? std::string("guitar") : it->second.str();  // makePlayerSlots sets it
        return k == "drum" ? "drum" : k == "vocals" ? "vocals" : "guitar";
    }
    static const char* kindOfPad(int type) { return type == 0 ? "drum" : type == 2 ? "vocals" : "guitar"; }
    // The slot a pad not in the lobby would join: the first free one of its kind.
    PlayerSlotObj* freeSlotFor(int player) {
        if (player < 0 || player > 3 || ui.session().joined(player) || !ui.host().padConnected(player)) return nullptr;
        // Card C6: the keyboard's fallback slot beside a joined controller
        // is no controller of its own: the original's other slots stay
        // CONNECT CONTROLLER after the one pad joins (14 / 15_join_*); the
        // port offered a guitar slot to it (JOIN on slot 4).
        // GD09_KBJOIN_LEGACY=1: it joins as a pad.
        static const bool kbLegacy = SDL_getenv("GD09_KBJOIN_LEGACY") != nullptr;
        if (!kbLegacy && player > 0 && ui.host().padKeyboardOnly(player))
            for (int q = 0; q < 4; ++q)
                if (q != player && ui.session().joined(q)) return nullptr;
        const std::string k = kindOfPad(ui.host().controllerType(player));
        for (auto& sl : ui.playerSlots())
            if (sl->playerNum() < 0 && k == kind(*sl)) return sl.get();
        return nullptr;
    }
    std::string state(PlayerSlotObj& sl) {
        const int p = sl.playerNum();
        Session& s = ui.session();
        // Beatles: no characters (its options have no choose_char): a local
        // player who joined is ready [C data: matchmaking.dta options; I].
        if (p >= 0 && p < 4 && s.joined(p)) return s.players[size_t(p)].hasChar || noChars() ? "ready" : "choose_char";
        for (int q = 0; q < 4; ++q)
            if (freeSlotFor(q) == &sl) return "join";
        return "no_instrument";
    }
    void change(PlayerSlotObj& sl, const std::string& from, const std::string& to) {
        if (from != to) ui.callScript(&sl, "on_state_changed", {Value::symbol(from), Value::symbol(to)});
        for (auto& o : ui.playerSlots()) apply(*o);
        // C4: The Beatles' screen has its own (update) (matchmaking.dta:
        // matchmaking_panel update_start_banner / update_no_fail_banner):
        // run as a slot changes, so PRESS START TO CONTINUE and NO-FAIL MODE
        // fade in once a player is ready, as the reference's 15_join_nofail
        // [C data: the handler; I: when it runs]. GD09_MMUPDATE_LEGACY=1: not run.
        if (handler("update") && !SDL_getenv("GD09_MMUPDATE_LEGACY")) ui.callScript(this, "update");
        if (to == "choose_char") setFocusList(sl);
        ui.updateHelpbar();
    }
    void setFocusList(PlayerSlotObj& sl) {
        if (sl.scope().empty()) return;
        sl.panel().setScopeFocus(sl.scope(), "char.lst", false);
    }
    void show(PlayerSlotObj& sl, const std::string& prop, bool on) {
        const std::string grp = sl.getProp(ui.interp(), prop).str();
        if (grp.empty() || sl.scope().empty()) return;
        ComponentObj* c = sl.panel().scopedComponent(sl.scope(), grp);
        if (c) ui.interp().send(c, "set_showing", {Value::integer(on ? 1 : 0)}, false);
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: matchmaking %s %s %s -> %d%s", sl.scope().c_str(), prop.c_str(), grp.c_str(), on ? 1 : 0, c ? "" : " (none)");
    }
    // The slot's look for its state (the type's ui_<state> groups and its callbacks).
    void apply(PlayerSlotObj& sl) {
        Interp& in = ui.interp();
        const std::string st = state(sl);
        const bool joined = st == "choose_char" || st == "choose_part" || st == "ready";
        for (const char* s : {"remote_only", "no_instrument", "sign_in", "guest_not_first", "join", "finding"}) show(sl, std::string("ui_") + s, st == s);
        show(sl, "ui_bottom_choose_part", st == "choose_part");
        show(sl, "ui_bottom_choose_char", st == "choose_char");
        show(sl, "ui_user_name_list", !joined);
        show(sl, "ui_user_name_joined", joined);
        // C4: a joined Beatles slot keeps its instrument icon (lit, the
        // slot highlighted: the reference's 15_join_nofail); RB2's slot shows
        // the rocker instead [I: the Beatles has no characters to choose].
        // GD09_JOINEDICON_LEGACY=1: hidden once joined.
        static const bool joinedIconLegacy = SDL_getenv("GD09_JOINEDICON_LEGACY") != nullptr;
        show(sl, "ui_single_inst", !joined || (!joinedIconLegacy && noChars()));
        show(sl, "ui_multi_inst", false);
        show(sl, "ui_remote_only", false);
        // C11: a ready Beatles slot's glow: ready.trg pulses ready_glow.tnm
        // on ready_glow.grp, which the milo saves hidden [C data; I: shown
        // while the slot is ready, the reference's orange halo in
        // 15_join_nofail]. GD09_LOBBYGLOW_LEGACY=1: hidden.
        static const bool glowLegacy = SDL_getenv("GD09_LOBBYGLOW_LEGACY") != nullptr;
        if (!glowLegacy && noChars() && !sl.scope().empty())
            if (ComponentObj* c = sl.panel().scopedComponent(sl.scope(), "ready_glow.grp")) in.send(c, "set_showing", {Value::integer(st == "ready" ? 1 : 0)}, false);
        // finding.grp's spinner (a RndDir: the group's showing does not reach it here).
        if (!sl.scope().empty())
            if (ComponentObj* c = sl.panel().scopedComponent(sl.scope(), "loading_spinner_waiting")) in.send(c, "set_showing", {Value::integer(0)}, false);
        sl.props["option"] = Value::symbol(st);
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: matchmaking slot %s scope '%s' player %d: %s", sl.name().c_str(), sl.scope().c_str(), sl.playerNum(), st.c_str());
        // The top box: the profiles that can join over a joinable slot (one:
        // the port's), the player's name and character once joined.
        ui.callScript(&sl, "update_top", {Value::integer(st == "join" || joined ? 1 : 0), Value::integer(0), Value::integer(st == "join" ? 1 : 0),
                                          Value::integer(st == "join" ? 1 : 0)});
        ui.callScript(&sl, "update_bottom", {Value::integer(st == "choose_char" || st == "choose_part" ? 1 : 0)});
        std::string charName;
        const int p = sl.playerNum();
        if (joined) {
            const Value cfg = in.send("game", "get_player_config", {Value::integer(p)});
            ScriptObject* ch = cfg.object ? in.send(cfg.object, "get_char", {}).object : nullptr;
            if (auto* rc = dynamic_cast<RbCharObj*>(ch)) charName = rc->d.name;
            // C61: the premade row's session musician by its locale name
            // (prefab_<premade>: "Nicky Overdrive") [C data], the one the
            // slot draws (slotLook) [I: the pick].
            else if (ch && ch->name().rfind("prefab_", 0) == 0 && !SDL_getenv("GD09_LOBBY_PREFAB_LEGACY"))
                if (const std::string pre = Band::rbLobbyPrefab(ui.data(), ch->name().substr(7), p); !pre.empty())
                    if (const std::string loc = ui.localize("prefab_" + pre); !loc.empty() && loc != "prefab_" + pre) charName = loc;
        }
        // C61: a joined player's tag is its own (BandUser player_name, the
        // in-song cards' "Player <n>", ui/natives_game.cpp); before, every
        // slot read the profile's "Player 1". Not joined: the profile that
        // can join (the port's one). GD09_LOBBYTAG_LEGACY=1: the profile's.
        static const bool tagLegacy = SDL_getenv("GD09_LOBBYTAG_LEGACY") != nullptr;
        std::string tag = rbGamertag();
        if (joined && !tagLegacy && p >= 0) {
            const Value u = in.send("user_mgr", "get_band_user", {Value::integer(p)}, false);
            const std::string n = u.object ? in.send(u.object, "get", {Value::symbol("player_name")}, false).str() : std::string();
            tag = n.empty() ? "Player " + std::to_string(p + 1) : n;
        }
        // C11: the Beatles' update_names is ($user $pad_num $career_score)
        // (matchmaking.dta) [C data]: the pad's number for pad_num.lbl (an
        // icons_story label: "1" is the pad's quadrant ring) and no career
        // score [I: none kept]. RB2's (name char pad) put the pad number in
        // career_score.lbl, the large "1". GD09_UPDATENAMES_LEGACY=1: as RB2.
        static const bool namesLegacy = SDL_getenv("GD09_UPDATENAMES_LEGACY") != nullptr;
        if (noChars() && !namesLegacy)
            ui.callScript(&sl, "update_names", {Value::string(tag), Value::integer(joined ? p + 1 : 0), Value::integer(0)});
        else
            ui.callScript(&sl, "update_names", {Value::string(tag), Value::string(charName), Value::integer(joined ? p + 1 : 0)});
        // C4: a joinable Beatles slot lists the profile that can join under
        // JOIN (user_name_list.grp's user_name.lst, a gamertag list: name.lbl
        // and pad.lbl, the pad's quadrant ring "1".."4") [C data: the list
        // type, resource/list_gamertag.milo]: the reference's "Player 1" with
        // its ring (14_join_band) [I: the rows]. GD09_JOINLIST_LEGACY=1: no rows.
        static const bool joinListLegacy = SDL_getenv("GD09_JOINLIST_LEGACY") != nullptr;
        if (!joinListLegacy && noChars() && !sl.scope().empty() && sl.panel().view)
            if (ComponentObj* c = sl.panel().scopedComponent(sl.scope(), "user_name.lst")) {
                std::vector<gfx::UiView::ListRow> rows;
                if (st == "join")
                    for (int q = 0; q < 4; ++q)
                        if (freeSlotFor(q) == &sl) {
                            gfx::UiView::ListRow row;
                            row.texts["name.lbl"] = row.texts["name"] = tag;
                            row.texts["pad.lbl"] = row.texts["pad"] = std::to_string(q + 1);
                            rows.push_back(std::move(row));
                            break;
                        }
                sl.panel().view->setList(c->key, std::move(rows), 0);
            }
        const std::string k = kind(sl);
        // C11: the Beatles' vocals slot shows the three-mic glyph (the slot
        // takes up to three mics: instrument_icons font "3", the reference's
        // 14 / 15_join_*) [C data: the glyph; I: the rule].
        // GD09_MULTIMIC_LEGACY=1: the one-mic "V".
        static const bool multiLegacy = SDL_getenv("GD09_MULTIMIC_LEGACY") != nullptr;
        const char* vocIcon = !multiLegacy && noChars() ? "3" : "V";
        ui.callScript(&sl, "update_instrument_icons", {Value::string(k == "drum" ? "D" : k == "vocals" ? vocIcon : "G"), Value::integer(st == "join" || joined ? 1 : 0)});
        // C11: a slot whose icon was never enabled shows it dimmed: frame 0 of
        // instrument_icon_enabled.anim (slot_instrument_icon.lbl alpha 0.5,
        // text size 160; frame 10 is the lit icon) [C data: the anim's keys;
        // I: the not-yet-enabled look, as the original's empty slots in
        // 14 / 15_join_*]. GD09_LOBBYDIM_LEGACY=1: lit.
        static const bool dimLegacy = SDL_getenv("GD09_LOBBYDIM_LEGACY") != nullptr;
        if (!dimLegacy && noChars() && !(st == "join" || joined) && !sl.getProp(in, "icon_enabled").truthy() && !sl.scope().empty() && sl.panel().view)
            if (ComponentObj* c = sl.panel().scopedComponent(sl.scope(), "instrument_icon_enabled.anim"); c && c->object) {
                gfx::UiView::Trigger tr;
                tr.anim = c->object;
                tr.startFrame = tr.endFrame = 0;
                ui.animateTrigger(&sl.panel(), tr);
            }
        // C33b (GAP-041): a joinable slot shows the joining pad's button icon
        // left of "Join" (matchmaking_player's update_join_icons: the
        // guitar's green fret bar at x 275..318 in the original's lobby; the
        // port passed none) [C data: the script; I: the slot's kind as the
        // pad's]. GD09_JOINICON_LEGACY=1: none.
        static const bool joinLegacy = SDL_getenv("GD09_JOINICON_LEGACY") != nullptr;
        const bool joinIcon = st == "join" && !joinLegacy;
        ui.callScript(&sl, "update_join_icons", {Value::integer(joinIcon && k == "guitar" ? 1 : 0), Value::integer(joinIcon && k == "drum" ? 1 : 0),
                                                 Value::integer(joinIcon && k == "vocals" ? 1 : 0)});
        ui.callScript(&sl, "update_online_enabled", {Value::integer(0)});
        ui.callScript(&sl, "update_remote_status", {Value::integer(0), Value::symbol("")});
        // The character list: the profile's characters, then (Create New) [I: the order].
        // C60: the mode's allow_create_char / show_prefab_chars (config
        // modes.dta) [C data]: Band Quickplay (qp_coop_local) does not
        // create characters (allow_create_char FALSE) and offers the
        // premade rockers (show_prefab_chars TRUE, the default): a
        // "prefab" row, the player's instrument's premade (prefab_<inst>)
        // [I: the row's place and label]. The Tour lobby keeps (Create New).
        if (st != "choose_char") selDone_.erase(sl.scope());
        if (st == "choose_char" && !sl.scope().empty() && gMeta)
            if (ComponentObj* c = sl.panel().scopedComponent(sl.scope(), "char.lst")) {
                if (!charList_) {
                    charList_ = std::make_unique<RbList>(name() + "_char_provider");
                    RbMeta* m = gMeta;
                    UiManager* u = &ui;
                    charList_->build = [m, u, this] {
                        const auto lowerAscii = [](std::string t) {
                            for (char& ch : t) ch = char(std::tolower(static_cast<unsigned char>(ch)));
                            return t;
                        };
                        std::vector<std::string> v;
                        static const bool legacy = SDL_getenv("GD09_LOBBYROWS_LEGACY") != nullptr;  // =1: (Create New) in every mode
                        const Value create = gameCfgValue(*u, "allow_create_char"), prefab = gameCfgValue(*u, "show_prefab_chars");
                        if (legacy || sectionsLegacy()) {
                            for (RbCharObj* ch : m->chars) v.push_back(ch->name());
                            if (!legacy && !prefab.isUnhandled() && prefab.truthy()) v.push_back("prefab");
                            if (legacy || create.isUnhandled() || create.truthy()) v.push_back("create_new");
                            return v;
                        }
                        // A3-112 (rules2 7.1): (Create New); in the Tour MY BAND
                        // MEMBERS (the band's characters) and MY CHARACTERS (the
                        // others), each by name; else MY CHARACTERS, then SESSION
                        // MUSICIANS: (random) and the selectable premades not
                        // picked by another player, by name. An empty section has
                        // no header.
                        const auto byName = [&lowerAscii](std::vector<RbCharObj*>& cs) {
                            std::sort(cs.begin(), cs.end(), [&lowerAscii](RbCharObj* x, RbCharObj* y) { return lowerAscii(x->d.name) < lowerAscii(y->d.name); });
                        };
                        if (create.isUnhandled() || create.truthy()) v.push_back("create_new");
                        const bool tour = gameCfgValue(*u, "is_tour").truthy();
                        std::vector<RbCharObj*> members, others;
                        auto* band = tour ? dynamic_cast<RbBandObj*>(u->interp().send("tour", "band", {}, false).object) : nullptr;
                        for (RbCharObj* ch : m->chars) {
                            const auto& bm = band ? band->d.members : std::vector<std::string>{};
                            const bool isMember = std::find(bm.begin(), bm.end(), ch->d.name) != bm.end() || std::find(bm.begin(), bm.end(), ch->name()) != bm.end();
                            (isMember ? members : others).push_back(ch);
                        }
                        byName(members), byName(others);
                        if (!members.empty()) v.push_back("hdr:char_provider_my_members");
                        for (RbCharObj* ch : members) v.push_back(ch->name());
                        if (!others.empty()) v.push_back("hdr:char_provider_my_chars");
                        for (RbCharObj* ch : others) v.push_back(ch->name());
                        if (!tour && !prefab.isUnhandled() && prefab.truthy()) {
                            v.push_back("hdr:char_provider_prefabs");
                            v.push_back("prefab");
                            std::vector<std::pair<std::string, std::string>> pre;
                            for (const std::string& id : Band::rbSelectablePrefabs(u->data())) {
                                bool taken = false;
                                for (const auto& [pl, chosen] : Band::rbChosenPrefab()) taken |= chosen == id && pl != listPlayer_;
                                if (!taken) pre.push_back({lowerAscii(m->localizeOr("prefab_" + id)), id});
                            }
                            std::sort(pre.begin(), pre.end());
                            for (const auto& [n, id] : pre) v.push_back("pf:" + id);
                        }
                        return v;
                    };
                    charList_->enabled = [](const std::string& sym) { return sym.rfind("hdr:", 0) != 0; };
                    charList_->texts = [m](const std::string& sym, gfx::UiView::ListRow& row) {
                        row.texts.erase("list.lbl"), row.texts.erase("name.lbl");
                        if (sym.rfind("hdr:", 0) == 0) {
                            row.texts["heading.lbl"] = m->localizeOr(sym.substr(4));
                            return;
                        }
                        if (sym.rfind("pf:", 0) == 0) {
                            row.texts["character.lbl"] = m->localizeOr("prefab_" + sym.substr(3));
                            return;
                        }
                        if (sym == "create_new") {
                            row.texts["option.lbl"] = m->localizeOr("char_provider_create_new");
                            return;
                        }
                        if (sym == "prefab") {
                            row.texts["option.lbl"] = m->localizeOr("char_provider_prefab_random");
                            return;
                        }
                        for (RbCharObj* ch : m->chars)
                            if (ch->name() == sym) row.texts["character.lbl"] = ch->d.name;
                    };
                    in.registerObject(charList_.get());
                }
                listPlayer_ = sl.playerNum();
                charList_->refresh();
                in.send(c, "set_provider", {Value::obj(charList_.get())}, false);
                // The first character row has the focus as the list opens
                // (measured: the band member, not (Create New)).
                if (!sectionsLegacy() && selDone_.insert(sl.scope()).second)
                    for (size_t i = 0; i < charList_->data.size(); ++i) {
                        const std::string& d = charList_->data[i];
                        if (d == "create_new" || d.rfind("hdr:", 0) == 0) continue;
                        in.send(c, "set_selected", {Value::integer(int(i))}, false);
                        break;
                    }
                if (sl.panel().scopeFocus[sl.scope()].empty()) setFocusList(sl);
            }
    }
    static bool sectionsLegacy() {
        static const bool l = SDL_getenv("GD09_CHARROWS_LEGACY") != nullptr;
        return l;
    }
    std::unique_ptr<RbList> charList_;
    int listPlayer_ = 0;
    std::set<std::string> selDone_;
};

std::unique_ptr<ScriptObject> makeRbMetaClass(UiManager& ui, const std::string& cls, const std::string& name) {
    if (cls == "MatchmakingScreen" && name == "matchmaking_screen") return std::make_unique<MatchmakingScreenObj>(ui, name, cls);
    if (name == "tour_world_complete_panel") return std::make_unique<TourCompletePanelObj>(ui, name, cls);
    if (name == "botb_details_panel") return std::make_unique<QuietPanelObj>(ui, name, cls, std::set<std::string>{"invalidate_cache"});
    // C26: Rock Band 2's network busy overlay (Rock Central's checks: none in
    // the port) and the content loading panel (downloads) [I].
    if (cls == "NetworkBusyPanel") return std::make_unique<QuietPanelObj>(ui, name, cls, std::set<std::string>{"set_busy"});
    if (cls == "ContentLoadingPanel") return std::make_unique<QuietPanelObj>(ui, name, cls, std::set<std::string>{"allowed_to_show"});
    if (cls == "CharProfilePanel") return std::make_unique<CharProfilePanelObj>(ui, name, cls);
    if (cls == "BandProfilePanel") return std::make_unique<BandProfilePanelObj>(ui, name, cls);
    if (cls == "BandLineupPanel") return std::make_unique<BandLineupPanelObj>(ui, name, cls);
    if (cls == "GuitarTutorialPanel" || cls == "DrumTutorialPanel" || cls == "VocalsTutorialPanel") return std::make_unique<RbTutorialPanelObj>(ui, name, cls);
    if ((cls == "TutorialBackgroundPanel" || cls == "TutorialTVScreenPanel" || cls == "TutorialTVOverlayPanel") && !RbTutorialPanelObj::legacy())
        return std::make_unique<RbTutorialSourcePanelObj>(ui, name, cls);
    if (cls == "OutfitConfigPanel") return std::make_unique<OutfitConfigPanelObj>(ui, name, cls);
    if (cls == "OutfitGroupPanel") return std::make_unique<OutfitGroupPanelObj>(ui, name, cls);
    // (not the calibrate_* screens: calibrate_av_chooser_screen was made a
    // panel, so OPTIONS > CALIBRATE found no screen)
    if (cls == "AudioLatencyPanel" || (name.rfind("calibrate_", 0) == 0 && cls != "UIScreen")) return std::make_unique<AudioLatencyPanelObj>(ui, name, cls);
    if (cls == "CalibrationPanel") return std::make_unique<CalibrationPanelObj>(ui, name, cls);
    if (cls == "OutfitPanel") return std::make_unique<OutfitPanelObj>(ui, name, cls);
    if (cls == "CharPanel") return std::make_unique<CharPanelObj>(ui, name, cls);
    if (cls == "PatchSelectPanel") return std::make_unique<PatchSelectPanelObj>(ui, name, cls);
    if (!challengeLegacy() && cls == "TourChallengeTierPanel") return std::make_unique<TourChallengeTierPanelObj>(ui, name, cls);
    if (!challengeLegacy() && cls == "TourChallengePanel" && name == "tour_challenge_panel") return std::make_unique<TourChallengePanelObj>(ui, name, cls);
    if (!challengeLegacy() && cls == "TourChallengeDetailsPanel") return std::make_unique<TourChallengeDetailsPanelObj>(ui, name, cls);
    if (cls == "PatchPanel") return std::make_unique<PatchPanelObj>(ui, name, cls);
    if (cls == "BandCreatePanel") return std::make_unique<BandCreatePanelObj>(ui, name, cls);
    if (cls == "DialogPanel") return std::make_unique<QuietPanelObj>(ui, name, cls, std::set<std::string>{"set_player_num"});
    if (cls == "CharCreatorPanel") return std::make_unique<CharCreatorPanelObj>(ui, name, cls);
    // C31: RB2's tour_world_bg_panel is a plain UIPanel whose milo is a
    // WorldMapDir: its {$this sync ...} goes to the directory [C data].
    if (cls == "WorldMapPanel" || name == "tour_world_bg_panel") return std::make_unique<WorldMapPanelObj>(ui, name, cls);
    if (cls == "PracticePanel")
        return std::make_unique<QuietPanelObj>(ui, name, cls, std::set<std::string>{"in_vocal_mode", "set_in_vocal_mode", "set_pitch_shift_ratio"});
    if (cls == "PracticeBackgroundPanel") return std::make_unique<QuietPanelObj>(ui, name, cls, std::set<std::string>{"select_cam", "select_camera_shot"});
    if (name == "practice_space_panel")
        return std::make_unique<PracticeSpacePanelObj>(ui, name, cls, std::set<std::string>{"play_attitude_group", "set_char_player_num"});
    return nullptr;
}

std::vector<std::string> rbCategoryOutfits(UiManager& ui, const std::string& gender, const std::string& category) {
    std::vector<std::string> v;
    const DataNode* c = outfitCategory(ui, gender, category);
    for (const auto& [o, n] : entries(c ? c->find("outfits") : nullptr)) v.push_back(o);
    return v;
}

int rbProfileBands() {
    if (!gMeta) return 0;
    gMeta->ensure();
    int n = 0;
    for (const RbBandObj* b : gMeta->bands) n += b->d.finalized ? 1 : 0;
    return n;
}
int rbProfileChars() { return gMeta ? int(gMeta->chars.size()) : 0; }

RbTourUnlocks rbTourUnlocks() {
    RbTourUnlocks u;
    if (!gMeta) return u;
    gMeta->ensure();
    for (const RbCharObj* c : gMeta->chars)
        for (int i = 0; i < 3; ++i)
            if (c->d.instrument == RbTourUnlocks::kInstruments[i]) {
                u.ranked[i] = std::max(u.ranked[i], gMeta->soloQuickplayProgress(c->d, false));
                u.bonus[i] = std::max(u.bonus[i], gMeta->soloQuickplayProgress(c->d, true));
            }
    std::set<std::string> played;
    for (const RbBandObj* b : gMeta->bands) played.insert(b->d.played.begin(), b->d.played.end());
    u.bandPlayed.assign(played.begin(), played.end());
    return u;
}

std::map<std::string, chr::Patch> rbWornPatches(UiManager& ui, ScriptObject* tourChar) {
    auto* c = dynamic_cast<RbCharObj*>(tourChar);
    return c ? wornPatches(ui, c->d) : std::map<std::string, chr::Patch>{};
}

int rbOutfitCost(UiManager& ui, const std::string& gender, const std::string& category, const std::string& outfit) {
    const DataNode* cat = outfitCategory(ui, gender, category);
    OutfitList l("");
    l.cat = cat;
    if (const DataNode* g = l.group(outfit)) return num(g->find("cost"));  // an instrument model
    const DataNode* outs = cat ? cat->find("outfits") : nullptr;
    const DataNode* e = outs ? outs->find(outfit) : nullptr;
    return e ? num(e->find("cost")) : -1;
}

RbModel rbFirstModel(UiManager& ui, const std::string& gender, const std::string& category) {
    OutfitList l("");
    l.cat = outfitCategory(ui, gender, category);
    const DataNode* gs = l.groups();
    for (size_t i = 1; gs && i < gs->children.size(); ++i)
        if (gs->children[i].isList()) {
            const std::string m = OutfitList::key(gs->children[i]);
            return {m, l.wear(m), num(gs->children[i].find("cost"))};
        }
    return {};
}

void installRbMeta(UiManager& ui, Interp& in, std::vector<std::unique_ptr<ScriptObject>>& owned) {
    static std::unique_ptr<RbMeta> meta;
    meta = std::make_unique<RbMeta>(ui, in, owned);
    RbMeta& m = *meta;
    gMeta = &m;
    m.ensure = [&m, &ui] {
        if (m.loaded) return;
        const DataNode* boot = ui.bootTree();
        if (!boot) return;
        m.loaded = true;
        const DataNode* tour = boot->find("tour");
        if (const DataNode* world = tour ? tour->find("world") : nullptr; world && world->find("towns")) {
            m.loadRb2(tour, world);
            tour = nullptr;
        }
        if (tour) {
            m.data.solo = tour->find("solo"), m.data.band = tour->find("band");
            if (const DataNode* h = tour->find("default_hometown")) m.data.hometown = text(h);
            if (const DataNode* mo = tour->find("default_money")) m.data.money = num(mo);
            loadEvents(m.data.solo ? m.data.solo->find("towns") : nullptr, m.data.soloTowns, m.data.soloEvents);
            // The solo venues and their kinds (RB 0x823FDB20) [C], max_song and
            // num_initial_unlock_songs (tour_solo.dta) [C data].
            for (size_t i = 0; i < m.data.soloEvents.size(); ++i) {
                const TourEvent& e = m.data.soloEvents[i];
                if (m.data.soloVenues.empty() || m.data.soloVenues.back().town != e.town || m.data.soloVenues.back().venue != e.venue)
                    m.data.soloVenues.push_back({e.town, e.venue, 0, {}});
                SoloVenue& v = m.data.soloVenues.back();
                v.events.push_back(i);
                const DataNode* songs = e.node ? e.node->find("songs") : nullptr;
                const DataNode* s0 = songs && songs->children.size() > 1 ? &songs->children[1] : nullptr;
                if (s0 && s0->isList() && text(s0, 0) == "unlock") v.type = 1;
                if (s0 && s0->isText() && s0->s == "download") v.type = 2;
                // GD09-119: a venue's (download ...) entry is the template of
                // one event per downloaded song (RB 0x823FDB20: the event named
                // download makes the venue kTourVenueDownload and adds an event
                // for each song SongMgr has downloaded) [C]: none here, so
                // Tokyo's arena has no gig (GD09_DOWNLOADGIG_LEGACY=1: listed).
                if (e.name == "download" && !SDL_getenv("GD09_DOWNLOADGIG_LEGACY")) v.type = 2;
            }
            if (const DataNode* n = m.data.solo ? m.data.solo->find("num_initial_unlock_songs") : nullptr) m.data.initialUnlocks = num(n);
            for (const auto& [k, n] : entries(m.data.solo ? m.data.solo->find("max_song") : nullptr)) {
                static const char* const kSyms[] = {"kDifficultyEasy", "kDifficultyMedium", "kDifficultyHard", "kDifficultyExpert"};
                for (int d = 0; d < 4; ++d)
                    if (k == kSyms[d]) m.data.maxSong[d] = num(n);
            }
            if (const DataNode* ms = m.data.solo ? m.data.solo->find("max_song") : nullptr)  // the macros as numbers
                for (size_t i = 1; i < ms->children.size(); ++i) {
                    const DataNode& c = ms->children[i];
                    if (c.isList() && c.children.size() > 1 && c.children[0].type == DataNode::Type::Int && c.children[0].i >= 0 && c.children[0].i < 4)
                        m.data.maxSong[c.children[0].i] = num(&c);
                }
            loadEvents(m.data.band ? m.data.band->find("tiers") : nullptr, m.data.bandTowns, m.data.bandEvents);
            m.data.bwtLegacy = SDL_getenv("GD09_BWTTOWNS_LEGACY") != nullptr;
            if (!m.data.bwtLegacy) {
                // GD09-118 (D123): RB's towns (RB 0x823FE1D8): the tiers keep
                // their own events; each (world ...) town in the data's order
                // with its region, and its own file tour/<town>.dta (RB's
                // content list of the tour folder, loaded by 0x823FC400)
                // [C; I: the files found by the towns' names]. The files use
                // tour_band.dta's macros (BWT_BUZZ_*), so a loader reads that
                // first.
                m.data.tiers = m.data.bandTowns;
                ScriptLoader loader(ui.data());
                for (const char* f : {"config/macros.dta", "config/tour_band.dta"}) {
                    try {
                        loader.load(f);
                    } catch (const std::exception& e) {
                        SDL_Log("rb meta: %s: %s", f, e.what());
                    }
                }
                m.data.bandTowns.clear();
                for (const auto& [t, n] : entries(m.data.band ? m.data.band->find("world") : nullptr)) {
                    BandTown bt;
                    bt.name = t, bt.order = num(n->find("order"));
                    if (const DataNode* r = n->find("region")) bt.region1 = text(r, 1), bt.region2 = text(r, 2);
                    std::unique_ptr<DataNode> file;
                    try {
                        file = std::make_unique<DataNode>(loader.load("tour/" + t + ".dta"));
                    } catch (const std::exception& e) {
                        SDL_Log("rb meta: tour/%s.dta: %s", t.c_str(), e.what());
                    }
                    if (file) {
                        for (const DataNode& vn : file->children) {
                            if (!vn.isList() || vn.children.empty() || !vn.children[0].isText()) continue;
                            const std::string kind = vn.children[0].s;
                            bt.venues.emplace_back(kind, vn.children.size() > 1 && vn.children[1].isText() ? vn.children[1].s : std::string());
                            for (size_t i = 1; i < vn.children.size(); ++i) {
                                const DataNode& en = vn.children[i];
                                if (en.isList() && !en.children.empty() && en.children[0].isText())
                                    m.data.bandEvents.push_back({t, kind, en.children[0].s, &en, {}, {}, {}});
                            }
                        }
                        m.data.townFiles.push_back(std::move(file));
                    }
                    m.data.bandTowns.push_back(t);
                    m.data.world.push_back(std::move(bt));
                }
            }
            // A tier is the world town of the same order [I] (GD09_BWTTOWNS_LEGACY).
            if (m.data.bwtLegacy) {
                std::vector<std::pair<int, std::string>> world;
                for (const auto& [t, n] : entries(m.data.band ? m.data.band->find("world") : nullptr)) world.emplace_back(num(n->find("order"), 1, 99), t);
                std::stable_sort(world.begin(), world.end());
                for (size_t i = 0; i < m.data.bandTowns.size(); ++i) {
                    const std::string town = i < world.size() ? world[i].second : m.data.bandTowns[i];
                    m.data.tierTown[m.data.bandTowns[i]] = town;
                }
                for (TourEvent& e : m.data.bandEvents) e.town = m.data.tierTown[e.town];
                for (std::string& t : m.data.bandTowns) t = m.data.tierTown[t];
            }
        }
        SDL_Log("rb meta: solo tour %d towns %d events, band tour %d towns %d events", int(m.data.soloTowns.size()), int(m.data.soloEvents.size()),
                int(m.data.bandTowns.size()), int(m.data.bandEvents.size()));
        // GD09-118: a band saved with the earlier keys (a tier played in the
        // world town of the same order, its venue the tier's): each event
        // moves to the town that plays its tier for the band's hometown,
        // (last ...) to that town's last venue.
        if (!m.data.bwtLegacy && !m.data.world.empty()) {
            std::vector<std::pair<int, std::string>> byOrder;
            for (const BandTown& t : m.data.world) byOrder.emplace_back(t.order, t.name);
            std::stable_sort(byOrder.begin(), byOrder.end());
            for (RbBandObj* b : m.bands) {
                if (!b->d.legacyKeys) continue;
                std::map<std::string, int> moved;
                for (const auto& [k, v] : b->d.stars) {
                    const size_t a = k.find('/'), c = k.rfind('/');
                    std::string town = k.substr(0, a), venue = k.substr(a + 1, c - a - 1);
                    const std::string name = k.substr(c + 1);
                    for (size_t i = 0; i < m.data.tiers.size() && i < byOrder.size(); ++i) {
                        if (byOrder[i].second != town) continue;
                        for (const BandTown& t : m.data.world)
                            if (m.tierFor(b->d.hometown, t.name) == m.data.tiers[i]) {
                                town = t.name;
                                if (venue == "last" && !t.venues.empty()) venue = t.venues.back().first;
                            }
                        break;
                    }
                    moved[town + "/" + venue + "/" + name] = v;
                }
                SDL_Log("rb meta: band %s: %d event records moved to RB's towns", b->d.name.c_str(), int(moved.size()));
                b->d.stars = std::move(moved);
                b->d.legacyKeys = false;
            }
        }
    };
    m.load();
    auto* tour = m.own(std::make_unique<RbTourObj>(m));
    tour->hintObj_ = m.own(std::make_unique<RbHintObj>(m));
    auto list = [&](const std::string& name) {
        RbList* l = m.own(std::make_unique<RbList>(name));
        l->before = [&m] { m.ensure(); };
        return l;
    };
    // Solo events: every event of every town in order (the list moves the town as it scrolls).
    m.soloEvents = list("solo_event_provider");
    // The open towns' open events (RB 0x823E5BB8 / 0x823E46B0) [C].
    // GD09-123: SoloEventProvider's modes (RB 0x823FA248 / 0x823FA578)
    // [C]: kTourVenueNormal (0) lists the open towns' normal venues' open
    // events, then one mode row per open venue of another kind ("unlock":
    // Rio's bonus gigs, "download"); kTourVenueUnlock (1) / Download (2)
    // list that kind's events (ui/tour_solo.dta: SELECT_MSG on the row sets
    // the mode, Triangle sets it back). GD09_SOLOUNLOCK_LEGACY=1: every
    // venue's events in one list, no mode.
    static int soloMode = 0;
    static const bool soloModeLegacy = SDL_getenv("GD09_SOLOUNLOCK_LEGACY") != nullptr;
    m.soloEvents->build = [&m] {
        std::vector<std::string> v;
        RbCharObj* c = m.soloChar();
        if (!c) return v;
        const int dd = std::clamp(c->d.difficulty, 0, 3);
        std::vector<std::string> modes;
        for (const std::string& t : m.soloOpenTowns(c->d, dd))
            for (const SoloVenue& sv : m.data.soloVenues) {
                if (sv.town != t) continue;
                const std::vector<size_t> open = m.soloOpenEvents(c->d, dd, sv);
                if (!soloModeLegacy && sv.type != soloMode) {
                    if (soloMode == 0 && !open.empty()) modes.push_back(sv.type == 1 ? "unlock" : "download");
                    continue;
                }
                for (size_t i : open) v.push_back(m.data.soloEvents[i].name);  // unique across the towns [C data]
            }
        for (const std::string& md : modes)
            if (std::find(v.begin(), v.end(), md) == v.end()) v.push_back(md);
        if (SDL_getenv("GD09_UILOG")) SDL_Log("tour: solo events %d (difficulty %d, mode %d)", int(v.size()), dd, soloMode);
        return v;
    };
    // A mode row's venue: the open venue of its kind.
    auto modeVenue = [&m](const std::string& sym) -> const SoloVenue* {
        const int type = sym == "unlock" ? 1 : sym == "download" ? 2 : -1;
        RbCharObj* c = m.soloChar();
        if (type < 0 || !c) return nullptr;
        const int dd = std::clamp(c->d.difficulty, 0, 3);
        for (const std::string& t : m.soloOpenTowns(c->d, dd))
            for (const SoloVenue& sv : m.data.soloVenues)
                if (sv.town == t && sv.type == type) return &sv;
        return nullptr;
    };
    auto evOf = [&m](const std::string& sym) -> const TourEvent* { return m.findEvent(false, "", "", sym); };
    m.soloEvents->label = [&m, evOf](const std::string& sym) {
        const TourEvent* e = evOf(sym);
        if (sym == "unlock" || sym == "download") return m.localizeOr(sym == "unlock" ? "tour_unlock_songs" : "tour_download_songs");
        if (!e) return sym;
        RbCharObj* c = m.soloChar();
        const std::vector<std::string> songs = m.eventSongs(*e, false, c ? c->d.instrument : "guitar");
        return m.localizeOr(e->town) + ": " + (songs.empty() ? m.localizeOr(e->name) : m.songName(songs[0]));
    };
    // GD09-120: the gig's row label is the list resource's event.lbl
    // (ui/resource/list_solo_event.milo: event, by_line, town, venue,
    // score, star, new) [C data]: the song and its artist [I: RB's Text not
    // read]. GD09_EVENTLBL_LEGACY=1: none (blank rows).
    m.soloEvents->texts = [&m, evOf, modeVenue](const std::string& sym, gfx::UiView::ListRow& r) {
        if (SDL_getenv("GD09_EVENTLBL_LEGACY")) return;
        const TourEvent* e = evOf(sym);
        RbCharObj* c = m.soloChar();
        // SoloEventProvider::Text (RB 0x823FA578) [C], by the list type's
        // elements (ui_objects.dta solo_event: town venue event by_line star
        // new score): town.lbl on a town's first row, venue.lbl
        // (<town>_<venue>) on a venue's first row, star.lbl the gig's star
        // rating, new.lbl "NEW" for a new gig, score.lbl the song's best
        // score; a mode row: its town, venue, tour_unlock_songs, new when
        // its venue has a new gig. GD09_GIGROWS_LEGACY=1: event / by_line only.
        const bool rows = !gigRowsLegacy();
        if (rows && c) {
            const int idx = m.soloEvents->indexOf(sym);
            std::string town, venue;
            const SoloVenue* mv = modeVenue(sym);
            if (e) town = e->town, venue = e->venue;
            else if (mv) town = mv->town, venue = mv->venue;
            std::string pt, pv;
            if (idx > 0) {
                const std::string prev = m.soloEvents->symbol(idx - 1);
                if (const TourEvent* pe = evOf(prev)) pt = pe->town, pv = pe->venue;
            }
            // RB's Localize gives a missing token back as is (RB 0x82265878)
            // [C]: the solo tiers (tier1_1 ...) and their venues have no
            // locale token, so the port leaves those labels empty rather
            // than show "tier1_1" [I: what RB's list draws for them].
            auto loc = [&m](const std::string& tok) {
                const std::string l = m.ui().localize(tok);
                return l == tok ? std::string() : l;
            };
            if (idx == 0 || town != pt) r.texts["town.lbl"] = loc(town);
            if (idx == 0 || town != pt || venue != pv) r.texts["venue.lbl"] = loc(town + "_" + venue);
            const int dd = std::clamp(c->d.difficulty, 0, 3);
            if (mv) {
                for (size_t i : m.soloOpenEvents(c->d, dd, *mv))
                    if (m.soloStatus(*c, m.data.soloEvents[i]) == 2) r.texts["new.lbl"] = m.localizeOr("tour_new");
                r.texts["event.lbl"] = m.soloEvents->label(sym);
                return;
            }
            if (e) {
                if (auto st = c->d.stars.find(std::to_string(dd) + ":" + e->key()); st != c->d.stars.end())
                    r.texts["star.lbl"] = starRatingText(m.ui().bootTree(), st->second);
                if (m.soloStatus(*c, *e) == 2) r.texts["new.lbl"] = m.localizeOr("tour_new");
            }
        }
        const std::vector<std::string> songs = e ? m.eventSongs(*e, false, c ? c->d.instrument : "guitar") : std::vector<std::string>{};
        if (songs.empty()) return void(r.texts["event.lbl"] = m.localizeOr(sym));
        r.texts["event.lbl"] = m.songName(songs[0]);
        for (const SongInfo& si : m.ui().host().songs())
            if (si.id == songs[0]) r.texts["by_line.lbl"] = si.artist;
        if (rows && c)
            if (auto sc = c->d.songScores.find(std::to_string(std::clamp(c->d.difficulty, 0, 3)) + ":" + songs[0]); sc != c->d.songScores.end() && sc->second > 0)
                r.texts["score.lbl"] = std::to_string(sc->second);
    };
    m.soloEvents->enabled = [&m, evOf](const std::string& sym) {
        if (sym == "unlock" || sym == "download") return true;
        const TourEvent* e = evOf(sym);
        RbCharObj* c = m.soloChar();
        return e && c && m.soloStatus(*c, *e) != 0;
    };
    m.soloEvents->extra = [&m, evOf, modeVenue](Interp&, const std::string& msg, std::vector<Value>& a, Value& r) {
        RbList& l = *m.soloEvents;
        if (msg == "set" && sArg(a, 0) == "mode") {
            if (!soloModeLegacy) soloMode = std::clamp(iArg(a, 1), 0, 2), l.refresh();
            return true;
        }
        if (msg == "get" && sArg(a, 0) == "mode") return r = Value::integer(soloModeLegacy ? 0 : soloMode), true;
        if (msg == "set" || msg == "get") return r = Value::integer(0), true;
        if (l.data.empty()) l.refresh();
        const TourEvent* e = evOf(l.symbol(iArg(a, 0)));
        const SoloVenue* mv = modeVenue(l.symbol(iArg(a, 0)));
        if (msg == "town") return r = Value::symbol(e ? e->town : mv ? mv->town : ""), true;
        if (msg == "venue") return r = Value::symbol(e ? e->venue : mv ? mv->venue : ""), true;
        if (msg == "event") return r = Value::symbol(e ? e->name : ""), true;
        if (msg == "event_song") {
            RbCharObj* c = m.soloChar();
            const std::vector<std::string> s = e ? m.eventSongs(*e, false, c ? c->d.instrument : "guitar") : std::vector<std::string>{};
            return r = Value::symbol(s.empty() ? std::string() : s[0]), true;
        }
        if (msg == "selected_sym" || msg == "get_symbol") return r = Value::symbol(e ? e->name : ""), true;
        if (msg == "first_event" || msg == "last_event") {
            int found = -1;
            for (size_t i = 0; i < l.data.size(); ++i)
                if (const TourEvent* x = evOf(l.data[i]); x && x->town == sArg(a, 0)) {
                    if (found < 0 || msg == "last_event") found = int(i);
                }
            return r = Value::integer(found), true;
        }
        return false;
    };
    // Band: the events of the band's town and venue, its venues, the towns.
    m.bandEvents = list("tour_event_provider");
    m.bandEvents->build = [&m] {
        std::vector<std::string> v;
        if (RbBandObj* b = m.bandPerf())
            for (const TourEvent& e : m.bandInstances(*b))
                if (e.where() == b->d.town && (b->d.venue.empty() || e.venue == b->d.venue)) v.push_back(e.name);
        return v;
    };
    m.bandEvents->label = [&m](const std::string& s) {
        if (RbBandObj* b = m.bandPerf())
            if (const std::optional<TourEvent> e = m.bandEvent(*b, s)) return m.bandEventLabel(*e);
        return m.localizeOr(s);
    };
    // GD09-120: the gig's name in the list resource's event.lbl
    // (ui/resource/list_event.milo: event, songs, fame, star, medal, item,
    // new) [C data; I: the other labels left empty, RB's Text not read].
    m.bandEvents->texts = [&m](const std::string& s, gfx::UiView::ListRow& r) {
        if (!SDL_getenv("GD09_EVENTLBL_LEGACY")) r.texts["event.lbl"] = m.bandEvents->label(s);
        if (gigRowsLegacy()) return;
        // EventProvider::Text (RB 0x823F6848) [C], by the list type's
        // elements (ui_objects.dta event: event star fame new songs medal
        // item): star.lbl the star rating of a played one-song gig ("*" for
        // a set), fame.lbl a played set's "stars/max" (max_stars_per_song a
        // song), new.lbl "NEW" for a new gig that awards nothing, songs.lbl
        // the song (one) or tour_song_set "%i Song Set", medal.lbl
        // medal_strings by the difficulty it was played at, item.lbl a new
        // gig's award_item icon (tour_band.dta items).
        RbBandObj* b = m.bandPerf();
        const std::optional<TourEvent> e = b ? m.bandEvent(*b, s) : std::nullopt;
        if (!e || !e->node) return;
        const DataNode* songs = e->node->find("songs");
        const int n = songs ? int(songs->children.size()) - 1 : 1;
        const int status = m.bandStatus(*b, *e);
        auto played = b->d.stars.find(e->key());
        const DataNode* band = m.data.band;
        if (played != b->d.stars.end()) {
            const int per = num(band ? band->find("max_stars_per_song") : nullptr, 1, 5);
            if (n > 1) {
                r.texts["star.lbl"] = "*";
                r.texts["fame.lbl"] = std::to_string(played->second) + "/" + std::to_string(n * per);
            } else {
                r.texts["star.lbl"] = starRatingText(m.ui().bootTree(), played->second);
            }
            if (auto md = b->d.medals.find(e->key()); md != b->d.medals.end()) {
                const DataNode* ms = band ? band->find("medal_strings") : nullptr;
                if (ms && md->second + 1 < int(ms->children.size())) r.texts["medal.lbl"] = ms->children[size_t(md->second + 1)].s;
                // C31 (GAP-046): RB2's list_event row shows the band's members
                // and the difficulty it was played at (playerdiff.pdiff).
                r.texts["playerdiff.pdiff"] = std::to_string(std::max<size_t>(1, b->d.members.size())) + " " + std::to_string(std::clamp(md->second, 0, 3));
            }
        }
        const std::string award = text(e->node->find("award_item"));
        // C26: Rock Band 2's rows (tour_world_event_panel, the original's
        // first gig guide: "Eye of the Tiger / Survivor", no NEW on a new
        // band's first list, the locked "Simple Mystery Setlist" greyed):
        // songs.lbl a one-song gig's artist, else "%i Song Set"; NEW only
        // on the gigs a gig just unlocked (kTourNew 3) [C data: the list
        // type's labels; reference captures: the texts].
        if (m.data.rb2) {
            if (played == b->d.stars.end() && status != 0 && b->d.newEvents.count(e->key())) r.texts["new.lbl"] = m.localizeOr("tour_new");
            if (status != 0 && played == b->d.stars.end() && !award.empty())
                if (const DataNode* items = band ? band->find("items") : nullptr)
                    if (const DataNode* it = items->find(award)) r.texts["item.lbl"] = text(it->find("icon"));
            if (n < 2) {
                const std::vector<std::string> set = m.eventSongs(*e, true, "band");
                if (!set.empty() && set[0] != "any")
                    for (const SongInfo& si : m.ui().host().songs())
                        if (si.id == set[0]) r.texts["songs.lbl"] = si.artist;
            } else {
                char buf[96];
                std::snprintf(buf, sizeof buf, m.localizeOr("tour_song_set").c_str(), n);
                r.texts["songs.lbl"] = buf;
            }
            return;
        }
        if (status == 2) {
            if (award.empty()) r.texts["new.lbl"] = m.localizeOr("tour_new");
            else if (const DataNode* items = band ? band->find("items") : nullptr)
                if (const DataNode* it = items->find(award)) r.texts["item.lbl"] = text(it->find("icon"));
        }
        if (n < 2) {
            const std::vector<std::string> set = m.eventSongs(*e, true, "band");
            if (!set.empty() && set[0] != "any") r.texts["songs.lbl"] = m.songName(set[0]);
        } else {
            char buf[96];
            std::snprintf(buf, sizeof buf, m.localizeOr("tour_song_set").c_str(), n);
            r.texts["songs.lbl"] = buf;
        }
    };
    // C26: a locked RB2 gig is greyed (the original's "Simple Mystery Setlist", fame (world 3)).
    m.bandEvents->enabled = [&m](const std::string& s) {
        if (!m.data.rb2) return true;
        RbBandObj* b = m.bandPerf();
        const std::optional<TourEvent> e = b ? m.bandEvent(*b, s) : std::nullopt;
        return !e || m.bandStatus(*b, *e) != 0;
    };
    m.venues = list("tour_venue_provider");
    m.venues->build = [&m] {
        std::vector<std::string> v;
        if (RbBandObj* b = m.bandPerf())
            for (const TourEvent& e : m.bandInstances(*b))
                if (e.where() == b->d.town && std::find(v.begin(), v.end(), e.venue) == v.end()) v.push_back(e.venue);
        return v;
    };
    // Audit 3 batch 5 (A3-118): a venue row names the town's world venue
    // (small_club -> small_club_01 "Charles Pub", as venue_token) - the
    // original's CHARLES PUB / THE ESTABLISHMENT / HANCOCK THEATER, not the
    // venue kind (SMALL CLUB) [C data; I: measured, fa/sbs/nD_choose_venue_pair.jpg].
    // GD09_VENUENAME_LEGACY=1: the kind.
    m.venues->label = [&m](const std::string& s) {
        static const bool legacy = SDL_getenv("GD09_VENUENAME_LEGACY") != nullptr;
        RbBandObj* b = m.bandPerf();
        const std::string w = legacy || !b ? std::string() : m.worldVenue(b->d.town, s);
        return m.localizeOr(w.empty() ? s : w);
    };
    // A3-118 (rules2 8.4): a venue / city row's texts (list_town_venue.milo:
    // town.lbl, new.lbl, item.lbl): the name, "NEW" while it is open and none
    // of its gigs was played, and the padlock glyph "L" when it is locked
    // (greyed). GD09_VENUEROWS_LEGACY=1: the name in list.lbl only.
    static const bool venueRowsLegacy = SDL_getenv("GD09_VENUEROWS_LEGACY") != nullptr;
    auto placeRow = [&m](const std::string& town, const std::string& venue, gfx::UiView::ListRow& r) {
        RbBandObj* b = m.bandPerf();
        if (!b) return;
        r.texts["town.lbl"] = r.texts["name.lbl"];
        bool open = false, played = false;
        for (const TourEvent& e : m.bandInstances(*b))
            if (e.where() == town && (venue.empty() || e.venue == venue)) {
                if (m.bandStatus(*b, e) != 0) open = true;
                if (b->d.stars.count(e.key())) played = true;
            }
        if (!open) r.texts["item.lbl"] = "L";
        else if (!played) r.texts["new.lbl"] = m.localizeOr("tour_new");
    };
    if (!venueRowsLegacy) {
        m.venues->texts = [&m, placeRow](const std::string& v, gfx::UiView::ListRow& r) {
            if (RbBandObj* b = m.bandPerf()) placeRow(b->d.town, v, r);
        };
        m.venues->enabled = [&m](const std::string& v) {
            RbBandObj* b = m.bandPerf();
            if (!b) return true;
            for (const TourEvent& e : m.bandInstances(*b))
                if (e.where() == b->d.town && e.venue == v && m.bandStatus(*b, e) != 0) return true;
            return false;
        };
    }
    m.towns = list("tour_town_provider");
    // The towns the band can travel to (RB's open towns, vfunc +0x48: RB
    // 0x823F2E20) [C; I: the list shows only those].
    m.towns->build = [&m] {
        RbBandObj* b = m.bandPerf();
        return b ? m.openTowns(*b) : m.data.bandTowns;
    };
    m.towns->label = [&m](const std::string& s) { return m.localizeOr(s); };
    if (!venueRowsLegacy) m.towns->texts = [placeRow](const std::string& t, gfx::UiView::ListRow& r) { placeRow(t, "", r); };
    m.towns->extra = [&m](Interp&, const std::string& msg, std::vector<Value>&, Value& r) {
        if (msg == "num_towns") return r = Value::integer(m.towns->numData()), true;
        return false;
    };
    m.hometowns = list("tour_hometown_provider");
    m.hometowns->build = [&m] {
        std::vector<std::string> v;
        // HometownProvider (vtable RB 0x8206fb30), filled by RB 0x823FC338
        // [C]: the towns whose record has both parts of a (region a b), then
        // sorted by their localized names (RB 0x823FBB90, compare RB
        // 0x823F4768: strcmp of the two localize results) [C].
        // GD09_HOMETOWN_LEGACY=1: the data's order (GD09_BWTTOWNS_LEGACY:
        // every town).
        for (const auto& [t, n] : entries(m.data.band ? m.data.band->find("world") : nullptr)) {
            const DataNode* reg = n->find("region");
            if (m.data.bwtLegacy || (reg && reg->children.size() > 2)) v.push_back(t);
        }
        // C26: Rock Band 2's towns (config/tour_world.dta (towns (<town>
        // (continent us|europe|none) ...))) [C data]: the ones on a
        // continent [I: which towns RB2 offers].
        if (m.data.rb2)
            for (const BandTown& t : m.data.world)
                if (!t.region1.empty() && t.region1 != "none") v.push_back(t.name);
        static const bool legacy = SDL_getenv("GD09_HOMETOWN_LEGACY") != nullptr;
        if (!legacy && !m.data.bwtLegacy)
            std::stable_sort(v.begin(), v.end(), [&m](const std::string& a, const std::string& b) { return m.localizeOr(a) < m.localizeOr(b); });
        if (v.empty()) v.push_back(m.data.hometown);
        return v;
    };
    m.hometowns->label = [&m](const std::string& s) { return m.localizeOr(s); };
    m.hometowns->extra = [&m](Interp&, const std::string& msg, std::vector<Value>& a, Value& r) {
        RbList& l = *m.hometowns;
        if (msg == "set_selected") return l.selected = std::max(0, l.indexOf(sArg(a, 0))), true;
        if (msg == "store" || msg == "undo") return true;
        if (msg == "confirm") return r = Value::symbol(l.symbol(l.selected)), true;
        return false;
    };
    m.eventSongList = list("tour_event_song_provider");
    // Audit 3 rules 5 §1.4 (A3-115): VIEW SETLIST (tour_world_details_panel
    // song.lst, set_provider {tour event_song_provider} on enter) lists the
    // viewed event's song slots, one row each: a concrete song its title, an
    // "any" slot tour_any_song "(Choose a Song)", a random slot
    // tour_random_song [C data: the locale; I: random's text]. Elsewhere the
    // provider is the gig's set list as before. GD09_VIEWSETLIST_LEGACY=1: the
    // set list only (no rows before a gig is chosen).
    m.eventSongList->build = [&m] {
        static const bool legacy = SDL_getenv("GD09_VIEWSETLIST_LEGACY") != nullptr;
        if (!legacy && m.event && m.in().send("tour_world_details_panel", "is_up", {}, false).truthy()) {
            std::vector<std::string> out;
            const DataNode* songs = m.event->ev.node ? m.event->ev.node->find("songs") : nullptr;
            for (size_t k = 1; songs && k < songs->children.size(); ++k) {
                const DataNode& s = songs->children[k];
                if (s.isText() && (s.s == "any" || s.s == "random")) out.push_back("@" + s.s);
                else if (std::string id = m.resolveSong(s, "band"); !id.empty()) out.push_back(id);
            }
            return out;
        }
        return m.setlist;
    };
    m.eventSongList->label = [&m](const std::string& s) {
        if (s == "@any") return m.ui().localize("tour_any_song");
        if (s == "@random") return m.ui().localize("tour_random_song");
        return s == "any" ? std::string("?") : m.songName(s);
    };
    m.requirements = list("tour_requirement_provider");
    // A3-118 / A3-122 (rules2 8.4): the requirement rows of a locked venue
    // (set_by_venue band: its gig with the smallest need), gig (set_by_event
    // band event) or challenge: world stars met "N" / not met "%s more",
    // stars in a town "%s in %s" / "%s more in %s", fans "%s fans" / "%s more
    // fans"; a row not met is drawn in the list's unmet (greyed) state.
    // list_tour_world_requirements.milo: event.lbl the text, item.lbl the
    // icon ("*" the star). GD09_REQROWS_LEGACY=1: no rows.
    static const bool reqLegacy = SDL_getenv("GD09_REQROWS_LEGACY") != nullptr;
    m.requirements->build = [&m] { return m.reqRows; };
    m.requirements->label = [](const std::string& s) { return s.size() > 2 ? s.substr(2) : s; };
    m.requirements->texts = [](const std::string& s, gfx::UiView::ListRow& r) {
        const std::string t = s.size() > 2 ? s.substr(2) : s;
        r.texts["event.lbl"] = t;
        r.texts["item.lbl"] = s.size() > 1 && s[1] == 'S' ? "*" : "";
    };
    m.requirements->enabled = [](const std::string& s) { return !s.empty() && s[0] == '1'; };
    m.requirements->extra = [&m](Interp&, const std::string& msg, std::vector<Value>& a, Value&) {
        if (msg != "set_by_venue" && msg != "set_by_event" && msg != "set_by_challenge") return false;
        m.reqRows.clear();
        RbBandObj* b = m.bandPerf();
        if (reqLegacy || !b) return m.requirements->refresh(), true;
        const TourEvent* ev = nullptr;
        std::optional<TourEvent> pick;
        if (msg == "set_by_event" || msg == "set_by_challenge") {
            if (a.size() > 1)
                if (auto* eo = dynamic_cast<RbEventObj*>(a[1].object)) pick = eo->ev;
            if (!pick && m.event) pick = m.event->ev;
        } else {
            int best = 1 << 30;
            for (const TourEvent& e : m.bandInstances(*b))
                if (e.where() == b->d.town && e.venue == b->d.venue) {
                    const DataNode* fame = e.node ? e.node->find("fame") : nullptr;
                    const int need = num(fame ? fame->find("town") : nullptr) + num(fame ? fame->find("world") : nullptr);
                    if (need < best) best = need, pick = e;
                }
        }
        if (pick) ev = &*pick;
        const DataNode* fame = ev && ev->node ? ev->node->find("fame") : nullptr;
        const int worldReq = num(fame ? fame->find("world") : nullptr), townReq = num(fame ? fame->find("town") : nullptr);
        const int fansReq = num(ev && ev->node ? ev->node->find("fans") : nullptr);
        auto fmt = [&m](const char* tok, const std::string& a1, const std::string& a2 = std::string()) {
            std::string f = m.localizeOr(tok), out;
            const std::string args[2] = {a1, a2};
            int k = 0;
            for (size_t i = 0; i < f.size(); ++i)
                if (f[i] == '%' && i + 1 < f.size() && f[i + 1] == 's') out += k < 2 ? args[k++] : std::string(), ++i;
                else out += f[i];
            return out;
        };
        if (worldReq > 0) {
            const int have = m.bandFame(*b, "");
            m.reqRows.push_back(have >= worldReq ? "1S" + std::to_string(worldReq) : "0S" + fmt("tour_more_stars", std::to_string(worldReq - have)));
        }
        if (townReq > 0 && ev) {
            const int have = m.bandFame(*b, ev->where());
            const std::string town = m.localizeOr(ev->where());
            m.reqRows.push_back(have >= townReq ? "1S" + fmt("tour_met_town_stars", std::to_string(townReq), town)
                                                : "0S" + fmt("tour_more_town_stars", std::to_string(townReq - have), town));
        }
        if (fansReq > 0)
            m.reqRows.push_back(b->d.fans >= fansReq ? "1F" + fmt("tour_met_fans", std::to_string(fansReq)) : "0F" + fmt("tour_more_fans", std::to_string(fansReq - b->d.fans)));
        m.requirements->refresh();
        return true;
    };
    // The profile's characters for the Solo Tour (get_solo_char_provider):
    // the player's characters of the instrument, then "create new".
    m.charList = list("rb_char_provider");
    m.charList->build = [&m] {
        std::vector<std::string> v;
        for (RbCharObj* c : m.chars) v.push_back(c->name());
        v.push_back("create_new");
        return v;
    };
    m.charList->label = [&m](const std::string& s) {
        if (s == "create_new") return m.localizeOr("char_provider_create_new");
        for (RbCharObj* c : m.chars)
            if (c->name() == s) return c->d.name;
        return s;
    };
    m.charList->extra = [&m](Interp& in2, const std::string& msg, std::vector<Value>& a, Value& r) {
        RbList& l = *m.charList;
        if (l.data.empty()) l.refresh();
        if (msg == "set_instrument_filter") return l.refresh(), true;
        if (msg == "is_create_new") return r = Value::integer(l.symbol(iArg(a, 0)) == "create_new" ? 1 : 0), true;
        if (msg == "is_non_prefab_char") return r = Value::integer(l.symbol(iArg(a, 0)) != "create_new" ? 1 : 0), true;
        if (msg == "get_char") {
            ScriptObject* o = in2.findObject(l.symbol(iArg(a, 0)));
            return r = o ? Value::obj(o) : Value::integer(0), true;
        }
        if (msg == "get_pos_from_char") return r = Value::integer(a.empty() || !a[0].object ? -1 : l.indexOf(a[0].object->name())), true;
        return false;
    };
    in.addBuiltin("get_solo_char_provider", [&m](Interp&, const DataNode&) { return Value::obj(m.charList); });
    // The band lobby's character lists, one per player (get_char_provider
    // <player>: RB 0x828572F0 makes four, CharProvider handler RB
    // 0x82857878) [C]: first (Create New) when the mode's allow_create_char,
    // then (Default) (the instrument's premade character) when its
    // show_prefab_chars, then the profile's characters of the instrument
    // filter (RB 0x82857660 / 0x82855BD0) that another player has not
    // taken [I: 0x82421B68 not read]. is_create_new / is_non_prefab_char /
    // get_char by those header rows (RB 0x828560C8, 0x82855DB8, 0x82856558).
    for (int p = 0; p < 4; ++p) {
        RbList* l = list("rb_band_char_provider" + std::to_string(p));
        struct State {
            std::string filter;
            int saved = 0;
        };
        auto st = std::make_shared<State>();
        auto header = [&m] {
            return int(gameCfgValue(m.ui(), "allow_create_char").truthy()) + int(gameCfgValue(m.ui(), "show_prefab_chars").truthy());
        };
        l->build = [&m, st, p, header] {
            std::vector<std::string> v;
            if (gameCfgValue(m.ui(), "allow_create_char").truthy()) v.push_back("create_new");
            if (gameCfgValue(m.ui(), "show_prefab_chars").truthy()) v.push_back("prefab");
            const Session& s = m.ui().session();
            for (RbCharObj* c : m.chars) {
                if (!st->filter.empty() && st->filter != "none" && c->d.instrument != (st->filter == "bass" ? "guitar" : st->filter)) continue;
                bool taken = false;
                for (int q = 0; q < 4; ++q) taken |= q != p && s.joined(q) && s.players[size_t(q)].hasChar && s.players[size_t(q)].character == c->name();
                if (!taken) v.push_back(c->name());
            }
            (void)header;
            return v;
        };
        l->label = [&m](const std::string& sym) {
            if (sym == "create_new") return m.localizeOr("char_provider_create_new");
            if (sym == "prefab") return m.localizeOr("char_provider_prefab_random");
            for (RbCharObj* c : m.chars)
                if (c->name() == sym) return c->d.name;
            return sym;
        };
        l->extra = [&m, l, st, p, header](Interp& in2, const std::string& msg, std::vector<Value>& a, Value& r) {
            if (msg == "set_instrument_filter") return st->filter = a.empty() ? std::string() : a[0].str(), l->refresh(), true;
            if (l->data.empty()) l->refresh();
            const int pos = iArg(a, 0);
            const bool create = gameCfgValue(m.ui(), "allow_create_char").truthy() && pos == 0;
            if (msg == "is_create_new") return r = Value::integer(create ? 1 : 0), true;
            if (msg == "is_char") return r = Value::integer(create ? 0 : 1), true;
            if (msg == "is_non_prefab_char") return r = Value::integer(pos >= header() ? 1 : 0), true;
            if (msg == "get_char") {
                if (pos < header()) {
                    const std::string inst = st->filter.empty() || st->filter == "none" ? std::string("guitar") : st->filter;
                    return r = Value::obj(in2.findObject("prefab_" + inst)), true;
                }
                ScriptObject* o = in2.findObject(l->symbol(pos));
                return r = o ? Value::obj(o) : Value::integer(0), true;
            }
            if (msg == "get_pos_from_char") return r = Value::integer(a.empty() || !a[0].object ? -1 : l->indexOf(a[0].object->name())), true;
            if (msg == "save_relative_pos") return st->saved = pos, true;
            if (msg == "get_saved_pos") return r = Value::integer(std::clamp(st->saved, 0, std::max(0, l->numData() - 1))), true;
            (void)p;
            return false;
        };
    }
    in.addBuiltin("get_char_provider", [&m](Interp& in2, const DataNode& cmd) {
        const int p = cmd.children.size() > 1 ? std::clamp(in2.eval(cmd.children[1]).integerValue(), 0, 3) : 0;
        if (cmd.children.size() < 2) return Value::obj(m.charList);
        return Value::obj(in2.findObject("rb_band_char_provider" + std::to_string(p)));
    });
    m.bandList = list("rb_band_provider");
    m.bandList->build = [&m] {
        std::vector<std::string> v;
        // C26: Rock Band 2's SELECT YOUR BAND (list_band_chooser.milo):
        // "(START A BAND)" first, then the profile's heading ("<gamertag>'s
        // Bands") over its bands [C data: the original's rows].
        if (m.data.rb2) {
            v.push_back("create_new");
            v.push_back("profile_header");
            for (RbBandObj* b : m.bands) v.push_back(b->name());
            return v;
        }
        for (RbBandObj* b : m.bands) v.push_back(b->name());
        v.push_back("create_new");
        return v;
    };
    m.bandList->enabled = [&m](const std::string& s) { return !m.data.rb2 || s != "profile_header"; };
    m.bandList->texts = [&m](const std::string& s, gfx::UiView::ListRow& r) {
        if (!m.data.rb2) return;
        r.texts.erase("list.lbl"), r.texts.erase("name.lbl");
        if (s == "create_new") {
            r.texts["start.lbl"] = m.localizeOr("band_chooser_create");
            r.texts["start_desc.lbl"] = m.localizeOr("band_chooser_create_desc");
            return;
        }
        if (s == "profile_header") {
            char buf[128];
            std::snprintf(buf, sizeof buf, m.localizeOr("band_chooser_profile_header").c_str(), rbGamertag().c_str());
            r.texts["gamertag.lbl"] = buf;
            r.texts["padnum.lbl"] = "1";
            r.texts["instrument.lbl"] = "G";
            return;
        }
        for (RbBandObj* b : m.bands)
            if (b->name() == s) {
                r.texts["name.lbl"] = b->d.name;
                // A3-075: the original's band row shows the logo tile
                // (logo.mesh) and, under the name, the band's rating
                // (rating.pdiff: roster size and difficulty_rating, as
                // tour.dta sets the profile's) and no career score line
                // [M fa/orig/nC/t02_local, r63/x/si2]. GD09_BANDROW_LEGACY=1:
                // the "<n> Career Score" line, no tile, no rating.
                static const bool rowLegacy = SDL_getenv("GD09_BANDROW_LEGACY") != nullptr;
                if (!rowLegacy) {
                    const int diff = b->d.stars.empty() ? 0 : b->d.minDifficulty;
                    r.texts["rating.pdiff"] = std::to_string(std::max<size_t>(1, b->d.members.size())) + " " + std::to_string(std::clamp(diff, 0, 3));
                    // Audit 3 rules 5 §2: the logo tile (logo.mesh, whose
                    // logo.mat shows logo.tex, the 90 x 90 target logo.rndtex
                    // draws the band's logo into): the band's logo patch, else
                    // the shared default logo ui/tour/tour_default_logo.milo
                    // (a full-frame Tex.tex under a ScreenMask: the dashed
                    // "BAND LOGO" placeholder) [C data]. The port has no logo
                    // patches (has_logo_patch 0): the default's Tex.tex on the
                    // tile [I: the full-frame mask draws the texture as it is].
                    // GD09_BANDLOGO_LEGACY=1: no tile.
                    static const bool logoLegacy = SDL_getenv("GD09_BANDLOGO_LEGACY") != nullptr;
                    if (!logoLegacy) r.mats["logo.mesh"] = "*", r.texFiles["logo.mesh"] = "milo:tour/tour_default_logo.milo#Tex.tex";
                    continue;
                }
                long sc = 0;
                for (const auto& [k, v] : b->d.scores) sc += v;
                char buf[96];
                std::snprintf(buf, sizeof buf, "%s %s", fmtThousands(int(sc)).c_str(), m.localizeOr("band_chooser_career_score").c_str());
                r.texts["owner_name.lbl"] = buf;
            }
    };
    m.bandList->label = [&m](const std::string& s) {
        if (s == "create_new") return m.localizeOr("char_provider_create_new");
        for (RbBandObj* b : m.bands)
            if (b->name() == s) return b->d.name;
        return s;
    };
    m.bandList->extra = [&m](Interp& in2, const std::string& msg, std::vector<Value>& a, Value& r) {
        RbList& l = *m.bandList;
        if (l.data.empty()) l.refresh();
        if (msg == "is_create_new" || msg == "is_pos_create_band") return r = Value::integer(l.symbol(iArg(a, 0)) == "create_new" ? 1 : 0), true;
        if (msg == "is_pos_join_band") return r = Value::integer(0), true;  // joining a remote band: online, not in the port
        if (msg == "get_band") {
            ScriptObject* o = in2.findObject(l.symbol(iArg(a, 0)));
            return r = o ? Value::obj(o) : Value::integer(0), true;
        }
        if (msg == "is_local" || msg == "is_band_local") return r = Value::integer(1), true;
        if (m.data.rb2) {
            const std::string sym = l.symbol(iArg(a, 0));
            const bool band = sym != "create_new" && sym != "profile_header" && !sym.empty();
            if (msg == "is_pos_band") return r = Value::integer(band ? 1 : 0), true;
            if (msg == "is_pos_sign_in_instruction") return r = Value::integer(0), true;
            // The band last played, else (START A BAND) [I].
            // rules2 5: the row of the last band used while it is listed, else
            // the first band row, else row 0 (START A BAND); on fresh rows (the
            // in-process restart reloads the bands). GD09_BANDFOCUS_LEGACY=1:
            // the last band else row 0, on the rows built before.
            if (msg == "get_default_pos") {
                static const bool focusLegacy = SDL_getenv("GD09_BANDFOCUS_LEGACY") != nullptr;
                if (!focusLegacy) l.refresh();
                int pos = 0, first = -1;
                for (size_t i = 0; i < l.data.size(); ++i) {
                    if (l.data[i] == m.lastBandId) pos = int(i), first = -2;
                    const bool isBand = l.data[i] != "create_new" && l.data[i] != "profile_header" && !l.data[i].empty();
                    if (isBand && first == -1) first = int(i);
                }
                if (!focusLegacy && first >= 0) pos = first;
                return r = Value::integer(pos), true;
            }
            if (msg == "set_default_band_pos") return m.lastBandId = sym, true;
            if (msg == "get_band_data") {
                ScriptObject* o = band ? in2.findObject(sym) : nullptr;
                return r = o ? Value::obj(o) : Value::integer(0), true;
            }
            if (msg == "show_gamercard" || msg == "select_remote_band") return true;
        }
        return false;
    };
    // The Xbox autosave (ui/saveload_xbox.dta xbox_autosave_start <type>
    // <next screen>): the port saves rb_profile.json at once and moves on as
    // the save would have (kMetaNextType*: PushPop 0 stays, PushPopGoto 1,
    // GotoGoto 3, GotoPopGoto 4 go to the next screen, GotoPop 2 pops)
    // [C data: the types; I: no save screens] (DECISIONS D4).
    in.addBuiltin("xbox_autosave_start", [&m, &ui](Interp& in2, const DataNode& cmd) {
        const int type = cmd.children.size() > 1 ? in2.eval(cmd.children[1]).integerValue() : 0;
        Value next = cmd.children.size() > 2 ? in2.eval(cmd.children[2]) : Value::integer(0);
        const std::string screen = next.type == Value::Type::Object && next.object ? next.object->name() : next.str();
        m.save();
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: autosave type %d -> '%s'", type, screen.c_str());
        if (type == 4 && !screen.empty()) ui.resetScreen(screen);  // the pop takes a pushed screen off
        else if ((type == 1 || type == 3) && !screen.empty()) ui.gotoScreen(screen);
        else if (type == 2) ui.popScreen("");
        return Value::integer(0);
    });
    // The band lobby (matchmaking_band_screen) runs its own scripts
    // (GD09-082, DECISIONS D80: the slots of ui/rb_multifocus.h, session_mgr,
    // the players' character lists). GD09_BAND_PLAYERS=<n> (the walks that
    // test what comes after it) skips it as the stand-in did (D10): n
    // players joined with their instrument's character, player 1 leading,
    // straight to the mode's post_matchmaking_screen; the head to head
    // lobby (matchmaking_hth_screen) is still the stand-in [I].
    ui.redirect = [&m, &ui](const std::string& name, bool back) -> std::string {
        const bool hth = name == "matchmaking_hth_screen";
        if ((name != "matchmaking_band_screen" && !hth) || back || (!hth && !SDL_getenv("GD09_BAND_PLAYERS"))) return {};
        Session& s = ui.session();
        int want = 0;
        if (const char* e = SDL_getenv("GD09_BAND_PLAYERS")) want = std::clamp(std::atoi(e), 1, 4);
        if (hth) want = 2;  // head to head: two players [C data: modes.dta HTH max_players 2]
        for (int p = 0; p < 4; ++p) {
            Session::PlayerCfg& pc = s.players[size_t(p)];
            const bool join = p == 0 || (want ? p < want : ui.host().padConnected(p));
            pc.participating = join;
            if (!join) continue;
            pc.controllerType = ui.host().controllerType(p);
            const std::string inst = pc.controllerType == 0 ? "drum" : pc.controllerType == 2 ? "vocals" : "guitar";
            pc.character = "prefab_" + inst;
            // The band's members: each player's profile character of the
            // instrument, when there is one (RB's lobby has the player pick
            // or make it) [I: the stand-in picks the first one not taken].
            if (!hth)
                for (RbCharObj* c : m.chars) {
                    bool taken = false;
                    for (int q = 0; q < p; ++q) taken |= s.players[size_t(q)].character == c->name();
                    if (!taken && c->d.instrument == inst) {
                        pc.character = c->name();
                        break;
                    }
                }
            // Two guitar players: the second plays the bass [I: RB asks in seldiff].
            pc.trackType = pc.controllerType == 0 ? 0 : pc.controllerType == 2 ? 3 : 2;
            if (pc.trackType == 2 && !hth)
                for (int q = 0; q < p; ++q)
                    if (s.players[size_t(q)].participating && s.players[size_t(q)].trackType == 2) pc.trackType = 1;
        }
        m.in().send("gamecfg", "set", {Value::symbol("leader_num"), Value::integer(0)}, false);
        if (m.performer) {
            if (RbBandObj* b = m.bandPerf(); b && b->d.hometown.empty()) b->d.hometown = m.data.hometown;
        }
        if (ScriptObject* hub = m.in().findObject("tour_band_hub_panel")) hub->props["reset"] = Value::integer(1);
        Value next = gameCfgValue(ui, "post_matchmaking_screen");
        std::string to = next.type == Value::Type::Object && next.object ? next.object->name() : next.str();
        return to.empty() ? std::string("qp_selsong_screen") : to;
    };
    // C10: The Beatles' story select has its own (ui/beatles_story.cpp).
    if (!in.findObject("story_band_provider")) in.addBuiltin("get_band_provider", [&m](Interp&, const DataNode&) { return Value::obj(m.bandList); });
    // C26: Rock Band 2's user_provider (tour_band_owner_panel, ui/tour/
    // tour_band_sel.dta: kGameBUPS_LocalBandOwners; mm_choose_char_owner):
    // the signed-in users who can own a band (a character), one per joined
    // local player - the port's one profile, player 1 - each row its
    // gamertag and its bands (characters) out of max_bands (max_characters)
    // (list_gamertag_owner_chooser.milo name / pad / count / max) [C data:
    // the original's "0/24 Tester"; I: the one profile].
    {
        RbList* up = list("user_provider");
        static int upState = 1;
        up->build = [] { return std::vector<std::string>{"user0"}; };
        up->label = [](const std::string&) { return rbGamertag(); };
        up->texts = [&m](const std::string&, gfx::UiView::ListRow& r) {
            r.texts.erase("list.lbl");
            r.texts["name.lbl"] = rbGamertag();
            r.texts["pad.lbl"] = "1";
            const DataNode* pm = m.ui().bootTree() ? m.ui().bootTree()->find("profile_mgr") : nullptr;
            r.texts["count.lbl"] = std::to_string(upState == 1 ? rbProfileBands() : rbProfileChars());
            r.texts["max.lbl"] = std::to_string(num(pm ? pm->find(upState == 1 ? "max_bands" : "max_characters") : nullptr, 1, 24));
        };
        up->extra = [up](Interp& in2, const std::string& msg, std::vector<Value>& a, Value& r) {
            if (msg == "set_state") return upState = iArg(a, 0, 1), up->refresh(), true;
            if (msg == "first_active") return r = Value::integer(0), true;
            if (msg == "get_user") return r = in2.send("user_mgr", "get_band_user", {Value::integer(0)}), true;
            if (msg == "num_users") return r = Value::integer(1), true;
            return false;
        };
    }
    // The options' character / band data lists (ui/options.dta): the
    // profile's characters and bands; deleting one removes it from the save.
    RbList* charData = list("char_data_provider");
    charData->build = [&m] {
        std::vector<std::string> v;
        for (RbCharObj* c : m.chars) v.push_back(c->name());
        return v;
    };
    charData->label = m.charList->label;
    charData->extra = [&m, charData](Interp& in2, const std::string& msg, std::vector<Value>& a, Value& r) {
        if (msg == "init") return charData->refresh(), true;
        if (msg == "get_char") return r = Value::obj(in2.findObject(charData->symbol(iArg(a, 0)))), true;
        if (msg == "delete_character") {
            const std::string id = charData->symbol(iArg(a, 0));
            m.chars.erase(std::remove_if(m.chars.begin(), m.chars.end(), [&](RbCharObj* c) { return c->name() == id; }), m.chars.end());
            m.save(), charData->refresh(), m.charList->refresh();
            return true;
        }
        return false;
    };
    for (const char* n : {"band_data_provider", "band_quit_provider"}) {
        RbList* bandData = list(n);
        bandData->build = [&m] {
            std::vector<std::string> v;
            for (RbBandObj* b : m.bands) v.push_back(b->name());
            return v;
        };
        bandData->label = m.bandList->label;
        bandData->extra = [&m, bandData](Interp& in2, const std::string& msg, std::vector<Value>& a, Value& r) {
            if (msg == "init") return bandData->refresh(), true;
            if (msg == "get_band") return r = Value::obj(in2.findObject(bandData->symbol(iArg(a, 0)))), true;
            if (msg == "delete_band" || msg == "remove_band") {
                const std::string id = bandData->symbol(iArg(a, 0));
                m.bands.erase(std::remove_if(m.bands.begin(), m.bands.end(), [&](RbBandObj* b) { return b->name() == id; }), m.bands.end());
                m.save(), bandData->refresh(), m.bandList->refresh();
                return true;
            }
            return false;
        };
    }
    // The creator's new character (charcreator_panel get_tour_char) and the
    // Solo Tour's stand-in when no character was made: a profile character
    // from the instrument's first premade look [I].
    in.addBuiltin("rb_new_char", [&m](Interp& in2, const DataNode& cmd) {
        RbCharObj* c = m.newChar();
        if (cmd.children.size() > 1) c->d.instrument = in2.eval(cmd.children[1]).str();
        return Value::obj(c);
    });
    in.addBuiltin("rb_add_char", [&m](Interp& in2, const DataNode& cmd) {
        if (cmd.children.size() > 1)
            if (auto* c = dynamic_cast<RbCharObj*>(in2.eval(cmd.children[1]).object))
                if (std::find(m.chars.begin(), m.chars.end(), c) == m.chars.end()) m.chars.push_back(c), m.save(), m.charList->refresh();
        return Value::integer(0);
    });
}

// Audit 3 batch 5 (A3-021..024, A3-077, A3-096..098): the local
// leaderboards (leaderboards.dta's `leaderboards` object) [C data: the
// messages the scripts send; I: the answers]. The board type
// (kPlayerSong 0, kBandFans 1, kBandSong 2, kTugOfWar 3, kScoreDuel 4,
// macros.dta) is kept, so the board's titles and its Back (to the song list
// only for the song boards) follow it; offline (no Xbox LIVE: always on PC)
// the filter is kByLocal ("NOW SHOWING: LOCAL PLAYERS") and the two
// head-to-head rows are disabled (community_leaderboard_panel enter). The
// rows are the profile's own: bands by fans, the bands' career scores
// (the sum of their gigs' best scores), a song's best score of the
// profile's characters. Needs research: the original's local boards for a
// song by instrument (the port keeps the best score of a song per
// difficulty, not per instrument), and its rows for more than one band.
// GD09_LEADERBOARDS_LEGACY=1: the old answers (all 0).
namespace {
class RbLeaderboardsObj : public ScriptObject {
public:
    explicit RbLeaderboardsObj(UiManager& ui) : ScriptObject("leaderboards", "Leaderboards"), ui_(ui), rows_(*this), shortcuts_(*this) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        auto argI = [&](size_t i, int def = 0) { return i < args.size() ? int(args[i].integerValue()) : def; };
        if (msg == "set_offline") return offline_ = !args.empty() && args[0].truthy(), true;
        if (msg == "get_offline") return r = Value::integer(offline_ ? 1 : 0), true;
        if (msg == "set_type") return type_ = argI(0), true;
        if (msg == "clear_type") return type_ = -1, true;
        if (msg == "get_type") return r = Value::integer(type_), true;
        if (msg == "set_player_num") return playerNum_ = argI(0), true;
        if (msg == "set_band_from_tour") return true;
        if (msg == "set_track_type") {
            // An int (kTrack*) or the symbol.
            if (!args.empty() && !args[0].isNumber()) {
                const std::string t = args[0].str();
                track_ = t == "kTrackDrum" || t == "drum" ? 0 : t == "kTrackBass" || t == "bass" ? 1 : t == "kTrackVocals" || t == "vocals" ? 3 : 2;
            } else {
                track_ = argI(0, 2);
            }
            return true;
        }
        // The instrument icon character (cnv_instrumenttoicon's letters) [C data].
        if (msg == "get_track_type_char") return r = Value::string(track_ == 0 ? "D" : track_ == 1 ? "B" : track_ == 3 ? "V" : "G"), true;
        if (msg == "get_song_sym") return r = Value::symbol(songSym(in)), true;
        if (msg == "get_filter") return r = Value::integer(offline_ ? 2 : 0), true;
        if (msg == "rotate_filter") return true;  // offline: local players only
        if (msg == "enumerate") {
            build(in);
            // The read completes at once; the panel shows it once it has
            // entered (its enter hides the list after enumerate).
            ui_.defer([this] {
                if (ScriptObject* p = ui_.interp().findObject("leaderboards_panel"))
                    if (auto* panel = dynamic_cast<PanelObj*>(p); panel && panel->up) {
                        ui_.callScript(p, "update_leaderboard");
                        // Audit 3 rules6 §8 [M: r65 lb5.png / lb7.png / hl9.png]:
                        // a board with nothing recorded reads "There are no
                        // local scores." centred (y ~337), the panel's
                        // warning label (update_warning) with the locale's
                        // leaderboards_no_local_bands [I: who sends it; the
                        // scripts never name the token]. Before: an empty
                        // board. GD09_LBEMPTY_LEGACY=1: as before.
                        // (The token sits in locale_translationpackage1, which
                        // the port's locale does not load: its text then.)
                        if (data_.empty() && !SDL_getenv("GD09_LBEMPTY_LEGACY")) {
                            std::string t = ui_.localize("leaderboards_no_local_bands");
                            if (t.empty() || t == "leaderboards_no_local_bands") t = "There are no local scores.";
                            ui_.callScript(p, "update_warning", {Value::string(t)});
                        }
                    }
            });
            return true;
        }
        if (msg == "enum_complete") return r = Value::integer(1), true;
        if (msg == "get_provider") return r = Value::obj(&rows_), true;
        if (msg == "get_shortcut_provider") return r = Value::obj(&shortcuts_), true;
        if (msg == "num_data") return r = Value::integer(int(data_.size())), true;
        if (msg == "get_champ_text") {
            if (data_.empty()) return r = Value::string(""), true;
            return r = Value::string(args.empty() || args[0].str() == "name" ? data_[0].name : fmtThousands(data_[0].score)), true;
        }
        if (msg == "get_user_pos") return r = Value::integer(data_.empty() ? -1 : 0), true;
        if (msg == "set_user_pos" || msg == "request_new_page" || msg == "next_landmark" || msg == "enumerate_landmark") return true;
        if (msg == "get_current_shortcut") return true;
        if (msg == "can_rows_be_selected") return true;
        if (msg == "select_row") return r = Value::string(""), true;
        if (msg == "cancel_enumerate" || msg == "destroy" || msg == "create" || msg == "set_limits" || msg == "set_page_size") return true;
        return false;
    }

private:
    struct Entry {
        std::string name;
        int score = 0;
    };
    struct Rows : ListProvider {
        explicit Rows(RbLeaderboardsObj& o) : ListProvider("leaderboard_provider", "LeaderboardProvider"), o(o) {}
        RbLeaderboardsObj& o;
        int numData() override { return int(o.data_.size()); }
        std::string symbol(int i) override { return i >= 0 && i < int(o.data_.size()) ? o.data_[size_t(i)].name : std::string(); }
        void rows(std::vector<gfx::UiView::ListRow>& out, int sel, int& selRow) override {
            out.clear();
            for (size_t i = 0; i < o.data_.size(); ++i) {
                gfx::UiView::ListRow row;
                row.texts["rank.lbl"] = std::to_string(i + 1);
                row.texts["name.lbl"] = o.data_[i].name;
                row.texts["score.lbl"] = fmtThousands(o.data_[i].score);
                row.mats["song.mesh"] = "*";
                out.push_back(std::move(row));
            }
            selRow = sel;
        }
        bool handleNative(Interp&, const std::string& msg, std::vector<Value>&, Value& r) override {
            if (msg == "num_data") return r = Value::integer(numData()), true;
            return false;
        }
    };
    struct Shortcuts : ListProvider {
        explicit Shortcuts(RbLeaderboardsObj& o) : ListProvider("leaderboard_shortcut_provider", "LeaderboardProvider"), o(o) {}
        RbLeaderboardsObj& o;
        int numData() override { return 0; }  // no friends / filters offline
        std::string symbol(int) override { return {}; }
        void rows(std::vector<gfx::UiView::ListRow>& out, int, int& selRow) override { out.clear(), selRow = 0; }
        bool handleNative(Interp&, const std::string& msg, std::vector<Value>&, Value& r) override {
            if (msg == "num_data") return r = Value::integer(0), true;
            return false;
        }
    };
    std::string songSym(Interp& in) {
        if (type_ != 0 && type_ != 2) return {};
        const Value ix = in.send("song_offer_provider", "get_highlighted_ix", {}, false);
        const Value s = in.send("song_offer_provider", "get_selected_song", {ix}, false);
        return s.str().empty() ? std::string("career") : s.str();
    }
    void build(Interp& in) {
        data_.clear();
        if (!gMeta || type_ < 0 || type_ > 2) return;
        RbMeta& m = *gMeta;
        m.ensure();
        auto career = [](const BandData& d) {
            long n = 0;
            for (const auto& [k, v] : d.scores) n += v;
            return int(n);
        };
        const std::string song = songSym(in);
        if (type_ == 1) {
            for (RbBandObj* b : m.bands)
                if (b && b->d.finalized) data_.push_back({b->d.name, b->d.fans});
        } else if (type_ == 2) {
            if (song == "career")
                for (RbBandObj* b : m.bands)
                    if (b && b->d.finalized && career(b->d) > 0) data_.push_back({b->d.name, career(b->d)});
        } else if (song == "career") {
            // The profile's career score: its best band's [I].
            int best = 0;
            for (RbBandObj* b : m.bands)
                if (b && b->d.finalized) best = std::max(best, career(b->d));
            if (best > 0) data_.push_back({rbGamertag(), best});
        } else {
            int best = 0;
            for (RbCharObj* c : m.chars)
                if (c)
                    for (const auto& [k, v] : c->d.songScores)
                        if (k.size() > song.size() && k.compare(k.size() - song.size(), song.size(), song) == 0 && k[k.size() - song.size() - 1] == ':')
                            best = std::max(best, v);
            if (best > 0) data_.push_back({rbGamertag(), best});
        }
        std::stable_sort(data_.begin(), data_.end(), [](const Entry& a, const Entry& b) { return a.score > b.score; });
    }
    UiManager& ui_;
    Rows rows_;
    Shortcuts shortcuts_;
    std::vector<Entry> data_;
    bool offline_ = true;
    int type_ = -1, track_ = 2, playerNum_ = 0;
};
}  // namespace

std::unique_ptr<ScriptObject> makeRbLeaderboards(UiManager& ui) { return std::make_unique<RbLeaderboardsObj>(ui); }

}  // namespace ui
