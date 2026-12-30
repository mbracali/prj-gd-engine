// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/player.h"

#include "game/band_performer.h"
#include "game/drum_player.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <bit>
#include <cmath>

// Every rule below follows docs/FINDINGS.md. Addresses are GH2's
// default.xex; [C] = confirmed there, [I] = inferred (the reason is given).

namespace {

int highestFret(uint32_t mask) {
    for (int f = 4; f >= 0; --f)
        if (mask & (1u << f)) return f;
    return -1;
}

// 0x822de310 / 0x822de428: round half away from zero [C].
int roundHalfAway(double v) { return static_cast<int>(std::lround(v)); }

}  // namespace

Player::Player(const Song& song, Part part, Difficulty difficulty, const Rules& rules, ControllerMode mode, bool noFail,
               int index, const ScoreConfig* config)
    : song_(song),
      chart_(song.chart(part, difficulty)),
      rules_(rules),
      crowd_((config ? *config : rules.solo).crowd[size_t(difficulty)]),
      sp_((config ? *config : rules.solo).starPower),
      difficulty_(difficulty),
      mode_(mode),
      noFail_(noFail),
      index_(index),
      hit_(chart_.gems.size(), 0),
      phraseBroken_(chart_.phrases.size(), 0) {
    // Crowd set-up 0x822de640: rating 0.5, raw = the middle of the range [C].
    // Card C16: RB2's song starts the crowd at initial_display_level
    // (scoring.dta, 0.8333) [C data; I: the original's crowd meter shows
    // 0.81-0.83 before the first note and rises from there (xref play
    // guitar_004984 / _009987 / _014984); at 0.5 ours showed half a meter
    // and took 20 s to reach the top]. GD08_CROWDINIT_LEGACY=1: 0.5.
    const float init = SDL_getenv("GD08_CROWDINIT_LEGACY") ? 0.5f : std::clamp(crowd_.initialDisplayLevel, 0.0f, 1.0f);
    rating_ = init;
    raw_ = crowd_.rangeLow + (crowd_.rangeHigh - crowd_.rangeLow) * init;
    // Base score 0x826a0ab0 [C]: Σ frets × (head + (sustain ? duration_ticks × tail / 480 : 0)),
    // the tail part an integer division.
    for (size_t i = 0; i < chart_.gems.size(); ++i) {
        const Gem& g = chart_.gems[i];
        if (!owned(int(i))) continue;
        int tail = g.noSustain ? 0 : g.durationTicks * rules_.tailPoints / rules_.tailTicksPerBeat;
        baseScore_ += g.fretCount() * (rules_.headPoints + tail);
    }
}

Player::~Player() = default;

// Rock Band's drums (controls B1): drumMode builds the faithful drum judge on
// the same (split, native-lane) drum chart this Player holds. The Player still
// owns scoring, the crowd meter, Star Power phrases, the band and the track;
// DrumPlayer only decides which gem / lane each strike resolves to.
void Player::setDrumMode(bool on) {
    drumMode_ = on;
    if (on && !drum_) drum_ = std::make_unique<DrumPlayer>(song_, difficulty_, rules_, noFail_, false);
}

// A pad / kick struck at t (lane 0 kick .. 4 green). DrumPlayer matches the
// strike to a gem in its slop window (nearest open note in that lane); the
// Player then scores that hit, or takes the overstrum of a stray pad, through
// the same paths the guitar watcher uses. Passes (gems that scroll by unhit)
// stay with the Player's own miss sweep (sweep(), the drumMode branch), so the
// per-time-group pass penalty and the crowd meter are unchanged.
void Player::drumStrike(int lane, float t) {
    if (!drum_) return;
    drum_->strike(lane, t);
    for (const DrumPlayer::Event& e : drum_->takeEvents()) {
        if (e.kind == DrumPlayer::Event::Kind::Hit && e.gem >= 0 && !hit_[size_t(e.gem)])
            watcherHit(t, e.lane, e.gem, false);
        else if (e.kind == DrumPlayer::Event::Kind::Overhit)
            watcherMiss(t, e.lane, -1);  // a stray pad: the overstrum path (as the joypad watcher's best<0 did)
    }
}

void Player::setPracticeRange(int firstGem, int startTick, int endTick) {
    firstPlayable_ = std::max(0, firstGem);
    practiceStartTick_ = startTick;
    practiceEndTick_ = endTick;
}

std::vector<PlayerEvent> Player::takeEvents() {
    std::vector<PlayerEvent> out;
    out.swap(events_);
    return out;
}

// For drawing: a phrase still worth playing. Broken by a miss or by playing
// it during Star Power (0x822dc368 / 0x822dc090) [C]; a phrase whose first
// gem went by unhit can no longer be armed [C: arming needs the first gem].
bool Player::phraseIntact(int phrase) const {
    // RB captures phrases during Overdrive (card C20): see spGemHit.
    if (phrase < 0 || phraseBroken_[size_t(phrase)] || (spActive_ && !(rules_.rb.spotlightPhrase > 0))) return false;
    int first = chart_.phrases[size_t(phrase)].firstGem;
    return !(first >= 0 && first <= sweep_ && !hit_[size_t(first)]);
}

int Player::stars() const {
    // 0x822d6410 [C]: 5 at >= five × base, 4 at >= four × base, else 3.
    const auto& [four, five] = rules_.starThresholds[size_t(difficulty_)];
    if (float(score()) >= five * float(baseScore_)) return 5;
    if (float(score()) >= four * float(baseScore_)) return 4;
    return 3;
}

bool Player::whammying() const { return whammyOn_; }

// ======================================================= controller layer

// Strum buttons -> player sink 0x8233aa80 -> Swing(highest held fret or -1,
// strum = 1) (guitar controller 0x8234c538) [C].
void Player::strum(float t) {
    if (failed_ || mode_ != ControllerMode::Guitar) return;  // the joypad strums with its frets
    // 0x8233aa80: a strum <= 52 ms after the last accepted one is dropped
    // (`last + 52 >= now`, 0x8205807c) [C].
    if (lastStrumMs_ + rules_.strumRepeatMs >= t) return;
    lastStrumMs_ = t;
    swing(t, highestFret(held_), true);
}

// Guitar controller 0x8234c538: FretDown(slot); then, if no held fret is
// above it (held < 1 << slot), NonStrumSwing(slot, hammer = 1) [C].
// There is no "strummed since all frets were released" gate in GH2: the
// controller's +0x48 byte is never read [C].
void Player::fretDown(int fret, float t) {
    if (failed_ || fret < 0 || fret > 4) return;
    const bool noneAbove = held_ < (1u << fret);
    watcherFretDown(fret, t);
    if (mode_ == ControllerMode::Joypad) {
        joypadPress(fret, t);
        return;
    }
    if (noneAbove) nonStrumSwing(t, fret, true);
}

// Guitar controller 0x8234c6d0: FretUp(slot); then, if frets remain and the
// highest remaining one is below the released one, NonStrumSwing(highest,
// hammer = 0) [C].
void Player::fretUp(int fret, float t) {
    if (failed_ || fret < 0 || fret > 4) return;
    watcherFretUp(fret, t);
    if (mode_ == ControllerMode::Joypad) return;
    if (held_ != 0 && highestFret(held_) < fret) nonStrumSwing(t, highestFret(held_), false);
}

// ================================================================ watcher

// 0x8234ddd0 [C]: binary search, then the closer of the two neighbours,
// ties to the earlier gem.
int Player::nearestGem(float t) const {
    const auto& g = chart_.gems;
    if (g.empty()) return -1;
    auto it = std::lower_bound(g.begin(), g.end(), t, [](const Gem& x, float v) { return x.ms < v; });
    if (it == g.begin()) return 0;
    if (it == g.end()) return static_cast<int>(g.size()) - 1;
    int i = static_cast<int>(it - g.begin());
    return std::abs(t - g[size_t(i) - 1].ms) <= std::abs(g[size_t(i)].ms - t) ? i - 1 : i;
}

// 0x8234f5d0 [C]: |(t + offset) - gem.start_ms| <= slop (100, every difficulty).
bool Player::inWindow(int gem, float t) const {
    return std::abs(t + offset_ - chart_.gems[size_t(gem)].ms) <= rules_.slopMs;
}

// 0x8234efc8 [C]: HOPO-able, k >= 1, gem k-1 hit and the last hit gem.
// Rock Band adds the watcher's chain byte (+0x34): set by every hit
// (RB 0x824B4BF8), cleared by every reported miss / overstrum (RB
// 0x824B4CD8) and pass (RB 0x824B4E10); RB's check is RB 0x824C1980 [C].
bool Player::hopoEligible(int k) const {
    return k >= 1 && chart_.gems[size_t(k)].hopo && hit_[size_t(k) - 1] && lastHit_ == k - 1 && hopoChain_;
}

// GuitarWatcher::Swing 0x8234eb60 [C, from disassembly].
void Player::swing(float t, int slot, bool isStrum) {
    if (t == chordFixMs_ && !isStrum) return;
    const int n = static_cast<int>(chart_.gems.size());
    if (n == 0) {
        watcherMiss(t, slot, -1);
        return;
    }
    const int i = nearestGem(t + offset_);
    int j = i;
    if (!owned(i) || hit_[size_t(i)]) {
        if (i + 1 < n) j = i + 1;
        if (i == hopoHit_) {  // a strum right after a hammer-on / pull-off: forgiven, no miss
            hopoHit_ = -1;
            emit(PlayerEvent::Kind::SwingAtHopo, i);
            return;
        }
    }
    if (j < firstPlayable_) return;
    if (inWindow(j, t) && !hit_[size_t(j)] && owned(j)) {
        const Gem& g = chart_.gems[size_t(j)];
        // Single: the highest held fret is the gem's (lower frets may be
        // held: anchoring). Chord: the held mask is exactly the chord.
        const bool match = g.fretCount() == 1 ? (slot >= 0 && g.frets == (1u << slot)) : chordMatch(g.frets, held_);
        if (match) {
            watcherHit(t, slot, j, false);
            return;
        }
        if (pending_.gem >= 0) {
            const Pending p = pending_;
            clearPending();
            watcherMiss(t, p.slot, p.gem);
        }
        if (isStrum || g.fretCount() > 1) {
            // 60 ms for the frets to come right (watcher +0xa8 = 60.0, 0x82002af8) [C].
            pending_ = {j, slot, t + rules_.pendingStrumMs, hopoHit_ >= 0 && j - 1 == hopoHit_};
            return;
        }
    }
    watcherMiss(t, slot, j);  // overstrum
}

// NonStrumSwing 0x8234f3e0 -> 0x8234f210 [C, from disassembly]. The joypad
// watcher has none (+0x1c is a no-op) [C].
void Player::nonStrumSwing(float t, int slot, bool hammer) {
    if (mode_ != ControllerMode::Guitar || slot < 0) return;
    if (t == lastHopoTryMs_) return;  // +0x94: the time of the last hit (set by OnHit, 0x8234eb28) [C]
    const int n = static_cast<int>(chart_.gems.size());
    if (n == 0) return;
    int k = nearestGem(t + offset_);
    if ((!owned(k) || hit_[size_t(k)]) && k + 1 < n) ++k;
    if (k < firstPlayable_ || !hopoEligible(k)) return;
    // Window -slop .. slop + 60 = -100 .. +160 ms (0x8234f294..0x8234f2b0) [C].
    const float dt = t + offset_ - chart_.gems[size_t(k)].ms;
    if (dt < -rules_.slopMs || dt > rules_.slopMs + rules_.pendingStrumMs) return;
    if (hit_[size_t(k)] || !owned(k) || k == lockedGem_) return;
    const bool noneAbove = (held_ >> (slot + 1)) == 0;  // lower frets may be held (anchoring) [C]
    if (chart_.gems[size_t(k)].frets == (1u << slot) && noneAbove) {
        watcherHit(t, slot, k, true);
    } else if (hammer && noneAbove && !forgiving_) {
        lockedGem_ = k;  // a wrong hammer-on locks the gem for HOPO tries; a wrong pull-off does not [C]
    }
}

// FretDown: the held mask (+0x84), the sustain release rules, then the
// pending-strum fret change with the pressed slot [C].
void Player::watcherFretDown(int slot, float t) {
    const uint32_t bit = 1u << slot;
    held_ |= bit;
    if (sustainGem_ >= 0) {
        // 0x823500c8 / 0x8234f070 [C]: a fret pressed above a single note
        // ends the sustain (a lower one, an anchor, does not); on a chord any
        // press does (the chord's frets are all held already).
        const Gem& g = chart_.gems[size_t(sustainGem_)];
        const bool release = g.fretCount() == 1 ? slot > highestFret(g.frets) : !(easyChords_ && (g.frets & bit));  // Easy Chords: its own fret holds
        if (release) endSustain(t, true);
    }
    fretChange(t, slot);
}

// FretUp: any fret of the sustained gem let go ends it (0x8234f110) [C];
// then the pending-strum fret change with -1 [C].
void Player::watcherFretUp(int slot, float t) {
    const uint32_t bit = 1u << slot;
    held_ &= ~bit;
    if (sustainGem_ >= 0 && (chart_.gems[size_t(sustainGem_)].frets & bit)) {
        const Gem& g = chart_.gems[size_t(sustainGem_)];
        // Easy Chords: a chord's sustain lasts while any of its frets is held.
        if (!(easyChords_ && g.fretCount() > 1 && (held_ & g.frets) != 0)) endSustain(t, true);
    }
    fretChange(t, -1);
}

// Pending wrong strum, fret change 0x8234edf8 [C], while now < deadline:
// a single gem and a pressed fret hits when the pressed fret is the gem's;
// otherwise (a chord, or any release) when held == gem mask. A pressed fret
// that does not match is a miss now; a release that does not match waits.
void Player::fretChange(float t, int pressed) {
    if (pending_.gem < 0 || !(t < pending_.deadline)) return;
    const int gem = pending_.gem;
    const Gem& g = chart_.gems[size_t(gem)];
    const bool match = (g.fretCount() == 1 && pressed >= 0) ? g.frets == (1u << pressed) : chordMatch(g.frets, held_);
    if (match) {
        clearPending();
        watcherHit(t, pressed >= 0 ? pressed : highestFret(held_), gem, false);
        // A HOPO-able gem hit this way also tells the sinks "swingAtHopo"
        // (0x8234fcb8 at 0x8234eee4) [C].
        if (g.hopo) emit(PlayerEvent::Kind::SwingAtHopo, gem);
        if (g.fretCount() > 1) chordFixMs_ = t;  // +0x90
    } else if (pressed >= 0) {
        const int slot = pending_.slot;
        clearPending();
        watcherMiss(t, slot, gem);
    }
}

// Joypad watcher 0x8234e498 / 0x8234e350 [C]: every fret press is a Swing
// for that fret. Single gem: hit when the fret matches, else an overstrum.
// Chord: the first correct fret opens a 50 ms window (+0x84 = 50.0) for the
// rest of the chord; a wrong fret is a miss. A window that runs out is a
// miss [I]. No 52 ms strum filter (it would block chords) [I].
void Player::joypadPress(int slot, float t) {
    const uint32_t bit = 1u << slot;
    if (drumMode_) {
        // RB's drum watcher (Swing RB 0x824A2320) [C]: the time group of the
        // nearest gem (0x824AB4D8), the gem of that group in the pad's lane
        // hit on its own; else a miss charged to the group's unhit gem in
        // the closest lane (0x824A21E8); a pad far before the first gem is
        // drum_freestyle, no penalty (0x824638D0).
        const int n = static_cast<int>(chart_.gems.size());
        if (n == 0 || t + offset_ < chart_.gems[0].ms - 1000.0f) return;
        int best = -1;
        float bestD = 1e30f;
        for (int k = std::max(0, sweep_); k < n; ++k) {
            const Gem& g = chart_.gems[size_t(k)];
            if (g.ms > t + offset_ + rules_.slopMs) break;
            if (hit_[size_t(k)] || !owned(k) || k < firstPlayable_ || !inWindow(k, t)) continue;
            const float d = std::fabs(g.ms - (t + offset_));
            if (d < bestD) bestD = d, best = k;
        }
        if (best < 0) return watcherMiss(t, slot, -1);
        const float groupMs = chart_.gems[size_t(best)].ms;
        int miss = -1, missDist = 99;
        for (int k = std::max(0, sweep_); k < n; ++k) {
            const Gem& g = chart_.gems[size_t(k)];
            if (g.ms > groupMs + 0.5f) break;
            if (std::fabs(g.ms - groupMs) > 0.5f || hit_[size_t(k)] || !owned(k)) continue;
            if (g.frets & bit) return watcherHit(t, slot, k, false);
            const int lane = std::countr_zero(unsigned(g.frets));
            if (std::abs(lane - slot) < missDist) missDist = std::abs(lane - slot), miss = k;
        }
        return watcherMiss(t, slot, miss);
    }
    if (padChordGem_ >= 0) {
        const int gem = padChordGem_;
        const Gem& g = chart_.gems[size_t(gem)];
        if (t <= padChordDeadline_ && !hit_[size_t(gem)]) {
            if (g.frets & bit) {
                padChordGot_ |= bit;
                if (padChordGot_ == g.frets) padChordGem_ = -1, watcherHit(t, slot, gem, false);
            } else {
                padChordGem_ = -1;
                watcherMiss(t, slot, gem);
            }
            return;
        }
        padChordGem_ = -1;
    }
    const int n = static_cast<int>(chart_.gems.size());
    if (n == 0) {
        watcherMiss(t, slot, -1);
        return;
    }
    const int i = nearestGem(t + offset_);
    // Easy Chords: another fret of a chord already hit (its press) is not an overstrum.
    if (easyChords_ && i >= 0 && owned(i) && hit_[size_t(i)] && chart_.gems[size_t(i)].fretCount() > 1 && (chart_.gems[size_t(i)].frets & bit) &&
        inWindow(i, t))
        return;
    int j = i;
    if ((!owned(i) || hit_[size_t(i)]) && i + 1 < n) j = i + 1;
    if (j < firstPlayable_) return;
    if (inWindow(j, t) && !hit_[size_t(j)] && owned(j)) {
        const Gem& g = chart_.gems[size_t(j)];
        if (g.fretCount() == 1) {
            if (g.frets == bit) watcherHit(t, slot, j, false);
            else watcherMiss(t, slot, j);
            return;
        }
        if (g.frets & bit) {
            if (easyChords_) {  // Easy Chords: one fret of the chord is the chord
                watcherHit(t, slot, j, false);
                return;
            }
            padChordGem_ = j, padChordGot_ = bit, padChordDeadline_ = t + rules_.joypadChordMs;
            return;
        }
    }
    watcherMiss(t, slot, j);
}

// OnHit -> 0x8234fe20 [C]: marks the gem hit, sets the last hit gem (and
// the HOPO-hit gem +0x88), notifies the player, and tracks the sustain
// (flag 0x40 clear) until start_ms + duration_ms. The previous sustain is
// finished by the player (its step 3), after the streak update.
void Player::watcherHit(float t, int slot, int gem, bool hopo) {
    (void)slot;
    sustainGem_ = -1;
    hit_[size_t(gem)] = 1;
    lastHit_ = gem;
    hopoChain_ = true;  // RB 0x824B4BF8 [C]
    // vtable +0x6c (0x8234eb28) at the end of 0x8234fe20 [C]: a HOPO hit
    // sets the HOPO-hit gem (+0x88); every hit sets +0x94 (the time
    // NonStrumSwing compares) and clears the pending strum.
    if (hopo) hopoHit_ = gem;
    lastHopoTryMs_ = t;
    clearPending();
    playerHit(t, gem);
    if (hopo) emit(PlayerEvent::Kind::Hopo, gem);
    const Gem& g = chart_.gems[size_t(gem)];
    if (!g.noSustain) {
        sustainGem_ = gem;
        sustainHitMs_ = t;
        sustainEndMs_ = g.ms + g.durationMs;
    }
}

// Overstrum / miss: 0x823503d0 -> 0x8234f860 [C, from disassembly]. The
// current sustain ends first (0x8234f600, before the gap test); then at most
// one report per 50 ms (`last + 50 < now`, 0x82002228). The gem: the given
// one, the next (vtable +0x74 = 0x8234f768) when it is the gem the sweep
// passed last (+0x4c), and the last gem of the list when that leaves none
// (-1). Then the player is told.
void Player::watcherMiss(float t, int slot, int gem) {
    // Inside a bass range (the bass part only) GH2's OnMiss plays the
    // range's bass_%d.cue (+0x58, 0x823526F8; no such cue on the disc)
    // instead of the overstrum: no miss, the sustain kept (GD02-036) [C].
    for (const auto& [a, b] : bassRanges_)
        if (t >= a && t <= b) return;
    if (t >= codaFromMs_ && t <= codaLanesEndMs_ + 100) return;  // a coda lane strike (audit 3 A4)
    missSlot_ = slot;
    endSustain(t, false);
    hopoChain_ = false;  // RB 0x824B4CD8 clears it on each reported miss [C]
    if (!(lastOverstrumMs_ + rules_.overstrumGapMs < t)) return;
    lastOverstrumMs_ = t;
    const int n = static_cast<int>(chart_.gems.size());
    if (gem >= 0 && gem == sweep_) gem = gem + 1 < n ? gem + 1 : -1;
    if (gem < 0) gem = n - 1;
    playerMiss(t, gem);
}

// The watcher's sustain ends: at its end time, on a release (early:
// sustain_released(remaining), 0x82350128) or with a miss. The player's
// sustain record is finished at that time [C]. A release with time left also
// silences the guitar track (GH1's UnmuteBeatMatchAudio) [I for GH2].
// 0x8234FF18 [C]: the bar counts once it is under -0.35 of its travel (0.675
// here, 0 at rest); the bend is the travel past its rest, scaled by
// pitch_bend_range (1 semitone) and ramped over ms_to_full_pitch_bend (1000)
// from the hit; down only. The speed is the slip voice's.
void Player::updateBend(float t) {
    const float v = whammyBar();
    if (sustainGem_ < 0) {
        bendSpeed_ = 1, bendBase_ = -1, bendArmed_ = false;
        return;
    }
    if (v <= 0.675f) {
        bendArmed_ = true;
        bendBase_ = bendBase_ < 0 ? v : std::min(bendBase_, v);
    }
    if (!bendArmed_ || bendBase_ >= 1) {
        bendSpeed_ = 1;
        return;
    }
    const float amount = std::clamp((v - bendBase_) / (1 - bendBase_), 0.0f, 1.0f);
    const float ramp = std::clamp((t - sustainHitMs_) / 1000.0f, 0.0f, 1.0f);
    bendSpeed_ = std::pow(2.0f, -amount * ramp / 12.0f);
}

void Player::endSustain(float t, bool early) {
    if (sustainGem_ < 0) return;
    const Gem& g = chart_.gems[size_t(sustainGem_)];
    if (early && g.ms + g.durationMs - t > 0) guitarAudible_ = false;
    sustainGem_ = -1;
    sustainEndMs_ = 0;
    finishSustain(t);
}

// Miss sweep 0x82350718 [C, from disassembly]:
//   late = (k < first_playable) ? 0 : slop + (hopo_eligible(k) ? 60 : 0) - offset   (vtable +0x78 = 0x8234f1c8)
//   deadline = min(gem[k].ms + late, (gem[k].ms + gem[k+1].ms)/2 - offset)  (no midpoint for the last gem)
//   another player's gem: deadline = gem[k].ms
// Stops at the pending gem (vtable +0x70 = 0x8234e948). Every unhit gem is
// swept; the cursor never jumps to the last hit gem.
void Player::sweep(float t) {
    const auto& g = chart_.gems;
    const int n = static_cast<int>(g.size());
    for (int k = sweep_ + 1; k < n; ++k) {
        if (k == pending_.gem) return;
        const float late = k < firstPlayable_ ? 0.0f
                                              : rules_.slopMs + (hopoEligible(k) ? rules_.pendingStrumMs : 0.0f) - offset_;
        float deadline = g[size_t(k)].ms + late;
        if (drumMode_) {
            // RB drums: the midpoint to the next gem in the same lane (RB 0x824A26A8) [C].
            for (int m = k + 1; m < n; ++m)
                if (g[size_t(m)].frets & g[size_t(k)].frets) {
                    deadline = std::min(deadline, (g[size_t(k)].ms + g[size_t(m)].ms) * 0.5f - offset_);
                    break;
                }
        } else if (k + 1 < n) {
            deadline = std::min(deadline, (g[size_t(k)].ms + g[size_t(k) + 1].ms) * 0.5f - offset_);
        }
        if (!owned(k)) deadline = g[size_t(k)].ms;
        if (deadline >= t) return;
        sweep_ = k;
        if (hit_[size_t(k)] || !owned(k)) continue;  // another player's gem passes without a penalty [C]
        if (k < firstPlayable_) continue;            // "skipped" (before the practice start) [C]
        hopoChain_ = false;  // RB 0x824B4E10 [C]
        // RB drums: a passed chord penalises once per time group (RB 0x82463F10) [C].
        if (drumMode_ && std::fabs(g[size_t(k)].ms - lastDrumPassMs_) < 0.5f) continue;
        lastDrumPassMs_ = g[size_t(k)].ms;
        playerPass(t, k);
    }
}

// Base watcher poll 0x82350d68 [C]: end a finished sustain, (autoplay
// cheat), miss sweep, passed-gem events, whammy, then the guitar extra
// 0x8234f028 (pending expiry, HOPO forgiveness expiry). Then the player's
// own poll: sustain points and Star Power.
void Player::update(float t) {
    if (failed_) return;
    if (avgLastMs_ >= 0 && t > avgLastMs_) mulTime_ += float(multiplier()) * (t - avgLastMs_), avgClockMs_ += t - avgLastMs_;  // 0x822DD298
    avgLastMs_ = t;
    if (sustainGem_ >= 0 && t >= sustainEndMs_) endSustain(t, false);
    sweep(t);
    whammyPoll(t);
    updateBend(t);
    // 0x8234e968 [C]: a pending strum past its deadline is a miss, unless it
    // was set right after a HOPO hit; then it is dropped silently.
    if (pending_.gem >= 0 && t >= pending_.deadline) {
        const Pending p = pending_;
        clearPending();
        if (!p.afterHopo) watcherMiss(t, p.slot, p.gem);
    }
    // 0x8234ef50 [C]: the HOPO forgiveness ends when that gem leaves the hit window.
    if (hopoHit_ >= 0 && !inWindow(hopoHit_, t)) hopoHit_ = -1;
    // Enhanced Options > Forgiving Hammer-ons and Pull-offs [I: the port's]:
    // a HOPO whose fret is already held when it arrives plays by itself.
    if (forgiving_ && mode_ == ControllerMode::Guitar && held_ != 0 && !chart_.gems.empty()) {
        const int n = static_cast<int>(chart_.gems.size());
        int k = nearestGem(t + offset_);
        if ((!owned(k) || hit_[size_t(k)]) && k + 1 < n) ++k;
        if (!hit_[size_t(k)] && t + offset_ >= chart_.gems[size_t(k)].ms && hopoEligible(k)) nonStrumSwing(t, highestFret(held_), false);
    }
    if (padChordGem_ >= 0 && t > padChordDeadline_) {  // joypad chord window ran out [I]
        const int gem = padChordGem_;
        padChordGem_ = -1;
        if (!hit_[size_t(gem)]) watcherMiss(t, -1, gem);
    }
    if (failed_) return;
    accrueSustain(t);
    spPoll(t);
}

// ================================================================= player

// 0x822C7F30 [C]: the next big note within 0.2 beats of the sustain's beat
// (ticks / 480) is used up; inside the window it is blown.
void Player::bigNoteCheck(int gem) {
    if (nextBigNote_ >= bigNotes_.size()) return;
    const float beat = float(chart_.gems[size_t(gem)].tick) / 480.0f, big = float(bigNotes_[nextBigNote_]) / 480.0f;
    if (big - 0.2f > beat) return;
    ++nextBigNote_;
    if (beat < big + 0.2f) emit(PlayerEvent::Kind::BlewBigNote, gem);
}

bool Player::inPractice(int gem) const {
    const int tick = chart_.gems[size_t(gem)].tick;
    return tick >= practiceStartTick_ && tick < practiceEndTick_;
}

// Score add 0x822c6a58 -> 0x822dcfb0 [C]: score (a float) += points × the
// normalisation factor (0x822bb320: 1 with one track) × base multiplier ×
// Star Power multiplier (0x822c6c20). A co-op player (0x822DEB30) also adds
// the normalised points to the band, which applies its own multiplier.
// Audit 3 batch 4 (rules3 1.4): one fused multiply-add, rounded once
// (score = multiplier x points + score). GD08_SCOREFMA_LEGACY=1: multiply,
// then add (two roundings), as before.
bool scoreFmaLegacy() {
    static const bool v = [] { const char* e = SDL_getenv("GD08_SCOREFMA_LEGACY"); return e && *e && *e != '0'; }();
    return v;
}

void Player::addScoreF(float points) {
    const float p = points * norm_;
    const float m = float(baseMultiplier_ * bandOrSpMultiplier());
    score_ = scoreFmaLegacy() ? score_ + m * p : std::fma(m, p, score_);
    if (band_) band_->addScore(p);
}

void Player::addScore(int points) {
    const float p = float(points) * norm_;
    const float m = float(baseMultiplier_ * bandOrSpMultiplier());
    score_ = scoreFmaLegacy() ? score_ + m * p : std::fma(m, p, score_);
    if (band_) band_->addScore(p);
}

// End streak, vtable +0x38: 0x822dd028 (the stats' streak reset) and, for a
// co-op player, the band's too (0x822DEBF8) [C].
void Player::endStreak() {
    setStreak(0);
    if (band_) band_->endStreak();
}

// Streak and multiplier (0x822ddf70, 0x822d66b0, 0x822dd298) [C]:
// build_streak when the multiplier goes up, eight_x on reaching 8× total.
void Player::setStreak(int streak) {
    const int oldBase = baseMultiplier_, oldTotal = multiplier();
    streak_ = streak;
    longestStreak_ = std::max(longestStreak_, streak_);
    baseMultiplier_ = rules_.multiplierForStreak(streak_);
    if (baseMultiplier_ > oldBase) emit(PlayerEvent::Kind::BuildStreak, -1, float(baseMultiplier_));
    if (multiplier() >= 8 && oldTotal < 8) emit(PlayerEvent::Kind::EightX, -1);
}

// Hit 0x822c9338 [C], in this order:
//  1. gems outside the practice range [+0xf0, +0xf4) are ignored;
//  2. streak += 1, hits += 1 (0x822ddf70 / 0x822dcaa8), build_streak;
//  3. the previous sustain's accrual is finished;
//  4. head points popcount × 50 with the current (new) multiplier
//     (0x822c6b18 -> 0x822c6a58): the 10th note already scores at 2×;
//  5. a gem with sustain opens a sustain record, otherwise rock meter target 1.0;
//  6. Star Power gem hit.
void Player::playerHit(float t, int gem) {
    if (!inPractice(gem)) return;
    const Gem& g = chart_.gems[size_t(gem)];
    ++notesHit_;
    setStreak(streak_ + 1);
    if (band_) band_->hit();  // 0x822DEBA8 [C]
    // Timing class 0x822d6260: computed on every hit by 0x822e2748, which
    // drops the result [C] (counted here for the stats only).
    const float err = std::abs(t + offset_ - g.ms);
    if (err <= float(rules_.perfectMs)) ++perfect_;
    else if (err <= float(rules_.goodMs)) ++good_;
    finishSustain(t);
    const bool coda = g.ms >= codaFromMs_;  // audit 3 A5: the final gems add no note points
    if (!coda) addScore(g.fretCount() * rules_.headPoints);
    if (g.noSustain) {
        crowdUpdate(1.0f, t);
    } else {
        // 0x822de310 [C]: max_tail = round_half_away(duration_ticks × 25 / 480) × frets.
        const double beats = double(g.durationTicks) / double(rules_.tailTicksPerBeat);
        tail_ = {gem, coda ? 0 : roundHalfAway(beats * rules_.tailPoints) * g.fretCount(), 0};
        if (static const char* sl = SDL_getenv("GD08_SCORELOG"); sl && *sl == '2')
            SDL_Log("tail gem %d at %.0f ms dur %.0f ms %d ticks frets %d max %d (%.3f) mult %d score %.3f", gem, double(g.ms), double(g.durationMs), g.durationTicks,
                    g.fretCount(), tail_.max, beats * rules_.tailPoints * g.fretCount(), baseMultiplier_ * bandOrSpMultiplier(), double(score_));
    }
    spGemHit(gem);
    guitarAudible_ = true;
    ++guitarHits_;
    emit(PlayerEvent::Kind::Hit, gem);
}

// Miss / overstrum 0x822c9478 -> 0x822c8d40 [C].
void Player::playerMiss(float t, int gem) {
    if (gem >= 0 && !inPractice(gem)) return;
    penalise(t, gem);
    // gem_miss_callback's $timing_error: how far the gem is, in ms [I: an
    // argument the decompile of 0x822E2B10 lost; the lessons compare it with 500].
    emit(PlayerEvent::Kind::Miss, gem, gem >= 0 ? std::fabs(t - chart_.gems[size_t(gem)].ms) : 0.0f);
    if (!events_.empty()) events_.back().slot = missSlot_;
}

// Pass 0x822c9498 [C]: counts the pass and penalises only when the gem was
// not already penalised by an overstrum (+0xac). No re-attribution of early
// misses (GH1's 500 ms rule is not in GH2's player).
void Player::playerPass(float t, int gem) {
    if (!inPractice(gem)) return;
    ++passes_;
    emit(PlayerEvent::Kind::Pass, gem);
    if (gem > penalisedGem_) penalise(t, gem);
}

// 0x822c8d40 [C]: end_streak, streak reset (the longest kept, 0x822dc518),
// rock meter target 0.0, Star Power phrase miss (not for a phrase's first
// gem), the sustain ended.
void Player::penalise(float t, int gem) {
    emit(PlayerEvent::Kind::EndStreak, gem, float(streak_));
    endStreak();
    crowdUpdate(0.0f, t);
    const int phrase = gem >= 0 ? chart_.gems[size_t(gem)].phrase : -1;
    if (gem < 0 || phrase < 0 || chart_.phrases[size_t(phrase)].firstGem != gem) spPhraseMiss(gem);
    endSustain(t, false);
    finishSustain(t);
    if (gem > penalisedGem_) penalisedGem_ = gem;  // +0xac
    ++penalties_;
    guitarAudible_ = false;
}

// Sustain points (0x822de310, 0x822de428, 0x822d62b0) [C]: every poll
// earned = round_half_away(clamp((t - start_ms) / duration_ms, 0, 1) × max_tail),
// the difference added with the current multiplier; at max the note is
// finished at once.
// The tail points earned at `frac` of the sustain: whole points (round half
// away) unless GD08_SUSTAIN_FLOAT_LEGACY=1 (the unrounded fraction, C20..C39).
// C46 (GAP-036): the earned share is unrounded again: the original's score
// climbs in fractions during a long sustain (That's What You Get, the 2-fret
// sustain at 42.1 .. 45.7 s, max 186 at 4x: +106 / +105 / +105 per 0.5 s,
// never only multiples of 4), and with the max rounded (round_half_away of
// the ticks x 12 / 480 per fret, 18cf3323) the short sustain C40 measured
// (8.75 -> 9 points at 14.2 s, 2,629) comes out the same. GD08_SUSTAIN_WHOLE=1:
// whole points (C40).
float Player::tailEarned(float frac) const {
    static const bool whole = SDL_getenv("GD08_SUSTAIN_WHOLE") != nullptr;
    const float f = frac * float(tail_.max);
    return whole ? float(roundHalfAway(double(f))) : f;
}

void Player::accrueSustain(float t) {
    if (tail_.gem < 0) return;
    const Gem& g = chart_.gems[size_t(tail_.gem)];
    const float frac = g.durationMs > 0 ? std::clamp((t - g.ms) / g.durationMs, 0.0f, 1.0f) : 1.0f;
    // Rock Band adds the unrounded max x fraction - earned each poll, never
    // negative (RB 0x82467928, 0x82461498; the score is a float, 0x82450E78) [C].
    // C40 rounded the earned part to whole points; C46 unrounded again
    // (tailEarned).
    const float earnedF = tailEarned(frac);
    if (earnedF > tail_.earnedF) addScoreF(earnedF - tail_.earnedF), tail_.earnedF = earnedF;
    tail_.earned = roundHalfAway(double(tail_.earnedF));
    if (frac >= 1.0f) finishSustain(t);
}

// Sustain end 0x822c86f8 [C]: rock meter target (earned + 50) / (max + 50).
// A sustain let go with under a tenth of its points earned (0x822de3f8 <
// 0.1) asks the big-note check with the sustain's beat (tick / 480): GH2's
// only blew_big_note, a crowd sound (ui/gen/game.dta), no gameplay effect.
// A big note missed outright or held through says nothing (GD02-150) [C].
void Player::finishSustain(float t) {
    if (tail_.gem < 0) return;
    const Gem& g = chart_.gems[size_t(tail_.gem)];
    const float frac = g.durationMs > 0 ? std::clamp((t - g.ms) / g.durationMs, 0.0f, 1.0f) : 1.0f;
    if (tail_.max > 0 && float(tail_.earned) / float(tail_.max) < 0.1f) bigNoteCheck(tail_.gem);
    const float earnedF = tailEarned(frac);
    if (earnedF > tail_.earnedF) addScoreF(earnedF - tail_.earnedF), tail_.earnedF = earnedF;
    tail_.earned = roundHalfAway(double(tail_.earnedF));
    const Tail done = tail_;
    if (static const char* sl = SDL_getenv("GD08_SCORELOG"); sl && *sl == '2')
        SDL_Log("tail end gem %d at %.0f frac %.4f earnedF %.3f score %.4f", done.gem, double(t), double(frac), double(done.earnedF), double(score_));
    tail_ = {};
    const float head = float(rules_.headPoints);
    crowdUpdate((float(done.earned) + head) / (float(done.max) + head), t);
    emit(PlayerEvent::Kind::HeldNoteReleased, done.gem, done.max > 0 ? float(done.earned) / float(done.max) : 1.0f);
}

// Crowd update 0x822de570 (through 0x822dd3e0) [C]:
//   k = (target > raw && star power active) ? crowd_boost : 1
//   raw' = clamp01((1 - note_weight·k)·raw + note_weight·k·target)
//   rating' = raw' <= lo ? 0 : raw' >= hi ? 1 : (raw' - lo)/(hi - lo)
//   once at or below lose_level it can only rise; during the free ride
//   (progress <= free_ride) it cannot drop to warning_level.
//   Fail when rating < lose_level, unless the mode cannot fail.
void Player::setCrowdRating(float rating) {
    rating_ = std::clamp(rating, 0.0f, 1.0f);
    raw_ = crowd_.rangeLow + (crowd_.rangeHigh - crowd_.rangeLow) * rating_;
}

// A co-op player (0x822DEC68) [C]: its own crowd (weight 1), then the
// band's with the target mapped a + (b - a) × target and weight w.
void Player::crowdUpdate(float target, float t) {
    ownCrowdUpdate(target, t);
    if (band_) band_->crowdUpdate(bandA_ + (bandB_ - bandA_) * target, bandW_, t);
}

void Player::ownCrowdUpdate(float target, float t) {
    if (failed_) return;
    const float k = (target > raw_ && spActive_) ? sp_.crowdBoost : 1.0f;
    const float w = crowd_.noteWeight * k;
    const float raw = std::clamp((1 - w) * raw_ + w * target, 0.0f, 1.0f);
    float rating;
    if (raw <= crowd_.rangeLow) rating = 0;
    else if (raw >= crowd_.rangeHigh) rating = 1;
    else rating = (raw - crowd_.rangeLow) / (crowd_.rangeHigh - crowd_.rangeLow);
    // progress = song position / song length (0x822dd238) [C].
    const float progress = song_.endMs > 0 ? t / song_.endMs : 1.0f;
    if (rating_ <= crowd_.loseLevel && rating <= rating_) return;
    if (rating <= crowd_.warningLevel && progress <= crowd_.freeRide) return;
    raw_ = raw;
    rating_ = rating;
    // 0x822DD3E0 [C]: only a performer that can end the game fails
    // (0x822C6B98: one player and not competitive; the co-op band, never
    // a co-op player: their callers pass noFail), never in competitive modes.
    if (rating_ < crowd_.loseLevel && !noFail_) {
        failed_ = true;
        emit(PlayerEvent::Kind::Failed, -1);
    }
}

PerformerState Player::state() const {
    PerformerState s;
    s.score = score();
    s.streak = streak_;
    s.multiplier = multiplier();
    s.baseMultiplier = baseMultiplier_;
    s.starMeter = meter_->value;
    s.spActive = spActive_;
    s.rock = rating_;
    s.warning = crowd_.warningLevel;
    return s;
}

void Player::setExternal(int score, int streak, int baseMultiplier, bool overdrive, float meter, float rating, int phrasesHit) {
    score_ = float(score);
    streak_ = streak;
    longestStreak_ = std::max(longestStreak_, streak);
    baseMultiplier_ = std::max(1, baseMultiplier);
    spActive_ = overdrive;
    meter_->value = std::clamp(meter, 0.0f, 1.0f);
    spReady_ = meter_->value >= 0.5f;
    rating_ = std::clamp(rating, 0.0f, 1.0f);
    notesHit_ = phrasesHit;
    if (rating_ <= 0 && !noFail_ && !failed_) forceFail();
}

void Player::forceFail() {
    if (failed_) return;
    failed_ = true;
    emit(PlayerEvent::Kind::Failed, -1);
}

// ============================================================= star power

// The meter, clamped to 0..1 (0x822db788) [C]; shared by both co-op players.
void Player::spAdd(float amount) { meter_->value = std::clamp(meter_->value + amount, 0.0f, 1.0f); }

// Gem hit 0x822dc090 [C], phrase state 0 none / 1 broken / 2 armed / 3 captured:
// not deployed: star_gem_hit, the first gem arms, the last gem of an armed
// phrase captures it (+ star_phrase); deployed: the phrase is broken (no
// capturing during Star Power); a gem not in a phrase: state 0.
void Player::spGemHit(int gem) {
    const int p = chart_.gems[size_t(gem)].phrase;
    if (p < 0) {
        spState_ = 0;
        return;
    }
    // RB2 captures a phrase played during Overdrive (card C20: the
    // original's guitar run deployed at 50 % and the phrase 41.97..43.57 s
    // played during it kept Overdrive on 9.7 s, 75 % at ~32 beats a bar
    // [captures]; its gems stay silver while deployed). GH2's rule (no
    // capturing during Star Power) stays for the rules without RB's energy.
    if (spActive_ && !(rules_.rb.spotlightPhrase > 0)) {
        spState_ = 1;
        phraseBroken_[size_t(p)] = 1;
        return;
    }
    emit(PlayerEvent::Kind::StarGemHit, gem);
    const StarPhrase& ph = chart_.phrases[size_t(p)];
    if (gem == ph.firstGem) spState_ = 2;
    if (spState_ == 2 && gem == ph.lastGem) {
        // RB: a completed phrase adds band_energy spotlight_phrase (0.251;
        // RB 0x82464A98 -> 0x82442B10 -> 0x82442A70) [C].
        spAdd(rules_.rb.spotlightPhrase > 0 ? rules_.rb.spotlightPhrase : sp_.phrase);
        spState_ = 3;
        emit(PlayerEvent::Kind::PhraseCaptured, gem);
    }
}

// Phrase miss 0x822dc368 [C]: a miss on a phrase gem breaks the phrase
// (phrase_miss); an overstrum with no gem breaks an armed phrase.
void Player::spPhraseMiss(int gem) {
    if (gem < 0) {
        if (spState_ == 2) spState_ = 1;
        return;
    }
    const int p = chart_.gems[size_t(gem)].phrase;
    if (p < 0) return;  // a miss outside a phrase leaves the state alone [I]
    spState_ = 1;
    if (!phraseBroken_[size_t(p)]) emit(PlayerEvent::Kind::PhraseMissed, gem);
    phraseBroken_[size_t(p)] = 1;
}

// Engage 0x822c80f8 [C]: +0xbc = the state; on TRUE, with the ready flag
// and Star Power not active, it deploys, but with a shared meter (co-op)
// only when the other player is engaged too, and then for both. Every call
// sends sp_engage (player, state) to the game (multi_coop's handler plays
// sp_deploystart.cue).
void Player::starPowerEngage(bool engaged, float t) {
    (void)t;
    if (failed_) return;
    engaged_ = engaged;
    emit(PlayerEvent::Kind::StarPowerEngage, -1, engaged ? 1.0f : 0.0f);
    if (!mercuryEnabled_ || !engaged || spActive_ || !spReady_) return;
    if (!partner_) {
        spStart(true);
        return;
    }
    if (!partner_->engaged_) return;
    spStart(true);
    partner_->spStart(true);
}

// 0x822DBA90 [C]: start_using / stop_using.
void Player::spStart(bool on) {
    if (spActive_ == on) return;
    spActive_ = on;
    emit(on ? PlayerEvent::Kind::StarPowerStart : PlayerEvent::Kind::StarPowerEnd, -1);
}

// Star Power poll 0x822dbd60 / 0x822db3f8 [C]: while deployed the meter
// loses deploy_rate per measure and at 0 Star Power stops (stop_using /
// depleted, the ready flag cleared); otherwise, while the whammy flag is on,
// it gains whammy_rate per beat. Then star_power_ready once the meter
// reaches ready_level. Each co-op player's poll drains the shared meter, so
// with both deployed it empties twice as fast [C]. recharge_rate (0) has no
// reader [C: no other term in the poll].
void Player::spPoll(float t) {
    const double tick = song_.tempo.msToTick(t);
    const double beat = tick / song_.tempo.division();
    const double measure = song_.tempo.tickToMeasure(tick);
    if (!spPolled_) {
        spPolled_ = true;
        spLastBeat_ = beat, spLastMeasure_ = measure;
    }
    if (spActive_) {
        // Rock Band drains 1 / band_energy deploy_beats a beat (RB 0x82445188
        // +0xE0, 0x82442C48 -> 0x82442260); star_power deploy_rate has no
        // reader in RB's XEX [C]. GH2's per-measure rate otherwise.
        if (rules_.rb.deployBeats > 0) spAdd(-static_cast<float>(std::max(0.0, beat - spLastBeat_) / double(rules_.rb.deployBeats)));
        else spAdd(-static_cast<float>(sp_.deployRate * std::max(0.0, measure - spLastMeasure_)));
        if (meter_->value == 0) {
            spStart(false);
            spReady_ = false;
        }
    } else if (whammyOn_ && beat > spLastBeat_) {
        spAdd(static_cast<float>(sp_.whammyRate * (beat - spLastBeat_)));
    }
    spLastBeat_ = beat, spLastMeasure_ = measure;
    if (!spReady_ && meter_->value >= sp_.readyLevel) {
        spReady_ = true;
        emit(PlayerEvent::Kind::StarPowerReady, -1);
    }
}

// Whammy bar movement (0x822c8438) [C]: moving when |Δvalue / Δms| >
// whammy_speed × 0.01 (0.0005 per ms) [C; the 0..1 value range is I].
void Player::setWhammyValue(float value, float t) {
    if (whammyValueSeen_ && t > whammyLastMs_) {
        if (std::abs(value - whammyValue_) / (t - whammyLastMs_) > sp_.whammySpeed * 0.01f) whammyMovedMs_ = t;
    }
    whammyValueSeen_ = true;
    whammyValue_ = value;
    whammyLastMs_ = t;
}

// Whammy flag 0x822c8438 [C]: only while holding a sustain whose phrase is
// armed or captured (state 2 / 3), and while the bar moved within the last
// whammy_timeout (500 ms). Sends whammy_start / whammy_end.
void Player::whammyPoll(float t) {
    if (!whammyStarPowerEnabled_) return;
    bool eligible = false;
    if (sustainGem_ >= 0 && tail_.gem == sustainGem_) {
        const int p = chart_.gems[size_t(sustainGem_)].phrase;
        eligible = p >= 0 && (spState_ == 2 || spState_ == 3);
    }
    const bool moving = whammyKey_ || t - whammyMovedMs_ <= sp_.whammyTimeout * 1000.0f;
    const bool on = eligible && moving;
    if (on != whammyOn_) emit(on ? PlayerEvent::Kind::WhammyStart : PlayerEvent::Kind::WhammyEnd, sustainGem_);
    whammyOn_ = on;
}
