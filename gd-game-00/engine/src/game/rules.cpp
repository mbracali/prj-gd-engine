// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The play rules: Guitar Hero III for guitar / bass, Rock Band 1 for drums
// (see rules.h).
#include "game/rules.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace gd00 {

namespace {

constexpr int kGuitarNotePoints = 50;   // per gem (a 3-note chord is 150)
constexpr int kSustainBeatPoints = 25;  // per beat held, per gem
constexpr int kDrumGemPoints = 25;
constexpr float kPhraseEnergy = 0.25f;
constexpr double kMeterBeats = 32;      // a full meter lasts 32 beats
constexpr double kWhammyBeats = 8;      // a quarter meter per 8 beats whammied
constexpr double kStrumGrace = 0.035;   // a strum waits this long for the frets
constexpr double kFillDecide = 2.0;     // a fill is shown (or not) this long before it starts

int popcount(uint8_t v) { return std::popcount(unsigned(v)); }

}  // namespace

PlayRules::PlayRules(Part part, const Track& track, const std::vector<Beat>& beats)
    : part_(part), track_(track), beats_(beats) {
    view_.resize(track.notes.size());
    phraseBroken_.assign(track.phrases.size(), false);
    fillShown_.assign(track.fills.size(), -1);
    stats_.maxMultiplier = part == Part::Bass ? 6 : 4;
    if (part == Part::Drums)
        for (const Note& n : track.notes) stats_.total += popcount(n.lanes);
    else
        stats_.total = int(track.notes.size());
}

double PlayRules::beatLength(double t) const {
    if (beats_.size() < 2) return 0.5;
    auto it = std::upper_bound(beats_.begin(), beats_.end(), t, [](double v, const Beat& b) { return v < b.time; });
    size_t i = it == beats_.begin() ? 0 : size_t(it - beats_.begin()) - 1;
    if (i + 1 >= beats_.size()) i = beats_.size() - 2;
    const double len = beats_[i + 1].time - beats_[i].time;
    return len > 0.05 && len < 4 ? len : 0.5;
}

void PlayRules::setRock(float v) {
    stats_.rock = std::clamp(v, 0.f, 1.f);
    if (stats_.rock <= 0 && !noFail && !stats_.failed) {
        stats_.failed = true;
        addEvent(PlayEvent::Fail);
    }
}

void PlayRules::revive() {
    if (!stats_.failed) return;
    stats_.failed = false;
    stats_.rock = kReviveRock;
}

void PlayRules::scoreHit(int note, uint8_t lanes, int gems) {
    const int before = stats_.baseMultiplier();
    stats_.streak += part_ == Part::Drums ? gems : 1;
    stats_.bestStreak = std::max(stats_.bestStreak, stats_.streak);
    stats_.hit += part_ == Part::Drums ? gems : 1;
    const int base = std::min(1 + stats_.streak / gemsPerStep_, stats_.maxMultiplier);
    stats_.multiplier = base * (stats_.active ? 2 : 1);
    stats_.multiplierProgress = base >= stats_.maxMultiplier ? 1.f : float(stats_.streak % gemsPerStep_) / float(gemsPerStep_);
    if (base > before) addEvent(PlayEvent::MultUp, lanes, note);
    stats_.score += int64_t(part_ == Part::Drums ? kDrumGemPoints : kGuitarNotePoints) * gems * stats_.multiplier;
    stemOn_ = true;
    setRock(stats_.rock + (part_ == Part::Drums ? 0.012f : 0.02f) * float(part_ == Part::Drums ? gems : 1));
    addEvent(PlayEvent::Hit, lanes, note);
}

void PlayRules::breakStreak(int note, uint8_t lanes, PlayEvent::Kind kind) {
    stats_.streak = 0;
    stats_.multiplier = stats_.active ? 2 : 1;
    stats_.multiplierProgress = 0;
    stemOn_ = false;
    if (kind == PlayEvent::Overstrum) {
        ++stats_.overstrums;
        setRock(stats_.rock - 0.03f);
    } else {
        stats_.missed += part_ == Part::Drums ? std::max(1, popcount(lanes)) : 1;
        setRock(stats_.rock - 0.045f);
    }
    addEvent(kind, lanes, note);
}

void PlayRules::phraseNoteResult(int note, bool hit) {
    const int p = track_.notes[size_t(note)].phrase;
    if (p < 0 || p >= int(phraseBroken_.size())) return;
    if (!hit) {
        if (!phraseBroken_[size_t(p)]) addEvent(PlayEvent::PhraseMissed, 0, note);
        phraseBroken_[size_t(p)] = true;
        return;
    }
    // The phrase's last note?
    const bool last = size_t(note) + 1 >= track_.notes.size() || track_.notes[size_t(note) + 1].phrase != p;
    if (!last || phraseBroken_[size_t(p)]) return;
    phraseBroken_[size_t(p)] = true;  // counted once
    const bool wasReady = stats_.energy >= 0.5f;
    stats_.energy = std::min(1.f, stats_.energy + kPhraseEnergy);
    ++stats_.phrasesHit;
    addEvent(PlayEvent::PhraseDone, track_.notes[size_t(note)].lanes, note);
    if (!wasReady && stats_.energy >= 0.5f && !stats_.active) addEvent(PlayEvent::SpReady);
}

void PlayRules::tryActivate() {
    if (stats_.active || stats_.energy < 0.5f) return;
    const int base = stats_.baseMultiplier();
    stats_.active = true;
    stats_.multiplier = base * 2;
    addEvent(PlayEvent::SpOn);
}

void PlayRules::updateEnergy(double now, double dt) {
    if (!stats_.active || dt <= 0) return;
    stats_.energy -= float(dt / (kMeterBeats * beatLength(now)));
    if (stats_.energy <= 0) {
        stats_.energy = 0;
        stats_.active = false;
        stats_.multiplier = std::max(1, stats_.multiplier / 2);
        addEvent(PlayEvent::SpOff);
    }
}

namespace {

// ------------------------------------------------------------ Guitar Hero III

class GuitarRules : public PlayRules {
public:
    GuitarRules(Part part, const Track& track, const std::vector<Beat>& beats) : PlayRules(part, track, beats) {}

    void update(double now, const PlayInput& in) override {
        const double dt = last_ < -1e8 ? 0 : std::max(0.0, now - last_);
        const auto& notes = track_.notes;

        // Notes past the window are missed.
        while (next_ < notes.size() && notes[next_].time + kGuitarLate < now) {
            if (view_[next_].hitLanes == 0) miss(int(next_));
            ++next_;
        }
        if (in.sp) tryActivate();

        if (in.frets != frets_) fretsChanged_ = true;
        frets_ = in.frets;

        // A strum: wait a moment for the frets (they are often a frame late).
        if (in.strum) {
            if (pendingStrum_ >= 0) overstrum();
            pendingStrum_ = now;
        }
        if (pendingStrum_ >= 0) {
            if (int n = findStrumTarget(now); n >= 0) {
                hitNote(n, now, false);
                pendingStrum_ = -1;
            } else if (now - pendingStrum_ >= kStrumGrace) {
                // A strum right after a tapped HOPO is that note's strum, not an overstrum.
                if (now - tapTime_ > kGuitarLate + kStrumGrace) overstrum();
                pendingStrum_ = -1;
            }
        }
        // HOPOs: fretting alone, after a hit note.
        if (fretsChanged_ && pendingStrum_ < 0)
            if (int n = findTapTarget(now); n >= 0) {
                hitNote(n, now, true);
                tapTime_ = now;
            }

        // The whammy moves: from where it was when it last moved, not frame to
        // frame (a slow push at a high frame rate still counts).
        if (std::fabs(in.whammy - whammyRef_) > kWhammyMove) whammyRef_ = in.whammy, whammyUntil_ = now + kWhammyHold;
        whammying_ = now < whammyUntil_;
        holdSustain(now, in);
        updateEnergy(now, dt);
        last_ = now;
    }

private:
    bool fretsMatch(uint8_t lanes, uint8_t held) const {
        if (popcount(lanes) > 1) return held == lanes;  // chords: exact
        // A single note: its fret held, lower frets may be held too (anchoring).
        if (!(held & lanes)) return false;
        return (held & ~uint8_t((lanes << 1) - 1)) == 0;
    }

    int findStrumTarget(double now) const {
        for (size_t i = next_; i < track_.notes.size(); ++i) {
            const Note& n = track_.notes[i];
            if (n.time - kGuitarEarly > now) break;
            if (view_[i].hitLanes || view_[i].missed) continue;
            if (n.time + kGuitarLate < now) continue;
            if (fretsMatch(n.lanes, frets_)) return int(i);
        }
        return -1;
    }

    int findTapTarget(double now) const {
        // The first note still to play, if it is a HOPO in the window after a hit note.
        size_t i = next_;
        while (i < track_.notes.size() && (view_[i].hitLanes || view_[i].missed)) ++i;
        if (i >= track_.notes.size() || i == 0) return -1;
        const Note& n = track_.notes[i];
        if (!n.hopo || n.time - kGuitarEarly > now || n.time + kGuitarLate < now) return -1;
        if (stats_.streak == 0 || view_[i - 1].hitLanes == 0) return -1;
        return fretsMatch(n.lanes, frets_) ? int(i) : -1;
    }

    void hitNote(int n, double now, bool tapped) {
        (void)tapped;
        // Notes skipped before it are missed.
        for (size_t i = next_; i < size_t(n); ++i)
            if (!view_[i].hitLanes && !view_[i].missed) miss(int(i));
        endSustain(now);
        const Note& note = track_.notes[size_t(n)];
        view_[size_t(n)].hitLanes = note.lanes;
        scoreHit(n, note.lanes, popcount(note.lanes));
        phraseNoteResult(n, true);
        fretsChanged_ = false;
        if (note.length > 0) {
            sustain_ = n;
            sustainFrom_ = std::max(now, note.time);
            view_[size_t(n)].sustaining = true;
        }
        next_ = std::max(next_, size_t(n) + 1);
    }

    void miss(int n) {
        view_[size_t(n)].missed = true;
        breakStreak(n, track_.notes[size_t(n)].lanes, PlayEvent::Miss);
        phraseNoteResult(n, false);
    }

    void overstrum() { breakStreak(-1, 0, PlayEvent::Overstrum); }

    void holdSustain(double now, const PlayInput& in) {
        if (sustain_ < 0) return;
        const Note& n = track_.notes[size_t(sustain_)];
        const double end = n.time + n.length;
        const bool held = popcount(n.lanes) > 1 ? (in.frets & n.lanes) == n.lanes : (in.frets & n.lanes) != 0;
        const double upTo = std::min(now, end);
        if (upTo > sustainFrom_) {
            // Points for the time held, per beat and gem, with the multiplier.
            susPoints_ += (upTo - sustainFrom_) / beatLength(sustainFrom_) * kSustainBeatPoints * popcount(n.lanes) * stats_.multiplier;
            const int64_t whole = int64_t(susPoints_);
            stats_.score += whole;
            susPoints_ -= double(whole);
            // Whammy on a Star Power sustain fills the meter.
            if (n.phrase >= 0 && whammying_) {
                const bool wasReady = stats_.energy >= 0.5f;
                stats_.energy = std::min(1.f, stats_.energy + float((upTo - sustainFrom_) / (kWhammyBeats * beatLength(upTo)) * 0.25));
                if (!wasReady && stats_.energy >= 0.5f && !stats_.active) addEvent(PlayEvent::SpReady);
            }
            sustainFrom_ = upTo;
        }
        if (now >= end) {
            view_[size_t(sustain_)].sustaining = false;
            sustain_ = -1;
        } else if (!held) {
            endSustain(now);
        }
    }

    void endSustain(double now) {
        if (sustain_ < 0) return;
        const Note& n = track_.notes[size_t(sustain_)];
        if (now < n.time + n.length) view_[size_t(sustain_)].sustainCut = std::max(now, n.time);
        view_[size_t(sustain_)].sustaining = false;
        sustain_ = -1;
    }

    size_t next_ = 0;
    uint8_t frets_ = 0;
    bool fretsChanged_ = false;
    double pendingStrum_ = -1, tapTime_ = -100;
    int sustain_ = -1;
    double sustainFrom_ = 0, susPoints_ = 0;
    float whammyRef_ = 0;
    double whammyUntil_ = -1e9;
};

// ------------------------------------------------------------ Rock Band 1 drums

class DrumRules : public PlayRules {
public:
    DrumRules(const Track& track, const std::vector<Beat>& beats) : PlayRules(Part::Drums, track, beats) {}

    void update(double now, const PlayInput& in) override {
        const double dt = last_ < -1e8 ? 0 : std::max(0.0, now - last_);
        const auto& notes = track_.notes;
        decideFills(now);

        while (next_ < notes.size() && notes[next_].time + kDrumLate < now) {
            NoteView& v = view_[next_];
            const uint8_t left = uint8_t(notes[next_].lanes & ~v.hitLanes);
            if (!v.hidden && left) {
                v.missed = true;
                breakStreak(int(next_), left, PlayEvent::Miss);
                phraseNoteResult(int(next_), false);
            }
            ++next_;
        }
        if (in.sp) tryActivate();  // a pad-less player (gamepad) can still use Select

        for (int lane = 0; lane < 5; ++lane) {
            const uint8_t bit = uint8_t(1u << lane);
            if (!(in.hits & bit)) continue;
            if (bit == 0x10 && fillActivation(now)) continue;
            for (size_t i = next_; i < notes.size(); ++i) {
                const Note& n = notes[i];
                if (n.time - kDrumEarly > now) break;
                NoteView& v = view_[i];
                if (v.hidden || !(n.lanes & bit) || (v.hitLanes & bit) || n.time + kDrumLate < now) continue;
                v.hitLanes |= bit;
                scoreHit(int(i), bit, 1);
                if ((v.hitLanes & n.lanes) == n.lanes) phraseNoteResult(int(i), true);
                break;
            }
            // A hit with nothing to hit costs nothing (Rock Band drums).
        }
        updateEnergy(now, dt);
        last_ = now;
    }

private:
    // Fills show when the meter can be used; their notes are free play.
    void decideFills(double now) {
        for (size_t f = 0; f < track_.fills.size(); ++f) {
            if (fillShown_[f] != -1) continue;
            const Span& s = track_.fills[f];
            if (s.start - kFillDecide > now) break;
            const bool show = stats_.energy >= 0.5f && !stats_.active;
            fillShown_[f] = show ? 1 : 0;
            if (!show) continue;
            for (size_t i = 0; i < track_.notes.size(); ++i) {
                const Note& n = track_.notes[i];
                if (n.time < s.start - 1e-4) continue;
                if (n.time > s.end + 1e-4) break;
                if (!view_[i].hitLanes && !view_[i].missed) {
                    view_[i].hidden = true;
                    stats_.total -= popcount(n.lanes);
                }
            }
        }
    }

    // The green crash closing a shown fill turns Overdrive on.
    bool fillActivation(double now) {
        for (size_t f = 0; f < track_.fills.size(); ++f) {
            if (fillShown_[f] != 1) continue;
            const Span& s = track_.fills[f];
            if (now < s.end - kDrumEarly || now > s.end + kDrumLate) continue;
            fillShown_[f] = 0;  // used
            tryActivate();
            addEvent(PlayEvent::Hit, 0x10, -1);
            return true;
        }
        return false;
    }

    size_t next_ = 0;
};

}  // namespace

std::unique_ptr<PlayRules> PlayRules::make(Part part, const Track& track, const std::vector<Beat>& beats) {
    if (part == Part::Drums) return std::make_unique<DrumRules>(track, beats);
    return std::make_unique<GuitarRules>(part, track, beats);
}

}  // namespace gd00
