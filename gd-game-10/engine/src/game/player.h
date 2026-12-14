// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <utility>
#include <vector>

#include "game/note_track.h"
#include "game/tuning.h"

// One player's gameplay: GH3's per-frame judge (GuitarInputLogicPerFrame,
// 0x8211FA28) with its scoring, sustains, Star Power and rock meter.
// Rendering-free (L17); the rules and their addresses are in
// docs/FINDINGS.md "Gameplay". Fed once per game frame.
struct FrameInput {
    uint8_t frets = 0;     // held, bit 0 green .. bit 4 orange
    bool strum = false;    // the strum bar moved this frame (a pad: any fret change)
    bool fretStrum = false;  // the strum came only from a fret press (a joypad, Require Strum off): Easy Chords
    bool starPower = false;  // Select held this frame (deploys at once) [C 0x82112D7C]
    bool tilt = false;       // the guitar tilted this frame (deploys after star_power_trigger_frames frames) [C 0x82112F28]
    float whammy = 0;      // 0 rest .. 1
    // Drums (wave 12): the pads struck this frame, in the drum track's lane
    // bits (bit 0 red .. 4 green, 5 kick; note_track.h buildDrumTrack).
    uint8_t pads = 0;
    // Drums: the pads of `pads` struck at or above
    // drum_accent_hit_velocity_threshold (80) [C 0x821201F8: the kit's six
    // velocity bytes, read only when the pad reports velocity]. The port's
    // inputs (SDL) carry no velocity, so a person's strikes leave it 0.
    uint8_t accentPads = 0;
};

// GHWT's band Star Power (band_ids[n]: star_power_amount and its HUD copy
// star_power_display_amount). In band scoring a member's Star Power gain goes
// to the band, / 3, capped at 100 [C 0x8213BC80, 0x8213A4E0]; a member can
// deploy once the band has 100 / 6 [C 0x82181D60], which the deploy takes at
// once; the member's Star Power then lasts as long as 50 would drain alone
// (playline_song_measure_time x 50 / star_power_drain_rate) while the display
// drains the 100 / 6 over it [C script star_power_activate_and_drain].
struct BandStarPower {
    static constexpr float kUsage = 100.0f / 6.0f;  // star_usage
    float amount = 0, display = 0;
    void add(float a) {
        amount = amount + a / 3.0f > 100.0f ? 100.0f : amount + a / 3.0f;
        display = display + a / 3.0f > 100.0f ? 100.0f : display + a / 3.0f;
    }
    bool ready() const { return amount >= kUsage; }
};

struct PlayerEvent {
    // Trigger: the Star Power trigger was pressed (Select / tilt) -- co-op's
    // raise-axe prompt and battle's attacks use it; BattlePhrase: a battle
    // star phrase completed (battlemode_ready) [C 0x8211E7B0].
    // StarHit: a note of an intact star phrase hit (star_hit_note); StarMiss:
    // the phrase in progress lost (star_miss_note) [C 0x8211E4E8, 0x8211E8B8];
    // SustainLost: a sustain released before its end (whammy_off finished = 0) [C 0x8211C9D0].
    enum class Kind { Hit, Miss, Overstrum, Hopo, StarPhrase, StarPowerOn, StarPowerOff, SustainDone, Failed, Trigger, BattlePhrase,
                      StarHit, StarMiss, SustainLost };
    Kind kind;
    int note = -1;
    double atMs = 0;
    bool strum = false;  // a miss's bum_note: a strum since the last hit or miss [C 0x8211F328]
};

struct PlayerStats {
    int64_t score = 0;
    int notesHit = 0, totalNotes = 0, currentRun = 0, bestRun = 0;
    int overstrums = 0, misses = 0, hopoHits = 0, phrasesCaptured = 0, starPowerUses = 0;
    float health = 1.0f;          // 0 .. 2 [C crowd_reset]
    float starPower = 0;          // 0 .. 100 [C 0x8210C5B8]
    bool starPowerActive = false;
    bool failed = false;
    int accentsHit = 0;  // drums: accented pads scored x drum_accent_score_mult
    // The run the multiplier is read from: current_run, in co-op both
    // players' runs added [C 0x8210A748].
    int multiplierRun = 0;
    double scoreExact = 0;        // the score as GH3 keeps it (a float, scaled in face-off)
    int multiplier() const;
};

// What changes with the game mode (docs/modes.md) [C addresses there].
struct PlayerRules {
    HealthMode health = HealthMode::Normal;  // the health_change_* table: normal, _battle, _boss
    // A boss (the bot in a boss battle): + gainpernote x 0.02 a hit, -
    // losspernote x 0.02 a miss, no red / green multiplier [C 0x8210F6A0, 0x8210FD18].
    bool boss = false;
    float bossGain = 0, bossLoss = 0;
    bool canFail = true;              // face-off and pro face-off never fail [C 0x8210FD18]
    bool negativeHealth = false;      // co-op: a player's health may go below 0
    bool starPower = true;            // battle / boss: star phrases give cards instead [C 0x8211E704]
    bool coop = false;                // co-op Star Power rates; activation by both players (Match)
    float scoreScale = 1.0f;          // face-off: (base_p1 + base_p2) x 0.5 / base_p [C 0x8210B9A0]
    float invinciblePct = -1;         // the invincibility window in % of the song (-1: by own difficulty)
    // end_credits = 1 (the credits song after Through the Fire and Flames):
    // CrowdDecrease takes no health [C 0x8210FD18, globals cached by 0x821062A8].
    bool endCredits = false;
    // Metallica's band (GameMode::Band; the game's cooperative p2-p4 modes):
    // with more than one player a hit's gain (good / star) is x
    // health_band_multiplier[base multiplier - 1], the base multiplier the
    // player's own run / 10 + 1 capped at 4 [C 0x821253F0 at
    // 0x82125790-0x82125814]; a miss at 0 still counts (its change goes to
    // the band meter) but the member's meter stays at 0 [C 0x82125A20 at
    // 0x82125da4, 0x82125ed4]. Each change is logged for the band meter
    // (Match) [C 0x82124900].
    bool band = false;
    std::array<float, 4> bandMultiplier{1.0f, 1.0f, 1.0f, 1.0f};
};

// One change of a member's meter, for Metallica's band meter: the change
// before the meter's clamps and the meter before it [C 0x821253F0 / 0x82125A20 -> 0x82124900].
struct HealthChange {
    float delta = 0, before = 0;
};

class Player {
public:
    // Enhanced > Forgiving Hammer-ons & Pull-offs (set by the app).
    static inline bool forgivingHopos = false;
    // Enhanced > Accessibility > Easy Chords (GDALL-039) [the port's]: a chord
    // counts when the shape is any non-empty part of it (no fret outside it),
    // and its sustain lasts while such a shape is held. Off: as the original.
    static inline bool easyChords = false;
    static bool chordShape(uint8_t shape, uint8_t frets) {
        return easyChords ? shape != 0 && (shape & ~frets) == 0 : shape == frets;
    }
    // Enhanced > CHEATS (issue #94; set by the app). maxMultiplier forces the
    // live score multiplier to its highest (x4, and x8 while Star Power is
    // active) from the first note, without building up a streak [C 0x8210BB40].
    // fullStarPower keeps the Star Power meter pinned at 100 during a song, so
    // it can always be deployed and never runs out. Both off by default and
    // inert when off (normal play).
    static inline bool maxMultiplier = false;
    static inline bool fullStarPower = false;
    // `inputOffsetMs`: the input offset (xenon_input_offset + the song's +
    // calibration) [C script gem_scroller]; 0 in the self-test.
    Player(const NoteTrack& track, const Tuning& tuning, int difficulty, bool noFail, float inputOffsetMs = 0);

    // One game frame at song time `nowMs` (dtMs since the last one).
    void frame(double nowMs, double dtMs, const FrameInput& in);
    const PlayerStats& stats() const { return st_; }
    const std::vector<PlayerEvent>& events() const { return events_; }
    void clearEvents() { events_.clear(); }
    size_t current() const { return cur_; }
    // A star note of this Star Power phrase was missed: its gems are normal
    // gems now (star_miss_note) [C 0x8211F56C].
    bool phraseLost(int phrase) const { return phrase >= 0 && size_t(phrase) < missedPhrase_.size() && missedPhrase_[size_t(phrase)]; }
    // The note index whose sustain is held, or -1.
    int sustaining() const { return sus_.note; }
    // The base (1x) sustain points of the held sustain not yet awarded. The
    // projected-stars base (song_hooks.cpp) must leave these out: the base
    // prefix counts a note's full sustain the instant its head is judged,
    // while the score accrues the sustain gradually as it is held, so without
    // this the projection ratio dips through every long sustain. 0 if none.
    int sustainUnawarded() const;
    // A mid-song start: the notes before `ms` are passed over (not judged;
    // their Star Power phrases cannot be completed).
    void startAt(double ms);
    // Song length for the invincibility window (health_invincible_time).
    void setSongLengthMs(double ms) { songLengthMs_ = ms; }
    void setRules(const PlayerRules& r) { rules_ = r; }
    // GHWT drums (wave 12): each pad of a gem is struck on its own inside the
    // hit window (FrameInput::pads); the gem counts once all its pads are hit.
    // No strum, sustain or HOPO; scoring, the multiplier, Star Power and the
    // rock meter are the guitar's. Star Power deploys from both cymbals
    // (yellow + orange) struck together [I: GHWT's manual; the judge's own
    // drum rules are not read from the binary yet, docs/FINDINGS.md "Drums"].
    void setDrums(bool on) { drums_ = on; }
    bool drums() const { return drums_; }
    // The pads of note `i` struck so far (drums).
    uint8_t padsHit(size_t i) const { return i < padsHit_.size() ? padsHit_[i] : 0; }
    const PlayerRules& rules() const { return rules_; }
    // Co-op: the other player (shared run for the multiplier, shared Star Power).
    void setPartner(Player* p) { partner_ = p; }
    // Frets that do not count (broken_string_mask: battle's Broken String /
    // Whammy attacks) [C 0x82100DA0].
    void setDeadFrets(uint8_t mask) { dead_ = mask; }
    uint8_t deadFrets() const { return dead_; }
    // One miss's worth of health loss (CrowdDecrease: Death Drain) [C 0x8210FD18].
    void damage(double now) { changeHealth(false, now); }
    void setHealth(float h) { st_.health = h; }
    // The band: the meter's changes since the last call (Match).
    std::vector<HealthChange> takeHealthChanges() { return std::exchange(healthChanges_, {}); }
    // Co-op: Star Power switched on by both players' triggers (Match).
    void activateStarPower(double now);
    // Sets the shared Star Power amount (co-op).
    void setStarPowerAmount(float a) { st_.starPower = a; }
    // The band's Star Power pool (BandStarPower; Match, band scoring): the
    // member's gains go there and its deploys take from it. stats().starPower
    // then shows the band's display amount.
    void setBandStarPower(BandStarPower* p) { bandSp_ = p; }
    // Star Power can be deployed now (>= 50; the band: the pool >= 100 / 6).
    bool starPowerReady() const { return !st_.starPowerActive && (bandSp_ ? bandSp_->ready() : st_.starPower >= 50.0f); }
    // A bot (autoplay; bot_play or not the local client): a drum accent
    // counts without velocity [C 0x8213A720, 0x82122BCC].
    void setBot(bool b) { bot_ = b; }

private:
    void hit(size_t i, double now, bool tap);
    void miss(size_t i, double now);
    void overstrum(double now);
    void changeHealth(bool good, double now);
    void addStarPower(float amount);
    void addScore(double points) {
        st_.scoreExact += points * rules_.scoreScale;
        st_.score = int64_t(st_.scoreExact);
    }
    void updateSustain(double now, double dt, const FrameInput& in);
    void updateStarPower(double now, double dt, const FrameInput& in);

    const NoteTrack& t_;
    const Tuning& tu_;
    PlayerRules rules_;
    Player* partner_ = nullptr;
    uint8_t dead_ = 0;
    bool triggerHeld_ = false;
    void resetRuns();
    void syncMultiplierRun();
    int diff_;
    bool noFail_;
    float offsetMs_;
    double songLengthMs_ = 0;
    size_t cur_ = 0;
    size_t firstCur_ = 0;  // the first note this player meets (startAt): no overstrum before its window
    PlayerStats st_;
    std::vector<PlayerEvent> events_;

    // The 16-frame fret history [C 0x829E4BC0 / 0x829C1A08].
    std::array<uint8_t, 16> histMask_{};
    std::array<double, 16> histTime_{};
    size_t histPos_ = 0;
    uint8_t lastHitMask_ = 0;     // 0x829E3A20: cleared by a miss / overstrum
    int easyChordHit_ = -1;       // Easy Chords: the last chord hit (its other frets' presses do not overstrum)
    double pendingMs_ = -1;       // 0x829E4B3C: a strum still forming (strum_before_forming)
    double tapTimerMs_ = -1;      // 0x829CD710
    uint8_t tappedMask_ = 0;      // 0x829BD540
    std::vector<bool> missedPhrase_;  // a star note of the phrase was missed
    int triggerFrames_ = 0;
    bool frameStrum_ = false;  // 0x829BA008: a strum since the last hit / miss
    // 0x829E4C80[player]: set by an overstrum, cleared when a sustain starts;
    // the sustain update ends the held note while it is set [C 0x8211FA14,
    // 0x82106B84, 0x8211C9D0].
    bool overstrummed_ = false;
    struct Sustain {
        int note = -1;
        double start = 0, end = 0;
        double units = 0;  // points_per_note_per_beat units accrued
        int awarded = 0;
        double lastMs = 0;
    } sus_;
    bool drums_ = false;
    bool bot_ = false;
    std::vector<uint8_t> padsHit_;
    std::vector<uint8_t> padsAccent_;  // the accented pads struck hard enough (or by a bot)
    BandStarPower* bandSp_ = nullptr;
    double bandSpLeftMs_ = 0, bandSpTotalMs_ = 0;  // the band deploy's power_time / initial_power_time
    std::vector<HealthChange> healthChanges_;  // the band (rules_.band)
    double cymbalsAt_[2] = {-1e18, -1e18};  // the last yellow / orange cymbal strike
    void drumFrame(double now, double dt, const FrameInput& in);
    // Base (1x) sustain points of ended hit-sustains that could not be
    // awarded (the next note forced the release) -- left out of the
    // projected-stars base (sustainUnawarded()) so a cut-short hold never
    // reads as under-performing.
    int sustainForfeited_ = 0;
};
