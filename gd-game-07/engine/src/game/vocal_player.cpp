// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/vocal_player.h"

#include <algorithm>
#include <cmath>

#include "data/qbkey.h"
#include "script/globals.h"

namespace {

const qb::Struct* structOf(const qb::Value* v) { return v && v->type == qb::Type::Struct && v->st ? v->st.get() : nullptr; }
float numOf(const qb::Struct* s, const char* name, float fallback) {
    if (!s) return fallback;
    const qb::Value* v = s->find(qbkey::key(name));
    return v && (v->type == qb::Type::Float || v->type == qb::Type::Int) ? v->number() : fallback;
}

// The distance (semitones) between two pitches, any octave.
float classDistance(float a, float b) {
    float d = std::fmod(std::fabs(a - b), 12.0f);
    return std::min(d, 12.0f - d);
}

}  // namespace

bool VocalPlayer::load(const Chart& chart, const Globals& g, int difficulty) {
    notes_ = chart.vocals;
    if (notes_.empty()) return false;
    if (chart.vocalHigh > chart.vocalLow) low_ = chart.vocalLow, high_ = chart.vocalHigh;
    // vocal_difficulty.<diff> [C data].
    static const char* const kDiff[4] = {"easy", "medium", "hard", "expert"};
    if (const qb::Struct* all = structOf(g.find(qbkey::key("vocal_difficulty"))))
        if (const qb::Struct* d = structOf(all->find(qbkey::key(kDiff[std::clamp(difficulty, 0, 3)])))) {
            const qb::Struct* len = structOf(d->find(qbkey::key("leniency")));
            const qb::Struct* sl = structOf(d->find(qbkey::key("slide_leniency")));
            pitchClass_ = int(numOf(len, "pitch_class", 1)), cents_ = numOf(len, "cents", 0);
            slidePitchClass_ = int(numOf(sl, "pitch_class", 2)), slideCents_ = numOf(sl, "cents", 0);
            hitCredit_ = numOf(d, "hit_credit", 0.5f);
            phraseScore_ = numOf(d, "phrase_score", 500);
        }
    if (const qb::Value* v = g.find(qbkey::key("vocal_pitch_detection_lag")); v && v->type != qb::Type::None) lagMs_ = v->number();
    // health_change_good / _bad = {... Vocals = [5]} by difficulty beginner .. expert [C data].
    auto vocalsRow = [&](const char* name, float& out) {
        const qb::Struct* t = structOf(g.find(qbkey::key(name)));
        const qb::Value* v = t ? t->find(qbkey::key("Vocals")) : nullptr;
        if (v && v->type == qb::Type::Array && v->arr && v->arr->values.size() >= 5)
            out = std::fabs(v->arr->values[size_t(std::clamp(difficulty, 0, 3) + 1)].number());
    };
    vocalsRow("health_change_good", healthGood_);
    vocalsRow("health_change_bad", healthBad_);
    if (const qb::Value* v = g.find(qbkey::key("vocal_starpower_increase")); v && v->type != qb::Type::None) spIncrease_ = v->number();
    if (const qb::Struct* mt = structOf(g.find(qbkey::key("vocal_mic_type_props"))))
        if (const qb::Struct* mic = structOf(mt->find(qbkey::key("mic")))) {
            noiseGate_ = numOf(mic, "noise_gate", noiseGate_);
            spPeak_ = numOf(mic, "star_power_peak", spPeak_);
            spFrames_ = int(numOf(mic, "star_power_frames", float(spFrames_)));
        }
    // vocal_phrase_qualities: ascending by min [C data].
    if (const qb::Value* q = g.find(qbkey::key("vocal_phrase_qualities")); q && q->type == qb::Type::Array && q->arr)
        for (const qb::Value& e : q->arr->values) {
            const qb::Struct* s = structOf(&e);
            if (!s) continue;
            Quality k;
            k.min = numOf(s, "min", 0), k.health = numOf(s, "health", 0), k.spBoost = numOf(s, "sp_boost", 0);
            if (const qb::Value* t = s->find(qbkey::key("text"))) k.text = t->key ? t->key : uint32_t(t->i);
            if (const qb::Value* c = s->find(qbkey::key("rgba")); c && c->type == qb::Type::Array && c->arr && c->arr->values.size() == 4)
                for (size_t i = 0; i < 4; ++i) k.rgba[i] = uint8_t(std::clamp(int(c->arr->values[i].number()), 0, 255));
            qualities_.push_back(k);
        }
    if (qualities_.empty()) qualities_ = {Quality{0.0f}, Quality{0.2f}, Quality{0.4f}, Quality{0.6f}, Quality{0.8f}};
    // The phrases: each mark of kind 1 / 2 starts one, running to the next mark [I: kind 0 a break].
    const auto& m = chart.vocalPhrases;
    for (size_t i = 0; i < m.size(); ++i) {
        if (m[i].kind == 0) continue;
        Phrase p;
        p.start = m[i].time;
        p.end = i + 1 < m.size() ? m[i + 1].time : notes_.back().time + notes_.back().length + 1;
        p.firstNote = size_t(std::lower_bound(notes_.begin(), notes_.end(), p.start,
                                              [](const VocalChartNote& n, int32_t t) { return n.time < t; }) - notes_.begin());
        for (size_t k = p.firstNote; k < notes_.size() && notes_[k].time < p.end; ++k) {
            ++p.notes;
            if (notes_[k].pitch != VocalChartNote::kSlide) p.totalMs += float(notes_[k].length);
        }
        if (p.notes) phrases_.push_back(p);
    }
    sungMs_.assign(notes_.size(), 0);
    return !phrases_.empty();
}

float VocalPlayer::centsTolerance(bool slide) const {
    // leniency: pitch_class semitones (+ cents / 100) either side [I: the reading of the two numbers].
    return slide ? float(slidePitchClass_) + slideCents_ / 100.0f : float(pitchClass_) + cents_ / 100.0f;
}

float VocalPlayer::targetPitch(double t) const {
    auto it = std::upper_bound(notes_.begin(), notes_.end(), t, [](double v, const VocalChartNote& n) { return v < double(n.time); });
    if (it == notes_.begin()) return -1;
    const size_t i = size_t(it - notes_.begin()) - 1;
    const VocalChartNote& n = notes_[i];
    if (t > double(n.time + n.length)) {
        // A slide: the gap after a note up to the note after the slide connector glides between them.
        if (i + 2 < notes_.size() && notes_[i + 1].pitch == VocalChartNote::kSlide) {
            const VocalChartNote& to = notes_[i + 2];
            const double a = double(n.time + n.length), b = double(to.time);
            if (t < b && b > a) return float(n.pitch + (to.pitch - n.pitch) * (t - a) / (b - a));
        }
        return -1;
    }
    if (n.pitch == VocalChartNote::kSlide || n.pitch == VocalChartNote::kTalkie) return -1;
    return float(n.pitch);
}

bool VocalPlayer::talkieAt(double t) const {
    for (const VocalChartNote& n : notes_)
        if (n.pitch == VocalChartNote::kTalkie && t >= n.time && t <= n.time + n.length) return true;
    return false;
}

int VocalPlayer::phraseAt(double t) const {
    for (size_t p = 0; p < phrases_.size(); ++p)
        if (t >= phrases_[p].start && t < phrases_[p].end) return int(p);
    return -1;
}

int VocalPlayer::multiplier() const { return std::min(4, 1 + streak_) * (spActive_ ? 2 : 1); }

void VocalPlayer::sing(double now, float pitch, float loud) {
    const double t = now - lagMs_;  // the detector hears late (vocal_pitch_detection_lag)
    const double dt = lastT_ > -1e17 ? std::clamp(now - lastT_, 0.0, 100.0) : 0.0;
    lastT_ = now;
    const bool voice = loud >= noiseGate_ && pitch >= 0;
    lastPitch_ = voice ? pitch : -1;
    onPitch_ = false;
    // The note due now: time sung in tune.
    auto it = std::upper_bound(notes_.begin(), notes_.end(), t, [](double v, const VocalChartNote& n) { return v < double(n.time); });
    if (it != notes_.begin() && dt > 0) {
        const size_t i = size_t(it - notes_.begin()) - 1;
        const VocalChartNote& n = notes_[i];
        if (t <= double(n.time + n.length) && n.pitch != VocalChartNote::kSlide) {
            if (n.pitch == VocalChartNote::kTalkie) {
                onPitch_ = loud >= noiseGate_;  // a talkie: any voice
                if (onPitch_) sungMs_[i] += float(dt);
            } else if (voice) {
                const float d = classDistance(pitch, float(n.pitch)), tol = centsTolerance(false);
                if (d <= tol) onPitch_ = true, sungMs_[i] += float(dt);
                else if (d <= tol + 1.0f) sungMs_[i] += float(dt) * hitCredit_;  // near: hit_credit [I]
            }
        }
    }
    // A shout deploys Star Power: star_power_peak loud for star_power_frames frames [C data; I: the frames counted here].
    loudFrames_ = loud >= spPeak_ ? loudFrames_ + 1 : 0;
    if (loudFrames_ >= std::max(1, spFrames_)) deploy(now), loudFrames_ = 0;
    // Star Power drains over 16 s [I: GHWT's vocal drain not read].
    if (spActive_) {
        starPower_ = float(std::max(0.0, double(starPower_) - dt * 100.0 / 16000.0));
        if (starPower_ <= 0) spActive_ = false, events_.push_back({Event::Kind::StarPowerOff});
    }
    // Phrases that ended are rated.
    while (nextPhrase_ < phrases_.size() && t >= double(phrases_[nextPhrase_].end)) rate(nextPhrase_++, now);
}

void VocalPlayer::deploy(double t) {
    (void)t;
    if (spActive_ || starPower_ < 50) return;
    spActive_ = true;
    events_.push_back({Event::Kind::StarPowerOn});
}

void VocalPlayer::rate(size_t pi, double now) {
    const Phrase& p = phrases_[pi];
    float sung = 0;
    for (size_t k = p.firstNote; k < p.firstNote + p.notes; ++k)
        if (notes_[k].pitch != VocalChartNote::kSlide) sung += std::min(sungMs_[k], float(notes_[k].length));
    const float share = p.totalMs > 0 ? std::clamp(sung / p.totalMs, 0.0f, 1.0f) : 0.0f;
    int q = 0;
    for (size_t k = 0; k < qualities_.size(); ++k)
        if (share >= qualities_[k].min) q = int(k);
    const Quality& Q = qualities_[size_t(q)];
    streak_ = share >= 0.6f ? streak_ + 1 : 0;
    score_ += int64_t(std::lround(phraseScore_ * share * float(multiplier())));
    // The quality's health in units of the Vocals row (good / bad) [I: the product].
    health_ = std::clamp(health_ + Q.health * (Q.health >= 0 ? healthGood_ : healthBad_), 0.0f, 2.0f);
    if (!spActive_) starPower_ = std::min(100.0f, starPower_ + Q.spBoost);
    ++rated_;
    lastQuality_ = q, lastRatedAt_ = now;
    events_.push_back({Event::Kind::PhraseRated, int(pi), q, share});
}
