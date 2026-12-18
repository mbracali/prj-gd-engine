// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The Jam!'s play rules, one engine per part (the owner's mix):
//
//   Guitar, Bass   Guitar Hero III: strum inside the window with the right
//                  frets (lower frets may be held on single notes, chords
//                  must be exact); HOPOs hit by fretting alone after a hit
//                  note; a strum with nothing to hit is an overstrum (streak
//                  lost); sustains score while held; Star Power from whole
//                  phrases and whammied phrase sustains, activated with
//                  Select / tilt at half a meter. Multiplier up to 4x on
//                  guitar and 6x on bass (the owner's bass groove), doubled
//                  by Star Power.
//   Drums          Rock Band 1: every gem is hit on its own (the kick is a
//                  lane); hits with nothing to hit cost nothing; Overdrive
//                  from whole phrases, activated by the green crash closing
//                  a drum fill (fills show only with half a meter). Up to 4x,
//                  doubled by Overdrive.
//
// Pure logic, no SDL: update() takes the song time the input was read at.
#include <cstdint>
#include <memory>
#include <vector>

#include "game/chart.h"

namespace gd00 {

// One frame of a player's controller, already in lanes.
struct PlayInput {
    uint8_t frets = 0;   // guitar / bass: frets held (bit 0 green .. bit 4 orange)
    bool strum = false;  // guitar / bass: a strum edge since the last update
    float whammy = 0;    // 0..1 (a digital Whammy key: the gameplay sends a wave while it is held)
    bool sp = false;     // Star Power / Overdrive button edge (Select, tilt)
    uint8_t hits = 0;    // drums: lanes hit since the last update (bit 0 kick)
};

struct PlayStats {
    int64_t score = 0;
    int streak = 0, bestStreak = 0;
    int hit = 0, missed = 0, overstrums = 0;
    int total = 0;          // notes (guitar) / gems (drums) in the track
    int multiplier = 1;     // with Star Power applied
    int maxMultiplier = 4;  // without Star Power (4, or 6 on bass)
    float energy = 0;       // Star Power / Overdrive meter, 0..1
    bool active = false;    // Star Power / Overdrive on
    float rock = 0.5f;      // the rock meter, 0..1 (0 = failed)
    int phrasesHit = 0;
    bool failed = false;
    // The base multiplier (no Star Power) and the progress to the next, 0..1.
    int baseMultiplier() const { return active ? multiplier / 2 : multiplier; }
    float multiplierProgress = 0;
};

// What happened, for sounds and highway effects (taken each frame).
struct PlayEvent {
    enum Kind : uint8_t { Hit, Miss, Overstrum, PhraseDone, PhraseMissed, SpReady, SpOn, SpOff, MultUp, Fail } kind = Hit;
    uint8_t lanes = 0;
    int note = -1;
};

// Per note, for drawing.
struct NoteView {
    uint8_t hitLanes = 0;   // lanes hit (all of a guitar note's lanes once hit)
    bool missed = false;
    bool sustaining = false;  // its sustain is being held now
    double sustainCut = -1;   // a sustain let go early: when (< 0: not cut)
    bool hidden = false;      // drums: inside a shown fill (free play, not judged)
};

class PlayRules {
public:
    static std::unique_ptr<PlayRules> make(Part part, const Track& track, const std::vector<Beat>& beats);
    virtual ~PlayRules() = default;

    // Advances to `songTime` (seconds) with this frame's input.
    virtual void update(double songTime, const PlayInput& in) = 0;

    const PlayStats& stats() const { return stats_; }
    const std::vector<NoteView>& notes() const { return view_; }
    std::vector<PlayEvent> takeEvents() { return std::move(events_); }
    // The player's stem plays (false from a miss until the next hit).
    bool stemOn() const { return stemOn_; }
    // Drums: whether fill `i` (Track::fills) is shown (asks for activation).
    bool fillShown(int i) const { return i >= 0 && i < int(fillShown_.size()) && fillShown_[size_t(i)] == 1; }
    // Seconds of one beat at `t` (from the chart's beats; 0.5 without).
    double beatLength(double t) const;
    // Guitar / bass: the whammy bar is being moved (it moved within the last
    // kWhammyHold seconds). Sustains bend and Star Power sustains fill only then.
    bool whammying() const { return whammying_; }
    // The band saved this failed player (Band, another player's Star Power /
    // Overdrive): back in with some rock meter.
    void revive();

    // Hit windows (seconds before / after the note).
    static constexpr double kGuitarEarly = 0.100, kGuitarLate = 0.090;
    static constexpr double kDrumEarly = 0.095, kDrumLate = 0.095;
    static constexpr double kWhammyHold = 0.15;     // seconds a whammy move counts
    static constexpr float kWhammyMove = 0.02f;     // the bar's travel that counts as a move
    static constexpr float kReviveRock = 0.4f;

    bool noFail = false;

protected:
    PlayRules(Part part, const Track& track, const std::vector<Beat>& beats);
    void scoreHit(int note, uint8_t lanes, int gems);
    void breakStreak(int note, uint8_t lanes, PlayEvent::Kind kind);
    void phraseNoteResult(int note, bool hit);
    void updateEnergy(double now, double dt);
    void tryActivate();
    void addEvent(PlayEvent::Kind k, uint8_t lanes = 0, int note = -1) { events_.push_back({k, lanes, note}); }
    void setRock(float v);

    Part part_;
    const Track& track_;
    const std::vector<Beat>& beats_;
    PlayStats stats_;
    std::vector<NoteView> view_;
    std::vector<PlayEvent> events_;
    std::vector<bool> phraseBroken_;
    bool stemOn_ = true;
    bool whammying_ = false;
    std::vector<int8_t> fillShown_;  // -1 not decided yet, 0 hidden, 1 shown
    double last_ = -1e9;
    int gemsPerStep_ = 10;  // multiplier step
};

}  // namespace gd00
