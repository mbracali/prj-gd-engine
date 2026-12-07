// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/chart.h"

class Globals;

// GHWT's vocals, the judge (rendering-free, L17; wave 12). Fed every frame
// with the singer's detected pitch (a MIDI note with fractions, < 0 no
// voice) and loudness (0..1); rates each phrase when it ends.
//
// From the scripts' data [C data vocals tuning, scripts\guitar\*.qb]:
//   vocal_difficulty.<diff>: leniency {pitch_class, cents} (how far off a
//     sung pitch may be), slide_leniency (the same on slides), hit_credit,
//     phrase_score;
//   vocal_phrase_qualities: the rating by the share of the phrase sung
//     (min 0 / 0.2 / 0.4 / 0.6 / 0.8), each with its health change and
//     Star Power boost (sp_boost);
//   vocal_pitch_detection_lag (ms): the detector's delay, taken off;
//   vocal_mic_type_props.mic: noise_gate (the quietest voice),
//     star_power_peak / _hertz / _frames: a shout deploys Star Power.
// From the chart: <song>_song_vocals (notes; pitch 2 a slide between its
// neighbours, 26 a talkie), <song>_vocals_phrases (phrase starts, kind 0 a
// break), <song>_vocals_freeform (not scored here).
// How GHWT weighs the parts of a phrase and turns the rating into points is
// [I]: a phrase's health = the quality's health x health_change_good
// (bad: x |health_change_bad|) of the Vocals row [C data; I: the product];
// a phrase's share = time sung in tune / its notes' time (pitch-class
// matching, any octave; a talkie counts any voice above the gate; a note
// sung slightly off earns hit_credit), points = phrase_score x share x the
// multiplier (phrases in a row rated 0.6+, up to x4) x 2 in Star Power
// (docs/FINDINGS.md "Vocals").
class VocalPlayer {
public:
    struct Quality {
        float min = 0;
        uint32_t text = 0;  // a string key (the HUD's word)
        std::array<uint8_t, 4> rgba{255, 255, 255, 255};
        float health = 0, spBoost = 0;
    };
    struct Phrase {
        int32_t start = 0, end = 0;
        size_t firstNote = 0, notes = 0;
        float totalMs = 0;
    };
    struct Event {
        enum class Kind { PhraseRated, StarPowerOn, StarPowerOff };
        Kind kind;
        int phrase = -1;
        int quality = 0;       // index into qualities()
        float share = 0;
    };

    // `difficulty` 0 easy .. 3 expert; false when the vocal tables are missing.
    bool load(const Chart& chart, const Globals& g, int difficulty);
    // The singer at song time t (ms; every frame, in time order).
    void sing(double t, float midiPitch, float loudness);
    // Select / a shout: Star Power (from the half-full meter).
    void deploy(double t);
    // A mid-song start (practice, GDxx_START_AT): the phrases that began
    // before `ms` are passed over, not rated (as the guitar's notes, Player::startAt).
    void startAt(double ms) {
        while (nextPhrase_ < phrases_.size() && double(phrases_[nextPhrase_].start) < ms) ++nextPhrase_;
    }
    std::vector<Event> takeEvents() { return std::move(events_); }

    // -- for the highway and HUD
    const std::vector<VocalChartNote>& notes() const { return notes_; }
    const std::vector<Phrase>& phrases() const { return phrases_; }
    const std::vector<Quality>& qualities() const { return qualities_; }
    int low() const { return low_; }
    int high() const { return high_; }
    float targetPitch(double t) const;   // the pitch due at t (slides interpolated), -1 none
    bool talkieAt(double t) const;
    int phraseAt(double t) const;        // -1 between phrases
    float noteSung(size_t note) const { return note < sungMs_.size() ? sungMs_[note] : 0; }
    float lastPitch() const { return lastPitch_; }
    bool onPitch() const { return onPitch_; }
    int64_t score() const { return score_; }
    int multiplier() const;
    float health() const { return health_; }        // 0 .. 2, as the guitar's rock meter
    float starPower() const { return starPower_; }  // 0 .. 100
    bool starPowerActive() const { return spActive_; }
    int phrasesRated() const { return rated_; }
    int lastQuality() const { return lastQuality_; }
    double lastRatedAt() const { return lastRatedAt_; }
    bool failed() const { return health_ <= 0; }
    float lagMs() const { return lagMs_; }  // vocal_pitch_detection_lag (the bots sing this early)

private:
    void rate(size_t phrase, double t);
    float centsTolerance(bool slide) const;

    std::vector<VocalChartNote> notes_;
    std::vector<Phrase> phrases_;
    std::vector<Quality> qualities_;
    std::vector<float> sungMs_;
    int low_ = 48, high_ = 72;
    // vocal_difficulty.<diff>
    int pitchClass_ = 1, slidePitchClass_ = 2;
    float cents_ = 0, slideCents_ = 0, hitCredit_ = 0.5f, phraseScore_ = 500;
    float lagMs_ = 32;
    float healthGood_ = 0.0625f, healthBad_ = 0.0625f;  // health_change_good / _bad .Vocals [difficulty]
    float noiseGate_ = 0.01f, spPeak_ = 0.4f, spIncrease_ = 25;
    int spFrames_ = 2;
    // state
    size_t nextPhrase_ = 0;
    double lastT_ = -1e18;
    float lastPitch_ = -1;
    bool onPitch_ = false;
    int64_t score_ = 0;
    int streak_ = 0, rated_ = 0, lastQuality_ = -1, loudFrames_ = 0;
    double lastRatedAt_ = -1e18;
    float health_ = 1.0f, starPower_ = 0;
    bool spActive_ = false;
    double spLastT_ = -1;
    std::vector<Event> events_;
};
