// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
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
enum class GameMode : uint8_t { Solo, Coop, FaceOff, ProFaceOff, Battle, Boss, Band };  // Band: GHWT's p3 / p4 quickplay (wave 12)
// Players in a match: GHWT's band has up to four (three highways and the singer, who is not a Match side).
constexpr int kMaxPlayers = 4;
using FrameInputs = std::array<FrameInput, kMaxPlayers>;
const char* gameModeName(GameMode m);
// From game_mode's key (p2_career / p2_coop: co-op, p2_faceoff, p2_pro_faceoff, p2_battle) and boss_battle.
GameMode gameModeFromKey(uint32_t gameMode, bool boss);

// battlemode_powerups (guitar_battle.qb) [C data].
struct BattlePowerup {
    uint32_t name = 0;  // Lightning, DifficultyUp, DoubleNotes, PowerUpSteal, LeftyNotes, BrokenString, WhammyAttack, Mines, blackout
    std::string text, altText;
    int weight = 0, weightLow = 0, weightLosing = 0;
    int drainMs = 5000;
    std::array<int, 4> flicker{2, 2, 3, 3}, repair{0, 0, 0, 0};
    std::array<float, 4> killRate{0.4f, 0.3f, 0.25f, 0.2f};
    int easyDrain = 0;  // blackout's params.easy_drain (Easy adds this to the drain) [C data guitar_battle.qb].
    bool immediate = false, noAiDamage = false, fireBolt = false;
    uint32_t cardTexture = 0;
};
// Guitar Hero: Metallica's eight-nine power-up set (battlemode_powerups,
// guitar_battle.qb): GH3's first seven, then Mines and blackout ("Hit The
// Lights"); GH3's eighth, DeathLick, is gone and Metallica has no battle
// sudden death [C data; verified against our disc's guitar_battle.qb].
// Mapped by `name` so the index is these regardless of the table's order.
enum Attack : int { kLightning, kDifficultyUp, kDoubleNotes, kSteal, kLefty, kBrokenString, kWhammy, kMines, kBlackout, kAttacks };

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
    std::array<Part, kMaxPlayers> part{Part::Guitar, Part::Guitar, Part::Guitar, Part::Guitar};
    // GHWT drums per player (wave 12): the drum chart instead of `part`.
    std::array<bool, kMaxPlayers> drums{};
    std::array<int, kMaxPlayers> difficulty{3, 3, 3, 3};
    std::array<bool, kMaxPlayers> autoplay{};
    std::array<bool, kMaxPlayers> autoplayFires{true, true, true, true};  // battle: autoplay fires its cards (walks: player 2 holds them in sudden death)
    std::array<double, kMaxPlayers> travelMs{1500, 1500, 1500, 1500};  // each highway's scroll_time - destroy_time (the fill look-ahead)
    float hopoScale = 2.95f;
    bool noFail = false;
    bool useCoopTracks = false;                    // the song's use_coop_notetracks [C setup_gemarrays]
    bool endCredits = false;                       // end_credits = 1: no health loss [C 0x8210FD18]
    // Battle: sudden death (every new card Death Drain), the saved health [C GuitarEvent_SongWon].
    bool suddenDeath = false;
    std::array<float, kMaxPlayers> startHealth{1.0f, 1.0f, 1.0f, 1.0f};
    // A mid-song start (current_starttime, ms): the gem iterators begin
    // there, so earlier notes are never made [C script start_gem_scroller].
    double startMs = 0;
    // The judge's input offset (ms): time_input_offset - lag_calibration [C script gem_scroller].
    float inputOffsetMs = 0;
    uint32_t seed = 0x47483307;
    // The band (GameMode::Band): a singer besides the Match's sides (one more member).
    bool bandSinger = false;
};

// The players of one song and the rules between them: co-op's shared run
// and Star Power, face-off's sections and score scale, battle's cards and
// attacks, the boss bot. Rendering-free (L17); docs/modes.md.
class Match {
public:
    Match();
    ~Match();
    // `g` gives the battle tables and boss props (null: no battle data).
    bool start(const Chart& chart, const Tuning& tuning, const Globals* g, const MatchSetup& setup, uint32_t bossProps, std::string& err);
    // One 60 Hz game frame; `in` the players' live input (ignored for autoplay / the bot).
    void frame(double nowMs, double dtMs, const FrameInputs& in);

    int players() const { return n_; }
    // The players' events of the last frame stay until this (the caller reads them first).
    void clearEvents() {
        for (int i = 0; i < n_; ++i) sides_[size_t(i)].player->clearEvents();
    }
    GameMode mode() const { return setup_.mode; }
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
    int phraseCount(int i) const { return sides_[size_t(i)].phraseCount; }
    int maxNotes(int i) const { return sides_[size_t(i)].maxNotes; }

    // The song is decided before its end: a co-op fail, a battle KO, a boss beaten / the player beaten.
    enum class Outcome { None, Failed, P1Wins, P2Wins };
    Outcome outcome() const { return outcome_; }
    // At the song's end: who won (face-off by score, battle by health) [C GuitarEvent_SongWon_Spawned].
    int winnerAtEnd() const;

    // -- co-op Star Power: the raise-axe prompt (show_coop_raise_axe_for_starpower) [C 0x82112850].
    double raiseAxeStart() const { return raiseAxeStart_; }
    bool raiseAxeShowing(double now) const { return raiseAxeStart_ >= 0 && now < raiseAxeStart_ + kRaiseAxeMs; }
    // The player who raised first (0 / 1): the prompt shows on the other's
    // side, P1 raising -> P2's (865,240), P2 -> P1's (415,240) [C 0x82112850].
    int raiseAxeBy() const { return raiseAxeBy_; }
    static constexpr double kRaiseAxeMs = 1240;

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
        int whammyLeft = -1;
        bool whammyUp = true;
        // Hit The Lights (blackout): the victim's highway blacked out until this
        // time; purely a view obstruction, no judge / health effect (the highway
        // renderer reads it) [C script battle_blackout_attack guitar_battle.qb].
        double blackoutUntil = -1;
        // Mines: the mine window on the victim (battle_mine_attack sets
        // other_player_status.mine_attack = time + drain); FillInputArrayForBattle
        // puts mine gems on the highway for it [C script guitar_battle.qb]. The
        // mine gems and their strum damage are not yet reproduced (note-track /
        // judge work) -- the window and the attack's book-keeping are.
        double mineUntil = -1;
        double deathLickRate = -1, deathLickNext = -1;
        int flickerF = 0;
        std::vector<int8_t> flicker;  // per live note: >0 hidden for that many flicker events
        int flickerFrame = 0;
        std::vector<int> phraseCard;  // the card rolled for each phrase (-1 none)
        int selection = -1;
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

    // -- Metallica's band (GameMode::Band; the game's cooperative p2-p4 modes), docs/FINDINGS.md "The band meter".
    // The members: the sides plus the singer (MatchSetup::bandSinger), the mode's num_players [C 0x82124900].
    int bandMembers() const { return n_ + (setup_.bandSinger ? 1 : 0); }
    // The band meter: band_ids[band].current_health, 1.0 at the start [C
    // script crowd_reset], 0 .. health_scale. Each change of a member's
    // meter adds change / members x band_health_mult (1.0; the singer
    // band_health_mult_vocals, 2.1), or x band_zero_health_mult (2.0; the
    // singer band_zero_health_mult_vocals, 3.15) for a loss while the
    // member's meter is at 0 [C 0x82124900]. The song fails when it reaches
    // 0 (checked after each miss in a cooperative mode) [C 0x82125A20 at 0x82126098-0x821260d4].
    float bandMeter() const { return bandMeter_; }
    // One change of a member's meter (the sides' come from Player; the singer's from the screen) [C 0x82124900].
    void bandChange(float delta, float before, bool vocals);
    // A member at 0 is out ("dead") until a hit or a band mate's Star Power brings it back.
    static bool bandDead(float health) { return health <= 0; }
    // A member's Star Power deploys: every other member under 1.0 gains
    // band_max_star_power_health_boost x (1 - meter); the band meter does not
    // move [C script star_power_boost_other_band_members: SetPlayerInfo
    // current_health]. `from` a side, or -1 the singer. The singer's own meter: bandBoosted().
    void bandStarPower(int from);
    float bandBoosted(float health) const { return health < 1.0f ? health + band_.spBoost * (1.0f - health) : health; }
    struct BandTweaks {
        float mult = 1.0f, multVocals = 2.1f, zeroMult = 2.0f, zeroMultVocals = 3.15f;  // [C data band_health_mult*, band_zero_health_mult*]
        float spBoost = 0.25f;                                                       // [C data band_max_star_power_health_boost]
        std::array<float, 4> multiplier{1.0f, 1.167f, 1.333f, 1.5f};                 // [C data health_band_multiplier]
    };
    const BandTweaks& bandTweaks() const { return band_; }
    // The band's Star Power pool (band_ids[0]; player.h BandStarPower), shared
    // by the sides and the singer (SongScreen hands it to VocalPlayer).
    BandStarPower& bandStarPowerPool() { return bandSp_; }
    const BandStarPower& bandStarPowerPool() const { return bandSp_; }

private:
    void fill(Side& s, int idx, double now);
    void battleFrame(double now, double dt, FrameInputs& in);
    void award(int who, int card, double now, bool steal);
    void fire(int who, double now);
    int select(int who);
    void startAttack(int victim, int card, int drainMs, double now);
    void bossInput(Side& s, double now, double dt, FrameInput& in);
    void bossDamage(int card, int drainMs, double now);
    void applyBossMisses(double now);
    int other(int i) const { return 1 - i; }
    uint8_t doubled(uint8_t frets, int diff) const;
    static void scoreInfo(Side& s, const NoteTrack& t);

    MatchSetup setup_;
    const Tuning* tuning_ = nullptr;
    std::array<Side, kMaxPlayers> sides_;
    int n_ = 1;
    BattleData data_;
    BossProps boss_;
    Outcome outcome_ = Outcome::None;
    double lastNoteEnd_ = 0;
    double raiseAxeStart_ = -1;
    int raiseAxeBy_ = 0;
    std::array<bool, 2> starReady_{};
    std::mt19937 rng_;
    Counters counters_;
    double deathLickAt_ = -1;  // the boss song's scripted Death Drain (boss_battle_begin_deathlick)
    struct BossDamage {
        int card = 0;
        double start = 0, end = 0, nextAt = 0;
        size_t startIndex = 0;
        float pct = 0, fraction = 0;
    };
    std::vector<BossDamage> bossDamage_;
    BandTweaks band_;
    float bandMeter_ = 1.0f;
    BandStarPower bandSp_;
};
