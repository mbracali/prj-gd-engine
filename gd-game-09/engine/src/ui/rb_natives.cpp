// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Rock Band's front-end host objects (the natives RB's ui/*.dta scripts call):
// gamemode, gamecfg and its player configs, session, platform_mgr,
// profile_mgr, memcardmgr, band_ui_sink, tour, char_cache, song_mgr.
// Wave 01 (GD09-005): enough of each for the quickplay path, every message
// it does not know logged once (GD09_UILOG, lesson L1); what each answers
// without having read the original's handler is [I] and listed in
// docs/audit.md. Values RB keeps in the data (modes.dtb) are read from it.
#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>

#include "data/dta.h"
#include "game/song_db.h"
#include "render/ui_view.h"
#include "ui/natives.h"
#include "ui/rb_meta.h"
#include "ui/ui_host.h"
#include "ui/ui_manager.h"
#include "ui/ui_objects.h"

namespace ui {

namespace {

std::string strArg(const std::vector<Value>& a, size_t i) { return i < a.size() ? a[i].str() : std::string(); }

// A host object with a property map (get / set), add_sink / remove_sink,
// a table of native messages, and a logged default (0) for the others.
class RbHost : public ScriptObject {
public:
    using Fn = std::function<Value(std::vector<Value>&)>;
    RbHost(UiManager& ui, const std::string& name) : ScriptObject(name, "RbHost"), ui_(ui) {}
    void on(const std::string& msg, Fn fn) { fns_[msg] = std::move(fn); }
    void quiet(std::initializer_list<const char*> msgs) {
        for (const char* m : msgs) fns_[m] = [](std::vector<Value>&) { return Value::integer(0); };
    }
    // Messages the port does not have yet: 0, logged as STUBs (tests/ui_stubs.txt says why).
    void stub(std::initializer_list<const char*> msgs) {
        for (const char* m : msgs) {
            const std::string msg = m;
            fns_[msg] = [this, msg](std::vector<Value>&) { return ui_.interp().onStub(name(), msg, Value::integer(0)), Value::integer(0); };
        }
    }
    std::map<std::string, Value> props;

    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        (void)in;
        if (auto it = fns_.find(msg); it != fns_.end()) return r = it->second(args), true;
        if (msg == "add_sink" || msg == "remove_sink") return r = Value::integer(0), true;
        if (msg == "get" && !args.empty()) {
            auto it = props.find(args[0].str());
            r = it != props.end() ? it->second : Value::integer(0);
            if (it == props.end()) ui_.logOnce("STUB " + name() + " get " + args[0].str());
            return true;
        }
        if (msg == "set" && args.size() >= 2) return props[args[0].str()] = args[1], r = Value::integer(0), true;
        // Unknown messages stay unhandled (logged by the interpreter as
        // UNHANDLED), so event messages sent to sinks (button_down ...) pass on.
        return false;
    }

protected:
    UiManager& ui_;
    std::map<std::string, Fn> fns_;
};


// profile_mgr unlock_all_songs (long_cheats.dta's ten-fret code on the
// title): every song in the lists from now on (SongMgr's flag at
// RB 0x8298F9C5, read by 0x82431AC8) [C]; true when it was not yet [I].
bool g_unlockAllSongs = false;

// song_provider, Rock Band's (ui/selsong.dta): the songs of the disc that
// have a rank (songs.dtb), shown by the display RB's song select cycles
// (rank first: band_ui / song_groupings in band.dtb), each group under a
// heading, "random_song" first. Grouping by rank (RB 0x82404A10) [C]: the
// songs sorted by the list instrument's rank, equal ranks by the song's
// symbol (0x82400348), each under the heading of its tier (0x82431958:
// the first tier whose top rank is at least the song's), the tiers' top
// ranks from SongMgr's ranked list of the instrument (0x82434020: the
// songs neither downloaded nor (unlockable TRUE) cut into the nine
// song_groupings rank tiers by count, the remainder to the last tiers),
// the heading the tier's entry for the instrument (band.dta). The
// instrument (0x824024F0): the leader's character's in a solo mode or
// outside a band arrangement, else the band's (DECISIONS D103, GD09-109).
// GD09_SONGTIERS_LEGACY=1: the band rank split into nine equal groups (D5).
class RbSongProvider : public ListProvider {
public:
    explicit RbSongProvider(UiManager& ui) : ListProvider("song_provider", "SongProvider"), ui_(ui) {}

    void initData() override { build(); }
    void rebuild() { built_ = false; }
    int numData() override {
        build();
        return int(data_.size());
    }
    std::string symbol(int i) override {
        build();
        return i >= 0 && i < int(data_.size()) ? data_[size_t(i)] : std::string();
    }
    bool active(int i) override { return i >= 0 && i < int(data_.size()); }
    void rows(std::vector<gfx::UiView::ListRow>& out, int selected, int& selectedRow) override {
        build();
        out.clear();
        selectedRow = 0;
        int headersSoFar = 0;
        // Every row, heading or song, has band.dta's song_select_gap below
        // it (SongProvider's gap, RB 0x82400180, set from the config at
        // 0x824053C8) [C]: the selected row's highlight (list_song.milo's
        // highlight.mesh, 65 units: the name and the details line) then
        // covers its row alone. Without it (33 units a row) it covered the
        // next row too (owner, G06 6). GD09_SONGLIST_LEGACY=1: as before.
        const bool legacy = SDL_getenv("GD09_SONGLIST_LEGACY") != nullptr;
        float gap = 0;
        if (!legacy && ui_.bootTree())
            if (const DataNode* g = ui_.bootTree()->find("song_select_gap"); g && g->children.size() > 1) gap = g->floatAt(1);
        for (int i = 0; i < int(data_.size()); ++i) {
            // A heading is a row of its own, the slot above its first song
            // (list_song.milo's heading.lbl sits 17 units lower in its row
            // than list.lbl: drawn in the song's row it overlapped the song).
            for (size_t hi = 0; hi < headers_.size(); ++hi)
                if (headers_[hi].first == i) {
                    gfx::UiView::ListRow h;
                    h.header = true;
                    // RB 0x82400A68 column 1: "<group> (<n> Songs)", song_select_song for one [C].
                    const int end = hi + 1 < headers_.size() ? headers_[hi + 1].first : int(data_.size());
                    const int n = end - i;
                    char buf[256];
                    std::snprintf(buf, sizeof buf, ui_.localize(n == 1 ? "song_select_song" : "song_select_songs").c_str(), headers_[hi].second.c_str(), n);
                    h.texts["heading.lbl"] = legacy ? headers_[hi].second : std::string(buf);
                    h.slot = float(i + headersSoFar);
                    h.gap = gap;
                    ++headersSoFar;
                    out.push_back(std::move(h));
                }
            gfx::UiView::ListRow r;
            r.slot = float(i + headersSoFar);
            r.gap = gap;
            const std::string& sym = data_[size_t(i)];
            // Column 3, details.lbl (drawn on every row): the artist, the
            // random entry's by-line (RB 0x82400A68) [C].
            if (sym == "random_song") {
                r.texts["list.lbl"] = ui_.localize("random_song");
                if (!legacy) r.texts["details.lbl"] = ui_.localize("random_song_by_line");
            } else {
                const int info = songInfoIndex(ui_, sym);
                r.texts["list.lbl"] = info >= 0 ? ui_.host().songs()[size_t(info)].name : sym;
                if (!legacy && info >= 0) r.texts["details.lbl"] = ui_.host().songs()[size_t(info)].artist;
            }
            if (i == selected) selectedRow = int(out.size());
            out.push_back(std::move(r));
        }
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        (void)in;
        r = Value::integer(0);
        auto ix = [&] { return args.empty() ? -1 : args[0].integerValue(); };
        if (msg == "set_song_mode") return mode_ = strArg(args, 0), built_ = false, true;
        if (msg == "get_display") return r = Value::integer(display_), true;
        // The instrument the list ranks by: player 0's controller [I: one local player].
        if (msg == "get_instrument") {
            if (!SDL_getenv("GD09_SONGTIERS_LEGACY")) return r = Value::symbol(listInstrument()), true;
            const Value cfg = in.send("game", "get_player_config", {Value::integer(0)});
            r = cfg.type == Value::Type::Object ? in.send(cfg.object, "get_controller_sym", {}) : Value::symbol("guitar");
            return true;
        }
        if (msg == "set_display") return display_ = args.empty() ? 0 : args[0].integerValue(), built_ = false, true;
        if (msg == "cycle_display") return display_ = (display_ + 1) % 4, built_ = false, true;
        if (msg == "is_active") return r = Value::integer(active(ix()) ? 1 : 0), true;
        if (msg == "is_random") return r = Value::integer(symbol(ix()) == "random_song" ? 1 : 0), true;
        if (msg == "is_invalid_song") return r = Value::integer(symbol(ix()).empty() ? 1 : 0), true;
        if (msg == "get_song_to_set") {
            std::string sym = symbol(ix());
            if (sym == "random_song" && data_.size() > 1) sym = data_[1 + size_t(std::rand()) % (data_.size() - 1)];
            return r = Value::symbol(sym), true;
        }
        if (msg == "num_data") return r = Value::integer(numData()), true;
        if (msg == "get_random_song") return r = Value::symbol(data_.size() > 1 ? data_[1] : std::string()), true;
        if (msg == "add_recent_song") return true;
        return false;
    }

private:
    // RB's SongMgr (0x82432C60 -> 0x82431AC8) [C]: a song a mode other
    // than leaderboards lists only once it is available: downloaded (none
    // on the disc), or every song unlocked (the cheat), or one of the mode's
    // unlock_song_initial_num (modes.dta: 10) first songs by the rank of its
    // unlock_song_instrument (qp_solo: the leader's instrument; band quick
    // play: band; none: no song at all) among the songs that are not
    // (unlockable TRUE) (the ranked lists of 0x82434020), or a song a band
    // of the profile has played (0x823D43D0), or within the tours' progress
    // on guitar, vocals or drums: its place in that instrument's ranked list
    // (the bonus list for a bonus song) under the progress of the profile's
    // characters of the instrument (0x823D4738 / 0x823E0458, ui/rb_meta.cpp
    // rbTourUnlocks) (GD09-077). GD09_SONGLIST_LEGACY=1: every song, as before.
    std::set<std::string> availableSongs() {
        std::set<std::string> out;
        const std::string inst = gameCfgValue(ui_, "unlock_song_instrument").str();
        const int initial = gameCfgValue(ui_, "unlock_song_initial_num").integerValue();
        if (inst.empty() || inst == "0") return out;
        const std::vector<SongInfo>& songs = ui_.host().songs();
        const std::vector<std::string> first = rankedSongs(songs, inst, false);
        for (size_t i = 0; i < first.size() && int(i) < initial; ++i) out.insert(first[i]);
        lockInstrument_ = inst;
        if (SDL_getenv("GD09_TOUR_UNLOCKS_LEGACY")) return out;  // GD09-077's walk against the code before
        const RbTourUnlocks t = rbTourUnlocks();
        out.insert(t.bandPlayed.begin(), t.bandPlayed.end());
        for (int i = 0; i < 3; ++i)
            for (int bonus = 0; bonus < 2; ++bonus) {
                const std::vector<std::string> l = rankedSongs(songs, RbTourUnlocks::kInstruments[i], bonus != 0);
                const int n = bonus ? t.bonus[i] : t.ranked[i];
                for (size_t k = 0; k < l.size() && int(k) < n; ++k) out.insert(l[k]);
            }
        return out;
    }

    void build() {
        if (built_) return;
        built_ = true;
        data_ = {"random_song"};
        headers_.clear();
        const bool everySong = mode_ == "leaderboards" || g_unlockAllSongs || SDL_getenv("GD09_SONGLIST_LEGACY");
        const std::set<std::string> available = everySong ? std::set<std::string>{} : availableSongs();
        locked_ = 0;
        std::vector<const SongInfo*> songs;
        for (const SongInfo& s : ui_.host().songs()) {
            if (s.tutorial) continue;
            if (s.foreign()) continue;  // additive songs live only in the Custom Songs overlay
            if (!everySong && !available.count(s.id)) {
                ++locked_;
                continue;
            }
            songs.push_back(&s);
        }
        if (SDL_getenv("GD09_SONGTIERS_LEGACY")) {  // D5: the band rank in nine equal groups
            const std::string inst = "band";
            std::stable_sort(songs.begin(), songs.end(), [&](const SongInfo* a, const SongInfo* b) {
                auto ra = a->rank.count(inst) ? a->rank.at(inst) : 0, rb = b->rank.count(inst) ? b->rank.at(inst) : 0;
                return ra < rb;
            });
            const int tiers = 9, n = int(songs.size());
            for (int i = 0; i < n; ++i) {
                const int tier = n ? i * tiers / n : 0;
                if (i == 0 || tier != (i - 1) * tiers / n)
                    headers_.push_back({int(data_.size()), ui_.localize("generic_tier" + std::to_string(tier + 1))});
                data_.push_back(songs[size_t(i)]->id);
            }
            return;
        }
        const std::string inst = listInstrument();
        auto rankOf = [&](const SongInfo* s) { return s->rank.count(inst) ? s->rank.at(inst) : 0; };
        std::sort(songs.begin(), songs.end(), [&](const SongInfo* a, const SongInfo* b) {
            const int ra = rankOf(a), rb = rankOf(b);
            return ra != rb ? ra < rb : a->id < b->id;
        });
        const std::vector<int> tops = tierTops(inst);
        int last = -1;
        for (const SongInfo* s : songs) {
            const int tier = tierOf(tops, rankOf(s));
            if (tier != last) headers_.push_back({int(data_.size()), ui_.localize(tierHeading(tier, inst))}), last = tier;
            data_.push_back(s->id);
        }
    }

    // The tiers' groups: band.dta's (song_groupings (rank (<tier>) ...)), each
    // tier a list of (<instrument> <heading>) [C data].
    const DataNode* rankTiers() {
        const DataNode* g = ui_.bootTree() ? ui_.bootTree()->find("song_groupings") : nullptr;
        return g ? g->find("rank") : nullptr;
    }
    std::string tierHeading(int tier, const std::string& inst) {
        if (const DataNode* r = rankTiers(); r && tier >= 0 && size_t(tier) + 1 < r->children.size())
            if (const DataNode* e = r->children[size_t(tier) + 1].find(inst); e && e->children.size() > 1 && e->children[1].isText())
                return e->children[1].s;
        return "generic_tier" + std::to_string(tier + 1);
    }
    // SongMgr's tiers (RB 0x82434020) [C]: the ranked songs neither
    // downloaded nor (unlockable TRUE), by the instrument's rank, cut into
    // the tiers by count (n / tiers each, one more for the last n % tiers);
    // each tier's top is its last song's rank.
    std::vector<int> tierTops(const std::string& inst) {
        const DataNode* r = rankTiers();
        const int numTiers = r ? int(r->children.size()) - 1 : 9;
        std::vector<int> ranks;
        for (const SongInfo& s : ui_.host().songs())
            if (!s.tutorial && !s.unlockable && s.rank.count(inst)) ranks.push_back(s.rank.at(inst));
        std::sort(ranks.begin(), ranks.end());
        std::vector<int> tops;
        if (numTiers <= 0 || ranks.empty()) return tops;
        const int n = int(ranks.size()), q = n / numTiers, rem = n % numTiers;
        int start = 0;
        for (int i = 0; i < numTiers; ++i) {
            const int size = q + (i >= numTiers - rem ? 1 : 0);
            start += size;
            tops.push_back(ranks[size_t(std::clamp(start - 1, 0, n - 1))]);
        }
        return tops;
    }
    // RB 0x82431958 [C]: the first tier whose top is at least the rank, else the last.
    static int tierOf(const std::vector<int>& tops, int rank) {
        for (size_t i = 0; i < tops.size(); ++i)
            if (rank <= tops[i]) return int(i);
        return tops.empty() ? 0 : int(tops.size()) - 1;
    }
    // The instrument the list ranks by (RB 0x824024F0) [C]: the band's in
    // the leaderboards [I: the leaderboard's own instrument is not in the
    // port] and in a band arrangement that is not solo; otherwise the
    // leader's character's instrument (guitar for a bass player's
    // character), the band's with no player in the session.
    std::string listInstrument() {
        if (mode_ == "leaderboards") return "band";
        Interp& in = ui_.interp();
        const bool solo = in.send("gamemode", "is_solo", {}).truthy();
        const bool bandArrangement = in.send("gamemode", "is_band_arrangement", {}).truthy();
        const Session& s = ui_.session();
        if (s.numJoined() == 0 || (!solo && bandArrangement)) return "band";
        int leader = gameCfgValue(ui_, "leader_num").integerValue();
        if (!s.joined(leader))
            for (int p = 0; p < 4; ++p)
                if (s.joined(p)) {
                    leader = p;
                    break;
                }
        const Value cfg = in.send("game", "get_player_config", {Value::integer(leader)});
        const Value ch = cfg.type == Value::Type::Object ? in.send(cfg.object, "get_char", {}) : Value::integer(0);
        const Value inst = ch.type == Value::Type::Object ? in.send(ch.object, "get_instrument", {}) : Value::integer(0);
        return inst.isText() && !inst.str().empty() ? inst.str() : "band";
    }

public:
    int locked_ = 0;              // songs left out of the list as locked (the walks)
    std::string lockInstrument_;  // the instrument the unlock rank was read for

private:
    UiManager& ui_;
    std::string mode_ = "game";
    int display_ = 0;
    bool built_ = false;
    std::vector<std::string> data_;
    std::vector<std::pair<int, std::string>> headers_;
};

}  // namespace

// Card C24: RB2's song list (rb2_song_select.cpp) reads the same flag.
bool rbUnlockAllSongs() { return g_unlockAllSongs; }

namespace {
// modifier_mgr (ui/gen/modifiers_screen.dta, config/modifiers.dta): the
// Modify Game list's provider and the modifiers' state (C17). Rows
// (resource/list_modifiers.milo, ui_objects.dta's "modifier" list type):
// first the unlock-code entry (entermodifier.lbl, modifier_enter_entry_name),
// then each modifier of config/modifiers.dta marked unlocked, in its order:
// name.lbl <mod>, description.lbl <mod>_desc, its check_bg.mesh and
// active.lbl "X" when on [C data]. The reference capture: (ENTER UNLOCK
// CODE), NO FAIL MODE, BREAKNECK SPEED. A modifier's (disables (features))
// turn those features off while it is on [C data]; the code-unlocked ones
// (no codes in the port) are not listed [I].
class ModifierMgr : public ListProvider {
public:
    explicit ModifierMgr(UiManager& ui) : ListProvider("modifier_mgr", "ModifierMgr"), ui_(ui) {}
    void initData() override { build(); }
    int numData() override { return build(), int(data_.size()); }
    std::string symbol(int i) override { return build(), i >= 0 && i < int(data_.size()) ? data_[size_t(i)] : std::string(); }
    void rows(std::vector<gfx::UiView::ListRow>& out, int sel, int& selRow) override {
        build();
        out.clear();
        for (size_t i = 0; i < data_.size(); ++i) {
            gfx::UiView::ListRow r;
            if (i == 0) {
                r.texts["entermodifier.lbl"] = ui_.localize("modifier_enter_entry_name");
            } else if (!unlocked(data_[i]) && !lockedLegacy()) {
                // A3-026: a locked modifier's row: modifier_locked_name
                // "LOCKED", no description, no check box [I: measured,
                // fa/orig/st/mg5..mg8]. Needs research: the round padlock the
                // original draws where the check box is (list_modifiers.milo
                // has no lock object; which resource draws it).
                r.texts["name.lbl"] = ui_.localize("modifier_locked_name");
                // Audit 3 rules 5 §8.1: locked.lbl (text style icons_tour)
                // "L", the tour icon font's padlock, where the check box is
                // [C data]. GD09_MODLOCK_LEGACY=1: no padlock.
                if (!SDL_getenv("GD09_MODLOCK_LEGACY")) r.texts["locked.lbl"] = "L";
            } else {
                r.texts["name.lbl"] = ui_.localize(data_[i]);
                r.texts["description.lbl"] = ui_.localize(data_[i] + "_desc");
                r.mats["check_bg.mesh"] = "*";
                if (active_.count(data_[i])) r.texts["active.lbl"] = "X";
            }
            out.push_back(std::move(r));
        }
        selRow = sel;
    }
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>& args, Value& r) override {
        build();
        r = Value::integer(0);
        const std::string m = strArg(args, 0);
        if (msg == "is_modifier_unlocked") return r = Value::integer(unlocked(m) ? 1 : 0), true;
        if (msg == "is_modifier_active") return r = Value::integer(active_.count(m) ? 1 : 0), true;
        if (msg == "activate_modifier") return active_.insert(m), true;
        if (msg == "deactivate_modifier") return active_.erase(m), true;
        if (msg == "does_disable_features") return r = Value::integer(disables(m).empty() ? 0 : 1), true;
        // A3-027: modifier_confirm_screen's feature list (localized and
        // joined by the script: "Saving, Achievements, Xbox LIVE Play.").
        if (msg == "get_disabled_features") {
            std::vector<Value> arr;
            for (const std::string& f : disables(m)) arr.push_back(Value::symbol(f));
            return r = Value::list(std::move(arr)), true;
        }
        if (msg == "is_feature_enabled") {
            for (const std::string& a : active_)
                for (const std::string& f : disables(a))
                    if (f == m) return true;
            return r = Value::integer(1), true;
        }
        if (msg == "num_data") return r = Value::integer(numData()), true;
        return false;
    }

private:
    // band.dta's (modifiers #include modifiers.dta): (features ...) (modifiers (mod_nofail ...) ...).
    const DataNode* list() const {
        const DataNode* top = ui_.bootTree() ? ui_.bootTree()->find("modifiers") : nullptr;
        const DataNode* inner = top ? top->find("modifiers") : nullptr;
        return inner ? inner : top;
    }
    const DataNode* entry(const std::string& m) const {
        const DataNode* mods = list();
        return mods && !m.empty() ? mods->find(m) : nullptr;
    }
    bool unlocked(const std::string& m) const {
        const DataNode* e = entry(m);
        if (!e) return false;
        for (const DataNode& c : e->children)
            if (c.isText() && c.s == "unlocked") return true;
        return false;
    }
    std::vector<std::string> disables(const std::string& m) const {
        std::vector<std::string> out;
        if (const DataNode* e = entry(m))
            if (const DataNode* d = e->find("disables"))
                for (size_t i = 1; i < d->children.size(); ++i) {
                    const DataNode& c = d->children[i];
                    if (c.isText()) out.push_back(c.s);
                    else if (c.isList())
                        for (const DataNode& f : c.children)
                            if (f.isText()) out.push_back(f.s);
                }
        return out;
    }
    void build() {
        if (!data_.empty()) return;
        data_.push_back("enter_modifier");
        const DataNode* mods = list();
        if (mods)
            for (size_t i = 1; i < mods->children.size(); ++i) {
                const DataNode& c = mods->children[i];
                if (c.isList() && !c.children.empty() && c.children[0].isText() && unlocked(c.children[0].s)) data_.push_back(c.children[0].s);
            }
        // Audit 3 batch 5 (A3-026): then the locked ones as "LOCKED" rows. The
        // original lists three (8 rows: the entry, the four unlocked, LOCKED x3)
        // of the four locked in config/modifiers.dta; mod_awesome (unlocked only
        // by a cheat, long_cheats.dta) is taken as the one not listed. Needs
        // research: which locked modifier the original leaves out, and why.
        // GD09_MODLOCKED_LEGACY=1: unlocked ones only.
        if (mods && !lockedLegacy())
            for (size_t i = 1; i < mods->children.size(); ++i) {
                const DataNode& c = mods->children[i];
                // Audit 3 rules 5 §8.2: every modifiers.dta entry has a row
                // (mod_awesome too: 9 rows, the 4 named then 4 LOCKED; the
                // audit's 8 came from 7 Down presses) [C data].
                // GD09_MODROWS_LEGACY=1: mod_awesome left out.
                if (c.isList() && !c.children.empty() && c.children[0].isText() && !unlocked(c.children[0].s) &&
                    (c.children[0].s != "mod_awesome" || !SDL_getenv("GD09_MODROWS_LEGACY")))
                    data_.push_back(c.children[0].s);
            }
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: modifier_mgr: %d rows (%s)", int(data_.size()), mods ? "config modifiers" : "no config modifiers");
    }
    static bool lockedLegacy() { return SDL_getenv("GD09_MODLOCKED_LEGACY") != nullptr; }
    UiManager& ui_;
    std::vector<std::string> data_;
    std::set<std::string> active_;
};
}  // namespace

void installRbNatives(UiManager& ui, Interp& in, std::vector<std::unique_ptr<ScriptObject>>& owned) {
    installBeatlesStory(ui, in, owned);
    {
        auto mm = std::make_unique<ModifierMgr>(ui);
        in.registerObject(mm.get());
        owned.push_back(std::move(mm));
    }
    auto add = [&](std::unique_ptr<RbHost> o) -> RbHost* {
        RbHost* raw = o.get();
        in.registerObject(raw);
        owned.push_back(std::move(o));
        return raw;
    };
    auto yes = [](std::vector<Value>&) { return Value::integer(1); };
    auto no = [](std::vector<Value>&) { return Value::integer(0); };

    // A stand-in character per instrument until the characters come (M6,
    // GD09-008): what the menus ask a character [I]. The icons are
    // config/tour_solo.dta's track_icons, first row [C data].
    static const std::map<std::string, std::string> kIcon = {{"bass", "B"}, {"guitar", "G"}, {"drum", "D"}, {"vocals", "V"}};
    for (const char* inst : {"guitar", "bass", "drum", "vocals"}) {
        RbHost* c = add(std::make_unique<RbHost>(ui, std::string("prefab_") + inst));
        const std::string instrument = std::string(inst) == "bass" ? "guitar" : inst;
        c->props["instrument"] = Value::symbol(instrument);
        c->on("get_instrument", [instrument](std::vector<Value>&) { return Value::symbol(instrument); });
        c->on("instrument_icon", [instrument](std::vector<Value>&) { return Value::string(kIcon.at(instrument)); });
        c->on("track_icon", [instrument](std::vector<Value>& a) {
            const std::string t = strArg(a, 0);
            auto it = kIcon.find(t.empty() ? instrument : t);
            return Value::string(it != kIcon.end() ? it->second : kIcon.at(instrument));
        });
        c->on("get_char_name", [inst](std::vector<Value>&) { return Value::string(std::string(inst) == "drum" ? "Drummer" : std::string(inst) == "vocals" ? "Singer" : "Guitarist"); });
        c->on("get_gender", [](std::vector<Value>&) { return Value::symbol("male"); });
        c->quiet({"money", "deform", "world_fame", "tour_score", "total_world_fame"});
    }

    // gamemode: the mode's settings from config/gen/modes.dtb (defaults,
    // then the mode's own block) [C data].
    // gamemode: RB's mode switch over the same table gamecfg reads (the
    // session's mode in config/gen/modes.dtb, then (defaults)) [C data].
    RbHost* gamemode = add(std::make_unique<RbHost>(ui, "gamemode"));
    auto modeValue = [&ui](const std::string& key) { return gameCfgValue(ui, key); };
    gamemode->on("set_mode", [&ui](std::vector<Value>& a) {
        Session& s = ui.session();
        s.mode = strArg(a, 0);
        s.cfgSet.clear();
        if (a.size() > 1) s.cfgSet["player_num"] = a[1];
        return Value::integer(0);
    });
    gamemode->on("get_mode", [&ui](std::vector<Value>&) { return Value::symbol(ui.session().mode); });
    // Beatles: {gamemode in_mode m}: the mode is m or has m in its
    // (parent_mode ...) chain (config/modes.dta) [C data; I: the rule].
    gamemode->on("in_mode", [&ui](std::vector<Value>& a) {
        const std::string want = strArg(a, 0);
        std::string m = ui.session().mode;
        const DataNode* modes = ui.modes();
        for (int guard = 0; guard < 8 && !m.empty(); ++guard) {
            if (m == want) return Value::integer(1);
            const DataNode* mode = modes ? modes->find(m) : nullptr;
            const DataNode* pm = mode ? mode->find("parent_mode") : nullptr;
            if (!pm || pm->children.size() < 2) break;
            m = ui.interp().toValue(pm->children[1]).str();
        }
        return Value::integer(0);
    });
    gamemode->on("get", [modeValue](std::vector<Value>& a) { return modeValue(strArg(a, 0)); });
    // {gamemode intro_category}: the mode's (intro_category ...) (modes.dta) [C data].
    gamemode->on("intro_category", [modeValue](std::vector<Value>&) { return modeValue("intro_category"); });
    // {gamemode win_camera} / {gamemode outro_camera}: the mode's shot
    // categories for worldbase.dta's game_won / next_outro_camera [C data].
    gamemode->on("win_camera", [modeValue](std::vector<Value>&) { return modeValue("win_camera"); });
    gamemode->on("outro_camera", [modeValue](std::vector<Value>&) { return modeValue("outro_camera"); });
    gamemode->on("is_solo", [modeValue](std::vector<Value>&) { return Value::integer(modeValue("max_players").integerValue() == 1 ? 1 : 0); });
    gamemode->on("is_hth_arrangement", [modeValue](std::vector<Value>&) { return Value::integer(modeValue("player_arrangement").integerValue() == 1 ? 1 : 0); });
    // RB2 spells it is_h2h_arrangement (ui/gen/seldiff.dta seldiff_panel enter) [C data].
    gamemode->on("is_h2h_arrangement", [modeValue](std::vector<Value>&) { return Value::integer(modeValue("player_arrangement").integerValue() == 1 ? 1 : 0); });
    gamemode->on("is_band_arrangement", [modeValue](std::vector<Value>&) { return Value::integer(modeValue("player_arrangement").integerValue() == 0 ? 1 : 0); });
    gamemode->on("is_bwt", [&ui](std::vector<Value>&) { return Value::integer(ui.session().mode == "tour_world_local" ? 1 : 0); });
    gamemode->on("is_solo_tour", [&ui](std::vector<Value>&) { return Value::integer(ui.session().mode == "tour_solo" ? 1 : 0); });
    gamemode->on("separate_parts", [modeValue](std::vector<Value>&) { return modeValue("separate_parts"); });
    // C26: RB2's {gamemode is_tour} / is_jukebox / is_practice (seldiff.dta,
    // pause.dta): the mode's (is_tour TRUE) (modes.dta TOUR_MODE_PROPERTIES),
    // the jukebox / practice modes [C data].
    gamemode->on("is_tour", [modeValue](std::vector<Value>&) { return Value::integer(modeValue("is_tour").truthy() ? 1 : 0); });
    gamemode->on("is_jukebox", [&ui](std::vector<Value>&) { return Value::integer(ui.session().mode == "jukebox" ? 1 : 0); });
    gamemode->on("is_practice", [&ui](std::vector<Value>&) { return Value::integer(ui.session().mode == "practice" ? 1 : 0); });
    // {gamemode on_pause_restart} (pause.dta on_restart, practice.dta's
    // restart.btn): the mode's (on_pause_restart ...) script, modes.dta's
    // defaults {session end_game kRestart} [C data; I: GameMode runs its
    // mode's handler]. Unhandled, pause > RESTART > yes did nothing (W12F-03).
    gamemode->on("on_pause_restart", [modeValue](std::vector<Value>&) { return modeValue("on_pause_restart"); });

    // Online play is not in the port (GD09-013): a local session, signed out.
    RbHost* session = add(std::make_unique<RbHost>(ui, "session"));
    session->on("mode", no);  // kNetLocal
    // The local players in the session: player 0 and the band lobby's (wave 02).
    session->on("num_players", [&ui](std::vector<Value>&) { return Value::integer(ui.session().numJoined()); });
    // C10: The Beatles' {session num_users} (complete.dta set_up_buttons: under
    // gamemode min_players NEW SONG and REPLAY were disabled, the focus on EXIT):
    // the same count, at least the one who played [I]. GD09_RESULTS_LEGACY=1: unhandled.
    if (!SDL_getenv("GD09_RESULTS_LEGACY"))
        session->on("num_users", [&ui](std::vector<Value>&) { return Value::integer(std::max(1, ui.session().numJoined())); });
    session->on("is_busy", no);
    session->on("disabled", no);
    // C13: {session is_in_game} (game.dta on_button_held: Start pauses only
    // in a game): a song is up [I]. Unanswered it read 0 (a mic player's
    // Start never paused). GD09_CANPAUSE_LEGACY=1: unanswered.
    if (!SDL_getenv("GD09_CANPAUSE_LEGACY"))
        session->on("is_in_game", [&ui](std::vector<Value>&) { return Value::integer(ui.inGame() ? 1 : 0); });
    // {session state}: kNetInGame (the .dtb's 2) while a song is loaded
    // (ui/game.dta on_pause) [C data], else 0 [I: the other states' values].
    // {session has_player n}: the one local player [I].
    session->on("has_player", [&ui](std::vector<Value>& a) { return Value::integer(ui.session().joined(a.empty() ? -1 : a[0].integerValue()) ? 1 : 0); });
    // session clear (main_panel enter): no player, no lobby, no leader [I: RB's Session::Clear not read].
    session->on("clear", [&ui](std::vector<Value>&) {
        Session& s = ui.session();
        s.lobby = false;
        for (Session::PlayerCfg& pc : s.players) pc.participating = false, pc.slot = -1;
        s.cfgSet["leader_num"] = Value::integer(-1);
        return Value::integer(0);
    });
    // RB2 numbers the states afresh (system/run/config/gen/macros.dta:
    // kNetInLobby 0, kNetJoining 1, kNetLoading 2, kNetInGame 3) [C data]; its
    // GamePanel is the one with on_button_held (RB1's has on_pause).
    session->on("state", [&ui](std::vector<Value>&) {
        const ScriptObject* g = ui.interp().findObject("game");
        const bool rb2 = g && g->handler("on_button_held") && !g->handler("on_pause");
        return Value::integer(ui.host().gameLoaded() ? (rb2 ? 3 : 2) : 0);
    });
    session->on("num_open_slots", no);
    // RB2: every session is local (pause.dta pause_if_local pauses the game
    // only then); send_msg_to_all goes to the other machines only [I].
    session->on("is_local", yes);
    session->quiet({"send_msg_to_all", "ignore_remote_messages", "disconnect"});
    // The session's sinks (add_sink <panel>): told start_loading_msg once every
    // player config is ready (PlayerConfig set_ready -> check_ready) [I].
    static std::vector<ScriptObject*> sessionSinks;
    sessionSinks.clear();
    session->on("add_sink", [](std::vector<Value>& a) {
        if (!a.empty() && a[0].object && std::find(sessionSinks.begin(), sessionSinks.end(), a[0].object) == sessionSinks.end())
            sessionSinks.push_back(a[0].object);
        return Value::integer(0);
    });
    session->on("remove_sink", [](std::vector<Value>& a) {
        if (!a.empty()) sessionSinks.erase(std::remove(sessionSinks.begin(), sessionSinks.end(), a[0].object), sessionSinks.end());
        return Value::integer(0);
    });
    session->on("check_ready", [&ui](std::vector<Value>&) {
        const std::vector<ScriptObject*> sinks = sessionSinks;
        // RB2 names it start_loading (practice.dta sel_speed_panel: {session
        // add_sink $this (start_loading)}) [C data]; RB1 start_loading_msg.
        for (ScriptObject* o : sinks) ui.callScript(o, o->handler("start_loading") && !o->handler("start_loading_msg") ? "start_loading" : "start_loading_msg");
        return Value::integer(0);
    });
    session->quiet({"update_game_data", "send_to_all", "send_to_player", "set_invites_allowed", "ignore_remote_messages", "done_loading"});
    // {session end_game kQuit} (pause.dta's exit_new_song / exit_change_band
    // / exit_new_section, before their meta_loading screen): a local session
    // has no sinks for it (pause_panel adds itself only online); the
    // meta_loading screen that follows clears the song [I: Session EndGame
    // not read]. It was logged unhandled on pause > New Song (GD09-114).
    // W12F-03 (#166): {session end_game kRestart} (modes.dta on_pause_restart,
    // pause > RESTART > yes): Session EndGame (0x82373B08) sends end_game_msg
    // and the Game's handler (0x8242D8E0) runs {game_restart} for kRestart (0)
    // (global.dta: the game screen entered again, the confirm screen popped)
    // [C]. Ignored, RESTART left the confirm screen up for good.
    session->on("end_game", [&ui](std::vector<Value>& a) {
        if (!a.empty() && a[0].isNumber() && a[0].integerValue() == 0) ui.interp().callFunc("game_restart", {});
        return Value::integer(0);
    });
    // GD09-114: Session SetAllLocalReadyStatus (RB 0x82372F30) [C]: every
    // local player whose ready flag differs gets the new one (0x8236EEC8).
    // seldiff's panels send it FALSE as they unload (SELDIFF_PANEL_HANDLERS);
    // the port ignored it, so the next song's part / difficulty screen came
    // back with player 0 still ready: it went straight on to loading with no
    // part picked (track none: the song's first instrument, the drums).
    // GD09_READYRESET_LEGACY=1: ignored as before.
    if (SDL_getenv("GD09_READYRESET_LEGACY")) {
        session->quiet({"set_all_local_ready_status"});
    } else {
        session->on("set_all_local_ready_status", [&ui](std::vector<Value>& a) {
            const bool ready = !a.empty() && a[0].truthy();
            Interp& in = ui.interp();
            for (int p = 0; p < 4; ++p) {
                if (!ui.session().joined(p)) continue;
                const Value cfg = in.send("game", "get_player_config", {Value::integer(p)});
                if (cfg.object && in.send(cfg.object, "is_ready", {}).truthy() != ready) in.send(cfg.object, "set_ready", {Value::integer(ready ? 1 : 0)});
            }
            return Value::integer(0);
        });
    }
    // C37 (GAP-029): RB2's store net cache (ui.dta {net_cache_mgr init ...},
    // meta_loading.dta {net_cache_mgr is_unloaded}, main_dialogs.dta
    // search_for_cache / choose_cache): the port has no online store, so no
    // cache is ever loaded; the first boot's cache dialogs are the save
    // screen's (ui/panels.cpp) [I].
    {
        RbHost* netCache = add(std::make_unique<RbHost>(ui, "net_cache_mgr"));
        netCache->on("is_unloaded", [](std::vector<Value>&) { return Value::integer(1); });
        netCache->on("is_loaded", [](std::vector<Value>&) { return Value::integer(0); });
        netCache->quiet({"init", "search_for_cache", "choose_cache", "unload", "load"});
    }
    // C37 (GAP-029): Battle of the Bands challenges (tour.dta /
    // matchmaking.dta poll {botb_challenge_loader check_load}): online
    // only, nothing to load on PC [I].
    add(std::make_unique<RbHost>(ui, "botb_challenge_loader"))->quiet({"check_load", "load", "unload"});
    // The Beatles: Rock Band's ui_event_mgr (main.dta, splash.dta: transition
    // and dialog events) and story (the story mode's state) [C data: the
    // messages]: no events and no story yet, so the menus act at once; the
    // rest stay logged STUBs.
    if (!in.findObject("ui_event_mgr")) {
        RbHost* ev = add(std::make_unique<RbHost>(ui, "ui_event_mgr"));
        ev->quiet({"has_active_transition_event", "has_active_dialog_event", "is_transition_event_started", "current_event"});
        ev->stub({"trigger_event", "dismiss_event"});
    }
    if (!in.findObject("story")) {
        RbHost* st = add(std::make_unique<RbHost>(ui, "story"));
        st->quiet({"has_performer", "should_return_to_challenges", "should_skip_to_song_select", "should_play_credits",
                   "should_play_chapter_video", "has_hints_to_show", "story_haspostsong_screen", "clear_performer"});
        st->stub({"performer", "progress", "mode", "chapter", "set_progress", "set_remote_performer", "mark_hint_seen"});
    }
    RbHost* platform = add(std::make_unique<RbHost>(ui, "platform_mgr"));
    // Signed in: every local player has the port's profile (rb_profile.json,
    // ui/rb_meta.cpp), never a guest; the Xbox save screens stay skipped
    // (memcardmgr) [I: wave 02 changes D4's "nobody signed in"].
    platform->on("is_player_signed_in", yes);
    platform->on("guide_showing", no);
    platform->on("has_player_signin_changed", no);
    platform->on("is_enter_cancel_swapped", no);
    platform->on("is_player_a_guest", no);
    // gd09 C22 (a3 / c21 Options sub-screens): The Beatles asks by user
    // (options.dta warn_no_signin_goto_screen: {platform_mgr
    // is_user_signed_in $user}, {platform_mgr is_user_a_guest $user}). The
    // same answers: unhandled, they sent Player / Game / A/V Settings
    // through warn_no_signin_screen, whose panels (dialog_panel only) drop
    // background_panel, so the backdrop re-entered (its ui_enter triggers
    // again) in a glowing state the original, going straight from the
    // OPTIONS popup, never shows [C data: main.dta / options*.dta screens;
    // I: the original's profile signed in]. GD09_USERSIGNIN_LEGACY=1: unhandled.
    if (!SDL_getenv("GD09_USERSIGNIN_LEGACY")) {
        platform->on("is_user_signed_in", yes);
        platform->on("is_user_a_guest", no);
    }
    platform->quiet({"set_notify_ui_location", "disable_xmp", "enable_xmp"});
    // C10: {platform_mgr signin 1} (a SigninScreen's SIGN IN, main_dialogs.dta):
    // the local profile is signed in already, so the screen hears its
    // on_signed_in at once (the dialog pops) [I]. GD09_SIGNIN_LEGACY=1: a no-op.
    platform->on("signin", [&ui](std::vector<Value>&) {
        if (!SDL_getenv("GD09_SIGNIN_LEGACY"))
            if (ScriptObject* sc = ui.interp().findObject(ui.currentScreen()); sc && sc->handler("on_signed_in")) ui.callScript(sc, "on_signed_in", {});
        return Value::integer(0);
    });
    // RB2's input_mgr: the user whose input a screen takes (game.dta's pause
    // sets the pausing player's BandUser, pause.dta reads it back); every
    // controller is there (check_controllers: no lost-controller pause) [I:
    // InputMgr not read; the port has no controller limit].
    {
        RbHost* im = add(std::make_unique<RbHost>(ui, "input_mgr"));
        static Value user;
        user = Value::integer(0);
        im->on("set_user", [](std::vector<Value>& a) {
            user = a.empty() || (a[0].type != Value::Type::Object) ? Value::integer(0) : a[0];
            return Value::integer(0);
        });
        im->on("clear_user", [](std::vector<Value>&) { return user = Value::integer(0), Value::integer(0); });
        im->on("get_user", [](std::vector<Value>&) { return user; });
        im->on("has_user", [](std::vector<Value>&) { return Value::integer(user.type == Value::Type::Object ? 1 : 0); });
        im->on("check_controllers", yes);
        im->on("network_busy", no);
        im->quiet({"set_limit", "reset", "allow_remote_exit"});
    }
    // RB2's net_sync (the screens kept in step online): local only, so
    // disable_and_goto and force_reset_screen go to the screen at once
    // (meta_loading.dta's poll, band_ui.dta) [I: NetSync not read].
    {
        RbHost* ns = add(std::make_unique<RbHost>(ui, "net_sync"));
        ns->props["ui_disabled"] = Value::integer(0);
        ns->on("force_reset_screen", [&ui](std::vector<Value>& a) { return ui.resetScreen(strArg(a, 0)), Value::integer(0); });
        ns->on("disable_and_goto", [&ui](std::vector<Value>& a) { return ui.gotoScreen(strArg(a, 0)), Value::integer(0); });
        ns->on("set_ui_state", [ns](std::vector<Value>& a) { return ns->props["ui_state"] = a.empty() ? Value::integer(0) : a[0], Value::integer(0); });
        ns->on("get_ui_state", [ns](std::vector<Value>&) { return ns->props.count("ui_state") ? ns->props["ui_state"] : Value::integer(0); });
        ns->on("is_enabled", yes);
        ns->on("all_users_ready", yes);
        ns->on("has_destination_screen", no);
        ns->quiet({"enable", "disable", "send_net_focus"});
    }
    RbHost* profiles = add(std::make_unique<RbHost>(ui, "profile_mgr"));
    // C37 (GAP-029): endgame_helpers.dta submit_achievements ({profile_mgr
    // get_save_data $user}): no Xbox save data, so no achievement is
    // submitted (the port has none) [I].
    profiles->on("get_save_data", [](std::vector<Value>&) { return Value::integer(0); });
    // The profiles' save data: RB's saves are M7 (GD09-009; DECISIONS D4).
    profiles->on("get_save_data_from_player", no);
    // C26: Rock Band 2's band ownership (ui/tour/tour_band_sel.dta): a band
    // can be made while the profile has fewer than (profile_mgr (max_bands
    // 24)) [C data]; the characters' (max_characters 24) likewise.
    auto profileMax = [&ui](const char* key) {
        const DataNode* pm = ui.bootTree() ? ui.bootTree()->find("profile_mgr") : nullptr;
        const DataNode* n = pm ? pm->find(key) : nullptr;
        return n && n->children.size() > 1 && n->children[1].type == DataNode::Type::Int ? n->children[1].i : 24;
    };
    profiles->on("get_max_bands", [profileMax](std::vector<Value>&) { return Value::integer(profileMax("max_bands")); });
    profiles->on("get_max_chars", [profileMax](std::vector<Value>&) { return Value::integer(profileMax("max_characters")); });
    profiles->on("can_any_profile_own_a_new_band", [profileMax](std::vector<Value>&) { return Value::integer(rbProfileBands() < profileMax("max_bands") ? 1 : 0); });
    profiles->on("can_any_profile_own_a_new_char", [profileMax](std::vector<Value>&) { return Value::integer(rbProfileChars() < profileMax("max_characters") ? 1 : 0); });
    profiles->quiet({"enable_signin_activation", "disable_signin_activation"});
    profiles->on("unlock_all_songs", [&in](std::vector<Value>&) {
        const bool was = g_unlockAllSongs;
        g_unlockAllSongs = true;
        if (auto* sp = dynamic_cast<RbSongProvider*>(in.findObject("song_provider"))) sp->rebuild();
        return Value::integer(was ? 0 : 1);
    });
    // A player's options (the tutorials' lessons done, tutorial_lesson_menu.dta) [I: kept for the session].
    {
        RbHost* po = add(std::make_unique<RbHost>(ui, "player_options"));
        static std::set<std::string> done;
        po->on("is_lesson_complete", [&ui](std::vector<Value>& a) { return Value::integer(!a.empty() && done.count(ui.interp().evalValue(a[0]).str()) ? 1 : 0); });
        po->on("set_lesson_complete", [&ui](std::vector<Value>& a) { if (!a.empty()) done.insert(ui.interp().evalValue(a[0]).str()); return Value::integer(0); });
        profiles->on("get_options_from_player", [po](std::vector<Value>&) { return Value::obj(po); });
    }  // the achievements' profile: none (GD09-013)
    // The profile's options (ui/options*.dta): RB's volumes run 0..11
    // [C data: the sliders' 12 steps], each step about 2 dB below the next
    // [I]; the music's mix follows the background (the band) and the
    // foreground (the player's part) levels, the effects' level the sfx.
    static std::map<std::string, int> opts = {{"background_volume", 11}, {"foreground_volume", 11}, {"fx_volume", 11},
                                               {"crowd_volume", 11}, {"vocal_cue_volume", 11}, {"bass_boost", 0},
                                               {"dolby", 0}, {"mono", 0}, {"overscan", 0}, {"sync_preset_ix", 0},
                                               {"song_to_taskmgr_ms", 0}, {"global_options_pad", 0},
                                               // Calibration (calibration.dta: profile_mgr get_excess_audio_lag / video), ms [C data: the messages; I: kept as the other options].
                                               {"excess_audio_lag", 0}, {"excess_video_lag", 0}};
    // UiManager::applyOptions puts them in effect (with the lefty flags).
    auto applyVolumes = [&ui] { ui.applyOptions(); };
    // The options persist in the save (career.json rb_options, card C12):
    // read at boot, written on every change.
    ui.readSavedOptions();
    for (auto& [key, v] : opts)
        if (auto it = ui.career().rbOptions.find(key); it != ui.career().rbOptions.end()) v = it->second;
    applyVolumes();
    for (const auto& [key0, def] : opts) {
        const std::string key = key0;
        profiles->on("get_" + key, [key](std::vector<Value>&) { return Value::integer(opts[key]); });
        profiles->on("get_" + key + "_db", [key](std::vector<Value>&) { return Value::real(opts[key] <= 0 ? -96.0f : float(opts[key] - 11) * 2.0f); });
        profiles->on("set_" + key, [key, applyVolumes, &ui](std::vector<Value>& a) {
            if (!a.empty()) opts[key] = a.back().isNumber() ? a.back().integerValue() : (a.back().truthy() ? 1 : 0);
            const auto it = ui.career().rbOptions.find(key);
            const bool changed = it == ui.career().rbOptions.end() || it->second != opts[key];
            ui.career().rbOptions[key] = opts[key];
            applyVolumes();
            if (changed && key != "global_options_pad") ui.persistOptions();
            return Value::integer(0);
        });
    }
    // The pad that owns the system options (options.dta
    // goto_system_option_screen): set_global_options_pad keeps the pad and
    // sets a flag, global_options_pad_set returns the flag (ProfileMgr
    // handler RB 0x823D6280: +0x18 pad, +0x14 flag) [C].
    {
        static bool padSet = false;
        profiles->on("set_global_options_pad", [](std::vector<Value>& a) {
            if (!a.empty()) opts["global_options_pad"] = a.back().integerValue();
            padSet = true;
            return Value::integer(0);
        });
        profiles->on("global_options_pad_set", [](std::vector<Value>&) { return Value::integer(padSet ? 1 : 0); });
    }
    profiles->on("get_default_song_to_taskmgr_ms", no);
    profiles->on("get_max_bands_per_char", [](std::vector<Value>&) { return Value::integer(10); });
    profiles->on("get_max_leaders_per_char", [](std::vector<Value>&) { return Value::integer(10); });
    profiles->quiet({"set_not_first_timers"});
    // The player's character options (lefty, the vocal style) [I: kept for the session].
    {
        RbHost* charOpts = add(std::make_unique<RbHost>(ui, "char_options"));
        charOpts->props["lefty"] = Value::integer(0);
        charOpts->props["vocal_style"] = Value::integer(0);
        charOpts->on("get_lefty", [charOpts](std::vector<Value>&) { return charOpts->props["lefty"]; });
        charOpts->on("set_lefty", [charOpts](std::vector<Value>& a) { return charOpts->props["lefty"] = a.empty() ? Value::integer(0) : a[0]; });
        charOpts->on("get_vocal_style", [charOpts](std::vector<Value>&) { return charOpts->props["vocal_style"]; });
        charOpts->on("set_vocal_style", [charOpts](std::vector<Value>& a) { return charOpts->props["vocal_style"] = a.empty() ? Value::integer(0) : a[0]; });
        profiles->on("get_char_options_from_player", [charOpts](std::vector<Value>&) { return Value::obj(charOpts); });
    }
    profiles->on("first_timer", no);
    profiles->on("can_player_create_char", yes);
    profiles->on("is_char_name_unique", yes);
    profiles->on("is_band_name_unique", yes);
    profiles->on("can_char_create_band", yes);
    profiles->on("can_char_join_band", yes);
    profiles->on("get_mapped_profile_from_player", [](std::vector<Value>&) { return Value::integer(0); });
    profiles->on("get_max_chars_per_inst", [](std::vector<Value>&) { return Value::integer(10); });
    profiles->on("get_all_unlocked", no);
    profiles->quiet({"rebuild_profile_map"});
    // show_keyboard <player> <length> <title> <desc> <default> <panel>: the
    // name is taken as offered (VIRTUAL_KEYBOARD_RESULT_MSG ok) [I: no typed
    // entry in the port yet; the creator's random name stands].
    platform->on("show_keyboard", [&ui](std::vector<Value>& a) {
        ScriptObject* to = a.size() >= 6 ? (a[5].object ? a[5].object : ui.interp().findObject(a[5].str())) : nullptr;
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: show_keyboard (%d args) -> %s", int(a.size()), to ? to->name().c_str() : "nobody");
        if (to) {
            // VIRTUAL_KEYBOARD_RESULT_MSG is (virtual_keyboard_result_msg ($ok $text)) [C data: macros].
            ui.callScript(to, "virtual_keyboard_result_msg", {Value::integer(1), Value::string(a[4].str())});
            // The creator's name field (its handler checks the focus panel,
            // which a keyboard answered at once does not change) [I].
            if (to->name() == "charcreator_maker_panel") {
                const Value c = ui.interp().send("charcreator_panel", "get_tour_char", {});
                if (c.object && ui.interp().send(c.object, "get_char_name", {}).str().empty())
                    ui.interp().send(c.object, "set_char_name", {Value::string(a[4].str())});
                ui.callScript(to, "update_name_label");
            }
            if (to->name() == "tour_band_create_panel") {
                const Value b = ui.interp().send("tour", "performer", {});
                if (b.object && ui.interp().send(b.object, "band_name", {}).str().empty())
                    ui.interp().send(b.object, "set_band_name", {Value::string(a[4].str().empty() ? std::string("The Port Band") : a[4].str())});
                ui.callScript(to, "update_band");
            }
        } else {
            ui.logOnce("show_keyboard: no panel to answer");
        }
        return Value::integer(0);
    });
    // RB2: {virtual_keyboard show_keyboard <player> <length> <title> <desc>
    // <default> <panel>} (charcreator.dta, tour_band_create): platform_mgr's (C26).
    {
        RbHost* vk = add(std::make_unique<RbHost>(ui, "virtual_keyboard"));
        vk->on("show_keyboard", [&ui](std::vector<Value>& a) { return ui.interp().send("platform_mgr", "show_keyboard", a); });
    }
    platform->on("player_has_online_privilege", no);
    platform->on("is_confirm_cancel_swapped", no);  // C35: splash.dta first_time_instrument_panel (the how-to labels)
    platform->on("is_connected", no);
    // C14: the pad's name is the profile's (beatlesProfileName: GD09_PROFILE_NAME,
    // else $USER), as the story screens show it (C13): warn_no_signin_screen's
    // {platform_mgr get_name pad} read "Player is not currently signed in".
    // GD09_PLATFORMNAME_LEGACY=1: "Player".
    platform->on("get_name", [](std::vector<Value>&) {
        return Value::string(SDL_getenv("GD09_PLATFORMNAME_LEGACY") ? std::string("Player") : beatlesProfileName());
    });
    platform->on("get_saving_name", [](std::vector<Value>&) { return Value::string("Rock Band"); });
    profiles->on("get_sync_offset", no);
    profiles->on("get_default_sync_offset_ms", no);
    profiles->on("has_profile_map", no);
    profiles->quiet({"set_sync_offset", "update_mic_gain", "update_vocal_volume", "purge_old_data"});
    RbHost* memcard = add(std::make_unique<RbHost>(ui, "memcardmgr"));
    memcard->on("is_device_valid", no);
    // No profile signs in on PC: the Xbox save flow is skipped (-1 = nobody),
    // the port keeps its own JSON save (lesson L12) [I] (DECISIONS D4).
    auto nobody = [](std::vector<Value>&) { return Value::integer(-1); };
    memcard->on("get_new_signin_player_num", nobody);
    memcard->on("get_autosavable_player_num", nobody);
    memcard->quiet({"save_game", "load_game", "check_for_save_container", "saveload_profile_complete", "saveload_all_complete", "select_device"});
    // Audit 3 batch 5 (A3-029): saveload.dta's autoload ends with
    // {memcardmgr saveload_all_complete}, which tells the memcardmgr sinks
    // (modifiers_screen.dta's panel: save_load_all_complete_msg -> set_dirty).
    // Unchecking No Fail takes that path (saving comes back on), so the tick
    // stayed drawn until the focus moved. GD09_MEMCARDSINK_LEGACY=1: no sinks.
    if (!SDL_getenv("GD09_MEMCARDSINK_LEGACY")) {
        auto sinks = std::make_shared<std::vector<std::string>>();
        memcard->on("add_sink", [sinks](std::vector<Value>& a) {
            if (!a.empty() && a[0].type == Value::Type::Object && a[0].object &&
                std::find(sinks->begin(), sinks->end(), a[0].object->name()) == sinks->end())
                sinks->push_back(a[0].object->name());
            return Value::integer(0);
        });
        memcard->on("remove_sink", [sinks](std::vector<Value>& a) {
            if (!a.empty() && a[0].type == Value::Type::Object && a[0].object)
                sinks->erase(std::remove(sinks->begin(), sinks->end(), a[0].object->name()), sinks->end());
            return Value::integer(0);
        });
        memcard->on("saveload_all_complete", [sinks, &ui](std::vector<Value>&) {
            const std::vector<std::string> now = *sinks;
            for (const std::string& n : now)
                if (ScriptObject* o = ui.interp().findObject(n)) ui.callScript(o, "save_load_all_complete_msg");
            return Value::integer(0);
        });
    }
    RbHost* sink = add(std::make_unique<RbHost>(ui, "band_ui_sink"));
    sink->on("has_event", no);
    sink->on("is_network_busy", no);
    sink->on("get_controller_type", [&ui](std::vector<Value>& a) { return Value::integer(ui.host().controllerType(a.empty() ? 0 : a[0].integerValue())); });
    sink->on("is_forced_transition_active", no);
    // sync_screen <screen> [depth]: the band's screen change (UiManager::syncScreen), local only here [I: the network sync].
    sink->on("sync_screen", [&ui](std::vector<Value>& a) {
        if (!a.empty())
            ui.syncScreen(a[0].type == Value::Type::Object && a[0].object ? a[0].object->name() : a[0].str(),
                          a.size() > 1 ? int(a[1].integerValue()) : 0);
        return Value::integer(0);
    });
    sink->quiet({"enable_lefty_override", "set_net_sync", "net_sync", "set_block_mode", "dismiss_event", "hide_network_busy_icon",
                 "show_network_busy_icon", "set_controller_level"});
    // check_controllers: every player's controller is there (ui/game.dta: FALSE
    // pushes pause_controller_screen) [I: the port's own disconnect pause is the input layer's].
    sink->on("check_controllers", yes);
    sink->on("current_event", no);  // no band event (sign_out, invites) [I]
    // force_reset_screen <screen>: a reset to it (0x82410168: UIManager
    // ResetScreen, meta_loading.dta: the paused game pushed below goes) [C; I: the reset's network side].
    sink->on("force_reset_screen", [&ui](std::vector<Value>& a) {
        if (!a.empty()) ui.resetScreen(a[0].type == Value::Type::Object && a[0].object ? a[0].object->name() : a[0].str());
        return Value::integer(0);
    });
    installRbMeta(ui, in, owned);
    in.addBuiltin("localize_token", in.builtin("localize"));
    // joypad_is_calbert_guitar <user num> (calibration.dta cal_welcome_screen):
    // the Rock Band 2 guitar with the light / microphone calibration sensor;
    // the port's controllers have none, so the manual-first path (CONTINUE)
    // is taken, as the original's with the reference guitar [I].
    in.addBuiltin("joypad_is_calbert_guitar", [](Interp&, const DataNode&) { return Value::integer(0); });
    // fmt_money <n> (shop.dta shop_money_panel, shop_confirm_panel): the
    // amount as the original's rocker tag and Purchase? dialog show it
    // ("$125", "$39") [I: the format, from the reference frames; the
    // thousands separator for 1000 and more is the port's: needs research].
    in.addBuiltin("fmt_money", [](Interp& i2, const DataNode& cmd) {
        const long long n = cmd.children.size() > 1 ? i2.eval(cmd.children[1]).integerValue() : 0;
        std::string digits = std::to_string(n < 0 ? -n : n), out;
        for (size_t k = 0; k < digits.size(); ++k) {
            if (k && (digits.size() - k) % 3 == 0) out += ',';
            out += digits[k];
        }
        return Value::string(std::string(n < 0 ? "-$" : "$") + out);
    });
    // basename <name>: the name without its extension (easy.btn -> easy) [I: RB's builtin, by its use].
    in.addBuiltin("basename", [](Interp& i2, const DataNode& cmd) {
        const Value v = cmd.children.size() > 1 ? i2.eval(cmd.children[1]) : Value::symbol("");
        std::string n = v.type == Value::Type::Object && v.object ? v.object->name() : v.str();
        if (const size_t sl = n.find_last_of("/\\"); sl != std::string::npos) n = n.substr(sl + 1);
        if (const size_t d = n.rfind('.'); d != std::string::npos) n = n.substr(0, d);
        return Value::symbol(n);
    });
    // shop find_token <gender> <category> <outfit>: the outfit's name token (the outfit's own symbol) [I].
    add(std::make_unique<RbHost>(ui, "shop"))->on("find_token", [](std::vector<Value>& a) { return Value::symbol(strArg(a, 2)); });
    // cnv_instrumenttoicon <instrument>: its icon character (track_icons) [C data].
    in.addBuiltin("cnv_instrumenttoicon", [](Interp& i2, const DataNode& cmd) {
        const std::string t = cmd.children.size() > 1 ? i2.eval(cmd.children[1]).str() : std::string();
        return Value::string(t == "drum" ? "D" : t == "vocals" ? "V" : t == "bass" ? "B" : "G");
    });
    // The online services are not in the port (GD09-013): answered, empty.
    // Audit 3 batch 5: the local leaderboards (rb_meta.cpp); GD09_LEADERBOARDS_LEGACY=1: the old quiet host.
    if (SDL_getenv("GD09_LEADERBOARDS_LEGACY")) {
        add(std::make_unique<RbHost>(ui, "leaderboards"))->quiet({"cancel_enumerate", "clear_type", "create", "destroy", "enum_complete", "enumerate",
                                                                  "get_filter", "get_provider", "get_song_sym", "get_track_type_char", "get_type",
                                                                  "set_limits", "set_page_size"});
    } else {
        auto lb = makeRbLeaderboards(ui);
        in.registerObject(lb.get());
        owned.push_back(std::move(lb));
    }
    add(std::make_unique<RbHost>(ui, "achievements"))->quiet({"submit"});
    for (const char* f : {"song_preview_bg", "song_preview_fg", "song_preview_fg_instr", "song_preview_crowd"})
        in.addBuiltin(f, [](Interp&, const DataNode&) { return Value::integer(0); });  // the preview's mix levels [I: one mix]
    in.addBuiltin("clamp", [](Interp& i2, const DataNode& cmd) {
        const float v = cmd.children.size() > 1 ? i2.eval(cmd.children[1]).number() : 0.0f;
        const float lo = cmd.children.size() > 2 ? i2.eval(cmd.children[2]).number() : v, hi = cmd.children.size() > 3 ? i2.eval(cmd.children[3]).number() : v;
        return Value::real(std::clamp(v, lo, hi));
    });
    in.addBuiltin("joypad_get_players_padnum", [](Interp& i2, const DataNode& cmd) {
        return Value::integer(cmd.children.size() > 1 ? i2.eval(cmd.children[1]).integerValue() : 0);
    });
    // presence_mgr: Xbox Live rich presence, not in the port (GD09-013).
    add(std::make_unique<RbHost>(ui, "presence_mgr"))->quiet({"set_mode", "set_presence", "update", "set_prepare_to_rock", "set_assembling_band", "set_customizing_rocker",
                                                              "set_making_a_rocker", "set_past_tour_hub", "set_creating_band"});
    // C26: the lobby's network parts (RB2 matchmaking.dta) in a local
    // session: matchmaker (Xbox Live's finding) is idle; lock_step_mgr
    // start_lock (every machine ready before the band goes on) completes at
    // once with this machine's is_lock_step_ready (the current screen's) [I:
    // RB2's LockStepMgr not read]; band_ui's flags are the network's.
    add(std::make_unique<RbHost>(ui, "matchmaker"))->quiet({"cancel_find", "find", "set_mode"});
    RbHost* bandUi = add(std::make_unique<RbHost>(ui, "band_ui"));
    bandUi->quiet({"set", "reset_disband", "trigger_disband_if_necessary", "dismiss_event"});
    // C26: no pending band event (sign out, pad lost, invite: loading.dta / meta_loading.dta) [I].
    bandUi->on("current_event", [](std::vector<Value>&) { return Value::symbol(""); });
    {
        RbHost* lock = add(std::make_unique<RbHost>(ui, "lock_step_mgr"));
        lock->on("start_lock", [&ui](std::vector<Value>&) {
            ScreenObj* s = ui.current();
            if (!s) return Value::integer(0);
            const Value ok = ui.callScript(s, "is_lock_step_ready");
            ui.callScript(s, "lock_step_complete", {Value::integer(ok.isUnhandled() || ok.truthy() ? 1 : 0)});
            return Value::integer(0);
        });
        lock->quiet({"end_lock", "cancel_lock"});
    }
    // entity_uploader: Rock Central (online) checks a new name or band; not
    // in the port (GD09-013): done at once, accepted (ROCK_CENTRAL_OP_COMPLETE_MSG
    // with a code that is no error) [I].
    RbHost* uploader = add(std::make_unique<RbHost>(ui, "entity_uploader"));
    auto uploaded = [&ui](std::vector<Value>& a) {
        ScriptObject* to = a.size() >= 2 ? (a[1].object ? a[1].object : ui.interp().findObject(a[1].str())) : nullptr;
        if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: entity_uploader (%d args) -> %s", int(a.size()), to ? to->name().c_str() : "nobody");
        if (to) {
            // (rock_central_op_complete_msg ($success $arg1 $arg2)), RB_RETCODE_SUCCESS [C data: macros].
            ui.callScript(to, "rock_central_op_complete_msg", {Value::integer(1), Value::integer(0), Value::integer(0)});
        }
        return Value::integer(0);
    };
    uploader->on("update_char", uploaded);
    uploader->on("update_band", uploaded);
    // get_font_char_from_controller_type <kController*>: the instrument's icon
    // character (config/tour_solo.dta track_icons' first row) [C data].
    in.addBuiltin("get_font_char_from_controller_type", [](Interp& i2, const DataNode& cmd) {
        const int t = cmd.children.size() > 1 ? i2.eval(cmd.children[1]).integerValue() : 1;
        return Value::string(t == 0 ? "D" : t == 2 ? "V" : "G");
    });  // tour, the profile's characters and bands (ui/rb_meta.cpp)
    // The Beatles (seldiff.dta part_select_init): {get_font_char_from_track_type
    // <kTrack*> <level>}: the track's icon character [I: as the controller's].
    in.addBuiltin("get_font_char_from_track_type", [](Interp& i2, const DataNode& cmd) {
        const int t = cmd.children.size() > 1 ? i2.eval(cmd.children[1]).integerValue() : 2;
        return Value::string(t == 0 ? "D" : t == 1 ? "B" : t == 3 ? "V" : "G");
    });
    // Card C6: {get_font_char_for_harmony_mics <2|3> <level>}: the Harmony
    // part's icon character [I: the vocal icon; the font's 2- / 3-mic
    // glyphs are not identified].
    // C11: instrument_icons.font's glyphs: "2" / "3" the two- / three-mic
    // icons, "4" / "5" their second row (silver), "@" / "#" the third (gold)
    // [C data: the font's sheet; I: the level as the row].
    // GD09_HARMONYICON_LEGACY=1: "V".
    in.addBuiltin("get_font_char_for_harmony_mics", [](Interp& i2, const DataNode& cmd) {
        if (SDL_getenv("GD09_HARMONYICON_LEGACY")) return Value::string("V");
        const int mics = cmd.children.size() > 1 ? i2.eval(cmd.children[1]).integerValue() : 3;
        const int level = cmd.children.size() > 2 ? i2.eval(cmd.children[2]).integerValue() : 0;
        static const char* kRows[3][2] = {{"2", "3"}, {"4", "5"}, {"@", "#"}};
        return Value::string(kRows[std::clamp(level, 0, 2)][mics >= 3 ? 1 : 0]);
    });
    RbHost* charCache = add(std::make_unique<RbHost>(ui, "char_cache"));
    // The characters' cache: the band's loading is M6's (GD09-008) [I].
    charCache->quiet({"cache_update", "cache_enable", "cache_clear", "iterate", "light_characters", "load_instruments",
                      "world_configure_characters", "reclaim_characters", "request", "check_outside_refs"});
    charCache->on("loaded", yes);
    charCache->on("meta_configure_done", yes);  // meta_loading.dta waits on it [I: nothing to configure]
    // content_mgr: the Music Store / downloads are not in the port (GD09-013):
    // the disc's content is all there is, its refresh always done.
    RbHost* content = add(std::make_unique<RbHost>(ui, "content_mgr"));
    content->on("refresh_done", yes);
    content->quiet({"start_refresh"});
    // session_mgr (RB SessionMgr, handler 0x82834798): the local session is
    // ready at once [I: RB's completes asynchronously].
    // add_local_player <player> <controller type> (RB 0x82832788) [C]: the
    // player joins with its controller; the first one of a band lobby
    // leads unless the mode is the Band World Tour (whose leader
    // update_band_leader picks); the sinks registered for new_local_player
    // hear it (the band lobby's joining slot), the panel that asked
    // (wait_for_session_ready) session_ready_complete_msg.
    RbHost* sessionMgr = add(std::make_unique<RbHost>(ui, "session_mgr"));
    // C61: each sink with its object's name, taken when added: a sink whose
    // object went with its screen was found dead by reading the freed
    // object's name (a use after free: rb_band_lobby crashed back from the
    // creator); now by its name, never touching the object.
    struct MgrSink {
        ScriptObject* first;
        std::string second, name;
    };
    static std::vector<MgrSink> mgrSinks;
    mgrSinks.clear();
    sessionMgr->on("add_sink", [](std::vector<Value>& a) {
        if (a.empty() || !a[0].object) return Value::integer(0);
        const std::string m = a.size() > 1 ? a[1].str() : std::string();
        for (const auto& [o, msg, nm] : mgrSinks)
            if (o == a[0].object && msg == m) return Value::integer(0);
        mgrSinks.push_back({a[0].object, m, a[0].object ? a[0].object->name() : std::string()});
        return Value::integer(0);
    });
    sessionMgr->on("remove_sink", [](std::vector<Value>& a) {
        if (a.empty()) return Value::integer(0);
        const std::string m = a.size() > 1 ? a[1].str() : std::string();
        mgrSinks.erase(std::remove_if(mgrSinks.begin(), mgrSinks.end(),
                                      [&](const auto& e) { return e.first == a[0].object && (m.empty() || e.second == m); }),
                       mgrSinks.end());
        return Value::integer(0);
    });
    // The sinks for `msg` still alive (a player slot goes with its screen).
    auto notify = [&ui](const std::string& msg, std::vector<Value> args) {
        mgrSinks.erase(std::remove_if(mgrSinks.begin(), mgrSinks.end(),
                                      [&](const auto& e) { return !e.first || ui.interp().findObject(e.name) != e.first; }),
                       mgrSinks.end());
        const auto sinks = mgrSinks;
        for (const auto& [o, m, name] : sinks)
            // (add_sink $this (msg ...)): a list of messages, as its text [C12].
            if (m.empty() || m == msg || (m.find(msg) != std::string::npos && m.front() == '(')) ui.callScript(o, msg, args);
    };
    // update_band_leader (RB 0x82831238) [C]: only in the Band World Tour
    // with choose_leader_from_band; a known local band's leader is the
    // player playing its leader (the first member [I]), otherwise the
    // leader stays while in the session, else the first player in it [I:
    // 0x82616DD8 not read].
    auto updateLeader = [&ui]() {
        Session& s = ui.session();
        if (s.mode != "tour_world_local" || !gameCfgValue(ui, "choose_leader_from_band").truthy()) return;
        int leader = gameCfgValue(ui, "leader_num").integerValue();
        if (ui.interp().send("tour", "bwtmode", {}).integerValue() == 2) {
            leader = -1;
            ScriptObject* band = ui.interp().send("tour", "performer", {}).object;
            const Value first = band ? ui.interp().send(band, "leader_char_name", {}) : Value::integer(0);
            for (int p = 0; p < 4 && leader < 0; ++p) {
                if (!s.joined(p) || !s.players[size_t(p)].hasChar) continue;
                ScriptObject* c = ui.interp().findObject(s.players[size_t(p)].character);
                if (c && first.isText() && ui.interp().send(c, "get_char_name", {}).str() == first.str()) leader = p;
            }
        } else if (leader < 0 || !s.joined(leader)) {
            leader = -1;
            for (int p = 0; p < 4 && leader < 0; ++p)
                if (s.joined(p)) leader = p;
        }
        s.cfgSet["leader_num"] = Value::integer(leader);
    };
    // Rock Band 2's add_local_user <user> (ui/main/main.dta main_quickplay_panel:
    // {session_mgr add_local_user $player}) [C data]: a BandUser, not a player
    // number; the port's players are numbers, the user object's or 0 [I].
    sessionMgr->on("add_local_user", [&ui, notify](std::vector<Value>& a) {
        int n = !a.empty() && a[0].isNumber() ? a[0].integerValue() : 0;
        if (!a.empty() && a[0].type == Value::Type::Object) n = ui.interp().send(a[0].object, "player_num", {}, false).integerValue();
        n = std::clamp(n, 0, 3);
        std::vector<Value> args{Value::integer(n)};
        const Value r = ui.interp().send("session_mgr", "add_local_player", args);
        // Card C8: outside a band lobby (RB2's solo quickplay, main.dta
        // solo.btn) the one player takes the slot of its controller's kind
        // (the gamepad menu's: guitar slot 0, drums 1, mic 2;
        // COOP_SLOTS_ORDER), so seldiff.dta shows a drummer or a singer its
        // difficulties, not GUITAR / BASS [I: RB2's slot assignment not read].
        Session& s = ui.session();
        if (!s.lobby) {
            Session::PlayerCfg& pc = s.players[0];
            pc.controllerType = ui.host().controllerType(n);
            static const int kSlotOf[3] = {1, 0, 2};  // kControllerDrum 0, Guitar 1, Vocals 2
            pc.slot = kSlotOf[std::clamp(pc.controllerType, 0, 2)];
        }
        // RB2's sinks of add_local_user_result_msg ($success $user)
        // (training.dta training_menu_panel: the tutorials, practice) [C
        // data]: a local user is always added [I, C12].
        notify("add_local_user_result_msg", {Value::integer(1), !a.empty() ? a[0] : Value::integer(n)});
        return r;
    });
    // RB2: the leader's number and user (BandUser: the port's player config) [I: player 0 unless set].
    sessionMgr->on("get_leader_num", [&ui](std::vector<Value>&) {
        const int l = gameCfgValue(ui, "leader_num").integerValue();
        return Value::integer(l >= 0 && l < 4 && ui.session().joined(l) ? l : 0);
    });
    // Beatles (matchmaking.dta on_start): {session_mgr has_leader_user}: a player joined [I].
    sessionMgr->on("has_leader_user", [&ui](std::vector<Value>&) { return Value::integer(ui.session().numJoined() > 0 ? 1 : 0); });
    sessionMgr->on("get_leader_user", [&ui](std::vector<Value>&) {
        const Value n = ui.interp().send("session_mgr", "get_leader_num", {});
        return ui.interp().send("game", "get_player_config", {n});
    });
    sessionMgr->on("add_local_player", [&ui, notify, updateLeader](std::vector<Value>& a) {
        Session& s = ui.session();
        const int n = a.empty() ? -1 : a[0].integerValue();
        if (n >= 0 && size_t(n) < s.players.size()) {
            const bool first = s.numJoined() == 0;
            if (a.size() > 1) s.players[size_t(n)].controllerType = a[1].integerValue();
            // Outside a band lobby the port's game has its one player as
            // player 0, whichever pad joined (the solo menus) [I].
            if (s.lobby) {
                s.players[size_t(n)].participating = true;
                if (first && s.mode != "tour_world_local") s.cfgSet["leader_num"] = Value::integer(n);
                else updateLeader();
                notify("new_local_player", {Value::integer(n)});
            }
        }
        if (ScriptObject* w = ui.sessionWaiter()) {
            ui.setSessionWaiter(nullptr);
            ui.interp().send(w, "session_ready_complete_msg", {});
        }
        return Value::integer(0);
    });
    // remove_local_player <player> (RB 0x82834138) [C]: the player leaves;
    // when it led, the first player left leads [I: RB's order of the
    // session's players].
    sessionMgr->on("remove_local_player", [&ui](std::vector<Value>& a) {
        Session& s = ui.session();
        const int n = a.empty() ? -1 : a[0].integerValue();
        if (n < 0 || size_t(n) >= s.players.size()) return Value::integer(0);
        s.players[size_t(n)].participating = false;
        s.players[size_t(n)].hasChar = false;
        if (gameCfgValue(ui, "leader_num").integerValue() == n) {
            int leader = -1;
            for (int p = 0; p < 4 && leader < 0; ++p)
                if (s.joined(p)) leader = p;
            s.cfgSet["leader_num"] = Value::integer(leader);
        }
        return Value::integer(0);
    });
    // get_gamertag_provider <slot> <slot num> <hth> <local network>: the
    // signed-in gamertags a slot can join with (Xbox Live) [I: none in the
    // port, whose players are its local pads: the script keeps the list's own].
    in.addBuiltin("get_gamertag_provider", [](Interp&, const DataNode&) { return Value::integer(0); });
    sessionMgr->on("update_band_leader", [updateLeader](std::vector<Value>&) { return updateLeader(), Value::integer(0); });
    sessionMgr->on("is_finding", no);
    sessionMgr->quiet({"cancel_find", "send_to_all"});
    {
        auto sp = std::make_unique<RbSongProvider>(ui);
        in.registerObject(sp.get());
        owned.push_back(std::move(sp));
    }
    RbHost* songMgr = add(std::make_unique<RbHost>(ui, "song_mgr"));
    songMgr->on("has_song", [&ui](std::vector<Value>& a) { return Value::integer(songInfoIndex(ui, strArg(a, 0)) >= 0 ? 1 : 0); });
    songMgr->on("is_song_shared", yes);
    songMgr->quiet({"reset_shared_songs"});
    // C26: the tour's loading (loading.dta): recent songs (online song lists),
    // the loading screen's character mode, the network cable: none in the port [I].
    songMgr->quiet({"add_recent_song"});
    charCache->quiet({"set_loading_screen_mode"});
    platform->on("is_ethernet_cable_connected", no);
    // song_mgr song_name / by_line: the song's name, and "by <artist>" [I: the by-line's wording is the locale's].
    songMgr->on("song_name", [&ui](std::vector<Value>& a) {
        const int i = songInfoIndex(ui, strArg(a, 0));
        return Value::string(i >= 0 ? ui.host().songs()[size_t(i)].name : strArg(a, 0));
    });
    songMgr->on("song_artist", [&ui](std::vector<Value>& a) {
        const int i = songInfoIndex(ui, strArg(a, 0));
        return Value::string(i >= 0 ? ui.host().songs()[size_t(i)].artist : std::string());
    });
    // Card C6: song_mgr num_vocal_parts <song>: songs.dtb's (vocal_parts n)
    // [C data]; seldiff.dta shows the 2- or 3-mic Harmony icon by it.
    songMgr->on("num_vocal_parts", [&ui](std::vector<Value>& a) {
        const int i = songInfoIndex(ui, strArg(a, 0));
        return Value::integer(i >= 0 ? ui.host().songs()[size_t(i)].vocalParts : 1);
    });
    // song_mgr vocal_gender <song>: songs.dtb's (vocal_gender male|female) [C data].
    songMgr->on("vocal_gender", [&ui](std::vector<Value>& a) {
        const int i = songInfoIndex(ui, strArg(a, 0));
        const std::string g = i >= 0 ? ui.host().songs()[size_t(i)].vocalGender : std::string();
        return Value::symbol(g.empty() ? "male" : g);
    });
    // song_mgr anim_tempo <song>: songs.dtb's (anim_tempo kTempoSlow |
    // kTempoMedium | kTempoFast), the macros' 16 / 32 / 64 [C data]; the
    // crowd's clip flags (world/crowd.dta intro_start, GD09-071).
    songMgr->on("anim_tempo", [&ui](std::vector<Value>& a) {
        const int i = songInfoIndex(ui, strArg(a, 0));
        const int t = i >= 0 ? ui.host().songs()[size_t(i)].animTempo : 1;
        return Value::integer(t >= 16 ? t : 16 << std::clamp(t, 0, 2));
    });
    songMgr->on("by_line", [&ui](std::vector<Value>& a) {
        const int i = songInfoIndex(ui, strArg(a, 0));
        return Value::string(i >= 0 ? ui.host().songs()[size_t(i)].artist : std::string());
    });
    // Rock Band 2's song list (ui/gen/song_select.dta try_save_song,
    // refresh_top): the disc's songs are all mounted and of this version [I].
    songMgr->on("is_song_mounted", yes);
    // song_mgr rank_tier <rank> <part> / num_rank_tiers <part> /
    // rank_tier_token <tier> (ui/gen/song_select.dta refresh_bottom: the
    // details card's diff_<part>1..5.mesh lit up to the tier, the skull
    // material at tier 6; config/band.dta song_groupings rank: seven tiers,
    // generic_tier1 2 3 4 6 8 9 = Warmup .. Impossible) [C data]. The rank
    // values where each tier starts are not in the data: the published RB2
    // ones [I]; num_rank_tiers: see below.
    // C17: the tiers by count, as SongMgr cuts them (RB 0x82434020, see
    // RbSongProvider::tierTops above) [C]: the instrument's ranked disc
    // songs (not tutorials, not unlockable) sorted by rank and cut into
    // band.dta's song_groupings rank tiers (seven) by count, the remainder
    // to the last tiers; a song's tier is the first whose top rank is at
    // least its own. Guitar: tops 144 193 246 300 353 405 505, so WARMUP is
    // the guitar ranks up to 144 (the reference's "(11 SONGS)" counts one
    // song fewer: see CHANGES C17). GD09_RANKTIER_LEGACY=1: the published
    // rank starts.
    songMgr->on("rank_tier", [&ui](std::vector<Value>& a) {
        static const std::map<std::string, std::array<int, 6>> kStarts = {
            {"guitar", {139, 176, 221, 267, 333, 409}}, {"bass", {135, 181, 228, 293, 364, 436}},
            {"drum", {124, 151, 178, 242, 345, 448}},   {"vocals", {132, 175, 218, 279, 353, 427}},
            {"band", {163, 215, 243, 267, 292, 345}}};
        const int rank = !a.empty() && a[0].isNumber() ? a[0].integerValue() : 0;
        const std::string part = strArg(a, 1);
        if (rank <= 0) return Value::integer(0);
        if (SDL_getenv("GD09_RANKTIER_LEGACY")) {
            auto it = kStarts.find(part);
            int tier = 0;
            if (it != kStarts.end())
                for (int st : it->second) tier += rank >= st ? 1 : 0;
            return Value::integer(tier);
        }
        static std::map<std::string, std::vector<int>> tops;
        auto& t = tops[part];
        if (t.empty()) {
            const DataNode* g = ui.bootTree() ? ui.bootTree()->find("song_groupings") : nullptr;
            const DataNode* r = g ? g->find("rank") : nullptr;
            const int numTiers = r ? int(r->children.size()) - 1 : 7;
            std::vector<int> ranks;
            for (const SongInfo& s : ui.host().songs())
                if (!s.tutorial && !s.unlockable && !s.foreign() && s.rank.count(part)) ranks.push_back(s.rank.at(part));
            std::sort(ranks.begin(), ranks.end());
            const int n = int(ranks.size());
            if (numTiers > 0 && n > 0) {
                const int q = n / numTiers, rem = n % numTiers;
                int start = 0;
                for (int i = 0; i < numTiers; ++i) {
                    start += q + (i >= numTiers - rem ? 1 : 0);
                    t.push_back(ranks[size_t(std::clamp(start - 1, 0, n - 1))]);
                }
            }
            if (SDL_getenv("GD09_UILOG")) {
                std::string l;
                for (int x : t) l += " " + std::to_string(x);
                SDL_Log("ui: song_mgr rank tiers %s (%d songs):%s", part.c_str(), n, l.c_str());
            }
        }
        for (size_t i = 0; i < t.size(); ++i)
            if (rank <= t[i]) return Value::integer(int(i));
        return Value::integer(t.empty() ? 0 : int(t.size()) - 1);
    });
    // C29 (GAP-016): the seven tiers of band.dta's song_groupings rank. The
    // card's loop is {foreach_int $r 1 {- {num_rank_tiers} 1}} with an
    // exclusive end, so 7 sets diff_<part>1..5; with 6 the 5th button kept
    // its milo material (a dark-filled pip on every row) [C data].
    songMgr->on("num_rank_tiers", [&ui](std::vector<Value>&) {
        const DataNode* g = ui.bootTree() ? ui.bootTree()->find("song_groupings") : nullptr;
        const DataNode* r = g ? g->find("rank") : nullptr;
        return Value::integer(r && r->children.size() > 1 ? int(r->children.size()) - 1 : 7);
    });
    songMgr->on("rank_tier_token", [](std::vector<Value>& a) {
        static const char* kTokens[] = {"generic_tier1", "generic_tier2", "generic_tier3", "generic_tier4",
                                        "generic_tier6", "generic_tier8", "generic_tier9"};
        const int t = !a.empty() && a[0].isNumber() ? std::clamp(a[0].integerValue(), 0, 6) : 0;
        return Value::symbol(kTokens[t]);
    });
    // C12 (r7 3.2): the InstrumentDifficultyDisplay type's set_song:
    // song_mgr rank_tier_for_song <song> <inst> (the instrument's rank cut
    // into the tiers, as rank_tier) and part_plays_in_song <song> <inst>
    // (band always; else the song's tracks name the part) [C data: the
    // messages; I: their answers from songs.dta]. GD09_IDD_LEGACY=1: absent.
    if (!SDL_getenv("GD09_IDD_LEGACY")) {
        songMgr->on("rank_tier_for_song", [&ui](std::vector<Value>& a) {
            const int i = songInfoIndex(ui, strArg(a, 0));
            std::string inst = strArg(a, 1);
            if (inst == "drums") inst = "drum";
            if (i < 0) return Value::integer(0);
            const auto& rk = ui.host().songs()[size_t(i)].rank;
            auto it = rk.find(inst);
            if (it == rk.end()) return Value::integer(0);
            return ui.interp().send("song_mgr", "rank_tier", {Value::integer(it->second), Value::symbol(inst)}, false);
        });
        songMgr->on("part_plays_in_song", [&ui](std::vector<Value>& a) {
            std::string inst = strArg(a, 1);
            if (inst == "drums") inst = "drum";
            if (inst == "band") return Value::integer(1);
            const std::vector<std::string> t = songInstruments(ui, strArg(a, 0));
            if (std::find(t.begin(), t.end(), inst) != t.end()) return Value::integer(1);
            const int i = songInfoIndex(ui, strArg(a, 0));
            return Value::integer(i >= 0 && ui.host().songs()[size_t(i)].rank.count(inst) && ui.host().songs()[size_t(i)].rank.at(inst) > 0 ? 1 : 0);
        });
    }
    songMgr->on("check_version", yes);
    songMgr->quiet({"is_song_exported", "has_missing_parts"});
    installRb2SongSelect(ui, in, owned);
}

}  // namespace ui
