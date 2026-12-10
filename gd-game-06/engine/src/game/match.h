// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <functional>

#include "script/random.h"

#include <array>
#include <optional>
#include <cmath>
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "game/autoplay.h"
#include "game/chart.h"
#include "game/note_track.h"
#include "game/player.h"
#include "game/tuning.h"

class Globals;

// GH3's game modes (game_mode; boss songs set boss_battle) [C scripts
// main_menu_select_*, mp_select_mode_menu_select_mode, start_gem_scroller].
enum class GameMode : uint8_t { Solo, Coop, FaceOff, ProFaceOff, Battle, Boss };
const char* gameModeName(GameMode m);
// From game_mode's key (p2_career / p2_coop / p2_quickplay: co-op, p2_faceoff, p2_pro_faceoff, p2_battle) and boss_battle.
GameMode gameModeFromKey(uint32_t gameMode, bool boss);

// battlemode_powerups (guitar_battle.qb) [C data].
struct BattlePowerup {
    uint32_t name = 0;  // Lightning, DifficultyUp, DoubleNotes, PowerUpSteal, LeftyNotes, BrokenString, WhammyAttack, DeathLick
    std::string text, altText;
    int weight = 0, weightLow = 0, weightLosing = 0;
    int drainMs = 5000;
    std::array<int, 4> flicker{2, 2, 3, 3}, repair{0, 0, 0, 0};
    std::array<float, 4> killRate{0.4f, 0.3f, 0.25f, 0.2f};
    bool immediate = false, noAiDamage = false, fireBolt = false;
    uint32_t cardTexture = 0;
};
enum Attack : int { kLightning, kDifficultyUp, kDoubleNotes, kSteal, kLefty, kBrokenString, kWhammy, kDeathLick, kAttacks };

// A boss's props (Boss_TomMorello_Props ...) [C data guitar_boss.qb].
struct BossProps {
    uint32_t key = 0;
    std::string name;
    std::array<float, 4> gain{}, loss{}, powerUpMissed{}, whammySpeed{}, brokenSpeed{}, brokenMissed{};
    std::vector<int> powerUps;  // indices into the powerups table
};

struct BattleData {
    std::vector<BattlePowerup> powerups;
    std::array<int, 4> drainOffset{0, 1500, 3000, 4500};  // battle_*_drain_offset [C data]
    int maxCards = 3;                                      // max_num_powerups [C data]
    bool load(const Globals& g);
    bool loadBoss(const Globals& g, uint32_t props, BossProps& out) const;
};

struct MatchSetup {
    GameMode mode = GameMode::Solo;
    int players = 1;
    std::array<Part, 2> part{Part::Guitar, Part::Guitar};
    std::array<int, 2> difficulty{3, 3};
    std::array<bool, 2> autoplay{false, false};
    std::array<bool, 2> autoplayFires{true, true};  // battle: autoplay fires its cards (walks: player 2 holds them in sudden death)
    std::array<double, 2> travelMs{1500, 1500};  // each highway's scroll_time - destroy_time (the fill look-ahead)
    // user_options.lag_calibration as stored (its value c > 999 moves the gems: gemLeadMs).
    double lagCalibration = 0;
    // time_gem_offset (ms) as call_startup_scripts sets it (gameplay-notes-r2.md
    // Round 23): default_gem_offset + the song's gem_offset (+ the slowed
    // training adjustment); see platformGemOffset. Unset: the global
    // time_gem_offset is read. The live port sets it from Enhanced > Timing Offset (D18).
    std::optional<double> gemOffsetMs;
    float hopoScale = 2.95f;
    bool noFail = false;
    bool useCoopTracks = false;                    // the song's use_coop_notetracks [C setup_gemarrays]
    // game_mode = p2_coop (online co-op; gameplay-notes-r2.md B3): its star
    // power deploys only through the network path, so offline a press shows
    // the raise-axe prompt and nothing activates.
    bool coopNetworkDeploy = false;
    // game_mode = p2_career (co-op career): the whammy add stays
    // star_power_whammy_add (3.3333), not _coop (gameplay-notes-r2.md G-17 / G-19).
    bool coopCareer = false;
    // No start invincible time: true unless game_mode is p1_quickplay,
    // p1_career, p2_coop or p2_quickplay (gameplay-notes-r2.md Round 21). Set by whoever starts the song.
    bool training = false;
    bool endCredits = false;                       // end_credits = 1: no health loss [C 0x8210FD18]
    // Battle: sudden death (every new card Death Drain), the saved health [C GuitarEvent_SongWon].
    bool suddenDeath = false;
    std::array<float, 2> startHealth{1.0f, 1.0f};
    // Sudden death (gameplay-notes-r2.md Round 16): each player's saved cards
    // (save_current_powerups_pN, in order), given back through battlemode_ready
    // without the "attack ready" text at the intro's HUD move (song ms).
    std::array<std::vector<int>, 2> savedCards{};
    double savedCardsAtMs = 0;
    // A mid-song start (current_starttime, ms): the gem iterators begin
    // there, so earlier notes are never made [C script start_gem_scroller].
    double startMs = 0;
    // The judge's input offset (ms): time_input_offset - lag_calibration [C script gem_scroller].
    float inputOffsetMs = 0;
    float speed = 1.0f;
    // The script generator A (stage.md 2.2) the battle choice draws from;
    // null: the match's own, seeded at the start-up seed.
    ScriptRandom* random = nullptr;  // practice speed (current_speedfactor, G-34): the judge window x it
    uint32_t seed = 0x47483307;
};

// The players of one song and the rules between them: co-op's shared run
// and Star Power, face-off's sections and score scale, battle's cards and
// attacks, the boss bot. Rendering-free (L17); docs/modes.md.
// How far ahead of the song time a note's gems are made (ms; gameplay-notes-r2.md G-23 follow-up 2).
// calc_health_invincible_time (gameplay-notes-r2.md Round 21): the
// invincible time's share of the song end time, in %, for player `player`.
float invinciblePercent(const MatchSetup& setup, const Tuning& tuning, int diffP1, int diffP2, int player);
double gemLeadMs(const Globals* g, int difficulty, bool twoPlayers, double lagCalibration, std::optional<double> gemOffsetMs = std::nullopt);
// The Xbox 360's time_gem_offset (Round 23): xenon_gem_offset (-66) + the
// song's gem_offset; slowed training (game_mode training, current_speedfactor
// != 1.0, not the practice-section menu) adds xenon_practice_mode_geminput_offset (53).
double platformGemOffset(const Globals* g, const Tuning& tuning, int songGemOffset, bool slowedTraining);

class Match {
public:
    Match();
    ~Match();
    // `g` gives the battle tables and boss props (null: no battle data).
    bool start(const Chart& chart, const Tuning& tuning, const Globals* g, const MatchSetup& setup, uint32_t bossProps, std::string& err);
    // One 60 Hz game frame; `in` the players' live input (ignored for autoplay / the bot).
    void frame(double nowMs, double dtMs, const std::array<FrameInput, 2>& in);

    int players() const { return n_; }
    // The players' events of the last frame stay until this (the caller reads them first).
    void clearEvents() {
        for (int i = 0; i < n_; ++i) sides_[size_t(i)].player->clearEvents();
    }
    GameMode mode() const { return setup_.mode; }
    // --replay: the values the scripts' next random draws return (a revision
    // 2 tape line's `gen` values, tapes.md "Random column revisions").
    void setRandomFeed(std::deque<int32_t> attack, std::deque<int32_t> string) {
        random().setFeed(std::move(attack), std::move(string));
    }
    // A player's autoplay bot miss rate (every n-th note missed, 0 = none;
    // Autoplay::setMissEvery). No effect on a player with no autoplay bot.
    void setAutoplayMiss(int player, int every) {
        if (player >= 0 && player < n_ && sides_[size_t(player)].autoplay) sides_[size_t(player)].autoplay->setMissEvery(every);
    }
    const MatchSetup& setup() const { return setup_; }
    Player& player(int i) { return *sides_[size_t(i)].player; }
    const Player& player(int i) const { return *sides_[size_t(i)].player; }
    const NoteTrack& track(int i) const { return sides_[size_t(i)].live; }
    // The input the judge got last frame (the frets shown held on the highway).
    const FrameInput& shownInput(int i) const { return sides_[size_t(i)].lastIn; }
    // The last note time + its length of either player's full chart (ms).
    double lastNoteEndMs() const { return lastNoteEnd_; }
    // Per player: the base score (CalcSongScoreInfo), Star Power phrases and notes of the full chart.
    double baseScore(int i) const { return sides_[size_t(i)].baseScore; }
    // G-30: 50 x gems + the notes' baseSustainPoints.
    static double baseScore(const NoteTrack& t);
    // G-29: the stars the disc's song-won script gives (5 / 4 / 3). The live
    // game runs that script (ui/front_end.cpp); this is its rule, for tests.
    static int stars(double score, double baseScore);
    int phraseCount(int i) const { return sides_[size_t(i)].phraseCount; }
    int maxNotes(int i) const { return sides_[size_t(i)].maxNotes; }

    // The song is decided before its end: a co-op fail, a battle KO, a boss beaten / the player beaten.
    enum class Outcome { None, Failed, P1Wins, P2Wins };
    Outcome outcome() const { return outcome_; }
    // At the song's end: who won (face-off by score, battle by health) [C GuitarEvent_SongWon_Spawned].
    int winnerAtEnd() const;

    // -- co-op Star Power: the raise-axe prompt (show_coop_raise_axe_for_starpower) [C 0x82112850].
    double raiseAxeStart() const { return raiseAxeStart_; }
    // showing_raise_axe (gameplay-notes-r2.md Round 13): set by the prompt
    // script's first run, cleared when its waits end.
    bool raiseAxeShowing(double /*now*/) const { return raiseAxeShowing_; }
    // The player who raised first (0 / 1): the prompt shows on the other's
    // side, P1 raising -> P2's (865,240), P2 -> P1's (415,240) [C 0x82112850].
    int raiseAxeBy() const { return raiseAxeBy_; }

    // -- battle state (the HUD and highway read it)
    struct BattleSide {
        std::vector<int> cards;  // the hand, a stack (top = back)
        int lastSelected = -1, finalBlow = -1, attacks = 0, received = 0;
        double shakeUntil = -1, doubleUntil = -1, leftyUntil = -1, stealAt = -1;
        double diffUpUntil = -1, holdDiffUp = 0;
        bool diffUpWaiting = false, diffUpActive = false;
        bool leftyGems = false;   // gems drawn mirrored (lefthanded_gems)
        double leftyButtonsAt = -1, leftyBackAt = -1;
        bool leftyButtons = false;  // the fret buttons mirrored (lefthanded_button_ups)
        double leftyEnd = -1;
        std::array<int, 5> broken{};  // presses left per broken fret
        uint8_t brokenMask = 0;
        uint8_t brokenMending = 0;  // frets whose last repair press was this frame (still dead, Round 28 4)
        int whammyLeft = -1;
        bool whammyUp = true;
        double deathLickRate = -1, deathLickNext = -1;
        int flickerF = 0;
        std::vector<int8_t> flicker;  // per live note: >0 hidden for that many flicker events
        int flickerFrame = 0;
        std::vector<int> phraseCard;  // the card rolled for each phrase (-1 none)
        int selection = -1;
        size_t gemsSeen = 0;  // live notes whose gem creation was looked at (the selection)
        uint8_t lastRaw = 0;
        double highwayPushAt = -1e9;  // hammer_highway (the attack hit)
        // A steal on this player (animate_steal): the open hand from
        // `stealOpenAt` (a game frame after the hit) for 0.5 s; at `stealAt`
        // the top card is taken (`stealCard`, `stealTakeAt`) and flies to the
        // thief for 0.5 s, given at `stealGiveAt` [C scripts battle_steal, animate_steal].
        double stealOpenAt = -1e9, stealTakeAt = -1e9, stealGiveAt = -1;
        int stealCard = -1;
        // The HUD's battle pieces [C scripts attack_bolt, battle_death_lick]:
        // this player's last bolt (fire_bolt cards: 60 deg; Death Drain: 80),
        // the Death Drain on this player since `deathAt`.
        double boltAt = -1e9;
        float boltAngle = 60;
        double deathAt = -1e9;
        std::string text;             // the attack name shown
        double textAt = -1e9;
    };
    // One player: the charts, the live input array, the judge, the bot.
    struct Side {
        std::array<NoteTrack, 4> src;  // battle / boss: every difficulty (Difficulty Up)
        bool incremental = false;      // battle / boss: notes enter `live` as the fill window reaches them
        NoteTrack live;
        std::array<size_t, 4> pos{};
        std::array<int, 4> phraseOffset{};
        double filledTo = -1e18;
        int diff = 3, curDiff = 3;
        std::unique_ptr<Player> player;
        std::unique_ptr<Autoplay> autoplay;
        FrameInput lastIn;
        double baseScore = 0, simBotScore = 0;
        int phraseCount = 0, maxNotes = 0;
        BattleSide battle;
        // The boss bot (CheckButtonsBoss 0x821096E8) [C].
        bool bot = false;
        size_t botNext = 0, lastResponse = 0;
        uint8_t botPattern = 0;
        bool botStrum = false;
        // The checker's frets and strum of the frame before: judged one frame
        // later, as the game's autoplay (gameplay-guitar.md 2).
        uint8_t botLateFrets = 0;
        bool botLateStrum = false;
        int botHammer = 0, botDelay = 100;
        double botHold = 0, botWhammyAt = 0, botBrokenAt = 0;
        std::vector<uint8_t> botMiss;  // per live note: frets the bot leaves out (ApplyBossBattleGemMisses)
    };
    const BattleSide& battle(int i) const { return sides_[size_t(i)].battle; }
    bool battleMode() const { return setup_.mode == GameMode::Battle || setup_.mode == GameMode::Boss; }
    const BattleData& battleData() const { return data_; }
    const BossProps& boss() const { return boss_; }
    // A live note hidden by Amp Overload's flicker [C 0x821195C0].
    bool gemHidden(int side, size_t note) const;
    // Counters (walks): attacks fired / received per player, cards awarded.
    struct Counters {
        std::array<int, 2> fired{}, received{}, cards{}, stolen{}, repaired{}, forcedMisses{};
        std::array<std::array<int, kAttacks>, 2> byAttack{};
        int suddenDeaths = 0, raiseAxe = 0, coopActivations = 0;
    };
    const Counters& counters() const { return counters_; }

private:
    void fill(Side& s, double now);
    void battleFrame(double now, double dt, std::array<FrameInput, 2>& in);
    void award(int who, int card, double now, bool steal, bool text = true);
    void fire(int who, double now);
    int select(int who);
    void startAttack(int victim, int card, int drainMs, double now);
    void bossInput(Side& s, double now, double dt, FrameInput& in);
    void bossDamage(int card, int drainMs, double now);
    void applyBossMisses(double now);
    int other(int i) const { return 1 - i; }
    uint8_t doubled(uint8_t frets, int diff) const;
    void scoreInfo(Side& s, const NoteTrack& t) const;

    MatchSetup setup_;
    const Tuning* tuning_ = nullptr;
    std::array<Side, 2> sides_;
    int n_ = 1;
    BattleData data_;
    BossProps boss_;
    Outcome outcome_ = Outcome::None;
    bool savedCardsGiven_ = false;
    double lastNoteEnd_ = 0;
    float simPpn_ = 50, simPpnpb_ = 25;  // CalcSongScoreInfo's points per note / per beat
    double raiseAxeStart_ = -1;  // the prompt script's first run (song ms), -1: none
    int raiseAxeBy_ = 0;
    // show_coop_raise_axe_for_starpower: queued on the first press, run from
    // the next frame; its waits (0.2 s, 8 x 0.13 s) in frame deltas.
    bool raiseAxeQueued_ = false, raiseAxeShowing_ = false;
    int raiseAxeWait_ = 0;
    float raiseAxeAcc_ = 0;
    std::array<bool, 2> starReady_{};
    std::mt19937 rng_;
    ScriptRandom ownRandom_;
    ScriptRandom& random() { return setup_.random ? *setup_.random : ownRandom_; }
    Counters counters_;
    double deathLickAt_ = -1;  // the boss song's scripted Death Drain (boss_battle_begin_deathlick)
    struct BossDamage {
        int card = 0;
        double start = 0, end = 0, nextAt = 0;
        size_t startIndex = 0;
        float pct = 0, fraction = 0;
    };
    std::vector<BossDamage> bossDamage_;
};

// The song's end when played to it (gameplay-guitar.md 8, MATCH G-20),
// shared by the song screen and --replay, as the original's script waits
// run it: on the song's first frame a wait of E - the lead-in start; then
// the 2 s win delay; on the frame it ends song_won is broadcast and the
// song-won transition starts, its scripts running the next frame (star power
// 0 for every player); after the transition's 8,000 ms the game is paused
// (the song timer stops from the next frame; the scripts keep running).
// A wait counts the deltas of the frames after the one it started on and
// ends on the first frame where the sum reaches its length, truncated to
// whole ms (boot.md 4.7): game time, not frame counts.
class SongEnd {
public:
    // E: the _ENDOFSONG marker's time when the marker list ends with it, else
    // the latest last-note end of the expert guitar and rhythm charts (and
    // the expert co-op ones with co-op note tracks), at least 2 ms; the
    // expert charts whatever the difficulty played [C scripts win_song,
    // get_song_end_time, get_song_end_time_for_array].
    static double endTimeMs(const Chart& chart, bool useCoopNotetracks);
    // Song_Win_Delay (s, default 2) and Default_SongWon_Transition's time
    // (default 8,000), in ms [C data].
    static double winDelayMs(const Globals& g);
    static double wonTransitionMs(const Globals& g);
    // Default_SongLost_Transition's time (default 8,000) [C data].
    static double lostTransitionMs(const Globals& g);
    // `leadInStartMs`: the song timer's value before its first step.
    void start(double endMs, double leadInStartMs, double winDelayMs, double transitionMs) {
        *this = SongEnd{};
        endMs_ = endMs, leadInStartMs_ = leadInStartMs, winDelayMs_ = winDelayMs, transitionMs_ = transitionMs;
    }
    // One game frame (after the song timer's step and the judge), `deltaS`
    // its frame time (0 while the game is paused by the pause menu: the
    // waits do not move). True on the frame song_won is broadcast.
    // `clockS`: the song clock (seconds, the deltas summed) after this frame's step.
    bool frame(float deltaS, Match& m, double clockS);
    // A walk's forced end: song_won on this frame.
    void forceWon();
    // The song failed on this frame: the song-lost transition's `ms`, counted
    // from the next frame, then the timer stops (MATCH G-28: the failing miss
    // on frame 1050, the last timer step on frame 1530, 480 frames later).
    // The songlost transition (gameplay-notes-r2.md F1): started on the
    // fail frame, its scripts run on the next frame (play_outro: star power
    // 0 for both players; the meter, runs, score and star power in use
    // kept), its `ms` read on the song clock as the won one (E4), t0 from
    // this frame's clock (s).
    void failed(double ms, double clockS) {
        if (stage_ >= Stage::TransitionWait) return;
        stage_ = Stage::TransitionWait, transitionMs_ = ms, lostOutro_ = true;
        wonT0_ = float(clockS) * 1000.0f, wonTimed_ = true;
    }
    // A boss battle's KO (player 1's meter at 0 or less on frame F, Round 30
    // 5): the song-fail event pauses the game on F and waits 0.2 s (a float32
    // countdown that counts F's own step and every later frame step, paused
    // or not); on its end (F + 12 at 1/60 s) it unpauses and starts the
    // song-lost transition as `failed` does, from that frame's clock. The
    // song clock holds from F + 1 until the wait ends (`timerRuns` false).
    // `deltaS`: this frame's step.
    void bossKo(double ms, float deltaS) {
        if (stage_ >= Stage::TransitionWait || stage_ == Stage::BossKoWait) return;
        transitionMs_ = ms;
        stage_ = Stage::BossKoWait, remainS_ = 0.2f;
        tick(deltaS);
    }
    // p2_battle KO (a player's meter at 0 or less on frame F): SongFailed ->
    // SongWon with battle_win = 1, which takes the plain song-won branch
    // (Transition_Play songwon, Transition_Wait, pausegame): the single-play
    // song-won rule unchanged, its 8000 ms timer from frame F's clock
    // (gameplay-notes-r2.md Round 19).
    void battleKo(double clockS) {
        if (stage_ >= Stage::Transition) return;
        stage_ = Stage::Transition, battle_ = false;
        wonT0_ = float(clockS) * 1000.0f, wonTimed_ = true;
    }
    // p2_battle: a song end with no fail takes GuitarEvent_SongWon_Spawned's
    // sudden-death branch: no transition; Wait 0.1 s (from the frame after
    // song_won), Wait 6 s (its start frame counted), then pausegame
    // (gameplay-notes-r2.md Round 17).
    void setBattle(bool battle) { battle_ = battle; }
    bool won() const { return stage_ >= Stage::Transition; }
    double endMs() const { return endMs_; }
    // False once the game is paused after the transition: from the next
    // frame on the song timer takes no step (the scripts' PauseGame; for
    // --replay, which runs no scripts).
    bool timerRuns() const { return stage_ != Stage::Paused && stage_ != Stage::BossKoWait; }

private:
    enum class Stage { Start, ToEnd, MovieStop, WinDelay, Transition, TransitionWait, BattleShort, BattleLong, Paused, BossKoWait };
    bool longWaitEnded();
    // A script wait of `ms` (truncated to whole ms): each frame's delta is
    // added to its elapsed seconds as a 32-bit float, the frame it starts on
    // included; it ends on the first frame the sum reaches the length
    // (gameplay-guitar.md 8, step 2).
    void wait(Stage next, double ms) { stage_ = next, waitS_ = float(std::trunc(ms) / 1000.0), summedS_ = 0.0f; }
    bool add(float deltaS) {
        summedS_ += deltaS;
        return summedS_ >= waitS_;
    }
    // A script wait as win_song runs it (gameplay-notes-r2.md Round 26): a
    // float32 countdown f32(trunc(ms) x 0.001) losing each frame's scaled
    // delta, stored as a float32.
    void countdown(Stage next, double ms) { stage_ = next, remainS_ = float(std::trunc(ms) * 0.001); }
    bool tick(float deltaS);
    float remainS_ = 0;
    Stage stage_ = Stage::Start;
    double endMs_ = 2, leadInStartMs_ = 0, winDelayMs_ = 2000, transitionMs_ = 8000;
    float waitS_ = 0, summedS_ = 0;
    bool lostOutro_ = false;       // the songlost transition's play_outro runs next frame
    float wonT0_ = 0;              // the song-won / songlost transition's start time (gameplay-notes-r2.md E4, F1)
    bool wonTimed_ = false;
    bool battle_ = false;
};
