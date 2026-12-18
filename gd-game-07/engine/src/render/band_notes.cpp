// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/band_notes.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <string>

#include "data/qbkey.h"
#include "script/globals.h"

namespace bandnotes {
namespace {

constexpr uint32_t K(const char* s) { return qbkey::key(s); }
constexpr int kCounts = 11;  // notes 73..83: kick, tom 3, tom 2, tom 1, snare, closed hh, open hh, ride, cymbal 1, cymbal 2, stick-hit
using Counts = std::array<int, kCounts>;

uint32_t keyOf(const qb::Value* v) { return v && (v->type == qb::Type::Key || v->type == qb::Type::KeyPtr) ? v->key : 0; }
const qb::Struct* structOf(const qb::Value* v) { return v && v->type == qb::Type::Struct && v->st ? v->st.get() : nullptr; }
const qb::Array* arrayOf(const qb::Value* v) { return v && v->type == qb::Type::Array && v->arr ? v->arr.get() : nullptr; }

bool notesOf(const qb::Struct& p, Counts& out) {
    const qb::Array* a = arrayOf(p.find(K("notes")));
    if (!a || a->values.size() != size_t(kCounts)) return false;
    for (int i = 0; i < kCounts; ++i) out[size_t(i)] = int(a->values[size_t(i)].number());
    return true;
}

struct Match {
    enum Kind : uint8_t { None, Stick, Special, Stance, Trans } kind = None;
    const qb::Struct* pattern = nullptr;
    uint32_t key = 0;  // the special's anim, the stance, the trans
};

}  // namespace

bool drumSyncLegacy() {
    static const bool legacy = [] {
        const char* e = std::getenv("GD07_DRUM_SYNC_LEGACY");
        return e && *e && *e != '0';
    }();
    return legacy;
}

std::vector<DrumStep> planDrummer(const Globals& g, const Chart& chart, double startMs, const std::function<uint32_t(uint32_t)>& random) {
    std::vector<DrumStep> out;
    // The arm clip set is always l_drum_loops_standard_anims_set [spec].
    const qb::Struct* set = structOf(g.find(K("l_drum_loops_standard_anims_set")));
    const qb::Array* specials = arrayOf(g.find(K("drum_anim_special_patterns")));
    const qb::Array* stances = arrayOf(g.find(K("drum_anim_stance_patterns")));
    const qb::Array* transes = arrayOf(g.find(K("drum_anim_trans_patterns")));
    const qb::Struct* transClips = structOf(g.find(K("drumanimtransitions")));
    const float slowT = qbNumber(g, K("slow_tempo"), 75), medT = qbNumber(g, K("med_tempo"), 100), fastT = qbNumber(g, K("fast_tempo"), 120);
    const float minF = qbNumber(g, K("drummer_tempo_min_time_factor"), 0.5f), maxF = qbNumber(g, K("drummer_tempo_max_time_factor"), 2.0f);
    const float blend = qbNumber(g, K("drum_blend_time"), 0.3f);
    const uint32_t stickClip = [&] { uint32_t k = keyOf(g.find(K("drum_stick_hits_anim"))); return k ? k : K("Drum_Andy_StandardLP_Stickhits"); }();
    const float stickBlend = qbNumber(g, K("drum_stick_hits_anim_blend_time"), 0.1f);
    // drum_stick_hits_early_frames = 6: read as game frames at 60 Hz (100 ms)
    // [I: the spec's UNKNOWN; 6 x 1.0 x 1000 = 6000 ms read literally].
    const double stickEarly = double(qbNumber(g, K("drum_stick_hits_early_frames"), 6)) * 1000.0 / 60.0;
    std::string songLower = chart.song;
    for (char& c : songLower) c = char(std::tolower(uint8_t(c)));
    const uint32_t songKey = qbkey::key(songLower);

    const std::vector<int32_t>& fb = chart.fretbars;
    // The tempo at song time t from the fretbars (one per beat) [I].
    auto bpmAt = [&](double t) {
        if (fb.size() < 2) return double(medT);
        size_t i = size_t(std::upper_bound(fb.begin(), fb.end(), int32_t(t)) - fb.begin());
        i = std::clamp<size_t>(i, 1, fb.size() - 1);
        const double beat = double(fb[i] - fb[i - 1]);
        return beat > 0 ? 60000.0 / beat : double(medT);
    };
    // The clip's tempo from its name's _075 / _100 / _120 (0: NoTempo) [data names].
    auto clipTempo = [](uint32_t clipKey) -> double {
        const std::string n = qbkey::name(clipKey);
        for (const char* tag : {"_075", "_100", "_120"})
            if (n.find(tag) != std::string::npos) return std::atof(tag + 1);
        return 0;
    };
    auto speedOf = [&](uint32_t clipKey, double t) {
        const double ct = clipTempo(clipKey);
        if (ct <= 0) return 1.0f;
        return float(std::clamp(bpmAt(t) / ct, double(minF), double(maxF)));  // [I: the limits applied here]
    };
    // anim_set.<stance>.idle.normal.<slow|med|fast>: speed by tempo, the
    // thresholds the means of slow / med / fast_tempo (hero_play_tempo_anim's rule).
    auto stanceClip = [&](uint32_t stance, double t) -> uint32_t {
        const qb::Struct* st = set ? structOf(set->find(stance)) : nullptr;
        const qb::Struct* idle = st ? structOf(st->find(K("idle"))) : nullptr;
        const qb::Struct* skill = idle ? structOf(idle->find(K("normal"))) : nullptr;
        if (!skill) return 0;
        const double bpm = bpmAt(t);
        const uint32_t sp = bpm < (slowT + medT) * 0.5 ? K("slow") : bpm < (medT + fastT) * 0.5 ? K("med") : K("fast");
        const qb::Array* a = arrayOf(skill->find(sp));
        if (!a || a->values.empty()) return 0;
        return keyOf(&a->values[random(uint32_t(a->values.size()))]);
    };

    auto countSpan = [&](int32_t a, int32_t b) {
        Counts c{};
        for (const ChartEvent& e : chart.drums)
            if (e.time >= a && e.time < b)
                if (const int i = drumCountIndex(e.note); i >= 0) ++c[size_t(i)];
        return c;
    };
    auto excluded = [&](const qb::Struct& p) {
        if (const qb::Array* ex = arrayOf(p.find(K("exclude"))))
            for (const qb::Value& v : ex->values)
                if (keyOf(&v) == songKey) return true;
        return false;
    };
    // stick-hit only, then the specials, the stances, the transitions (on
    // the cymbal 1 / 2 counts only); exact counts [spec].
    auto match = [&](const Counts& c) {
        Match m;
        bool any = false, stickOnly = c[10] > 0;
        for (int i = 0; i < kCounts; ++i) any |= c[size_t(i)] != 0;
        for (int i = 0; i < 10; ++i) stickOnly &= c[size_t(i)] == 0;
        if (stickOnly) return Match{Match::Stick, nullptr, stickClip};
        Counts p{};
        if (any && specials)
            for (const qb::Value& v : specials->values)
                if (const qb::Struct* s = structOf(&v); s && notesOf(*s, p) && p == c && !excluded(*s))
                    return Match{Match::Special, s, keyOf(s->find(K("anim")))};
        if (stances)
            for (const qb::Value& v : stances->values)
                if (const qb::Struct* s = structOf(&v); s && notesOf(*s, p) && p == c) return Match{Match::Stance, s, keyOf(s->find(K("stance")))};
        if (any && transes)
            for (const qb::Value& v : transes->values)
                if (const qb::Struct* s = structOf(&v); s && notesOf(*s, p) && p[8] == c[8] && p[9] == c[9])
                    return Match{Match::Trans, s, keyOf(s->find(K("trans")))};
        return m;
    };

    // Pass 1: the matches, 2 fretbars at a time (1 when 2 give no match).
    struct At {
        double t;
        Match m;
        int32_t a = 0, b = 0;  // the window [a, b)
    };
    std::vector<At> hits;
    for (size_t i = 0; i + 1 < fb.size();) {
        Match m;
        size_t span = 1;
        if (i + 2 < fb.size()) {
            m = match(countSpan(fb[i], fb[i + 2]));
            span = 2;
        }
        if (m.kind == Match::None) {
            m = match(countSpan(fb[i], fb[i + 1]));
            span = 1;
        }
        if (m.kind != Match::None && fb[i] >= startMs) hits.push_back({double(fb[i]), m, fb[i], fb[i + span]});
        i += span;
    }

    // Card 257 [spec]: the window's first hit among notes lo..hi (-1: none).
    const bool legacy = drumSyncLegacy();
    auto firstHit = [&](int32_t a, int32_t b, int lo, int hi) {
        int32_t t = -1;
        for (const ChartEvent& e : chart.drums)
            if (e.time >= a && e.time < b && e.note >= lo && e.note <= hi && (t < 0 || e.time < t)) t = e.time;
        return t;
    };
    // k [spec]: from the window's first non-kick hit (74-83), +1 for each
    // later non-kick hit at a strictly later time, stopping at the first one
    // sharing the current time (a chord) or at the window's end; a window
    // opening on a chord gives 0. k = 4 with one pad (73-83) on exactly 8
    // hits gives 2.
    auto hitSlots = [&](int32_t a, int32_t b) {
        std::vector<int32_t> times;
        for (const ChartEvent& e : chart.drums)
            if (e.time >= a && e.time < b && e.note >= 74 && e.note <= 83) times.push_back(e.time);
        std::sort(times.begin(), times.end());
        int k = 0;
        for (size_t i = 1; i < times.size(); ++i) {
            if (times[i] == times[i - 1]) break;  // a chord
            ++k;
        }
        const Counts c = countSpan(a, b);
        return k == 4 && std::find(c.begin(), c.end(), 8) != c.end() ? 2 : k;
    };
    // The ms from the hit at `t` to the next later drum note (73-83) (0: none).
    auto noteGap = [&](int32_t t) {
        int32_t n = -1;
        for (const ChartEvent& e : chart.drums)
            if (e.time > t && drumCountIndex(e.note) >= 0 && (n < 0 || e.time < n)) n = e.time;
        return n < 0 ? 0.0 : double(n - t);
    };
    const double frameMs = 1000.0 / 60.0;  // a game frame at 60 Hz [spec]

    // Pass 2: the clips. The drummer starts in stance_g (the NoTempo loop).
    uint32_t stance = K("stance_g");
    DrumStep first;
    first.t = startMs, first.clip = stanceClip(stance, startMs), first.stance = stance, first.loop = true, first.blend = 0, first.kind = DrumStep::Stance;
    if (!first.clip) first.clip = K("Drum_Andy_StandardLP_NoTempo");
    first.loopClip = first.clip;
    out.push_back(first);
    uint32_t playing = first.clip;
    for (size_t h = 0; h < hits.size(); ++h) {
        const At& a = hits[h];
        DrumStep s;
        s.t = a.t, s.blend = blend, s.stance = stance;
        switch (a.m.kind) {
        case Match::Stick:
            s.kind = DrumStep::Stick, s.clip = a.m.key, s.blend = stickBlend, s.t = std::max(startMs, a.t - stickEarly);
            break;
        case Match::Special: {
            s.kind = DrumStep::Special, s.clip = a.m.key;
            s.loop = a.m.pattern->find(K("cycle")) && a.m.pattern->find(K("cycle"))->number() != 0;
            const qb::Value* ef = a.m.pattern->find(K("earlyframes"));
            s.t = std::max(startMs, a.t - (ef ? double(ef->number()) * 1000.0 / 60.0 : 0.0));  // [I: frames at 60 Hz]
            s.speed = speedOf(s.clip, a.t);
            break;
        }
        case Match::Stance: {
            const uint32_t clipKey = stanceClip(a.m.key, a.t);
            if (!clipKey) continue;
            const float sp = speedOf(clipKey, a.t);
            // The same stance again: what plays keeps playing (its loop or a
            // cycling special) [I: the spec does not say whether a re-match restarts it].
            if (a.m.key == stance && playing) continue;
            stance = a.m.key;
            s.kind = DrumStep::Stance, s.clip = clipKey, s.stance = stance, s.loop = true, s.speed = sp;
            if (!legacy) {
                // From the window's first non-kick hit (74-83), at 1 - k / (2 n) [spec].
                if (const int32_t h0 = firstHit(a.a, a.b, 74, 83); h0 >= 0) s.t = double(h0), s.noteGapMs = noteGap(h0);
                s.hitSlots = hitSlots(a.a, a.b);
            }
            break;
        }
        case Match::Trans: {
            // drumanimtransitions.<stance>.<trans>.<next stance>: the next
            // stance decided after it, else the current one [I].
            uint32_t next = stance;
            for (size_t k = h + 1; k < hits.size(); ++k)
                if (hits[k].m.kind == Match::Stance) {
                    next = hits[k].m.key;
                    break;
                }
            const qb::Struct* from = transClips ? structOf(transClips->find(stance)) : nullptr;
            if (!from && transClips) from = structOf(transClips->find(K("stance_a")));  // [I: stance_g's row is stance_a's]
            const qb::Struct* tr = from ? structOf(from->find(a.m.key)) : nullptr;
            s.clip = tr ? keyOf(tr->find(next)) : 0;
            if (!s.clip) continue;
            s.kind = DrumStep::Trans, s.speed = speedOf(s.clip, a.t);
            if (!legacy) {
                // 15 frames (250 ms) before the window's first cymbal 1 / 2
                // hit (81 / 82), else its midpoint [spec].
                const int32_t c = firstHit(a.a, a.b, 81, 82);
                s.t = std::max(startMs, (c >= 0 ? double(c) : 0.5 * (double(a.a) + double(a.b))) - 15.0 * frameMs);
            }
            stance = next, s.stance = next;
            break;
        }
        default: continue;
        }
        if (!s.clip) continue;
        if (!out.empty() && s.t < out.back().t) s.t = out.back().t;
        s.loopClip = stanceClip(s.stance, a.t);
        if (!s.loopClip) s.loopClip = first.clip;
        s.loopSpeed = speedOf(s.loopClip, a.t);
        playing = s.loop ? s.clip : 0;
        out.push_back(s);
    }
    return out;
}

}  // namespace bandnotes
