// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Rock Band 2's song list (ui/gen/song_select.dta's song_select_panel over
// song_select.milo, its song.lst of type song_select): song_offer_provider,
// its song offers, and meta_performer, the chosen song.
//
// From the disc's data [C data]:
// - config/song_select.dta (sorts (by_difficulty ...) (by_song
//   (cmp_song_to_song ... (kSTName)) (browser_group ($offer) {$offer
//   first_char name FALSE}) (shortcut_groups SONG_SELECT_ALPHA_SYMBOLS))
//   (by_artist ...) ...): by_song orders the songs by name, a heading per
//   first character (store_nonalpha_group for the others);
// - ui_objects.dta's song_select list type (resource
//   list_song_select_browser.milo): a heading row draws group.mesh,
//   group.lbl, song_count.lbl; a song row song.mesh, song.lbl;
// - song_select.dta asks the provider data_symbol / is_song / is_header /
//   get_song_offer / get_header_song_count / current_sort / init_highlight
//   ..., the offers artist / is_cover / has_data / get_data / year_released,
//   and meta_performer set_song (try_save_song), then move_on goes to the
//   mode's ready_screen.
//
// Inferred [I] (the original's SongOfferProvider is not read):
// - C15: the list opens sorted by_difficulty (the original's quick play
//   list, reference capture xref_song_list: "SORTING: BY DIFFICULTY", then
//   (Random Song), (Make A Setlist), WARMUP (11 SONGS) and its songs), with
//   the guitar rank (sort_difficulty_part guitar), the cursor on (Random
//   Song); every disc song is listed (no unlocks);
// - the function rows random_song and make_a_setlist (song_select.dta's
//   function_name / function_description, SELECT_MSG) come first; random
//   song picks any listed song when chosen; make_a_setlist's setlist mode
//   is not done (it stays on the list);
// - headings are rows the cursor passes over but cannot choose;
// - the offers' data comes from SongInfo (name, artist, genre, decade,
//   rank) and songs.dtb's album_art / album_name / year_released.
#include "ui/rb_meta.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>

#include "data/dta.h"
#include "data/game_data.h"
#include "game/song_db.h"
#include "game/venue.h"
#include "ui/natives.h"
#include "ui/ui_host.h"
#include "ui/ui_manager.h"

namespace ui {

namespace {

const SongInfo* songById(UiManager& ui, const std::string& id) {
    for (const SongInfo& s : ui.host().songs())
        if (s.id == id) return &s;
    return nullptr;
}

// songs.dtb's album fields the song list's details card shows (ui/gen/
// song_select.dta refresh_bottom: album_name, year_released; refresh_top:
// album_art) [C data: songs/gen/songs.dtb, e.g. aceofspades (album_art TRUE)
// (year_released 2008) (album_name "Ace of Spades '08")]. SongInfo leaves
// them out; read once here.
struct AlbumData {
    bool art = false;
    std::string name;
    int year = 0;
};
const AlbumData* albumOf(UiManager& ui, const std::string& id) {
    static std::map<std::string, AlbumData> all;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        try {
            DataNode root = parseDtb(ui.data().read("songs/gen/songs.dtb"));
            resolveConditionals(root, {"HX_XBOX", "_SHIP"});
            for (const DataNode& e : root.children) {
                if (!e.isList() || e.children.empty() || !e.children[0].isText()) continue;
                AlbumData a;
                if (const DataNode* v = e.find("album_art"); v && v->children.size() > 1)
                    a.art = v->children[1].isText() ? v->children[1].s == "TRUE" : v->intAt(1) != 0;
                if (const DataNode* v = e.find("album_name"); v && v->children.size() > 1) a.name = v->textAt(1);
                if (const DataNode* v = e.find("year_released"); v && v->children.size() > 1) a.year = v->intAt(1);
                all[e.children[0].s] = a;
            }
        } catch (const std::exception& ex) {
            SDL_Log("ui: songs.dtb album data: %s", ex.what());
        }
    }
    auto it = all.find(id);
    return it != all.end() ? &it->second : nullptr;
}
// The song's album art: <song dir>/gen/<base>_keep.png_xbox [C data: 483
// such files in the archive, songs/aceofspades/gen/aceofspades_keep.png_xbox],
// as a path from ui/ (UiView::textureFile) [I: the path form].
std::string albumArtPath(const SongInfo& s) {
    std::string base = s.audio.midiPath;
    if (base.size() > 4 && base.compare(base.size() - 4, 4, ".mid") == 0) base.resize(base.size() - 4);
    if (base.empty()) return "image/blank_album_art_keep.png";
    return "../" + base + "_keep.png";
}

std::string argStr(const std::vector<Value>& a, size_t i) {
    if (i >= a.size()) return {};
    const Value& v = a[i];
    return v.type == Value::Type::Object && v.object ? v.object->name() : v.str();
}
int argInt(const std::vector<Value>& a, size_t i, int def = -1) { return i < a.size() && a[i].isNumber() ? a[i].integerValue() : def; }

// A song offer ({song_offer_provider get_song_offer ix}).
class SongOfferObj : public ScriptObject {
public:
    SongOfferObj(UiManager& ui, const SongInfo& s) : ScriptObject("offer_" + s.id, "SongOffer"), ui_(ui), id_(s.id) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        const SongInfo* s = songById(ui_, id_);
        r = Value::integer(0);
        if (!s) return false;
        // (key ...) lists: get_data (rank guitar) / has_data album_name.
        auto keyOf = [&](size_t i, std::string& sub) {
            std::string k;
            if (i < args.size()) {
                const Value v = in.evalValue(args[i]);
                if (v.type == Value::Type::Array && v.array && !v.array->empty()) {
                    // An array's elements are evaluated by the receiver
                    // ((rank $part): the part in $part) [I: DataArray::Sym].
                    k = in.evalValue((*v.array)[0]).str();
                    if (v.array->size() > 1) sub = in.evalValue((*v.array)[1]).str();
                } else {
                    k = v.str();
                }
            }
            return k;
        };
        if (msg == "artist") return r = Value::string(s->artist), true;
        if (msg == "name" || msg == "title") return r = Value::string(s->name), true;
        if (msg == "short_name" || msg == "song") return r = Value::symbol(s->id), true;
        if (msg == "is_cover") return r = Value::integer(s->master ? 0 : 1), true;
        if (msg == "genre") return r = Value::symbol(s->genre), true;
        if (msg == "decade") return r = Value::symbol(s->decade), true;
        const AlbumData* album = albumOf(ui_, s->id);
        if (msg == "year_released") return r = Value::integer(album ? album->year : 0), true;
        if (msg == "first_char") return r = Value::symbol(firstChar(s->name)), true;
        if (msg == "album_art_path") return r = Value::string(album && album->art ? albumArtPath(*s) : "image/blank_album_art_keep.png"), true;
        if (msg == "has_data" || msg == "get_data") {
            std::string sub;
            const std::string k = keyOf(0, sub);
            Value v = Value::integer(0);
            if (k == "genre" && !s->genre.empty()) v = Value::symbol(s->genre);
            else if (k == "album_art") v = Value::integer(album && album->art ? 1 : 0);
            else if (k == "album_name" && album && !album->name.empty()) v = Value::string(album->name);
            else if (k == "year_released" && album && album->year > 0) v = Value::integer(album->year);
            else if (k == "decade" && !s->decade.empty()) v = Value::symbol(s->decade);
            else if (k == "rank") {
                auto it = s->rank.find(sub);
                if (it != s->rank.end()) v = Value::integer(it->second);
            }
            return r = msg == "has_data" ? Value::integer(v.truthy() ? 1 : 0) : v, true;
        }
        return false;
    }
    // config/song_select.dta: SONG_SELECT_ALPHA_SYMBOLS, A..Z, else store_nonalpha_group.
    static std::string firstChar(const std::string& name) {
        std::string n = name;
        // [I] a leading "The " is kept (the original's rule is not read).
        for (char c : n)
            if (!std::isspace(static_cast<unsigned char>(c))) {
                const char u = char(std::toupper(static_cast<unsigned char>(c)));
                return u >= 'A' && u <= 'Z' ? std::string(1, u) : std::string("store_nonalpha_group");
            }
        return "store_nonalpha_group";
    }

private:
    UiManager& ui_;
    std::string id_;
};

constexpr const char* kSortPart = "guitar";

class SongOfferProvider : public ListProvider {
public:
    explicit SongOfferProvider(UiManager& ui) : ListProvider("song_offer_provider", "SongOfferProvider"), ui_(ui) {}

    void initData() override { build(); }
    int numData() override { return build(), int(rows_.size()); }
    std::string symbol(int i) override {
        build();
        return i >= 0 && i < int(rows_.size()) ? rows_[size_t(i)].sym : std::string();
    }
    bool active(int i) override { return build(), i >= 0 && i < int(rows_.size()) && !rows_[size_t(i)].header; }
    // The list's rows as "<kind>:<symbol>" (walk checks): h heading, f function, s song.
    std::string describe(int n) {
        build();
        std::string out;
        for (size_t i = 0; i < rows_.size() && int(i) < n; ++i)
            out += (out.empty() ? "" : ",") + std::string(rows_[i].header ? "h:" : rows_[i].function ? "f:" : "s:") + rows_[i].sym;
        return out;
    }
    void rows(std::vector<gfx::UiView::ListRow>& out, int selected, int& selectedRow) override {
        build();
        out.clear();
        for (size_t i = 0; i < rows_.size(); ++i) {
            const Row& d = rows_[i];
            gfx::UiView::ListRow r;
            if (d.function) {
                r.texts["song.lbl"] = ui_.localize(d.sym);
                r.mats["song.mesh"] = "*";
            } else if (d.header) {
                r.texts["group.lbl"] = ui_.localize(d.sym);
                r.texts["song_count.lbl"] = countText(int(i));
                r.mats["group.mesh"] = "*";
            } else {
                const SongInfo* s = songById(ui_, d.sym);
                r.texts["song.lbl"] = s ? s->name : d.sym;
                r.mats["song.mesh"] = "*";
            }
            out.push_back(std::move(r));
        }
        selectedRow = std::clamp(selected, 0, std::max(0, int(out.size()) - 1));
    }

    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        build();
        r = Value::integer(0);
        const int ix = argInt(args, 0);
        auto row = [&](int i) -> const Row* { return i >= 0 && i < int(rows_.size()) ? &rows_[size_t(i)] : nullptr; };
        if (msg == "get" && !args.empty()) {
            const std::string k = argStr(args, 0);
            if (k == "is_leaderboards") return r = Value::integer(leaderboards_ ? 1 : 0), true;
            return true;  // setlist_provider / group_provider / sort_provider: none [I]
        }
        if (msg == "set" && args.size() > 1) {
            if (argStr(args, 0) == "is_leaderboards") leaderboards_ = args[1].truthy();
            return true;
        }
        if (msg == "get_setlist_mode" || msg == "are_headers_selectable") return true;
        if (msg == "set_setlist_mode" || msg == "set_remote_highlight" || msg == "play_preview" || msg == "unload" || msg == "set_sort" ||
            msg == "next_sort")
            return true;
        if (msg == "num_data") return r = Value::integer(int(rows_.size())), true;
        if (msg == "data_symbol") return r = Value::symbol(row(ix) ? row(ix)->sym : std::string()), true;
        if (msg == "data_index") {
            const std::string s = argStr(args, 0);
            for (size_t i = 0; i < rows_.size(); ++i)
                if (!rows_[i].header && rows_[i].sym == s) return r = Value::integer(int(i)), true;
            return r = Value::integer(-1), true;
        }
        if (msg == "is_song") return r = Value::integer(row(ix) && row(ix)->song() ? 1 : 0), true;
        if (msg == "is_header") return r = Value::integer(row(ix) && row(ix)->header ? 1 : 0), true;
        if (msg == "is_function") return r = Value::integer(row(ix) && row(ix)->function ? 1 : 0), true;
        if (msg == "is_subheader" || msg == "is_disabled") return true;
        if (msg == "get_song_offer") {
            const Row* d = row(ix);
            const SongInfo* s = d && d->song() ? songById(ui_, d->sym) : nullptr;
            return r = Value::obj(s ? offer(*s) : nullptr), true;
        }
        if (msg == "get_selected_song") {
            const Row* d = row(ix);
            if (d && d->function && d->sym == "random_song") {
                // Any listed song [I: the original's pick is not read].
                std::vector<const Row*> songs;
                for (const Row& x : rows_)
                    if (x.song()) songs.push_back(&x);
                if (!songs.empty()) return r = Value::symbol(songs[size_t(SDL_rand(Sint32(songs.size())))]->sym), true;
            }
            return r = Value::symbol(d && d->song() ? d->sym : std::string()), true;
        }
        if (msg == "get_header_song_count" || msg == "get_header_disc_song_count") return r = Value::integer(headerCount(ix)), true;
        if (msg == "get_header_download_song_count") return true;
        if (msg == "current_sort") return r = Value::symbol("by_difficulty"), true;
        if (msg == "sort_difficulty_part") return r = Value::symbol(kSortPart), true;
        if (msg == "get_current_shortcut") {
            for (int i = std::min(ix, int(rows_.size()) - 1); i >= 0; --i)
                if (rows_[size_t(i)].header) return r = Value::symbol(rows_[size_t(i)].sym), true;
            return r = Value::symbol(""), true;
        }
        if (msg == "get_next_header") {
            for (int i = ix + 1; i < int(rows_.size()); ++i)
                if (rows_[size_t(i)].header) return r = Value::integer(i), true;
            return r = Value::integer(ix), true;
        }
        if (msg == "init_highlight") {
            // The first row the cursor can take: (Random Song) [I: the reference capture].
            highlighted_ = 0;
            while (highlighted_ < int(rows_.size()) && rows_[size_t(highlighted_)].header) ++highlighted_;
            return true;
        }
        if (msg == "set_highlighted_ix") return highlighted_ = ix, true;
        if (msg == "get_highlighted_ix" || msg == "get_remote_highlight") return r = Value::integer(std::max(0, highlighted_)), true;
        (void)in;
        return false;
    }

private:
    struct Row {
        bool header;
        std::string sym;  // a heading's token (generic_tier1 ..), a function (random_song) or a song's id
        bool function = false;
        bool song() const { return !header && !function; }
    };
    void build() {
        if (built_) return;
        built_ = true;
        rows_.clear();
        std::vector<const SongInfo*> songs;
        for (const SongInfo& s : ui_.host().songs())
            if (!s.tutorial && !s.foreign()) songs.push_back(&s);
        auto key = [](const std::string& n) {
            std::string k;
            for (char c : n) k += char(std::tolower(static_cast<unsigned char>(c)));
            return k;
        };
        // The function rows first [I: the reference capture's order].
        for (const char* f : {"random_song", "make_a_setlist"}) {
            Row x{false, f};
            x.function = true;
            rows_.push_back(x);
        }
        // by_difficulty (config/song_select.dta): cmp (kSTRank part)
        // (kSTArtist) (kSTName), a heading per {song_mgr rank_tier_token
        // {song_mgr rank_tier rank part}} [C data]; the part guitar [I: the
        // reference's WARMUP rows Eye of the Tiger, Float On, Today, Hungry
        // Like the Wolf, Cool for Cats ... follow the guitar ranks 100, 104,
        // 108, 112, 116 of songs.dta; the band ranks give another order];
        // names and artists case-insensitive [I].
        const std::string part = kSortPart;
        auto rankOf = [&](const SongInfo* s) {
            auto it = s->rank.find(part);
            return it != s->rank.end() ? it->second : 0;
        };
        std::stable_sort(songs.begin(), songs.end(), [&](const SongInfo* a, const SongInfo* b) {
            if (rankOf(a) != rankOf(b)) return rankOf(a) < rankOf(b);
            if (key(a->artist) != key(b->artist)) return key(a->artist) < key(b->artist);
            return key(a->name) < key(b->name);
        });
        Interp& in = ui_.interp();
        std::string last;
        for (const SongInfo* s : songs) {
            const Value tier = in.send("song_mgr", "rank_tier", {Value::integer(rankOf(s)), Value::symbol(part)}, false);
            const std::string g = in.send("song_mgr", "rank_tier_token", {tier}, false).str();
            if (g != last) rows_.push_back({true, g}), last = g;
            rows_.push_back({false, s->id});
        }
        if (SDL_getenv("GD08_UILOG")) SDL_Log("ui: song_offer_provider: %d songs by_difficulty (%s), %d rows: %s", int(songs.size()), part.c_str(), int(rows_.size()), describe(8).c_str());
    }
    int headerCount(int ix) const {
        if (ix < 0 || ix >= int(rows_.size()) || !rows_[size_t(ix)].header) return 0;
        int n = 0;
        for (size_t i = size_t(ix) + 1; i < rows_.size() && !rows_[i].header; ++i) ++n;
        return n;
    }
    std::string countText(int ix) const {
        const int n = headerCount(ix);
        std::string f = ui_.localize("song_select_song_count");
        char buf[128];
        if (f.find('%') != std::string::npos) std::snprintf(buf, sizeof buf, f.c_str(), n);
        else std::snprintf(buf, sizeof buf, "%d", n);
        return "(" + std::string(buf) + ")";  // C15: "(11 SONGS)" in the reference [I]
    }
    ScriptObject* offer(const SongInfo& s) {
        for (auto& o : offers_)
            if (o->name() == "offer_" + s.id) return o.get();
        offers_.push_back(std::make_unique<SongOfferObj>(ui_, s));
        return offers_.back().get();
    }

    UiManager& ui_;
    bool built_ = false, leaderboards_ = false;
    std::vector<Row> rows_;
    int highlighted_ = 0;
    std::vector<std::unique_ptr<SongOfferObj>> offers_;
};

// meta_performer (RB2's MetaPerformer): the quickplay song the list chose.
class MetaPerformerObj : public ScriptObject {
public:
    explicit MetaPerformerObj(UiManager& ui) : ScriptObject("meta_performer", "MetaPerformer"), ui_(ui) {}
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "set_song" || msg == "set_any_song") {
            if (msg == "set_song" && !args.empty()) ui_.session().song = argStr(args, 0), completed_ = false;
            return true;
        }
        if (msg == "song") return r = Value::symbol(ui_.session().song), true;
        // The quickplay setlist: the one song chosen [I].
        if (msg == "num_songs") return r = Value::integer(ui_.session().song.empty() ? 0 : 1), true;
        if (msg == "songs") return r = Value::list({Value::symbol(ui_.session().song)}), true;
        if (msg == "previous_song_selection") return r = Value::integer(-1), true;
        if (msg == "next_any_index") return true;  // 0: no setlist [I]
        if (msg == "song_select_user") return true;  // none: the leader is local [I]
        if (msg == "reset_songs" || msg == "finalize_setlist" || msg == "set_song_select_sync" || msg == "sync_now") return true;
        // Card C8: the one-song setlist is its first and last song (modes.dta
        // endgame_screen: is_last_song -> coop_endgame_screen, else
        // nextsong_screen) and, once played, complete; the song just played
        // is the completed one (endgame_helpers.dta set_results heading) [I].
        if (msg == "is_last_song" || msg == "is_first_song" || msg == "has_sync_permission") return r = Value::integer(1), true;
        if (msg == "complete_song") return completed_ = true, true;
        if (msg == "is_set_complete") return r = Value::integer(completed_ ? 1 : 0), true;
        if (msg == "num_completed") return r = Value::integer(completed_ ? 1 : 0), true;
        if (msg == "completed_song") return r = Value::symbol(ui_.session().song), true;
        if (msg == "restart" || msg == "revert_song_selection") return completed_ = false, true;
        if (msg == "advance_song" || msg == "advance_song_select_user") return true;
        // No part forced (seldiff.dta limit_track), no lowest difficulty [I].
        if (msg == "required_part") return r = Value::symbol(""), true;
        if (msg == "min_difficulty_select") return true;
        if (msg == "is_winning") return r = Value::integer(1), true;
        return false;
    }

private:
    UiManager& ui_;
    bool completed_ = false;
};

}  // namespace

void installRb2SongSelect(UiManager& ui, Interp& in, std::vector<std::unique_ptr<ScriptObject>>& owned) {
    std::vector<std::unique_ptr<ScriptObject>> made;
    made.push_back(std::make_unique<SongOfferProvider>(ui));
    made.push_back(std::make_unique<MetaPerformerObj>(ui));
    for (auto& o : made) {
        if (in.findObject(o->name())) continue;
        in.registerObject(o.get());
        owned.push_back(std::move(o));
    }
    // Rock Band 2's users (BandUser: user_mgr get_band_user <n>, session_mgr
    // get_leader_user, gamecfg foreach_user) are the port's player configs,
    // which answer the same messages (get_controller_type, set_track_type,
    // is_ready, get_char ...); the leader is player 0 [I].
    class UserMgrObj : public ScriptObject {
    public:
        UserMgrObj() : ScriptObject("user_mgr", "UserMgr") {}
        bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
            if (msg == "get_band_user" || msg == "get_user") {
                const int n = std::clamp(argInt(args, 0, 0), 0, 3);
                return r = in.send("game", "get_player_config", {Value::integer(n)}), true;
            }
            // The port's local players are signed in (as platform_mgr
            // is_player_signed_in answers), offline: no online privilege
            // (main.dta main_worldtour_panel: LOCAL TOUR goes on to the band
            // select, XBOX LIVE TOUR to its sign-in message) [I, C12].
            if (msg == "is_any_user_signed_in") return r = Value::integer(1), true;
            if (msg == "does_any_user_have_online_privilege") return r = Value::integer(0), true;
            return false;
        }
    };
    if (!in.findObject("user_mgr")) {
        auto u = std::make_unique<UserMgrObj>();
        in.registerObject(u.get());
        owned.push_back(std::move(u));
    }
    for (const char* m : {"foreach_user"}) {
        in.lazyMessages.push_back(m);
        in.byNameMessages.push_back(m);
    }
    // {random_venue} (ui/gen/song_select.dta move_on_quickplay: game set_venue
    // {random_venue}): the original's pick is not in the data; the port's
    // venue for the chosen song, as `--song` plays it (venues::forSong) [I].
    in.addBuiltin("random_venue", [&ui](Interp&, const DataNode&) {
        const SongInfo* s = songById(ui, ui.session().song);
        return Value::symbol(s ? venues::forSong(ui.data(), *s) : venues::names().back());
    });
    // {is_leader_local} (ui/gen/song_select.dta move_on): the port's players are all local [I].
    in.addBuiltin("is_leader_local", [](Interp&, const DataNode&) { return Value::integer(1); });
}

}  // namespace ui
