// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
//
// C10: The Beatles: Rock Band's story mode natives (clean room: built from
// the disc's scripts and data, ui/story/gen/*.dta, config/gen/story*.dta,
// and the reference captures; nothing here is read from the executable, so
// every answer is [I] unless it says [C data]).
//
//   {get_band_provider} / {get_player_entry_provider} (story_progress_sel.dta):
//     SELECT A STORY's save slots (band.lst, resource list_band_chooser:
//     slot_number.lbl "A)", empty.lbl "- EMPTY -", chapternum.lbl ...) and
//     its four player rows (players.lst, list_saveselect_players:
//     gamertag.lbl, description.lbl "not connected").
//   story: the chosen progress (create_new_progress / set_progress), its
//     performer (StoryPerformer: chapter, in_chapter_challenge ...).
// GD09_STORY_LEGACY=1: none of it (the old stubs).
#include <SDL3/SDL.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "data/dta.h"
#include "game/song_db.h"
#include "ui/natives.h"
#include "ui/ui_host.h"
#include "ui/ui_manager.h"
#include "ui/ui_objects.h"
#include "render/ui_view.h"

namespace ui {

namespace {

int iarg(const std::vector<Value>& a, size_t i, int def = 0) { return i < a.size() && a[i].isNumber() ? a[i].integerValue() : def; }

// config/story.dta (chapter_data (chapters (chapter1 (songs ...) (video ...)) ...)) [C data].
struct Chapter {
    std::string name, video, backArt;
    std::vector<std::string> songs;
};

std::vector<Chapter> readChapters(UiManager& ui) {
    std::vector<Chapter> out;
    const DataNode* boot = ui.bootTree();
    const DataNode* story = boot ? boot->find("story") : nullptr;
    const DataNode* cd = story ? story->find("chapter_data") : nullptr;
    const DataNode* chs = cd ? cd->find("chapters") : nullptr;
    if (!chs) return out;
    for (size_t i = 1; i < chs->children.size(); ++i) {
        const DataNode& c = chs->children[i];
        if (!c.isList() || c.children.empty() || !c.children[0].isText()) continue;
        Chapter ch;
        ch.name = c.children[0].s;
        if (const DataNode* s = c.find("songs"))
            for (size_t k = 1; k < s->children.size(); ++k)
                if (s->children[k].isText()) ch.songs.push_back(s->children[k].s);
        if (const DataNode* v = c.find("video"); v && v->children.size() > 1) ch.video = v->children[1].s;
        if (const DataNode* b = c.find("back_art"); b && b->children.size() > 1) ch.backArt = b->children[1].s;
        out.push_back(std::move(ch));
    }
    return out;
}

// One story save: the songs played (stars per song).
struct Progress {
    bool used = false;
    int slot = 0;
    std::vector<std::pair<std::string, int>> songStars;
    int stars(const std::string& song) const {
        for (const auto& [s, n] : songStars)
            if (s == song) return n;
        return -1;
    }
};

struct StoryState {
    Progress slots[3];
    int current = -1;  // the slot of the progress in play
    int chapter = 0;
    bool challenge = false;
    std::string song;  // the chapter song in play (the song list's choice)
};

StoryState& state() {
    static StoryState s;
    return s;
}

// SELECT A STORY's rows (r7 5.1 [C]): BandSelectPanel's band provider
// entries {kind, user, save, slot}: one spacer (kind 5); per connected
// local user a block: a signed-in profile gives ONE spacer then a row per
// save slot (kind 0 a save, 1 an empty slot); a user not connected gives
// spacer, spacer, kind 3 (story_saveselect_notconnected), spacer; then two
// more spacers when the session is not local_network. The engine has one
// local profile (user 0, three slots) and three users not connected.
// C12: GD09_STORYROWS_LEGACY=1: the three slot rows alone (C10).
class StoryBandProvider : public ListProvider {
public:
    explicit StoryBandProvider(UiManager& ui) : ListProvider("story_band_provider", "StoryBandProvider"), ui_(ui) {}
    struct Entry {
        int kind = 5, user = 0, slot = -1;
    };
    static bool legacy() {
        static const bool l = SDL_getenv("GD09_STORYROWS_LEGACY") != nullptr;
        return l;
    }
    std::vector<Entry> entries() const {
        std::vector<Entry> e;
        if (legacy()) {
            for (int i = 0; i < 3; ++i) e.push_back({state().slots[i].used ? 0 : 1, 0, i});
            return e;
        }
        e.push_back({5, -1, -1});
        e.push_back({5, 0, -1});
        for (int i = 0; i < 3; ++i) e.push_back({state().slots[i].used ? 0 : 1, 0, i});
        for (int u = 1; u < 4; ++u) {
            e.push_back({5, u, -1});
            e.push_back({5, u, -1});
            e.push_back({3, u, -1});
            e.push_back({5, u, -1});
        }
        e.push_back({5, -1, -1});
        e.push_back({5, -1, -1});
        return e;
    }
    int slotAt(int pos) const {
        const auto e = entries();
        return pos >= 0 && pos < int(e.size()) && (e[size_t(pos)].kind == 0 || e[size_t(pos)].kind == 1) ? e[size_t(pos)].slot : -1;
    }
    int numData() override { return int(entries().size()); }
    std::string symbol(int i) override { return "row" + std::to_string(i); }
    bool active(int i) override { return slotAt(i) >= 0; }
    // get_default_pos: the current story save's row, else the newest save's
    // (one save time here: the first used), else the first save row; then,
    // with no save, the first slot row [I: the reference highlights A)].
    int defaultPos() const {
        const auto e = entries();
        int firstSave = -1, firstSlot = -1;
        for (size_t i = 0; i < e.size(); ++i) {
            if (e[i].kind == 0) {
                if (e[i].slot == state().current) return int(i);
                if (firstSave < 0) firstSave = int(i);
            }
            if ((e[i].kind == 0 || e[i].kind == 1) && firstSlot < 0) firstSlot = int(i);
        }
        return firstSave >= 0 ? firstSave : firstSlot >= 0 ? firstSlot : 0;
    }
    void rows(std::vector<gfx::UiView::ListRow>& out, int sel, int& selRow) override {
        out.clear();
        const auto e = entries();
        for (const Entry& en : e) {
            gfx::UiView::ListRow r;
            if (en.kind == 0 || en.kind == 1) {
                r.texts["slot_number.lbl"] = ui_.localize("story_saveselect_slot" + std::to_string(en.slot + 1));
                if (en.kind == 0) r.texts["chapternum.lbl"] = ui_.localize("story_chapter") + " 1";
                else r.texts["empty.lbl"] = ui_.localize("story_saveselect_empty");
            } else if (en.kind == 2 || en.kind == 3 || en.kind == 4) {
                r.texts["information.lbl"] = ui_.localize(en.kind == 2 ? "story_saveselect_notsignedin" : en.kind == 3 ? "story_saveselect_notconnected" : "story_saveselect_guest");
                r.disabled = true;
            } else {
                r.disabled = true;
            }
            out.push_back(std::move(r));
        }
        selRow = std::clamp(sel < 0 || slotAt(sel) < 0 ? defaultPos() : sel, 0, std::max(0, int(e.size()) - 1));
    }
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        const int pos = args.empty() ? 0 : in.evalValue(args.back()).integerValue();
        const int slot = slotAt(pos);
        if (msg == "num_data") return r = Value::integer(numData()), true;
        if (msg == "get_default_pos") return r = Value::integer(legacy() ? 0 : defaultPos()), true;
        if (msg == "is_pos_save") return r = Value::integer(slot >= 0 && state().slots[slot].used ? 1 : 0), true;
        if (msg == "is_pos_create_save") return r = Value::integer(slot >= 0 && !state().slots[slot].used ? 1 : 0), true;
        if (msg == "is_band_local" || msg == "are_all_connected_users_signed_in" || msg == "does_user_own_slot" || msg == "does_user_own_save")
            return r = Value::integer(1), true;
        if (msg == "is_pos_join_online") return true;
        if (msg == "get_pos_user") return r = in.send("game", "get_player_config", {Value::integer(0)}, false), true;
        if (msg == "get_pos_slot") return r = Value::integer(std::max(slot, 0)), true;
        if (msg == "get_progress") return r = Value::integer(std::max(slot, 0)), true;
        return false;
    }

private:
    UiManager& ui_;
};

// SELECT A STORY's player rows: player 1 (the local profile), 2-4 not connected.
class StoryPlayersProvider : public ListProvider {
public:
    explicit StoryPlayersProvider(UiManager& ui) : ListProvider("story_player_entry_provider", "StoryPlayersProvider"), ui_(ui) {}
    int numData() override { return 4; }
    std::string symbol(int i) override { return "player" + std::to_string(i); }
    bool active(int i) override { return i == 0; }
    void rows(std::vector<gfx::UiView::ListRow>& out, int, int& selRow) override {
        out.clear();
        for (int i = 0; i < 4; ++i) {
            gfx::UiView::ListRow r;
            std::string n;
            if (ScriptObject* cfg = ui_.interp().send("game", "get_player_config", {Value::integer(i)}, false).object)
                n = ui_.interp().send(cfg, "get", {Value::symbol("player_name")}, false).str();
            if (n.empty() || n == "0") n = "Player " + std::to_string(i + 1);
            r.texts["gamertag.lbl"] = n;
            // C12 (r7 5.1): padnum (the pad number + 1: icons_story's ring
            // glyph) and the gamertag; "not connected" is the band list's
            // information row. GD09_STORYROWS_LEGACY=1: C10's description.
            if (StoryBandProvider::legacy()) {
                if (i > 0) r.texts["description.lbl"] = ui_.localize("story_saveselect_notconnected"), r.disabled = true;
            } else {
                r.texts["padnum.lbl"] = std::to_string(i + 1);
                if (i > 0) r.disabled = true;
            }
            out.push_back(std::move(r));
        }
        selRow = 0;
    }
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>&, Value& r) override {
        r = Value::integer(0);
        if (msg == "num_data") return r = Value::integer(numData()), true;
        return false;
    }

private:
    UiManager& ui_;
};

// {story performer}: the story's StoryPerformer.
class StoryPerformerObj : public ScriptObject {
public:
    explicit StoryPerformerObj(UiManager& ui) : ScriptObject("story_performer", "StoryPerformer"), ui_(ui) {}
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        StoryState& s = state();
        if (msg == "in_chapter_challenge") return r = Value::integer(s.challenge ? 1 : 0), true;
        if (msg == "chapter" || msg == "get_chapter") return r = Value::integer(s.chapter), true;
        // The hub and the song list's bookkeeping, nothing to answer [I].
        for (const char* q : {"add_sink", "remove_sink", "check_for_fabfour", "clear_song_set", "select_most_recent_chapter", "select_venue"})
            if (msg == q) return true;
        // The rewards page (story_chapter_setcomplete_panel enter): the set's
        // stars and score, one song a set here: the song's own (the results'
        // {beatmatch main_performer} num_stars / score) of 5 [I].
        auto mainPerf = [&](const char* what) {
            Value mp = in.send("beatmatch", "main_performer", {}, false);
            return mp.object ? in.send(mp.object, what, {}, false) : Value::integer(0);
        };
        if (msg == "chapter_songset_stars") return r = mainPerf("num_stars"), true;
        if (msg == "chapter_songset_total_stars") return r = Value::integer(5), true;
        if (msg == "chapter_songset_score") return r = mainPerf("score"), true;
        // {apply_story_set_complete_title heading.lbl}: the song's name (xref 45).
        if (msg == "apply_story_set_complete_title" && !args.empty()) {
            std::string name = s.song;
            for (const SongInfo& si : ui_.host().songs())
                if (si.id == s.song) name = si.name;
            auto* pp = dynamic_cast<PanelObj*>(in.findObject("story_chapter_setcomplete_panel"));
            ScriptObject* lbl = args[0].object ? args[0].object : pp && args[0].isText() ? pp->component(args[0].s) : nullptr;
            if (lbl) in.send(lbl, "set_localized_text", {Value::string(name)}, false);
            // The last of the panel's enter: the rest of its page now.
            if (pp) {
                std::vector<Value> none;
                Value ignored;
                beatlesPanelNative(*pp, in, "c10_enter", none, ignored);
            }
            return true;
        }
        return false;
    }

private:
    UiManager& ui_;
};

// {story progress}: the save in play (StoryProgress) [I].
class StoryProgressObj : public ScriptObject {
public:
    explicit StoryProgressObj(UiManager& ui) : ScriptObject("story_progress", "StoryProgress"), ui_(ui) {}
    UiManager& ui_;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>&, Value& r) override {
        r = Value::integer(0);
        // The chapter panels' enter asks this first: their chapter / songs set up then.
        if (msg == "clear_last_set_state")
            for (const char* pn : {"story_chapter_panel", "story_chapter_songselect_panel"})
                if (auto* pp = dynamic_cast<PanelObj*>(in.findObject(pn)); pp && pp->view) {
                    std::vector<Value> none;
                    Value rr;
                    beatlesPanelNative(*pp, in, "c10_setup", none, rr);
                }
        for (const char* q : {"clear_last_set_state", "has_memorabilia", "has_prizes", "is_finale_complete", "add_sink", "remove_sink"})
            if (msg == q) return true;
        return false;
    }
};

// {story chapter}: the chapter chosen (chapter_name: its locale token, "chapter1") [C data: config/story.dta].
class StoryChapterObj : public ScriptObject {
public:
    explicit StoryChapterObj(UiManager& ui) : ScriptObject("story_chapter", "StoryChapter"), ui_(ui) {}
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>&, Value& r) override {
        r = Value::integer(0);
        const std::vector<Chapter> chs = readChapters(ui_);
        const int c = std::clamp(state().chapter, 0, std::max(0, int(chs.size()) - 1));
        if (msg == "chapter_name" || msg == "name") return r = Value::symbol(chs.empty() ? std::string() : chs[size_t(c)].name), true;
        if (msg == "num_songs") return r = Value::integer(chs.empty() ? 0 : int(chs[size_t(c)].songs.size())), true;
        if (msg == "index") return r = Value::integer(c), true;
        return false;
    }

private:
    UiManager& ui_;
};

// The chapter's songs (songs.lst, resource list_chapter_song: song.lbl, new.lbl, memo.lbl).
class StorySongsProvider : public ListProvider {
public:
    explicit StorySongsProvider(UiManager& ui) : ListProvider("story_songs_provider", "StorySongsProvider"), ui_(ui) {}
    std::vector<std::string> songs() {
        const std::vector<Chapter> chs = readChapters(ui_);
        const int c = state().chapter;
        return c >= 0 && c < int(chs.size()) ? chs[size_t(c)].songs : std::vector<std::string>{};
    }
    int numData() override { return int(songs().size()); }
    std::string symbol(int i) override {
        const std::vector<std::string> v = songs();
        return i >= 0 && i < int(v.size()) ? v[size_t(i)] : std::string();
    }
    void rows(std::vector<gfx::UiView::ListRow>& out, int sel, int& selRow) override {
        out.clear();
        for (const std::string& id : songs()) {
            gfx::UiView::ListRow r;
            std::string n = id;
            for (const SongInfo& si : ui_.host().songs())
                if (si.id == id) n = si.name;
            r.texts["song.lbl"] = n;
            out.push_back(std::move(r));
        }
        selRow = std::clamp(sel, 0, std::max(0, int(out.size()) - 1));
        // C12 (r7 3.5): the provider's per-row hook sends set_song <row
        // song> to the details' band / bass / drums / guitar /
        // vocals_difficulty.idd. GD09_IDD_LEGACY=1: not sent.
        static const bool iddLegacy = SDL_getenv("GD09_IDD_LEGACY") != nullptr;
        const std::vector<std::string> v = songs();
        if (!iddLegacy && !v.empty()) {
            const std::string song = v[size_t(selRow)];
            if (song != lastIddSong_)
                if (PanelObj* p = ui_.panel("story_chapter_songselect_panel")) {
                    lastIddSong_ = song;
                    for (const char* n : {"band_difficulty.idd", "bass_difficulty.idd", "drums_difficulty.idd", "guitar_difficulty.idd", "vocals_difficulty.idd"})
                        if (ComponentObj* c = p->component(n); c && c->object) ui_.interp().send(c, "set_song", {Value::symbol(song)}, false);
                }
        }
    }
    std::string lastIddSong_;
    bool handleNative(Interp&, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        if (msg == "num_data") return r = Value::integer(numData()), true;
        if (msg == "data_symbol") return r = Value::symbol(symbol(iarg(args, 0))), true;
        return false;
    }

private:
    UiManager& ui_;
};

class StoryObj : public ScriptObject {
public:
    StoryObj(UiManager& ui, StoryPerformerObj* perf, StoryProgressObj* prog, StoryChapterObj* ch)
        : ScriptObject("story", "Story"), ui_(ui), perf_(perf), prog_(prog), ch_(ch) {}
    std::map<std::string, Value> props;
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override {
        r = Value::integer(0);
        StoryState& s = state();
        if (msg == "create_new_progress") {
            const int slot = std::clamp(args.size() > 1 ? in.evalValue(args[1]).integerValue() : 0, 0, 2);
            s.slots[slot] = Progress{};
            s.slots[slot].used = true, s.slots[slot].slot = slot;
            if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: story create_new_progress slot %d", slot);
            return r = Value::integer(slot), true;
        }
        if (msg == "set_progress") return s.current = std::clamp(iarg(args, 0), 0, 2), true;
        if (msg == "progress") return r = Value::obj(prog_), true;
        if (msg == "chapter") return r = Value::obj(ch_), true;
        if (msg == "has_performer") return r = Value::integer(s.current >= 0 ? 1 : 0), true;
        if (msg == "performer") return r = Value::obj(perf_), true;
        if (msg == "clear_performer") return s.current = -1, s.challenge = false, true;
        if (msg == "num_chapters") return r = Value::integer(int(readChapters(ui_).size())), true;
        if (msg == "get" && !args.empty()) {
            auto it = props.find(args[0].str());
            return r = it != props.end() ? it->second : Value::integer(0), true;
        }
        if (msg == "set" && args.size() >= 2) return props[args[0].str()] = in.evalValue(args[1]), true;
        if (msg == "add_sink" || msg == "remove_sink") return true;
        // The questions the hub and the chapter flow ask with nothing to report yet.
        for (const char* q : {"should_return_to_challenges", "should_skip_to_song_select", "should_play_credits", "has_hints_to_show",
                              "story_haspostsong_screen", "is_story_complete", "mark_hint_seen", "set_remote_performer"})
            if (msg == q) return true;
        if (msg == "should_play_chapter_video") return r = Value::integer(0), true;
        return false;
    }

private:
    UiManager& ui_;
    StoryPerformerObj* perf_;
    StoryProgressObj* prog_;
    StoryChapterObj* ch_;
};

}  // namespace

void installBeatlesStory(UiManager& ui, Interp& in, std::vector<std::unique_ptr<ScriptObject>>& owned) {
    if (SDL_getenv("GD09_STORY_LEGACY") || in.findObject("story")) return;
    auto band = std::make_unique<StoryBandProvider>(ui);
    auto players = std::make_unique<StoryPlayersProvider>(ui);
    auto perf = std::make_unique<StoryPerformerObj>(ui);
    auto prog = std::make_unique<StoryProgressObj>(ui);
    auto chap = std::make_unique<StoryChapterObj>(ui);
    auto songs = std::make_unique<StorySongsProvider>(ui);
    auto story = std::make_unique<StoryObj>(ui, perf.get(), prog.get(), chap.get());
    for (ScriptObject* o : {static_cast<ScriptObject*>(prog.get()), static_cast<ScriptObject*>(chap.get()), static_cast<ScriptObject*>(songs.get())})
        in.registerObject(o);
    owned.push_back(std::move(prog));
    owned.push_back(std::move(chap));
    owned.push_back(std::move(songs));
    ScriptObject* b = band.get();
    ScriptObject* p = players.get();
    for (ScriptObject* o : {static_cast<ScriptObject*>(band.get()), static_cast<ScriptObject*>(players.get()), static_cast<ScriptObject*>(perf.get()),
                            static_cast<ScriptObject*>(story.get())})
        in.registerObject(o);
    owned.push_back(std::move(band));
    owned.push_back(std::move(players));
    owned.push_back(std::move(perf));
    owned.push_back(std::move(story));
    in.addBuiltin("get_band_provider", [b](Interp&, const DataNode&) { return Value::obj(b); });
    in.addBuiltin("get_player_entry_provider", [p](Interp&, const DataNode&) { return Value::obj(p); });
}

// C10: the story panels' natives. StoryChapterListPanel (story_chapterlist.milo:
// the nine chapters' scenes story_chapter_01..09, each chapter's labels in
// hide_<n>.grp): the chosen chapter's scene and labels only, its songs /
// photos counts (story_chapter_songprogress, story_chapter_memorabiliaprogress
// formats); show_info / hide_info its labels. StoryChapterSongSelectPanel:
// songs.lst lists the chapter's songs; picking one sets it as the song and
// calls the panel's song_selected [C data: the names; I: the behaviour].
bool beatlesPanelNative(PanelObj& p, Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) {
    static const bool legacy = SDL_getenv("GD09_STORY_LEGACY") != nullptr;
    (void)args;
    if (legacy) return false;
    const std::string& cls = p.className();
    if (cls == "StoryChapterListPanel") {
        if (msg != "show_info" && msg != "hide_info" && msg != "c10_setup") return false;
        r = Value::integer(0);
        if (!p.view) return true;
        const int cur = state().chapter + 1;
        for (int i = 1; i <= 9; ++i) {
            char dir[32], grp[32];
            std::snprintf(dir, sizeof dir, "story_chapter_%02d", i);
            std::snprintf(grp, sizeof grp, "hide_%d.grp", i);
            p.view->setShowing(dir, i == cur);
            p.view->setShowing(grp, i == cur && msg != "hide_info");
        }
        // chaptercontrol.anim moves animate.grp (the nine scenes in a row)
        // to a chapter: its keys evenly spread, chapter n at (n-1)/8 of the
        // way [I: spacing; C data: the anim animates animate.grp's position].
        if (const float end = p.view->endFrame("chaptercontrol.anim"); end > 0) {
            static const char* f = SDL_getenv("GD09_C10_CHAPFRAME");
            p.view->setFrame("chaptercontrol.anim", f ? float(SDL_atof(f)) : end * float(cur - 1) / 8.0f);
            if (SDL_getenv("GD09_UILOG")) SDL_Log("story: chaptercontrol.anim end %.1f", double(end));
        }
        const std::vector<Chapter> chs = readChapters(p.ui);
        const int nsongs = cur - 1 < int(chs.size()) ? int(chs[size_t(cur - 1)].songs.size()) : 0;
        const auto fmt2 = [&](const std::string& tok, int a, int b) {
            std::string f = p.ui.localize(tok);
            for (const int n : {a, b})
                if (const size_t k = f.find('%'); k != std::string::npos && k + 1 < f.size()) f.replace(k, 2, std::to_string(n));
            return f;
        };
        if (ComponentObj* c = p.component("song_progress_" + std::to_string(cur) + ".lbl")) in.send(c, "set_text", {Value::string(fmt2("story_chapter_songprogress", 0, nsongs))}, false);
        if (ComponentObj* c = p.component("photo_progress_" + std::to_string(cur) + ".lbl")) in.send(c, "set_text", {Value::string(fmt2("story_chapter_memorabiliaprogress", 0, 9))}, false);
        return true;
    }
    if (cls == "StoryChapterSetCompletePanel") {
        // The rewards page: its reveal (enable_fast_forward) not animated,
        // all at once and ready to go on [I]; the labels the native fills:
        // gamertag.lbl (story_setcomplete_gamertag), the chapter's name and
        // songs, the photos collected (none yet) [C data: the tokens].
        if (msg == "is_ready_to_continue") return r = Value::integer(1), true;
        if (msg == "enable_fast_forward") return r = Value::integer(0), true;
        if (msg != "c10_enter") return false;
        if (!p.view) return true;
        const auto fmt = [&](const std::string& tok, const std::vector<std::string>& vals) {
            std::string f = p.ui.localize(tok);
            for (const std::string& v : vals)
                if (const size_t k = f.find('%'); k != std::string::npos && k + 1 < f.size()) f.replace(k, 2, v);
            return f;
        };
        const std::vector<Chapter> chs = readChapters(p.ui);
        const int c = state().chapter;
        const int nsongs = c >= 0 && c < int(chs.size()) ? int(chs[size_t(c)].songs.size()) : 0;
        std::string user = "Player 1";
        if (ScriptObject* u = in.findObject("user_mgr"))
            if (Value v = in.send(u, "get_name", {Value::integer(0)}, false); v.isText() && !v.s.empty()) user = v.s;
        auto setText = [&](const char* lbl, const std::string& t) {
            if (ComponentObj* o = p.component(lbl)) in.send(o, "set_localized_text", {Value::string(t)}, false);
        };
        setText("gamertag.lbl", fmt("story_setcomplete_gamertag", {user}));
        setText("song_progress.lbl", fmt("story_chapter_songprogress", {"1", std::to_string(nsongs)}));
        setText("photo_progress.lbl", fmt("story_setcomplete_photoprogress", {"0"}));
        if (c >= 0 && c < int(chs.size())) setText("chapter_heading.lbl", p.ui.localize(chs[size_t(c)].name));
        for (const char* g : {"song_stuff.grp", "chapter_stuff.grp", "prize_stuff.grp", "prize_stuff_labels.grp", "bottom_bands.grp"}) p.view->setShowing(g, true);
        // The page's reveals (chapter_stuff_reveal / prize_stuff_reveal /
        // show_stars .anim) at their ends [C data: the anim names; I: all shown].
        for (const char* a : {"chapter_stuff_reveal.anim", "prize_stuff_reveal.anim", "show_stars.anim"})
            if (const float end = p.view->endFrame(a); end > 0) p.view->setFrame(a, end);
        // No chapter challenge unlocked by one song; the next prize's count
        // (story_prize_photosneeded: 8 more for the first, xref 45), the
        // later slots empty; the chapter card's COMPLETE CHAPTER [I].
        p.view->setShowing("chapter_challenge.lbl", false);
        p.view->setShowing("complete_chapter.lbl", true);
        setText("prize_1.lbl", fmt("story_prize_photosneeded", {"8"}));
        for (int i = 2; i <= 6; ++i) p.view->setShowing("prize_" + std::to_string(i) + ".lbl", false);
        return r = Value::integer(0), true;
    }
    if (cls == "StoryChapterSongSelectPanel") {
        ScriptObject* prov = in.findObject("story_songs_provider");
        auto* list = p.component("songs.lst");
        if (msg == "c10_setup" || (list && !list->provider && msg == "is_up")) {
            if (list && prov) in.send(list, "set_provider", {Value::obj(prov)}, false);
        }
        // The chosen song's title (song_label.lbl: "%s" in the milo, the
        // song's name in xref 41); the photo icon (chapter_photo.lbl) only
        // with photos to view (none yet) [C data: the labels; I: when].
        if (msg == "c10_setup" || msg == "is_up") {
            const int i = list ? in.send(list, "selected_pos", {}, false).integerValue() : 0;
            const std::string id = prov ? static_cast<ListProvider*>(prov)->symbol(i) : std::string();
            std::string name = id;
            for (const SongInfo& si : p.ui.host().songs())
                if (si.id == id) name = si.name;
            if (ComponentObj* c = p.component("song_label.lbl"); c && !id.empty()) in.send(c, "set_localized_text", {Value::string(name)}, false);
            if (p.view) p.view->setShowing("chapter_photo.lbl", false);
            if (msg == "c10_setup") return r = Value::integer(0), true;
        }
        if (msg == "selected_song") {
            const int i = list ? in.send(list, "selected_pos", {}, false).integerValue() : 0;
            return r = Value::symbol(prov ? static_cast<ListProvider*>(prov)->symbol(i) : std::string()), true;
        }
        if (msg == "c10_select") {
            const int i = list ? in.send(list, "selected_pos", {}, false).integerValue() : 0;
            const std::string song = prov ? static_cast<ListProvider*>(prov)->symbol(i) : std::string();
            if (song.empty()) return false;
            in.send("meta_performer", "reset_songs", {}, false);
            in.send("meta_performer", "set_song", {Value::symbol(song)}, false);
            state().song = song;
            if (SDL_getenv("GD09_UILOG")) SDL_Log("ui: story song %s", song.c_str());
            p.ui.callScript(&p, "song_selected", {});
            return r = Value::integer(1), true;
        }
        for (const char* q : {"can_view_photos", "clear_song", "set_current_song"})
            if (msg == q) return r = Value::integer(0), true;
        if (msg == "is_up") return r = Value::integer(p.up ? 1 : 0), true;
        return false;
    }
    return false;
}

}  // namespace ui
