// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Harmonix MIDI -> Chart tracks (bass, drums), copying the rules of
// gd-engine-core's gh2 / rb1 chart parsers (game/chart_build.h).
#include "game/chart_build.h"

#include <algorithm>
#include <cstdlib>

namespace gd00 {

namespace {

// The readers' constants (gd-engine-core gh2/rb1 src/game/chart.cpp):
constexpr int kChordTicks = 10;      // note-ons within 10 ticks are one chord
constexpr int kNoSustainTicks = 160; // a note <= 160 ticks long has no sustain
constexpr int kLanes = 5;
constexpr int kOverdrivePitch = 116, kSoloPitch = 103, kFillPitch = 120;  // Rock Band
constexpr int kGhStarPowerOffset = 7;                                      // Guitar Hero: base + 7

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

struct TickSpan {
    int start, end;
};

// note on .. note off of one pitch.
std::vector<TickSpan> spansOf(const midi::Track& t, int pitch) {
    std::vector<TickSpan> out;
    int open = -1;
    for (const midi::Event& e : t.events) {
        if (e.d1 != pitch || !e.note()) continue;
        if (e.noteOn()) open = int(e.tick);
        else if (open >= 0) out.push_back({open, int(e.tick)}), open = -1;
    }
    return out;
}

// Rock Band's fill lanes 120..124: one span from the first lane's note on
// until every lane of the group is off.
std::vector<TickSpan> fillSpans(const midi::Track& t) {
    std::vector<TickSpan> out;
    uint8_t on = 0;
    TickSpan cur{0, 0};
    for (const midi::Event& e : t.events) {
        if (!e.note() || e.d1 < kFillPitch || e.d1 >= kFillPitch + kLanes) continue;
        const uint8_t bit = uint8_t(1u << (e.d1 - kFillPitch));
        if (e.noteOn()) {
            if (!on) cur = {int(e.tick), int(e.tick)};
            on |= bit;
        } else if (on & bit) {
            on &= uint8_t(~bit);
            if (!on) cur.end = int(e.tick), out.push_back(cur);
        }
    }
    return out;
}

}  // namespace

std::vector<RawGem> rawGems(const midi::Track& track, Difficulty d, int hopoTicks, bool drums) {
    std::vector<RawGem> gems;
    std::array<int, kLanes> open;
    open.fill(-1);
    const int base = 60 + 12 * int(d);
    // As the readers: a gem is emitted at a lane's note off, taking every lane
    // whose note on is within kChordTicks of its start.
    for (const midi::Event& e : track.events) {
        if (!e.note()) continue;
        const int rel = int(e.d1) - base;
        if (rel < 0 || rel >= kLanes) continue;
        const int tick = int(e.tick);
        if (e.noteOn()) {
            open[size_t(rel)] = tick;
            continue;
        }
        const int start = open[size_t(rel)];
        if (start < 0) continue;
        RawGem g;
        g.tick = start;
        g.endTick = tick;
        for (int f = 0; f < kLanes; ++f)
            if (open[size_t(f)] >= 0 && std::abs(open[size_t(f)] - start) <= kChordTicks) {
                g.lanes |= uint8_t(1u << f);
                open[size_t(f)] = -1;
            }
        gems.push_back(g);
    }
    auto byTick = [](const RawGem& a, const RawGem& b) { return a.tick < b.tick; };
    if (!std::is_sorted(gems.begin(), gems.end(), byTick)) std::stable_sort(gems.begin(), gems.end(), byTick);
    if (!drums)
        for (size_t i = 1; i < gems.size(); ++i) {
            const RawGem& p = gems[i - 1];
            RawGem& g = gems[i];
            const bool single = (g.lanes & (g.lanes - 1)) == 0;
            g.hopo = (p.lanes & g.lanes) == 0 && single && g.tick - p.tick < hopoTicks;
        }
    return gems;
}

void buildMidiPart(const midi::Track& track, const midi::TempoMap& tempo, MidiFlavor flavor, bool drums, int hopoTicks,
                   std::array<Track, kDifficulties>& out, int coda) {
    const auto sec = [&](int tick) { return tempo.seconds(double(tick)); };
    std::vector<TickSpan> fills, solos;
    if (flavor == MidiFlavor::RockBand) {
        solos = spansOf(track, kSoloPitch);
        if (drums)
            for (const TickSpan& s : fillSpans(track))
                if (s.start < coda) fills.push_back(s);  // from [coda] on: the Big Rock Ending, not a fill
    }
    for (size_t d = 0; d < kDifficulties; ++d) {
        Track& t = out[d];
        t = {};
        const std::vector<RawGem> gems = rawGems(track, Difficulty(d), hopoTicks, drums);
        t.notes.reserve(gems.size());
        for (const RawGem& g : gems) {
            Note n;
            n.time = sec(g.tick);
            n.length = drums || g.endTick - g.tick <= kNoSustainTicks ? 0.0 : sec(g.endTick) - n.time;
            n.lanes = g.lanes;
            n.hopo = g.hopo;
            t.notes.push_back(n);
        }
        const int spPitch = flavor == MidiFlavor::RockBand ? kOverdrivePitch : 60 + 12 * int(d) + kGhStarPowerOffset;
        // Membership as the readers: start <= note tick < end. Span = first note .. last note end.
        for (const TickSpan& p : spansOf(track, spPitch)) {
            const int idx = int(t.phrases.size());
            bool any = false;
            Span s{0, 0};
            for (size_t i = 0; i < gems.size(); ++i) {
                if (gems[i].tick < p.start || gems[i].tick >= p.end) continue;
                Note& n = t.notes[i];
                if (n.phrase >= 0) continue;
                n.phrase = idx;
                if (!any) s.start = n.time, any = true;
                s.end = std::max(s.end, n.time + n.length);
            }
            if (any) t.phrases.push_back(s);
        }
        for (const TickSpan& s : solos) t.solos.push_back({sec(s.start), sec(s.end)});
        for (const TickSpan& s : fills) t.fills.push_back({sec(s.start), sec(s.end)});
    }
}

int codaTick(const midi::File& f) {
    if (const midi::Track* ev = f.track("EVENTS"))
        for (const midi::Event& e : ev->events) {
            if (e.status != 0xFF || e.d1 != 0x01) continue;
            std::string t = trim(e.text);
            if (t.size() >= 2 && t.front() == '[' && t.back() == ']') t = trim(t.substr(1, t.size() - 2));
            if (t == "coda") return int(e.tick);
        }
    return std::numeric_limits<int>::max();
}

int inferHopoThreshold(const std::vector<std::pair<int, bool>>& gaps, int* outLo, int* outHi) {
    int lo = 0, hi = std::numeric_limits<int>::max();  // threshold T: every hopo gap < T <= every non-hopo gap
    for (const auto& [gap, hopo] : gaps)
        if (hopo) lo = std::max(lo, gap + 1);
        else hi = std::min(hi, gap);
    if (outLo) *outLo = lo;
    if (outHi) *outHi = hi;
    // The values songs.dtb uses (the default 170; GH2 / Rock Band's 250 override), else the smallest that fits.
    for (int t : {170, 250})
        if (lo <= t && t <= hi) return t;
    if (lo <= hi) return lo;
    return 170;  // nothing explains the flags (forced markers?): the default
}

double chartLength(const Chart& c) {
    double len = 0;
    for (const auto& part : c.tracks)
        for (const Track& t : part)
            for (const Note& n : t.notes) len = std::max(len, n.time + n.length);
    return len;
}

}  // namespace gd00
