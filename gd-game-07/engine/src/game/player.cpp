// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/player.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {

// GD07_JUDGELOG=1 (development aid): each guitar judge step with a fret change
// or a strum, and each hit / miss / overstrum, on stderr.
const bool kJudgeLog = std::getenv("GD07_JUDGELOG") != nullptr;

constexpr int kPointsPerNote = 50;         // points_per_note [C 0x829CD708 table]
constexpr double kDrumStarPowerWindowMs = 100.0;  // the two cymbals' window [C 0x8211F250: +0xca18 = 100.0f]
constexpr double kPointsPerBeat = 25;      // points_per_note_per_beat [C 0x829BC0BC table]
constexpr float kStarPowerNeeded = 50.0f;  // [C 0x82112D7C]
constexpr float kHealthMax = 2.0f;         // health_scale [C]

// The highest (most orange) fret of a mask: GH3 judges a single note by it,
// so lower frets may be held (anchoring) [C 0x82120260-0x82120880].
uint8_t highest(uint8_t m) {
    for (int b = 4; b >= 0; --b)
        if (m & (1u << b)) return uint8_t(1u << b);
    return 0;
}

bool matches(uint8_t shape, const TrackNote& n) {
    if (n.open) return shape == 0;  // gh4: strummed with no fret held [I]
    if (n.chord()) return Player::chordShape(shape, n.frets);  // a chord needs the exact shape (Easy Chords: a part of it)
    return highest(shape) == n.frets;
}

}  // namespace

int PlayerStats::multiplier() const {
    const int r = multiplierRun;
    // Enhanced > CHEATS > Always Max Multiplier (issue #94): forces the base
    // multiplier to x4, so x8 with Star Power; off (default), the streak sets it.
    const int m = Player::maxMultiplier ? 4 : r < 10 ? 1 : r < 20 ? 2 : r < 30 ? 3 : 4;  // [C 0x8210BB40, 0x8210A748]
    return starPowerActive ? m * 2 : m;
}

Player::Player(const NoteTrack& track, const Tuning& tuning, int difficulty, bool noFail, float inputOffsetMs)
    : t_(track), tu_(tuning), diff_(std::clamp(difficulty, 0, 3)), noFail_(noFail), offsetMs_(inputOffsetMs) {
    missedPhrase_.assign(t_.phrases.size(), false);
    histTime_.fill(-1e18);
}

void Player::changeHealth(bool good, double now) {
    const size_t d = size_t(diff_);
    float delta;
    if (rules_.boss) {
        // The boss: its props' gain / loss per note, no multiplier [C 0x8210F6A0, 0x8210FD18].
        delta = good ? rules_.bossGain : -rules_.bossLoss;
    } else {
        if (rules_.health == HealthMode::Battle) delta = good ? tu_.healthGoodBattle[d] : tu_.healthBadBattle[d];
        else if (rules_.health == HealthMode::Boss) delta = good ? tu_.healthGoodBoss[d] : tu_.healthBadBoss[d];
        else if (drums_)  // the drum row (wave 12) [C data health_change_*.drum]
            delta = good ? (st_.starPowerActive ? tu_.drumHealthStar[d] : tu_.drumHealthGood[d]) : tu_.drumHealthBad[d];
        else delta = good ? (st_.starPowerActive ? tu_.healthStar[d] : tu_.healthGood[d]) : tu_.healthBad[d];
        // x1.35 in the red, x0.85 in the green [C 0x821062A8, 0x8210F6A0].
        if (st_.health <= tu_.healthPoorMedium) delta *= tu_.healthRedMulti;
        else if (st_.health >= tu_.healthMediumGood) delta *= tu_.healthGreenMulti;
        // The band: a gain x health_band_multiplier[base multiplier - 1]
        // [C 0x8211DCD8; I: the run read after this note's own increment].
        if (good && rules_.band) delta *= rules_.bandMultiplier[size_t(std::min(4, st_.currentRun / 10 + 1) - 1)];
    }
    if (!good) {
        // CrowdDecrease (0x82110570 -> 0x8210FD18) returns before any loss
        // with cheat_nofail (outside p1_career / p2_career / p2_coop /
        // p2_battle and network games), in tutorial and training, and with
        // crowd_debug_mode / end_credits / use_character_debug_cam, besides
        // the two rules below [C 0x8210FD18, globals cached by 0x821062A8].
        // gd07's no-fail (the --no-fail flag, the Enhanced option) is
        // cheat_nofail: the meter never goes down.
        if (noFail_ || rules_.endCredits) return;
        // No loss once at 0 (co-op excepted) [C 0x8210FD18].
        if (st_.health <= 0 && !rules_.negativeHealth) return;
        // Invincibility: the first 20% (Easy) / 10% (Medium) of the song, no
        // loss once at or below health_invincible_minimum x 0.02 [C 0x8210FD18].
        const float pct = rules_.invinciblePct >= 0 ? rules_.invinciblePct
                          : diff_ == 0                ? tu_.healthInvincibleEasy
                          : diff_ == 1                ? tu_.healthInvincibleMedium
                                                      : 0;
        if (!rules_.boss && pct > 0 && now < songLengthMs_ * pct / 100.0 && st_.health <= tu_.healthInvincibleMinimum * 0.02f) return;
    }
    st_.health = std::min(kHealthMax, st_.health + delta);
    if (st_.health <= 0 && rules_.canFail && !noFail_ && !st_.failed) {
        st_.failed = true;
        events_.push_back({PlayerEvent::Kind::Failed, -1, now});
    }
    if (noFail_ || (!rules_.negativeHealth && rules_.canFail)) st_.health = std::max(st_.health, 0.0f);
}

void Player::addStarPower(float amount) {
    if (bandSp_) {  // band scoring: the band's pool, / 3 [C 0x8213BC80]
        bandSp_->add(amount);
        return;
    }
    st_.starPower = std::clamp(st_.starPower + amount, 0.0f, 100.0f);
    // Co-op: every gain goes to both players [C script increase_star_power].
    if (rules_.coop && partner_) partner_->st_.starPower = std::clamp(partner_->st_.starPower + amount, 0.0f, 100.0f);
}

void Player::syncMultiplierRun() {
    // Co-op: the multiplier counts both players' runs [C 0x8210A748].
    const int r = st_.currentRun + (rules_.coop && partner_ ? partner_->st_.currentRun : 0);
    st_.multiplierRun = r;
    if (rules_.coop && partner_) partner_->st_.multiplierRun = r;
}

void Player::resetRuns() {
    // A miss or an overstrum ends the run (co-op: both runs) [C 0x8210C800, 0x8210CB10].
    st_.currentRun = 0;
    if (rules_.coop && partner_) partner_->st_.currentRun = 0;
    syncMultiplierRun();
}

void Player::activateStarPower(double now) {
    if (bandSp_) {
        // Band scoring: the pool pays 100 / 6 at once; the Star Power lasts
        // the measure x 50 / star_power_drain_rate [C script star_power_activate_and_drain].
        if (st_.starPowerActive || !bandSp_->ready()) return;
        bandSp_->amount -= BandStarPower::kUsage;
        bandSpTotalMs_ = bandSpLeftMs_ = double(std::max(1.0f, t_.measureAt(float(now)))) * 50.0 / std::max(1e-3, double(tu_.starPowerDrainRate));
    } else if (st_.starPowerActive || st_.starPower <= 0) {
        return;
    }
    st_.starPowerActive = true;
    ++st_.starPowerUses;
    events_.push_back({PlayerEvent::Kind::StarPowerOn, -1, now});
}

void Player::miss(size_t i, double now) {
    const TrackNote& n = t_.notes[i];
    if (kJudgeLog && !drums_) std::fprintf(stderr, "judge: %9.1f MISS  note %zu at %d frets %02x%s\n", now, i, int(n.time), n.frets, n.hopo ? " hopo" : "");
    ++st_.totalNotes;
    if (rules_.coop && partner_) ++partner_->st_.totalNotes;  // co-op: both count [C 0x8210C800]
    ++st_.misses;
    resetRuns();
    lastHitMask_ = 0;
    // A missed note with a gem still tagged `star` (its phrase not lost yet):
    // star_power_sequence = 0; if the note's time is in [phrase time, time +
    // length) the phrase is given up (the pointer moves to the next one) and
    // star_miss_note turns the phrase's gems into normal gems [C 0x8211F56C,
    // 0x8211E8B8, 0x82102830].
    const bool lost = n.phrase >= 0 && !missedPhrase_[size_t(n.phrase)];
    if (n.phrase >= 0) missedPhrase_[size_t(n.phrase)] = true;
    changeHealth(false, now);
    // bum_note: a strum since the last hit or miss (0x829BA008: set by a
    // strum, cleared by a hit and by a miss) [C 0x8211FF38, 0x8211EC6C, 0x8211F3DC].
    events_.push_back({PlayerEvent::Kind::Miss, int(i), now, frameStrum_});
    frameStrum_ = false;
    if (lost) events_.push_back({PlayerEvent::Kind::StarMiss, int(i), now});
}

void Player::overstrum(double now) {
    if (kJudgeLog && !drums_) std::fprintf(stderr, "judge: %9.1f OVERSTRUM cur %zu\n", now, cur_);
    ++st_.overstrums;
    int lostPhrase = -1;
    resetRuns();
    lastHitMask_ = 0;
    // The phrase in progress is lost if the previous note was in it [C 0x8211F938].
    if (cur_ > 0 && cur_ < t_.notes.size()) {
        const int p = t_.notes[cur_ - 1].phrase;
        if (p >= 0 && t_.notes[cur_].phrase == p && !missedPhrase_[size_t(p)]) {
            missedPhrase_[size_t(p)] = true;
            lostPhrase = int(cur_ - 1);
        }
    }
    changeHealth(false, now);
    // The overstrum's last step sets 0x829E4C80[player] = 1 [C 0x8211FA10-
    // 0x8211FA14]: a sustain being held ends (updateSustain).
    overstrummed_ = true;
    events_.push_back({PlayerEvent::Kind::Overstrum, int(cur_), now, true});
    if (lostPhrase >= 0) events_.push_back({PlayerEvent::Kind::StarMiss, lostPhrase, now});
}

void Player::hit(size_t i, double now, bool tap) {
    // Earlier notes the scan passed over are missed [C 0x82120700].
    while (cur_ < i) miss(cur_++, now);
    const TrackNote& n = t_.notes[i];
    if (kJudgeLog && !drums_) std::fprintf(stderr, "judge: %9.1f HIT%s note %zu at %d frets %02x (%+.1f ms)\n", now, tap ? "(tap)" : "", i, int(n.time), n.frets, now + offsetMs_ - double(n.time));
    easyChordHit_ = easyChords && n.chord() ? int(i) : -1;
    ++st_.currentRun;
    syncMultiplierRun();
    st_.bestRun = std::max(st_.bestRun, st_.currentRun);
    ++st_.notesHit;
    ++st_.totalNotes;
    if (rules_.coop && partner_) ++partner_->st_.notesHit, ++partner_->st_.totalNotes;  // co-op: both count [C 0x8210BB40]
    // Drums: each pad counts once, the kick x drum_kick_score_mult and the
    // orange cymbal x drum_orange_cymbal_score_mult [C data drum_tweaks.qb; I: applied per pad].
    // An accented pad (struck at velocity >= the threshold, or by a bot) x
    // drum_accent_score_mult: each pad is scored on its own as its 1 (kick /
    // orange: their mult) x the accent mult [C 0x8213C638 from 0x82143FF0,
    // called per pad by 0x82122A48].
    double count = double(n.fretCount());
    if (drums_) {
        const uint8_t acc = i < padsAccent_.size() ? padsAccent_[i] : 0;
        count = 0;
        for (int b = 0; b < 6; ++b) {
            if (!(n.frets >> b & 1)) continue;
            double w = b == 5 ? double(tu_.drumKickScoreMult) : b == 3 ? double(tu_.drumOrangeCymbalScoreMult) : 1.0;
            if (acc >> b & 1) w *= double(tu_.drumAccentScoreMult), ++st_.accentsHit;
            count += w;
        }
    }
    addScore(double(kPointsPerNote) * st_.multiplier() * count);  // [C 0x8210BB40]
    // gh4: an open note is a button value of its own (0x100000 beside the
    // frets' 0x10000 .. 0x1), so a fretted HOPO after it differs from it and
    // can be tapped [C 0x8214EE70]; 0x20 stands for it here.
    lastHitMask_ = n.frets ? n.frets : n.open ? uint8_t(0x20) : uint8_t(0);
    pendingMs_ = -1;
    if (tap) {
        ++st_.hopoHits;
        tappedMask_ = n.frets;
        tapTimerMs_ = 0;  // set below
        events_.push_back({PlayerEvent::Kind::Hopo, int(i), now});
    }
    if (tu_.clearHistoryOnHit) {
        histMask_.fill(0);
        histTime_.fill(-1e18);
    }
    events_.push_back({PlayerEvent::Kind::Hit, int(i), now, frameStrum_});
    frameStrum_ = false;
    if (n.phrase >= 0 && !missedPhrase_[size_t(n.phrase)]) events_.push_back({PlayerEvent::Kind::StarHit, int(i), now});
    // A sustained note's health gain waits for the end of its sustain [C 0x82110E8C].
    if (n.sustain) {
        sus_ = Sustain{int(i), double(n.time), double(n.time) + n.holdMs, 0, 0, now};
        overstrummed_ = false;  // the sustain's start clears 0x829E4C80[player] [C 0x82106B84]
    } else {
        changeHealth(true, now);
    }
    // Star Power phrase: its last note hit with no star note missed [C 0x8211E4E8].
    if (n.phrase >= 0 && n.phraseLast && !missedPhrase_[size_t(n.phrase)]) {
        ++st_.phrasesCaptured;
        if (!rules_.starPower) {
            // Battle / boss: the phrase gives its card (battlemode_ready) [C 0x8211E7B0].
            events_.push_back({PlayerEvent::Kind::BattlePhrase, int(i), now});
        } else {
            if (!st_.starPowerActive) addStarPower(tu_.starPowerSequenceBonus);
            events_.push_back({PlayerEvent::Kind::StarPhrase, int(i), now});
        }
    }
    cur_ = i + 1;
}

void Player::updateSustain(double now, double dt, const FrameInput& in) {
    (void)dt;
    if (sus_.note < 0) return;
    const TrackNote& n = t_.notes[size_t(sus_.note)];
    const bool held = n.open ? in.frets == 0 : n.chord() ? chordShape(in.frets, n.frets) : highest(in.frets) == n.frets;  // [C GH3 0x8211C9D0; open: I]
    const int mult = st_.multiplier();
    // An overstrum since the sustain started: 0x8211C9D0 clears the flag and
    // takes the released path (whammy_off finished 0, the tail dead, no more
    // sustain points or star whammy) before the held / end checks [C 0x8211C9D0].
    const bool killed = overstrummed_;
    overstrummed_ = false;
    if (!killed && now >= sus_.end) {
        // Held to the end: the rest of the note's points [C 0x82106B98].
        if (n.maxSustainPoints > sus_.awarded) addScore(double(n.maxSustainPoints - sus_.awarded) * mult);
        changeHealth(true, now);
        events_.push_back({PlayerEvent::Kind::SustainDone, sus_.note, now});
        sus_ = Sustain{};
        return;
    }
    if (held && !killed) {
        if (now > sus_.lastMs) sus_.units += (now - sus_.lastMs) / std::max(1.0f, t_.beatAt(float(now))) * kPointsPerBeat;
        sus_.lastMs = now;
        const int due = int(std::floor(sus_.units)) - sus_.awarded;
        if (due >= 2) {  // paid in chunks of at least 2 [C 0x82106B98]
            const int pay = std::min(due, std::max(0, n.maxSustainPoints - sus_.awarded));
            addScore(double(pay) * mult);
            sus_.awarded += pay;
        }
        // Star whammy: a star sustain held with the whammy moving adds
        // star_power_whammy_add per beat, not while Star Power is on [C script star_power_whammy].
        if (rules_.starPower && n.phrase >= 0 && !missedPhrase_[size_t(n.phrase)] && !st_.starPowerActive && in.whammy > 0.03f)
            addStarPower(float((rules_.coop ? tu_.starPowerWhammyAddCoop : tu_.starPowerWhammyAdd) * dt / std::max(1.0f, t_.beatAt(float(now)))));
        return;
    }
    // Released early: complete if little was left [C 0x8211C9D0].
    const double hold = std::max(1.0, sus_.end - sus_.start), left = sus_.end - now;
    const bool shortHold = hold < tu_.whammyMinHoldMuteMs;
    if (left <= hold * tu_.whammyMinHoldPct / 100.0 || (shortHold && left <= hold * tu_.whammyMinHoldPctShort / 100.0))
        changeHealth(true, now);
    events_.push_back({PlayerEvent::Kind::SustainLost, sus_.note, now});
    sus_ = Sustain{};
}

void Player::updateStarPower(double now, double dt, const FrameInput& in) {
    // Select (or tilt for star_power_trigger_frames frames) deploys at >= 50 [C 0x82112D7C, 0x82112F28].
    // Tilt [C 0x82112EE0-0x82112F90, 0x822AFD90]: byte 1 of the pad record
    // (right stick Y [I]), v = b - 128, as (v -/+ 50) / 77 (-1 .. 1; tilted
    // = -1 [I]), counted while <= the player's star_tilt_threshold (the user
    // option star_power_position_device_<n>, -1.0 by default, set by the
    // tilt calibration screen to the held position clamped to <= 0);
    // Select deploys at once; the tilt only once it has been held
    // star_power_trigger_frames (3) game frames in a row [C 0x82112F28 -
    // 0x82112F90]. The port's tilt is input/'s axis binding past its
    // threshold (FrameInput::tilt) [I: the byte mapping against the
    // calibrated threshold is not applied to SDL's axes].
    triggerFrames_ = in.tilt ? triggerFrames_ + 1 : 0;
    const bool fired = in.starPower || (in.tilt && triggerFrames_ >= std::max(1, tu_.starPowerTriggerFrames));
    // The trigger (a press): co-op's raise-axe prompt and battle's attacks (Match).
    if (fired && !triggerHeld_) events_.push_back({PlayerEvent::Kind::Trigger, -1, now});
    triggerHeld_ = fired;
    const bool wasActive = st_.starPowerActive;
    if (rules_.starPower && !rules_.coop && !st_.starPowerActive && fired && (bandSp_ ? bandSp_->ready() : st_.starPower >= kStarPowerNeeded))
        activateStarPower(now);
    if (bandSp_) {
        // The band's deploy: from the next frame (Wait 1 gameframe first)
        // power_time counts down and the display drains (frame /
        // initial_power_time) x 100 / 6, not below 0 [C script star_power_activate_and_drain].
        if (st_.starPowerActive && wasActive) {
            bandSpLeftMs_ -= dt;
            bandSp_->display = std::max(0.0f, bandSp_->display - float(dt / std::max(1.0, bandSpTotalMs_) * BandStarPower::kUsage));
            if (bandSpLeftMs_ <= 0) {
                st_.starPowerActive = false;
                events_.push_back({PlayerEvent::Kind::StarPowerOff, -1, now});
            }
        }
        if (Player::fullStarPower) bandSp_->amount = bandSp_->display = 100.0f;
        st_.starPower = bandSp_->display;  // the HUD shows the band's
        return;
    }
    if (st_.starPowerActive) {
        // Drains star_power_drain_rate per measure (co-op: _coop) [C script star_power_activate_and_drain].
        const double measure = std::max(1.0f, t_.measureAt(float(now)));
        const double rate = rules_.coop ? tu_.starPowerDrainRateCoop : tu_.starPowerDrainRate;
        st_.starPower = float(std::max(0.0, double(st_.starPower) - rate * dt / measure));
        if (st_.starPower <= 0) {
            st_.starPowerActive = false;
            events_.push_back({PlayerEvent::Kind::StarPowerOff, -1, now});
        }
    }
    // Enhanced > CHEATS > Star Power Always Full (issue #94): pin the meter at
    // 100 each frame, so it is ready to deploy and (while active) never drains
    // to 0; off (default), the meter behaves as the original.
    if (Player::fullStarPower) st_.starPower = 100.0f;
}

void Player::frame(double now, double dt, const FrameInput& raw) {
    if (drums_) return drumFrame(now, dt, raw);
    // Dead frets (broken_string_mask) are not seen by the judge [C 0x82100DA0].
    FrameInput in = raw;
    in.frets = uint8_t(in.frets & ~dead_);
    if (kJudgeLog && (in.strum || in.frets != logFrets_))
        std::fprintf(stderr, "judge: %9.1f step frets %02x strum %d fretStrum %d base %+.0f cur %zu at %d frets %02x pending %.0f tap %.0f\n", now, in.frets, int(in.strum),
                     int(in.fretStrum), double(offsetMs_), cur_, cur_ < t_.notes.size() ? int(t_.notes[cur_].time) : -1,
                     cur_ < t_.notes.size() ? t_.notes[cur_].frets : 0, pendingMs_, tapTimerMs_);
    logFrets_ = in.frets;
    const auto& notes = t_.notes;
    const size_t n = notes.size();
    if (pendingMs_ >= 0) pendingMs_ -= dt;
    if (tapTimerMs_ >= 0) tapTimerMs_ -= dt;
    const double base = now + offsetMs_;
    const double E = tu_.checkTimeEarly * 1000.0, HE = tu_.hammerTimeEarly * 1000.0;
    auto lateFor = [&](size_t k, double late) {
        // Capped at split_late_percent of the gap to the next note [C 0x8211FA28].
        if (k + 1 < n) return std::min(late, double(notes[k + 1].time - notes[k].time) * tu_.splitLatePercent);
        return late;
    };
    const double L = cur_ < n ? lateFor(cur_, tu_.checkTimeLate * 1000.0) : 0;
    const double HL = cur_ < n ? lateFor(cur_, tu_.hammerTimeLate * 1000.0) : 0;

    // 1. The current note passed its window: missed (one per frame) [C 0x8211FD40].
    if (cur_ < n && double(notes[cur_].time) < base - L) {
        if (pendingMs_ >= 0) {
            pendingMs_ = -1;
            overstrum(now);
        }
        miss(cur_, now);
        ++cur_;
    }
    // Before the first note's window opens (the highway's intro, the
    // count-in: GH3's firstnote_window_open) a strum is nothing: no
    // overstrum, no tolerance miss (owner GD10-112) [I: GH3 runs
    // check_buttons_fast from the gem scroller's start].
    if (in.strum && cur_ < n && cur_ == firstCur_ && double(notes[cur_].time) > base + E) {
        in.strum = false;
        pendingMs_ = -1;
    }
    // 2. The fret history.
    histPos_ = (histPos_ + 1) % histMask_.size();
    histMask_[histPos_] = in.frets;
    histTime_[histPos_] = now;
    auto shapesSince = [&](double since, std::vector<uint8_t>& out) {
        for (size_t k = 0; k < histMask_.size(); ++k)
            if (histTime_[k] >= since && std::find(out.begin(), out.end(), histMask_[k]) == out.end()) out.push_back(histMask_[k]);
    };
    // 3. A strum: the shapes formed within form_before_strumming [C 0x8211FF38].
    std::vector<uint8_t> shapes;
    bool strumActive = false;
    if (in.strum) {
        frameStrum_ = true;
        shapesSince(now - tu_.formBeforeStrumming * 1000.0 - 1e-6, shapes);
        // disallow_tolerance_strums is read for a guitar only
        // [C 0x82131658 via 0x82139800: controller type 8 or 9;
        // GH3 0x8211FF80]: a pad's strum is any change of its fret set, so
        // a chord's second fret is a second strum that must not miss the
        // chord. The port's frets that strum (a joypad, Require Strum off)
        // are that pad strum (W12F-16, #145: two-fret chords missed unless
        // both frets landed in the same frame).
        if (tu_.disallowToleranceStrums && !in.fretStrum && pendingMs_ >= 0 && cur_ < n) {
            // A second strum while one is still forming: the note is missed [C 0x8211FF80].
            pendingMs_ = -1;
            miss(cur_, now);
            ++cur_;
        } else if (tapTimerMs_ < 0) {
            pendingMs_ = tu_.strumBeforeForming * 1000.0;
        }
        strumActive = true;
    } else if (pendingMs_ >= 0) {
        // Strum, then form the chord within strum_before_forming [C 0x82120090].
        shapesSince(now - tu_.strumBeforeForming * 1000.0 - 1e-6, shapes);
        strumActive = true;
    }
    if (tapTimerMs_ >= 0)
        shapes.erase(std::remove_if(shapes.begin(), shapes.end(), [&](uint8_t s) { return (s & tappedMask_) != 0; }), shapes.end());
    // 4. The tap candidate: the highest held fret, differing from the last
    // note hit (which a miss clears) [C 0x82120160].
    uint8_t candidate = 0;
    if (!in.strum && lastHitMask_ != 0) {
        const uint8_t h = highest(in.frets);
        if (h && h != lastHitMask_) candidate = h;
    }
    // Enhanced > Forgiving Hammer-ons & Pull-offs [I: the port's, gd02's]:
    // a HOPO whose fret is already held when it arrives plays by itself
    // (no fret change needed), after any earlier hit too.
    if (forgivingHopos && !in.strum && !candidate && in.frets) candidate = highest(in.frets);
    // 5. The scan [C 0x82120260-0x82120880].
    bool hitSomething = false;
    for (size_t k = cur_; k < n && double(notes[k].time) <= base + E; ++k) {
        const TrackNote& note = notes[k];
        if (strumActive) {
            bool ok = false;
            for (uint8_t s : shapes) ok = ok || matches(s, note);
            if (ok) {
                hit(k, now, false);
                hitSomething = true;
                break;
            }
        }
        if (candidate && k == cur_ && note.hopo && !note.chord() && note.frets == candidate &&
            double(note.time) > base - HL && double(note.time) <= base + HE) {
            hit(k, now, true);
            // The post-tap window: the time until the note leaves its window,
            // capped at the next note [C 0x82120840].
            tapTimerMs_ = double(note.time) - (base - L);
            if (k + 1 < n) tapTimerMs_ = std::min(tapTimerMs_, double(notes[k + 1].time) - (base + E));
            hitSomething = true;
            break;
        }
    }
    // 6. A strum with no note in reach: an overstrum, unless it is the
    // strum after a tap on the same frets [C 0x821208B0].
    // Easy Chords: a fret press (a joypad, Require Strum off) of the chord just
    // hit, while it is still in its window, is the rest of that chord [the port's].
    const bool chordRest = easyChords && in.fretStrum && easyChordHit_ >= 0 && in.frets &&
                           (in.frets & ~notes[size_t(easyChordHit_)].frets) == 0 &&
                           double(notes[size_t(easyChordHit_)].time) >= base - lateFor(size_t(easyChordHit_), tu_.checkTimeLate * 1000.0);
    if (in.strum && !hitSomething && !chordRest && (cur_ >= n || double(notes[cur_].time) > base + E)) {
        if (!(tapTimerMs_ >= 0 && (in.frets & tappedMask_))) overstrum(now);
        pendingMs_ = -1;
    }
    updateSustain(now, dt, in);
    updateStarPower(now, dt, in);
}

void Player::startAt(double ms) {
    while (cur_ < t_.notes.size() && double(t_.notes[cur_].time) < ms) {
        const TrackNote& n = t_.notes[cur_];
        if (n.phrase >= 0 && size_t(n.phrase) < missedPhrase_.size()) missedPhrase_[size_t(n.phrase)] = true;
        ++cur_;
    }
    firstCur_ = cur_;
}

// GHWT drums (wave 12, player.h setDrums): the hit window is
// drum_time_early / drum_time_late [C data guitar_tweaks.qb]; the late
// side split with the next gem as the guitar's (split_late_percent) [I].
void Player::drumFrame(double now, double dt, const FrameInput& in) {
    const auto& notes = t_.notes;
    const size_t n = notes.size();
    if (padsHit_.size() != n) padsHit_.assign(n, 0), padsAccent_.assign(n, 0);
    const double base = now + offsetMs_;
    const double E = tu_.drumTimeEarly * 1000.0;
    auto lateFor = [&](size_t k) {
        const double late = tu_.drumTimeLate * 1000.0;
        if (k + 1 < n) return std::min(late, double(notes[k + 1].time - notes[k].time) * tu_.splitLatePercent);
        return late;
    };
    // 1. Gems whose window passed with a pad not hit are missed.
    while (cur_ < n && double(notes[cur_].time) < base - lateFor(cur_)) miss(cur_, now), ++cur_;
    // 2. Each pad struck hits the earliest open gem of that pad in reach.
    for (int lane = 0; lane < 6; ++lane) {
        if (!(in.pads >> lane & 1)) continue;
        for (size_t k = cur_; k < n && double(notes[k].time) <= base + E; ++k) {
            const uint8_t bit = uint8_t(1u << lane);
            if (!(notes[k].frets & bit) || (padsHit_[k] & bit) || double(notes[k].time) < base - lateFor(k)) continue;
            padsHit_[k] = uint8_t(padsHit_[k] | bit);
            // An accent: the gem's pad is one (IsAccent, 0x821213A0) and the
            // strike reached the velocity threshold, or the player is a bot [C 0x82122BCC-0x82122C08].
            if ((notes[k].accents & bit) && (bot_ || (in.accentPads & bit))) padsAccent_[k] = uint8_t(padsAccent_[k] | bit);
            if ((padsHit_[k] & notes[k].frets) == notes[k].frets) hit(k, now, false);
            break;
        }
        // A pad with no gem in reach is not an error [I: GHWT drums do not
        // punish extra hits as guitar overstrums].
    }
    // 3. Star Power: both cymbals (yellow and orange) struck less than 100 ms
    // apart, a window fixed in the code (+0xca18 = 100.0f) [C 0x8211F250,
    // 0x82120328]. drum_star_power_grace_period (250) is not this window: it
    // starts when the cymbals deploy Star Power (0x82120328 sets +0xca94) and
    // counts down each frame (0x82123978); while it runs a pad struck with no
    // gem is not punished (0x8211F4F0, 0x82122E08) [C]. The port does not
    // punish such strikes yet [I], so the grace period has nothing to do here.
    if (in.pads & 0x02) cymbalsAt_[0] = now;
    if (in.pads & 0x08) cymbalsAt_[1] = now;
    FrameInput sp;
    sp.starPower = std::abs(cymbalsAt_[0] - cymbalsAt_[1]) < kDrumStarPowerWindowMs && (in.pads & 0x0a) != 0;
    updateStarPower(now, dt, sp);
}
