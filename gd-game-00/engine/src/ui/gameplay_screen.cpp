// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Playing a song: the tilted, see-through highway (res/highway), the notes
// (res/notes, res/drums) standing on it, the rules (game/rules.*: Guitar Hero
// III guitar / bass, Rock Band 1 drums), the HUD (score, multiplier, Star
// Power / Overdrive, rock meter), the pause menu (OPTIONS, VOLUME and
// GAMEPADS open over the paused song) and the song-complete screen (the
// crowd's verdict, the results, then CONTINUE / RETRY / BACK TO SONG LIST or
// CAREER / MAIN MENU: PlayExit).
//
// Star Power / Overdrive on: every note turns the accent orange and the
// highway turns electric blue (lightning and sparks along the rails, a
// shockwave up the highway as it starts, a doubled blue multiplier badge).
// At the top multiplier (4x, 6x on bass), the flow state, the highway takes
// an orange tint instead, still see-through. The far end dissolves into a
// dark haze (fog()): the notes come out of it.
//
// Everything a player sees is attached to their highway (the HUD sits at the
// strike line's ends), so several highways can share the screen; the
// Options' Highway Size scales the whole of it. The player's rules live in a
// Band (game/band.h: per-player Star Power, saving a failed teammate).
//
// Hits: the strike button jumps a little and the gem breaks into a few
// shards (Rock Band like); a held sustain's button stays up until it ends or
// is let go. Sustains: a raised tube; the whammy (Guitar Hero 1) swells it
// with the bar's depth (up to kWhamFat x; a key ramps it), sends waves up it and bends the part's stem down
// (SongPlayer::setPartBend). Toasts sit beside the highway. HOPOs: the white-topped gem. Drums: the kick is an
// orange bar across the highway, with its own target on the strike line.
//
// Dev aids: GD00_AUTOPLAY=1 plays perfectly (screenshots);
// GD00_AUTOPLAY_WHAMMY=1 also whammies every held sustain.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

#include "app/app.h"
#include "app/screen.h"
#include "audio/music_player.h"
#include "audio/sfx.h"
#include "audio/song_player.h"
#include "core/math.h"
#include "game/band.h"
#include "game/rules.h"
#include "input/pads.h"
#include "render/font.h"
#include "settings/settings.h"
#include "ui/gameplay.h"
#include "ui/widgets.h"

namespace gd00 {

namespace {

using Ctl = gi::Control;

constexpr unsigned kOrange = 0xf27a1a, kOrangeHi = 0xffa24a, kCream = 0xf2f0ea;
constexpr unsigned kGuitarLane[5] = {0x2fbf4a, 0xe0332e, 0xf2c81f, 0x2f7fe0, 0xf27a1a};
// Drums, left to right: red, yellow, blue, green (lane bits 1..4); the kick spans them.
constexpr unsigned kDrumLane[4] = {0xe0332e, 0xf2c81f, 0x2f7fe0, 0x2fbf4a};
constexpr unsigned kKickColor = 0xf27a1a;

constexpr double kLeadIn = 3.0;  // seconds of silence before the song
constexpr float kStrikeY = 930;  // the strike line (flat highway space)
constexpr float kLength = 3600;  // the highway's flat length
constexpr float kHighwayW = 640;
constexpr float kPi = 3.14159265f;
constexpr float kFogScreen = 0.30f;  // the far end's fade into the void: this much of the highway's height on screen
constexpr float kWaveSpeed = 4200;          // a whammy wave up a sustain, flat units / s
constexpr int kWhamHist = 96;               // the whammy bar's recent positions...
constexpr float kWhamRate = 120;            // ...sampled this often (0.8 s)
constexpr float kBendSemis = 1.0f;          // the whammy's pitch bend, bar fully down
constexpr float kWhamFat = 2.5f;            // a held sustain's width, bar fully down
constexpr float kWhamRampUp = 1.8f, kWhamRampDown = 3.f;  // a whammy key's depth, per second

// The pause menu's rows.
enum PauseRow { kResume, kRestart, kOptions, kVolume, kGamepads, kQuit, kPauseRows };
const char* const kPauseLabels[kPauseRows] = {"RESUME", "RESTART", "OPTIONS", "VOLUME", "GAMEPADS", "QUIT"};

// The song-complete screen's options (only some show: resultRows()).
enum ResultRow { kResNext, kResRetry, kResBack, kResMain };

// The jump of a strike button: up and back down as `k` goes 1 -> 0.
float jumpCurve(float k) { return k <= 0 ? 0.f : std::sin(kPi * std::sqrt(1 - k)); }
constexpr float kJumpPeak = 0.75f;  // jumpCurve's top (a held sustain's button stays there)

double aheadFor(Difficulty d) {
    switch (d) {
        case Difficulty::Easy: return 2.0;
        case Difficulty::Medium: return 1.75;
        case Difficulty::Hard: return 1.5;
        default: return 1.3;
    }
}

Color mix(Color a, Color b, float t) { return lerp(a, b, t); }

class GameplayScreen : public Screen {
public:
    GameplayScreen(App& app, PlaySession s) : app_(app), s_(std::move(s)) {
        track_ = &s_.chart->track(s_.part, s_.difficulty);
        drums_ = s_.part == Part::Drums;
        lanes_ = drums_ ? 4 : 5;
        if (const char* a = std::getenv("GD00_AUTOPLAY"); a && *a && *a != '0') autoplay_ = true;
        wasMusicPaused_ = MusicPlayer::get().paused();
        MusicPlayer::get().setPaused(true);
        pads().setMenuInput(false);
        int hopos = 0;
        for (const Note& n : track_->notes) hopos += n.hopo;
        SDL_Log("gd00: play: %s %s %s: %zu notes, %d HOPOs, %zu phrases", s_.song.key.c_str(), partName(s_.part),
                difficultyName(s_.difficulty), track_->notes.size(), hopos, track_->phrases.size());
        begin(std::move(s_.stems));
    }
    ~GameplayScreen() override {
        player_.stop();
        pads().setMenuInput(true);
        if (!wasMusicPaused_) MusicPlayer::get().setPaused(false);
        Gfx& g = app_.gfx();
        for (Image* i : {&highway_, &noteBase_, &noteOver_, &hopoBase_, &hopoOver_, &padBase_, &padOver_, &kickBase_, &kickOver_})
            g.destroyImage(*i);
    }

    void prepare(App& app) override {
        if (loaded_) return;
        loaded_ = true;
        Gfx& g = app.gfx();
        const std::string r = app.resDir();
        highway_ = g.loadImage(r + "/highway/gd00_highway.png");
        noteBase_ = g.loadImage(r + "/notes/gd00_note_base.png");
        noteOver_ = g.loadImage(r + "/notes/gd00_note_overlay.png");
        hopoBase_ = g.loadImage(r + "/notes/gd00_hopo_base.png");
        hopoOver_ = g.loadImage(r + "/notes/gd00_hopo_overlay.png");
        padBase_ = g.loadImage(r + "/drums/gd00_drum_pad_base.png");
        padOver_ = g.loadImage(r + "/drums/gd00_drum_pad_overlay.png");
        kickBase_ = g.loadImage(r + "/drums/gd00_drum_kick_base.png");
        kickOver_ = g.loadImage(r + "/drums/gd00_drum_kick_overlay.png");
    }

    bool opaque() const override { return true; }
    bool finished() const override { return closing_ && fade_ <= 0; }

    std::vector<LegendItem> legend() const override {
        if (phase_ == Phase::Paused) return {{Action::Confirm, "SELECT"}, {Action::Back, "RESUME"}};
        if (phase_ == Phase::Results && resultsT_ > 1.2f) return {{Action::Confirm, "SELECT"}};
        return {};
    }

    // ------------------------------------------------------------ flow

    void update(App& app, float dt) override {
        t_ += dt;
        fade_ = closing_ ? std::max(0.f, fade_ - dt * 3) : std::min(1.f, fade_ + dt * 2.5f);
        // The Options' Highway Size, live (also changed from the pause menu).
        scale_ = approach(scale_, float(std::clamp(settings().intValue("highway_size", 90), 50, 150)) / 100.f, dt, 0.06f);
        // The Options' Note Size, live too.
        noteK_ = approach(noteK_, float(std::clamp(settings().intValue("note_size", 115), 80, 120)) / 100.f, dt, 0.06f);
        if (closing_) return;

        now_ = player_.time();
        if (phase_ == Phase::Playing) {
            PlayInput in = autoplay_ ? botInput() : readInput();
            if (startEdge_) pause();
            if (phase_ == Phase::Playing) {
                band_->update(now_, {in});
                held_ = drums_ ? 0 : in.frets;
                whammyIn_ = drums_ ? 0 : std::clamp(in.whammy, 0.f, 1.f);
                if (drums_) drumHits(in.hits);
                for (const PlayEvent& e : band_->takeEvents(0)) onEvent(e);
                for (const BandEvent& e : band_->takeBandEvents())
                    if (e.kind == BandEvent::Saved) toast("SAVED!", 1.4f);
                // The stem's gain lands within a few ms (audio/song_player.cpp).
                player_.setPartGain(s_.part, rules_->stemOn() ? 1.f : 0.12f);
                const double end = std::max(s_.chart->length, 0.0) + 1.5;
                // The song's over once its audio has played out (the clock runs on
                // past it: audio/song_player.cpp), or a long outro after the last note.
                if (now_ > end && (player_.ended() || player_.duration() <= 0 || now_ > player_.duration() + 0.5 || now_ > end + 10))
                    showResults(false);
                if (band_->failed()) failT_ += dt;
                if (failT_ > 0) {
                    player_.setVolume(std::max(0.f, 1 - failT_));
                    if (failT_ > 1.4f) showResults(true);
                }
            }
        }
        if (phase_ == Phase::Results) resultsT_ += dt, updateConfetti(dt);
        pointerMenus(app);

        // Animations.
        const PlayStats& st = rules_->stats();
        const bool top = st.baseMultiplier() >= st.maxMultiplier;
        accent_ = approach(accent_, top ? 1.f : 0.f, dt, 0.18f);
        spGlow_ = approach(spGlow_, st.active ? 1.f : 0.f, dt, 0.12f);
        shownScore_ = shownScore_ + (double(st.score) - shownScore_) * std::min(1.0, double(dt) * 12);
        for (float& f : flash_) f = std::max(0.f, f - dt * 7.f);
        for (float& b : bump_) b = std::max(0.f, b - dt * 5.5f);
        kickFlash_ = std::max(0.f, kickFlash_ - dt * 6.f);
        kickBump_ = std::max(0.f, kickBump_ - dt * 5.5f);
        bool sustaining = false;
        susLanes_ = 0;
        for (size_t i = firstVisible(); i < track_->notes.size() && track_->notes[i].time <= now_ + 0.2; ++i)
            if (rules_->notes()[i].sustaining) sustaining = true, susLanes_ |= track_->notes[i].lanes;
        if (phase_ != Phase::Playing) sustaining = false, susLanes_ = 0;
        // A held sustain's button jumps and stays up until it ends or is let go.
        for (int l = 0; l < 5; ++l)
            if (susLanes_ & (1u << l)) bump_[l] = std::max(bump_[l], kJumpPeak);
        whammyAmt_ = approach(whammyAmt_, sustaining && rules_->whammying() ? 1.f : 0.f, dt, 0.05f);
        // How far down the bar is (Guitar Hero 1: the held line gets fatter
        // the further it is pushed, and stays fat while it is held there): an
        // axis gives it; a key (Shift) ramps it up while held, down when let go.
        if (whamDigital_) whamDepth_ = whamKey_ ? std::min(1.f, whamDepth_ + dt * kWhamRampUp) : std::max(0.f, whamDepth_ - dt * kWhamRampDown);
        else whamDepth_ = drums_ ? 0.f : whammyIn_;
        // The whammy on a held sustain: the line swells, and the stem bends down.
        whammyPos_ = approach(whammyPos_, sustaining ? whamDepth_ : 0.f, dt, 0.04f);
        for (whamAcc_ += dt; whamAcc_ >= 1.f / kWhamRate; whamAcc_ -= 1.f / kWhamRate) {
            whamHead_ = (whamHead_ + 1) % kWhamHist;
            whamHist_[whamHead_] = whammyPos_;
        }
        whamAcc_ = std::min(whamAcc_, 1.f);
        const float bend = whamDigital_ ? whamDepth_ * (0.65f + 0.35f * whammyIn_) : whammyIn_;
        player_.setPartBend(s_.part, sustaining && !drums_ ? -kBendSemis * bend : 0.f);
        updateShards(dt, sustaining);
        missFlash_ = std::max(0.f, missFlash_ - dt * 3.f);
        spBurst_ = std::max(0.f, spBurst_ - dt * 1.6f);
        multBump_ = std::max(0.f, multBump_ - dt * 3.f);
        if (toastT_ > 0) toastT_ -= dt;
    }

    void onAction(App& app, Action a) override {
        (void)app;
        if (closing_) return;
        switch (phase_) {
            case Phase::Playing:
                if (a == Action::Back || a == Action::Start) pause();
                break;
            case Phase::Paused:
                if (a == Action::Up || a == Action::Down) {
                    const int n = kPauseRows;
                    menuSel_ = (menuSel_ + (a == Action::Up ? n - 1 : 1)) % n;
                    sfx(a == Action::Up ? Sfx::Up : Sfx::Down);
                } else if (a == Action::Back || a == Action::Start) {
                    resume();
                } else if (a == Action::Confirm) {
                    pauseChoice(app, menuSel_);
                }
                break;
            case Phase::Results:
                if (resultsT_ < 1.2f) break;
                if (a == Action::Up || a == Action::Down) {
                    const int n = int(resultRows().size());
                    menuSel_ = (menuSel_ + (a == Action::Up ? n - 1 : 1)) % n;
                    sfx(a == Action::Up ? Sfx::Up : Sfx::Down);
                } else if (a == Action::Confirm) {
                    resultsChoice(menuSel_);
                } else if (a == Action::Back) {
                    quit(PlayExit::Quit);  // back to the play setup
                }
                break;
        }
    }

    void pauseChoice(App& app, int row) {
        switch (row) {
            case kResume: resume(); break;
            case kRestart: restart(); break;
            // The game's own screens on top of the paused song: whatever changes
            // there is the game's (Settings, Pads), and applies here at once.
            case kVolume: sfx(Sfx::Select), app.push(makeVolumeMixScreen(app)); break;
            case kOptions: sfx(Sfx::Select), app.push(makeEnhancedScreen(app)); break;
            case kGamepads: sfx(Sfx::Select), app.push(makeGamepadsScreen(app, false)); break;
            default: quit(); break;
        }
    }
    // The song-complete options, in order: a passed song offers CONTINUE /
    // NEXT SONG first; a failed one starts at RETRY.
    std::vector<ResultRow> resultRows() const {
        if (failed_) return {kResRetry, kResBack, kResMain};
        return {kResNext, kResRetry, kResBack, kResMain};
    }
    std::string resultLabel(ResultRow r) const {
        switch (r) {
            case kResNext: return s_.hasNext ? "NEXT SONG" : "CONTINUE";
            case kResRetry: return "RETRY";
            case kResBack: return s_.fromCareer ? "BACK TO CAREER" : "BACK TO SONG LIST";
            default: return "MAIN MENU";
        }
    }
    void resultsChoice(int row) {
        const auto rows = resultRows();
        if (row < 0 || row >= int(rows.size())) return;
        switch (rows[size_t(row)]) {
            case kResNext: quit(PlayExit::Next); break;
            case kResRetry: restart(); break;
            case kResBack: quit(PlayExit::SongList); break;
            default: quit(PlayExit::MainMenu); break;
        }
    }

    // The mouse on the pause / results menus (only while this screen is on
    // top): hover selects, a click chooses; a click outside the pause panel resumes.
    void pointerMenus(App& app) {
        const Pointer& p = app.pointer();
        if (closing_ || app.top() != this || !p.visible) return;
        const bool paused = phase_ == Phase::Paused, results = phase_ == Phase::Results && resultsT_ > 1.5f;
        if (!paused && !results) return;
        for (size_t i = 0; i < rowRects_.size(); ++i) {
            if (!rowRects_[i].contains(p.x, p.y)) continue;
            if (p.moved && menuSel_ != int(i)) {
                sfx(int(i) < menuSel_ ? Sfx::Up : Sfx::Down);
                menuSel_ = int(i);
            }
            if (p.clicked) {
                if (paused) pauseChoice(app, int(i));
                else resultsChoice(int(i));
            }
            return;
        }
        if (paused && p.clicked && !panelRect_.contains(p.x, p.y)) resume();
    }

    void newBand() {
        band_ = std::make_unique<Band>();
        band_->add(PlayRules::make(s_.part, *track_, s_.chart->beats));
        rules_ = &band_->player(0);
        // Dev aid: started mid-song (GD00_PLAY_SEEK), the notes skipped must not fail it.
        if (const char* e = std::getenv("GD00_PLAY_SEEK"); e && std::atof(e) > 0) rules_->noFail = true;
        shards_.clear();
        botNext_ = 0;
    }

    void begin(std::unique_ptr<SongStems> stems) {
        newBand();
        std::string err;
        if (const char* e = std::getenv("GD00_PLAY_SEEK"); e && *e) player_.setStartOffset(std::atof(e));
        if (stems) player_.start(std::move(stems), kLeadIn, err);
        else player_.start(nullptr, kLeadIn, err);
        phase_ = Phase::Playing;
        prevFrets_ = 0, prevStrum_ = prevSp_ = prevStart_ = true;  // nothing held counts until released
        prevDrums_ = 0x1f;
        failT_ = 0;
        shownScore_ = 0;
        toastT_ = 0;
        sfx(Sfx::GameStart);
    }

    void pause() {
        if (phase_ != Phase::Playing) return;
        phase_ = Phase::Paused;
        menuSel_ = 0;
        player_.setPaused(true);
        pads().setMenuInput(true);
        sfx(Sfx::Select);
    }
    void resume() {
        phase_ = Phase::Playing;
        player_.setPaused(false);
        pads().setMenuInput(false);
        prevStrum_ = prevSp_ = prevStart_ = true;
        sfx(Sfx::Back);
    }
    void restart() {
        std::string err;
        newBand();
        player_.setVolume(1);
        player_.restart(kLeadIn, err);
        phase_ = Phase::Playing;
        pads().setMenuInput(false);
        prevStrum_ = prevSp_ = prevStart_ = true;
        prevDrums_ = 0x1f;
        failT_ = 0, shownScore_ = 0, toastT_ = 0, resultsT_ = 0;
        sfx(Sfx::GameStart);
    }
    // How it closes (PlayExit): QUIT from the pause menu, or a song-complete option.
    void quit(PlayExit how = PlayExit::Quit) {
        if (how == PlayExit::Next && failed_) how = PlayExit::Quit;
        sfx(how == PlayExit::Quit ? Sfx::Back : Sfx::Select);
        player_.stop();
        closing_ = true;
        if (s_.onDone) s_.onDone(app_, how);
    }
    void showResults(bool failed) {
        if (phase_ == Phase::Results) return;
        phase_ = Phase::Results;
        failed_ = failed;
        SDL_Log("gd00: play: song %s at %.1f s (chart %.1f s, audio %.1f s)", failed ? "failed" : "complete", now_, s_.chart->length,
                player_.duration());
        resultsT_ = 0;
        menuSel_ = 0;
        confetti_.clear();
        player_.stop();
        pads().setMenuInput(true);
        sfx(failed ? Sfx::Fail : Sfx::Win);
    }

    // ------------------------------------------------------------ input

    PlayInput readInput() {
        PlayInput in;
        const std::string id = pads().playerDevice(s_.player);
        startEdge_ = false;
        if (id.empty()) return in;
        Pads& p = pads();
        const bool start = p.controlDown(id, Ctl::Start) || p.controlDown(id, Ctl::GuitarStart);
        startEdge_ = start && !prevStart_;
        prevStart_ = start;
        const bool spDown = p.controlDown(id, Ctl::Select) || p.controlDown(id, Ctl::GuitarSelect) || p.controlValue(id, Ctl::Gyro) > 0.6f;
        in.sp = spDown && !prevSp_;
        prevSp_ = spDown;
        if (drums_) {
            uint8_t d = 0;
            if (p.controlDown(id, Ctl::Kick)) d |= kKick;
            if (p.controlDown(id, Ctl::DrumRed)) d |= 2;
            if (p.controlDown(id, Ctl::DrumYellow) || p.controlDown(id, Ctl::CymbalYellow)) d |= 4;
            if (p.controlDown(id, Ctl::DrumBlue) || p.controlDown(id, Ctl::CymbalBlue)) d |= 8;
            if (p.controlDown(id, Ctl::DrumGreen) || p.controlDown(id, Ctl::CymbalGreen)) d |= 16;
            in.hits = uint8_t(d & ~prevDrums_);
            prevDrums_ = d;
            return in;
        }
        static constexpr Ctl frets[5] = {Ctl::Green, Ctl::Red, Ctl::Yellow, Ctl::Blue, Ctl::Orange};
        for (int i = 0; i < 5; ++i)
            if (p.controlDown(id, frets[i])) in.frets |= uint8_t(1u << i);
        const bool up = p.controlDown(id, Ctl::StrumUp), down = p.controlDown(id, Ctl::StrumDown);
        const bool strum = up || down;
        // Either direction pressed anew is a strum (a flick from up to down too).
        in.strum = (up && !prevUp_) || (down && !prevDown_);
        prevUp_ = up, prevDown_ = down;
        prevStrum_ = strum;
        // The whammy: an axis gives its position; a key / button (the
        // keyboard's Shift) has none, so while held it sends a wave (the bar
        // pumped), which the rules see as whammying.
        bool analog = false;
        for (const gi::Source& src : p.bindings(id)[size_t(Ctl::Whammy)])
            if (src.kind == gi::Source::Kind::AxisAny || src.kind == gi::Source::Kind::AxisPos || src.kind == gi::Source::Kind::AxisNeg)
                analog = true;
        const float w = p.controlValue(id, Ctl::Whammy);
        in.whammy = analog ? w : (w > 0.5f ? 0.5f + 0.5f * std::sin(t_ * 22.f) : 0.f);
        whamDigital_ = !analog, whamKey_ = w > 0.5f;
        return in;
    }

    // Perfect play for screenshots: the notes' frets in the window, a strum on each.
    PlayInput botInput() {
        PlayInput in;
        startEdge_ = false;
        const auto& notes = track_->notes;
        while (botNext_ < notes.size() && notes[botNext_].time < now_ - 0.05) ++botNext_;
        if (botNext_ < notes.size()) {
            const Note& n = notes[botNext_];
            if (drums_) {
                if (n.time <= now_) in.hits = n.lanes, ++botNext_;
            } else {
                if (n.time <= now_ + 0.02) {
                    in.frets = n.lanes;
                    if (n.time <= now_) in.strum = true, botFrets_ = n.lanes, ++botNext_;
                }
            }
        }
        if (!drums_) {
            // Hold sustains.
            for (size_t i = botNext_; i-- > 0 && i + 8 > botNext_;) {
                const Note& n = notes[i];
                if (n.length > 0 && n.time + n.length > now_) in.frets |= n.lanes;
            }
            // Whammies Star Power sustains.
            for (size_t i = botNext_; i-- > 0 && i + 8 > botNext_;) {
                const Note& n = notes[i];
                if (n.length > 0 && n.phrase >= 0 && n.time + n.length > now_) in.whammy = 0.5f + 0.5f * std::sin(float(now_) * 18);
            }
            // Like the keyboard's Shift: held down while it whammies.
            whamDigital_ = true, whamKey_ = in.whammy > 0;
            if (const char* e = std::getenv("GD00_AUTOPLAY_WHAMMY"); e && *e == '1') {
                // Screenshot aid: whammy every held sustain, not just Star Power ones.
                for (size_t i = botNext_; i-- > 0 && i + 8 > botNext_;)
                    if (notes[i].length > 0 && notes[i].time + notes[i].length > now_) in.whammy = 0.5f + 0.5f * std::sin(float(now_) * 18), whamKey_ = true;
            }
        }
        in.sp = rules_->stats().energy >= 0.5f && !rules_->stats().active;
        return in;
    }

    // Any pad hit (a gem or not) nudges its pad; the kick nudges the strike bar.
    void drumHits(uint8_t hits) {
        for (int l = 1; l < 5; ++l)
            if (hits & (1u << l)) bump_[l - 1] = std::max(bump_[l - 1], 0.45f);
        if (hits & kKick) kickBump_ = std::max(kickBump_, 0.45f), kickFlash_ = std::max(kickFlash_, 0.3f);
    }

    void onEvent(const PlayEvent& e) {
        switch (e.kind) {
            case PlayEvent::Hit:
                for (int l = 0; l < 5; ++l) {
                    if (!(e.lanes & (1u << l))) continue;
                    if (drums_) {
                        if (l == 0) {
                            kickFlash_ = 1, kickBump_ = 1;
                            for (int k = 0; k < 4; ++k) spawnShards(laneX(k), laneColor(0), 2, 0.8f);
                        } else {
                            flash_[l - 1] = 1, bump_[l - 1] = 1;
                            spawnShards(laneX(l - 1), laneColor(l), 6, 1.f);
                        }
                    } else {
                        flash_[l] = 1, bump_[l] = 1;
                        spawnShards(laneX(l), laneColor(l), 6, 1.f);
                    }
                }
                streakToast();
                break;
            case PlayEvent::Miss:
            case PlayEvent::Overstrum: missFlash_ = 1; break;
            case PlayEvent::PhraseDone: toast(drums_ ? "OVERDRIVE +" : "STAR POWER +", 0.9f); break;
            case PlayEvent::SpReady: toast(drums_ ? "OVERDRIVE READY!" : "STAR POWER READY!", 1.6f); break;
            case PlayEvent::SpOn:
                spBurst_ = 1;
                toast(drums_ ? "OVERDRIVE!" : "STAR POWER!", 1.4f, true);
                sfx(Sfx::Confirm2);
                break;
            case PlayEvent::MultUp: multBump_ = 1; break;
            default: break;
        }
    }

    void streakToast() {
        const int s = rules_->stats().streak;
        if (s > 0 && (s == 50 || (s % 100 == 0))) toast(std::to_string(s) + " NOTE STREAK!", 1.4f);
    }
    void toast(std::string s, float secs, bool sp = false) { toast_ = std::move(s), toastT_ = secs, toastLen_ = secs, toastSp_ = sp; }

    // ------------------------------------------------------------ geometry

    float cx() const { return app_.gfx().canvasW() * 0.5f; }
    float laneW() const { return kHighwayW / float(lanes_); }
    float laneX(int lane) const { return cx() - kHighwayW * 0.5f + (float(lane) + 0.5f) * laneW(); }
    // A gem's width (its image's, flat units): `base` of the lane at 100% Note
    // Size, grown by the Note Size but never so wide that two side by side
    // touch. The gem images are 256 wide with the gem itself 228 of it, so
    // the gem shows at most kGemFill of the lane.
    float gemW(float base) const {
        constexpr float kGemFill = 0.96f, kImageOverGem = 256.f / 228.f;
        return laneW() * std::min(base * noteK_, kGemFill * kImageOverGem);
    }
    double ahead() const { return aheadFor(s_.difficulty); }
    float yOf(double t) const { return kStrikeY - float((t - now_) / ahead()) * kLength; }
    // The tilted highway, scaled (Highway Size) around its near end's centre.
    // Its depth is flattened after the perspective (z only made w): the far
    // end, deep in z, would otherwise fall out of the clip volume and cut hard.
    Mat4 tilt() const {
        const float ax = cx(), ay = kStrikeY + 150;
        return Mat4::scale(1, 1, 0) * Mat4::translate(ax, ay, 0) * Mat4::scale(scale_, scale_, 1) * Mat4::translate(-ax, -ay, 0) *
               tiltTransform(cx(), kStrikeY, 0, -1.0f, 1650);
    }
    Vec2 proj(float x, float y) const { return projectPoint(tilt(), x, y); }
    // A sprite standing at (x, y) on the highway, `w` flat units wide: where and how wide it shows.
    void billboard(float x, float y, float w, Vec2& at, float& sw) const {
        at = proj(x, y);
        const Vec2 l = proj(x - w * 0.5f, y), r = proj(x + w * 0.5f, y);
        sw = r.x - l.x;
    }

    // ------------------------------------------------------------ effects state

    // A gem breaking: a few shards from the strike button, falling.
    struct Shard {
        float x, y, vx, vy, life, max, size;
        Color c;
    };

    void spawnShards(float laneXFlat, Color c, int n, float power) {
        Vec2 at;
        float sw;
        billboard(laneXFlat, kStrikeY, gemW(1.f), at, sw);
        const float k = sw / 128.f;  // the lane's size on screen
        for (int i = 0; i < n; ++i) {
            const float side = (float(i) + 0.5f) / float(n) * 2 - 1;  // -1..1, spread evenly
            Shard sh;
            sh.x = at.x + side * sw * 0.3f, sh.y = at.y - sw * 0.06f;
            sh.vx = (side * 260 + rnd(-50, 50)) * k * power;
            sh.vy = -(rnd(220, 420)) * k * power;
            sh.max = sh.life = rnd(0.26f, 0.38f);
            sh.size = rnd(5, 9) * k;
            sh.c = mix(c, Color(1, 1, 1, 1), rnd(0.1f, 0.45f));
            shards_.push_back(sh);
        }
        if (shards_.size() > 160) shards_.erase(shards_.begin(), shards_.begin() + long(shards_.size() - 160));
    }

    void updateShards(float dt, bool sustaining) {
        for (Shard& sh : shards_) {
            sh.life -= dt;
            sh.vy += 1500 * scale_ * dt;
            sh.x += sh.vx * dt, sh.y += sh.vy * dt;
            sh.vx *= std::max(0.f, 1 - 2.5f * dt);
        }
        shards_.erase(std::remove_if(shards_.begin(), shards_.end(), [](const Shard& sh) { return sh.life <= 0; }), shards_.end());
        // A held sustain: now and then a small spark at its button.
        sparkT_ -= dt;
        if (!sustaining || drums_ || sparkT_ > 0) return;
        sparkT_ = 0.06f;
        for (size_t i = firstVisible(); i < track_->notes.size() && track_->notes[i].time <= now_ + 0.2; ++i) {
            if (!rules_->notes()[i].sustaining) continue;
            for (int l = 0; l < 5; ++l)
                if (track_->notes[i].lanes & (1u << l)) spawnShards(laneX(l), spGlow_ > 0.5f ? Color::hex(kOrangeHi) : laneColor(l), 1, 0.45f);
        }
    }

    float rnd(float lo, float hi) {
        rng_ = rng_ * 1664525u + 1013904223u;
        return lo + (hi - lo) * float(rng_ >> 8) / float(1u << 24);
    }

    // ------------------------------------------------------------ draw

    void draw(App& app, Gfx& g) override {
        (void)app;
        const float a = easeOutCubic(fade_);
        const float W = g.canvasW(), H = g.canvasH();
        // The cover wall stays faintly behind, dimmed.
        g.rect(0, 0, W, H, Color(0.025f, 0.022f, 0.02f, 0.86f * a));
        g.glow(W * 0.5f - 500, H * 0.35f, 1000, 400, 200, 300, Color::hex(kOrange, 0.05f * a + 0.10f * accent_ * a), 1.f);

        setupFog();
        drawHighway(g, a);
        drawStrike(g, a);
        drawNotes(g, a);
        drawEffects(g, a);
        drawHud(g, a);
        rowRects_.clear();
        // The pause menu hides while Options / Gamepads are open over it.
        if (phase_ == Phase::Paused && app_.top() == this) drawPause(g, a);
        if (phase_ == Phase::Results) drawResults(g, a);
    }

    // A sustain: a raised tube lying on the highway (flat units, in the tilted
    // transform), shaded at its edges with a highlight along it, fading into
    // the far end's void. `live` (being held): the whammy swells it with the
    // bar's position and sends waves up it (Guitar Hero 1), the bar's recent
    // travel running up the line.
    void tube(Gfx& g, float x, float yt, float yb, float w0, Color c, float alpha, bool live) {
        auto piece = [&](float px, float t, float b, float w, float al) {
            const Color dark = mix(c, Color(0, 0, 0, 1), 0.55f).alpha(al), body = c.alpha(al);
            const Color hi = mix(c, Color(1, 1, 1, 1), 0.65f).alpha(al);
            g.rect(px - w * 0.5f - 3, t, w + 6, b - t, Color(0, 0, 0, 0.35f * al));  // its shadow on the highway
            g.rectGradientH(px - w * 0.5f, t, w * 0.3f, b - t, dark, hi);
            g.rectGradientH(px - w * 0.2f, t, w * 0.45f, b - t, hi, body);
            g.rectGradientH(px + w * 0.25f, t, w * 0.25f, b - t, body, dark);
            g.rect(px - w * 0.24f, t, w * 0.1f, b - t, Color(1, 1, 1, 0.55f * al));  // the shine
        };
        // Held: it glows (more as the whammy swells it); soft bands, so it fades with the fog.
        auto halo = [&](float px, float t, float b, float w, float al) {
            const float hw = 10 + w * 0.5f;
            const Color gc = c.alpha((0.3f + 0.25f * whammyPos_) * al), z = c.alpha(0);
            g.rectGradientH(px - w * 0.5f - hw, t, hw, b - t, z, gc);
            g.rectGradientH(px + w * 0.5f, t, hw, b - t, gc, z);
        };
        const bool bending = live && (whammyAmt_ > 0.01f || whammyPos_ > 0.01f);
        const float step = bending ? 10.f : 60.f;
        const float far = kStrikeY - kLength;
        for (int pass = 0; pass < (live ? 2 : 1); ++pass) {  // the tube, then its glow (one additive batch)
            if (pass == 1) g.setAdditive(true);
            for (float y = yb; y > yt; y -= step) {
                const float t = std::max(yt, y - step);
                const float mid = (y + t) * 0.5f;
                float al = alpha;
                if (mid < far + fogLen_) al *= fog(mid);
                if (al <= 0.003f) continue;
                float off = 0, w = w0;
                if (bending) {
                    // The wave starts at the button and runs up (kWaveSpeed flat units / s).
                    const float dist = std::max(0.f, kStrikeY - mid);
                    const float pos = whammyAt(dist / kWaveSpeed);
                    const float attach = std::clamp(dist / 140.f + 0.15f, 0.f, 1.f);  // stays on its button
                    // Fat with the bar's depth (up to kWhamFat x), a ripple of the wave on top.
                    const float ripple = 1 + 0.10f * whammyAmt_ * std::sin(dist * 0.03f - t_ * 22.f);
                    w = w0 * (1 + (kWhamFat - 1) * pos * attach) * ripple;
                    off = (5 + 14 * pos) * whammyAmt_ * attach * std::sin(dist * 0.016f - t_ * 18.f);
                }
                if (pass == 0) piece(x + off, t, y, w, al);
                else halo(x + off, t, y, w, al);
            }
        }
        g.setAdditive(false);
    }

    // The whammy bar's position `ago` seconds back (the recent history, 0..1).
    float whammyAt(float ago) const {
        const float k = ago * kWhamRate;
        const int i0 = int(k);
        if (i0 >= kWhamHist - 1) return 0;
        const float f = k - float(i0);
        auto at = [&](int i) { return whamHist_[size_t((whamHead_ - i + kWhamHist) % kWhamHist)]; };
        return at(i0) + (at(i0 + 1) - at(i0)) * f;
    }

    // The far end: everything on the highway dissolves into the dark over its
    // upper kFogScreen on screen (no hard edge); notes emerge out of it.
    // 0 at the far end .. 1. On screen, not flat: the perspective packs the
    // far half of the highway into a few rows.
    float fog(float y) const {
        const float k = std::clamp(screenFrac(y) / kFogScreen, 0.f, 1.f);
        return k * k * (3 - 2 * k);
    }
    // Where flat `y` shows between the far end (0) and the strike line (1) on screen.
    float screenFrac(float y) const { return (projectPoint(fogTilt_, cx(), y).y - fogFarY_) / (fogStrikeY_ - fogFarY_); }
    // Once a frame: the projection, and where (flat) the fade ends (fogLen_).
    void setupFog() {
        fogTilt_ = tilt();
        fogFarY_ = projectPoint(fogTilt_, cx(), kStrikeY - kLength).y;
        fogStrikeY_ = projectPoint(fogTilt_, cx(), kStrikeY).y;
        float lo = kStrikeY - kLength, hi = kStrikeY;  // fog(lo) = 0, fog(hi) = 1
        for (int i = 0; i < 24; ++i) {
            const float m = (lo + hi) * 0.5f;
            (screenFrac(m) < kFogScreen ? lo : hi) = m;
        }
        fogLen_ = hi - (kStrikeY - kLength);
    }

    // The highway's scrolling surface (see-through tiles) between flat `top` and `bot`.
    void surface(Gfx& g, float top, float bot, Color tint) {
        const float x0 = cx() - kHighwayW * 0.5f;
        if (!highway_.valid()) {
            g.rect(x0, top, kHighwayW, bot - top, tint);
            return;
        }
        const float near = kStrikeY + 150;
        const float tileH = kHighwayW * float(highway_.h) / float(highway_.w);
        // Scrolls with the song: a tile's phase from the song time.
        const float scroll = std::fmod(float(now_ / ahead()) * kLength, tileH);
        const float u1 = drums_ ? 0.8f : 1.f;  // drums: four of its five lanes, stretched
        // The first tile edge at or below `bot`.
        float yb = near + scroll;
        if (yb > bot) yb -= std::floor((yb - bot) / tileH) * tileH;
        for (; yb > top; yb -= tileH) {
            const float yt = yb - tileH;
            const float t0 = std::max(yt, top), b0 = std::min(yb, bot);
            if (b0 <= t0) continue;
            g.image(highway_, x0, t0, kHighwayW, b0 - t0, tint, 0, (t0 - yt) / tileH, u1, (b0 - yt) / tileH);
        }
    }

    // Star Power / Overdrive: 0..1 (the flow state's orange gives way to it).
    float sp() const { return spGlow_; }
    float flow() const { return accent_ * (1 - spGlow_); }

    static float hash01(uint32_t v) {
        v ^= v >> 16, v *= 0x7feb352du, v ^= v >> 15, v *= 0x846ca68bu, v ^= v >> 16;
        return float(v >> 8) / float(1u << 24);
    }

    // The rails' light between flat `top` and `bot` (soft bands; draw additive):
    // orange in the flow state; Star Power: wider, pulsing electric blue,
    // with the highway's sides lit inwards.
    void railGlow(Gfx& g, float top, float bot, float a) {
        const float fl = flow(), spk = sp();
        if (fl < 0.01f && spk < 0.01f) return;
        const float x0 = cx() - kHighwayW * 0.5f, x1 = x0 + kHighwayW, h = bot - top;
        auto bands = [&](Color c, float wOut, float wIn, float inA) {
            const Color z = c.alpha(0);
            g.rectGradientH(x0 - 10 - wOut, top, wOut, h, z, c);
            g.rectGradientH(x1 + 10, top, wOut, h, c, z);
            g.rectGradientH(x0, top, wIn, h, c.alpha(c.a * inA), z);
            g.rectGradientH(x1 - wIn, top, wIn, h, z, c.alpha(c.a * inA));
        };
        if (fl > 0.01f) bands(Color::hex(kOrange, 0.32f * fl * a), 36, 24, 0.6f);
        if (spk > 0.01f) {
            const float pulse = 0.75f + 0.25f * std::sin(t_ * 7);
            bands(Color(0.25f, 0.6f, 1.f, 0.5f * spk * pulse * a), 60, 110, 0.5f);
        }
    }

    void drawHighway(Gfx& g, float a) {
        g.setTransform(tilt());
        const float x0 = cx() - kHighwayW * 0.5f;
        const float near = kStrikeY + 150, far = kStrikeY - kLength;
        const float fl = flow(), spk = sp();
        // See-through: orange at the top multiplier, electric blue in Star Power.
        Color tint = mix(Color(0.50f, 0.50f, 0.55f, 0.62f), Color(0.95f, 0.50f, 0.16f, 0.62f), fl);
        tint = mix(tint, Color(0.30f, 0.62f, 1.0f, 0.70f), spk);
        tint.a *= a;
        // A faint backing under it: orange / deep blue, red on a miss.
        Color back = mix(Color(0.10f, 0.10f, 0.115f, 0.50f), Color(0.55f, 0.24f, 0.05f, 0.42f), fl);
        back = mix(back, Color(0.04f, 0.13f, 0.34f, 0.62f), spk);
        back = mix(back, Color(0.55f, 0.06f, 0.05f, 0.55f), missFlash_ * 0.6f);
        Color rail = mix(Color::hex(kCream, 0.55f), Color::hex(kOrangeHi, 0.95f), fl);
        rail = mix(rail, Color(0.75f, 0.95f, 1.0f, 0.95f + 0.05f * std::sin(t_ * 9)), spk);
        // The solid part, then the far end in strips fading into the void.
        const float fogEnd = far + fogLen_;
        g.rect(x0, fogEnd, kHighwayW, near - fogEnd, back.alpha(back.a * a));
        surface(g, fogEnd, near, tint);
        g.rect(x0 - 10, fogEnd, 10, near - fogEnd, rail.alpha(rail.a * a));
        g.rect(x0 + kHighwayW, fogEnd, 10, near - fogEnd, rail.alpha(rail.a * a));
        constexpr int kStrips = 48;
        for (int k = 0; k < kStrips; ++k) {
            const float top = far + fogLen_ * float(k) / kStrips, bot = far + fogLen_ * float(k + 1) / kStrips;
            const float f = fog((top + bot) * 0.5f);
            if (f <= 0.002f) continue;
            g.rect(x0, top, kHighwayW, bot - top, back.alpha(back.a * a * f));
            surface(g, top, bot, tint.alpha(tint.a * f));
            g.rect(x0 - 10, top, 10, bot - top, rail.alpha(rail.a * a * f));
            g.rect(x0 + kHighwayW, top, 10, bot - top, rail.alpha(rail.a * a * f));
        }
        // The rails' light (additive, one batch), fading with the far end too.
        g.setAdditive(true);
        railGlow(g, fogEnd, near, a);
        for (int k = 0; k < kStrips; ++k) {
            const float top = far + fogLen_ * float(k) / kStrips, bot = far + fogLen_ * float(k + 1) / kStrips;
            if (const float f = fog((top + bot) * 0.5f); f > 0.002f) railGlow(g, top, bot, a * f);
        }
        g.setAdditive(false);
        // Beat lines.
        for (const Beat& b : s_.chart->beats) {
            const float y = yOf(b.time);
            if (y > near) continue;
            if (y < far) break;
            Color bc = mix(Color::hex(kCream), Color(0.7f, 0.9f, 1.f, 1), spk);
            g.rect(x0, y - (b.bar ? 4 : 2), kHighwayW, b.bar ? 8 : 4, bc.alpha((b.bar ? 0.30f : 0.12f) * a * fog(y)));
        }
        // Drum fills asking for Overdrive.
        if (drums_)
            for (size_t f = 0; f < track_->fills.size(); ++f) {
                if (!rules_->fillShown(int(f))) continue;
                const Span& s = track_->fills[f];
                const float yt = yOf(s.end), yb = yOf(s.start);
                if (yb < far || yt > near) continue;
                const float fa = fog(std::max(yt, far + fogLen_ * 0.5f));
                g.rect(x0, std::max(yt, far), kHighwayW, std::min(yb, near) - std::max(yt, far), Color::hex(kOrange, 0.16f * a * fa));
                g.rect(x0, yt - 5, kHighwayW, 10, Color::hex(kOrangeHi, 0.8f * a * fog(yt)));
            }
        // The rails' glow: orange in the flow state; Star Power: a brighter,
        // pulsing electric blue with lightning running along them.
        g.setAdditive(true);
        if (spk > 0.01f) {
            lightning(g, x0 - 5, near, far, spk * a);
            lightning(g, x0 + kHighwayW + 5, near, far, spk * a);
        }
        // Star Power just on: a shockwave runs up the highway.
        if (spBurst_ > 0) {
            const float k = 1 - spBurst_;
            const float y = kStrikeY - easeOutCubic(k) * (kLength - fogLen_ * 0.5f);
            const float h = 220 + 400 * k;
            const Color c = Color(0.55f, 0.85f, 1.f, 0.55f * spBurst_ * a * fog(y));
            g.rectGradient(x0 - 10, y - h, kHighwayW + 20, h, Color(0.55f, 0.85f, 1.f, 0), c);
            g.rectGradient(x0 - 10, y, kHighwayW + 20, 60, c, Color(0.55f, 0.85f, 1.f, 0));
        }
        g.setAdditive(false);
        // Sustains: raised tubes; while whammied they swell and wave (Guitar Hero 1).
        for (size_t i = firstVisible(); i < track_->notes.size(); ++i) {
            const Note& n = track_->notes[i];
            if (yOf(n.time) < far) break;
            if (n.length <= 0 || drums_) continue;
            const NoteView& v = rules_->notes()[i];
            const double from = v.hitLanes ? std::max(now_, n.time) : n.time;
            const float yb = std::min(near, yOf(from)), yt = std::max(far, yOf(n.time + n.length));
            if (yb <= yt) continue;
            const bool dead = v.missed || v.sustainCut >= 0;
            const bool live = v.sustaining;
            for (int l = 0; l < 5; ++l) {
                if (!(n.lanes & (1u << l))) continue;
                Color c = noteColor(l, n.phrase >= 0, false);
                if (dead) c = Color(0.35f, 0.33f, 0.31f, 1);
                const float w = live ? 24 : dead ? 16 : 20;
                tube(g, laneX(l), yt, yb, w, c, a * (dead ? 0.55f : live ? 1.f : 0.9f), live);
            }
        }
        g.resetTransform();
        // The void at the far end: a faint haze of light where the highway
        // dissolves (blue in Star Power), so the notes come out of something.
        const Vec2 fl0 = proj(x0, far + fogLen_ * 0.25f), fr0 = proj(x0 + kHighwayW, far + fogLen_ * 0.25f);
        const float hw = (fr0.x - fl0.x) * 0.5f, mx = (fl0.x + fr0.x) * 0.5f;
        Color haze = mix(mix(Color(0.95f, 0.85f, 0.7f, 1), Color(1.f, 0.55f, 0.2f, 1), fl), Color(0.4f, 0.7f, 1.f, 1), spk);
        g.setAdditive(true);
        g.glow(mx - hw * 0.8f, fl0.y - 6, hw * 1.6f, 12, 6, 90 * scale_, haze.alpha((0.07f + 0.06f * spk) * a), 1.f);
        g.setAdditive(false);
    }

    // Star Power: a flickering bolt along a rail (flat x), and sparks streaming down it.
    void lightning(Gfx& g, float x, float near, float far, float a) {
        const uint32_t seed = uint32_t(t_ * 16) * 2654435761u + uint32_t(x);
        const float top = far + fogLen_ * 0.3f;
        constexpr float kSeg = 110;
        for (int bolt = 0; bolt < 2; ++bolt) {
            float px = x, py = near - 20;
            for (int k = 1; py > top; ++k) {
                const float ny = py - kSeg * (0.7f + 0.6f * hash01(seed + uint32_t(k * 7 + bolt * 977)));
                const float nx = x + (hash01(seed + uint32_t(k * 13 + bolt * 331)) - 0.5f) * 34;
                const float f = fog(ny) * a;
                g.line(px, py, nx, ny, 5, Color(0.35f, 0.7f, 1.f, 0.35f * f));
                g.line(px, py, nx, ny, 2, Color(0.9f, 0.97f, 1.f, 0.7f * f));
                px = nx, py = ny;
            }
        }
        // Sparks: running towards the player, faster than the notes.
        for (int k = 0; k < 9; ++k) {
            const float len = near - top;
            const float y = near - std::fmod(float(k) / 9.f * len + (1 - std::fmod(t_ * 0.9f, 1.f)) * len, len);
            const float f = fog(y) * a;
            g.rect(x - 4, y - 50, 8, 100, Color(0.6f, 0.88f, 1.f, 0.55f * f));
            g.rect(x - 2, y - 20, 4, 40, Color(1, 1, 1, 0.8f * f));
        }
    }

    size_t firstVisible() const {
        const auto& n = track_->notes;
        const double t0 = now_ - 0.25 * ahead();
        return size_t(std::lower_bound(n.begin(), n.end(), t0, [](const Note& x, double t) { return x.time + x.length < t && x.time < t; }) - n.begin());
    }

    Color laneColor(int lane) const { return Color::hex(drums_ ? (lane == 0 ? kKickColor : kDrumLane[lane - 1]) : kGuitarLane[lane]); }

    // Star Power on: every note is orange. A phrase's notes shine whiter.
    Color noteColor(int lane, bool phrase, bool forDrums) const {
        (void)forDrums;
        if (spGlow_ > 0.5f) return Color::hex(kOrange);
        Color c = laneColor(lane);
        if (phrase) c = mix(c, Color(1, 1, 1, 1), 0.55f + 0.15f * std::sin(t_ * 6));
        return c;
    }

    // A gem standing at (x, y); `lift`: screen units up (a strike button's jump).
    // Returns the box it was drawn in.
    Rect sprite(Gfx& g, const Image& base, const Image& over, float x, float y, float w, Color c, float a, float lift = 0) {
        Vec2 at;
        float sw;
        billboard(x, y, w, at, sw);
        const float sh = sw * float(std::max(1, base.h)) / float(std::max(1, base.w));
        const Rect r{at.x - sw * 0.5f, at.y - sh * 0.62f - lift, sw, sh};
        if (base.valid()) g.image(base, r.x, r.y, r.w, r.h, c.alpha(a));
        if (over.valid()) g.image(over, r.x, r.y, r.w, r.h, Color(1, 1, 1, a));
        return r;
    }

    void drawStrike(Gfx& g, float a) {
        // A bright bar across, then the targets standing on it.
        g.setTransform(tilt());
        const float x0 = cx() - kHighwayW * 0.5f;
        g.rect(x0, kStrikeY - 6, kHighwayW, 12, Color::hex(kCream, 0.55f * a));
        g.resetTransform();
        if (drums_) {
            // The kick's target (Rock Band): an orange bar lying across the
            // strike line, under the pads; a kick lights it and bumps the row.
            const Color kc = mix(mix(Color(0.10f, 0.08f, 0.07f, 1), Color::hex(kKickColor), 0.55f), Color::hex(kOrangeHi), kickFlash_);
            const float lift = jumpCurve(kickBump_) * 14;
            g.setTransform(tilt());
            g.rect(x0, kStrikeY - 36 - lift, kHighwayW, 72, Color(0.04f, 0.03f, 0.03f, 0.85f * a));
            g.rect(x0 + 4, kStrikeY - 30 - lift, kHighwayW - 8, 60, mix(kc, Color(0, 0, 0, 1), 0.35f).alpha(a));
            g.rect(x0 + 4, kStrikeY - 30 - lift, kHighwayW - 8, 40, kc.alpha(a));
            g.rect(x0 + 4, kStrikeY - 26 - lift, kHighwayW - 8, 8, mix(kc, Color(1, 1, 1, 1), 0.5f).alpha(a));
            if (kickFlash_ > 0) {
                g.setAdditive(true);
                g.glow(x0, kStrikeY - 30 - lift, kHighwayW, 60, 10, 50, Color::hex(kKickColor, 0.6f * kickFlash_ * a));
                g.setAdditive(false);
            }
            g.resetTransform();
        }
        for (int l = 0; l < lanes_; ++l) {
            const int lane = drums_ ? l + 1 : l;
            const bool held = drums_ ? flash_[l] > 0.2f : (held_ & (1u << l)) != 0;
            Color c = laneColor(lane);
            Color body = held ? c : mix(Color(0.08f, 0.08f, 0.09f, 1), c, 0.28f);
            Vec2 at;
            float sw;
            billboard(laneX(l), kStrikeY, gemW(1.f), at, sw);
            const float lift = jumpCurve(std::max(bump_[l], drums_ ? kickBump_ * 0.6f : 0.f)) * sw * 0.14f;
            if (drums_) sprite(g, padBase_, padOver_, laneX(l), kStrikeY, gemW(0.86f), body, a * 0.95f, lift);
            else sprite(g, noteBase_, noteOver_, laneX(l), kStrikeY, gemW(0.86f), body, a * 0.95f, lift);
        }
    }

    void drawNotes(Gfx& g, float a) {
        const auto& notes = track_->notes;
        const auto& views = rules_->notes();
        const float far = kStrikeY - kLength;
        size_t first = firstVisible(), last = first;
        while (last < notes.size() && yOf(notes[last].time) > far) ++last;
        // Far to near: the nearer notes on top.
        for (size_t i = last; i-- > first;) {
            const Note& n = notes[i];
            const NoteView& v = views[i];
            if (v.hidden) continue;
            const float y = yOf(n.time);
            if (y > kStrikeY + 140) continue;
            // Out of the void: fading in, a little bright as they come.
            const float fadeIn = fog(y);
            if (fadeIn <= 0.003f) continue;
            const float emerge = (1 - fadeIn) * 0.45f;
            const bool phrase = n.phrase >= 0;
            const float na = a * fadeIn * (v.missed ? 0.6f : 1.f);
            if (drums_) {
                if ((n.lanes & kKick) && !(v.hitLanes & kKick)) {
                    // The kick: an orange line lying across the highway, and its bar standing on it.
                    Color c = noteColor(0, phrase, true);
                    if (v.missed) c = Color(0.3f, 0.28f, 0.27f, 1);
                    const float x0 = cx() - kHighwayW * 0.5f;
                    g.setTransform(tilt());
                    g.rect(x0 + 2, y - 34, kHighwayW - 4, 68, Color(0.04f, 0.03f, 0.03f, 0.8f * na));
                    g.rect(x0 + 6, y - 30, kHighwayW - 12, 60, mix(c, Color(0, 0, 0, 1), 0.3f).alpha(na));
                    g.rect(x0 + 6, y - 30, kHighwayW - 12, 40, c.alpha(na));
                    g.rect(x0 + 6, y - 26, kHighwayW - 12, 8, mix(c, Color(1, 1, 1, 1), 0.55f).alpha(na));
                    g.resetTransform();
                }
                for (int l = 1; l < 5; ++l) {
                    if (!(n.lanes & (1u << l)) || (v.hitLanes & (1u << l))) continue;
                    Color c = noteColor(l, phrase, true);
                    if (v.missed) c = Color(0.3f, 0.28f, 0.27f, 1);
                    sprite(g, padBase_, padOver_, laneX(l - 1), y, gemW(0.9f), c, na);
                }
                continue;
            }
            if (v.hitLanes) continue;
            for (int l = 0; l < 5; ++l) {
                if (!(n.lanes & (1u << l))) continue;
                Color c = mix(noteColor(l, phrase, false), Color(1, 1, 1, 1), emerge);
                if (v.missed) c = Color(0.3f, 0.28f, 0.27f, 1);
                if (n.hopo) {
                    // A HOPO (Guitar Hero III): a smaller gem with a white top.
                    const Rect r = sprite(g, hopoBase_, hopoOver_, laneX(l), y, gemW(0.80f), c, na);
                    const float cw = r.w * 0.78f, ch = r.h * 0.42f;
                    const float capX = r.x + (r.w - cw) * 0.5f, capY = r.y + r.h * 0.14f;
                    g.roundRect(capX, capY, cw, ch, ch * 0.5f, mix(Color(1, 1, 1, 1), c, v.missed ? 0.6f : 0.1f).alpha(na));
                    g.roundRectOutline(capX, capY, cw, ch, ch * 0.5f, std::max(1.f, ch * 0.12f), mix(c, Color(0, 0, 0, 1), 0.3f).alpha(0.8f * na));
                    if (!v.missed) {
                        g.setAdditive(true);
                        g.glow(r.x + r.w * 0.2f, r.y + r.h * 0.12f, r.w * 0.6f, r.h * 0.3f, r.h * 0.15f, r.h * 0.35f, Color(1, 1, 1, 0.25f * na));
                        g.setAdditive(false);
                    }
                } else {
                    sprite(g, noteBase_, noteOver_, laneX(l), y, gemW(0.92f), c, na);
                }
                if (phrase && spGlow_ < 0.5f && !v.missed) {
                    Vec2 at;
                    float sw;
                    billboard(laneX(l), y, gemW(0.9f), at, sw);
                    g.setAdditive(true);
                    g.glow(at.x - sw * 0.4f, at.y - sw * 0.2f, sw * 0.8f, sw * 0.3f, sw * 0.15f, sw * 0.3f, Color::hex(kCream, 0.25f * na));
                    g.setAdditive(false);
                }
            }
        }
    }

    void drawEffects(Gfx& g, float a) {
        // A hit: a short, small flare on its button only.
        g.setAdditive(true);
        for (int l = 0; l < lanes_; ++l) {
            const float f = flash_[l];
            if (f <= 0) continue;
            Vec2 at;
            float sw;
            billboard(laneX(l), kStrikeY, gemW(1.f), at, sw);
            const Color c = spGlow_ > 0.5f ? Color::hex(kOrangeHi) : laneColor(drums_ ? l + 1 : l);
            const float lift = jumpCurve(bump_[l]) * sw * 0.14f;
            g.glow(at.x - sw * 0.32f, at.y - sw * 0.16f - lift, sw * 0.64f, sw * 0.16f, sw * 0.08f, sw * 0.22f, c.alpha(0.5f * f * a), 1.f);
            g.glow(at.x - sw * 0.2f, at.y - sw * 0.12f - lift, sw * 0.4f, sw * 0.06f, sw * 0.03f, sw * 0.1f, Color(1, 1, 1, 0.45f * f * a), 1.f);
        }
        // Held sustains: a steady glow on their buttons.
        for (size_t i = firstVisible(); !drums_ && i < track_->notes.size() && track_->notes[i].time <= now_ + 0.2; ++i) {
            if (!rules_->notes()[i].sustaining) continue;
            for (int l = 0; l < 5; ++l) {
                if (!(track_->notes[i].lanes & (1u << l))) continue;
                Vec2 at;
                float sw;
                billboard(laneX(l), kStrikeY, gemW(1.f), at, sw);
                const Color c = spGlow_ > 0.5f ? Color::hex(kOrangeHi) : laneColor(l);
                const float lift = jumpCurve(bump_[l]) * sw * 0.14f;
                g.glow(at.x - sw * 0.3f, at.y - sw * 0.14f - lift, sw * 0.6f, sw * 0.12f, sw * 0.06f, sw * (0.16f + 0.04f * std::sin(t_ * 30)), c.alpha(0.4f * a), 1.f);
            }
        }
        if (spBurst_ > 0) {
            // Star Power on: an electric ring over the strike line, inside the highway.
            const Vec2 l = proj(cx() - kHighwayW * 0.5f, kStrikeY), r = proj(cx() + kHighwayW * 0.5f, kStrikeY);
            const float hw = (r.x - l.x) * 0.5f * (0.4f + 0.7f * (1 - spBurst_));
            const float mx = (l.x + r.x) * 0.5f;
            g.glow(mx - hw, l.y - hw * 0.12f, 2 * hw, hw * 0.24f, hw * 0.1f, 50 * scale_, Color(0.45f, 0.8f, 1.f, 0.6f * spBurst_ * a));
        }
        g.setAdditive(false);
        // The shards.
        for (const Shard& sh : shards_) {
            const float k = sh.life / sh.max;
            const float len = std::max(sh.size, std::hypot(sh.vx, sh.vy) * 0.022f);
            const float sp = std::max(1.f, std::hypot(sh.vx, sh.vy));
            g.line(sh.x, sh.y, sh.x - sh.vx / sp * len, sh.y - sh.vy / sp * len, sh.size * (0.4f + 0.6f * k), sh.c.alpha(a * std::min(1.f, k * 1.6f)));
        }
    }

    // ------------------------------------------------------------ HUD
    // Compact and attached to the highway (modern Guitar Hero): score, streak
    // and the multiplier badge just left of the strike line; Star Power /
    // Overdrive and the rock meter as two slim bars along the right rail.

    void drawHud(Gfx& g, float a) {
        Fonts& f = fonts();
        const PlayStats& st = rules_->stats();
        const float hs = scale_;  // HUD size follows the highway
        const Vec2 sl = proj(cx() - kHighwayW * 0.5f - 10, kStrikeY), sr = proj(cx() + kHighwayW * 0.5f + 10, kStrikeY);
        char buf[64];

        // Left: the multiplier badge, the score above, the streak beside.
        const float xr = sl.x - 20 * hs;
        const float mr = 30 * hs * (1 + 0.12f * multBump_);
        const float mx = xr - 32 * hs, my = sl.y - 36 * hs;
        const bool top = st.baseMultiplier() >= st.maxMultiplier;
        const Color kSpBlue(0.45f, 0.82f, 1.f, 1);
        const Color ring = st.active ? kSpBlue : top ? Color::hex(kOrangeHi) : Color::hex(kCream);
        g.glow(xr - 170 * hs, sl.y - 110 * hs, 160 * hs, 100 * hs, 40 * hs, 40 * hs, Color(0, 0, 0, 0.3f * a), 1.f);
        g.roundRect(mx - mr, my - mr, 2 * mr, 2 * mr, mr, Color(0.05f, 0.045f, 0.04f, 0.92f * a));
        const int segs = 10;
        for (int k = 0; k < segs; ++k) {
            const float ang = -1.5708f + 6.2832f * (float(k) + 0.5f) / segs;
            const bool on = top || float(k) < st.multiplierProgress * segs - 0.01f;
            const float rx = mx + std::cos(ang) * (mr + 7 * hs), ry = my + std::sin(ang) * (mr + 7 * hs);
            g.roundRect(rx - 3 * hs, ry - 3 * hs, 6 * hs, 6 * hs, 3 * hs, (on ? ring : Color(1, 1, 1, 0.15f)).alpha(a));
        }
        g.roundRectOutline(mx - mr, my - mr, 2 * mr, 2 * mr, mr, 2.5f * hs, ring.alpha(0.8f * a));
        if (st.active) {
            // Star Power: doubled, a second ring and an electric glow.
            const float r2 = mr + 14 * hs;
            g.roundRectOutline(mx - r2, my - r2, 2 * r2, 2 * r2, r2, 2 * hs, kSpBlue.alpha((0.6f + 0.3f * std::sin(t_ * 8)) * a));
            g.setAdditive(true);
            g.glow(mx - mr, my - mr, 2 * mr, 2 * mr, mr, 26 * hs, Color(0.3f, 0.65f, 1.f, 0.5f * a));
            g.setAdditive(false);
        } else if (top) {
            g.setAdditive(true);
            g.glow(mx - mr, my - mr, 2 * mr, 2 * mr, mr, 18 * hs, Color::hex(kOrange, 0.35f * a));
            g.setAdditive(false);
        }
        TextStyle ms;
        ms.align = kCenter | kMiddle, ms.size = 30 * hs * (1 + 0.12f * multBump_), ms.color = ring.alpha(a);
        std::snprintf(buf, sizeof buf, "%dx", st.multiplier);
        f.title.draw(g, buf, mx, my + 1, ms);

        TextStyle ts;
        ts.align = kRight | kBaseline, ts.size = 36 * hs, ts.color = Color::hex(kCream, a);
        std::snprintf(buf, sizeof buf, "%lld", (long long)std::llround(shownScore_));
        f.title.draw(g, buf, xr, sl.y - 84 * hs, ts);
        // The streak, left of the badge.
        const float sx = mx - mr - 26 * hs;  // clear of the badge's rings
        ts.size = 24 * hs, ts.tracking = 0.02f, ts.color = Color::hex(kCream, 0.9f * a);
        std::snprintf(buf, sizeof buf, "%d", st.streak);
        f.bold.draw(g, buf, sx, my + 4 * hs, ts);
        ts.size = 14 * hs, ts.tracking = 0.15f, ts.color = Color::hex(kCream, 0.5f * a);
        f.bold.draw(g, "STREAK", sx, my + 22 * hs, ts);

        // Right: Star Power / Overdrive (four quarters) and the rock meter.
        const float bw = 10 * hs, bh = 150 * hs, by = sr.y - bh - 6 * hs;
        const float ex = sr.x + 16 * hs, qx = ex + bw + 16 * hs;
        g.glow(ex - 8 * hs, by - 8 * hs, qx + bw - ex + 16 * hs, bh + 16 * hs, 10 * hs, 24 * hs, Color(0, 0, 0, 0.45f * a));
        const float e = std::clamp(st.energy, 0.f, 1.f);
        const Color ec = st.active ? kSpBlue : e >= 0.5f ? Color::hex(kOrange) : Color::hex(kOrange, 0.7f);
        for (int k = 0; k < 4; ++k) {
            const float qh = (bh - 3 * 3 * hs) / 4, qy = by + bh - float(k + 1) * qh - float(k) * 3 * hs;
            g.roundRect(ex, qy, bw, qh, 3 * hs, Color(0.05f, 0.045f, 0.04f, 0.92f * a));
            const float fill = std::clamp(e * 4 - float(k), 0.f, 1.f);
            if (fill > 0) g.roundRect(ex + 2 * hs, qy + 2 * hs + (qh - 4 * hs) * (1 - fill), bw - 4 * hs, (qh - 4 * hs) * fill, 2 * hs, ec.alpha(a));
        }
        if (e >= 0.5f || st.active) {
            g.setAdditive(true);
            g.glow(ex, by + bh * (1 - e), bw, bh * e, 4 * hs, (12 + 5 * std::sin(t_ * 6)) * hs, st.active ? Color(0.3f, 0.65f, 1.f, 0.5f * a) : Color::hex(kOrange, 0.4f * a));
            g.setAdditive(false);
        }
        g.roundRect(qx, by, bw, bh, 4 * hs, Color(0.05f, 0.045f, 0.04f, 0.92f * a));
        g.rectGradient(qx + 2 * hs, by + 2 * hs, bw - 4 * hs, bh - 4 * hs, Color(0.18f, 0.75f, 0.3f, 0.6f * a), Color(0.85f, 0.15f, 0.1f, 0.6f * a));
        const float ny = by + 2 * hs + (bh - 4 * hs) * (1 - st.rock);
        g.roundRect(qx - 4 * hs, ny - 3 * hs, bw + 8 * hs, 6 * hs, 3 * hs, Color::hex(kCream, a));
        TextStyle ls;
        ls.align = kCenter | kTop, ls.size = 14 * hs, ls.tracking = 0.1f, ls.color = Color::hex(kCream, 0.5f * a);
        f.bold.draw(g, drums_ ? "OD" : "SP", ex + bw * 0.5f, by + bh + 6 * hs, ls);
        f.bold.draw(g, "ROCK", qx + bw * 0.5f, by + bh + 6 * hs, ls);

        // The song across the top, and how far in.
        const float W = g.canvasW();
        const double len = std::max(1.0, std::max(s_.chart->length, player_.duration()));
        const float prog = float(std::clamp(now_ / len, 0.0, 1.0));
        g.rect(0, 0, W, 4, Color(1, 1, 1, 0.08f * a));
        g.rect(0, 0, W * prog, 4, Color::hex(kOrange, 0.9f * a));
        const float intro = float(std::clamp(1.0 - (now_ - 2.0) / 1.0, 0.0, 1.0));
        const float cardA = a * std::max(intro, 0.3f);
        TextStyle tt;
        tt.align = kLeft | kBaseline, tt.size = 34, tt.color = Color::hex(kCream, cardA);
        f.title.draw(g, s_.song.title, 60, 76, tt);
        tt.size = 22, tt.color = Color::hex(kCream, 0.6f * cardA);
        std::string sub = s_.song.artist + "  ·  " + partName(s_.part) + " " + difficultyName(s_.difficulty);
        f.body.draw(g, sub, 60, 108, tt);
        g.rect(44, 48, 5, 66, Color::hex(kOrange, cardA));

        // Count-in and toasts: over the highway's middle.
        const Vec2 mid = proj(cx(), kStrikeY - kLength * 0.3f);
        if (now_ < 0 && phase_ == Phase::Playing) {
            const int n = int(std::ceil(-now_));
            if (n <= 3) {
                const float k = float(-now_ - std::floor(-now_));
                TextStyle cs;
                cs.align = kCenter | kMiddle, cs.size = (120 + 40 * (1 - k)) * hs, cs.color = Color::hex(kCream, a * k);
                f.title.draw(g, std::to_string(n), mid.x, mid.y, cs);
                if (n != lastCount_) {
                    lastCount_ = n;
                    sfx(n == 1 ? Sfx::Count2 : Sfx::Count1);
                }
            }
        }
        if (toastT_ > 0) {
            // Beside the highway (left of its rail, above the score), never over the notes.
            const Vec2 at = proj(cx() - kHighwayW * 0.5f - 60, kStrikeY - kLength * 0.12f);
            const float k = std::clamp(toastT_ / 0.25f, 0.f, 1.f) * std::clamp((toastLen_ - toastT_) / 0.12f, 0.f, 1.f);
            TextStyle os;
            os.align = kRight | kMiddle, os.size = 34 * hs, os.tracking = 0.04f;
            const float x = std::min(at.x, xr), y = std::min(at.y, sl.y - 150 * hs) - 10 * (1 - k);
            const bool spToast = toastSp_;
            os.glow = 0.35f;
            os.color = (spToast ? Color(0.3f, 0.65f, 1.f, 1) : Color::hex(kOrange)).alpha(0.6f * a * k);
            f.title.draw(g, toast_, x, y, os);
            os.glow = 0;
            os.color = Color::hex(kCream, a * k);
            f.title.draw(g, toast_, x, y, os);
        }
        if (autoplay_) {
            TextStyle bs;
            bs.align = kRight | kBaseline, bs.size = 22, bs.tracking = 0.2f, bs.color = Color::hex(kOrange, 0.8f * a);
            f.bold.draw(g, "AUTOPLAY", W - 64, 70, bs);
        }
    }

    void panel(Gfx& g, float x, float y, float w, float h, float a) {
        g.glow(x, y, w, h, 18, 60, Color(0, 0, 0, 0.6f * a));
        g.roundRect(x, y, w, h, 18, Color(0.075f, 0.07f, 0.065f, 0.97f * a));
        g.roundRectOutline(x, y, w, h, 18, 2, Color(1, 1, 1, 0.06f * a));
    }

    void menuRows(Gfx& g, const std::vector<std::string>& rows, float x, float y, float w, float a, float text = 30, float rowH = 60,
                  float gap = 14) {
        Fonts& f = fonts();
        for (size_t i = 0; i < rows.size(); ++i) {
            const bool sel = int(i) == menuSel_;
            const float ry = y + float(i) * (rowH + gap);
            rowRects_.push_back({x, ry, w, rowH});
            if (sel) {
                g.glow(x, ry, w, rowH, 12, 26, Color::hex(kOrange, 0.35f * a));
                g.roundRect(x, ry, w, rowH, 12, Color::hex(kOrange, a));
            } else {
                g.roundRect(x, ry, w, rowH, 12, Color(1, 1, 1, 0.05f * a));
            }
            TextStyle st;
            st.align = kCenter | kMiddle, st.size = text, st.tracking = 0.12f;
            st.color = sel ? Color(0.08f, 0.06f, 0.05f, a) : Color::hex(kCream, 0.8f * a);
            f.bold.draw(g, rows[i], x + w * 0.5f, ry + rowH * 0.5f + 1, st);
        }
    }

    void drawPause(Gfx& g, float a) {
        const float W = g.canvasW(), H = g.canvasH();
        g.rect(0, 0, W, H, Color(0, 0, 0, 0.55f * a));
        const float pw = 520, ph = 160 + kPauseRows * 74, px = (W - pw) * 0.5f, py = (H - ph) * 0.5f - 10;
        panelRect_ = {px, py, pw, ph};
        panel(g, px, py, pw, ph, a);
        Fonts& f = fonts();
        TextStyle st;
        st.align = kCenter | kBaseline, st.size = 54, st.color = Color::hex(kCream, a);
        f.title.draw(g, "PAUSED", W * 0.5f, py + 86, st);
        menuRows(g, std::vector<std::string>(kPauseLabels, kPauseLabels + kPauseRows), px + 50, py + 130, pw - 100, a);
    }

    // The big line over the song-complete screen: how the crowd took it.
    std::string verdict(int stars, int pct) const {
        if (failed_) return "SONG FAILED";
        if (stars >= 5 && pct >= 95) return "LEGENDARY!";
        if (stars >= 4) return "YOU ROCK!";
        return "THEY LOVE YOU!";
    }
    std::string verdictSub(int stars, int pct) const {
        if (failed_) return "THE CROWD BOOED YOU OFF";
        if (pct >= 100) return "FULL COMBO  ·  SONG COMPLETE";
        return stars >= 4 ? "THE CROWD GOES WILD  ·  SONG COMPLETE" : "SONG COMPLETE";
    }

    // Confetti over a passed song's screen: bits of paper in the lane colours, falling and turning.
    struct Bit {
        float x, y, vx, vy, rot, vr, size, flip;
        Color c;
    };
    void updateConfetti(float dt) {
        if (failed_) return;
        const float W = app_.gfx().canvasW();
        // A burst at the start, then a light, steady fall.
        const int want = resultsT_ < 0.1f ? 140 : (rnd(0, 1) < dt * 30 ? 1 : 0);
        for (int i = 0; i < want && confetti_.size() < 260; ++i) {
            Bit b;
            b.x = rnd(0, W), b.y = resultsT_ < 0.1f ? rnd(-700, -20) : -20;
            b.vx = rnd(-60, 60), b.vy = rnd(140, 300);
            b.rot = rnd(0, 6.28f), b.vr = rnd(-7, 7), b.size = rnd(9, 16), b.flip = rnd(0, 6.28f);
            const unsigned pal[6] = {kOrange, kOrangeHi, kCream, kGuitarLane[0], kGuitarLane[2], kGuitarLane[3]};
            b.c = Color::hex(pal[int(rnd(0, 5.99f))]);
            confetti_.push_back(b);
        }
        const float H = app_.gfx().canvasH();
        for (Bit& b : confetti_) {
            b.x += (b.vx + 40 * std::sin(b.flip)) * dt, b.y += b.vy * dt;
            b.rot += b.vr * dt, b.flip += dt * 3;
        }
        confetti_.erase(std::remove_if(confetti_.begin(), confetti_.end(), [H](const Bit& b) { return b.y > H + 40; }), confetti_.end());
    }
    void drawConfetti(Gfx& g, float a) {
        for (const Bit& b : confetti_) {
            const float w = b.size * (0.25f + 0.75f * std::fabs(std::cos(b.flip)));  // turning over
            const float dx = std::cos(b.rot) * w * 0.5f, dy = std::sin(b.rot) * w * 0.5f;
            g.line(b.x - dx, b.y - dy, b.x + dx, b.y + dy, b.size * 0.55f, b.c.alpha(0.85f * a));
        }
    }

    // The song-complete screen: the crowd's verdict across the top, the
    // player's results on the left of a wide panel, what next on the right.
    void drawResults(Gfx& g, float a) {
        const float W = g.canvasW(), H = g.canvasH();
        const float k = easeOutCubic(std::clamp(resultsT_ / 0.6f, 0.f, 1.f));
        const Color hue = failed_ ? Color::hex(0xe0332e) : Color::hex(kOrange);
        g.rect(0, 0, W, H, Color(0, 0, 0, 0.72f * a * k));
        g.setAdditive(true);
        g.glow(W * 0.5f - 520, 120, 1040, 180, 90, 260, hue.alpha(0.16f * a * k), 1.f);
        g.setAdditive(false);
        if (!failed_) drawConfetti(g, a * k);
        Fonts& f = fonts();
        const PlayStats& st = rules_->stats();
        const int stars = starsOf(st);
        const int pct = st.total > 0 ? int(std::lround(100.0 * st.hit / st.total)) : 0;

        // The verdict: punches in, then breathes.
        const float pop = std::clamp(resultsT_ / 0.35f, 0.f, 1.f);
        const float vs = 132 * (1 + 0.35f * (1 - easeOutCubic(pop))) * (1 + 0.015f * std::sin(t_ * 4));
        const std::string head = verdict(stars, pct);
        TextStyle vt;
        vt.align = kCenter | kBaseline, vt.size = vs, vt.tracking = 0.02f;
        vt.glow = 0.4f, vt.color = hue.alpha(0.75f * a * pop);
        f.title.draw(g, head, W * 0.5f, 236, vt);
        vt.glow = 0, vt.color = Color::hex(kCream, a * pop);
        f.title.draw(g, head, W * 0.5f, 236, vt);
        TextStyle sub;
        sub.align = kCenter | kBaseline, sub.size = 24, sub.tracking = 0.3f;
        sub.color = (failed_ ? Color::hex(0xf07a6a) : Color::hex(kOrangeHi)).alpha(a * std::clamp((resultsT_ - 0.25f) / 0.3f, 0.f, 1.f));
        f.bold.draw(g, verdictSub(stars, pct), W * 0.5f, 290, sub);

        // The panel.
        const float pw = 1400, ph = 520, px = (W - pw) * 0.5f, py = 340 + 40 * (1 - k);
        const float pa = a * k;
        panel(g, px, py, pw, ph, pa);
        g.rect(px + 18, py + 24, 5, 104, hue.alpha(pa));
        const float lx = px + 56, leftW = 784;
        TextStyle hs;
        hs.align = kLeft | kBaseline, hs.size = 46, hs.color = Color::hex(kCream, pa);
        f.title.draw(g, s_.song.title, lx, py + 72, hs);
        hs.size = 24, hs.color = Color::hex(kCream, 0.55f * pa);
        f.body.draw(g, s_.song.artist, lx, py + 108, hs);
        // The player: who played what.
        {
            char who[96];
            std::snprintf(who, sizeof who, "P%d  ·  %s  ·  %s", s_.player + 1, partName(s_.part), difficultyName(s_.difficulty));
            TextStyle cs;
            cs.align = kLeft | kMiddle, cs.size = 18, cs.tracking = 0.18f;
            std::string label = who;
            for (char& ch : label) ch = char(std::toupper(static_cast<unsigned char>(ch)));
            const float cw = f.bold.measure(label, cs.size, cs.tracking) + 36;
            g.roundRect(lx, py + 130, cw, 36, 18, hue.alpha(0.16f * pa));
            g.roundRectOutline(lx, py + 130, cw, 36, 18, 1.5f, hue.alpha(0.6f * pa));
            cs.color = Color::hex(kCream, 0.9f * pa);
            f.bold.draw(g, label, lx + 18, py + 149, cs);
        }

        // Score, counting up; the stars light one by one.
        const float c = std::clamp((resultsT_ - 0.3f) / 0.9f, 0.f, 1.f);
        char buf[64];
        std::snprintf(buf, sizeof buf, "%lld", (long long)std::llround(double(st.score) * easeOutCubic(c)));
        TextStyle ss;
        ss.align = kLeft | kBaseline, ss.size = 96, ss.color = Color::hex(kCream, pa);
        f.title.draw(g, buf, lx, py + 290, ss);
        TextStyle sl;
        sl.align = kLeft | kBaseline, sl.size = 16, sl.tracking = 0.2f, sl.color = Color::hex(kCream, 0.45f * pa);
        f.bold.draw(g, "SCORE", lx + 4, py + 212, sl);
        for (int s = 0; s < 5; ++s) {
            const float at = 0.6f + 0.16f * float(s);
            const bool on = s < stars && !failed_ && resultsT_ > at;
            const float bump = on ? 1 + 0.4f * std::max(0.f, 1 - (resultsT_ - at) / 0.25f) : 1;
            const float sx = lx + leftW - float(5 - s) * 64 + 32, sy = py + 258;
            TextStyle is;
            is.align = kCenter | kMiddle, is.size = 58 * bump;
            if (on) {
                is.glow = 0.4f, is.color = Color::hex(kOrange, 0.6f * pa);
                f.icons.draw(g, f.icon("star"), sx, sy, is);
                is.glow = 0;
            }
            is.color = (on ? Color::hex(kOrangeHi) : Color(1, 1, 1, 0.12f)).alpha(pa);
            f.icons.draw(g, f.icon("star"), sx, sy, is);
        }
        struct Fact {
            const char* label;
            std::string value;
        };
        const Fact facts[4] = {{"NOTES HIT", std::to_string(pct) + "%"},
                               {"BEST STREAK", std::to_string(st.bestStreak)},
                               {drums_ ? "OVERDRIVE PHRASES" : "STAR POWER PHRASES", std::to_string(st.phrasesHit) + " / " + std::to_string(track_->phrases.size())},
                               {"MISSED", std::to_string(st.missed + st.overstrums)}};
        for (int i = 0; i < 4; ++i) {
            const float fx = lx + float(i) * 200, fy = py + 334;
            g.roundRect(fx, fy, 184, 100, 12, Color(1, 1, 1, 0.045f * pa));
            TextStyle l;
            l.align = kLeft | kBaseline, l.size = 15, l.tracking = 0.14f, l.color = Color::hex(kCream, 0.5f * pa);
            f.bold.draw(g, facts[i].label, fx + 16, fy + 32, l);
            l.size = 40, l.tracking = 0, l.color = Color::hex(kCream, pa);
            f.title.draw(g, facts[i].value, fx + 16, fy + 82, l);
        }
        // Notes hit, as a bar under the tiles.
        const float bx = lx, by = py + 458, bw = leftW - 16;
        g.roundRect(bx, by, bw, 10, 5, Color(1, 1, 1, 0.07f * pa));
        g.roundRect(bx, by, bw * float(pct) / 100.f * easeOutCubic(c), 10, 5, hue.alpha(0.9f * pa));

        // What next.
        const float mx = px + 56 + leftW + 64;
        g.rect(mx - 32, py + 40, 2, ph - 80, Color(1, 1, 1, 0.06f * pa));
        const float mw = px + pw - 56 - mx;
        TextStyle wn;
        wn.align = kLeft | kBaseline, wn.size = 16, wn.tracking = 0.2f, wn.color = Color::hex(kCream, 0.45f * pa);
        f.bold.draw(g, "WHAT NEXT?", mx, py + 72, wn);
        if (resultsT_ > 1.2f) {
            const float ma = pa * std::clamp((resultsT_ - 1.2f) / 0.3f, 0.f, 1.f);
            std::vector<std::string> labels;
            for (ResultRow r : resultRows()) labels.push_back(resultLabel(r));
            menuRows(g, labels, mx, py + 100, mw, ma, 26, 66, 16);
        }
    }

    int starsOf(const PlayStats& st) const {
        const double base = double(st.total) * (drums_ ? 25 : 50);
        if (base <= 0) return 3;
        const double r = double(st.score) / base;
        return r >= 2.8 ? 5 : r >= 2.0 ? 4 : r >= 1.2 ? 3 : r >= 0.6 ? 2 : 1;
    }

    enum class Phase { Playing, Paused, Results };

    App& app_;
    PlaySession s_;
    const Track* track_ = nullptr;
    bool drums_ = false;
    int lanes_ = 5;
    bool autoplay_ = false;
    bool wasMusicPaused_ = true;
    bool loaded_ = false;
    Image highway_, noteBase_, noteOver_, hopoBase_, hopoOver_, padBase_, padOver_, kickBase_, kickOver_;

    SongPlayer player_;
    std::unique_ptr<Band> band_;
    PlayRules* rules_ = nullptr;  // the band's player 0 (this screen's player)
    float scale_ = 0.9f;          // Highway Size
    float noteK_ = 1.15f;         // Note Size
    Phase phase_ = Phase::Playing;
    double now_ = -kLeadIn;
    float t_ = 0, fade_ = 0;
    bool closing_ = false, failed_ = false;
    float failT_ = 0, resultsT_ = 0;
    int menuSel_ = 0;

    // input edges
    uint8_t prevFrets_ = 0, prevDrums_ = 0, held_ = 0;
    bool prevStrum_ = false, prevUp_ = true, prevDown_ = true, prevSp_ = true, prevStart_ = true, startEdge_ = false;
    size_t botNext_ = 0;
    uint8_t botFrets_ = 0;

    // effects
    float flash_[5] = {}, bump_[5] = {};
    float kickBump_ = 0, whammyAmt_ = 0, sparkT_ = 0;
    Mat4 fogTilt_;
    float fogFarY_ = 0, fogStrikeY_ = 1, fogLen_ = 1500;  // setupFog()
    float whammyIn_ = 0, whammyPos_ = 0;  // the bar now (input); its depth, smoothed while sustaining
    float whamDepth_ = 0;                  // how far down the bar is, 0..1 (a key: ramped)
    bool whamDigital_ = false, whamKey_ = false;  // the whammy is a key / button; it is held
    float whamHist_[kWhamHist] = {};
    int whamHead_ = 0;
    float whamAcc_ = 0;
    uint8_t susLanes_ = 0;  // lanes of the sustains held now (their buttons stay up)
    std::vector<Shard> shards_;
    std::vector<Bit> confetti_;
    uint32_t rng_ = 0x9e3779b9u;
    std::vector<Rect> rowRects_;  // the menu rows drawn this frame (the mouse)
    Rect panelRect_;
    float kickFlash_ = 0, missFlash_ = 0, spBurst_ = 0, multBump_ = 0;
    float accent_ = 0, spGlow_ = 0;
    double shownScore_ = 0;
    std::string toast_;
    float toastT_ = 0, toastLen_ = 1;
    bool toastSp_ = false;
    int lastCount_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeGameplayScreen(App& app, PlaySession session) {
    return std::make_unique<GameplayScreen>(app, std::move(session));
}

}  // namespace gd00
