// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "ui/song_hooks.h"

#include <SDL3/SDL_log.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <exception>

#include "audio/mixer.h"
#include "audio/sound_buss.h"
#include "data/disc.h"
#include "data/pak.h"
#include "data/qb.h"
#include "data/qbkey.h"
#include "game/match.h"
#include "render/band.h"
#include "render/canvas.h"
#include "render/texture_cache.h"
#include "render/highway2d.h"
#include "render/venue_stage.h"
#include "script/vm.h"
#include "ui/front_end.h"
#include "ui/natives_sound.h"
#include "ui/song_screen.h"

namespace {
using qs::ScriptRun;
using qs::Vm;
uint32_t K(const char* s) { return qbkey::key(s); }
uint32_t K(const std::string& s) { return qbkey::key(s); }

// whammy_wibble_speed (2) [C data]: the entries each SetNewWhammyValue adds.
int wibbleSpeed(Vm& v) {
    const qb::Value* w = v.global(K("whammy_wibble_speed"));
    return w && (w->type == qb::Type::Int || w->type == qb::Type::Float) ? int(w->number()) : 2;
}

const char* const kColors[5] = {"green", "red", "yellow", "blue", "orange"};
const char* const kFx[5] = {"g", "r", "y", "b", "o"};

qb::Value pairOf(float x, float y) {
    qb::Value v;
    v.type = qb::Type::Pair;
    v.f[0] = x, v.f[1] = y;
    return v;
}
qb::Value keyArray(std::initializer_list<const char*> keys) {
    qb::Value v;
    v.type = qb::Type::Array;
    v.arr = std::make_shared<qb::Array>();
    v.arr->type = qb::Type::Key;
    for (const char* k : keys) v.arr->values.push_back(Vm::makeKey(K(k)));
    return v;
}
uint32_t keyOf(const qb::Value* v) {
    if (!v) return 0;
    if (v->type == qb::Type::String || v->type == qb::Type::WString) return qbkey::key(v->str);
    return v->key;
}
qb::Struct* locals(ScriptRun& run) {
    if (run.frames.empty()) return nullptr;
    if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
    return run.frames.back().locals.get();
}
// GH3's fret pattern: green 0x10000, red 0x1000 .. orange 0x1 [C GetHeldPattern].
int32_t patternOf(uint8_t frets) {
    int32_t p = 0;
    for (int l = 0; l < 5; ++l)
        if (frets & (1u << l)) p |= 0x10000 >> (4 * l);
    return p;
}
// GD07_HOOKLOG=1: every event and spawn with its song time (development aid).
bool hookLog() {
    static const bool on = [] {
        const char* v = SDL_getenv("GD07_HOOKLOG");
        return v && *v && *v != '0';
    }();
    return on;
}
const char* statusName(int p) { return p ? "player2_status" : "player1_status"; }
const char* textOf(int p) { return p ? "p2" : "p1"; }
}  // namespace

SongHooks::SongHooks(FrontEnd& fe, Mixer& mixer, const Disc& disc, TextureCache& textures)
    : fe_(fe), mixer_(mixer), disc_(disc), tex_(textures) {
    fx_.setParentPos([this](uint32_t id, float& x, float& y) { return elementPos(id, x, y); });
    addNatives();
    hud_.addNatives(fe_.vm(), fe_.ui());
    setSoundEventListener([this](uint32_t ev) {
        if (active_) ++k_.sounds[qbkey::name(ev)];
    });
}

SongHooks::~SongHooks() { setSoundEventListener(nullptr); }

bool SongHooks::elementPos(uint32_t id, float& x, float& y) const {
    // An element's screen position: its pos summed up the tree (the song's
    // containers are unscaled) [I].
    const ui::Element* e = fe_.ui().find(id);
    if (!e) return false;
    x = 0, y = 0;
    for (; e; e = e->parent) x += e->x, y += e->y;
    return true;
}

void SongHooks::createProxy(uint32_t id, uint32_t parent) {
    // CreateScreenElement {Type = containerelement id parent pos (0,0) just [left top] z_priority 0}
    // [C script setup_highway: gem_container<p>].
    if (fe_.ui().find(id)) return;
    qb::Struct p;
    Vm::set(p, K("Type"), Vm::makeKey(K("containerelement")));
    Vm::set(p, K("id"), Vm::makeKey(id));
    Vm::set(p, K("parent"), Vm::makeKey(parent));
    Vm::set(p, K("pos"), pairOf(0, 0));
    Vm::set(p, K("just"), keyArray({"left", "top"}));
    Vm::set(p, K("z_priority"), Vm::makeFloat(0));
    fe_.vm().run(K("CreateScreenElement"), p);
    proxies_.push_back(id);
}

void SongHooks::destroyProxies() {
    for (auto it = proxies_.rbegin(); it != proxies_.rend(); ++it)
        if (fe_.ui().find(*it)) {
            qb::Struct p;
            Vm::set(p, K("id"), Vm::makeKey(*it));
            fe_.vm().run(K("DestroyScreenElement"), p);
        }
    proxies_.clear();
}

qb::Struct SongHooks::playerParams(int p) const {
    qb::Struct s;
    Vm::set(s, K("player_status"), Vm::makeKey(K(statusName(p))));
    Vm::set(s, K("player"), Vm::makeInt(p + 1));
    Vm::set(s, K("player_text"), Vm::makeString(textOf(p)));
    return s;
}

uint32_t SongHooks::spawnTracked(uint32_t script, const qb::Struct& params, const char* name, std::map<std::string, uint64_t>& counter) {
    const uint32_t id = fe_.vm().spawn(script, params);
    if (!id) return 0;
    for (auto& r : fe_.vm().runs())
        if (r->id == id) r->type = K("song_event_scripts");
    runs_.insert(id);
    ++counter[name ? std::string(name) : qbkey::name(script)];
    if (hookLog()) SDL_Log("hooks: %.0f ms spawn %s", nowMs_, qbkey::name(script).c_str());
    return id;
}

void SongHooks::broadcast(const char* event, int player, qb::Struct data) {
    // The C's LaunchEvent (0x821578E8, broadcast from system) of
    // <event><player_text> with its parameter struct: create_guitar_events'
    // handlers (event_spawner {event_spawned = i}) take it at once, as GH3's
    // call_script responses do [C 0x82266088; script create_guitar_events].
    const uint32_t key = K(std::string(event) + textOf(player));
    ++k_.events[event];
    if (hookLog()) SDL_Log("hooks: %.0f ms event %s%s", nowMs_, event, textOf(player));
    for (const FlowState::Handler& h : fe_.flow.handlers) {
        if (h.event != key) continue;
        qb::Struct params = h.params;
        for (const qb::Item& it : data.items) Vm::set(params, it.name, it.value);
        const uint32_t before = fe_.vm().runs().empty() ? 0 : fe_.vm().runs().back()->id;
        fe_.vm().run(h.script, params);
        // event_spawner spawned the hook (id = song_event_scripts): the song's.
        for (auto& r : fe_.vm().runs())
            if (r->id > before) runs_.insert(r->id);
    }
}

void SongHooks::explodeGem(int p, float x, float y) {
    // explode_gem<p> {x y}: guitar_events' GuitarEvent_ExplodeGem makes the
    // grey smoke (Mat_Particle_Smoke01) and the orange sparks at (x, y) in
    // gem_container<p> and removes them 3 frames later [C data guitar_events,
    // script GuitarEvent_ExplodeGem] (#272).
    if (gemmat::hwfxLegacy()) return;
    qb::Struct d;
    Vm::set(d, K("x"), Vm::makeFloat(x));
    Vm::set(d, K("y"), Vm::makeFloat(y));
    Vm::set(d, K("player"), Vm::makeInt(p + 1));
    Vm::set(d, K("player_text"), Vm::makeString(textOf(p)));
    Vm::set(d, K("player_status"), Vm::makeKey(K(statusName(p))));
    broadcast("explode_gem", p, d);
    SDL_Log("hooks: explode_gem p%d at (%.0f, %.0f), %.0f ms", p + 1, x, y, nowMs_);
}

void SongHooks::openHit(int p, int entry) {
    if (gemmat::hwfxLegacy()) return;
    qb::Struct h;
    Vm::set(h, K("open_note"), Vm::makeInt(1));
    Vm::set(h, K("entry"), Vm::makeInt(entry));
    Vm::set(h, K("player"), Vm::makeInt(p + 1));
    Vm::set(h, K("player_text"), Vm::makeString(textOf(p)));
    Vm::set(h, K("player_status"), Vm::makeKey(K(statusName(p))));
    broadcast("hit_note", p, h);
}

void SongHooks::buildInputArray(SongScreen& s, int p) {
    // input_array<p>: per note [time, len green .. orange, hopo, next_time]
    // (the next chart note's time, 7,200,000 after the last) [C 0x821044C8 -> 0x82101770].
    const NoteTrack& t = s.match().track(p);
    PerPlayer& pl = pp_[size_t(p)];
    if (t.notes.size() == pl.arraySize) return;
    const uint32_t name = K(std::string("input_array") + textOf(p));
    qb::Value v;
    if (const qb::Value* cur = fe_.vm().global(name); cur && cur->type == qb::Type::Array && cur->arr && pl.arraySize) v = *cur;
    else v.type = qb::Type::Array, v.arr = std::make_shared<qb::Array>(), v.arr->type = qb::Type::Array;
    auto arr = std::make_shared<qb::Array>(*v.arr);
    arr->values.resize(std::min(arr->values.size(), pl.arraySize));
    for (size_t i = arr->values.size(); i < t.notes.size(); ++i) {
        const TrackNote& n = t.notes[i];
        qb::Value e;
        e.type = qb::Type::Array;
        e.arr = std::make_shared<qb::Array>();
        e.arr->type = qb::Type::Int;
        e.arr->values.push_back(Vm::makeInt(n.time));
        for (int l = 0; l < 5; ++l) e.arr->values.push_back(Vm::makeInt((n.frets & (1u << l)) ? std::max(1, n.length) : 0));
        e.arr->values.push_back(Vm::makeInt(n.hopo ? 1 : 0));
        e.arr->values.push_back(Vm::makeInt(i + 1 < t.notes.size() ? t.notes[i + 1].time : 7200000));
        arr->values.push_back(std::move(e));
    }
    // The previous last note's next_time now points at its successor.
    if (pl.arraySize && pl.arraySize < arr->values.size() && arr->values[pl.arraySize - 1].arr) {
        qb::Value fixed = arr->values[pl.arraySize - 1];
        fixed.arr = std::make_shared<qb::Array>(*fixed.arr);
        if (fixed.arr->values.size() > 7) fixed.arr->values[7] = Vm::makeInt(t.notes[pl.arraySize].time);
        arr->values[pl.arraySize - 1] = fixed;
    }
    v.arr = arr;
    fe_.vm().setGlobal(name, v);
    pl.arraySize = t.notes.size();
}

void SongHooks::syncStatus(SongScreen& s, int p) {
    // playerN_status as the C keeps it during the song [C data guitar.qb;
    // UpdateScoreFastPerFrame, 0x8210BB40, 0x8210C5B8, 0x8210FD18].
    const uint32_t name = K(statusName(p));
    const qb::Value* cur = fe_.vm().global(name);
    if (!cur || !cur->st) return;
    const PlayerStats& st = s.match().player(p).stats();
    const NoteTrack& t = s.match().track(p);
    qb::Value v = *cur;
    v.st = std::make_shared<qb::Struct>(*cur->st);
    Vm::set(*v.st, K("score"), Vm::makeFloat(float(st.score)));
    Vm::set(*v.st, K("current_run"), Vm::makeInt(st.currentRun));
    Vm::set(*v.st, K("best_run"), Vm::makeInt(st.bestRun));
    Vm::set(*v.st, K("notes_hit"), Vm::makeInt(st.notesHit));
    Vm::set(*v.st, K("total_notes"), Vm::makeInt(st.totalNotes));
    // The results' "highest multiplier" and notes-hit percentage read these
    // (ui_song_breakdown_get_basic_player_data; playerinfo.qb defaults 1 / 0:
    // the results said 1x and N/A) [C scripts; I: the C's counting].
    const qb::Value* hm = cur->st->find(K("highest_multiplier"));
    const int prevHigh = st.score > 0 && hm ? int(hm->number()) : 1;
    Vm::set(*v.st, K("highest_multiplier"), Vm::makeInt(std::max(prevHigh, st.multiplier())));
    Vm::set(*v.st, K("max_notes"), Vm::makeInt(int(t.notes.size())));
    Vm::set(*v.st, K("current_health"), Vm::makeFloat(st.health));
    Vm::set(*v.st, K("star_power_amount"), Vm::makeFloat(st.starPower));
    Vm::set(*v.st, K("star_power_used"), Vm::makeInt(st.starPowerActive ? 1 : 0));
    Vm::set(*v.st, K("sp_phrases_hit"), Vm::makeInt(st.phrasesCaptured));
    Vm::set(*v.st, K("playline_song_beat_time"), Vm::makeFloat(t.beatAt(float(nowMs_))));
    Vm::set(*v.st, K("playline_song_measure_time"), Vm::makeFloat(t.measureAt(float(nowMs_))));
    fe_.vm().setGlobal(name, v);
}

void SongHooks::loadSongScripts(SongScreen& s) {
    // load_songqpak: the song pak's QB files (its event arrays) into the
    // globals [C script start_gem_scroller].
    const std::string path = "DATA/COMPRESSED/SONGS/" + s.song().name + "_song.pak.xen";
    try {
        const auto pakShared = Pak::shared(disc_, path);
        const Pak& pak = *pakShared;
        for (const PakEntry& e : pak.entries())
            if (e.type == K(".qb")) {
                auto [d, n] = pak.data(e);
                fe_.vm().globals().add(qb::decode(d, n));
            }
    } catch (const std::exception& ex) {
        SDL_Log("song hooks: %s: %s", path.c_str(), ex.what());
    }
}

void SongHooks::begin(SongScreen& s) {
    song_ = &s;
    active_ = true, paused_ = false;
    k_ = Counters{};
    runs_.clear();
    fx_.clear();
    fx_.loadMaterials(fe_.vm().globals());
    pp_ = {};
    players_ = s.match().players();
    nowMs_ = s.startMs() - 3000;
    winMovie_ = false;
    transitionAt_ = -1e18, startRendered_ = false;
    // play_intro: current_intro = the transition's sequence props (fast:
    // fastintro_sequence_props) [C scripts play_intro, Common_*_Transition];
    // no play_intro (Immediate): no intro sounds.
    introSfx_ = {};
    if (s.introProps().empty()) introSfx_ = {true, true, true};
    else if (const qb::Value* fi = fe_.vm().global(K(s.introProps().c_str()))) fe_.vm().setGlobal(K("current_intro"), *fi);
    const Match& m0 = s.match();
    lastCards_ = {}, lastFired_ = {}, lastByAttack_ = {};
    lastBolt_ = {-1e9, -1e9}, fxEnds_.clear();
    Vm& vm = fe_.vm();
    loadSongScripts(s);
    for (int p = 0; p < players_; ++p) {
        buildInputArray(s, p);
        syncStatus(s, p);
        PerPlayer& pl = pp_[size_t(p)];
        pl.lastStar = s.match().player(p).stats().starPower;
        // The guitar starts muted until the first note (guitar_volume 0); the
        // lefty flip; check_time_early x the speed factor [C scripts
        // start_gem_scroller, gem_scroller].
        if (const qb::Value* cur = vm.global(K(statusName(p))); cur && cur->st) {
            qb::Value v = *cur;
            v.st = std::make_shared<qb::Struct>(*cur->st);
            Vm::set(*v.st, K("guitar_volume"), Vm::makeInt(0));
            const int lefty = fe_.songRequest.lefty[p] && !(m0.mode() == GameMode::Boss && p == 1) ? 1 : 0;
            Vm::set(*v.st, K("lefthanded_gems"), Vm::makeInt(lefty));
            Vm::set(*v.st, K("lefthanded_button_ups"), Vm::makeInt(lefty));
            const float speed = Vm::number(vm.global(K("current_speedfactor")), 1);
            Vm::set(*v.st, K("check_time_early"), Vm::makeFloat(Vm::number(vm.global(K("check_time_early")), 0.116f) * speed));
            Vm::set(*v.st, K("check_time_late"), Vm::makeFloat(Vm::number(vm.global(K("check_time_late")), 0.1f) * speed));
            vm.setGlobal(K(statusName(p)), v);
        }
        const NoteTrack& t = s.match().track(p);
        for (size_t i = 0; i < t.notes.size(); ++i)
            if (t.notes[i].time >= s.startMs()) {
                pl.firstNote = int(i);
                break;
            }
        // gem_container<p>: the native highway's container, for the scripts' elements under it.
        createProxy(K(std::string("gem_container") + textOf(p)), K("root_window"));
    }
    // generate_pos_table's SetButtonData: button_up_models.<color>.pos_2d =
    // (the lane's playline x, highway_playline), left_pos_2d the mirrored
    // lane's; button_models.<color>.angle = Atan2(highway_height, top x -
    // playline x), left_angle the mirrored lane's [C script; the native
    // highway's lanes, render/highway2d] -- the scripts' bolts and sparks sit there.
    {
        // GHWT: both are arrays, one struct per player (button_up_models[<player
        // - 1>].<color>.pos_2d in GuitarEvent_StarSequenceBonus): the struct
        // path left them unset and the Star Power award's bolts and particles
        // never drew [C data guitar_highway.qb, script] (#272).
        auto setColor = [&](const char* model, int idx, int l, const std::vector<std::pair<uint32_t, qb::Value>>& fields) {
            const qb::Value* cur = vm.global(K(model));
            if (!cur) return;
            auto apply = [&](qb::Struct& st) {
                qb::Value c;
                if (const qb::Value* old = st.find(K(kColors[l]))) c = *old;
                c.type = qb::Type::Struct;
                c.st = c.st ? std::make_shared<qb::Struct>(*c.st) : std::make_shared<qb::Struct>();
                for (const auto& [k, fv] : fields) Vm::set(*c.st, k, fv);
                Vm::set(st, K(kColors[l]), c);
            };
            qb::Value v = *cur;
            if (cur->st) {
                if (idx) return;
                v.st = std::make_shared<qb::Struct>(*cur->st);
                apply(*v.st);
            } else if (cur->type == qb::Type::Array && cur->arr && size_t(idx) < cur->arr->values.size() && !gemmat::hwfxLegacy()) {
                v.arr = std::make_shared<qb::Array>(*cur->arr);
                qb::Value& e = v.arr->values[size_t(idx)];
                if (!e.st) return;
                e.st = std::make_shared<qb::Struct>(*e.st);
                apply(*e.st);
            } else {
                return;
            }
            vm.setGlobal(K(model), v);
        };
        for (int p = 0; p < players_; ++p) {
            const Highway2D& hw = p ? s.highway2() : s.highway();
            for (int l = 0; l < 5; ++l) {
                float tx, ex, ty, pl, mtx, mex;
                hw.lane(l, tx, ex, ty, pl);
                hw.lane(4 - l, mtx, mex, ty, pl);
                const float angle = std::atan2(tx - ex, pl - ty) * 180.0f / 3.14159265f;
                const float mangle = std::atan2(mtx - mex, pl - ty) * 180.0f / 3.14159265f;
                setColor("button_up_models", p, l, {{K("pos_2d"), pairOf(ex, pl)}, {K("left_pos_2d"), pairOf(mex, pl)}});
                setColor("button_models", p, l, {{K("angle"), Vm::makeFloat(angle)}, {K("left_angle"), Vm::makeFloat(mangle)}});
            }
        }
    }
    // setup_highway: highway_pos_table[<player - 1>] = the layout's struct
    // (highway_guitar<n>: highway_top_width, widthoffsetfactor ..), read by
    // GuitarEvent_Kick_Drum_Hit_Note for the ring's width [C script] (#272).
    // (The data's table is eight {highway_top_width = 0} placeholders.)
    if (!gemmat::hwfxLegacy())
        if (const qb::Value* hs = vm.global(K("highway_guitar" + std::to_string(std::clamp(players_, 1, 3)))); hs && hs->st) {
            qb::Value a;
            if (const qb::Value* cur = vm.global(K("highway_pos_table")); cur && cur->type == qb::Type::Array && cur->arr) a = *cur;
            else a.type = qb::Type::Array;
            a.arr = a.arr ? std::make_shared<qb::Array>(*a.arr) : std::make_shared<qb::Array>();
            a.arr->type = qb::Type::Struct;
            for (int p = 0; p < std::max(players_, 1); ++p) {
                if (a.arr->values.size() <= size_t(p)) a.arr->values.resize(size_t(p) + 1);
                a.arr->values[size_t(p)] = *hs;
            }
            vm.setGlobal(K("highway_pos_table"), a);
        }
    vm.setGlobal(K("star_power_ready_on_p1"), Vm::makeInt(0));
    vm.setGlobal(K("star_power_ready_on_p2"), Vm::makeInt(0));
    vm.setGlobal(K("Star_power_verb_is_on"), Vm::makeInt(0));
    vm.setGlobal(K("highway_pulse"), Vm::makeInt(0));
    lastCrowd_ = s.match().player(0).stats().health;
    vm.setGlobal(K("current_crowd"), Vm::makeFloat(lastCrowd_));
    mixer_.guitarFx().reset();
    pushedBuss_.clear();
    // start_gem_scroller's own sound setup: the venue's crowd echo / reverb
    // and the guitar buss dry [C script start_gem_scroller].
    vm.run(K("GuitarEvent_EnterVenue"), qb::Struct{});
    // start_gem_scroller's crowd: crowd_in_Front_End_state = 0 (the one-shots
    // may play), then per player crowd_reset (with the HUD, not Lou's finish's
    // restart): the meters at 1, change_crowd_looping_sfx neutral (good for a
    // boss / an intro_zakk / ted / Metallifacts) -> the venue's crowd bed
    // (Skate8_SFX_Backgrounds_New_Area, a cross-fade from the menus' 10% bed)
    // and its one-shots every 4.5..8 s (One_Shot_SoundEvent, waittime 5).
    // Never run: the venue's crowd stayed the menus' quiet bed until the
    // meter first crossed a threshold, no one-shots before [C script
    // start_gem_scroller, crowd_reset, do_actual_changing_of_looping_sound].
    vm.setGlobal(K("crowd_in_Front_End_state"), Vm::makeInt(0));
    if (Vm::number(vm.global(K("tutorial_disable_hud")), 0) == 0 && Vm::number(vm.global(K("end_credits")), 0) == 0)
        for (int p = 1; p <= players_; ++p) {
            qb::Struct cp;
            Vm::set(cp, K("player"), Vm::makeInt(p));
            Vm::set(cp, K("player_status"), Vm::makeKey(K("player" + std::to_string(p) + "_status")));
            vm.spawn(K("crowd_reset"), cp);
        }
    vm.run(K("GH3_Set_Guitar_Verb_And_Echo_to_Dry"), qb::Struct{});
    // reset_score: current_section_array = <song>_markers, its entry 0 [C
    // script reset_score]; the entry then follows the song (frame()) [I: the
    // C core moves it on as the song passes each marker].
    markers_.clear();
    sectionEntry_ = -1;
    if (const qb::Value* mk = vm.global(K(s.song().name + "_markers")); mk && mk->arr)
        for (const qb::Value& m : mk->arr->values) markers_.push_back(m.st ? Vm::number(m.st->find(K("time")), 0) : 0.0);
    vm.setGlobal(K("current_section_array"), Vm::makeKey(K(s.song().name + "_markers")));
    vm.setGlobal(K("current_section_array_entry"), Vm::makeInt(0));
    // Training: practicemode_init (the band hidden, the section's name over
    // the song: practicemode_section) [C script start_gem_scroller].
    if (const qb::Value* gm = vm.global(K("game_mode")); gm && gm->key == K("training")) {
        sectionEntry_ = 0;
        frameSection(s.startMs());
        vm.spawn(K("practicemode_init"), qb::Struct{});
    }
    // The fretbar iterators start at the song's start.
    fretbar_ = preFretbar_ = 0;
    const NoteTrack& t0 = s.match().track(0);
    while (fretbar_ < t0.fretbars.size() && t0.fretbars[fretbar_] < s.startMs()) ++fretbar_;
    preFretbar_ = fretbar_;
    // The event arrays and note maps by their firing times [C scripts
    // gem_scroller (scripts_array), event_iterator, notemap_iterator].
    timed_.clear();
    timedAt_ = 0;
    const std::string song = s.song().name;
    const float gemOffset = float(s.song().gemOffset);
    const qb::Value* sa = vm.global(K("scripts_array"));
    // Already played by the native core: the band's performance clips
    // (render/band_anim reads <song>_performance) and the boss's Death
    // Drain (game/match) [C: the same scripts there].
    auto native = [](const std::string& arr, uint32_t scr) {
        if (scr == K("boss_battle_begin_deathlick")) return true;
        if (arr == "performance")
            return scr == K("Band_ChangeStance") || scr == K("Band_PlayAnim") || scr == K("Band_PlayFacialAnim") || scr == K("Band_PlayIdle");
        return false;
    };
    static const char* const kArrays[8] = {"scripts", "anim", "triggers", "cameras", "lightshow", "crowd", "drums", "performance"};
    if (sa && sa->arr)
        for (const qb::Value& e : sa->arr->values) {
            if (!e.st) continue;
            const qb::Value* nm = e.st->find(K("name"));
            if (!nm) continue;
            const std::string arr = nm->str;
            const char* arrName = "";
            for (const char* a : kArrays)
                if (arr == a) arrName = a;
            float lead = 0;
            if (const qb::Value* l = e.st->find(K("lead_ms"))) {
                if (l->type == qb::Type::KeyPtr || l->type == qb::Type::Key) lead = Vm::number(vm.global(l->key), 0);
                else lead = l->number();
            }
            const double offset = double(gemOffset + lead);
            // event_iterator: {time, scr, params} fires at time - offset.
            if (const qb::Value* a = vm.global(K(song + "_" + arr)); a && a->type == qb::Type::Array && a->arr)
                for (const qb::Value& ev : a->arr->values) {
                    if (!ev.st) continue;
                    const double t = Vm::number(ev.st->find(K("time")), 0) - offset;
                    const uint32_t scr = keyOf(ev.st->find(K("scr")));
                    if (!scr || t < s.startMs()) continue;
                    if (native(arr, scr)) {
                        ++k_.nativeSkipped;
                        continue;
                    }
                    Timed x;
                    x.time = t, x.script = scr, x.array = arrName;
                    Vm::set(x.params, K("time"), Vm::makeFloat(float(Vm::number(ev.st->find(K("time")), 0))));
                    if (const qb::Value* ps = ev.st->find(K("params")); ps && ps->st)
                        for (const qb::Item& it : ps->st->items) x.params.items.push_back(it);
                    timed_.push_back(std::move(x));
                }
            // notemap_iterator: <song>_<name>_notes [time, note, length(, velocity)]
            // through <Name>_AutoNoteMapping (crowd surges / applause, the drums' count-off).
            std::string mapName = arr;
            if (!mapName.empty()) mapName[0] = char(std::toupper(static_cast<unsigned char>(mapName[0])));
            const qb::Value* map = vm.global(K(mapName + "_AutoNoteMapping"));
            const qb::Value* notes = vm.global(K(song + "_" + arr + "_notes"));
            if (map && map->arr && notes && notes->arr)
                for (const qb::Value& n : notes->arr->values) {
                    if (!n.arr || n.arr->values.size() < 3) continue;
                    const double t = n.arr->values[0].number() - offset;
                    if (t < s.startMs()) continue;
                    const int note = int(n.arr->values[1].number());
                    for (const qb::Value& m : map->arr->values) {
                        if (!m.st || int(Vm::number(m.st->find(K("midinote")), -1)) != note) continue;
                        Timed x;
                        x.time = t, x.script = keyOf(m.st->find(K("scr"))), x.array = arrName;
                        if (const qb::Value* ps = m.st->find(K("params")); ps && ps->st) x.params = *ps->st;
                        Vm::set(x.params, K("length"), Vm::makeInt(int32_t(n.arr->values[2].number())));
                        Vm::set(x.params, K("velocity"), Vm::makeInt(n.arr->values.size() > 3 ? int32_t(n.arr->values[3].number()) : 100));
                        timed_.push_back(std::move(x));
                        break;
                    }
                }
        }
    std::stable_sort(timed_.begin(), timed_.end(), [](const Timed& a, const Timed& b) { return a.time < b.time; });
    beginHud(s);
    size_t handlers = 0;
    for (const FlowState::Handler& h : fe_.flow.handlers)
        if (h.script == K("event_spawner")) ++handlers;
    SDL_Log("song hooks: %llu event handlers, %llu timed scripts (%llu played natively)", (unsigned long long)handlers,
            (unsigned long long)timed_.size(),
            (unsigned long long)k_.nativeSkipped);
}

void SongHooks::eventArrays(SongScreen&, double now) {
    // TimeMarkerReached: GetSongTimeMs + time_offset >= the entry's time;
    // a script spawns with {time params} (id song_event_scripts), a C
    // function is called [C scripts event_iterator, notemap_iterator].
    while (timedAt_ < timed_.size() && timed_[timedAt_].time <= now) {
        Timed& x = timed_[timedAt_++];
        if (fe_.vm().code(x.script)) {
            spawnTracked(x.script, x.params, nullptr, k_.arrays);
        } else if (fe_.vm().hasNative(x.script)) {
            fe_.vm().run(x.script, x.params);
            ++k_.arrays[qbkey::name(x.script)];
        } else {
            fe_.vm().logOnce("song hooks: no script or C function " + qbkey::name(x.script) + " (" + x.array + ")");
        }
    }
}

void SongHooks::introAndEndMedia(SongScreen& s, double now) {
    Vm& vm = fe_.vm();
    // play_intro's scripts, each waiting for its current_intro time after
    // current_starttime (GetSongTimeMs, every game frame); the intro itself
    // (highway, buttons, HUD) is the native highway's and HUD's [C scripts
    // play_intro, intro_highway_move, intro_buttonup_ripple, intro_hud_move]:
    //  - intro_highway_move (not in performance mode offline) spawns
    //    Song_Intro_Highway_Up_SFX_Waiting (highway_move_time - 1.5 s, then
    //    SoundEvent Song_Intro_Highway_Up);
    //  - intro_buttonup_ripple, per player: SoundEvent Notes_Ripple_Up_SFX
    //    (unless button_ripple_per_button_time = 0);
    //  - intro_hud_move (tutorial_disable_hud = 0) spawns
    //    Song_Intro_Kick_SFX_Waiting (hud_move_time, then Song_Intro_Kick_SFX).
    // None with the boss helper screen up or in the attract mode (play_intro returns) [C].
    // Every transition a song starts with (Common_Immediate / FastIntro /
    // Intro / Encore / Boss / Practice / RestartEncore / RestartBoss) runs
    // Transition_StartRendering 100 ms in: StartRendering, enable_pause,
    // is_changing_levels = 0 [C data Common_*_Transition, script
    // Transition_StartRendering]. The port plays the transitions natively, so
    // it runs here: without it is_changing_levels stayed 1 from the song's
    // create_loading_screen (destroy_loading_screen leaves it while
    // playing_song = 1), so the next create_loading_screen returned at once
    // (no loading_flying movie, no LOADING, no tip: every song after the
    // first) and handle_start_pressed refused the pause menu.
    if (transitionAt_ < -1e17) transitionAt_ = now;
    if (!startRendered_ && now >= transitionAt_ + 100) {
        startRendered_ = true;
        vm.spawn(K("Transition_StartRendering"), qb::Struct{});
    }
    const qb::Value* ci = vm.global(K("current_intro"));
    const bool noIntro = Vm::number(vm.global(K("show_boss_helper_screen")), 0) == 1 || Vm::number(vm.global(K("is_attract_mode")), 0) == 1;
    if (ci && ci->st && !noIntro) {
        auto at = [&](const char* field) { return s.startMs() + Vm::number(vm.globals().field(*ci->st, K(field)), 0); };
        if (!introSfx_[0] && now > at("highway_start_time")) {
            introSfx_[0] = true;
            if (!(Vm::number(vm.global(K("cheat_performancemode")), 0) == 1 && Vm::number(vm.global(K("is_network_game")), 0) == 0))
                spawnTracked(K("Song_Intro_Highway_Up_SFX_Waiting"), qb::Struct{}, "Song_Intro_Highway_Up_SFX_Waiting", k_.spawned);
        }
        if (!introSfx_[1] && now > at("button_ripple_start_time")) {
            introSfx_[1] = true;
            if (Vm::number(vm.globals().field(*ci->st, K("button_ripple_per_button_time")), 0) != 0)
                for (int p = 0; p < players_; ++p) {
                    qb::Struct e;
                    Vm::set(e, K("event"), Vm::makeKey(K("Notes_Ripple_Up_SFX")));
                    vm.run(K("SoundEvent"), e);
                }
        }
        if (!introSfx_[2] && now > at("hud_start_time")) {
            introSfx_[2] = true;
            if (Vm::number(vm.global(K("tutorial_disable_hud")), 0) == 0)
                spawnTracked(K("Song_Intro_Kick_SFX_Waiting"), qb::Struct{}, "Song_Intro_Kick_SFX_Waiting", k_.spawned);
        }
    }
    // win_song at the end marker, before its Song_Win_Delay: KillMovie, then
    // the You Rock movie preloaded into texture slot 1 (Fret_Flames; face-off:
    // Player1_wins / Player2_wins by score), which GuitarEvent_SongWon_Spawned's
    // wait_and_play_you_rock_movie starts [C scripts win_song, wait_and_play_you_rock_movie].
    if (!winMovie_ && s.endReached() && s.match().outcome() == Match::Outcome::None) {
        winMovie_ = true;
        const Match& m = s.match();
        std::string movie = "Fret_Flames";
        if (players_ == 2 && (m.mode() == GameMode::FaceOff || m.mode() == GameMode::ProFaceOff)) {
            const int64_t a = m.player(0).stats().score, b = m.player(1).stats().score;
            if (a > b) movie = "Player1_wins";
            else if (b > a) movie = "Player2_wins";
        }
        qb::Struct k;
        Vm::set(k, K("textureslot"), Vm::makeInt(1));
        vm.run(K("KillMovie"), k);
        qb::Struct p;
        Vm::set(p, K("movie"), Vm::makeString(movie));
        Vm::set(p, K("textureslot"), Vm::makeInt(1));
        Vm::set(p, K("texturepri"), Vm::makeInt(70));
        for (const char* f : {"no_looping", "no_hold"}) p.items.push_back({0, Vm::makeKey(K(f))});
        vm.run(K("PreLoadMovie"), p);
    }
}

void SongHooks::step(SongScreen& s, double now) {
    if (!active_ || song_ != &s) return;
    nowMs_ = now;
    Vm& vm = fe_.vm();
    const Match& m = s.match();
    const bool coop = m.mode() == GameMode::Coop;
    for (int p = 0; p < players_; ++p) {
        buildInputArray(s, p);
        syncStatus(s, p);
    }
    // The band's ped_animevents (render/band_anim): each `scr` spawned with
    // its params -- the Star Power anims' StarPower_ShootShotgun /
    // StarPower_FlameThrowerFlames (Casey's shots, Johnny's flames: GD10-097).
    // The win / lose anims' PreloadWinAnimStream / PlayPreLoadedWinAnimStream
    // run as the member (obj_getid) and are not reproduced [C data ped_animevents].
    if (VenueStage* venue = s.venue(); venue && venue->band())
        for (const auto& e : venue->band()->takeClipEvents()) {
            if (e.scr == K("PreloadWinAnimStream") || e.scr == K("PlayPreLoadedWinAnimStream")) continue;
            spawnTracked(e.scr, e.params ? *e.params : qb::Struct{}, "ped_animevents", k_.spawned);
        }
    // current_crowd: player 1's health (two players outside battle / boss: the
    // mean); crossing crowd_poor_medium / crowd_medium_good spawns the crowd's
    // transition sound and its loop change, not in face-off [C 0x8210F200].
    {
        float crowd = m.player(0).stats().health;
        if (players_ == 2 && !m.battleMode()) crowd = (crowd + m.player(1).stats().health) * 0.5f;
        vm.setGlobal(K("current_crowd"), Vm::makeFloat(crowd));
        const float pm = Vm::number(vm.global(K("crowd_poor_medium")), 0.66f), mg = Vm::number(vm.global(K("crowd_medium_good")), 1.33f);
        const char* sfx = nullptr;
        const char* state = nullptr;
        if (lastCrowd_ < pm && crowd >= pm) sfx = "crowd_transition_sfx_poor_to_medium", state = "neutral";
        if (lastCrowd_ < mg && crowd >= mg) sfx = "crowd_transition_sfx_medium_to_good", state = "good";
        if (lastCrowd_ >= pm && crowd < pm) sfx = "crowd_transition_sfx_medium_to_poor", state = "bad";
        if (lastCrowd_ >= mg && crowd < mg) sfx = "crowd_transition_sfx_good_to_medium", state = "neutral";
        if (sfx && m.mode() != GameMode::FaceOff && m.mode() != GameMode::ProFaceOff) {
            qb::Struct cp;
            Vm::set(cp, K("crowd_looping_state"), Vm::makeKey(K(state)));
            Vm::set(cp, K("player"), Vm::makeInt(1));
            spawnTracked(K(sfx), cp, sfx, k_.spawned);
            spawnTracked(K("change_crowd_looping_sfx"), cp, "change_crowd_looping_sfx", k_.spawned);
        }
        lastCrowd_ = crowd;
    }
    for (int p = 0; p < players_; ++p) {
        const Player& pl = m.player(p);
        const PlayerStats& st = pl.stats();
        const NoteTrack& t = m.track(p);
        PerPlayer& pp = pp_[size_t(p)];
        const uint32_t ps = K(statusName(p));
        const uint32_t songArr = K(std::string("input_array") + textOf(p));
        auto base = [&](int note) {
            qb::Struct d;
            Vm::set(d, K("guitar_stream"), Vm::makeKey(K(s.song().name + (m.player(p).rules().boss ? "_rhythm" : "_guitar"))));
            Vm::set(d, K("array_entry"), Vm::makeInt(std::max(0, note)));
            Vm::set(d, K("player_status"), Vm::makeKey(ps));
            Vm::set(d, K("song"), Vm::makeKey(songArr));
            return d;
        };
        pp.taps.clear();
        for (const PlayerEvent& e : pl.events())
            if (e.kind == PlayerEvent::Kind::Hopo) pp.taps.insert(e.note);
        for (const PlayerEvent& e : pl.events()) {
            const TrackNote* n = e.note >= 0 && size_t(e.note) < t.notes.size() ? &t.notes[size_t(e.note)] : nullptr;
            switch (e.kind) {
            case PlayerEvent::Kind::Hit: {
                if (!n) break;
                // hit_notes, then a hit_note per gem of the note [C 0x8211EC00].
                const int hammer = pp.taps.count(e.note) ? 1 : 0;
                qb::Struct d = base(e.note);
                Vm::set(d, K("pattern"), Vm::makeInt(patternOf(n->frets)));
                Vm::set(d, K("off_note"), Vm::makeFloat(float(now - n->time)));
                Vm::set(d, K("whammy_length"), Vm::makeFloat(n->sustain ? float(n->holdMs) : 0.0f));
                Vm::set(d, K("hammer_strum"), Vm::makeInt(hammer));
                broadcast("hit_notes", p, d);
                const qb::Value* models = vm.global(K("button_up_models"));
                const qb::Value* psv = vm.global(ps);
                const bool lefty = psv && psv->st && Vm::number(vm.globals().field(*psv->st, K("lefthanded_button_ups")), 0) != 0;
                for (int l = 0; l < 5; ++l) {
                    if (!(n->frets & (1u << l))) continue;
                    qb::Struct h;
                    // GHWT: one struct per player (an array) [C data] (#272).
                    const qb::Value* mp = !gemmat::hwfxLegacy() && models && models->type == qb::Type::Array && models->arr && size_t(p) < models->arr->values.size()
                                              ? &models->arr->values[size_t(p)]
                                              : models;
                    if (mp && mp->st)
                        if (const qb::Value* c = vm.globals().field(*mp->st, K(kColors[l])); c && c->st)
                            if (const qb::Value* pos = vm.globals().field(*c->st, K(lefty ? "left_pos_2d" : "pos_2d"))) Vm::set(h, K("pos"), *pos);
                    Vm::set(h, K("color"), Vm::makeKey(K(kColors[l])));
                    Vm::set(h, K("entry"), Vm::makeInt(e.note));
                    Vm::set(h, K("player"), Vm::makeInt(p + 1));
                    Vm::set(h, K("player_text"), Vm::makeString(textOf(p)));
                    Vm::set(h, K("hammer_strum"), Vm::makeInt(hammer));
                    Vm::set(h, K("fx_id"), Vm::makeKey(K(std::string("fx_") + kFx[l] + textOf(p))));
                    broadcast("hit_note", p, h);
                }
                // An open note (no fret): one hit_note {open_note} ->
                // GuitarEvent_Hit_Open_Note -> GuitarEvent_Kick_Drum_Hit_Note's
                // purple strike-line ring (sys_Particle_Elipse01) and flare
                // (sys_Particle_Kickhit01) [C scripts GuitarEvent_HitNote_Spawned] (#272).
                if (n->open && !n->frets) openHit(p, e.note);
                // A sustain held: whammy_on {pattern time ...} [C 0x8211C7E8].
                if (n->sustain) {
                    qb::Struct w = base(e.note);
                    Vm::set(w, K("pattern"), Vm::makeInt(patternOf(n->frets)));
                    Vm::set(w, K("time"), Vm::makeFloat(float(n->holdMs) / 1000.0f));
                    Vm::set(w, K("player"), Vm::makeInt(p + 1));
                    Vm::set(w, K("player_text"), Vm::makeString(textOf(p)));
                    broadcast("whammy_on", p, w);
                }
                break;
            }
            case PlayerEvent::Kind::Miss: {
                qb::Struct d = base(e.note);
                Vm::set(d, K("silent_miss"), Vm::makeInt(0));
                Vm::set(d, K("bum_note"), Vm::makeInt(e.strum ? 1 : 0));
                broadcast("missed_note", p, d);
                break;
            }
            case PlayerEvent::Kind::Overstrum: {
                qb::Struct d = base(std::min<int>(e.note, int(t.notes.size()) - 1));
                Vm::set(d, K("songtime"), Vm::makeFloat(float(now / 1000.0)));
                broadcast("unnecessary_note", p, d);
                break;
            }
            case PlayerEvent::Kind::StarHit: {
                qb::Struct d;
                Vm::set(d, K("array_entry"), Vm::makeInt(e.note));
                Vm::set(d, K("player_status"), Vm::makeKey(ps));
                Vm::set(d, K("song"), Vm::makeKey(songArr));
                broadcast("star_hit_note", p, d);
                break;
            }
            case PlayerEvent::Kind::StarPhrase: {
                qb::Struct d;
                Vm::set(d, K("array_entry"), Vm::makeInt(e.note));
                Vm::set(d, K("player_status"), Vm::makeKey(ps));
                Vm::set(d, K("song"), Vm::makeKey(songArr));
                broadcast("star_sequence_bonus", p, d);
                break;
            }
            case PlayerEvent::Kind::StarMiss: {
                qb::Struct d;
                Vm::set(d, K("array_entry"), Vm::makeInt(e.note));
                Vm::set(d, K("song"), Vm::makeKey(songArr));
                broadcast("star_miss_note", p, d);
                break;
            }
            case PlayerEvent::Kind::SustainDone:
            case PlayerEvent::Kind::SustainLost: {
                if (!n) break;
                qb::Struct w = base(e.note);
                Vm::set(w, K("pattern"), Vm::makeInt(patternOf(n->frets)));
                Vm::set(w, K("time"), Vm::makeFloat(float(n->holdMs) / 1000.0f));
                Vm::set(w, K("player_text"), Vm::makeString(textOf(p)));
                Vm::set(w, K("finished"), Vm::makeInt(e.kind == PlayerEvent::Kind::SustainDone ? 1 : 0));
                broadcast("whammy_off", p, w);
                break;
            }
            case PlayerEvent::Kind::StarPowerOn:
                // check_for_star_power's activation spawns
                // star_power_activate_and_drain {player_status player_text player}
                // [C 0x82113244 / 0x82113460]; its drain is overwritten by the
                // judge's amount each frame (the native drain).
                spawnTracked(K("star_power_activate_and_drain"), playerParams(p), "star_power_activate_and_drain", k_.spawned);
                break;
            default: break;
            }
        }
        // The multiplier: guitarevent_multiplier<n>xon when the run reaches
        // 10 / 20 / 30, <n>xoff (the multiplier it had) when a miss or an
        // overstrum ends a run of 10 or more; co-op: the shared run, for
        // both players' statuses [C 0x8210BF70, 0x8210C9F8, 0x8210CB10].
        if (!(coop && p == 1)) {
            const int run = st.multiplierRun;
            std::vector<std::pair<const char*, int>> fire;
            if (run < pp.lastRun) {
                if (pp.lastRun >= 30) fire.push_back({"guitarevent_multiplier4xoff", 0});
                else if (pp.lastRun >= 20) fire.push_back({"guitarevent_multiplier3xoff", 0});
                else if (pp.lastRun >= 10) fire.push_back({"guitarevent_multiplier2xoff", 0});
            }
            const int from = run < pp.lastRun ? 0 : pp.lastRun;
            for (int k : {10, 20, 30})
                if (from < k && run >= k)
                    fire.push_back({k == 30 ? "guitarevent_multiplier4xon" : k == 20 ? "guitarevent_multiplier3xon" : "guitarevent_multiplier2xon", 0});
            for (auto& [script, unused] : fire) {
                (void)unused;
                for (int q = 0; q < (coop ? 2 : 1); ++q) {
                    qb::Struct sp;
                    Vm::set(sp, K("player_status"), Vm::makeKey(K(statusName(coop ? q : p))));
                    spawnTracked(K(script), sp, script, k_.spawned);
                }
            }
            pp.lastRun = run;
        }
        // Star Power ready: show_star_power_ready {player_status} when the
        // amount reaches 50 [C 0x8210C7A0].
        // Band scoring: when the band's pool reaches 100 / 6 [C 0x8213BC80];
        // show_star_power_ready then shows the band message itself [C script].
        const bool bandSp = s.band() && pl.rules().band;
        const float spNow = bandSp ? m.bandStarPowerPool().amount : st.starPower, spNeed = bandSp ? BandStarPower::kUsage : 50.0f;
        if (pp.lastStar < spNeed && spNow >= spNeed && pl.rules().starPower && (!bandSp || p == 0)) {  // the band: once
            qb::Struct sp;
            Vm::set(sp, K("player_status"), Vm::makeKey(ps));
            spawnTracked(K("show_star_power_ready"), sp, "show_star_power_ready", k_.spawned);
        }
        pp.lastStar = spNow;
        // The first gem: first_gem {player_status gem_id} as Create2DGem makes
        // it, scroll_time - destroy_time before its time; firstnote_window_open
        // {song player_status} check_time_early before it [C 0x82121C28, 0x82120300].
        if (pp.firstNote >= 0 && size_t(pp.firstNote) < t.notes.size()) {
            const TrackNote& fn = t.notes[size_t(pp.firstNote)];
            const Highway2D& hw = p ? s.highway2() : s.highway();
            if (!pp.firstGem && now >= double(fn.time) - hw.travelMs() - s.song().gemOffset) {
                pp.firstGem = true;
                int fret = 0;
                while (fret < 4 && !(fn.frets & (1u << fret))) ++fret;
                pp.firstGemId = K(std::string(kColors[fret]) + "_first_gem" + textOf(p));
                createProxy(pp.firstGemId, K(std::string("gem_container") + textOf(p)));
                qb::Struct d;
                Vm::set(d, K("player_status"), Vm::makeKey(ps));
                Vm::set(d, K("gem_id"), Vm::makeKey(pp.firstGemId));
                if (fn.phrase >= 0) d.items.push_back(qb::Item{0, Vm::makeKey(K("is_star"))});
                broadcast("first_gem", p, d);
            }
            const qb::Value* psv = vm.global(ps);
            const float early = psv && psv->st ? Vm::number(vm.globals().field(*psv->st, K("check_time_early")), 0.1f) : 0.1f;
            if (!pp.firstWindow && now >= double(fn.time) - early * 1000.0) {
                pp.firstWindow = true;
                qb::Struct d;
                Vm::set(d, K("song"), Vm::makeKey(songArr));
                Vm::set(d, K("player_status"), Vm::makeKey(ps));
                broadcast("firstnote_window_open", p, d);
            }
        }
    }
    // The fretbar iterators (player 1): GuitarEvent_PreFretbar
    // prefretbar_time early, GuitarEvent_Fretbar on the beat (gem offset
    // included) [C script gem_scroller, fretbar_iterator].
    {
        const NoteTrack& t = m.track(0);
        const double gemOffset = s.song().gemOffset;
        const double pre = Vm::number(vm.global(K("prefretbar_time")), 0.25f) * 1000.0;
        while (preFretbar_ < t.fretbars.size() && now >= double(t.fretbars[preFretbar_]) - pre - gemOffset) {
            ++preFretbar_;
            spawnTracked(K("GuitarEvent_PreFretbar"), playerParams(0), "GuitarEvent_PreFretbar", k_.spawned);
        }
        while (fretbar_ < t.fretbars.size() && now >= double(t.fretbars[fretbar_]) - gemOffset) {
            ++fretbar_;
            spawnTracked(K("GuitarEvent_Fretbar"), playerParams(0), "GuitarEvent_Fretbar", k_.spawned);
        }
    }
    // Battle / boss: the native Match plays the cards and attacks
    // (battlemode_ready, battle_trigger_on and the attack scripts would
    // play them twice); their sounds are the scripts': a card awarded,
    // Battle_Power_Awarded_SFX_P<n>; an attack, the receiver's crowd
    // reaction and the attack's GH_BattleMode_Player<n>_SFX_* start
    // [C scripts battlemode_ready, battle_trigger_on, battle_lightning ...].
    if (m.battleMode()) {
        static const char* const kAttackSfx[8] = {"Shake_Start", "DiffUp_Start", "DoubleNotes_Start", "Steal", "LeftyNotes_Start",
                                                 "BrokenString_Start", "Whammy_Start", "Death_Drain"};
        const Match::Counters& c = m.counters();
        for (int p = 0; p < players_; ++p) {
            const size_t i = size_t(p);
            for (; lastCards_[i] < c.cards[i]; ++lastCards_[i]) {
                qb::Struct e;
                Vm::set(e, K("event"), Vm::makeKey(K(p ? "Battle_Power_Awarded_SFX_P2" : "Battle_Power_Awarded_SFX_P1")));
                vm.run(K("SoundEvent"), e);
                ++k_.spawned["battle card sound"];
            }
            for (int a = 0; a < 8 && a < kAttacks; ++a)
                for (; lastByAttack_[i][size_t(a)] < c.byAttack[i][size_t(a)]; ++lastByAttack_[i][size_t(a)]) {
                    const int victim = 1 - p;
                    static const bool battleLog = SDL_getenv("GD07_BATTLELOG") != nullptr;  // development aid
                    if (battleLog) SDL_Log("battle: p%d attacks p%d with %d at song %.0f ms", p + 1, victim + 1, a, now);
                    qb::Struct r;
                    Vm::set(r, K("receiving_player"), Vm::makeInt(victim + 1));
                    Vm::set(r, K("receiving_player_current_crowd_level"), Vm::makeFloat(m.player(victim).stats().health));
                    spawnTracked(K("GH3_Battle_Play_Crowd_Reaction_SFX"), r, "GH3_Battle_Play_Crowd_Reaction_SFX", k_.spawned);
                    // The steal's sound is the stealer's [C script battle_steal].
                    const int who = a == kSteal ? p : victim;
                    const std::string sfx = std::string("GH_BattleMode_Player") + (who ? "2" : "1") + "_SFX_" + kAttackSfx[a];
                    spawnTracked(K(sfx), qb::Struct{}, sfx.c_str(), k_.spawned);
                    if (a == kDeathLick)
                        spawnTracked(K(victim ? "GH_BattleMode_Start_Heartbeat_P2" : "GH_BattleMode_Start_Heartbeat_P1"), qb::Struct{},
                                     "GH_BattleMode_Start_Heartbeat", k_.spawned);
                    // The band's attack and its answer: battle_trigger_on's
                    // Band_PlayAttackAnim on the attacker's band_member and
                    // Band_PlayResponseAnim on the receiver's, Type = the
                    // power-up's index [C script battle_trigger_on].
                    auto member = [&](int who) {
                        const qb::Value* ps = vm.global(K(who ? "player2_status" : "player1_status"));
                        const qb::Value* bm = ps && ps->st ? vm.globals().field(*ps->st, K("band_member")) : nullptr;
                        return bm ? bm->key : 0u;
                    };
                    for (int side = 0; side < 2; ++side) {
                        const uint32_t name = member(side == 0 ? p : victim);
                        if (!name) continue;
                        qb::Struct q;
                        Vm::set(q, K("name"), Vm::makeKey(name));
                        Vm::set(q, K("Type"), Vm::makeInt(a));
                        vm.run(K(side == 0 ? "Band_PlayAttackAnim" : "Band_PlayResponseAnim"), q);
                        ++k_.spawned[side == 0 ? "Band_PlayAttackAnim" : "Band_PlayResponseAnim"];
                    }
                }
        }
        auto sparks = [&](uint32_t id, float x, float y, float z, std::array<int, 4> c0, float dir, float spread, float velocity, float friction,
                          float life) {
            qb::Struct ps;
            auto rgba = [](std::array<int, 4> v) {
                qb::Value a;
                a.type = qb::Type::Array;
                a.arr = std::make_shared<qb::Array>();
                for (int k : v) a.arr->values.push_back(Vm::makeInt(k));
                return a;
            };
            auto pair = [](float a, float b) {
                qb::Value v;
                v.type = qb::Type::Pair;
                v.f[0] = a, v.f[1] = b;
                return v;
            };
            Vm::set(ps, K("id"), Vm::makeKey(id));
            Vm::set(ps, K("pos"), pair(x, y));
            Vm::set(ps, K("z_priority"), Vm::makeFloat(z));
            Vm::set(ps, K("material"), Vm::makeKey(K("sys_Particle_Spark01_sys_Particle_Spark01")));
            Vm::set(ps, K("start_color"), rgba(c0));
            Vm::set(ps, K("end_color"), rgba({128, 0, 0, 0}));
            Vm::set(ps, K("start_scale"), pair(2, 2));
            Vm::set(ps, K("end_scale"), pair(0.5f, 0.5f));
            Vm::set(ps, K("start_angle_spread"), Vm::makeFloat(360));
            Vm::set(ps, K("min_rotation"), Vm::makeFloat(-500));
            Vm::set(ps, K("max_rotation"), Vm::makeFloat(500));
            Vm::set(ps, K("emit_start_radius"), Vm::makeFloat(0));
            Vm::set(ps, K("emit_radius"), Vm::makeFloat(1));
            Vm::set(ps, K("emit_rate"), Vm::makeFloat(0.01f));
            Vm::set(ps, K("emit_dir"), Vm::makeFloat(dir));
            Vm::set(ps, K("emit_spread"), Vm::makeFloat(spread));
            Vm::set(ps, K("velocity"), Vm::makeFloat(velocity));
            Vm::set(ps, K("friction"), pair(0, friction));
            Vm::set(ps, K("time"), Vm::makeFloat(life));
            fx_.create(ps, now);
        };
        for (int p = 0; p < players_; ++p) {
            // attack_bolt's sparks where the bolt hits the other highway: the
            // bolt's pos + / - (455, 0) + (0, 250) in battlemode_container (at
            // (0,0)), sys_Particle_Spark01 [255 66 0 255] -> [128 0 0 0],
            // scale 2 -> 0.5, emit_dir 300 / -300, spread 90, velocity 16,
            // friction (0, 24), life 1 s, every 0.01 s; the system dies
            // 8 + 2 game frames later (kill_when_empty) [C scripts attack_bolt, battlemode_init].
            const Match::BattleSide& b = m.battle(p);
            if (b.boltAt != lastBolt_[size_t(p)]) {
                lastBolt_[size_t(p)] = b.boltAt;
                const uint32_t id = K("attack_bolt_particle_" + std::string(textOf(p)) + "_" + std::to_string(int64_t(now)));
                sparks(id, p == 0 ? 310.0f + 455 : 970.0f - 455, 230 + 250, 8, {255, 66, 0, 255}, p == 0 ? 300.0f : -300.0f, 90, 16, 24, 1);
                fxEnds_.push_back(FxEnd{id, now + 10000.0 / 60, true});
                ++k_.spawned["attack_bolt sparks"];
            }
        }
        // bite_particle's sparks at the Death Drain alert's bite, [255 0 0 255],
        // emit_dir 0, spread 160, velocity 10, friction (0, 50), life 0.25 s;
        // destroyed (with its sparks) 7 frames later [C script].
        for (const Hud2P::Bite& bt : s.hud2p().bites()) {
            const uint32_t id = K(std::string(bt.rot > 0 ? "death_bite_r_" : "death_bite_l_") + textOf(bt.player));
            sparks(id, bt.x, bt.y, 12, {255, 0, 0, 255}, 0, 160, 10, 50, 0.25f);
            fxEnds_.push_back(FxEnd{id, now + 7000.0 / 60, false});
            ++k_.spawned["bite_particle sparks"];
        }
    }
    for (size_t k = 0; k < fxEnds_.size();) {
        if (now >= fxEnds_[k].at - 0.5) {
            fx_.destroy(fxEnds_[k].id, fxEnds_[k].whenEmpty);
            fxEnds_.erase(fxEnds_.begin() + std::ptrdiff_t(k));
        } else {
            ++k;
        }
    }
    eventArrays(s, now);
    // CheckNoteHoldPerFrame runs control_whammy_pitchshift every frame of a
    // hold and CheckNoteHoldEnd resets it [C 0x8211D078, 0x8211D49C]. The bar
    // is read here (control_whammy_pitchshift's GuitarGetAnalogueInfo), the
    // pitch is GH3's own set_whammy_pitchshift; in a boss battle the boss's
    // guitar stays out of it [C script].
    static const bool whammyLog = SDL_getenv("GD07_WHAMMYLOG") != nullptr;  // dev aid: --autoplay with a moving bar
    for (int p = 0; p < players_; ++p) {
        if (m.mode() == GameMode::Boss && p == 1) continue;
        PerPlayer& pp = pp_[size_t(p)];
        const bool holding = m.player(p).sustaining() >= 0;
        float control = holding ? s.whammy(p) : 0;
        if (whammyLog && holding) control = 0.5f + 0.5f * std::sin(float(now) / 150.0f);
        if (holding || pp.whammyHeld) {
            qb::Struct a;
            Vm::set(a, K("control"), Vm::makeFloat(control));
            Vm::set(a, K("player_status"), Vm::makeKey(K(statusName(p))));
            vm.run(K("set_whammy_pitchshift"), a);
        }
        // control_whammy_pitchshift then sets the tail's wibble:
        // SetNewWhammyValue value = (len x 0.5 + 0.5) x 2 time_remaining =
        // <time> (the hold's remaining ms, CheckNoteHoldPerFrame's note
        // field); reset_whammy_pitchshift at the hold's end: SetAllWhammyValues
        // value = 1.0 [C script, 0x8211D078 / 0x8211D49C].
        if (holding) {
            const TrackNote& hn = m.track(p).notes[size_t(m.player(p).sustaining())];
            const float remaining = float(std::max(0.0, double(hn.time) + hn.holdMs - now));
            s.highwayOf(p).setNewWhammyValue((control * 0.5f + 0.5f) * 2.0f, remaining, wibbleSpeed(vm));
        } else if (pp.whammyHeld) {
            s.highwayOf(p).setAllWhammyValues(1.0f);
        }
        pp.whammyHeld = holding;
        if (whammyLog && holding)
            SDL_Log("whammy: p%d %.0f ms control %.3f pitch %.4f lag %.0f", p + 1, now, control, mixer_.guitarPitch(p), mixer_.guitarPitchLag(p));
    }
    // GD07_EXPLODE_GEM_AT=<song ms>[:<lane 0-4>],... (development aid, #272):
    // player 1's explode_gem {x y} at that lane's button (button_up_models
    // .<color>.pos_2d) -> GuitarEvent_ExplodeGem's smoke and sparks. What
    // launches the event in the original is not in the spec (no script does).
    if (static const char* at = SDL_getenv("GD07_EXPLODE_GEM_AT"); at && players_ > 0) {
        static double lastNow = -1;
        for (const char* c = at; *c;) {
            const double ms = std::atof(c);
            const char* colon = std::strchr(c, ':');
            const char* comma = std::strchr(c, ',');
            const int lane = colon && (!comma || colon < comma) ? std::clamp(std::atoi(colon + 1), 0, 4) : 1;
            if (lastNow >= 0 && lastNow < ms && now >= ms) {
                float tx = 0, ex = 0, ty = 0, py = 0;
                s.highwayOf(0).lane(lane, tx, ex, ty, py);
                explodeGem(0, ex, py);
            }
            if (!comma) break;
            c = comma + 1;
        }
        lastNow = now;
    }
    // GD07_OPENHIT_AT=<song ms>,... (development aid, #272): player 1's open-note hit.
    if (static const char* at = SDL_getenv("GD07_OPENHIT_AT"); at && players_ > 0) {
        static double lastNow = -1;
        for (const char* c = at; *c;) {
            const double ms = std::atof(c);
            if (lastNow >= 0 && lastNow < ms && now >= ms) openHit(0, 0), SDL_Log("GD07_OPENHIT_AT: %.0f ms", now);
            const char* comma = std::strchr(c, ',');
            if (!comma) break;
            c = comma + 1;
        }
        lastNow = now;
    }
    fx_.step(now);
    // Runs spawned by the song's runs are the song's too (GH3 pauses them together).
    for (auto& r : vm.runs())
        if (r->spawnedBy && runs_.count(r->spawnedBy)) runs_.insert(r->id);
}

void SongHooks::frameSection(double now) {
    if (sectionEntry_ < 0) return;
    int entry = 0;
    for (size_t i = 0; i < markers_.size(); ++i)
        if (markers_[i] <= now) entry = int(i);
    if (entry != sectionEntry_) sectionEntry_ = entry, fe_.vm().setGlobal(K("current_section_array_entry"), Vm::makeInt(entry));
}

void SongHooks::frame(SongScreen& s, double now) {
    if (!active_ || song_ != &s) return;
    if (!paused_) introAndEndMedia(s, now);
    frameSection(now);
    frameHud(s, now);
    // The scripts' big bolts: adopted (hidden in the element tree, drawn by draw()).
    bolts_.erase(std::remove_if(bolts_.begin(), bolts_.end(), [this](const Bolt& b) { return !fe_.ui().find(b.id); }), bolts_.end());
    for (int p = 0; p < players_; ++p)
        for (int n = 0; n < 5; ++n) {
            const uint32_t id = K(std::string("big_bolt") + textOf(p) + std::to_string(n));
            ui::Element* e = fe_.ui().find(id);
            if (!e || e->hidden) continue;
            e->hidden = true;
            bolts_.push_back(Bolt{id, now});
        }
    // The proxies follow the native highway: gem_container<p> its container,
    // the first gem's element its gem.
    for (int p = 0; p < players_; ++p) {
        const Highway2D& hw = p ? s.highway2() : s.highway();
        float cx = 0, cy = 0;
        hw.containerPos(now, cx, cy);
        if (ui::Element* c = fe_.ui().find(K(std::string("gem_container") + textOf(p)))) c->x = cx, c->y = cy;
        PerPlayer& pp = pp_[size_t(p)];
        if (!pp.firstGemId) continue;
        ui::Element* g = fe_.ui().find(pp.firstGemId);
        if (!g) continue;
        const NoteTrack& t = s.match().track(p);
        const bool gone = s.match().player(p).current() > size_t(pp.firstNote);
        float x = 0, y = 0, sc = 1;
        const TrackNote& fn = t.notes[size_t(pp.firstNote)];
        int fret = 0;
        while (fret < 4 && !(fn.frets & (1u << fret))) ++fret;
        if (gone || !hw.gemAt(fn.time, fret, now, x, y, sc)) {
            qb::Struct d;
            Vm::set(d, K("id"), Vm::makeKey(pp.firstGemId));
            fe_.vm().run(K("DestroyScreenElement"), d);
            proxies_.erase(std::remove(proxies_.begin(), proxies_.end(), pp.firstGemId), proxies_.end());
            pp.firstGemId = 0;
            continue;
        }
        // first_gem_fx puts its flare at (66, 20) in the gem sprite (a star
        // gem (255, 170) / battle (125, 170)): the element's origin is set so
        // that point lands on the gem's centre (the proxy is unscaled) [I:
        // the sprite's just and dims].
        (void)sc;
        const bool star = fn.phrase >= 0;
        const float ox = star ? (s.match().battleMode() ? 125.0f : 255.0f) : 66.0f, oy = star ? 170.0f : 20.0f;
        g->x = x - cx - ox, g->y = y - cy - oy;
    }
}

void SongHooks::beginHud(SongScreen& s) {
    // gh4's HUD (GD10-063): start_gem_scroller's setup_band_hud after the
    // players' setup_highway (get_highway_pos_and_scale: one non-vocal
    // player's hud_parent alias_g1; two: player 1 alias_g1 on the left,
    // player 2 alias_g2 on the right) [C scripts]. update_hud_layout picks
    // hud_1g for one guitarist, hud_2g for two (face-off / pro face-off: its
    // HUD_band_battle as the face-off meter); battle's layout
    // (battle_hud_2d_elements) has no desc: the port's battle HUD
    // (render/hud2p) stays [C script update_hud_layout]. The HUD comes at
    // alpha 0; move_2d_elements_to_default shows it (frameHud).
    // GD07_HUD_LEGACY=1: GH3's Hud2D as before.
    // GD07_HUD2P_LEGACY=1: two players keep render/hud2p's GH3 HUD (before GD10-067).
    hud_.clear();
    gh4Hud_ = hudShown_ = false;
    streakOn_ = {false, false};
    bulbsOn_ = false;
    static const bool legacy = SDL_getenv("GD07_HUD_LEGACY") != nullptr;
    static const bool legacy2p = SDL_getenv("GD07_HUD2P_LEGACY") != nullptr;
    if (legacy) return;
    const GameMode mode = s.match().mode();
    const bool band = s.band();
    if (!band && players_ == 2 && (legacy2p || s.match().battleMode() || mode == GameMode::Coop)) return;
    if (!band && (players_ < 1 || players_ > 2)) return;
    hudPlayers_ = band ? s.bandPlayers() : players_;
    Vm& vm = fe_.vm();
    if (band) {
        // GHWT's band (wave 12): game_mode p<n>_quickplay, each member's part
        // and hud_parent as get_highway_pos_and_scale gives them (the singer
        // alias_v1); update_hud_layout then picks hud_1g1v / hud_2g1v /
        // hud_3g1v ... [C scripts get_highway_pos_and_scale, update_hud_layout].
        const std::string gm = "p" + std::to_string(hudPlayers_) + "_quickplay";
        vm.setGlobal(K("game_mode"), Vm::makeKey(K(gm.c_str())));
        vm.setGlobal(K("current_num_players"), Vm::makeInt(hudPlayers_));
        const int highways = s.match().players();
        for (int p = 1; p <= hudPlayers_; ++p) {
            const std::string ps = "player" + std::to_string(p) + "_status";
            const qb::Value* cur = vm.global(K(ps.c_str()));
            if (!cur || !cur->st) continue;
            qb::Value v = *cur;
            v.st = std::make_shared<qb::Struct>(*cur->st);
            const int side = s.sideOfSlot(p - 1), place = s.placeOfSide(side);
            const char* part = side < 0 ? "vocals" : s.slotDrums(p - 1) ? "drum" : s.slotBass(p - 1) ? "bass" : "guitar";
            const char* alias = side < 0 ? "alias_v1"
                                : highways == 1 ? "alias_g1"
                                : highways == 2 ? (place < 0 ? "alias_g1" : "alias_g2")
                                                : (place < 0 ? "alias_g1" : place == 0 ? "alias_g2" : "alias_g3");
            Vm::set(*v.st, K("part"), Vm::makeKey(K(part)));
            Vm::set(*v.st, K("hud_parent"), Vm::makeKey(K(alias)));
            vm.setGlobal(K(ps.c_str()), v);
        }
    } else
        for (int p = 1; p <= players_; ++p) {
            const std::string ps = "player" + std::to_string(p) + "_status";
            if (const qb::Value* cur = vm.global(K(ps.c_str())); cur && cur->st) {
                qb::Value v = *cur;
                v.st = std::make_shared<qb::Struct>(*cur->st);
                // One singer (wave 12): part vocals, hud_parent alias_v1, so
                // update_hud_layout picks hud_1v (its meter above the vocal
                // highway, as GHWT in Xenia) [C script update_hud_layout].
                const bool singer = p == 1 && s.soloSinger();
                if (singer) Vm::set(*v.st, K("part"), Vm::makeKey(K("vocals")));
                Vm::set(*v.st, K("hud_parent"), Vm::makeKey(K(singer ? "alias_v1" : p == 1 ? "alias_g1" : "alias_g2")));
                vm.setGlobal(K(ps.c_str()), v);
            }
        }
    if (fe_.ui().find(K("hud_root"))) {
        qb::Struct d;
        Vm::set(d, K("id"), Vm::makeKey(K("hud_root")));
        vm.run(K("DestroyScreenElement"), d);
    }
    vm.run(K("setup_band_hud"), qb::Struct{});
    gh4Hud_ = fe_.ui().find(K("hud_root")) != nullptr;
    // projected_song_stars: the base score of the notes judged so far [I].
    for (int p = 0; p < 4; ++p) {
        basePrefix_[size_t(p)].clear();
        const int side = band ? s.sideOfSlot(p) : (p < players_ ? p : -1);
        if (p >= hudPlayers_ || side < 0) continue;
        const NoteTrack& t = s.match().track(side);
        std::vector<double>& b = basePrefix_[size_t(p)];
        b.assign(t.notes.size() + 1, 0.0);
        for (size_t i = 0; i < t.notes.size(); ++i)
            b[i + 1] = b[i] + 50.0 * t.notes[i].fretCount() + (t.notes[i].sustain ? t.notes[i].maxSustainPoints : 0);
    }
    if (players_ == 1 || band) s.hud().setAlertsOnly(gh4Hud_);
    else s.setHud2pAlertsOnly(gh4Hud_);
    // gh4's messages (GD10-068) replace GH3's alerts ("<n> Note Streak!",
    // "Star Power Ready") under its HUD. GD07_HUD_MESSAGES_LEGACY=1: GH3's alerts as before.
    static const bool msgLegacy = SDL_getenv("GD07_HUD_MESSAGES_LEGACY") != nullptr;
    gh4Messages_ = gh4Hud_ && !msgLegacy;
    msgRun_ = {0, 0}, msgSp_ = {0, 0}, msgMissed_ = {false, false};
    if (players_ == 1) s.hud().setNoAlerts(gh4Messages_);
    else s.setHud2pNoAlerts(gh4Messages_);
    const qb::Value* lay = vm.global(K("g_hud_2d_struct_used"));
    const qb::Value* dn = lay && lay->st ? lay->st->find(K("desc_interface")) : nullptr;
    SDL_Log("hud: gh4 HUD %s (layout %s, %d players), %zu widgets", gh4Hud_ ? "up" : "NOT built", dn ? dn->str.c_str() : "none", players_, hud_.widgets());
}

void SongHooks::frameHud(SongScreen& s, double now) {
    if (!gh4Hud_) return;
    Vm& vm = fe_.vm();
    std::array<HudWidgets::Values, 4> v{};
    for (int p = 0; p < hudPlayers_; ++p) {
        // GHWT's band (wave 12): member p's side, or the singer's stats.
        const int side = s.band() ? s.sideOfSlot(p) : p;
        const Player& pl = s.match().player(side >= 0 ? side : 0);
        const PlayerStats& st = s.band() ? s.memberStats(p) : pl.stats();
        HudWidgets::Values& a = v[size_t(p)];
        a.score = st.score, a.streak = st.currentRun, a.multiplier = st.multiplier(), a.spActive = st.starPowerActive;
        a.starPower = st.starPower, a.health = std::max(0.0f, st.health), a.missedNote = st.misses > 0;  // a dead band member (below 0) shows empty [I]
        // projected_song_stars: score / the judged notes' base score x
        // star_count_projection_base_mult, then 3 + to star4's cutoff, 4 + to
        // star5's, under the base 3 x the ratio [C 0x82118C30; I: the ratio's
        // inputs, the C's other term under the base].
        const std::vector<double>& bp = basePrefix_[size_t(p)];
        const size_t cur = std::min(pl.current(), bp.empty() ? 0 : bp.size() - 1);
        const double base = bp.empty() ? 0 : bp[cur];
        const float x = base > 0 ? float(st.score / base) : 0.0f;
        const float b = Vm::number(vm.global(K("star_count_projection_base_mult")), 1);
        float s4 = 2.0f, s5 = 2.8f;
        if (const qb::Value* c = vm.global(K("star_rating_cutoffs")); c && c->st) {
            if (const qb::Value* a4 = c->st->find(K("star4")); a4 && a4->arr && !a4->arr->values.empty()) s4 = a4->arr->values[0].number();
            if (const qb::Value* a5 = c->st->find(K("star5")); a5 && a5->arr && !a5->arr->values.empty()) s5 = a5->arr->values[0].number();
        }
        auto c01 = [](float t) { return std::clamp(t, 0.0f, 1.0f); };
        if (x >= b) a.stars = x >= s4 ? 4 + (s5 != s4 ? c01((x - s4) / (s5 - s4)) : 1) : 3 + (s4 != b ? c01((x - b) / (s4 - b)) : 1);
        else a.stars = b > 0 ? 3 * c01(x / b) : 0;
    }
    // Two players: the band's values [I: the C's band values not decoded]:
    // band1_* the band's (score summed, health the average as co-op's fail
    // rule 0x8210FD18, the lower streak and multiplier, Star Power the
    // lower), band2_* none; faceoff_ratio (score1 - score2) / (score1 +
    // score2), player 1 ahead > 0 (its needle's value_range [1 -1] -> [-51.5
    // 51.5]: player 1's side the left; amber, team 1's colour, lit 0 .. 0.1).
    HudWidgets::Band band;
    if (s.band() && hudPlayers_ > 1) {
        // GHWT's band (wave 12): band1_* the members' together [I: as the
        // two-player rule below: score summed, health the average, the lowest
        // streak / multiplier / Star Power].
        band.on = true;
        HudWidgets::Values& t = band.team[0];
        t = v[0];
        t.health = 0;
        for (int p = 0; p < hudPlayers_; ++p) {
            const HudWidgets::Values& a = v[size_t(p)];
            if (p) {
                t.score += a.score, t.streak = std::min(t.streak, a.streak), t.multiplier = std::min(t.multiplier, a.multiplier);
                t.starPower = std::min(t.starPower, a.starPower), t.spActive = t.spActive && a.spActive;
                t.missedNote = t.missedNote || a.missedNote, t.stars = std::min(t.stars, a.stars);
            }
            t.health += a.health / float(hudPlayers_);
        }
        t.health = s.bandMeter();  // the real band meter (game/match.h) [C 0x821533F8 / 0x82124900]
    } else if (hudPlayers_ == 2) {
        band.on = true;
        HudWidgets::Values& t = band.team[0];
        t.score = v[0].score + v[1].score;
        t.health = (v[0].health + v[1].health) * 0.5f;
        t.streak = std::min(v[0].streak, v[1].streak);
        t.multiplier = std::min(v[0].multiplier, v[1].multiplier);
        t.starPower = std::min(v[0].starPower, v[1].starPower);
        t.spActive = v[0].spActive && v[1].spActive;
        t.missedNote = v[0].missedNote || v[1].missedNote;
        t.stars = std::min(v[0].stars, v[1].stars);
        const double sum = v[0].score + v[1].score;
        band.faceoffRatio = sum > 0 ? float((v[0].score - v[1].score) / sum) : 0.0f;
    }
    hud_.update(v, hudPlayers_, now, band);
    if (gh4Messages_) frameMessages(s, v, now);
    // The C's player1_streak_started / _ended with the streak over / under
    // 10 (0x82118710), starpower_bulbs_unhide / _hide across 50 (the
    // drain's hide: star_power_activate_and_drain) [C; I: raised on a change].
    // The HUD's elements take them through their event_handlers
    // (HUD_setup_streak_meter_animation, HUD_setup_secondary_starpower_bulb_animation):
    // the port's BroadcastEvent reaches the flow's handlers only, so the
    // event is launched at each HUD element that handles it [I: GH's
    // broadcast reaches every element].
    auto broadcastType = [&](const char* type) {
        qb::Struct b;
        Vm::set(b, K("type"), Vm::makeKey(K(type)));
        vm.run(K("BroadcastEvent"), b);
        std::vector<uint32_t> targets;
        if (const ui::Element* r = fe_.ui().find(K("hud_root"))) {
            std::vector<const ui::Element*> q{r};
            for (size_t i = 0; i < q.size(); ++i) {
                for (const auto& h : q[i]->handlers)
                    if (h.event == K(type)) {
                        targets.push_back(q[i]->id);
                        break;
                    }
                for (const auto& c : q[i]->children) q.push_back(c.get());
            }
        }
        for (uint32_t t : targets) {
            qb::Struct l;
            Vm::set(l, K("type"), Vm::makeKey(K(type)));
            Vm::set(l, K("target"), Vm::makeKey(t));
            vm.run(K("LaunchEvent"), l);
        }
    };
    // player<n>_streak_started / _ended for each player (band scoring
    // modes: band<n>_; HUD_setup_streak_meter_animation) [C scripts; I: band].
    {
        bool bandScoring = false;  // GameMode_IsBandScoring: <mode>_props cooperative
        if (const qb::Value* gm = vm.global(K("game_mode")); gm && hudPlayers_ > 1)
            if (const qb::Value* ps = vm.global(qbkey::key(qbkey::name(gm->key) + "_props")); ps && ps->st)
                if (const qb::Value* c = vm.globals().field(*ps->st, K("cooperative"))) bandScoring = c->key == K("true") || c->number() != 0;
        for (int p = 0; p < hudPlayers_; ++p) {
            const bool streak = v[size_t(p)].streak > 9;
            if (streak == streakOn_[size_t(p)]) continue;
            streakOn_[size_t(p)] = streak;
            const std::string ev = std::string(bandScoring ? "band" : "player") + std::to_string(p + 1) + (streak ? "_streak_started" : "_streak_ended");
            broadcastType(ev.c_str());
        }
    }
    const bool bulbs = v[0].starPower >= 50;
    if (bulbs != bulbsOn_) bulbsOn_ = bulbs, broadcastType(bulbs ? "starpower_bulbs_unhide" : "starpower_bulbs_hide");
    // intro_hud_move -> move_2d_elements_to_default: hud_root alpha 1 over
    // 0.25 s at current_intro's hud_start_time + hud_move_time after the
    // start [C scripts].
    if (!hudShown_) {
        float start = 0, move = 200;
        if (const qb::Value* ci = vm.global(K("current_intro")); ci && ci->st) {
            start = Vm::number(ci->st->find(K("hud_start_time")), 0);
            move = Vm::number(ci->st->find(K("hud_move_time")), 200);
        }
        if (now >= s.startMs() + start + move) {
            hudShown_ = true;
            qb::Struct p;
            Vm::set(p, K("id"), Vm::makeKey(K("hud_root")));
            Vm::set(p, K("alpha"), Vm::makeFloat(1));
            Vm::set(p, K("time"), Vm::makeFloat(0.25f));
            vm.run(K("SetScreenElementProps"), p);
        }
    }
}

void SongHooks::frameMessages(SongScreen& s, const std::array<HudWidgets::Values, 4>& v, double now) {
    // gh4's in-song messages (GD10-068), as the C spawns their scripts; the
    // scripts make the text (hud_create_message under the player's
    // `message` container, GetHUDMessageParent) and its style (the fire
    // flames, hud_message_flame_style*) and sounds:
    // - hot_start_achieved player = <n>: the streak reaching
    //   hot_start_min_streak (25) with no note missed yet [C 0x82118088; I:
    //   the C's per-player flag = no miss so far];
    // - hud_show_note_streak_combo player combo: the streak passing 50
    //   (combo 50), then each hundred past it (combo = the hundred) [C
    //   0x82119280, 0x8211B468];
    // - show_star_power_ready player_status = player<n>_status: the Star
    //   Power reaching 50 out of Star Power [I: GH3's rule, as Hud2D's].
    Vm& vm = fe_.vm();
    (void)s;
    // GD07_HUDMSG_AT=<song ms>:sp|<n>,... (development aid, #273): player 1's
    // Star Power Ready message (sp) or <n> Note Streak (a number) spawned at
    // that song time, as below, to capture their frames in a short walk.
    if (static const char* at = SDL_getenv("GD07_HUDMSG_AT"); at && hudPlayers_ > 0) {
        static double lastNow = -1;
        for (const char* c = at; *c;) {
            const double ms = std::atof(c);
            const char* colon = std::strchr(c, ':');
            if (!colon) break;
            const std::string what(colon + 1, std::strcspn(colon + 1, ","));
            if (lastNow >= 0 && lastNow < ms && now >= ms) {
                qb::Struct q;
                if (what == "sp") {
                    Vm::set(q, K("player_status"), Vm::makeKey(qbkey::key("player1_status")));
                    vm.spawn(K("show_star_power_ready"), q);
                } else {
                    Vm::set(q, K("player"), Vm::makeInt(1));
                    Vm::set(q, K("combo"), Vm::makeInt(std::atoi(what.c_str())));
                    vm.spawn(K("hud_show_note_streak_combo"), q);
                }
                SDL_Log("GD07_HUDMSG_AT: %s at %.0f ms", what.c_str(), now);
            }
            const char* comma = std::strchr(c, ',');
            if (!comma) break;
            c = comma + 1;
        }
        lastNow = now;
    }
    const int minStreak = int(Vm::number(vm.global(K("hot_start_min_streak")), 25));
    for (int p = 0; p < hudPlayers_; ++p) {
        const HudWidgets::Values& a = v[size_t(p)];
        const int run = a.streak, prev = msgRun_[size_t(p)];
        if (a.missedNote) msgMissed_[size_t(p)] = true;
        qb::Struct q;
        Vm::set(q, K("player"), Vm::makeInt(p + 1));
        if (!msgMissed_[size_t(p)] && prev < minStreak && run >= minStreak) {
            vm.spawn(K("hot_start_achieved"), q);
            ++messages_;
            SDL_Log("hud message: hot start, player %d (streak %d) at %.0f ms", p + 1, run, now);
        }
        int combo = 0;
        if (prev < 50 && run > 49) combo = 50;
        else if (prev > 50 && run % 100 < prev % 100 && run > prev) combo = run - run % 100;
        if (combo) {
            qb::Struct c = q;
            Vm::set(c, K("combo"), Vm::makeInt(combo));
            vm.spawn(K("hud_show_note_streak_combo"), c);
            ++messages_;
            SDL_Log("hud message: %d note streak, player %d at %.0f ms", combo, p + 1, now);
        }
        msgRun_[size_t(p)] = run;
        if (!a.spActive && a.starPower >= 50 && msgSp_[size_t(p)] < 50) {
            qb::Struct r;
            Vm::set(r, K("player_status"), Vm::makeKey(qbkey::key("player" + std::to_string(p + 1) + "_status")));
            vm.spawn(K("show_star_power_ready"), r);
            ++messages_;
            SDL_Log("hud message: Star Power ready, player %d at %.0f ms", p + 1, now);
        }
        msgSp_[size_t(p)] = a.starPower;
    }
}

void SongHooks::draw(Canvas& c, double nowMs) {
    // Not over the pause menu (its elements are drawn before these) [I: GH3's z order].
    if (!active_ || paused_) return;
    // disable_highway: the HUD containers at alpha 0 take their bolts and
    // sparks with them (a failed song's bolt stayed over the venue) [C script].
    if (song_ && song_->highwayHidden()) return;
    // The big bolts: sys_Big_Bolt01, 8 frames at 15 fps, additive (the
    // material's flip-book, render/highway2d's Star Power bolts), the frame's
    // size x the element's scale (star_power_bolt_scale), just centre bottom,
    // turned by its rot_angle [C script GuitarEvent_StarSequenceBonus; frame order I].
    constexpr uint32_t kBolt = 0x9D12571C;
    const gfx::TextureId id = tex_.find(kBolt);
    int bw = 1024, bh = 512;
    tex_.size(kBolt, bw, bh);
    for (const Bolt& b : bolts_) {
        const ui::Element* e = fe_.ui().find(b.id);
        float x = 0, y = 0;
        if (!e || !id.id || !elementPos(b.id, x, y)) continue;
        const int frame = int((nowMs - b.born) / 1000.0 * 15) % 8;
        const float u0 = float(frame) / 8, u1 = u0 + 1.0f / 8;
        const float w = float(bw) / 8 * e->sx, h = float(bh) * e->sy;
        const float a = e->rot * 3.14159265f / 180, cs = std::cos(a), sn = std::sin(a);
        const uint8_t al = uint8_t(std::clamp(e->alpha * float(e->rgba[3]), 0.0f, 255.0f));
        auto at = [&](float lx, float ly, float u, float v) {
            return Vertex{x + lx * cs - ly * sn, y + lx * sn + ly * cs, 0, u, v, e->rgba[0], e->rgba[1], e->rgba[2], al};
        };
        const Vertex A = at(-w / 2, -h, u0, 0), B = at(w / 2, -h, u1, 0), C = at(w / 2, 0, u1, 1), D = at(-w / 2, 0, u0, 1);
        const Vertex q[6] = {A, B, C, A, C, D};
        c.draw(q, 6, int(id.id), Blend::Add);
    }
    fx_.draw(c, tex_, nowMs);
}

void SongHooks::setPaused(bool paused) {
    if (!active_ || paused == paused_) return;
    paused_ = paused;
    for (auto& r : fe_.vm().runs())
        if (runs_.count(r->id)) r->paused = paused;
}

void SongHooks::end(bool killed) {
    if (!active_) return;
    SDL_Log("song hooks: %s%s", summary().c_str(), killed ? " (killed)" : "");
    // kill_gem_scroller: the song's scripts (id song_event_scripts and theirs),
    // the Star Power sound and the venue's busses off [C scripts
    // kill_gem_scroller, GuitarEvent_KillSong, GuitarEvent_ExitVenue].
    for (auto& r : fe_.vm().runs())
        if (runs_.count(r->id) || r->type == K("song_event_scripts")) r->finished = true;
    runs_.clear();
    fx_.clear();
    bolts_.clear();
    destroyProxies();
    // destroy_band_hud [C script].
    if (gh4Hud_ && fe_.ui().find(K("hud_root"))) {
        qb::Struct d;
        Vm::set(d, K("id"), Vm::makeKey(K("hud_root")));
        fe_.vm().run(K("DestroyScreenElement"), d);
    }
    hud_.clear();
    gh4Hud_ = hudShown_ = false;
    fe_.vm().run(K("GH_Star_Power_Verb_Off"), qb::Struct{});
    fe_.vm().run(K("GuitarEvent_ExitVenue"), qb::Struct{});
    mixer_.guitarFx().reset();
    mixer_.setGuitarPitch(0, 1), mixer_.setGuitarPitch(1, 1);
    active_ = false;
    song_ = nullptr;
}

std::string SongHooks::summary() const {
    auto list = [](const std::map<std::string, uint64_t>& m) {
        std::string s;
        for (const auto& [n, c] : m) s += (s.empty() ? "" : ", ") + n + " " + std::to_string(c);
        return s.empty() ? std::string("none") : s;
    };
    uint64_t sounds = 0;
    for (const auto& [n, c] : k_.sounds) sounds += c;
    return "events {" + list(k_.events) + "}; spawned {" + list(k_.spawned) + "}; event arrays {" + list(k_.arrays) + "} (" +
           std::to_string(k_.nativeSkipped) + " native); sounds " + std::to_string(sounds) + " {" + list(k_.sounds) + "}; buss effects " +
           std::to_string(k_.bussEffects) + ", buss params " + std::to_string(k_.bussParams) + ", 2D particle systems " +
           std::to_string(fx_.created) + " (" + std::to_string(fx_.particles) + " particles), native CFuncs absorbed " +
           std::to_string(k_.absorbed);
}

void SongHooks::addNatives() {
    Vm& vm = fe_.vm();
    // The CFuncs whose work the native judge has already done: they only
    // count here [C addresses; the native equivalents in game/player.cpp,
    // game/match.cpp, render/highway2d.cpp, audio/mixer.cpp].
    // CrowdIncrease / CrowdDecrease (0x8210FCC0 / 0x82110570: the health),
    // NoteFX (0x8211BAE8: the hit flame, render/highway2d), LaunchGemEvent
    // (0x8211A570: the gems' Star Power look), UpdateNixie (0x82106F20).
    // LaunchGemEvent event = e player = n: the event to the player's gems
    // (their Star Power look, the flicker: native in render/highway2d), not
    // to create_guitar_events' handlers: star_power_activate_and_drain
    // broadcasts star_power_on / star_power_off itself right after it
    // (BroadcastEvent Type = <event><player_text>), and flicker_on / _off
    // have no handler (guitar_events) [C scripts star_power_activate_and_drain,
    // flicker_gems; data guitar_events]. Sending it to the handlers here too
    // ran GuitarEvent_StarPowerOn / Off twice (the stage FX twice, the
    // Star Power sounds and camera twice).
    vm.addNative("LaunchGemEvent", [this](Vm&, ScriptRun&, qb::Struct& p) {
        const qb::Value* ev = Vm::param(p, K("event"));
        const int player = int(Vm::number(Vm::param(p, K("player")), 1));
        if (!ev || player < 1 || player > 2) return true;
        for (const char* e : {"star_power_on", "star_power_off", "flicker_on", "flicker_off"})
            if (ev->key == K(e)) ++k_.events[e];
        return true;
    });
    for (const char* n : {"CrowdIncrease", "CrowdDecrease", "NoteFX", "UpdateNixie"})
        vm.addNative(n, [this](Vm&, ScriptRun&, qb::Struct&) {
            ++k_.absorbed;
            return true;
        });
    // StarPowerOn player = n (0x8211DA70): the highway's Star Power colour and
    // containers (render/highway2d) and, in a one-player song,
    // do_starpower_camera (render/venue_camera's starPower) -- native.
    vm.addNative("StarPowerOn", [this](Vm&, ScriptRun&, qb::Struct&) {
        ++k_.absorbed;
        return true;
    });
    // GuitarEvent_HitNotes_CFunc (0x82110D98): guitar_volume = 100 (not for
    // the online player 2), the health of a note without a sustain
    // (0x8210F6A0: the judge's) and the buttons' pixels (render/highway2d);
    // true -> the script's UpdateGuitarVolume (the mixer's unmute is native).
    vm.addNative("GuitarEvent_HitNotes_CFunc", [this](Vm& v, ScriptRun&, qb::Struct& p) {
        ++k_.absorbed;
        const qb::Value* ps = Vm::param(p, K("player_status"));
        const uint32_t name = ps ? keyOf(ps) : 0;
        if (const qb::Value* cur = name ? v.global(name) : nullptr; cur && cur->st) {
            qb::Value nv = *cur;
            nv.st = std::make_shared<qb::Struct>(*cur->st);
            Vm::set(*nv.st, K("guitar_volume"), Vm::makeInt(100));
            v.setGlobal(name, nv);
        }
        return true;
    });
    // InputArrayGetElement name = <input_array<p>> index = n -> gem_array:
    // the note's entry [time, len green .. orange, hopo, next_time]
    // (buildInputArray). GuitarEvent_StarSequenceBonus reads the phrase's
    // last note's frets from it; without it no Star Power award bolt or
    // particle was made [C scripts GuitarEvent_StarSequenceBonus,
    // GuitarEvent_HitNotes] (#272).
    vm.addNative("InputArrayGetElement", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        if (gemmat::hwfxLegacy() || run.frames.empty()) return true;
        const qb::Value* n = Vm::param(p, K("name"));
        const qb::Value* a = n && (n->type == qb::Type::Key || n->type == qb::Type::KeyPtr) ? v.global(n->key) : n;
        const int i = int(Vm::number(Vm::param(p, K("index")), -1));
        if (!a || a->type != qb::Type::Array || !a->arr || i < 0 || size_t(i) >= a->arr->values.size()) return true;
        if (!run.frames.back().locals) run.frames.back().locals = std::make_shared<qb::Struct>();
        Vm::set(*run.frames.back().locals, K("gem_array"), a->arr->values[size_t(i)]);
        return true;
    });
    // Create2DParticleSystem / Destroy2DParticleSystem [C 0x8210EEB8, 0x8211AA28].
    vm.addNative("Create2DParticleSystem", [this](Vm&, ScriptRun&, qb::Struct& p) {
        fx_.create(p, nowMs_);
        return true;
    });
    vm.addNative("Destroy2DParticleSystem", [this](Vm&, ScriptRun&, qb::Struct& p) {
        const qb::Value* id = Vm::param(p, K("id"));
        if (id) fx_.destroy(keyOf(id), Vm::flag(p, K("kill_when_empty")));
        return true;
    });
    // WhammyFXOn / WhammyFXOff {song array_entry player_status pattern ...}
    // (0x8211C1A0 / 0x8211C390): per fret of the pattern with a sustain,
    // 0x8211BE98 makes the sprite fx_whammy_<c><p> (sys_whammy_hold01: drawn by
    // render/highway2d) and a spark system fx_whammy_<c><p>_particle (the
    // DAT_829193C8 ids) 20 px above the fret's button (button_up_models.<color>
    // .pos_2d, left_pos_2d when lefty) in gem_container<p>, with
    // whammy_particle_params (read by 0x8210D258) [C].
    auto whammy = [this](Vm& v, qb::Struct& p, bool on) {
        const uint32_t ps = keyOf(Vm::param(p, K("player_status")));
        const qb::Value* st = v.global(ps);
        if (!st || !st->st) return true;
        const qb::Value* text = v.globals().field(*st->st, K("Text"));
        const std::string pt = text ? text->str : "p1";
        const int pattern = int(Vm::number(Vm::param(p, K("pattern")), 0));
        const bool lefty = Vm::number(v.globals().field(*st->st, K("lefthanded_button_ups")), 0) != 0;
        const qb::Value* models = v.global(K("button_up_models"));
        const qb::Value* params = v.global(K("whammy_particle_params"));
        for (int l = 0; l < 5; ++l) {
            if (!(pattern & (0x10000 >> (4 * l)))) continue;
            const uint32_t id = K(std::string("fx_whammy_") + kColors[l][0] + pt + "_particle");
            if (!on) {
                fx_.destroy(id, true);
                continue;
            }
            qb::Struct c;
            if (params && params->st) c = *params->st;
            Vm::set(c, K("id"), Vm::makeKey(id));
            Vm::set(c, K("parent"), Vm::makeKey(K("gem_container" + pt)));
            // GHWT: one struct per player (an array) [C data] (#272).
            const int pi = int(Vm::number(v.globals().field(*st->st, K("player")), 1)) - 1;
            const qb::Value* mp = !gemmat::hwfxLegacy() && models && models->type == qb::Type::Array && models->arr && pi >= 0 && size_t(pi) < models->arr->values.size()
                                      ? &models->arr->values[size_t(pi)]
                                      : models;
            if (mp && mp->st)
                if (const qb::Value* m = v.globals().field(*mp->st, K(kColors[l])); m && m->st)
                    if (const qb::Value* pos = v.globals().field(*m->st, K(lefty ? "left_pos_2d" : "pos_2d"))) {
                        qb::Value at = *pos;
                        if (at.type == qb::Type::Pair) at.f[1] -= 20;  // f2 - 20 [C 0x8211C0AC]
                        Vm::set(c, K("pos"), at);
                    }
            fx_.create(c, nowMs_);
        }
        return true;
    };
    vm.addNative("WhammyFXOn", [whammy](Vm& v, ScriptRun&, qb::Struct& p) { return whammy(v, p, true); });
    vm.addNative("WhammyFXOff", [whammy](Vm& v, ScriptRun&, qb::Struct& p) { return whammy(v, p, false); });
    vm.addNative("WhammyFXOffAll", [this](Vm& v, ScriptRun&, qb::Struct& p) {
        const qb::Value* st = v.global(keyOf(Vm::param(p, K("player_status"))));
        const qb::Value* text = st && st->st ? v.globals().field(*st->st, K("Text")) : nullptr;
        for (const char* c : kColors) fx_.destroy(K(std::string("fx_whammy_") + c[0] + (text ? text->str : "p1") + "_particle"), true);
        return true;
    });
    // SetNewWhammyValue {value time_remaining player_status player} /
    // SetAllWhammyValues {value player} (0x821056F8, 0x82105918): the
    // player's sustain tail wibble (render/highway2d.h) [C].
    vm.addNative("SetNewWhammyValue", [this](Vm& v, ScriptRun&, qb::Struct& p) {
        if (!song_) return true;
        const int pl = int(Vm::number(Vm::param(p, K("player")), 1)) - 1;
        song_->highwayOf(pl).setNewWhammyValue(Vm::number(Vm::param(p, K("value")), 1), Vm::number(Vm::param(p, K("time_remaining")), 0),
                                               wibbleSpeed(v));
        return true;
    });
    vm.addNative("SetAllWhammyValues", [this](Vm&, ScriptRun&, qb::Struct& p) {
        if (!song_) return true;
        const int pl = int(Vm::number(Vm::param(p, K("player")), 1)) - 1;
        song_->highwayOf(pl).setAllWhammyValues(Vm::number(Vm::param(p, K("value")), 1));
        return true;
    });
    // setsoundbusseffects effect = {effect name params} | effect = $<global>
    // [time = s]: the guitar buss's GuitarEcho1 / GuitarReverb1 drive
    // audio/guitar_fx; the crowd buss's CrowdEcho1 / InGameReverb1 are kept
    // (the port's sound effects are not on busses) [C scripts GH_Star_Power_Verb_On, GuitarEvent_EnterVenue].
    vm.addNative("setsoundbusseffects", [this](Vm& v, ScriptRun&, qb::Struct& p) {
        const qb::Value* e = Vm::param(p, K("effect"));
        if (e && (e->type == qb::Type::Key || e->type == qb::Type::KeyPtr)) e = v.global(e->key);
        if (!e || !e->st) return true;
        ++k_.bussEffects;
        const qb::Struct& es = *e->st;
        const uint32_t name = keyOf(v.globals().field(es, K("name")));
        GuitarFx::Params gp = mixer_.guitarFx().params();
        auto num = [&](const char* n, float& out) {
            if (const qb::Value* x = v.globals().field(es, K(n)); x && (x->type == qb::Type::Int || x->type == qb::Type::Float)) out = x->number();
        };
        if (name == K("Guitar1PitchShift") || name == K("Guitar2PitchShift")) {
            float pitch = 1;
            num("pitch", pitch);
            mixer_.setGuitarPitch(name == K("Guitar1PitchShift") ? 0 : 1, pitch);
            return true;
        }
        if (name == K("GuitarEcho1")) {
            num("delay", gp.echoDelayMs), num("DecayRatio", gp.echoDecay), num("Drymix", gp.echoDry), num("Wetmix", gp.echoWet);
        } else if (name == K("GuitarReverb1")) {
            num("ReverbLevel", gp.reverbLevelMb), num("ReflectionsLevel", gp.reflectionsLevelMb), num("DecayTime", gp.decayTime);
            num("ReflectionsDelay", gp.reflectionsDelay), num("ReverbDelay", gp.reverbDelay);
        } else {
            return true;
        }
        mixer_.guitarFx().set(gp, Vm::number(Vm::param(p, K("time")), 0));
        return true;
    });
    // SetSoundBussParams {<BussSet> time = s}: Right_Notes_Player1's vol (dB)
    // is the guitar buss's volume (Star_Power_BussSet -2) [C data]; the
    // others are not modelled. PushSoundBussParams / PopSoundBussParams keep
    // a stack of it [C 0x8227CE58, 0x8227D368].
    vm.addNative("SetSoundBussParams", [this](Vm& v, ScriptRun&, qb::Struct& p) {
        ++k_.bussParams;
        applySoundBussParams(v, p);  // the busses (audio/sound_buss.h)
        static const uint32_t band = K("Band_Balance"), guitar = K("Guitar_Balance");
        for (const qb::Item& it : p.items) {
            // A song's end (songOutro): Band_Balance / Guitar_Balance's vol (dB)
            // and pitch (semitones), Failed_Song_Pitch_Down's -20 / -8 in 3 s,
            // end_song's reset [C scripts Failed_Song_Pitch_Down, end_song];
            // during the song the port's track volumes stand for preload_song's
            // Band_Balance levels [I].
            if ((it.name == band || it.name == guitar) && it.value.type == qb::Type::Struct && it.value.st && fe_.songOutro) {
                const float vol = Vm::number(it.value.st->find(K("vol")), 0), pitch = Vm::number(it.value.st->find(K("pitch")), 0);
                mixer_.setBuss(it.name == guitar, vol, pitch, Vm::number(Vm::param(p, K("time")), 0));
                continue;
            }
            const qb::Value* val = &it.value;
            if (it.name == 0 && (val->type == qb::Type::Key || val->type == qb::Type::KeyPtr)) val = v.global(val->key);
            if (!val || val->type != qb::Type::Struct || !val->st) continue;
            if (const qb::Value* rn = v.globals().field(*val->st, K("Right_Notes_Player1")); rn && rn->st)
                if (const qb::Value* vol = rn->st->find(K("vol"))) {
                    GuitarFx::Params gp = mixer_.guitarFx().params();
                    gp.bussDb = vol->number();
                    mixer_.guitarFx().set(gp, Vm::number(Vm::param(p, K("time")), 0));
                }
        }
        return true;
    });
    vm.addNative("PushSoundBussParams", [this](Vm&, ScriptRun&, qb::Struct&) {
        pushedBuss_.push_back({mixer_.guitarFx().params().bussDb, 0});
        soundBusses().push();
        return true;
    });
    vm.addNative("PopSoundBussParams", [this](Vm&, ScriptRun&, qb::Struct&) {
        if (pushedBuss_.empty()) return true;
        soundBusses().pop();
        GuitarFx::Params gp = mixer_.guitarFx().params();
        gp.bussDb = pushedBuss_.back().first;
        pushedBuss_.pop_back();
        mixer_.guitarFx().set(gp, 0.1f);
        return true;
    });
    // get_song_tempo_cfunc -> beat_duration (ms): the beat at the song's
    // time [C 0x82108B00; I: the fretbar interval there].
    vm.addNative("get_song_tempo_cfunc", [this](Vm&, ScriptRun& run, qb::Struct&) {
        float beat = 500;
        if (song_) beat = song_->match().track(0).beatAt(float(nowMs_));
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("beat_duration"), Vm::makeFloat(beat));
        return true;
    });
    // GetSongTime -> songtime (s) [C 0x822710F0].
    vm.addNative("GetSongTime", [this](Vm&, ScriptRun& run, qb::Struct&) {
        fe_.syncSongClock();
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("songtime"), Vm::makeFloat(float(fe_.songClockMs / 1000.0)));
        return true;
    });
    // GetStrumPattern entry = n song = <input array> -> strum: the frets of
    // that entry as a pattern [C 0x82106698].
    vm.addNative("GetStrumPattern", [](Vm& v, ScriptRun& run, qb::Struct& p) {
        const int entry = int(Vm::number(Vm::param(p, K("entry")), 0));
        const qb::Value* a = v.global(keyOf(Vm::param(p, K("song"))));
        int32_t strum = 0;
        if (a && a->arr && entry >= 0 && size_t(entry) < a->arr->values.size() && a->arr->values[size_t(entry)].arr) {
            const auto& e = a->arr->values[size_t(entry)].arr->values;
            for (int l = 0; l < 5 && size_t(l + 1) < e.size(); ++l)
                if (e[size_t(l + 1)].number() > 0) strum |= 0x10000 >> (4 * l);
        }
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("strum"), Vm::makeInt(strum));
        return true;
    });
    // KillPulsateStarPowerBulbs: the meter's bulbs are render/hud2d's (native).
    vm.addNative("KillPulsateStarPowerBulbs", [this](Vm&, ScriptRun&, qb::Struct&) {
        ++k_.absorbed;
        return true;
    });
    // SafeGetUniqueCompositeObjectID / GetUniqueCompositeObjectID preferredid = x -> uniqueid = x [I].
    vm.addNative("GetUniqueCompositeObjectID", [](Vm&, ScriptRun& run, qb::Struct& p) {
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("uniqueid"), Vm::makeKey(keyOf(Vm::param(p, K("preferredid")))));
        return true;
    });
    // StopStream: a won song's end (play_outro -> end_song at the songwon
    // transition's start): the song's streams stop, its clock runs on [C
    // scripts play_outro, end_song]; elsewhere the song's streams stop with
    // the song's audio.
    vm.addNative("StopStream", [this](Vm&, ScriptRun&, qb::Struct&) {
        if (fe_.songOutro) mixer_.silence();
        return true;
    });
    vm.addNative("SafeGetUniqueCompositeObjectID", [](Vm&, ScriptRun& run, qb::Struct& p) {
        if (qb::Struct* l = locals(run)) Vm::set(*l, K("uniqueid"), Vm::makeKey(keyOf(Vm::param(p, K("preferredid")))));
        return true;
    });
    // The 3D effects the song scripts ask for that need the venue / band /
    // crowd renderers' support (render/particles, render/crowd): counted, not
    // drawn yet -- Crowd_PlayAnim (the crowd's
    // Star Power anim), EngineWind, LightShow_SetTime from <song>_lightshow.
    // The song's teardown and setup calls for systems the port runs natively
    // [C scripts]: destroy_cameracuts / notemap_deinit ClearNoteMappings (the
    // camera cuts and note maps are render/venue_camera's, rebuilt per song),
    // LightShow_Shutdown's LightShow_SetActive / SetMapping (render/venue_lights,
    // made per song), end_song's StopStream (the song's streams stop with the
    // song's audio), destroy_highway_prepass's RemovePrepassViewport and
    // disable_bg_viewport's SetActiveCamera (the port draws one view),
    // destroy_crowd_models' ClearCrowdModelCams (render/crowd).
    for (const char* n : {"ClearNoteMappings", "LightShow_SetActive", "LightShow_SetMapping", "RemovePrepassViewport",
                          "SetActiveCamera", "ClearCrowdModelCams"})
        vm.addNative(n, [](Vm&, ScriptRun&, qb::Struct&) { return true; });
    // (CreateParticleSystem / _fast and DestroyParticlesByGroupID are App's,
    // on the venue's particles: addVenueScriptCalls.)
    for (const char* n : {"Crowd_PlayAnim", "LightShow_SetTime"})
        vm.addNative(n, [this, n](Vm&, ScriptRun&, qb::Struct&) {
            ++k_.spawned[std::string("(3D) ") + n];
            return true;
        });
}
