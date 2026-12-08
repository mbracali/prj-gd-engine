// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/vocal_player.h"

#include "game/player.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "data/qbkey.h"
#include "script/globals.h"

namespace {

const qb::Struct* structOf(const qb::Value* v) { return v && v->type == qb::Type::Struct && v->st ? v->st.get() : nullptr; }
const qb::Value* field(const qb::Struct* s, const char* name) { return s ? s->find(qbkey::key(name)) : nullptr; }
bool isNum(const qb::Value* v) { return v && (v->type == qb::Type::Float || v->type == qb::Type::Int); }
float numOf(const qb::Struct* s, const char* name, float fallback) {
    const qb::Value* v = field(s, name);
    return isNum(v) ? v->number() : fallback;
}
float global(const Globals& g, const char* name, float fallback) {
    const qb::Value* v = g.find(qbkey::key(name));
    return isNum(v) ? v->number() : fallback;
}
// { pitch_class = n cents = c } as cents (pitch_class x 100 + cents, < 0 + 1200) [C 0x8216A6A8, 0x8216A8F8].
float lenientCents(const qb::Struct* s, float fallback) {
    if (!s) return fallback;
    float c = numOf(s, "pitch_class", 0) * 100.0f + numOf(s, "cents", 0);
    return c < 0 ? c + 1200.0f : c;
}
// The distance (cents, 0..600) between two pitches, any octave [C 0x8216A7B8].
float classCents(float a, float b) {
    float d = std::fmod(std::fabs(a - b) * 100.0f, 1200.0f);
    return std::min(d, 1200.0f - d);
}

}  // namespace

bool VocalPlayer::load(const Chart& chart, const Globals& g, int difficulty) {
    notes_ = chart.vocals;
    if (notes_.empty()) return false;
    if (chart.vocalHigh > chart.vocalLow) low_ = chart.vocalLow, high_ = chart.vocalHigh;
    const int d = std::clamp(difficulty, 0, 3);
    // vocal_difficulty.<diff> [C 0x8216AE88, 0x8216BE10].
    static const char* const kDiff[4] = {"easy", "medium", "hard", "expert"};
    if (const qb::Struct* dd = structOf(field(structOf(g.find(qbkey::key("vocal_difficulty"))), kDiff[d]))) {
        lenCents_ = lenientCents(structOf(field(dd, "leniency")), lenCents_);
        slideCents_ = lenientCents(structOf(field(dd, "slide_leniency")), slideCents_);
        phraseScore_ = float(int(numOf(dd, "phrase_score", phraseScore_)));
        ffSustainPts_ = float(int(numOf(dd, "ff_sustain_pts", ffSustainPts_)));
        ffBeatPts_ = float(int(numOf(dd, "ff_beat_pts", ffBeatPts_)));
        ffBeatSlop_ = numOf(dd, "ff_beat_slop", ffBeatSlop_);
        if (const qb::Value* b = field(dd, "ff_health_boost"); b && b->type == qb::Type::Array && b->arr)
            for (size_t i = 0; i < ffHealthBoost_.size() && i < b->arr->values.size(); ++i) ffHealthBoost_[i] = b->arr->values[i].number();
    }
    // The song's vocals_pitch_score_shift (songlist props) [C 0x8216BF90].
    for (const char* props : {"permanent_songlist_props", "gh_songlist_props"})
        if (const qb::Struct* song = structOf(field(structOf(g.find(qbkey::key(props))), chart.song.c_str()))) {
            shiftCents_ = numOf(structOf(field(song, "vocals_pitch_score_shift")), "cents", 0);
            break;
        }
    // The detector's lag: vocals_get_lag_calibration's input_offset = time_input_offset +
    // vocal_pitch_detection_lag [C 0x82164390, script vocals_get_lag_calibration].
    lagMs_ = global(g, "time_input_offset", 0) + global(g, "vocal_pitch_detection_lag", lagMs_);
    inflation_ = int(global(g, "vocal_score_inflation", 1)) != 0;
    minPitchMs_ = global(g, "vocal_min_pitch_duration", minPitchMs_);
    spThreshMelodic_ = global(g, "vocal_sp_threshold_melodic", spThreshMelodic_);
    spBoostMelodic_ = global(g, "vocal_sp_boost_melodic", spBoostMelodic_);
    spThreshNoise_ = global(g, "vocal_sp_threshold_noise", spThreshNoise_);
    spBoostNoise_ = global(g, "vocal_sp_boost_noise", spBoostNoise_);
    drainRate_ = global(g, "star_power_drain_rate", drainRate_);
    // health_change_* = {... Vocals = [5]} by difficulty beginner .. expert [C 0x8211DCD8, 0x8211E2F0].
    auto vocalsRow = [&](const char* name, float& out) {
        const qb::Value* v = field(structOf(g.find(qbkey::key(name))), "Vocals");
        if (v && v->type == qb::Type::Array && v->arr && v->arr->values.size() >= 5) out = v->arr->values[size_t(d + 1)].number();
    };
    vocalsRow("health_change_good", healthGood_);
    vocalsRow("health_change_bad", healthBad_);
    vocalsRow("health_change_star", healthStar_);
    vocalsRow("health_change_star_bad", healthStarBad_);
    vocalsRow("health_change_red_multi", redMulti_);
    vocalsRow("health_change_green_multi", greenMulti_);
    poorMedium_ = global(g, "health_poor_medium", poorMedium_);
    mediumGood_ = global(g, "health_medium_good", mediumGood_);
    // vocal_mic_type_props.mic [C 0x821638E8, 0x82162488].
    if (const qb::Struct* mic = structOf(field(structOf(g.find(qbkey::key("vocal_mic_type_props"))), "mic"))) {
        noiseGate_ = numOf(mic, "noise_gate", noiseGate_);
        spPeak_ = numOf(mic, "star_power_peak", spPeak_);
        spHertz_ = int(numOf(mic, "star_power_hertz", float(spHertz_)));
        spFrames_ = int(numOf(mic, "star_power_frames", float(spFrames_)));
    }
    // vocal_phrase_qualities, ascending by min [C 0x82163960].
    if (const qb::Value* q = g.find(qbkey::key("vocal_phrase_qualities")); q && q->type == qb::Type::Array && q->arr)
        for (const qb::Value& e : q->arr->values) {
            const qb::Struct* s = structOf(&e);
            if (!s) continue;
            Quality k;
            k.min = numOf(s, "min", 0), k.health = numOf(s, "health", 0), k.spBoost = numOf(s, "sp_boost", 0);
            k.spMaxHealth = numOf(s, "sp_max_health", 0);
            if (const qb::Value* r = field(s, "round_to"); isNum(r)) k.hasRoundTo = true, k.roundTo = r->number();
            if (const qb::Value* t = field(s, "text")) k.text = t->key ? t->key : uint32_t(t->i);
            if (const qb::Value* c = field(s, "rgba"); c && c->type == qb::Type::Array && c->arr && c->arr->values.size() == 4)
                for (size_t i = 0; i < 4; ++i) k.rgba[i] = uint8_t(std::clamp(int(c->arr->values[i].number()), 0, 255));
            qualities_.push_back(k);
        }
    if (qualities_.empty()) return false;
    // Beats and measures (the freeform beat bonus, the Star Power drain).
    beats_.fretbars = chart.fretbars, beats_.timesig = chart.timesig;
    if (chart.fretbars.size() >= 2) beats_.firstBeatMs = chart.fretbars[1] - chart.fretbars[0];
    for (const ChartPhrase& f : chart.vocalFreeform) freeform_.push_back({f.time, f.length, uint32_t(f.notes)});
    // The phrases: the spans between two marks holding notes [C 0x821641C8, 0x8216B768].
    for (const VocalPhraseMark& m : chart.vocalPhrases) marks_.push_back(m.time);
    markPhrase_.assign(marks_.size(), -1);
    for (size_t i = 1; i < marks_.size(); ++i) {
        Phrase p;
        p.start = marks_[i - 1], p.end = marks_[i];
        p.firstNote = size_t(std::lower_bound(notes_.begin(), notes_.end(), p.start,
                                              [](const VocalChartNote& n, int32_t t) { return n.time < t; }) - notes_.begin());
        for (size_t k = p.firstNote; k < notes_.size() && notes_[k].time < p.end; ++k) ++p.notes, p.totalMs += float(notes_[k].length);
        if (p.notes) markPhrase_[i] = int(phrases_.size()), phrases_.push_back(p);
    }
    // The freeform normalisation [C 0x82164AD8]: the phrases with notes give
    // phrase_score each; a noteless phrase's freeform section (the first
    // starting inside it, with a scale) its scale notes x its length.
    float total = 0, ffSum = 0;
    for (size_t i = 0; i < marks_.size(); ++i) {
        const int32_t a = marks_[i], b = i + 1 < marks_.size() ? marks_[i + 1] : notes_.back().time + notes_.back().length;
        bool hasNotes = false;
        for (const VocalChartNote& n : notes_) {
            const int32_t e = n.time + n.length;
            if (n.time > b) break;
            if ((n.time >= a && n.time < b) || (e > a && e < b) || (a > n.time && a < e) || (b > n.time && b < e)) {
                hasNotes = true;
                break;
            }
        }
        if (hasNotes) {
            total += phraseScore_;
            continue;
        }
        for (const Freeform& f : freeform_)
            if (f.time >= a && f.time < b) {
                if (f.scale) ffSum += float(std::popcount(f.scale & 0x1ffeu)) * float(f.length);
                break;
            }
    }
    if (ffSum > 0 && total < ffSum * 0.001f * ffSustainPts_) ffNorm_ = total / (ffSum * 0.001f * ffSustainPts_);
    sungMs_.assign(notes_.size(), 0);
    resetFreeform();
    return !phrases_.empty();
}

float VocalPlayer::targetPitch(double t) const {
    auto it = std::upper_bound(notes_.begin(), notes_.end(), t, [](double v, const VocalChartNote& n) { return v < double(n.time); });
    if (it == notes_.begin()) return -1;
    const size_t i = size_t(it - notes_.begin()) - 1;
    const VocalChartNote& n = notes_[i];
    if (t >= double(n.time + n.length) || n.pitch == VocalChartNote::kTalkie) return -1;
    if (n.pitch == VocalChartNote::kSlide) {
        // A slide glides from the note before it to the note after it [C 0x8216B378].
        if (i == 0 || i + 1 >= notes_.size()) return -1;
        const float a = float(notes_[i - 1].pitch), b = float(notes_[i + 1].pitch);
        return n.length > 0 ? a + (b - a) * float((t - n.time) / n.length) : a;
    }
    return float(n.pitch);
}

float VocalPlayer::judgeTarget(size_t i, double t) const {
    const VocalChartNote& n = notes_[i];
    if (n.pitch != VocalChartNote::kSlide) return float(n.pitch);
    if (i == 0 || i + 1 >= notes_.size()) return -1;
    // The glide rounded to a semitone: floor(a + (t - start) / length x (b - a) + 0.5) [C 0x8216B378].
    const float a = float(notes_[i - 1].pitch), b = float(notes_[i + 1].pitch);
    const float f = n.length > 0 ? float((std::floor(t) - double(n.time)) / double(n.length)) * (b - a) + a : a;
    return std::floor(f + 0.5f);
}

bool VocalPlayer::talkieAt(double t) const {
    for (const VocalChartNote& n : notes_)
        if (n.pitch == VocalChartNote::kTalkie && t >= n.time && t < n.time + n.length) return true;
    return false;
}

int VocalPlayer::phraseAt(double t) const {
    for (size_t p = 0; p < phrases_.size(); ++p)
        if (t >= phrases_[p].start && t < phrases_[p].end) return int(p);
    return -1;
}

int VocalPlayer::freeformAt(double t) const {
    // The first section not over yet, if t is inside it [C 0x8216C598, 0x8216BC80].
    for (size_t i = 0; i < freeform_.size(); ++i)
        if (t <= double(freeform_[i].time + freeform_[i].length))
            return t >= freeform_[i].time && t < double(freeform_[i].time + freeform_[i].length) ? int(i) : -1;
    return -1;
}

int VocalPlayer::multiplier() const { return std::min(4, 1 + streak_) * (spActive_ ? 2 : 1); }

bool VocalPlayer::quietUntil(int32_t a, int32_t b) const {
    // No note [C 0x8216B618] and no freeform section [C 0x8216C3C8] in [a, b).
    for (size_t k = nextNote_ > 0 ? nextNote_ - 1 : 0; k < notes_.size(); ++k) {
        const int32_t s = notes_[k].time, e = s + notes_[k].length;
        if (b < s) break;
        if ((s >= a && s < b) || (e > a && e < b) || (a > s && a < e) || (b > s && b < e)) return false;
    }
    for (const Freeform& f : freeform_) {
        const int32_t s = f.time, e = f.time + f.length;
        if ((s >= a && s < b) || (e > a && e < b) || (a > s && a < e) || (b >= s && b < e)) return false;
    }
    return true;
}

void VocalPlayer::sing(double now, float pitch, float loud) {
    const double t = std::floor(now - lagMs_);  // the song time the detector heard [C 0x82164F80]
    const double dt = lastT_ > -1e17 ? std::clamp(now - lastT_, 0.0, 100.0) : 0.0;
    lastT_ = now;
    const bool voice = loud >= noiseGate_ && pitch >= 0;
    const float hz = voice ? 440.0f * std::exp2((pitch - 69.0f) / 12.0f) : 0.0f;
    lastPitch_ = voice ? pitch : -1;
    onPitch_ = false;
    // The phrases due [C 0x821641C8].
    while (nextMark_ < marks_.size() && double(marks_[nextMark_]) <= t) endPhrase(now), ++nextMark_;
    if (nextMark_ < marks_.size() && quietUntil(int32_t(t), marks_[nextMark_])) endPhrase(now);
    // The note due: the first not over yet [C 0x82164F80].
    while (nextNote_ < notes_.size() && double(notes_[nextNote_].time + notes_[nextNote_].length) <= t) ++nextNote_;
    if (const int ff = freeformAt(t); ff >= 0) {
        freeformFrame(ff, t, dt, pitch, voice, loud, hz);
    } else if (nextNote_ < notes_.size() && double(notes_[nextNote_].time) <= t && dt > 0) {
        const size_t i = nextNote_;
        const VocalChartNote& n = notes_[i];
        bool hit;
        if (n.pitch == VocalChartNote::kTalkie) {
            hit = loud >= noiseGate_;  // a talkie: any voice [C 0x82162EB0]
        } else {
            const float target = judgeTarget(i, t);
            hit = voice && target >= 0 &&
                  classCents(pitch, target + shiftCents_ / 100.0f) <= (n.pitch == VocalChartNote::kSlide ? slideCents_ : lenCents_);
        }
        frames_ += dt;
        if (hit) hitFrames_ += dt, sungMs_[i] += float(dt), onPitch_ = true;
    }
    // A tap on the mic: star_power_frames frames at or above star_power_peak,
    // at or below star_power_hertz, with vocals_sp_clap [C 0x82164060].
    loudFrames_ = loud >= spPeak_ && int(hz) <= spHertz_ ? loudFrames_ + 1 : 0;
    if (clap_ && loudFrames_ >= spFrames_) deploy(now);
    // The drain: star_power_drain_rate per measure [C script star_power_activate_and_drain].
    if (spActive_ && bandSp_) {
        // The band's deploy: power_time counts down, the display drains 100 / 6 over it.
        bandSpLeftMs_ -= dt;
        bandSp_->display = std::max(0.0f, bandSp_->display - float(dt / std::max(1.0, bandSpTotalMs_) * BandStarPower::kUsage));
        if (bandSpLeftMs_ <= 0) spActive_ = false, events_.push_back({Event::Kind::StarPowerOff});
    } else if (spActive_) {
        const double measure = std::max(1.0f, beats_.measureAt(float(t)));
        starPower_ = float(std::max(0.0, double(starPower_) - double(drainRate_) * dt / measure));
        if (starPower_ <= 0) starPower_ = 0, spActive_ = false, events_.push_back({Event::Kind::StarPowerOff});
    }
}

float VocalPlayer::starPower() const { return bandSp_ ? bandSp_->display : starPower_; }

bool VocalPlayer::starPowerReady() const { return !spActive_ && (bandSp_ ? bandSp_->ready() : starPower_ >= 50); }

void VocalPlayer::deploy(double t) {
    if (bandSp_) {  // band scoring: the pool pays 100 / 6 [C 0x82181D60, script star_power_activate_and_drain]
        if (spActive_ || !bandSp_->ready()) return;
        bandSp_->amount -= BandStarPower::kUsage;
        bandSpTotalMs_ = bandSpLeftMs_ = double(std::max(1.0f, beats_.measureAt(float(t)))) * 50.0 / std::max(1e-3, double(drainRate_));
        spActive_ = true;
        events_.push_back({Event::Kind::StarPowerOn});
        return;
    }
    if (spActive_ || starPower_ < 50) return;  // [C 0x82162B10]
    spActive_ = true;
    events_.push_back({Event::Kind::StarPowerOn});
}

void VocalPlayer::addStarPower(float amount, bool duringStarPower) {
    // [C 0x821629E0, 0x8213BC80]: none while Star Power is on (freeform excepted), up to 100.
    if (amount <= 0 || (spActive_ && !duringStarPower)) return;
    if (bandSp_) {  // band scoring: the band's pool, / 3 [C 0x8213BC80]
        bandSp_->add(amount);
        return;
    }
    starPower_ = std::min(100.0f, starPower_ + amount);
}

void VocalPlayer::healthChange(float h, float given) {
    // [C 0x8211DCD8 / 0x8211E2F0]: the Vocals row x red / green multi x the quality's
    // health; a freeform boost (`given`) as it is (Star Power: the star row).
    const float factor = health_ <= poorMedium_ ? redMulti_ : health_ >= mediumGood_ ? greenMulti_ : 1.0f;
    float delta;
    if (h >= 0) {
        const float f = factor * h;
        delta = spActive_ ? healthStar_ * f : given > 0 ? given : healthGood_ * f;
        if (band_) delta *= bandMult_[size_t(std::clamp(std::min(4, 1 + streak_) - 1, 0, 3))];  // the band (setBand)
    } else {
        delta = (spActive_ ? healthStarBad_ : healthBad_) * factor * -h;
    }
    if (band_) changes_.push_back({delta, health_});
    health_ = std::min(2.0f, belowZero_ ? health_ + delta : std::max(0.0f, health_ + delta));
}

void VocalPlayer::endPhrase(double now) {
    const int pi = nextMark_ < markPhrase_.size() ? markPhrase_[nextMark_] : -1;
    if (frames_ > 0) {
        const float share = float(hitFrames_ / frames_);
        // The last quality whose min is below the share [C 0x82163960].
        size_t k = 0;
        while (k < qualities_.size() && !(share <= qualities_[k].min)) ++k;
        const int q = k == 0 ? 0 : int(k) - 1;
        const Quality& Q = qualities_[size_t(q)];
        float v = Q.hasRoundTo ? Q.roundTo : share;
        if (inflation_) {
            const float top = qualities_.back().min;
            auto clamp01 = [](float x) { return std::clamp(x, 0.0f, 1.0f); };
            if (v >= top) v = top == 1.0f ? 0.9f : 0.9f + 0.1f * clamp01((v - top) / (1.0f - top));
            else if (v > 0) {
                const float m1 = qualities_.size() > 1 ? qualities_[1].min : 0.0f;
                v = top == m1 ? 0.6f : 0.6f + 0.3f * clamp01((v - m1) / (top - m1));
            }
        }
        if (health_ <= Q.spMaxHealth) addStarPower(Q.spBoost, false);
        const int points = int(phraseScore_ * v);
        // The score keeper: points x the multiplier, then the run [C 0x821129F0].
        const int64_t added = int64_t(multiplier()) * points;
        score_ += added;
        streak_ = q < 3 ? 0 : streak_ + 1;
        healthChange(float(int(Q.health)), 0);
        ++rated_;
        lastQuality_ = q, lastRatedAt_ = now;
        events_.push_back({Event::Kind::PhraseRated, pi, q, share, added});
    }
    frames_ = hitFrames_ = 0;
    endFreeform(now);
}

void VocalPlayer::resetFreeform() {
    ffBase_ = 0, ffMult_ = 1, ffHeld_.fill(0);
    ffLastClass_ = -1, ffLastChange_ = 0, ffCur_ = -1;
    ffFrames_ = ffLoud_ = 0;
}

void VocalPlayer::endFreeform(double now) {
    (void)now;
    if (ffCur_ >= 0 && size_t(ffCur_) < freeform_.size()) {
        const Freeform& f = freeform_[size_t(ffCur_)];
        if (f.scale == 0) {
            // Noise [C 0x821634A0]: the loud ratio.
            if (ffFrames_ > 0) {
                const float r = float(ffLoud_ / ffFrames_);
                if (r > 0) {
                    if (r >= spThreshNoise_) addStarPower(spBoostNoise_, true);
                    const float x = std::clamp((r - 0.25f) * 1.3333334f, 0.0f, 1.0f);
                    healthChange(1.0f, float(int(ffHealthBoost_[size_t(std::min(3, int(x * 3.0f)))] * 100.0f)) * 0.01f);
                    events_.push_back({Event::Kind::FreeformRated, ffCur_, 0, r, 0});
                }
            }
        } else {
            const float pts = ffMult_ * ffBase_;
            if (pts > 0) {
                if (pts >= spThreshMelodic_) addStarPower(spBoostMelodic_, true);
                const int64_t added = int64_t(multiplier()) * int64_t(int(pts));  // [C 0x821128C0]
                score_ += added;
                events_.push_back({Event::Kind::FreeformRated, ffCur_, 0, 0, added});
            }
        }
    }
    resetFreeform();
}

void VocalPlayer::freeformFrame(int idx, double t, double dtMs, float pitch, bool voice, float loud, float hz) {
    // [C 0x821642B8] a new section ends the last one.
    if (ffCur_ != -1 && ffCur_ != idx) endFreeform(lastT_);
    ffCur_ = idx;
    const Freeform& f = freeform_[size_t(idx)];
    if (f.scale == 0) {
        // Noise: the frames at or above the noise gate [C 0x82162180].
        ffFrames_ += dtMs;
        if (loud >= noiseGate_) ffLoud_ += dtMs;
        return;
    }
    // Melodic [C 0x82163070]. The pitch must be at or above star_power_hertz
    // with a clear pitch (the detector's clarity >= 0.1; the port: any
    // pitched voice above the gate [I]).
    const double sec = dtMs / 1000.0;
    bool hit = false;
    if (voice && int(hz) >= spHertz_)
        for (int pc = 0; pc < 12 && !hit; ++pc) {
            if (!(f.scale & (1u << (pc + 1)))) continue;
            if (classCents(pitch, float(pc) + shiftCents_ / 100.0f) > 50.0f) continue;
            hit = true;
            const int32_t before = ffHeld_[size_t(pc)];
            ffHeld_[size_t(pc)] = before - int32_t(sec * -1000.0);
            if (float(before) < minPitchMs_ && minPitchMs_ <= float(ffHeld_[size_t(pc)])) ffMult_ += 1.0f;
        }
    if (hit) ffBase_ += float(int(ffSustainPts_ * ffNorm_ * float(sec)));
    // A change of the sung pitch class on the beat [C 0x82163070, 0x82181E50].
    const int cls = voice ? (int(std::lround(pitch)) % 12 + 12) % 12 : 0xff;
    if (cls != ffLastClass_) {
        ffLastClass_ = cls;
        const int beat = int(beats_.beatAt(float(t)));
        const int since = int(t) - ffLastChange_;
        const int tol = int(ffBeatSlop_ * float(beat));
        const bool onBeat = std::abs(since - beat) <= tol || std::abs(since - 2 * beat) <= tol || std::abs(since - beat / 2) <= tol;
        ffLastChange_ = int32_t(t);
        if (onBeat) ffBase_ += ffBeatPts_;
    }
    onPitch_ = hit;
}
