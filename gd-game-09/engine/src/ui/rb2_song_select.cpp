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
//   Song); C24: a new save's songs (modes.dta unlock_song_initial_num,
//   the lowest band ranks), every sort of config/song_select.dta;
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
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <tuple>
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

bool rbUnlockAllSongs();  // rb_natives.cpp: profile_mgr unlock_all_songs ran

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
    std::string venue;  // C4: The Beatles' top-level (venue dreamscape) [C data: songs.dtb]
    std::string recorded;  // C13: (date_recorded "1967-10-02") [C data: songs.dtb]
    std::string released;  // C15: (date_released "1963-01-01") [C data: songs.dtb]
    int track = 0;         // C15: (album_track_number 9) [C data: songs.dtb]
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
                // C4: The Beatles' songs name no (album_art) or (year_released):
                // each has its art beside its midi (songs/hellogoodbye/gen/
                // hellogoodbye_keep.png_xbox) and a (date_released "1967-11-24")
                // [C data: songs.dtb, the archive]. GD09_ALBUMART_LEGACY=1: as RB2.
                static const bool artLegacy = SDL_getenv("GD09_ALBUMART_LEGACY") != nullptr;
                if (!artLegacy) {
                    if (const DataNode* v = e.find("date_released"); a.year == 0 && v && v->children.size() > 1)
                        a.year = std::atoi(v->textAt(1).c_str());
                    if (const DataNode* sn = e.find("song"); !a.art && sn)
                        if (const DataNode* n = sn->find("name"); n && n->children.size() > 1) {
                            const std::string base = n->textAt(1);
                            const size_t sl = base.rfind('/');
                            if (sl != std::string::npos)
                                a.art = ui.data().exists(base.substr(0, sl) + "/gen/" + base.substr(sl + 1) + "_keep.png_xbox");
                        }
                }
                if (const DataNode* v = e.find("venue"); v && v->children.size() > 1) a.venue = v->textAt(1);
                if (const DataNode* v = e.find("date_recorded"); v && v->children.size() > 1) a.recorded = v->textAt(1);
                if (const DataNode* v = e.find("date_released"); v && v->children.size() > 1) a.released = v->textAt(1);
                if (const DataNode* v = e.find("album_track_number"); v && v->children.size() > 1) a.track = v->intAt(1);
                all[e.children[0].s] = a;
            }
        } catch (const std::exception& ex) {
            SDL_Log("ui: songs.dtb album data: %s", ex.what());
        }
    }
    auto it = all.find(id);
    return it != all.end() ? &it->second : nullptr;
}
}  // namespace
// C4: the song's (venue x) (The Beatles' songs.dtb) for the loading panel.
std::string rbSongVenue(UiManager& ui, const std::string& id) {
    const AlbumData* a = albumOf(ui, id);
    return a ? a->venue : std::string();
}
// C13: the song's (date_recorded "YYYY-MM-DD") for the loading panel's date.lbl.
std::string rbSongRecorded(UiManager& ui, const std::string& id) {
    const AlbumData* a = albumOf(ui, id);
    return a ? a->recorded : std::string();
}
namespace {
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

// C17 (Make A Setlist): the quickplay setlist, shared by song_offer_provider
// (get/set_setlist_mode, its setlist_provider) and meta_performer (set_song
// adds, next_any_index, revert_song_selection, finalize_setlist,
// advance_song, is_last_song) as ui/gen/song_select.dta and
// endgame_helpers.dta use them [C data: the messages]; the setlist's limit
// and the provider's rows are [I].
struct Setlist {
    bool mode = false;
    std::vector<std::string> songs;
    int playing = 0;  // the setlist song now played (finalize_setlist: 0, advance_song: +1)
    static constexpr int kMax = 20;  // [I]
    // A3-116: in the tour's song list (Make a Setlist) the gig's set list,
    // its open slots "any" (rules2 8.5); empty elsewhere.
    std::vector<std::string> tourSlots;
};
Setlist& setlist() {
    static Setlist s;
    return s;
}

// The details card's setlist.lst (song_select.dta init_setlist_mode): the
// songs added so far, by name [I: the list's row labels].
class SetlistProvider : public ListProvider {
public:
    explicit SetlistProvider(UiManager& ui) : ListProvider("setlist_provider", "SetlistProvider"), ui_(ui) {}
    // Audit 3 E (A3-038): numbered slots "1. <title>" .. the next one
    // "N. (Choosing...)", the rest "N. -", six at least.
    // GD09_SETLISTSLOTS_LEGACY=1: the bare titles.
    static bool slotsLegacy() { return SDL_getenv("GD09_SETLISTSLOTS_LEGACY") != nullptr; }
    int numData() override {
        if (!setlist().tourSlots.empty()) return int(setlist().tourSlots.size());
        const int n = int(setlist().songs.size());
        return slotsLegacy() ? n : std::max(6, std::min(Setlist::kMax, n + 1));
    }
    std::string symbol(int i) override { return i >= 0 && i < int(setlist().songs.size()) ? setlist().songs[size_t(i)] : std::string(); }
    void rows(std::vector<gfx::UiView::ListRow>& out, int sel, int& selRow) override {
        out.clear();
        if (const std::vector<std::string>& slots = setlist().tourSlots; !slots.empty()) {
            bool choosing = false;
            for (size_t i = 0; i < slots.size(); ++i) {
                gfx::UiView::ListRow r;
                std::string n;
                if (slots[i] == "any") {
                    n = choosing ? std::string("-") : ui_.localize("choosing");
                    choosing = true;
                } else {
                    const SongInfo* si = songById(ui_, slots[i]);
                    n = si ? si->name : slots[i];
                }
                n = std::to_string(i + 1) + ". " + n;
                r.texts["song.lbl"] = n, r.texts["name.lbl"] = n, r.texts["list.lbl"] = n;
                out.push_back(std::move(r));
            }
            selRow = std::clamp(sel, 0, std::max(0, int(out.size()) - 1));
            return;
        }
        const std::vector<std::string>& songs = setlist().songs;
        for (int i = 0; i < numData(); ++i) {
            gfx::UiView::ListRow r;
            std::string n;
            if (i < int(songs.size())) {
                const SongInfo* s = songById(ui_, songs[size_t(i)]);
                n = s ? s->name : songs[size_t(i)];
            } else {
                n = i == int(songs.size()) ? ui_.localize("choosing") : std::string("-");
            }
            if (!slotsLegacy()) n = std::to_string(i + 1) + ". " + n;
            r.texts["song.lbl"] = n, r.texts["name.lbl"] = n, r.texts["list.lbl"] = n;
            out.push_back(std::move(r));
        }
        selRow = std::clamp(sel, 0, std::max(0, int(out.size()) - 1));
    }
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "num_data") return r = Value::integer(numData()), true;
        if (msg == "data_symbol") return r = Value::symbol(symbol(argInt(args, 0))), true;
        return false;
    }

private:
    UiManager& ui_;
};

// Audit 3 E (A3-035): the category menu's lists (song_select.dta
// shortcut_enter: group.lst on {song_offer_provider get group_provider}, the
// current sort's headings, or sort_provider, the sorts): one row per token,
// localized [I: the rows' label names].
class TokenListProvider : public ListProvider {
public:
    TokenListProvider(UiManager& ui, const char* name, std::function<std::vector<std::string>()> tokens)
        : ListProvider(name, "TokenListProvider"), ui_(ui), tokens_(std::move(tokens)) {}
    int numData() override { return int(tokens_().size()); }
    std::string symbol(int i) override {
        const std::vector<std::string> t = tokens_();
        return i >= 0 && i < int(t.size()) ? t[size_t(i)] : std::string();
    }
    void rows(std::vector<gfx::UiView::ListRow>& out, int sel, int& selRow) override {
        out.clear();
        for (const std::string& tok : tokens_()) {
            gfx::UiView::ListRow r;
            const std::string n = ui_.localize(tok);
            for (const char* k : {"group.lbl", "song.lbl", "name.lbl", "list.lbl", "label.lbl", "item.lbl"}) r.texts[k] = n;
            out.push_back(std::move(r));
        }
        selRow = std::clamp(sel, 0, std::max(0, int(out.size()) - 1));
    }
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "num_data") return r = Value::integer(numData()), true;
        if (msg == "data_symbol") return r = Value::symbol(symbol(argInt(args, 0))), true;
        return false;
    }

private:
    UiManager& ui_;
    std::function<std::vector<std::string>()> tokens_;
};

// The Beatles: Rock Band's song list node ({song_offer_provider
// get_highlight_item}: song_select.dta refresh_details / refresh_song):
// get_node_type (macros.dta kNodeHeader 2, kNodeSong 4, kNodeFunction 5),
// get_token, get_index, album_art_path, year_released, get_song_count,
// get_disc_count, get_download_count [C data: the messages; I: the
// answers beyond the song data].
class SongNodeObj : public ScriptObject {
public:
    SongNodeObj(UiManager& ui, std::string name) : ScriptObject(std::move(name), "SongNode"), ui_(ui) {}
    int type = 0, index = -1, count = 0;
    std::string token;
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>&, Value& r) override {
        r = Value::integer(0);
        if (msg == "get_node_type") return r = Value::integer(type), true;
        if (msg == "get_token") return r = Value::symbol(token), true;
        if (msg == "get_index") return r = Value::integer(index), true;
        if (msg == "get_song_count" || msg == "get_disc_count") return r = Value::integer(count), true;
        if (msg == "get_download_count") return true;
        const SongInfo* s = type == 4 ? songById(ui_, token) : nullptr;
        const AlbumData* album = s ? albumOf(ui_, s->id) : nullptr;
        if (msg == "year_released") return r = Value::integer(album ? album->year : 0), true;
        if (msg == "album_art_path") {
            // C4: a function or header row's picture: ui/image/gen/
            // song_select_random_keep (a "?" over the clouds: [Mystery Song]),
            // song_select_setlist_keep (the setlist rows), song_select_header_keep
            // [C data: the archive's textures; I: the pairing by name; the
            // reference shows the "?" for [Mystery Song], 16_song_select].
            // GD09_ALBUMART_LEGACY=1: the blank art.
            static const bool artLegacy = SDL_getenv("GD09_ALBUMART_LEGACY") != nullptr;
            std::string tex = s && album && album->art ? albumArtPath(*s) : "image/blank_album_art_keep.png";
            if (!artLegacy && type == 5)
                tex = token == "random_song" ? "image/song_select_random_keep.png"
                      : (token == "make_a_setlist" || token == "play_setlist") ? "image/song_select_setlist_keep.png"
                                                                               : tex;
            if (!artLegacy && (type == 2 || type == 3)) tex = "image/song_select_header_keep.png";
            return r = Value::string(tex), true;
        }
        if (msg == "get_album_name" || msg == "album_name") return r = Value::string(album ? album->name : std::string()), true;
        return false;
    }

private:
    UiManager& ui_;
};

class SongOfferProvider : public ListProvider {
public:
    explicit SongOfferProvider(UiManager& ui) : ListProvider("song_offer_provider", "SongOfferProvider"), ui_(ui) {}

    void initData() override { build(); }
    int numData() override { return build(), int(rows_.size()); }
    std::string symbol(int i) override {
        build();
        return i >= 0 && i < int(rows_.size()) ? rows_[size_t(i)].sym : std::string();
    }
    bool active(int i) override { return build(), i >= 0 && i < int(rows_.size()) && !rows_[size_t(i)].header && !(rows_[size_t(i)].song() && pickedInSetlist(rows_[size_t(i)].sym)); }
    static bool pickedInSetlist(const std::string& id) {
        if (SDL_getenv("GD09_SETLISTSLOTS_LEGACY") || !setlist().mode) return false;
        return std::find(setlist().songs.begin(), setlist().songs.end(), id) != setlist().songs.end();
    }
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
                // The game icon before the title (C17, the reference's round
                // "2"): list_song_select_browser.milo's rb2_icon.lbl, a
                // button_icon label whose text is "d" (rb1_icon.lbl "D");
                // the disc's songs are Rock Band 2's [C data].
                r.texts["rb2_icon.lbl"] = "d";
                // C15: The Beatles' row (list_song_select_browser.milo) has
                // disc.lbl, an icons_story label whose own text is "c" (the
                // vinyl record; dlc.lbl's "e" the download arrow), before
                // every disc song's title (xref3 q_sort_*: a record on each
                // row) [C data: the labels' text; I: the disc songs take
                // disc.lbl]. GD09_ROWICON_LEGACY=1: no icon.
                static const bool rowIconLegacy = SDL_getenv("GD09_ROWICON_LEGACY") != nullptr;
                if (!rowIconLegacy) r.texts["disc.lbl"] = "c";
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
            if (k == "setlist_provider") {
                if (!setlistProvider_) {
                    setlistProvider_ = std::make_unique<SetlistProvider>(ui_);
                    in.registerObject(setlistProvider_.get());
                }
                return r = Value::obj(setlistProvider_.get()), true;
            }
            // Audit 3 E: the category menu's providers (GD09_CATMENU_LEGACY=1: none).
            if (!SDL_getenv("GD09_CATMENU_LEGACY") && (k == "group_provider" || k == "sort_provider")) {
                auto& p = k == "group_provider" ? groupProvider_ : sortProvider_;
                if (!p) {
                    if (k == "group_provider")
                        p = std::make_unique<TokenListProvider>(ui_, "group_provider", [this] {
                            build();
                            std::vector<std::string> t;
                            for (const Row& x : rows_)
                                if (x.header) t.push_back(x.sym);
                            return t;
                        });
                    else
                        p = std::make_unique<TokenListProvider>(ui_, "sort_provider", [] { return sorts(); });
                    in.registerObject(p.get());
                }
                return r = Value::obj(p.get()), true;
            }
            return true;
        }
        if (msg == "set" && args.size() > 1) {
            if (argStr(args, 0) == "is_leaderboards") {
                if (leaderboards_ != args[1].truthy()) built_ = false;  // A3-023: its own rows
                leaderboards_ = args[1].truthy();
            }
            return true;
        }
        if (msg == "get_setlist_mode") return r = Value::integer(setlist().mode ? 1 : 0), true;
        // C37 (GAP-056): quick play's headers are selectable (a held confirm
        // starts a setlist): song_select.dta update_helpbar then gives CHOOSE
        // SONG its HOLD TO MAKE A SETLIST turn, as the original's footer
        // shows; not on tour's song list [I: the tour's not compared]. The
        // held confirm itself is not timed by the port.
        if (msg == "are_headers_selectable") {
            const std::string mode = in.send("gamemode", "get", {Value::symbol("song_select_mode")}, false).str();
            // A3-014: practice has no setlist either (the original's practice
            // list: (Random Song) then WARMUP, CHOOSE SONG without HOLD TO
            // MAKE A SETLIST, fa/orig/st/nA_pr1.png). GD09_PRACTICE_SETLIST_LEGACY=1: offered.
            static const bool legacy = SDL_getenv("GD09_PRACTICE_SETLIST_LEGACY") != nullptr;
            return r = Value::integer(mode == "song_select_tour" || (!legacy && mode == "song_select_practice") ? 0 : 1), true;
        }
        if (msg == "set_setlist_mode") {
            const bool on = !args.empty() && args[0].truthy();
            if (on != setlist().mode) {
                // Off keeps the songs: loading.dta turns the mode off as the
                // setlist starts playing (reset_songs clears it).
                // Audit 3 E: the held song stays highlighted (it becomes pick 1).
                const std::string keep = highlighted_ >= 0 && highlighted_ < int(rows_.size()) && rows_[size_t(highlighted_)].song() ? rows_[size_t(highlighted_)].sym : std::string();
                setlist().mode = on;
                built_ = false;
                build();
                if (!keep.empty())
                    for (size_t i = 0; i < rows_.size(); ++i)
                        if (rows_[i].song() && rows_[i].sym == keep) highlighted_ = int(i), keepHighlight_ = true;
            }
            if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: song_offer_provider setlist mode %s", on ? "on" : "off");
            return true;
        }
        // CHANGE SORTING (song_select.dta kAction_ViewModify: next_sort,
        // sync_sort_method, init_highlight) cycles config/song_select.dta's
        // sorts in their order; set_sort picks one by name (card C24).
        if (msg == "next_sort" || msg == "set_sort") {
            const std::vector<std::string>& all = sorts();
            if (msg == "next_sort") sort_ = (sort_ + 1) % int(all.size());
            else
                for (int k = 0; k < int(all.size()); ++k)
                    if (argStr(args, 0) == all[size_t(k)]) sort_ = k;
            built_ = false;
            build();
            highlighted_ = 0;
            // C15: The Beatles' kAction_ViewModify sends only next_sort (no
            // sync_sort_method / init_highlight as RB2's script did), so the
            // list, its sort label and the details redraw from here, as the
            // original's list does at once (xref3 q_sort_1..5: the cursor
            // back on [Mystery Song]) [I: the original's provider is not
            // read]. GD09_SORTREFRESH_LEGACY=1: nothing redrawn (audit a2 D3:
            // the label stayed BY DIFFICULTY).
            static const bool refreshLegacy = SDL_getenv("GD09_SORTREFRESH_LEGACY") != nullptr;
            if (msg == "next_sort" && !refreshLegacy)
                if (ScriptObject* panel = in.findObject("song_select_panel")) {
                    ui_.callScript(panel, "refresh_selected_song");
                    ui_.callScript(panel, "update_helpbar");
                }
            return true;
        }
        if (msg == "set_remote_highlight" || msg == "play_preview" || msg == "unload") return true;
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
        if (msg == "is_subheader") return true;
        // Audit 3 E (A3-038): a song already in the setlist is greyed and
        // cannot be picked again. GD09_SETLISTSLOTS_LEGACY=1: never.
        if (msg == "is_disabled") return r = Value::integer(row(ix) && row(ix)->song() && pickedInSetlist(row(ix)->sym) ? 1 : 0), true;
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
            if (d && d->function && d->sym == "career") return r = Value::symbol("career"), true;  // A3-023
            return r = Value::symbol(d && d->song() ? d->sym : std::string()), true;
        }
        // A heading chosen in setlist mode adds its songs (song_select.dta
        // SELECT_MSG: the count added; all of them plays the setlist) (C17).
        if (msg == "select_header") {
            int added = 0;
            for (size_t i = size_t(std::max(0, ix)) + 1; i < rows_.size() && !rows_[i].header; ++i) {
                if (!rows_[i].song()) continue;
                if (int(setlist().songs.size()) >= Setlist::kMax) return r = Value::integer(added ? added : -1), true;
                in.send("meta_performer", "set_song", {Value::symbol(rows_[i].sym)}, false);
                ++added;
            }
            if (added) in.send("meta_performer", "finalize_setlist", {}, false);
            return r = Value::integer(added), true;
        }
        if (msg == "get_header_song_count" || msg == "get_header_disc_song_count") return r = Value::integer(headerCount(ix)), true;
        if (msg == "get_header_download_song_count") return true;
        if (msg == "current_sort") return r = Value::symbol(sorts()[size_t(sort_)]), true;
        if (msg == "sort_difficulty_part") return r = Value::symbol(sortPart()), true;
        if (msg == "get_current_shortcut") {
            for (int i = std::min(ix, int(rows_.size()) - 1); i >= 0; --i)
                if (rows_[size_t(i)].header) return r = Value::symbol(rows_[size_t(i)].sym), true;
            return r = Value::symbol(""), true;
        }
        if (msg == "shortcut_to_selectable_pos") {
            const std::string sym = argStr(args, 0);
            for (size_t i = 0; i < rows_.size(); ++i)
                if (rows_[i].header && rows_[i].sym == sym) return r = Value::integer(int(i)), true;
            return r = Value::integer(highlighted_), true;
        }
        if (msg == "get_next_header") {
            for (int i = ix + 1; i < int(rows_.size()); ++i)
                if (rows_[size_t(i)].header) return r = Value::integer(i), true;
            return r = Value::integer(ix), true;
        }
        if (msg == "init_highlight") {
            // The first row the cursor can take: (Random Song) [I: the reference capture].
            // C17: adding songs to a setlist keeps the cursor where it was [I].
            if (setlist().mode && !setlist().songs.empty() && highlighted_ > 1 && highlighted_ < int(rows_.size())) {
                // Audit 3 E (A3-038): after a pick the focus moves on to the
                // next song that can be picked. GD09_SETLISTSLOTS_LEGACY=1: stays.
                if (!SDL_getenv("GD09_SETLISTSLOTS_LEGACY") && !keepHighlight_)
                    for (int i = highlighted_; i < int(rows_.size()); ++i)
                        if (rows_[size_t(i)].song() && !pickedInSetlist(rows_[size_t(i)].sym)) {
                            highlighted_ = i;
                            break;
                        }
                keepHighlight_ = false;
                return true;
            }
            if (setlist().mode && keepHighlight_ && highlighted_ > 0 && highlighted_ < int(rows_.size())) return keepHighlight_ = false, true;
            keepHighlight_ = false;
            highlighted_ = 0;
            while (highlighted_ < int(rows_.size()) && rows_[size_t(highlighted_)].header) ++highlighted_;
            return true;
        }
        // The Beatles: Rock Band's song list (song_select.dta: SongSelectPanel
        // over a SongOfferProvider with nodes and sorts) [C data: the
        // messages; I: the answers]. A song chosen goes on to the mode's
        // ready screen (song_select_panel move_on_quickplay); setlists and
        // the sort shortcuts are not done.
        if (msg == "enter") {
            built_ = false;
            build();
            if (highlighted_ < 0 || highlighted_ >= int(rows_.size()) || rows_[size_t(highlighted_)].header) {
                highlighted_ = 0;
                while (highlighted_ < int(rows_.size()) && rows_[size_t(highlighted_)].header) ++highlighted_;
            }
            // C4: the details card's setlist.grp (its "SETLIST" heading and
            // list) shows only in setlist mode (song_select.dta
            // on_change_setlist_mode hides it otherwise) [C data]; the milo's
            // saved pose shows it, and the reference's card has no SETLIST
            // (16_song_select). The card is told the mode on entering [I].
            // GD09_SETLISTGRP_LEGACY=1: not told (SETLIST stays).
            if (!SDL_getenv("GD09_SETLISTGRP_LEGACY") && in.findObject("song_select_details_panel"))
                in.send("song_select_details_panel", "on_change_setlist_mode", {}, false);
            return true;
        }
        if (msg == "exit" || msg == "clear_saved_highlight" || msg == "move_back") return true;
        if (msg == "get_highlight_item") return r = Value::obj(node(highlighted_)), true;
        if (msg == "get_current_sort") {
            if (!sortObj_) {
                sortObj_ = std::make_unique<SortObj>(*this);
                in.registerObject(sortObj_.get());
            }
            return r = Value::obj(sortObj_.get()), true;
        }
        if (msg == "selection_is") {
            const Row* d = row(highlighted_);
            const std::string k = argStr(args, 0);
            const bool is = d && ((k == "song" && d->song()) || (k == "header" && d->header) || (k == "function" && d->function));
            return r = Value::integer(is ? 1 : 0), true;
        }
        if (msg == "on_cancel") return r = Value::unhandled(), true;
        if (msg == "on_select") {
            const Row* d = row(highlighted_);
            std::string song = d && d->song() ? d->sym : std::string();
            if (d && d->function && d->sym == "random_song") {
                std::vector<const Row*> songs;
                for (const Row& x : rows_)
                    if (x.song()) songs.push_back(&x);
                if (!songs.empty()) song = songs[size_t(SDL_rand(Sint32(songs.size())))]->sym;
            }
            if (song.empty()) return true;  // headers and Make A Setlist: not done [I]
            in.send("meta_performer", "reset_songs", {}, false);
            in.send("meta_performer", "set_song", {Value::symbol(song)}, false);
            if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: song_offer_provider on_select %s", song.c_str());
            if (ScriptObject* panel = in.findObject("song_select_panel")) ui_.callScript(panel, "move_on_quickplay");
            return true;
        }
        if (msg == "move_on") return true;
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
        const std::string selMode = ui_.interp().send("gamemode", "get", {Value::symbol("song_select_mode")}, false).str();
        const bool empty = setlist().songs.empty();
        if (built_ && selMode == builtMode_ && (empty == builtEmpty_ || SDL_getenv("GD09_SETLISTSLOTS_LEGACY"))) return;
        // The highlighted row kept across a rebuild (the first pick adds (Play Setlist)).
        const std::string keepSym = built_ && highlighted_ >= 0 && highlighted_ < int(rows_.size()) ? rows_[size_t(highlighted_)].sym : std::string();
        const bool rebuiltForPick = built_ && selMode == builtMode_;
        built_ = true, builtMode_ = selMode, builtEmpty_ = empty;
        rows_.clear();
        std::vector<const SongInfo*> songs = listedSongs();
        auto key = [](const std::string& n) {
            std::string k;
            for (char c : n) k += char(std::tolower(static_cast<unsigned char>(c)));
            return k;
        };
        // The function rows first [I: the reference capture's order].
        // In setlist mode (Make A Setlist chosen) the second is (Play Setlist) (C17) [I].
        const bool noSetlist = selMode == "song_select_practice" && !SDL_getenv("GD09_PRACTICE_SETLIST_LEGACY");  // A3-014
        // Audit 3 batch 5 (A3-023 / A3-096): the leaderboards' song list has
        // one function row, "Career Leaderboard" (song_select.dta's career /
        // career_by_line), and no random song or setlist rows [I: measured,
        // fa/sbs/nA_leaderboards_orig_top_ours_bottom.jpg col 3].
        // GD09_LBLIST_LEGACY=1: the quickplay rows.
        const bool lbList = leaderboards_ && !SDL_getenv("GD09_LBLIST_LEGACY");
        if (lbList) {
            Row x{false, "career"};
            x.function = true;
            rows_.push_back(x);
        }
        for (const char* f : {"random_song", setlist().mode ? "play_setlist" : "make_a_setlist"}) {
            if (lbList) break;
            if (noSetlist && std::string(f) != "random_song") continue;
            // Audit 3 E (A3-038): no (Play Setlist) until the first pick.
            if (std::string(f) == "play_setlist" && setlist().songs.empty() && !SDL_getenv("GD09_SETLISTSLOTS_LEGACY")) continue;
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
        // names and artists case-insensitive [I]. The other sorts (card
        // C24, config/song_select.dta [C data]): by_song cmp (kSTName), a
        // heading per first character (store_nonalpha_group for a non-letter);
        // by_artist (kSTArtist) (kSTName), a heading per artist; by_genre
        // (kSTGenre) (kSTArtist) (kSTName), a heading per genre; by_decade
        // (kSTDecade) ..., a heading per decade (the60s: "'60s Hits");
        // by_origin (kSTOrigin) (kSTName), a heading per {$offer get_icon}
        // (rb2_icon: "Rock Band 2", the disc's songs). xref/songlist: A-Z has
        // 13 headings / 35 rows for the 20 songs, BY LOCATION one heading
        // "ROCK BAND 2 (20 SONGS)" [C data + reference].
        const std::string part = sortPart();
        auto rankOf = [&](const SongInfo* s) {
            auto it = s->rank.find(part);
            return it != s->rank.end() ? it->second : 0;
        };
        const std::string sort = sorts()[size_t(sort_)];
        auto firstChar = [](const std::string& n) {
            const unsigned char c = n.empty() ? 0 : static_cast<unsigned char>(n[0]);
            return std::isalpha(c) ? std::string(1, char(std::toupper(c))) : std::string("store_nonalpha_group");
        };
        // kSTDecade: the decade in years (xref/songlist: '60S HITS, '70S,
        // '80S, '90S first: the60s .. the90s before the00s) [I: the year].
        auto decadeYear = [](const std::string& d) {
            int y = d.size() >= 5 && d.rfind("the", 0) == 0 ? std::atoi(d.c_str() + 3) : 9999;
            return y < 50 ? 2000 + y : y < 100 ? 1900 + y : y;
        };
        auto group = [&](const SongInfo* s) -> std::string {
            if (sort == "by_song") return firstChar(s->name);
            if (sort == "by_artist") return s->artist;
            if (sort == "by_genre") return s->genre;
            if (sort == "by_decade") return s->decade;
            if (sort == "by_origin") return "rb2_icon";
            if (sort == "by_album") {
                const AlbumData* a = albumOf(ui_, s->id);
                return a && !a->name.empty() ? a->name : std::string("all_singles");
            }
            if (sort == "by_vocal_parts") return "vocal_parts_" + std::to_string(std::clamp(s->vocalParts, 1, 3));
            if (sort == "by_venue") {
                const AlbumData* a = albumOf(ui_, s->id);
                return a ? a->venue : std::string();
            }
            return "";
        };
        // C15: The Beatles' sorts [I: the original's captures, xref3
        // q_sort_2..4]. by_album: SINGLES (the songs without an
        // (album_name), the locale's all_singles) first, in release order
        // (I Want To Hold Your Hand '63 .. Don't Let Me Down '69), then the
        // albums by their first (date_released), each in (album_track_number)
        // order. by_vocal_parts: ONE / TWO / THREE VOCAL PARTS (vocal_parts_N),
        // the songs A-Z. by_venue: the venues in the story's chapter order
        // (The Cavern, The Ed Sullivan Show, Shea Stadium, Budokan, Abbey Road,
        // Apple Corps Rooftop), the songs A-Z.
        std::map<std::string, std::string> albumFirst;
        if (sort == "by_album")
            for (const SongInfo* x : songs)
                if (const AlbumData* a = albumOf(ui_, x->id); a && !a->name.empty()) {
                    std::string& f = albumFirst[a->name];
                    if (f.empty() || a->released < f) f = a->released;
                }
        auto albumKey = [&](const SongInfo* x) {
            const AlbumData* a = albumOf(ui_, x->id);
            if (!a || a->name.empty()) return std::make_tuple(0, std::string(), std::string(), a ? a->released : std::string(), 0);
            return std::make_tuple(1, albumFirst[a->name], a->name, std::string(), a->track);
        };
        auto venueRank = [&](const SongInfo* x) {
            static const char* const kOrder[] = {"cavern", "sullivan", "shea", "budokan", "dreamscape", "rooftop"};
            const AlbumData* a = albumOf(ui_, x->id);
            for (int i = 0; i < 6; ++i)
                if (a && a->venue == kOrder[i]) return i;
            return 6;
        };
        std::stable_sort(songs.begin(), songs.end(), [&](const SongInfo* a, const SongInfo* b) {
            if (sort == "by_difficulty" && rankOf(a) != rankOf(b)) return rankOf(a) < rankOf(b);
            if (sort == "by_genre" && key(a->genre) != key(b->genre)) return key(a->genre) < key(b->genre);
            if (sort == "by_decade" && decadeYear(a->decade) != decadeYear(b->decade)) return decadeYear(a->decade) < decadeYear(b->decade);
            if (sort == "by_album" && albumKey(a) != albumKey(b)) return albumKey(a) < albumKey(b);
            if (sort == "by_vocal_parts" && a->vocalParts != b->vocalParts) return a->vocalParts < b->vocalParts;
            if (sort == "by_venue" && venueRank(a) != venueRank(b)) return venueRank(a) < venueRank(b);
            const bool beatlesSort = sort == "by_album" || sort == "by_vocal_parts" || sort == "by_venue";
            if (sort != "by_song" && sort != "by_origin" && !beatlesSort && key(a->artist) != key(b->artist)) return key(a->artist) < key(b->artist);
            return key(a->name) < key(b->name);
        });
        Interp& in = ui_.interp();
        std::string last;
        bool first = true;
        for (const SongInfo* s : songs) {
            std::string g;
            if (sort == "by_difficulty") {
                const Value tier = in.send("song_mgr", "rank_tier", {Value::integer(rankOf(s)), Value::symbol(part)}, false);
                g = in.send("song_mgr", "rank_tier_token", {tier}, false).str();
            } else {
                g = group(s);
            }
            if (first || g != last) rows_.push_back({true, g}), last = g, first = false;
            rows_.push_back({false, s->id});
        }
        if (rebuiltForPick && !keepSym.empty())
            for (size_t i = 0; i < rows_.size(); ++i)
                if (rows_[i].sym == keepSym) highlighted_ = int(i);
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: song_offer_provider: %d songs %s (%s), %d rows: %s", int(songs.size()), sort.c_str(), part.c_str(), int(rows_.size()), describe(40).c_str());
    }
    // The songs the list offers (card C24, docs/spec/gd09_song_list.md):
    // SongMgr's rule as rb_natives' song_provider (RB1) reads it [C]: every
    // song once Unlock All Songs ran (profile_mgr unlock_all_songs), else
    // config/modes.dta defaults' unlock_song_initial_num (20) first songs of
    // a ranked list [C data], plus the songs the tours unlocked
    // (rbTourUnlocks: a band's played songs, each instrument's progress).
    // RB2 sets no unlock_song_instrument; the list is the band rank's
    // (xref/songlist: a fresh save lists exactly the 20 lowest band ranks,
    // 100..200, in every sort; One Step Closer, band 214, is not listed:
    // WARMUP 11, thumb 0.46) [I: the band list]. GD09_ALLSONGS=1 or Enhanced >
    // Unlock All Songs (on by default, owner 12-23): every disc song.
    std::vector<const SongInfo*> listedSongs() {
        const std::vector<SongInfo>& songs = ui_.host().songs();
        std::vector<const SongInfo*> out;
        // A3-023: the leaderboards list every song, locked ones too [I: measured].
        const bool every = rbUnlockAllSongs() || SDL_getenv("GD09_ALLSONGS") || ui_.host().enhancedValue("unlock_all_songs") != "off" ||
                           (leaderboards_ && !SDL_getenv("GD09_LBLIST_LEGACY"));
        std::set<std::string> avail;
        if (!every) {
            int n = 20;
            if (const DataNode* m = ui_.modes())
                if (const DataNode* d = m->find("defaults"))
                    if (const DataNode* u = d->find("unlock_song_initial_num"); u && u->children.size() > 1) n = u->intAt(1);
            const std::vector<std::string> first = rankedSongs(songs, "band", false);
            for (size_t k = 0; k < first.size() && int(k) < n; ++k) avail.insert(first[k]);
            const RbTourUnlocks t = rbTourUnlocks();
            avail.insert(t.bandPlayed.begin(), t.bandPlayed.end());
            for (int i = 0; i < 3; ++i)
                for (int bonus = 0; bonus < 2; ++bonus) {
                    const std::vector<std::string> l = rankedSongs(songs, RbTourUnlocks::kInstruments[i], bonus != 0);
                    const int c = bonus ? t.bonus[i] : t.ranked[i];
                    for (size_t k = 0; k < l.size() && int(k) < c; ++k) avail.insert(l[k]);
                }
        }
        for (const SongInfo& s : songs)
            if (!s.tutorial && !s.foreign() && (every || avail.count(s.id))) out.push_back(&s);
        return out;
    }
    // sort_difficulty_part: the first player's instrument (card C24,
    // xref/songlist: the drums controller's BY DIFFICULTY list follows the
    // drum ranks and tops 132 168 207 293 348 400 550, WARMUP 8; the guitar
    // controller's the guitar ranks) [I: the leader's controller]; the kind
    // is the gamepad menu's assignment (band_ui_sink get_controller_type:
    // kControllerDrum 0, kControllerGuitar 1, kControllerVocals 2 [C data]).
    std::string sortPart() const {
        if (SDL_getenv("GD09_SORTPART_LEGACY")) return kSortPart;
        const int t = ui_.host().controllerType(0);
        return t == 0 ? "drum" : t == 2 ? "vocals" : kSortPart;
    }
    int headerCount(int ix) const {
        if (ix < 0 || ix >= int(rows_.size()) || !rows_[size_t(ix)].header) return 0;
        int n = 0;
        for (size_t i = size_t(ix) + 1; i < rows_.size() && !rows_[i].header; ++i) ++n;
        return n;
    }
    std::string countText(int ix) const {
        const int n = headerCount(ix);
        // Audit 3 batch 5 (A3-033): a group of one says "(1 SONG)", the
        // language's song_select_song "(%d Song)" [C data; I: measured,
        // fa/sbs/nA_songlist_band_sort_orig_top_ours_bottom.jpg].
        // GD09_ONESONG_LEGACY=1: "(1 SONGS)".
        static const bool oneLegacy = SDL_getenv("GD09_ONESONG_LEGACY") != nullptr;
        char buf[128];
        if (n == 1 && !oneLegacy) {
            const std::string one = ui_.localize("song_select_song");
            if (one.find('%') != std::string::npos) {
                std::snprintf(buf, sizeof buf, one.c_str(), n);
                return buf;
            }
        }
        std::string f = ui_.localize("song_select_song_count");
        if (f.find('%') != std::string::npos) std::snprintf(buf, sizeof buf, f.c_str(), n);
        else std::snprintf(buf, sizeof buf, "%d", n);
        return "(" + std::string(buf) + ")";  // C15: "(11 SONGS)" in the reference [I]
    }
    SongNodeObj* node(int i) {
        const Row* d = i >= 0 && i < int(rows_.size()) ? &rows_[size_t(i)] : nullptr;
        if (!d) return nullptr;
        auto& n = nodes_[d->sym];
        if (!n) {
            n = std::make_unique<SongNodeObj>(ui_, "song_node_" + d->sym);
            ui_.interp().registerObject(n.get());
        }
        n->type = d->header ? 2 : d->function ? 5 : 4;
        n->index = i, n->token = d->sym, n->count = d->header ? headerCount(i) : 0;
        return n.get();
    }
    // {song_offer_provider get_current_sort} (song_select.dta): the sort's
    // name and its header jumps [C data: the messages; I].
    class SortObj : public ScriptObject {
    public:
        explicit SortObj(SongOfferProvider& p) : ScriptObject("song_offer_sort", "SongSort"), p_(p) {}
        bool handleNative(Interp&, const std::string& msg, std::vector<Value>&, Value& r) override {
            r = Value::integer(0);
            if (msg == "sort_name") return r = Value::symbol(sorts()[size_t(p_.sort_)]), true;
            if (msg == "highlight_shortcut_str") {
                for (int i = std::min(p_.highlighted_, int(p_.rows_.size()) - 1); i >= 0; --i)
                    if (p_.rows_[size_t(i)].header) return r = Value::string(p_.ui_.localize(p_.rows_[size_t(i)].sym)), true;
                return r = Value::string(""), true;
            }
            if (msg == "highlight_next_header" || msg == "highlight_prev_header") {
                const int dir = msg == "highlight_next_header" ? 1 : -1;
                for (int i = p_.highlighted_ + dir; i >= 0 && i < int(p_.rows_.size()); i += dir)
                    if (p_.rows_[size_t(i)].header) {
                        p_.highlighted_ = std::min(i + 1, int(p_.rows_.size()) - 1);
                        break;
                    }
                return true;
            }
            if (msg == "get_current_shortcut" || msg == "select_shortcut") return true;
            return false;
        }

    private:
        SongOfferProvider& p_;
    };
    std::map<std::string, std::unique_ptr<SongNodeObj>> nodes_;
    std::unique_ptr<SortObj> sortObj_;
    ScriptObject* offer(const SongInfo& s) {
        for (auto& o : offers_)
            if (o->name() == "offer_" + s.id) return o.get();
        offers_.push_back(std::make_unique<SongOfferObj>(ui_, s));
        return offers_.back().get();
    }

    // config/song_select.dta's sorts, in its order [C data]; the original
    // cycles them in this order (xref/songlist: BY DIFFICULTY > ALPHABETIC
    // BY SONG > ALPHABETIC BY BAND > BY GENRE > BY DECADE > BY LOCATION).
    // C15: The Beatles' own set (the scripts name no song list sorts; the
    // locale has by_difficulty, by_song, by_album, by_vocal_parts,
    // by_venue): the original cycles BY DIFFICULTY > ALPHABETICAL BY SONG >
    // BY ALBUM > BY VOCAL PARTS > BY VENUE (audit a2 xref3 q_sort_1..5)
    // [I: the original's captures]. GD09_SORTS_LEGACY=1: RB2's six.
    static const std::vector<std::string>& sorts() {
        static const std::vector<std::string> beatles = {"by_difficulty", "by_song", "by_album", "by_vocal_parts", "by_venue"};
        static const std::vector<std::string> rb2 = {"by_difficulty", "by_song", "by_artist", "by_genre", "by_decade", "by_origin"};
        static const bool legacy = SDL_getenv("GD09_SORTS_LEGACY") != nullptr;
        return legacy ? rb2 : beatles;
    }
    UiManager& ui_;
    int sort_ = 0;
    bool built_ = false, leaderboards_ = false, builtEmpty_ = true;
    std::string builtMode_;  // the gamemode's song_select_mode the rows were built for
    std::vector<Row> rows_;
    int highlighted_ = 0;
    bool keepHighlight_ = false;  // set_setlist_mode kept the held song (init_highlight leaves it)
    std::vector<std::unique_ptr<SongOfferObj>> offers_;
    std::unique_ptr<SetlistProvider> setlistProvider_;
    std::unique_ptr<TokenListProvider> groupProvider_, sortProvider_;
};

// meta_performer (RB2's MetaPerformer): the quickplay song the list chose.
class MetaPerformerObj : public ScriptObject {
public:
    explicit MetaPerformerObj(UiManager& ui) : ScriptObject("meta_performer", "MetaPerformer"), ui_(ui) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        Setlist& sl = setlist();
        // A3-116 (rules2 8.5): the tour's song list fills the gig's open
        // slots: its next one, the picks and their undo are the tour band's.
        // GD09_MAKESETLIST_LEGACY=1: the quickplay setlist.
        if (tourSlotsMode(in)) {
            Value band = in.send("tour", "band", {}, false);
            auto refresh = [&] {
                const Value v = band.object ? in.send(band.object, "setlist_songs", {}, false) : Value::integer(0);
                sl.tourSlots.clear();
                if (v.type == Value::Type::Array && v.array)
                    for (const Value& x : *v.array) sl.tourSlots.push_back(x.str());
            };
            if (band.object && (msg == "next_any_index" || msg == "previous_song_selection")) {
                r = in.send(band.object, msg, {}, false);
                refresh();
                return true;
            }
            if (band.object && msg == "set_any_song" && !args.empty()) {
                const std::string id = argStr(args, 0);
                in.send(band.object, "set_any_song", {Value::symbol(id)}, false);
                ui_.session().song = id, completed_ = false;
                refresh();
                return true;
            }
            if (band.object && msg == "revert_song_selection") {
                r = in.send(band.object, "revert_song_selection", {}, false);
                refresh();
                return completed_ = false, true;
            }
        } else if (msg == "next_any_index") {
            sl.tourSlots.clear();
        }
        if (msg == "set_song" || msg == "set_any_song") {
            // set_any_song: song_select.dta try_save_song's call in setlist mode.
            if (!args.empty() && (msg == "set_song" || sl.mode)) {
                const std::string id = argStr(args, 0);
                ui_.session().song = id, completed_ = false;
                // C17: in setlist mode the song joins the setlist; else it is the one song.
                if (sl.mode) {
                    if (int(sl.songs.size()) < Setlist::kMax) sl.songs.push_back(id);
                } else {
                    sl.songs = {id};
                }
                sl.playing = 0;
                if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: meta_performer set_song %s (%d in the setlist)", id.c_str(), int(sl.songs.size()));
            }
            return true;
        }
        // C26: the tour gig's songs (RbBandObj confirm_event), played in order.
        if (msg == "set_tour_songs") {
            sl.songs.clear();
            if (!args.empty() && args[0].type == Value::Type::Array && args[0].array)
                for (const Value& v : *args[0].array) sl.songs.push_back(v.str());
            sl.playing = 0, completed_ = false;
            if (!sl.songs.empty()) ui_.session().song = sl.songs.front();
            if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: meta_performer set_tour_songs: %d songs, first %s", int(sl.songs.size()), ui_.session().song.c_str());
            return true;
        }
        if (msg == "song") return r = Value::symbol(ui_.session().song), true;
        // The Beatles (seldiff.dta): whether the set's songs have a part
        // (songs.dta (tracks ...)), the band's configuration always fine
        // locally [C data: the messages; I: one song's tracks].
        if (msg == "part_plays_in_set" || msg == "part_plays_in_song") {
            const std::string part = argStr(args, 0);
            const std::vector<std::string> inst = songInstruments(ui_, ui_.session().song);
            return r = Value::integer(inst.empty() || std::find(inst.begin(), inst.end(), part) != inst.end() ? 1 : 0), true;
        }
        if (msg == "disband_if_bad_configuration") return r = Value::integer(0), true;
        // Card C6: no-fail (matchmaking.dta: use_no_fail, is_no_fail_active).
        if (msg == "use_no_fail") return noFail_ = !args.empty() && args[0].truthy(), r = Value::integer(0), true;
        if (msg == "is_no_fail_active") return r = Value::integer(noFail_ ? 1 : 0), true;
        // Card C6: set_has_vocal_harmony: the song (set) has harmony parts
        // (songs.dtb vocal_parts > 1) [C data; I: the set as its song].
        // GD09_HARMSELECT_LEGACY=1: never (Harmony disabled, as before).
        if (msg == "set_has_vocal_harmony") {
            const int i = SDL_getenv("GD09_HARMSELECT_LEGACY") ? -1 : songInfoIndex(ui_, ui_.session().song);
            return r = Value::integer(i >= 0 && ui_.host().songs()[size_t(i)].vocalParts > 1 ? 1 : 0), true;
        }
        if (msg == "is_set_playable_with_parts") return r = Value::integer(1), true;
        // The quickplay setlist: the songs chosen (one outside setlist mode).
        if (msg == "num_songs") return r = Value::integer(sl.songs.empty() ? (ui_.session().song.empty() ? 0 : 1) : int(sl.songs.size())), true;
        // C15: the set's n-th song (the InstrumentDifficultyDisplay's
        // set_setlist reads num_songs / indexed_song: unanswered, the choose
        // part bar read NO PART, audit a2 D19) [I: the message's answer].
        // GD09_INDEXEDSONG_LEGACY=1: unanswered.
        if (msg == "indexed_song" && !SDL_getenv("GD09_INDEXEDSONG_LEGACY")) {
            const int i = argInt(args, 0);
            if (i >= 0 && i < int(sl.songs.size())) return r = Value::symbol(sl.songs[size_t(i)]), true;
            return r = Value::symbol(ui_.session().song), true;
        }
        if (msg == "songs") {
            std::vector<Value> v;
            for (const std::string& id : sl.songs) v.push_back(Value::symbol(id));
            if (v.empty()) v.push_back(Value::symbol(ui_.session().song));
            return r = Value::list(v), true;
        }
        // The last song added (Back in setlist mode takes it off), -1 for none.
        if (msg == "previous_song_selection") {
            if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: meta_performer previous_song_selection: mode %d, %d songs", int(sl.mode), int(sl.songs.size()));
            return r = Value::integer(sl.mode && !sl.songs.empty() ? int(sl.songs.size()) - 1 : -1), true;
        }
        // Setlist mode: the next free slot, -1 when full; else 0 (no setlist) [I].
        if (msg == "next_any_index") return r = Value::integer(!sl.mode ? 0 : int(sl.songs.size()) < Setlist::kMax ? int(sl.songs.size()) : -1), true;
        if (msg == "song_select_user") return true;  // none: the leader is local [I]
        if (msg == "reset_songs") return sl.songs.clear(), sl.playing = 0, completed_ = false, true;
        if (msg == "finalize_setlist") {
            sl.playing = 0, completed_ = false;
            if (!sl.songs.empty()) ui_.session().song = sl.songs.front();
            if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: meta_performer finalize_setlist: %d songs, first %s", int(sl.songs.size()), ui_.session().song.c_str());
            return true;
        }
        if (msg == "set_song_select_sync" || msg == "sync_now") return true;
        // endgame_advance_screen: is_last_song is asked for the song just
        // played, then advance_song moves to the next (C17).
        if (msg == "is_last_song") return r = Value::integer(sl.playing + 1 >= int(sl.songs.size()) ? 1 : 0), true;
        if (msg == "is_first_song") return r = Value::integer(sl.playing == 0 ? 1 : 0), true;
        if (msg == "advance_song") {
            if (sl.playing + 1 < int(sl.songs.size())) {
                ++sl.playing;
                ui_.session().song = sl.songs[size_t(sl.playing)];
                completed_ = false;
                if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: meta_performer advance_song: %s (%d of %d)", ui_.session().song.c_str(), sl.playing + 1, int(sl.songs.size()));
            }
            return true;
        }
        if (msg == "revert_song_selection") {
            if (sl.mode && !sl.songs.empty()) sl.songs.pop_back();
            return completed_ = false, true;
        }
        // Card C8: the one-song setlist is its first and last song (modes.dta
        // endgame_screen: is_last_song -> coop_endgame_screen, else
        // nextsong_screen) and, once played, complete; the song just played
        // is the completed one (endgame_helpers.dta set_results heading) [I].
        if (msg == "has_sync_permission") return r = Value::integer(1), true;
        // complete_song <stars> <score> ... (endgame_helpers.dta): the stars kept
        // for the results after the song (completed_stars) (C26).
        if (msg == "complete_song") return completed_ = true, completedStars_ = args.empty() ? 0 : in.evalValue(args[0]).integerValue(), true;
        if (msg == "completed_stars") return r = Value::integer(completed_ ? completedStars_ : 0), true;
        if (msg == "is_set_complete") return r = Value::integer(completed_ ? 1 : 0), true;
        if (msg == "num_completed") return r = Value::integer(completed_ ? 1 : 0), true;
        if (msg == "completed_song") return r = Value::symbol(ui_.session().song), true;
        // C10: the Beatles' endgame (endgame_helpers.dta set_results: heading.lbl
        // set_song_name {meta_performer get_completed_song}; the title read
        // "kDataUnhandled"); quickplay's results are the song's own score and
        // stars, not a persistent total (is_using_persistent_data) [I: the
        // natives are not read; story's chapter totals are kept by the story
        // object]. trigger_song_completion (endgame_waiting_complete_screen):
        // the song done, its stars kept. GD09_RESULTS_LEGACY=1: unhandled.
        if (!SDL_getenv("GD09_RESULTS_LEGACY")) {
            if (msg == "get_completed_song") return r = Value::symbol(ui_.session().song), true;
            if (msg == "is_using_persistent_data") return r = Value::integer(0), true;
            if (msg == "trigger_song_completion") {
                completed_ = true;
                if (ScriptObject* p = in.findObject("player0")) completedStars_ = in.send(p, "num_stars", {}, false).integerValue();
                return true;
            }
            if (msg == "get_total_stars_capped") return r = Value::integer(completed_ ? std::min(completedStars_, 5) : 0), true;
            if (msg == "add_sink" || msg == "remove_sink") return true;
            if (msg == "has_instarank_data") return r = Value::integer(0), true;  // offline: no leaderboard rank
        }
        if (msg == "restart") return completed_ = false, true;
        if (msg == "advance_song_select_user") return true;
        // No part forced (seldiff.dta limit_track), no lowest difficulty [I].
        if (msg == "required_part") return r = Value::symbol(""), true;
        if (msg == "min_difficulty_select") return true;
        // is_winning (endgame_helpers.dta: {tour set win_sequence {meta_performer
        // is_winning}}, the tour's win credits after it): the tour's gig that
        // wins the tour (RbTourObj is_winning_event); never outside the tour
        // (C26: a first gig won must not roll the credits) [I].
        if (msg == "is_winning") {
            const Value w = in.findObject("tour") ? in.send("tour", "is_winning_event", {}, false) : Value::integer(0);
            return r = Value::integer(w.truthy() ? 1 : 0), true;
        }
        return false;
    }

private:
    static bool tourSlotsMode(Interp& in) {
        static const bool legacy = SDL_getenv("GD09_MAKESETLIST_LEGACY") != nullptr;
        if (legacy || !in.findObject("tour") || !in.findObject("gamemode")) return false;
        return in.send("gamemode", "get", {Value::symbol("song_select_mode")}, false).str() == "song_select_tour";
    }
    UiManager& ui_;
    bool completed_ = false;
    bool noFail_ = false;  // card C6
    int completedStars_ = 0;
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
        explicit UserMgrObj(UiManager& ui) : ScriptObject("user_mgr", "UserMgr"), ui_(ui) {}
        UiManager& ui_;
        bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
            if (msg == "get_band_user" || msg == "get_user") {
                const int n = std::clamp(argInt(args, 0, 0), 0, 3);
                return r = in.send("game", "get_player_config", {Value::integer(n)}), true;
            }
            // C26: four users (loading.dta), a slot's user (endgame) [I].
            if (msg == "get_max_users") return r = Value::integer(4), true;
            if (msg == "get_user_from_slot") {
                // C29 (GAP-021): an empty slot has no user (loading.dta reads
                // {if_else $user {$user get_track_sym} none}: solo quickplay
                // flipped load_icon_1..3 as second guitarists).
                // GD09_SLOTUSER_LEGACY=1: player n for slot n.
                if (!SDL_getenv("GD09_SLOTUSER_LEGACY")) {
                    const Session& s = ui_.session();
                    const int pl = s.playerInSlot(argInt(args, 0, 0));
                    if (pl < 0 || !s.joined(pl)) return r = Value::integer(0), true;
                }
                const Value p = in.send("gamecfg", "get_player_num_from_slot_num", {Value::integer(argInt(args, 0, 0))});
                return r = in.send("game", "get_player_config", {Value::integer(std::clamp(p.integerValue(), 0, 3))}), true;
            }
            // The port's local players are signed in (as platform_mgr
            // is_player_signed_in answers), offline: no online privilege
            // (main.dta main_worldtour_panel: LOCAL TOUR goes on to the band
            // select, XBOX LIVE TOUR to its sign-in message) [I, C12].
            // The Beatles (seldiff.dta): {user_mgr foreach_user $user ...}: the player configs.
            if (msg == "foreach_user" || msg == "foreach_local_user") return r = in.send("game", "foreach_player_config", args), true;
            if (msg == "get_num_participants") return r = Value::integer(std::max(1, ui_.session().numJoined())), true;
            if (msg == "is_any_user_signed_in") return r = Value::integer(1), true;
            // C10: The Beatles' STORY > LOCAL STORY asks
            // is_any_user_signed_in_and_connected (main.dta story_local): the
            // port's local profile is signed in (as gd08's), so the story
            // select opens instead of the "must be signed into a gamer
            // profile" dialog, whose SIGN IN did nothing [I]. "Connected" is
            // the controller's, not Xbox Live's. GD09_SIGNIN_LEGACY=1: unhandled.
            if (msg == "is_any_user_signed_in_and_connected" && !SDL_getenv("GD09_SIGNIN_LEGACY")) return r = Value::integer(1), true;
            if (msg == "does_any_user_have_online_privilege") return r = Value::integer(0), true;
            return false;
        }
    };
    if (!in.findObject("user_mgr")) {
        auto u = std::make_unique<UserMgrObj>(ui);
        in.registerObject(u.get());
        owned.push_back(std::move(u));
    }
    for (const char* m : {"foreach_user", "foreach_local_user"}) {
        in.lazyMessages.push_back(m);
        in.byNameMessages.push_back(m);
    }
    // {random_venue} (ui/gen/song_select.dta move_on_quickplay: game set_venue
    // {random_venue}): RB2's quickplay pick, 50% the song's video venue (venues::pickQuickplay).
    in.addBuiltin("random_venue", [&ui](Interp&, const DataNode&) {
        const SongInfo* s = songById(ui, ui.session().song);
        return Value::symbol(s ? venues::pickQuickplay(ui.data(), *s) : venues::names().back());
    });
    // Audit 3 G2 (A3-017): {get_venue_select_array} (qp_selvenue_panel
    // enter): the song's music-video venues first, then modes.dta's venues
    // (macros.dta VENUES: small_club_01..16, big_club_01..17, theater_01..11,
    // arena_01..12, never blank_01) [C data: the lists; measured: Pretend
    // We're Dead lists High-Budget Video Shoot, then Charles Pub ...].
    in.addBuiltin("get_venue_select_array", [&ui](Interp&, const DataNode&) {
        std::vector<Value> v;
        if (const SongInfo* s = songById(ui, ui.session().song))
            for (const std::string& x : s->videoVenues)
                if (venues::isVideo(x)) v.push_back(Value::symbol(x));
        for (const std::string& x : venues::names())
            if (x != "blank_01") v.push_back(Value::symbol(x));
        return Value::list(v);
    });
    // {is_leader_local} (ui/gen/song_select.dta move_on): the port's players are all local [I].
    in.addBuiltin("is_leader_local", [](Interp&, const DataNode&) { return Value::integer(1); });
}

}  // namespace ui
