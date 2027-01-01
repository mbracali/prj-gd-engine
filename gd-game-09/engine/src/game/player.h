// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <climits>
#include <cstdint>
#include <memory>
#include <vector>

#include "game/chart.h"
#include "game/rules.h"

enum class ControllerMode {
    Guitar,  // strum bar + frets: the guitar watcher (0x8234e9e8, vtable 0x8205b33c)
    Joypad,  // every fret press is a strum: the joypad watcher (0x8234e1f8, vtable 0x8205b204)
};

struct PlayerEvent {
    // Hit / Miss (overstrum, wrong strum) / Pass (a gem scrolled past unplayed,
    // whether or not it was penalised) and the game's sink events:
    // Hopo (hit by a hammer-on / pull-off), SwingAtHopo (a strum forgiven
    // after one), HeldNoteReleased (value = fraction of the tail kept),
    // BuildStreak / EndStreak, EightX, StarGemHit, PhraseCaptured,
    // PhraseMissed, StarPowerReady, StarPowerStart, StarPowerEnd,
    // WhammyStart / WhammyEnd, Failed, StarPowerEngage (value 1 / 0: the
    // sp_engage message).
    enum class Kind { Hit, Miss, Pass, Hopo, SwingAtHopo, HeldNoteReleased, BuildStreak, EndStreak, EightX,
                      StarGemHit, PhraseCaptured, PhraseMissed, StarPowerReady, StarPowerStart, StarPowerEnd,
                      WhammyStart, WhammyEnd, Failed, StarPowerEngage, BlewBigNote };
    Kind kind;
    int gem;  // gem index, or -1
    float value = 0;
    int slot = -1;  // Miss: the fret the player played (gem_miss_callback's $slot_hit)
};

// What the HUD shows of a performer (a player or the co-op band).
struct PerformerState {
    int score = 0, streak = 0, multiplier = 1, baseMultiplier = 1;
    float starMeter = 0, rock = 0.5f, warning = 0.15f;
    bool spActive = false;
};

// The Star Power meter {value, shown} (0x822DB478): each player's own, or
// one shared by both co-op players (shared_star_meter, 0x822C9E80 /
// 0x822C69E8) [C].
struct StarMeter {
    float value = 0;
};

class BandPerformer;
class DrumPlayer;  // Rock Band's faithful drum watcher (game/drum_player.h)

// One player of GH2 (Xbox 360): the beatmatch watcher (input judgement), the
// Player (score, streak), its Star Power object and its crowd (rock meter),
// following docs/FINDINGS.md and docs/multiplayer.md. Addresses are
// default.xex's (Ghidra, image base 0x82000000); [C] confirmed there, [I]
// inferred. All times are song milliseconds.
//
// Two players (docs/multiplayer.md): face-off players own their gems
// (player_mask, `index`); the scores are normalised (0x822BB320); co-op
// players (vtable 0x82049004) feed the band (game/band_performer.h) and
// share one Star Power meter that both must engage.
class Player {
public:
    // `index`: this face-off player's number for gem ownership (player_mask,
    // 0x82347688) [C]; -1 (single player and the other modes) owns every gem.
    // The parser fills player_mask from the face-off section notes, which
    // only face-off uses [I: single player cannot skip any gem].
    // `config`: the mode's score_config (default_config, or coop_config in
    // co-op) [C]; nullptr is default_config.
    Player(const Song& song, Part part, Difficulty difficulty, const Rules& rules, ControllerMode mode, bool noFail,
           int index = -1, const ScoreConfig* config = nullptr);
    // Out of line: the DrumPlayer member (unique_ptr to an incomplete type).
    ~Player();

    // ---- two players (docs/multiplayer.md)
    // The player's number (player +0x9c), for the normalisation and the
    // shared deploy; `index` above (ownership) is set only in face-off.
    void setNumber(int number) { number_ = number; }
    // Every point × this (use_normalization, 0x822BB320 / 0x822C6A58) [C].
    void setNormalisation(float factor) { norm_ = factor; }
    float normalisation() const { return norm_; }
    // 0x822DCF70 [C]: the multiplier's average over the song (+0x74 / the clock).
    float nowMsForTest() const { return avgClockMs_; }
    float averageMultiplier() const { return avgClockMs_ > 0 ? mulTime_ / avgClockMs_ : 0; }
    // Co-op: one meter for both players, the other player (both must
    // engage, 0x822C80F8) and the band with this player's crowd mix
    // (0x822DEC68, +0x118 / +0x11c / +0x120) [C].
    void shareStarMeter(StarMeter* meter, Player* partner) { meter_ = meter, partner_ = partner; }
    void setBand(BandPerformer* band, float a, float b, float w) { band_ = band, bandA_ = a, bandB_ = b, bandW_ = w; }

    // Controller layer (guitar controller 0x8234c538 down / 0x8234c6d0 up).
    void fretDown(int fret, float t);
    void fretUp(int fret, float t);
    void strum(float t);
    // Engaging Star Power (Select or tilt: force_mercury; down = TRUE, up =
    // FALSE), 0x822C80F8 [C]. starPowerButton(t) = engage(TRUE).
    void starPowerEngage(bool engaged, float t);
    void starPowerButton(float t) { starPowerEngage(true, t); }
    bool starPowerEngaged() const { return engaged_; }
    // Whammy bar, 0 rest .. 1 full press [I: the range, FINDINGS open
    // question 6], sampled every frame.
    void setWhammyValue(float value, float t);
    // A digital whammy (a key): counts as a moving bar while held. Engine
    // convenience for keyboards; GH2 only has the analog bar [I].
    void setWhammy(bool held) { whammyKey_ = held; }
    // Watcher +0x2c: added to the input time (the player's lag setting) [C].
    void setCalibrationMs(float ms) { offset_ = ms; }
    // set_whammystarpowerenabled / set_mercuryswitchenabled (the tutorials'
    // switches, 0x822C7060) [C].
    void setWhammyStarPowerEnabled(bool on) { whammyStarPowerEnabled_ = on; }
    void setMercurySwitchEnabled(bool on) { mercuryEnabled_ = on; }
    // The tutorials' Star Power natives: the meter set, clamped to 0..1; the
    // meter lost per measure while deployed and the meter a captured phrase
    // adds replaced for this song [C].
    // A meter set from outside (the cheats, the walks): under ready_level
    // it is not ready (spPoll makes it ready again at ready_level).
    void setStarMeter(float v) {
        meter_->value = v < 0 ? 0.0f : v > 1 ? 1.0f : v;
        if (!spActive_ && meter_->value < sp_.readyLevel) spReady_ = false;
    }
    void setDeployRate(float r) { sp_.deployRate = r; }
    void setPhraseBoost(float b) { sp_.phrase = b; }
    // Enhanced Options > Forgiving Hammer-ons and Pull-offs [I: the port's]:
    // no lock after a wrong hammer-on, and a HOPO whose fret is held when it
    // arrives plays by itself.
    void setForgivingHopos(bool on) { forgiving_ = on; }
    bool forgivingHopos() const { return forgiving_; }
    // Enhanced Options > Accessibility > Easy Chords (GDALL-039) [the port's]:
    // a chord counts when the held frets are any non-empty part of it (no fret
    // outside it), and its sustain lasts while any of its frets is held. Off:
    // as the original.
    void setEasyChords(bool on) { easyChords_ = on; }
    bool easyChords() const { return easyChords_; }
    // Practice: gems before `firstGem` are skipped (watcher +0x1c) and the
    // player counts only gems with ticks in [startTick, endTick) (+0xf0/+0xf4) [C].
    void setPracticeRange(int firstGem, int startTick, int endTick);
    // The track's big notes (Song::bigNotes, ticks; PS2 0x00110cc0): a gem
    // passed, or a sustain let go with under a tenth of its points, within
    // 0.2 beats of the next one blows it (BlewBigNote, game.dta
    // blew_big_note); each big note is looked at once (0x00110e78) [C].
    void setBigNotes(std::vector<int> ticks) { bigNotes_ = std::move(ticks), nextBigNote_ = 0; }
    // The bass part's ranges (Song::bassRanges; set for a bass player only).
    void setBassRanges(std::vector<std::pair<float, float>> ms) { bassRanges_ = std::move(ms); }
    // Audit 3 A5/A6: the Big Rock Ending. Gems at or after `fromMs` add no
    // note points (the final gems are judged but the score stays frozen
    // from the [coda] tick); strums / pads in [fromMs, lanesEndMs] are lane
    // strikes, never an overstrum.
    void setCoda(float fromMs, float lanesEndMs) { codaFromMs_ = fromMs, codaLanesEndMs_ = lanesEndMs; }
    void update(float t);

    const Chart& chart() const { return chart_; }
    // A drum fill's freestyle gems (players 0x80, game/rb_bonus.cpp) are nobody's (card C20).
    bool owned(int gem) const {
        const Gem& g = chart_.gems[size_t(gem)];
        return g.players != 0x80 && (index_ < 0 || g.ownedBy(index_));
    }
    // C37 (GAP-055): the gems the results count (notes_hit_fraction,
    // percent_hit, "942/942"): the player's own, not a drum fill's freestyle
    // gems [I: the original's perfect drums run on WGTB reads 942 NOTE
    // STREAK, 100%, with 253 gems under the fills it showed].
    int countedGems() const {
        int n = 0;
        for (size_t i = 0; i < chart_.gems.size(); ++i) n += owned(int(i)) ? 1 : 0;
        return n;
    }
    bool gemHit(int i) const { return hit_[size_t(i)] != 0; }
    int sustainGem() const { return sustainGem_; }
    uint32_t heldFrets() const { return held_; }
    // +0x6c, a float read with fctiwz (0x822DCB80) [C].
    int score() const { return int(score_); }
    int streak() const { return streak_; }
    int longestStreak() const { return longestStreak_; }
    int multiplier() const { return baseMultiplier_ * bandOrSpMultiplier(); }
    void setBandBonus(int m) { bandBonus_ = m; }
    // Rock Band's drums (DrumTrackWatcherImpl, Swing RB 0x824A2320): every
    // pad of a chord is its own gem (splitDrumChords) [C]. Turning it on
    // builds the faithful drum judge (DrumPlayer) that drumStrike() feeds.
    void setDrumMode(bool on);
    bool drumMode() const { return drumMode_; }
    // A drum pad / kick struck at song time t: lane 0 kick, 1 red, 2 yellow,
    // 3 blue, 4 green (game/drum_player.h). The strike is matched by the
    // faithful DrumPlayer (wave 02, controls B1); this Player then scores the
    // gem it chose through the usual hit / overstrum path, so the HUD, the
    // band, the bonuses and the track keep working. Routed instead of the
    // guitar frets / strum, replacing the fret-collapse path.
    void drumStrike(int lane, float t);
    // A one-player song takes every device (D34 / D35): the watcher follows
    // the device that plays, a gamepad's (every fret press strums) or a
    // guitar's / the keyboard's (strummed) (GD09-056).
    ControllerMode controllerMode() const { return mode_; }
    void setControllerMode(ControllerMode m) { if (!drumMode_) mode_ = m; }
    // A saved member returns from the brink at this gem (RB 0x82442060): the
    // gems before it pass without a penalty [C].
    void skipUntil(int gem) { firstPlayable_ = std::max(firstPlayable_, gem); }
    // A deploy spent on saving a bandmate (RB 0x82442B20 -> 0x82442AC0) [C]:
    // no Overdrive, the energy less save_energy.
    void spendSave(float cost) {
        spActive_ = false, engaged_ = false;
        meter_->value = std::max(0.0f, meter_->value - cost);
        spReady_ = meter_->value >= sp_.readyLevel;
    }
    // The streak multiplier without Star Power's doubling (1..4).
    int baseMultiplier() const { return baseMultiplier_; }
    int notesHit() const { return notesHit_; }
    // Gems passed unhit (0x822c9498's count; practice: its sections' only) [C].
    int gemsPassed() const { return passes_; }
    int passes() const { return passes_; }
    int penalties() const { return penalties_; }
    int perfectHits() const { return perfect_; }
    int goodHits() const { return good_; }
    float rockMeter() const { return rating_; }
    // The crowd's SetRating (0x822DE530): the rating clamped to 0..1, raw
    // at that point of the range (GamePanel sets 1 for an encore, 0x822CCA60).
    void setCrowdRating(float rating);
    float warningLevel() const { return crowd_.warningLevel; }
    float starMeter() const { return meter_->value; }
    PerformerState state() const;
    bool starPowerReady() const { return spReady_ && !spActive_; }
    bool starPowerActive() const { return spActive_; }
    bool whammying() const;
    // The whammy bar's position (0 rest .. 1), 1 while a whammy key is held:
    // the track bends sustained tails with it.
    float whammyBar() const { return whammyKey_ ? 1.0f : whammyValue_; }
    // The audio's bend (0x8234FF18): the guitar's speed while a sustain is
    // whammied (<= 1); guitarHits() counts the hits, each resyncs the slip voice.
    float bendSpeed() const { return bendSpeed_; }
    int guitarHits() const { return guitarHits_; }
    bool phraseIntact(int phrase) const;
    bool failed() const { return failed_; }
    // Development aid (GD09_FAIL_AT): fails the song now, as an empty rock
    // meter does (the Failed event; no-fail does not stop it).
    void forceFail();
    // The base score (0x826a0ab0) and the stars it gives (0x822d6410) [C].
    int baseScore() const { return baseScore_; }
    int stars() const;
    // Whether this player's guitar track is heard: GH1's UnmuteBeatMatchAudio
    // behaviour (on with a hit, off with a miss / pass / sustain let go
    // early) [I for GH2].
    bool guitarAudible() const { return guitarAudible_; }
    std::vector<PlayerEvent> takeEvents();
    // Rock Band's vocals (game/vocal_player.h, wave 02): the singer's
    // judge scores, and this player (on the empty gem chart) carries its
    // numbers for the HUD, the band and the results. A rating at 0 fails
    // the song unless no-fail.
    void setExternal(int score, int streak, int baseMultiplier, bool overdrive, float meter, float rating, int phrasesHit);
    // Rock Band's bonuses (game/rb_bonus.h): solo awards, the Big Rock Ending.
    void addBonus(int points) { score_ += float(points); }

private:
    // ---- watcher
    int nearestGem(float t) const;
    bool inWindow(int gem, float t) const;
    bool hopoEligible(int k) const;
    void swing(float t, int slot, bool isStrum);
    void nonStrumSwing(float t, int slot, bool hammer);
    void watcherFretDown(int slot, float t);
    void watcherFretUp(int slot, float t);
    void fretChange(float t, int pressed);
    void joypadPress(int slot, float t);
    void watcherHit(float t, int slot, int gem, bool hopo);
    void watcherMiss(float t, int slot, int gem);
    void endSustain(float t, bool early);
    void sweep(float t);
    void clearPending() { pending_ = {}; }

    // ---- player
    void playerHit(float t, int gem);
    void playerMiss(float t, int gem);
    void playerPass(float t, int gem);
    void penalise(float t, int gem);
    void addScore(int points);
    void addScoreF(float points);
    void endStreak();
    void setStreak(int streak);
    void accrueSustain(float t);
    float tailEarned(float frac) const;
    void finishSustain(float t);
    void crowdUpdate(float target, float t);
    void ownCrowdUpdate(float target, float t);
    bool inPractice(int gem) const;
    bool whammyStarPowerEnabled_ = true, mercuryEnabled_ = true;
    int missSlot_ = -1;
    void bigNoteCheck(int gem);
    std::vector<int> bigNotes_;
    size_t nextBigNote_ = 0;

    // ---- star power
    int spMultiplier() const { return spActive_ ? sp_.multiplier : 1; }
    // Rock Band: the band's bonus multiplier (bonuses multiplier[members
    // deploying], RB 0x8243F810, used for every member at RB 0x824415A8)
    // [C]; -1: this player's own (solo: 2 while deployed, the same value).
    int bandOrSpMultiplier() const {
        if (bandBonus_ > 0) return bandBonus_;
        if (!rules_.rb.bandMultiplier.empty()) return rules_.rb.bandMultiplier[std::min<size_t>(spActive_ ? 1 : 0, rules_.rb.bandMultiplier.size() - 1)];
        return spMultiplier();
    }
    int bandBonus_ = -1;
    bool drumMode_ = false;
    std::unique_ptr<DrumPlayer> drum_;  // the live drum judge (drumMode_); null otherwise
    float lastDrumPassMs_ = -1e9f;
    bool hopoChain_ = false;
    void spStart(bool on);
    void spAdd(float amount);
    void spGemHit(int gem);
    void spPhraseMiss(int gem);
    void spPoll(float t);
    void whammyPoll(float t);

    void emit(PlayerEvent::Kind kind, int gem, float value = 0) { events_.push_back({kind, gem, value}); }

    const Song& song_;
    const Chart& chart_;
    float codaFromMs_ = 1e30f, codaLanesEndMs_ = -1;
    const Rules& rules_;
    CrowdRules crowd_;
    StarPowerRules sp_;
    Difficulty difficulty_;
    ControllerMode mode_;
    bool noFail_;
    int index_;
    int number_ = 0;
    float norm_ = 1;
    float mulTime_ = 0, avgClockMs_ = 0, avgLastMs_ = -1;  // +0x74, 0x822DD298
    BandPerformer* band_ = nullptr;
    float bandA_ = 0, bandB_ = 1, bandW_ = 1;
    Player* partner_ = nullptr;
    bool engaged_ = false;  // +0xbc
    std::vector<uint8_t> hit_;
    std::vector<PlayerEvent> events_;
    int baseScore_ = 0;

    // Controller / player sink.
    float lastStrumMs_ = -1e9f;  // sink 0x8233aa80: last accepted strum

    // Watcher fields (offsets of the guitar watcher, FINDINGS "Watcher fields").
    float offset_ = 0;            // +0x2c calibration
    bool forgiving_ = false;
    bool easyChords_ = false;
    bool chordMatch(uint32_t frets, uint32_t held) const {
        return easyChords_ ? held != 0 && (held & ~frets) == 0 : frets == held;
    }
    int lastHit_ = -1;            // +0x18
    int firstPlayable_ = 0;       // +0x1c
    int sustainGem_ = -1;         // +0x24
    float sustainEndMs_ = 0;      // +0x28
    int sweep_ = -1;              // +0x4c
    float lastOverstrumMs_ = -1e9f;  // +0x54
    uint32_t held_ = 0;           // +0x84
    int hopoHit_ = -1;            // +0x88
    int lockedGem_ = -1;          // +0x8c
    float chordFixMs_ = -1e9f;    // +0x90
    float lastHopoTryMs_ = -1e9f; // +0x94: the last hit (no hammer-on try at that instant)
    struct Pending {              // +0x98 .. +0xa4
        int gem = -1;
        int slot = -1;
        float deadline = 0;
        bool afterHopo = false;
    } pending_;
    // Joypad watcher: a chord being completed within joypadChordMs (0x8234e350).
    int padChordGem_ = -1;
    uint32_t padChordGot_ = 0;
    float padChordDeadline_ = 0;

    // Player.
    float score_ = 0;
    int streak_ = 0, longestStreak_ = 0;
    int baseMultiplier_ = 1;
    int notesHit_ = 0, passes_ = 0, penalties_ = 0, perfect_ = 0, good_ = 0;
    int penalisedGem_ = -1;  // +0xac: the highest gem already penalised
    int practiceStartTick_ = INT_MIN, practiceEndTick_ = INT_MAX;  // +0xf0 / +0xf4
    std::vector<std::pair<float, float>> bassRanges_;
    struct Tail {  // the open sustain record (0x822de310)
        int gem = -1;
        int max = 0;
        int earned = 0;
        float earnedF = 0;  // RB: the unrounded share already added
    } tail_;
    bool guitarAudible_ = true;
    float bendSpeed_ = 1, bendBase_ = -1, sustainHitMs_ = 0;  // +0x78 (the bar's rest), +0x74
    bool bendArmed_ = false;                                  // +0x68
    int guitarHits_ = 0;
    void updateBend(float t);

    // Crowd (player +0x40).
    float raw_ = 0;      // +8
    float rating_ = 0.5f;  // +0xc
    bool failed_ = false;

    // Star Power (0x822db498); its meter (+0x6c) is ownMeter_ or the shared one.
    StarMeter ownMeter_;
    StarMeter* meter_ = &ownMeter_;
    bool spReady_ = false, spActive_ = false;
    int spState_ = 0;  // 0 none, 1 broken, 2 armed, 3 captured
    std::vector<uint8_t> phraseBroken_;  // drawing: the phrase can no longer be captured
    double spLastBeat_ = 0, spLastMeasure_ = 0;
    bool spPolled_ = false;
    bool whammyKey_ = false, whammyOn_ = false;
    float whammyValue_ = 0, whammyLastMs_ = -1e9f, whammyMovedMs_ = -1e9f;
    bool whammyValueSeen_ = false;
};
