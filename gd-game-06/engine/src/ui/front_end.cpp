// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "ui/front_end.h"

#include "audio/sound_buss.h"

#include <SDL3/SDL_log.h>

#include "data/qbkey.h"

#include <algorithm>
#include <iterator>
#include <string>
#include "render/canvas.h"
#include "script/globals.h"
#include "script/natives_core.h"
#include "game/save.h"
#include "script/natives_misc.h"
#include "ui/glitches.h"
#include "ui/menu_scene.h"
#include "ui/natives_game.h"
#include "ui/natives_sound.h"

namespace {
constexpr double kStepMs = 1000.0 / 60.0;
}

FrontEnd::FrontEnd(const Disc& disc, Globals& globals, TextureCache& textures, gfx::RenderDevice& device)
    : disc_(disc), globals_(globals) {
    vm_ = std::make_unique<qs::Vm>(globals_);
    qs::addCoreNatives(*vm_);
    addMiscNatives(*vm_);
    ui_ = std::make_unique<ui::UiSystem>(*vm_, disc_, textures, device);
    ui_->addNatives();
    addGameNatives(*this, disc_, textures);
    flow.saveExists = save::exists();
    addFlowNatives(*vm_, flow);
    installGlitchesStore(*vm_);
    std::string err;
    if (!sfx.open(err)) SDL_Log("sfx: %s", err.c_str());
    sfx.addPak(disc_, "DATA/COMPRESSED/ZONES/global_sfx.pak.xen");
    sfx.addFsb(disc_, "DATA/STREAMS/streamall.fsb.xen", "DATA/STREAMS/streamall.dat.xen");
    addSoundNatives(*vm_, sfx, disc_);
    ui_->addMovieNatives();  // after the game natives' movie stubs
    scene_ = std::make_unique<MenuScene>(disc_, globals_, *vm_, *ui_);
    scene_->addNatives();  // after the flow natives' stubs (PlayIGCCam, KillCamAnim)
}

void FrontEnd::setZone(uint32_t zone) {
    if (scene_) scene_->setZone(zone);
}

FrontEnd::~FrontEnd() {
    // GD06_UISTATS=1: where the front end stood (scripts running, elements).
    if (const char* d = SDL_getenv("GD06_UIDUMP"); d && *d && *d != '0') ui_->dump();
    if (const char* v = SDL_getenv("GD06_UISTATS"); v && *v && *v != '0') {
        const auto& st = ui_->stats();
        SDL_Log("ui: %llu elements (%llu created, %llu destroyed), %llu events, %llu handlers, %llu sprites / %llu texts drawn, "
                "%llu missing textures",
                (unsigned long long)ui_->count(), (unsigned long long)st.created, (unsigned long long)st.destroyed, (unsigned long long)st.events,
                (unsigned long long)st.handlersRun, (unsigned long long)st.spritesDrawn, (unsigned long long)st.textDrawn,
                (unsigned long long)st.missingTextures);
        for (auto& r : vm_->runs()) {
            std::string stack;
            for (auto& f : r->frames) stack += " > " + qbkey::name(f.code->name) + "@" + std::to_string(f.pc);
            SDL_Log("ui: running %s%s (wait %d frames, until %.0f, waitFor %d)", qbkey::name(r->name).c_str(), stack.c_str(), r->waitFrames,
                    r->waitUntilMs, r->waitFor ? 1 : 0);
        }
    }
}

bool FrontEnd::start() { return vm_->run(qbkey::key("guitar_startup"), qb::Struct{}); }

void FrontEnd::handle(const InputEvent& e) {
    // The held frets as GH3's patterns (green 0x10000 .. orange 0x1) for GetHeldPattern.
    if (isFret(e.action)) {
        const uint32_t bit = 0x10000u >> (4 * fretOf(e.action));
        heldPattern = e.down ? (heldPattern | bit) : (heldPattern & ~bit);
    }
    if (!e.down) return;
    {
        // The button's name in the scripts (start, x = A, circle = B,
        // triangle = Y, square = X): the guitar's green is A, red B, yellow
        // Y, blue X; the keyboard's Enter (Confirm) is A [I: the port's mapping].
        uint32_t bit = Pad::kOther;
        switch (e.action) {
        case Action::Start: bit = Pad::kStart; break;
        case Action::Confirm:
        case Action::Fret0: bit = Pad::kX; break;
        case Action::Back:
        case Action::Fret1: bit = Pad::kCircle; break;
        case Action::Fret2: bit = Pad::kTriangle; break;
        case Action::Fret3: bit = Pad::kSquare; break;
        default: break;
        }
        const int d = std::clamp(e.player, 0, 7);
        pad.pendingMakes[d] |= bit;
        ++pad.pendingCount, pad.pendingDevice = d;
    }
    const char* ev = nullptr;
    switch (e.action) {
    case Action::Up: ev = "pad_up"; break;
    case Action::Down: ev = "pad_down"; break;
    case Action::Left: ev = "pad_left"; break;
    case Action::Right: ev = "pad_right"; break;
    // The keyboard's Enter (Start, bound) is select in the menus and Start on
    // a text entry, where it finishes the name, as in gd02 / gd03 (the
    // owner's rule: Enter is Start; GH3's menus select with pad_choose only,
    // their pad_start shows a gamercard) [C scripts; UiSystem::startFinishesEntry].
    case Action::Confirm: ev = e.enterKey && ui_->startFinishesEntry(e.player) ? "pad_start" : "pad_choose"; break;
    case Action::Back: ev = "pad_back"; break;
    case Action::Start: ev = "pad_start"; break;
    case Action::Fret0: ev = "pad_choose"; break;  // green [I: GH3's button mapping, docs/ui.md]
    case Action::Fret1: ev = "pad_back"; break;    // red
    // Yellow / blue / orange: the 360 guitar's Y / X / LB, which xenon_pad
    // makes pad_option2 / pad_option / pad_l1 (the set list's SETLIST /
    // BONUS / DOWNLOADS tabs: setlist_event_handlers, setlist_show_helperbar's
    // \b6 \b7 \b8) [C data menubuttonremap.qb; I: only these three of the
    // events each button raises (pad_square, pad_space, ... have no menu
    // handler outside debug and online menus)]. GD06-090.
    case Action::Fret2: ev = "pad_option2"; break;
    case Action::Fret3: ev = "pad_option"; break;
    case Action::Fret4: ev = "pad_l1"; break;
    default: break;
    }
    if (ev) ui_->padEvent(qbkey::key(ev), e.player);
}

bool FrontEnd::typeBandName(char c) {
    // GH2 (gd02, GD02-085) takes typed letters on its text entry; GH3's
    // console band name only knows the letter picker: up / down walk
    // default_band_characters (change_character_up / _down set
    // new_band_flashing_index and new_band_flashing_char), green commits
    // the flashing one and moves on (band_advance_pointer) [C scripts
    // menu_enter_band_name.qb]. A typed key does exactly that with the
    // key's letter, so the name, its sounds, the 18-letter limit and the
    // BACK / ACCEPT that follow are the game's own (W12F-04, #170).
    if (songPlaying || songOutro) return false;
    const uint32_t marker = qbkey::key("ebn_marker");
    const ui::Element* m = ui_->find(marker);
    if (!m || !m->focused) return false;
    const qb::Value* full = vm_->global(qbkey::key("ebn_reached_max_chars"));
    if (full && full->number() != 0) return true;  // as the picker: the name is full
    const qb::Value* chars = vm_->global(qbkey::key("default_band_characters"));
    if (!chars || !chars->arr) return false;
    for (size_t i = 0; i < chars->arr->values.size(); ++i) {
        const qb::Value& v = chars->arr->values[i];
        if (v.str.size() != 1 || v.str[0] != c) continue;
        vm_->setGlobal(qbkey::key("new_band_flashing_index"), qs::Vm::makeInt(int(i)));
        vm_->setGlobal(qbkey::key("new_band_flashing_char"), v);
        const qb::Value* pc = vm_->global(qbkey::key("primary_controller"));
        ui_->padEvent(qbkey::key("pad_choose"), pc ? int(pc->number()) : 0);
        return true;
    }
    return true;  // a key the name has no letter for: nothing, as on GH2
}

bool FrontEnd::attractMode() const {
    const qb::Value* a = vm_->global(qbkey::key("is_attract_mode"));
    return a && a->type == qb::Type::Int && a->i == 1;
}

void FrontEnd::startPressed(int device) {
    // Start in a song: GH3's gh3_start_pressed (the pause menu's flow action)
    // with the controller that pressed it, as the start key binding passes
    // it: device_num -1 makes the pause menu's device -1, which is no
    // player's, so create_pause_menu hid OPTIONS (dont_show_options) [C
    // scripts guitar_pause.qb gh3_start_pressed, menu_pause.qb create_pause_menu].
    if (device < 0) {
        const qb::Value* p1 = vm_->global(qbkey::key("player1_status"));
        const qb::Value* c = p1 && p1->st ? qs::Vm::param(*p1->st, qbkey::key("controller")) : nullptr;
        device = c ? int(c->number()) : 0;
    }
    qb::Struct p;
    qs::Vm::set(p, qbkey::key("device_num"), qs::Vm::makeInt(device));
    vm_->spawn(qbkey::key("gh3_start_pressed"), p);
}

void FrontEnd::songEnded(const SongResult& r) {
    songPlaying = false;
    lastSongResult = r;
    using qs::Vm;
    // playerN_status as GH3's gem scroller leaves it [C data: the fields
    // GuitarEvent_SongWon_Spawned, Progression_SongWon and the newspaper
    // read]. stars: GH3's Progression_SongWon computes them from score and
    // base_score [C script; agents/scratch/stars_spec.md].
    auto fill = [&](const char* name, const SongResultPlayer& p, int finalBlow, int cards) {
        const uint32_t ps = qbkey::key(name);
        const qb::Value* cur = vm_->global(ps);
        if (!cur || !cur->st) return;
        qb::Value v = *cur;
        v.st = std::make_shared<qb::Struct>(*cur->st);
        Vm::set(*v.st, qbkey::key("score"), Vm::makeFloat(float(p.score)));
        Vm::set(*v.st, qbkey::key("notes_hit"), Vm::makeInt(p.notesHit));
        Vm::set(*v.st, qbkey::key("total_notes"), Vm::makeInt(p.totalNotes));
        Vm::set(*v.st, qbkey::key("max_notes"), Vm::makeInt(p.maxNotes));
        Vm::set(*v.st, qbkey::key("best_run"), Vm::makeInt(p.bestRun));
        Vm::set(*v.st, qbkey::key("base_score"), Vm::makeFloat(float(p.baseScore)));
        Vm::set(*v.st, qbkey::key("sp_phrases_hit"), Vm::makeInt(p.phrasesHit));
        Vm::set(*v.st, qbkey::key("sp_phrases_total"), Vm::makeInt(p.phrasesTotal));
        Vm::set(*v.st, qbkey::key("current_health"), Vm::makeFloat(p.health));
        Vm::set(*v.st, qbkey::key("star_power_amount"), Vm::makeFloat(p.starPower));
        if (r.twoPlayers) {
            Vm::set(*v.st, qbkey::key("final_blow_powerup"), Vm::makeInt(finalBlow));
            Vm::set(*v.st, qbkey::key("current_num_powerups"), Vm::makeInt(cards));
        }
        vm_->setGlobal(ps, v);
    };
    SongResultPlayer p1;
    p1.score = r.score, p1.notesHit = r.notesHit, p1.totalNotes = r.totalNotes, p1.bestRun = r.bestRun, p1.phrasesHit = r.phrasesHit;
    p1.phrasesTotal = r.phrasesTotal, p1.baseScore = r.baseScore, p1.health = r.health, p1.starPower = r.starPower, p1.maxNotes = r.maxNotes;
    fill("player1_status", p1, r.finalBlow[0], int(r.cards[0].size()));
    if (r.twoPlayers) {
        fill("player2_status", r.p2, r.finalBlow[1], int(r.cards[1].size()));
        // The hands (current_powerups_p1 / _p2, three slots) [C data guitar_battle.qb].
        for (int p = 0; p < 2; ++p) {
            qb::Value a;
            a.type = qb::Type::Array;
            a.arr = std::make_shared<qb::Array>();
            for (size_t i = 0; i < 3; ++i) a.arr->values.push_back(Vm::makeInt(i < r.cards[size_t(p)].size() ? r.cards[size_t(p)][i] : 0));
            vm_->setGlobal(qbkey::key(p ? "current_powerups_p2" : "current_powerups_p1"), a);
        }
    }
    // GH3's own end of song: You Rock / Song Failed, progression (scores,
    // stars, unlocks, encores, bosses), then the flow's action [C scripts
    // GuitarEvent_SongWon / GuitarEvent_SongFailed]. A battle KO goes the
    // way the C code sends it, song_failed (the script then calls
    // GuitarEvent_SongWon battle_win = 1); a battle at the song's end,
    // SongWon (sudden death) [C 0x8210FD18, GuitarEvent_SongFailed].
    vm_->spawn(qbkey::key(r.won && !r.battleKo ? "GuitarEvent_SongWon" : "GuitarEvent_SongFailed"), qb::Struct{});
}

double FrontEnd::deltaMs(double wallMs) {
    if (wallMs < 0 || wallMs > 100 * kStepMs) wallMs = kStepMs;
    return std::min(wallMs, 4 * kStepMs);
}

void FrontEnd::frame(Canvas& c, double wallMs) {
    update(wallMs);
    draw(c);
}

void FrontEnd::draw(Canvas& c) {
    if (!songPlaying && !songOutro) scene_->draw(c);
    ui_->draw(c);
}

void FrontEnd::update(double wallMs) {
    const double busDt = wallMs < 0 ? 0 : wallMs;
    soundBusses().update(busDt);  // the busses' fades (SetSoundBussParams time = s)
    sfx.update();
    if (!songPlaying && !songOutro && !flow.paused) songClockMs += busDt;

    // The Glitches, once the boot has loaded or created the save (the first main menu).
    if (!glitchesDone_) {
        const qb::Value* a = vm_->global(qbkey::key("ui_flow_manager_state"));
        if (a && a->arr && !a->arr->values.empty() && a->arr->values[0].key == qbkey::key("main_menu_fs")) {
            glitchesDone_ = true, (SDL_getenv("GD06_NO_GLITCHES") ? false : ensureGlitches(*vm_));  // (development aid: off)
            // Enhanced > CHEATS > Unlock Everything (issue #94): when on, run
            // GH3's unlock-everything cheat once the save is in place. A later
            // toggle is handled live by App::applyEnhanced.
            if (qs::Vm::unlockAllCheat) unlockEverything(*vm_);
        }
    }
    // GD06_CAREER_FORCE (development aid): the career's progress set on the
    // character hub, before the venue select is built (forceCareer).
    if (!careerForced_ && SDL_getenv("GD06_CAREER_FORCE") && flowState() == "career_character_hub_fs") {
        careerForced_ = true;
        forceCareer(SDL_getenv("GD06_CAREER_FORCE"));
    }
    // During a song GH3's scripts keep running (the attract mode's input
    // check, the end-of-song events) and their elements draw over it [C: one VM].
    scene_->setSuspended(songPlaying || songOutro);  // the menus' characters wait while the song's band plays
    // One pass per displayed frame (boot.md 4.5): this frame's new presses,
    // then the scripts with the delta time (4.6) x the slow-motion factor.
    // The slow motion is the scripts' SetSlomo alone: the song start's 0.001
    // then current_speedfactor (natives_game, App), and the practice end's
    // 1.0 (gameplay-guitar.md 6).
    std::copy(std::begin(pad.pendingMakes), std::end(pad.pendingMakes), std::begin(pad.makes));
    std::fill(std::begin(pad.pendingMakes), std::end(pad.pendingMakes), 0u);
    pad.count = pad.pendingCount, pad.pendingCount = 0;
    if (pad.pendingDevice >= 0) pad.device = pad.pendingDevice, pad.pendingDevice = -1;
    const double trueDt = firstFrame_ ? kStepMs : deltaMs(wallMs);
    firstFrame_ = false;
    const float slomo = vm_->slomo();
    const double dt = trueDt * double(slomo);
    lastFrame = {wallMs, dt, trueDt, slomo};
    ui_->advanceMovies(trueDt);
    vm_->update(dt, trueDt);
    ui_->stepPhysics(dt);  // the You Rock! bodies: the delta after the slow motion (screens.md 7.2)
    ui_->update(trueDt);
    scene_->update(trueDt);
}

std::string FrontEnd::flowState() const {
    const qb::Value* a = vm_->global(qbkey::key("ui_flow_manager_state"));
    if (!a || a->type != qb::Type::Array || !a->arr || a->arr->values.empty()) return "";
    return qbkey::name(a->arr->values[0].key);
}

void FrontEnd::soundEvent(const char* event) {
    qb::Struct p;
    qs::Vm::set(p, qbkey::key("event"), qs::Vm::makeKey(qbkey::key(event)));
    vm_->run(qbkey::key("SoundEvent"), p);
}

// GD06_CAREER_FORCE=<what>[:<tier>] (development aid, #213): reaching the
// career's Aerosmith and encore transitions takes real 3-star wins of a whole
// tier. This writes the stars a run of wins would have written and lets the
// disc's own progression atoms (UpdateAtoms Progression: the tier unlocks,
// Progression_TierAerosmithUnlock, _TierEncoreUnlock ...) do the rest, on
// the character hub, before the venue select is built [C scripts
// guitar_progression.qb; S: research cutscenes_r11 Q1.1]:
//   every tier before <tier> (default 1): all its songs won (5 stars);
//   aerosmith: the tier's first opening act won, so winning the second plays
//              PREAEROSMITH, the AEROSMITH! screen and aerosmith_entrance;
//   encore:    both opening acts won (Aerosmith's set unlocked), so the next
//              won song (songs[2] plays aerosmith_entrance) unlocks the
//              encore on Medium: preencore, ENCORE! and ENCORE;
//   encoresong: every song but the encore won: the encore is on the setlist
//              (picked there it plays ENCORE).
// The transition and movie flags the atoms set on the way are cleared.
void FrontEnd::forceCareer(const char* what) {
    using qs::Vm;
    std::string w = what ? what : "";
    int tier = 1;
    if (const size_t c = w.find(':'); c != std::string::npos) tier = std::max(1, std::atoi(w.c_str() + c + 1)), w.resize(c);
    const qb::Value* cs = vm_->global(qbkey::key("GH3_Career_Songs"));
    if (!cs || !cs->st) return SDL_Log("career force: no GH3_Career_Songs");
    auto songsOf = [&](int t) -> int {
        const qb::Value* tv = vm_->globals().field(*cs->st, qbkey::key("tier" + std::to_string(t)));
        const qb::Value* sv = tv && tv->st ? vm_->globals().field(*tv->st, qbkey::key("songs")) : nullptr;
        return sv && sv->arr ? int(sv->arr->values.size()) : 0;
    };
    auto win = [&](int t, int song) {
        qb::Struct p;
        qb::Item tag;
        tag.value = Vm::makeKey(qbkey::key("career_song" + std::to_string(song) + "_tier" + std::to_string(t)));
        p.items.push_back(tag);
        qb::Value params;
        params.type = qb::Type::Struct;
        params.st = std::make_shared<qb::Struct>();
        Vm::set(*params.st, qbkey::key("stars"), Vm::makeInt(5));
        Vm::set(*params.st, qbkey::key("unlocked"), Vm::makeInt(1));
        Vm::set(p, qbkey::key("params"), params);
        vm_->run(qbkey::key("SetGlobalTags"), p);
    };
    auto atoms = [&] {
        qb::Struct p;
        Vm::set(p, qbkey::key("name"), Vm::makeKey(qbkey::key("Progression")));
        for (int i = 0; i < 8; ++i) vm_->run(qbkey::key("UpdateAtoms"), p);
    };
    for (int t = 1; t < tier; ++t) {
        for (int s = 1, n = songsOf(t); s <= n; ++s) win(t, s);
        atoms();
    }
    const int n = songsOf(tier);
    const int upto = w == "aerosmith" ? 1 : w == "encore" ? 2 : w == "encoresong" ? n - 1 : 0;
    for (int s = 1; s <= upto; ++s) win(tier, s);
    atoms();
    vm_->setGlobal(qbkey::key("current_transition"), Vm::makeKey(qbkey::key("none")));
    vm_->setGlobal(qbkey::key("progression_play_completion_movie"), Vm::makeInt(0));
    vm_->setGlobal(qbkey::key("progression_unlock_tier_last_song"), Vm::makeInt(0));
    SDL_Log("career force: %s, tier %d (%d of %d songs won)", w.c_str(), tier, upto, n);
}
