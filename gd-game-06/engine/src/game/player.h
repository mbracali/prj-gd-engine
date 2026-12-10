// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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
    // G-21 (gameplay-guitar.md 11): a kind A controller and its tilt value
    // (tiltReading of the raw right stick Y), 0.0 unless the device has a
    // tilt sensor. Counted while at the deploy level -1.0. The replay and the
    // song screen fill these; with tiltDevice false the `tilt` flag above is used.
    bool tiltDevice = false;
    float tiltValue = 0.0f;
    float whammy = 0;      // the bar position: raw axis / 32768 (-1 .. 1), 0 at rest (gameplay-guitar.md 7)
    // The controller's whammy rest (G-17): user_options
    // resting_whammy_position_device_<n> when calibrated, else the disc
    // default -0.76. input/ fills it.
    float whammyRest = -0.76f;
};

// A stick axis as the 360 pad layer reads it (gameplay-notes-r2.md Round 24
// (a), Round 28 1): byte = (raw + 32767) / 256 truncating; then the
// per-controller copy after the poll sets a byte within 50 steps of the
// centre to 128 (the dead zone, |byte - 128| < 51; pad types 7 and 8: the
// guitar alternate (subtype 7) and gamepads; the port has no subtype 3/4
// device, whose path has none). v = byte - 128 (-128 as -127); the reading
// (rightx, G-17 follow-up) is 0 for |v| <= 50, else float32((v -/+ 50) x
// 0.012987013), never the opposite sign. `axis` is raw / 32768 (-1 .. 1).
// Every reader of the bytes takes it: the whammy, the battle Whammy repair
// and a byte-fed tilt (FrameInput::tiltValue is already this reading).
inline int stickByteV(float axis) {
    long raw = std::lround(double(axis) * 32768.0);
    raw = raw < -32768L ? -32768L : raw > 32767L ? 32767L : raw;
    int b = int((raw + 32767) / 256);
    if (b - 128 < 51 && 128 - b < 51) b = 128;  // the dead zone
    return b - 128 < -127 ? -127 : b - 128;
}
// The port's live bar (0 rest .. 1 pressed) as the 360's raw axis / 32768:
// pressed is negative there.
inline float liveWhammyAxis(float bar) { return -bar; }
inline float stickReading(float axis) {
    const int v = stickByteV(axis);
    return v == 0 ? 0.0f : float(v > 0 ? v - 50 : v + 50) * 0.012987013f;
}

// The tilt value from the raw signed 16-bit right stick Y (gameplay-guitar.md
// 11, measured): b1 = (32767 - RY) >> 8 (0 .. 255); b1 78 .. 178 is the dead
// zone (0.0); below, float32((b1 - 78) / 77) clamped at -1.0; above,
// float32((b1 - 178) / 77). Neck up (RY >= 32256, b1 0 or 1) reads -1.0.
inline float tiltReading(int ry) {
    ry = ry < -32768 ? -32768 : ry > 32767 ? 32767 : ry;
    const int b1 = (32767 - ry) >> 8;
    if (b1 <= 77) return std::max(-1.0f, float(double(b1 - 78) / 77.0));
    if (b1 >= 179) return float(double(b1 - 178) / 77.0);
    return 0.0f;
}
// The tilt deploy level: only exactly -1.0 counts (-0.987 does not).
constexpr float kTiltDeployLevel = -1.0f;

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
    bool coopWhammyAdd = false;       // star_power_whammy_add_coop (2.5): p2_coop / p2_quickplay only, not p2_career (G-17 / G-19)
    float scoreScale = 1.0f;          // face-off: (base_p1 + base_p2) x 0.5 / base_p [C 0x8210B9A0]
    float invinciblePct = -1;         // the invincibility window in % of the song (-1: by own difficulty)
    // end_credits = 1 (the credits song after Through the Fire and Flames):
    // CrowdDecrease takes no health [C 0x8210FD18, globals cached by 0x821062A8].
    bool endCredits = false;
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
    // run-based score multiplier to its top (4x, 8x with Star Power);
    // fullStarPower keeps the Star Power meter pinned at 100 during a song.
    static inline bool maxMultiplier = false;
    static inline bool fullStarPower = false;
    // `inputOffsetMs`: the input offset (xenon_input_offset + the song's +
    // calibration) [C script gem_scroller]; 0 in the self-test.
    Player(const NoteTrack& track, const Tuning& tuning, int difficulty, bool noFail, float inputOffsetMs = 0);

    // One game frame at song time `nowMs` (dtMs since the last one).
    void frame(double nowMs, double dtMs, const FrameInput& in);
    // The frame's hold step (sustain points, star whammy) alone; frame() runs
    // it first unless it was run this frame. holdSpawnFrame: the frame the
    // running sustain started (-1: none), the newest hold runs first.
    void holdStep(double nowMs, double dtMs, const FrameInput& in);
    int holdSpawnFrame() const;
    const PlayerStats& stats() const { return st_; }
    const std::vector<PlayerEvent>& events() const { return events_; }
    void clearEvents() { events_.clear(); }
    // The song-won transition's first frame: star power 0 (gameplay-guitar.md 8).
    void clearStarPower() { st_.starPower = 0; }
    size_t current() const { return cur_; }
    // The note's gem carries `star` (gameplay-notes-r2.md G-23, Round 11):
    // decided when the gem is made (inside the current phrase window), then
    // cleared by star_miss_note / change_stars_to_gems. A gem not made yet:
    // its phrase not passed by the window (a prediction, for drawing).
    bool starGem(size_t note) const {
        if (note < made_) return gemStar_[note] != 0;
        const int ph = note < t_.notes.size() ? t_.notes[note].phrase : -1;
        if (ph < 0) return false;
        return size_t(ph) >= win_ && size_t(ph) < phraseEnd_;
    }
    // The current star phrase window (index into the track's phrases).
    size_t phraseWindow() const { return win_; }
    // The phrases the window walks (battle: the player's own difficulty's
    // block of the stacked list); default all.
    void setPhraseRange(size_t begin, size_t count);
    // A phrase note whose gem was made plain (built plain or stripped).
    bool gemPlain(int note) const {
        return note >= 0 && size_t(note) < made_ && t_.notes[size_t(note)].phrase >= 0 && !gemStar_[size_t(note)];
    }
    // How far ahead of the song time gems are on screen (ms): the highway's travel time.
    void setGemLeadMs(double ms) { gemLeadMs_ = ms; }
    double gemLeadMs() const { return gemLeadMs_; }
    // The note index whose sustain is held, or -1.
    int sustaining() const { return live_.empty() ? -1 : live_.back().note; }
    // A mid-song start: the notes before `ms` are passed over (not judged;
    // their Star Power phrases cannot be completed).
    void startAt(double ms);
    // The song end time E for the low-meter grace (health_invincible_time =
    // E x percentage / 100, gameplay-notes-r2.md 1).
    void setSongLengthMs(double ms) { songLengthMs_ = ms; }
    // Practice speed (current_speedfactor, G-34): check_time_early / _late
    // x the factor at the gem scroller's start.
    void setSpeed(float f) { speed_ = f; }
    void setRules(const PlayerRules& r) { rules_ = r; }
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
    // Co-op: Star Power switched on by both players' triggers (Match).
    // `afterFrame`: called after this frame's step (its drain step already
    // passed), so the drain still starts 2 frames after the deploy frame.
    void activateStarPower(double now, bool afterFrame = false);
    // Sets the shared Star Power amount (co-op).
    void setStarPowerAmount(float a) { st_.starPower = a; }

private:
    void hit(size_t i, double now, bool tap);
    void miss(size_t i, double now);
    void overstrum(double now);
    void changeHealth(bool good, double now);
    void addStarPower(float amount);
    // The score is a float32 sum (gameplay-notes-r2.md Round 14): each award
    // adds f32(f32(f32(scale x unit) x mult) x gems). Sustain points pass
    // their whole new points as `unit`, gems 1 (their k taken as the
    // multiplier: UNKNOWN, chosen).
    void addScore(float unit, int mult, int gems) {
        const float delta = float(float(rules_.scoreScale * unit) * float(mult)) * float(gems);
        st_.scoreExact = double(float(float(st_.scoreExact) + delta));
        st_.score = int64_t(st_.scoreExact);
    }
    void updateSustain(double now, double dt, const FrameInput& in);
    struct Sustain;
    // One frame of one live sustain; false once it has ended.
    bool stepSustain(Sustain& s, double now, double dt, const FrameInput& in);
    void startSustain(Sustain& s, double now);
    float checkNow(double nowMs) const;
    float sustainClock(double nowMs) const;
    void starWhammy(Sustain& sus, double dt);
    void starsToGems();
    void starMissNote();
    bool inWindow(double t) const;
    void deployStarPower(double now, const FrameInput& in);
    void drainStarPower(double now, double dt);
    int drainDelay_ = 0;
    int noTapNote_ = -1;  // the note a skipping strum made strum-only (gameplay-guitar.md 9)  // frames before the drain starts (G-22)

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
    float speed_ = 1.0f;
    size_t cur_ = 0;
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
    // Gems and the star phrase window (gameplay-notes-r2.md G-23, Round 11).
    std::vector<uint8_t> gemStar_, gemLast_;  // per note: its gem's `star` / `last`
    size_t made_ = 0;                         // notes whose gems are made
public:
    size_t gemsMade() const { return made_; }
    void makeGems(double now);
private:
    size_t win_ = 0;                          // the current phrase window (index into t_.phrases)
    size_t phraseBegin_ = 0, phraseEnd_ = 0;  // the phrase array walked: [begin, end) of t_.phrases
    double gemLeadMs_ = 1500;
    int triggerFrames_ = 0;
    bool frameStrum_ = false;  // 0x829BA008: a strum since the last hit / miss
    // 0x829E4C80[player]: set by an overstrum, cleared when a sustain starts;
    // the sustain update ends the held note while it is set [C 0x8211FA14,
    // 0x82106B84, 0x8211C9D0].
    bool overstrummed_ = false;
    // This frame's input and step, for the sustain step a strike takes early (hit).
    FrameInput frameIn_{};
    double frameDt_ = 0;
    uint8_t prevFrets_ = 0;  // the previous frame's held frets (hammer-ons need a change)
    bool holdDone_ = false;
    float beatMs_ = 500, measureMs_ = 2000;  // this frame's beat / measure time (set in frame)
    double prevNow_ = -1e18, lastNow_ = -1e18;  // song time of the previous / this frame, ms
    float whammyPx_ = 0;  // this frame's rescaled bar position (G-17)
    struct Sustain {
        int note = -1;
        double start = 0, end = 0;
        int awarded = 0;          // sustain points paid (base, before the multiplier)
        float acc = 0;            // the accumulator, a 32-bit float (gameplay-guitar.md 4)
        float point = 0;          // `last`: the previous step's sustain clock (Round 24 (e))
        float countdown = 0;      // ms, a 32-bit float (gameplay-notes-r2.md C)
        float countdownStart = 0; // its value at the strike: chart length - S
        bool queued = false;      // struck while another ran: starts the frame after it ends
        long stepFrame = -1;      // the frame of its last step (one a frame)
        long startFrame = -1;     // the frame it started (the strike's, or the frame after the one before ended)
        // The star whammy script (G-17 / G-19): running, its countdown (ms,
        // float32), the last position, the hold counter, its first frame.
        bool whammyRuns = false, whammyFirst = true;
        float whammyTime = 0, whammyLast = 0;
        int whammyHold = 0;
    };
    // The running sustain, then at most one queued (gameplay-guitar.md 4).
    std::vector<Sustain> live_;
    long frameNo_ = 0, endedFrame_ = -1;  // frames counted; the frame the running sustain ended
};
