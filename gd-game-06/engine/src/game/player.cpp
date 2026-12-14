// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/player.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

constexpr int kPointsPerNote = 50;         // points_per_note [C 0x829CD708 table]
constexpr double kPointsPerBeat = 25;      // points_per_note_per_beat [C 0x829BC0BC table]
// G-33 gate: a frame can pay sustain points when the previous frame's song
// time is >= note time + 66 ms (the input offset). Exact offset within
// (65.670, 66.009] ms and 32/64-bit comparison: UNKNOWN; 66.000 in double.
// Measured (MATCH G-33): every tape accepts a gate in (65.6813, 66.0038] ms;
// the lower edge from kingofrock_expert_sustain-pct (a frame at +65.681..
// 65.6813 must not count), the upper from movinout_expert_bot (its +66.004
// frame, 66.0038..66.004 in double, must count).
constexpr double kSustainGateMs = 66.0;
// gameplay-guitar.md 4: the sustain's start point is the strike frame's song
// time + 50 ms (player 1 on every tape; what sets it: UNKNOWN), its
// countdown the chart length - S, S = 0.25 x the song's first fret-bar
// spacing (fret bar 1 - fret bar 0), the same for every sustain whatever
// the tempo at the note (dreampolice 108.5, movinout 184.0).
constexpr double kSustainPointLeadMs = 50.0;
// Star power from the whammy (gameplay-notes-r2.md G-17 / G-19, guitar
// controller; how rightx scales: UNKNOWN): a frame-to-frame change above
// 0.03 holds the gain for 5 frames.
constexpr float kWhammyChange = 0.03f;
constexpr int kWhammyHoldFrames = 5;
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
    if (n.chord()) return Player::chordShape(shape, n.frets);  // a chord needs the exact shape (Easy Chords: a part of it)
    return highest(shape) == n.frets;
}

}  // namespace

int PlayerStats::multiplier() const {
    const int r = multiplierRun;
    // Enhanced > CHEATS > Always Max Multiplier (issue #94): the run-based
    // multiplier reads as its top (4x) regardless of the streak when on.
    const int m = Player::maxMultiplier ? 4 : r < 10 ? 1 : r < 20 ? 2 : r < 30 ? 3 : 4;  // [C 0x8210BB40, 0x8210A748]
    return starPowerActive ? m * 2 : m;
}

Player::Player(const NoteTrack& track, const Tuning& tuning, int difficulty, bool noFail, float inputOffsetMs)
    : t_(track), tu_(tuning), diff_(std::clamp(difficulty, 0, 3)), noFail_(noFail), offsetMs_(inputOffsetMs) {
    phraseEnd_ = t_.phrases.size();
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
        else delta = good ? (st_.starPowerActive ? tu_.healthStar[d] : tu_.healthGood[d]) : tu_.healthBad[d];
        // x1.35 in the red, x0.85 in the green [C 0x821062A8, 0x8210F6A0].
        if (st_.health <= tu_.healthPoorMedium) delta *= tu_.healthRedMulti;
        else if (st_.health >= tu_.healthMediumGood) delta *= tu_.healthGreenMulti;
    }
    if (!good) {
        // CrowdDecrease (0x82110570 -> 0x8210FD18) returns before any loss
        // with cheat_nofail (outside p1_career / p2_career / p2_coop /
        // p2_battle and network games), in tutorial and training, and with
        // crowd_debug_mode / end_credits / use_character_debug_cam, besides
        // the two rules below [C 0x8210FD18, globals cached by 0x821062A8].
        // gd06's no-fail (the --no-fail flag, the Enhanced option) is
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
        // float(song time s x 1000) < health_invincible_time (a float) and
        // meter <= float(25.0 x 0.02) (gameplay-notes-r2.md 1, step 2).
        if (!rules_.boss && pct > 0 && float(now) < float(songLengthMs_) * pct / 100.0f && st_.health <= tu_.healthInvincibleMinimum * 0.02f) return;
    }
    st_.health = std::min(kHealthMax, st_.health + delta);
    if (st_.health <= 0 && rules_.canFail && !noFail_ && !st_.failed) {
        st_.failed = true;
        events_.push_back({PlayerEvent::Kind::Failed, -1, now});
    }
    // The failing miss leaves the meter below 0 (0.0160 - 0.0648 = -0.0488)
    // and there it stays: no loss once at 0 or below (above) (MATCH G-28).
    if (noFail_) st_.health = std::max(st_.health, 0.0f);
}

void Player::addStarPower(float amount) {
    st_.starPower = std::clamp(st_.starPower + amount, 0.0f, 100.0f);
    // p2_coop / p2_quickplay: every gain goes to both players; p2_career: each gain stays with its player (coopWhammyAdd is false there).
    if (rules_.coop && rules_.coopWhammyAdd && partner_) partner_->st_.starPower = std::clamp(partner_->st_.starPower + amount, 0.0f, 100.0f);
}

void Player::syncMultiplierRun() {
    // The player's own multiplier (the HUD's, get_current_multiplier): its
    // own run, also in co-op (gameplay-notes-r2.md C3).
    st_.multiplierRun = st_.currentRun;
}

void Player::resetRuns() {
    // A miss or an overstrum ends the player's own run; nothing is shared
    // in co-op (gameplay-notes-r2.md C2).
    st_.currentRun = 0;
    syncMultiplierRun();
}

void Player::activateStarPower(double now, bool afterFrame) {
    if (st_.starPowerActive || st_.starPower <= 0) return;
    st_.starPowerActive = true;
    drainDelay_ = afterFrame ? 1 : 2;  // the rest of the deploy frame and the next (drainStarPower)
    ++st_.starPowerUses;
    events_.push_back({PlayerEvent::Kind::StarPowerOn, -1, now});
}

void Player::miss(size_t i, double now) {
    const TrackNote& n = t_.notes[i];
    ++st_.totalNotes;  // the player's own (gameplay-notes-r2.md C2)
    ++st_.misses;
    resetRuns();
    // Co-op (p2_quickplay, p2_coop, p2_career): a missed note also ends the
    // partner's run (its streak column only: its notes, meter and multiplier
    // are untouched). Measured: dreampolice_qp2p-guitar-medium-bass-medium_
    // early-miss, player 1's 21 misses between 15.38 and 30 s each set player
    // 2's streak to 0 (line 1402 ...). Player 2's misses on player 1, and
    // overstrums: not taped (applied the same way for misses, not overstrums).
    if (rules_.coop && partner_) {
        partner_->st_.currentRun = 0;
        partner_->syncMultiplierRun();
    }
    lastHitMask_ = 0;
    // A missed note with a gem still tagged `star` (its phrase not lost yet):
    // star_power_sequence = 0; if the note's time is in [phrase time, time +
    // length) the phrase is given up (the pointer moves to the next one) and
    // star_miss_note turns the phrase's gems into normal gems [C 0x8211F56C,
    // 0x8211E8B8, 0x82102830].
    const bool lost = i < made_ && gemStar_[i];
    if (lost) {
        if (inWindow(double(n.time))) ++win_;
        starMissNote();
    }
    changeHealth(false, now);
    // bum_note: a strum since the last hit or miss (0x829BA008: set by a
    // strum, cleared by a hit and by a miss) [C 0x8211FF38, 0x8211EC6C, 0x8211F3DC].
    events_.push_back({PlayerEvent::Kind::Miss, int(i), now, frameStrum_});
    frameStrum_ = false;
    if (lost) events_.push_back({PlayerEvent::Kind::StarMiss, int(i), now});
    if (lost && st_.starPowerActive) starsToGems();
}

void Player::overstrum(double now) {
    ++st_.overstrums;
    resetRuns();
    // Co-op: an overstrum also sets the partner's run to 0 (gameplay-2p.md 5); no note count changes.
    if (rules_.coop && partner_) {
        partner_->st_.currentRun = 0;
        partner_->syncMultiplierRun();
    }
    lastHitMask_ = 0;
    changeHealth(false, now);
    // unnecessary_note's star loss (gameplay-notes-r2.md G-23 follow-up 3,
    // round 9): keyed on the phrase window, not the gem. When the most
    // recently passed note (hit or missed) lies inside a star phrase up to
    // the current window: change_stars_to_gems while star power is active,
    // the window advances if it is the current one, then star_miss_note
    // turns the star gems before the window's start plain. In no phrase:
    // nothing.
    // No note passed yet: the entry is clamped at 0 (the first note, Round 8).
    // The current window: the one gem creation and the star events moved
    // (Round 11).
    if (!t_.notes.empty()) {
        const size_t entry = std::min(cur_ > 0 ? cur_ - 1 : 0, t_.notes.size() - 1);
        // Windowed: inside any phrase from the first up to the current
        // window (Round 8 text; dreampolice_expert_overstrum-phrase line
        // 2963: the window had passed the phrase, and star_miss_note still
        // turned its last gems plain, line 3035 pays nothing).
        const double at = double(t_.notes[entry].time);
        bool inside = false;
        for (size_t k = phraseBegin_; k <= win_ && k < phraseEnd_ && !inside; ++k)
            inside = at >= double(t_.phrases[k].time) && at < double(t_.phrases[k].time) + t_.phrases[k].length;
        if (inside) {
            if (st_.starPowerActive) starsToGems();
            if (inWindow(at)) ++win_;
            starMissNote();
            events_.push_back({PlayerEvent::Kind::StarMiss, int(entry), now});
        }
    }
    // The overstrum's last step sets 0x829E4C80[player] = 1 [C 0x8211FA10-
    // 0x8211FA14]: a sustain being held ends (updateSustain).
    overstrummed_ = true;
    events_.push_back({PlayerEvent::Kind::Overstrum, int(cur_), now, true});
}

void Player::hit(size_t i, double now, bool tap) {
    // The held sustain takes its step for this frame before the strike can
    // replace it: a finish and a strike on one frame are both paid
    // (gameplay-guitar.md 4). The sustain part uses the multiplier before
    // the strike (which multiplier the original uses: UNKNOWN).
    updateSustain(now, frameDt_, frameIn_);
    // Earlier notes the scan passed over are missed [C 0x82120700]. After a
    // strum that does so, the next note cannot be tapped: it must be strummed
    // (gameplay-guitar.md 9; past the next note: UNKNOWN, not blocked).
    const bool skipped = cur_ < i;
    while (cur_ < i) miss(cur_++, now);
    noTapNote_ = !tap && skipped ? int(i) + 1 : -1;
    const TrackNote& n = t_.notes[i];
    easyChordHit_ = easyChords && n.chord() ? int(i) : -1;
    ++st_.currentRun;
    syncMultiplierRun();
    st_.bestRun = std::max(st_.bestRun, st_.currentRun);
    ++st_.notesHit;
    ++st_.totalNotes;  // notes_hit, total_notes, current_run: the player's own (gameplay-notes-r2.md C2)
    // The hit's multiplier. Co-op (p2_career / p2_coop / p2_quickplay): from
    // p1 run + p2 run, read after this hit's own +1 (gameplay-notes-r2.md C3);
    // x2 with this player's star power in use. Otherwise the own run.
    int hitMult = st_.multiplier();
    if (rules_.coop && partner_) {
        const int r = st_.currentRun + partner_->st_.currentRun;
        hitMult = Player::maxMultiplier ? 4 : r < 10 ? 1 : r < 20 ? 2 : r < 30 ? 3 : 4;
        if (st_.starPowerActive) hitMult *= 2;
    }
    addScore(float(kPointsPerNote), hitMult, n.fretCount());
    lastHitMask_ = n.frets;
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
    const bool starHit = i < made_ && gemStar_[i];
    if (starHit) events_.push_back({PlayerEvent::Kind::StarHit, int(i), now});
    // A sustained note's health gain waits for the end of its sustain [C 0x82110E8C].
    if (n.sustain) {
        // One sustain a player (gameplay-guitar.md 4): struck while one
        // runs, it is queued and starts on the frame after that one ends.
        Sustain ns;
        ns.note = int(i);
        if (live_.empty()) {
            startSustain(ns, now);
            live_.push_back(ns);
        } else {
            ns.queued = true;
            // A newer strike replaces a queued one: UNKNOWN (not measured;
            // chosen, gameplay-guitar.md 4 keeps one sustain plus one queued).
            // Unreachable on this disc's charts: a scan of all 479 charts (60
            // songs, every part and difficulty) finds no sustain A, sustain B,
            // note C where C's window (-50 ms) opens before A can end (a strike
            // at +166 ms, then length - S), so no tape can show it.
            live_.resize(1);
            live_.push_back(ns);
        }
        overstrummed_ = false;  // the sustain's start clears 0x829E4C80[player] [C 0x82106B84]
    } else {
        changeHealth(true, now);
    }
    // Star Power phrase (gameplay-notes-r2.md G-23): its last note hit with
    // no star note missed. Battle / boss: the phrase gives its card
    // (battlemode_ready). Otherwise, with star power off, on this frame:
    // star_sequence_bonus and +25; with star power on the last hit pays
    // nothing (change_stars_to_gems).
    if (starHit && gemLast_[i]) {
        if (!rules_.starPower) {
            ++st_.phrasesCaptured;
            events_.push_back({PlayerEvent::Kind::BattlePhrase, int(i), now});
        } else if (!st_.starPowerActive) {
            ++st_.phrasesCaptured;
            addStarPower(tu_.starPowerSequenceBonus);
            events_.push_back({PlayerEvent::Kind::StarPhrase, int(i), now});
        }
    }
    cur_ = i + 1;
    // A star hit with star power active: change_stars_to_gems, then the
    // window moves on when the note lies inside it (Round 11).
    if (starHit && st_.starPowerActive) {
        starsToGems();
        if (inWindow(double(n.time))) ++win_;
    }
}

bool Player::inWindow(double t) const {
    return win_ < phraseEnd_ && t >= double(t_.phrases[win_].time) &&
           t < double(t_.phrases[win_].time) + t_.phrases[win_].length;
}

void Player::makeGems(double now) {
    // A note's gems are made when song time + the lead reaches its time
    // (G-23 follow-up 2). `star` only inside the current phrase window, the
    // window first moved on while its end <= the note time; `last` = the
    // next note at or past the window's end (G-23 follow-up, Round 11).
    const auto& notes = t_.notes;
    if (gemStar_.size() < notes.size()) gemStar_.resize(notes.size(), 0), gemLast_.resize(notes.size(), 0);
    while (made_ < notes.size() && double(notes[made_].time) <= now + gemLeadMs_) {
        const TrackNote& n = notes[made_];
        const double t = double(n.time);
        bool star = false, last = false;
        while (win_ < phraseEnd_ && double(t_.phrases[win_].time) + t_.phrases[win_].length <= t) ++win_;
        star = inWindow(t);
        if (star) {
            const double end = double(t_.phrases[win_].time) + t_.phrases[win_].length;
            last = made_ + 1 >= notes.size() || double(notes[made_ + 1].time) >= end;
        }
        gemStar_[made_] = star, gemLast_[made_] = last;
        ++made_;
    }
}

void Player::starsToGems() {
    // change_stars_to_gems (G-23 follow-up, Round 11): every star gem of the
    // player on screen (made, not yet judged) becomes a plain gem for good,
    // `star` and `last` cleared, whatever its phrase.
    for (size_t j = cur_; j < made_; ++j) gemStar_[j] = gemLast_[j] = 0;
}

void Player::starMissNote() {
    // star_miss_note (G-23 follow-up): every star gem on screen older than
    // the (just moved) window's start becomes plain; none left: all.
    const double S = win_ < phraseEnd_ ? double(t_.phrases[win_].time) : 1e7;
    for (size_t j = cur_; j < made_; ++j)
        if (double(t_.notes[j].time) < S) gemStar_[j] = gemLast_[j] = 0;
}

void Player::setPhraseRange(size_t begin, size_t count) {
    // Battle / boss: the player's own <song>_<part><difficulty>_starbattlemode
    // array, walked from its entry 0 (gameplay-notes-r2.md round 12).
    phraseBegin_ = win_ = std::min(begin, t_.phrases.size());
    phraseEnd_ = std::min(begin + count, t_.phrases.size());
}

void Player::starWhammy(Sustain& sus, double dt) {
    // The script star_power_whammy, one a held star sustain (G-17 / G-19),
    // each frame: the hold counter armed (5) by a change of the rescaled
    // position above 0.03 from the last frame (none on its first frame);
    // while armed it adds star_power_whammy_add (co-op _coop) x delta /
    // (beat / 1000), then counts down; its countdown loses delta x 1000 and
    // at <= 0 it stops. Every step a 32-bit float.
    if (!sus.whammyRuns) return;
    const float px = whammyPx_;
    if (sus.whammyFirst) sus.whammyLast = px, sus.whammyFirst = false;
    if (std::fabs(px - sus.whammyLast) > kWhammyChange) sus.whammyHold = kWhammyHoldFrames;
    if (sus.whammyHold > 0) {
        const float K = rules_.coopWhammyAdd ? tu_.starPowerWhammyAddCoop : tu_.starPowerWhammyAdd;
        // The beat is the player's beat spacing (gameplay-notes-r2.md A: the
        // last fret bar <= previous frame's song time + 50 ms), the one the
        // sustain points use: dreampolice_rhythm_expert_mixed line 13435
        // steps 438 -> 437 ms one frame before the bar itself.
        const float beat = std::max(1.0f, beatMs_) / 1000.0f;
        const float ratio = float(dt / 1000.0) / beat;
        addStarPower(K * ratio);
        --sus.whammyHold;
    }
    sus.whammyLast = px;
    sus.whammyTime -= float(dt / 1000.0) * 1000.0f;
    if (sus.whammyTime <= 0) sus.whammyRuns = false;
}

// The check's clock (gameplay-notes-r2.md A2 steps 1-3): song time as
// float32 seconds, f32(t x 1000), + time_offset = check_time_early x 1000 +
// the input offset, in 32-bit floats. It also gives the sustain start point
// and "now" of gameplay-guitar.md 4 (50 ms ahead in the lab's profile).
// The sustain step's clock (gameplay-notes-r2.md Round 24 (e)): fused
// f32(song s) x 1000 + time_offset (check_time_early x speed x 1000 + the
// input offset), one float32 rounding.
float Player::sustainClock(double nowMs) const {
    const float t = float(nowMs / 1000.0);
    const float offset = tu_.checkTimeEarly * speed_ * 1000.0f + float(offsetMs_);
    return std::fma(t, 1000.0f, offset);
}

float Player::checkNow(double nowMs) const {
    const float t = float(nowMs / 1000.0);
    const float ms = t * 1000.0f;
    const float offset = tu_.checkTimeEarly * speed_ * 1000.0f + float(offsetMs_);
    return ms + offset;
}

void Player::startSustain(Sustain& s, double now) {
    const TrackNote& n = t_.notes[size_t(s.note)];
    s.queued = false;
    s.start = double(n.time), s.end = double(n.time) + n.holdMs;
    s.awarded = 0, s.acc = 0.0f;
    s.point = sustainClock(now);
    s.countdown = s.countdownStart = float(double(n.length) - 0.25 * double(t_.firstBeatMs));
    s.stepFrame = -1;
    s.startFrame = frameNo_;
    // The star whammy script: a star sustain (its phrase not lost), not
    // while star power is active when it starts; its countdown the
    // sustain's (length - S; the start value: UNKNOWN, G-19).
    s.whammyRuns = rules_.starPower && starGem(size_t(s.note)) && !st_.starPowerActive;
    s.whammyFirst = true, s.whammyHold = 0, s.whammyLast = 0;
    s.whammyTime = s.countdownStart;
}

void Player::updateSustain(double now, double dt, const FrameInput& in) {
    // A queued sustain starts on the frame after the running one ended.
    if (!live_.empty() && live_.front().queued && frameNo_ > endedFrame_) startSustain(live_.front(), now);
    // One step a frame for the running sustain (a strike may take it early, in hit).
    if (live_.empty() || live_.front().queued || live_.front().stepFrame == frameNo_) return;
    live_.front().stepFrame = frameNo_;
    if (!stepSustain(live_.front(), now, dt, in)) {
        live_.erase(live_.begin());
        endedFrame_ = frameNo_;
    }
}

bool Player::stepSustain(Sustain& sus_, double now, double dt, const FrameInput& in) {
    const TrackNote& n = t_.notes[size_t(sus_.note)];
    const bool held = n.chord() ? chordShape(in.frets, n.frets) : highest(in.frets) == n.frets;  // [C 0x8211C9D0]
    const int mult = st_.multiplier();
    // An overstrum since the sustain's last step: the flag is cleared and the
    // released path taken (whammy_off finished 0, the tail dead): steps 1
    // and 2 still run on that frame, as on a release (the overstrum on
    // line 8388 of dreampolice_rhythm_expert_mixed, +2 on 8389).
    const bool killed = overstrummed_;
    overstrummed_ = false;
    // The release frame (gameplay-guitar.md 4): any of the note's frets no
    // longer in this frame's state (the held test above; with Easy Chords a
    // part of the chord holds it). Steps 1 and 2 still run on it, step 3
    // (countdown, finish) does not, then the sustain ends below its total.
    const bool released = !held || killed;
    // The steps run on every frame from the strike on (the strike frame
    // included) whose previous frame is at note + 66 ms or later; the frets
    // are checked on those frames only: a release before it acts on the
    // first such frame (gameplay-guitar.md 4).
    const bool counting = prevNow_ >= double(n.time) + kSustainGateMs;
    if (!counting && !killed) {
        if (held) starWhammy(sus_, dt);
        return true;
    }
    {
        {
            // 1. The float accumulator gains 25 x the time since the previous
            //    point / the player's beat spacing, set each frame from the
            //    last fret bar <= float32(previous frame's song time x 1000 +
            //    50) (gameplay-notes-r2.md A), whatever the previous point.
            //    Round 24 (e), all float32: d = t - last, q = d / beat,
            //    acc = fused(q x 25 + acc).
            const float point = sustainClock(now);
            if (point > sus_.point) {
                const float d = point - sus_.point;
                sus_.point = point;
                const float q = d / std::max(1.0f, beatMs_);
                sus_.acc = std::fma(q, float(kPointsPerBeat), sus_.acc);
            }
            // 2. 2 or more whole points due: paid, unless that passes the total.
            const int due = int(sus_.acc) - sus_.awarded;
            if (due >= 2 && sus_.awarded + due <= n.maxSustainPoints) {
                addScore(float(due), mult, 1);
                sus_.awarded += due;
            }
            // 3. The countdown; at 0 or less the rest of the total is paid and
            //    the sustain ends.
            if (!released) {
                // One fused float32 multiply-subtract: countdown - delta x 1000
                // (gameplay-notes-r2.md C).
                sus_.countdown = std::fma(-float(dt / 1000.0), 1000.0f, sus_.countdown);
                if (sus_.countdown <= 0) {
                    if (n.maxSustainPoints > sus_.awarded) addScore(float(n.maxSustainPoints - sus_.awarded), mult, 1);
                    changeHealth(true, now);
                    events_.push_back({PlayerEvent::Kind::SustainDone, sus_.note, now});
                    return false;
                }
            }
        }
    }
    if (!released && !killed) {
        starWhammy(sus_, dt);
        return true;
    }
    // Released (or killed): ends with no remainder (gameplay-guitar.md 4).
    // The meter gain of a released sustain (MATCH G-24, gameplay-notes-r2.md
    // C): share = float32(countdown left / its start value), scaled x 100 in
    // float32; gain when <= whammy_min_hold_pct_short (35) if the start value
    // is < whammy_min_hold_mute_ms (750, strict), else whammy_min_hold_pct (10).
    const float share = float(sus_.countdown / sus_.countdownStart) * 100.0f;
    const float limit = sus_.countdownStart < tu_.whammyMinHoldMuteMs ? tu_.whammyMinHoldPctShort : tu_.whammyMinHoldPct;
    if (share <= limit) changeHealth(true, now);
    events_.push_back({PlayerEvent::Kind::SustainLost, sus_.note, now});
    return false;
}

void Player::deployStarPower(double now, const FrameInput& in) {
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
    // calibrated threshold is not applied to SDL's axes]. A byte-fed tilt
    // reading takes the 50-step dead zone (Round 28 1): stickReading, so a
    // tilt byte within 50 of the centre reads 0.
    // G-21 (gameplay-guitar.md 11, measured on the tilt tapes): a kind A
    // controller counts frames with the tilt value at -1.0 (tiltReading);
    // any other value resets the count; on the 3rd frame in a row
    // (star_power_trigger_frames) it deploys and the count is reset. The
    // disc's star_tilt_threshold (16.0) is not the measured level.
    const bool tilted = in.tiltDevice ? in.tiltValue <= kTiltDeployLevel : in.tilt;
    triggerFrames_ = tilted ? triggerFrames_ + 1 : 0;
    const bool tiltFired = tilted && triggerFrames_ >= std::max(1, tu_.starPowerTriggerFrames);
    if (tiltFired) triggerFrames_ = 0;
    const bool fired = in.starPower || tiltFired;
    // The trigger (a press): co-op's raise-axe prompt and battle's attacks (Match).
    if (fired && !triggerHeld_) events_.push_back({PlayerEvent::Kind::Trigger, -1, now});
    triggerHeld_ = fired;
    // Deployed before the judge: a strike on the deploy frame already pays
    // the star power multiplier (MATCH G-15: line 3100, x8 on the chord).
    if (rules_.starPower && !rules_.coop && !st_.starPowerActive && fired && st_.starPower >= kStarPowerNeeded) {
        // The held sustain takes this frame's step first: its points and an
        // end's meter gain are settled before the deploy (MATCH G-26: line
        // 13800 of starpower-meter, x1 points and the normal 0.0102).
        updateSustain(now, frameDt_, frameIn_);
        activateStarPower(now);
    }
}

void Player::drainStarPower(double now, double dt) {
    // The drain starts 2 frames after the deploy frame (MATCH G-22: line 3100
    // 50, 3101 50, 3102 49.8780251).
    if (st_.starPowerActive && drainDelay_ > 0) {
        --drainDelay_;
        if (fullStarPower) st_.starPower = 100.0f;
        return;
    }
    if (st_.starPowerActive) {
        // Drains star_power_drain_rate per measure (co-op: _coop) [C script star_power_activate_and_drain].
        // The measure: the player's measure time of this frame (the bar
        // containing the previous frame's song time + 50 ms, MATCH G-22).
        // In 32-bit floats, left to right (gameplay-notes-r2.md D): a =
        // f32(rate x 1000); b = f32(delta / measure ms); drain = f32(a x b);
        // amount = f32(amount - drain); at <= 0 it is 0 and the drain ends.
        // (32-bit intermediates chosen; 64-bit: UNKNOWN.)
        const float rate = (rules_.coop && rules_.coopWhammyAdd) ? tu_.starPowerDrainRateCoop : tu_.starPowerDrainRate;
        const float a = rate * 1000.0f;
        const float b = float(dt / 1000.0) / std::max(1.0f, measureMs_);
        const float drain = a * b;
        st_.starPower = std::max(0.0f, st_.starPower - drain);
        if (st_.starPower <= 0) {
            st_.starPowerActive = false;
            events_.push_back({PlayerEvent::Kind::StarPowerOff, -1, now});
        }
    }
    // Enhanced > CHEATS > Star Power Always Full (issue #94): the meter is
    // pinned at the top after any drain, so it is always available and an
    // active deploy never runs out. Co-op's partner pins its own meter in its
    // own updateStarPower.
    if (fullStarPower) st_.starPower = 100.0f;
}

void Player::holdStep(double now, double dt, const FrameInput& raw) {
    // The gem iterator runs in the per-frame update, before the scripts
    // (gameplay-notes-r2.md Round 7 / G-23 follow-up 2).
    makeGems(now);
    // Dead frets (broken_string_mask) are not seen by the judge [C 0x82100DA0].
    FrameInput in = raw;
    in.frets = uint8_t(in.frets & ~dead_);
    frameIn_ = in, frameDt_ = dt, ++frameNo_;
    prevNow_ = lastNow_, lastNow_ = now;  // the previous frame's song time (G-33 gate)
    // The player's beat and measure time, set once per frame from the last
    // fret bar <= float32(previous frame's song time x 1000 + 50): the
    // sustain step's spacing (gameplay-notes-r2.md A) and the drain's
    // measure (MATCH G-22).
    {
        // The beat: playline_song_beat_time, whose fret-bar iterator runs on
        // check_time_early x 1000 + gem_offset; on the 360 at the default
        // calibration gem_offset = input_offset, the check clock (Round 24 (e)).
        beatMs_ = t_.beatAt(sustainClock(prevNow_));
        measureMs_ = t_.measureAt(float(prevNow_ + kSustainPointLeadMs));
    }
    // G-17: px = (rightx - rest) / (1 - rest), 0 below the rest.
    const float rest = in.whammyRest < 1.0f ? in.whammyRest : -0.76f;  // a rest at the top would divide by 0
    // rightx (G-17 follow-up, Round 24 (a)): the byte with the 50-step dead
    // zone (Round 28 1), 0 within it (stickReading, player.h).
    const float rightx = stickReading(in.whammy);
    whammyPx_ = std::max(0.0f, (rightx - rest) / (1.0f - rest));
    // The hold step runs before the input step every frame (gameplay-notes-
    // r2.md G-33 follow-up: each sustain's check_note_hold is newer than the
    // input step): its payment reads the run as the previous frame left it.
    // A sustain struck this frame takes its first step in the input step
    // (updateSustain at the end of the frame).
    updateSustain(now, dt, in);
    holdDone_ = true;
}

int Player::holdSpawnFrame() const {
    return live_.empty() || live_.front().queued ? -1 : int(live_.front().startFrame);
}

void Player::frame(double now, double dt, const FrameInput& raw) {
    // The hold step, unless the Match ran it already this frame (all the
    // players' hold steps run before the input steps, gameplay-notes-r2.md
    // G-33 follow-up 2).
    if (!holdDone_) holdStep(now, dt, raw);
    holdDone_ = false;
    FrameInput in = frameIn_;
    deployStarPower(now, in);
    const auto& notes = t_.notes;
    const size_t n = notes.size();
    if (pendingMs_ >= 0) pendingMs_ -= dt;
    if (tapTimerMs_ >= 0) tapTimerMs_ -= dt;
    const double base = now + offsetMs_;
    // check_time_early / _late x current_speedfactor (float32), G-34.
    const double lateS = double(tu_.checkTimeLate * speed_);
    // The early edge: float64(note) <= now, now = the check's clock (checkNow,
    // gameplay-notes-r2.md A2 steps 1-3 and B2): no separate early term.
    const double earlyEdge = double(checkNow(now));
    auto lateFor = [&](size_t k, double late) {
        // Capped at split_late_percent of the gap to the next note [C 0x8211FA28].
        if (k + 1 < n) return std::min(late, double(notes[k + 1].time - notes[k].time) * tu_.splitLatePercent);
        return late;
    };
    const double L = cur_ < n ? lateFor(cur_, lateS * 1000.0) : 0;
    // The tap window (G-07), in 32-bit floats: early edge = now_e -
    // f32(f32(check_time_early - hammer_time_early) x 1000); late edge =
    // early edge - f32(f32(hammer_time_early + Lh) x 1000), Lh =
    // min(hammer_time_late, gap x 0.001 x split_late_percent), gap = next
    // note - the position's note; tappable when note <= early and > late.
    float tapEarly = 0, tapLate = 0;
    if (cur_ < n) {
        float Lh = tu_.hammerTimeLate;
        if (cur_ + 1 < n) Lh = std::min(Lh, float(notes[cur_ + 1].time - notes[cur_].time) * 0.001f * tu_.splitLatePercent);
        tapEarly = checkNow(now) - float(tu_.checkTimeEarly - tu_.hammerTimeEarly) * 1000.0f;
        tapLate = tapEarly - float(tu_.hammerTimeEarly + Lh) * 1000.0f;
    }

    // 1. The current note passed its window: missed (one per frame).
    //    The compare in 32-bit floats (gameplay-notes-r2.md A2): t = song
    //    time as float32 seconds; ms = f32(t x 1000); now = f32(ms +
    //    time_offset), time_offset = check_time_early x 1000 + input offset;
    //    L = check_time_late, or f32((f32(next) - f32(this)) x 0.001 x
    //    split_late_percent) when smaller; E = f32(check_time_early + L);
    //    late edge = f32(now - E x 1000); missed when f32(note) < edge.
    auto missedNow = [&](size_t k) {
        const float early = tu_.checkTimeEarly * speed_, late = tu_.checkTimeLate * speed_;
        const float nowF = checkNow(now);
        float Ls = late;
        if (k + 1 < n) Ls = std::min(Ls, (float(notes[k + 1].time) - float(notes[k].time)) * 0.001f * tu_.splitLatePercent);
        const float E = early + Ls;
        const float edge = nowF - E * 1000.0f;
        return float(notes[k].time) < edge;
    };
    // R3-0 step 2: missed_note, then unnecessary_note too when a strum is
    // pending (gameplay-notes-r2.md G-16).
    if (cur_ < n && missedNow(cur_)) {
        miss(cur_, now);
        ++cur_;  // the missed note is passed: unnecessary_note's "most recently passed note" (round 9)
        if (pendingMs_ >= 0) overstrum(now);
        pendingMs_ = -1;
    }
    // Input during the lead-in (gameplay-guitar.md 1): a strum on a frame
    // whose song time is not above 0 does nothing (no meter loss, streak or
    // note change); from the first frame above 0 a strum with no note in its
    // window is a wrong strum (-0.048), also before the first note
    // (dreampolice_expert_lead-in, lead-in-edge). The edge lies in
    // (-0.0333, 0.000000417] s: UNKNOWN; "> 0" as the spec states it.
    // (Replaces GD06-112's "nothing before the first note's window".)
    if (in.strum && now <= 0.0) {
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
        // R3-0 step 4: every distinct pattern held since strum time -
        // form_before_strumming, except the last tapped pattern while the tap
        // window is open.
        shapesSince(now - tu_.formBeforeStrumming * 1000.0 - 1e-6, shapes);
        if (tapTimerMs_ >= 0) shapes.erase(std::remove(shapes.begin(), shapes.end(), tappedMask_), shapes.end());
        // disallow_tolerance_strums, guitar controller only (G-16): a second
        // strum while one is pending gives the position's note missed_note
        // (bum_note); it is not moved past and can still be hit. A pad's
        // strum is any change of its fret set, so the port's frets that strum
        // (a joypad, Require Strum off) are left out (W12F-16, #145).
        if (tu_.disallowToleranceStrums && !in.fretStrum && pendingMs_ >= 0 && cur_ < n) miss(cur_, now);
        if (tapTimerMs_ < 0) pendingMs_ = tu_.strumBeforeForming * 1000.0;
        strumActive = true;
    } else if (pendingMs_ >= 0) {
        // R3-0 step 5: the patterns held since the strum (now - (34 ms - P)).
        shapesSince(now - (tu_.strumBeforeForming * 1000.0 - pendingMs_) - 1e-6, shapes);
        strumActive = true;
    }
    // 4. The tap candidate: the highest held fret, differing from the last
    // note hit (which a miss clears) [C 0x82120160].
    // A hammer-on / pull-off is judged only on a frame where the held frets
    // change (a press or a release; gameplay-guitar.md 9, MATCH G-06 / G-09).
    // Any fret's change counts: whether a change of a fret below the note's
    // counts is UNKNOWN (a chord's lower fret released is such a change).
    const bool fretsChanged = in.frets != prevFrets_;
    prevFrets_ = in.frets;
    uint8_t candidate = 0;
    if (!in.strum && lastHitMask_ != 0 && fretsChanged) {
        const uint8_t h = highest(in.frets);
        if (h && h != lastHitMask_) candidate = h;
    }
    // Enhanced > Forgiving Hammer-ons & Pull-offs [I: the port's, gd02's]:
    // a HOPO whose fret is already held when it arrives plays by itself
    // (no fret change needed), after any earlier hit too.
    if (forgivingHopos && !in.strum && !candidate && in.frets) candidate = highest(in.frets);
    // 5. The scan [C 0x82120260-0x82120880].
    bool hitSomething = false;
    for (size_t k = cur_; k < n && double(notes[k].time) <= earlyEdge; ++k) {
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
        if (candidate && k == cur_ && int(k) != noTapNote_ && note.hopo && !note.chord() && note.frets == candidate &&
            float(note.time) <= tapEarly && float(note.time) > tapLate) {
            hit(k, now, true);
            // The post-tap window: the time until the note leaves its window,
            // capped at the next note [C 0x82120840].
            tapTimerMs_ = double(note.time) - (base - L);
            if (k + 1 < n) tapTimerMs_ = std::min(tapTimerMs_, double(notes[k + 1].time) - earlyEdge);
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
                           double(notes[size_t(easyChordHit_)].time) >= base - lateFor(size_t(easyChordHit_), lateS * 1000.0);
    if (in.strum && !hitSomething && !chordRest && (cur_ >= n || double(notes[cur_].time) > earlyEdge)) {
        if (!(tapTimerMs_ >= 0 && tappedMask_ && (in.frets & tappedMask_) == tappedMask_)) overstrum(now);
        pendingMs_ = -1;
    }
    updateSustain(now, dt, in);
    drainStarPower(now, dt);
}

void Player::startAt(double ms) {
    // The passed-over notes get no gems; a phrase they start is given up.
    while (cur_ < t_.notes.size() && double(t_.notes[cur_].time) < ms) {
        const TrackNote& n = t_.notes[cur_];
        const double t = double(n.time);
        while (win_ < phraseEnd_ && double(t_.phrases[win_].time) + t_.phrases[win_].length <= t) ++win_;
        if (inWindow(t)) ++win_;
        ++cur_;
    }
    if (gemStar_.size() < t_.notes.size()) gemStar_.resize(t_.notes.size(), 0), gemLast_.resize(t_.notes.size(), 0);
    made_ = std::max(made_, cur_);
}
