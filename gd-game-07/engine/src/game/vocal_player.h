// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/chart.h"
#include "game/note_track.h"

class Globals;
struct BandStarPower;

// GHWT's vocals, the judge (rendering-free, L17; wave 12). Fed every frame
// with the singer's detected pitch (a MIDI note with fractions, < 0 no
// voice) and loudness (0..1). The rules are the binary's vocal player
// (vtable 0x82003A50, per frame 0x82164F80) and its score / crowd handlers
// (docs/FINDINGS.md "Vocals"); [C addr] cites the code, [I] marks the port's
// own choices.
//
// Each frame [C 0x82164F80]: the song time minus vocal_pitch_detection_lag
// (the script vocals_get_lag_calibration's input_offset) [C 0x82164390];
// the phrases due are rated [C 0x821641C8]; then, in a freeform section,
// the freeform judge [C 0x821642B8], else on a talkie (pitch 26) any voice
// at or above the mic's noise_gate is a hit [C 0x82162EB0], else on a note
// the sung pitch class within the difficulty's leniency (pitch_class x 100
// + cents, any octave; slides: slide_leniency, aiming at the glide rounded
// to a semitone) is a hit [C 0x82162C10, 0x8216A8F8, 0x8216B378]; the
// song's vocals_pitch_score_shift.cents moves every target [C 0x8216BF90,
// 0x82164F80]. A phrase's share = frames hit / frames inside its notes (the
// port weighs frames by their length: the same at a steady frame rate)
// [C 0x821625D0, 0x82162C10].
//
// A phrase (the time between two <song>_vocals_phrases marks; the marks'
// kind is not read by the judge [C 0x821641C8]) is rated when its closing
// mark passes, or earlier once no note or freeform section is left before
// that mark [C 0x8216C3C8, 0x8216B618]; one with no note frames is not
// rated [C 0x82163960]. The rating [C 0x82163960]: the last
// vocal_phrase_qualities entry whose min is below the share; its round_to
// replaces the share; with vocal_score_inflation the share is inflated (at
// or above the top quality's min: 0.9 + 0.1 x the part above it; else above
// 0: 0.6 + 0.3 x the part between quality 1's min and the top's); points =
// phrase_score x the inflated share; Star Power += sp_boost while the
// health is <= sp_max_health and Star Power is off [C 0x821629E0,
// 0x8213BC80]. The score keeper [C 0x821129F0]: score += points x the
// multiplier (1 + phrases in a row rated quality 3 or better, up to 4; x2
// in Star Power) [C 0x82111F60, 0x82112088]; a quality below 3 ends the run
// (after its points). The meter [C 0x8211EB70, 0x8211DCD8, 0x8211E2F0]:
// health += the quality's health x health_change_good.Vocals (Star Power:
// _star; a loss: health_change_bad.Vocals, Star Power: _star_bad) x
// health_change_red_multi at or below health_poor_medium, x _green_multi at
// or above health_medium_good.
//
// Freeform sections (<song>_vocals_freeform [time, length, scale], scale a
// pitch-class mask, bit pc + 1 [C 0x8216ACF8]): scale 0 (noise) counts the
// frames at or above the noise gate; at the end the ratio r gives health +=
// ff_health_boost[int(clamp((r - 0.25) x 4/3, 0, 1) x 3)] and, at r >=
// vocal_sp_threshold_noise, Star Power += vocal_sp_boost_noise [C 0x82162180,
// 0x821634A0]. A scale (melodic): each frame at or above the mic's
// star_power_hertz on a scale note (within 50 cents) earns int(ff_sustain_pts
// x the frame's seconds x the song's freeform normalisation) and adds the
// frame to that pitch class; a class held vocal_min_pitch_duration ms in all
// raises the section's multiplier by 1; changing the sung pitch class one,
// two or half a beat (+/- ff_beat_slop of a beat) after the last change earns
// ff_beat_pts [C 0x82163070]; at the end points = multiplier x base go to the
// score keeper (x the score multiplier, the run untouched) [C 0x821634A0,
// 0x821128C0] and, at >= vocal_sp_threshold_melodic, Star Power +=
// vocal_sp_boost_melodic (also during Star Power) [C 0x821634A0]. The
// normalisation: 1, or the song's phrase points / (the noteless phrases'
// freeform scale notes x length x 0.001 x ff_sustain_pts) when that is
// smaller [C 0x82164AD8].
//
// Star Power (the guitar's): 0..100, deployed at >= 50 by Select or by a
// tap on the mic (star_power_frames frames in a row at or above
// star_power_peak and at or below star_power_hertz, with the player option
// vocals_sp_clap, on by default) [C 0x82164060, 0x82162B10, 0x82163EE8];
// drains star_power_drain_rate per measure [C script
// star_power_activate_and_drain].
class VocalPlayer {
public:
    struct Quality {
        float min = 0;
        uint32_t text = 0;  // a string key (the HUD's word)
        std::array<uint8_t, 4> rgba{255, 255, 255, 255};
        float health = 0, spBoost = 0, spMaxHealth = 2;
        bool hasRoundTo = false;
        float roundTo = 0;
    };
    // The notes between two phrase marks (only spans holding notes).
    struct Phrase {
        int32_t start = 0, end = 0;
        size_t firstNote = 0, notes = 0;
        float totalMs = 0;
    };
    struct Freeform {
        int32_t time = 0, length = 0;
        uint32_t scale = 0;  // bit pc + 1 per pitch class of the scale; 0 a noise section
    };
    struct Event {
        enum class Kind { PhraseRated, StarPowerOn, StarPowerOff, FreeformRated };
        Kind kind;
        int phrase = -1;     // PhraseRated: the phrase; FreeformRated: the section
        int quality = 0;     // index into qualities()
        float share = 0;     // PhraseRated: the share sung; FreeformRated (noise): the loud ratio
        int64_t points = 0;  // the points added to the score (x the multiplier)
    };

    // `difficulty` 0 easy .. 3 expert; false when the vocal tables are missing.
    bool load(const Chart& chart, const Globals& g, int difficulty);
    // The singer at song time t (ms; every frame, in time order).
    void sing(double t, float midiPitch, float loudness);
    // Select / a tap: Star Power (from the half-full meter).
    void deploy(double t);
    // A mid-song start (practice, GDxx_START_AT): the phrases whose mark is
    // before `ms` are passed over, not rated (as the guitar's notes, Player::startAt).
    void startAt(double ms) {
        while (nextMark_ < marks_.size() && double(marks_[nextMark_]) < ms) ++nextMark_;
    }
    std::vector<Event> takeEvents() { return std::move(events_); }

    // -- for the highway and HUD
    const std::vector<VocalChartNote>& notes() const { return notes_; }
    const std::vector<Phrase>& phrases() const { return phrases_; }
    const std::vector<Quality>& qualities() const { return qualities_; }
    const std::vector<Freeform>& freeform() const { return freeform_; }
    int low() const { return low_; }
    int high() const { return high_; }
    float targetPitch(double t) const;   // the pitch due at t (slides glide), -1 none
    bool talkieAt(double t) const;
    int phraseAt(double t) const;        // -1 between phrases
    int freeformAt(double t) const;      // the freeform section at t, -1 none
    float noteSung(size_t note) const { return note < sungMs_.size() ? sungMs_[note] : 0; }
    float lastPitch() const { return lastPitch_; }
    bool onPitch() const { return onPitch_; }
    int64_t score() const { return score_; }
    int multiplier() const;
    float health() const { return health_; }        // 0 .. 2, as the guitar's rock meter
    // GHWT's band (wave 12, game/match.h "the band meter"): a hit's gain x
    // health_band_multiplier[the multiplier without Star Power - 1] [C
    // 0x8211e08c]; `belowZero` (World Tour): the meter has no floor (a dead
    // singer keeps singing) [C 0x8211e674]; Metallica stops at 0 but its band
    // meter takes each change before the clamp (takeHealthChanges) [C 0x82124900].
    // [I: the singer's run for the multiplier is its phrase run.]
    void setBand(const std::array<float, 4>& bandMultiplier, bool belowZero) {
        band_ = true, bandMult_ = bandMultiplier, belowZero_ = belowZero;
    }
    // A band mate's Star Power lift (Match::bandBoosted) [C script star_power_boost_other_band_members].
    void setHealth(float h) { health_ = std::min(2.0f, belowZero_ ? h : std::max(0.0f, h)); }
    struct HealthChange {
        float delta = 0, before = 0;
    };
    std::vector<HealthChange> takeHealthChanges() { return std::move(changes_); }
    // Band scoring: the band's Star Power pool (game/player.h BandStarPower):
    // the singer's gains go there / 3, a deploy takes 100 / 6 and lasts the
    // measure x 50 / star_power_drain_rate [C 0x821629E0 -> 0x8213BC80,
    // 0x82181D60, script star_power_activate_and_drain].
    void setBandStarPower(BandStarPower* p) { bandSp_ = p; }
    float starPower() const;  // 0 .. 100 (the band's display amount with a pool)
    bool starPowerReady() const;  // a deploy would start now
    bool starPowerActive() const { return spActive_; }
    int phrasesRated() const { return rated_; }
    int lastQuality() const { return lastQuality_; }
    double lastRatedAt() const { return lastRatedAt_; }
    bool failed() const { return health_ <= 0; }
    float lagMs() const { return lagMs_; }  // vocal_pitch_detection_lag (the bots sing this early)
    // The freeform section being sung: its base points and multiplier (the
    // HUD's vocals_freeform_melodic_message) [C 0x82163070].
    float freeformBase() const { return ffBase_; }
    float freeformMultiplier() const { return ffMult_; }

private:
    void endPhrase(double now);    // 0x82163960
    void endFreeform(double now);  // 0x821634A0
    void freeformFrame(int idx, double t, double dtMs, float pitch, bool voice, float loud, float hz);
    void resetFreeform();          // 0x821621E0
    bool quietUntil(int32_t a, int32_t b) const;  // 0x8216C3C8
    void addStarPower(float amount, bool duringStarPower);
    void healthChange(float qualityHealth, float given);
    float judgeTarget(size_t note, double t) const;  // the note's pitch; a slide's rounded glide [C 0x8216B378]

    std::vector<VocalChartNote> notes_;
    std::vector<int32_t> marks_;   // <song>_vocals_phrases times
    std::vector<int> markPhrase_;  // the phrase each mark closes, -1 none
    std::vector<Phrase> phrases_;
    std::vector<Quality> qualities_;
    std::vector<Freeform> freeform_;
    std::vector<float> sungMs_;
    NoteTrack beats_;  // the chart's fretbars / time signatures (beats, measures)
    int low_ = 48, high_ = 72;
    // vocal_difficulty.<diff> [C 0x8216AE88]
    float lenCents_ = 100, slideCents_ = 200;  // leniency / slide_leniency: pitch_class x 100 + cents
    float phraseScore_ = 500;
    float ffSustainPts_ = 500, ffBeatPts_ = 15, ffBeatSlop_ = 0.2f;
    std::array<float, 4> ffHealthBoost_{0.1f, 0.15f, 0.2f, 0.25f};
    float shiftCents_ = 0;  // the song's vocals_pitch_score_shift.cents [C 0x8216BF90]
    float lagMs_ = 32;
    bool inflation_ = true;
    float minPitchMs_ = 550, spThreshMelodic_ = 50, spBoostMelodic_ = 10, spThreshNoise_ = 0.1f, spBoostNoise_ = 10;
    float ffNorm_ = 1;  // 0xC934
    // health_change_* .Vocals [difficulty], the multipliers, the thresholds
    float healthGood_ = 0.0625f, healthBad_ = -0.0625f, healthStar_ = 0.125f, healthStarBad_ = -0.0625f;
    float redMulti_ = 1.35f, greenMulti_ = 0.85f, poorMedium_ = 0.6666f, mediumGood_ = 1.3333f;
    float drainRate_ = 12.5f;
    // vocal_mic_type_props.mic
    float noiseGate_ = 0.01f, spPeak_ = 0.4f;
    int spHertz_ = 100, spFrames_ = 2;
    bool clap_ = true;  // vocals_sp_clap (player option, default 1)
    // state
    size_t nextMark_ = 0, nextNote_ = 0;
    double frames_ = 0, hitFrames_ = 0;  // 0xC928 / 0xC924 (frame ms)
    double lastT_ = -1e18;
    float lastPitch_ = -1;
    bool onPitch_ = false;
    int64_t score_ = 0;
    int streak_ = 0, rated_ = 0, lastQuality_ = -1, loudFrames_ = 0;
    double lastRatedAt_ = -1e18;
    float health_ = 1.0f, starPower_ = 0;
    BandStarPower* bandSp_ = nullptr;
    double bandSpLeftMs_ = 0, bandSpTotalMs_ = 0;
    bool band_ = false, belowZero_ = false;
    std::array<float, 4> bandMult_{1, 1, 1, 1};
    std::vector<HealthChange> changes_;
    bool spActive_ = false;
    // freeform (0xC92C ..)
    int ffCur_ = -1;
    float ffBase_ = 0, ffMult_ = 1;
    std::array<int32_t, 12> ffHeld_{};
    int ffLastClass_ = -1;
    int32_t ffLastChange_ = 0;
    double ffFrames_ = 0, ffLoud_ = 0;
    std::vector<Event> events_;
};
