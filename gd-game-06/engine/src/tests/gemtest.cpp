// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/gemtest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "data/disc.h"
#include "game/chart.h"
#include "game/note_track.h"
#include "game/song_db.h"
#include "game/tuning.h"
#include "render/highway2d.h"
#include "script/globals.h"

namespace {

// One measured row: tau (s), y, scale, x per lane (green .. orange; lanes
// the table does not give are NaN).
struct Row {
    double tau;
    float y, scale;
    float x[5];
};
constexpr float kN = NAN;

// docs/spec/gameplay-guitar.md 14.
const std::vector<Row> kExpert1 = {
    {1.40, 307.79f, 0.2544f, {575.0f, 607.4f, 640, 672.6f, 705.1f}}, {1.20, 325.92f, 0.2829f, {567.6f, 603.8f, 640, 676.2f, 712.4f}},
    {1.00, 347.13f, 0.3162f, {559.0f, 599.5f, 640, 680.5f, 721.0f}}, {0.80, 372.80f, 0.3566f, {548.8f, 594.3f, 640, 685.7f, 731.2f}},
    {0.60, 405.38f, 0.4078f, {535.7f, 587.8f, 640, 692.2f, 744.3f}}, {0.40, 449.06f, 0.4764f, {518.0f, 579.0f, 640, 701.0f, 762.0f}},
    {0.20, 511.82f, 0.5751f, {492.8f, 566.4f, 640, 713.6f, 787.2f}}, {0.10, 554.85f, 0.6427f, {475.5f, 557.8f, 640, 722.2f, 804.5f}},
    {0.00, 610.04f, 0.7294f, {453.3f, 546.7f, 640, 733.3f, 826.6f}},
};
const std::vector<Row> kEasy1 = {
    {2.40, 306.64f, 0.2526f, {575, 608, 640, kN, kN}}, {2.00, 328.52f, 0.2870f, {567, 603, 640, kN, kN}},
    {1.60, 355.06f, 0.3287f, {556, 598, 640, kN, kN}}, {1.20, 389.08f, 0.3821f, {542, 591, 640, kN, kN}},
    {1.00, 410.40f, 0.4156f, {534, 587, 640, kN, kN}}, {0.80, 435.88f, 0.4557f, {523, 582, 640, kN, kN}},
    {0.60, 467.19f, 0.5049f, {511, 575, 640, kN, kN}}, {0.40, 506.65f, 0.5669f, {495, 567, 640, kN, kN}},
    {0.20, 557.96f, 0.6476f, {474, 557, 640, kN, kN}}, {0.10, 589.84f, 0.6978f, {461.5f, 551, 640, kN, kN}},
    {0.00, 627.11f, 0.7562f, {446.5f, 543, 640, kN, kN}},
};
const std::vector<Row> kExpert2 = {
    {0.90, 389.70f, 0.2763f, {570, 605, 640, 675, 710}}, {0.80, 404.44f, 0.2959f, {565.5f, 603, 640, 677, 714.5f}},
    {0.60, 438.10f, 0.3406f, {554, 597, 640, 683, 726}}, {0.40, 480.09f, 0.3965f, {540, 590, 640, 690, 740}},
    {0.20, 536.24f, 0.4712f, {521, 581, 640, 699, 759}}, {0.10, 572.87f, 0.5199f, {509, 575, 640, 705, 771}},
    {0.00, 618.45f, 0.5805f, {494, 567, 640, 713, 786}},
};
const std::vector<Row> kMedium1 = {
    {1.90, 307.08f, 0.2533f, {575, 608, 640, 672, kN}},
    {1.60, 327.54f, 0.2854f, {567, 603, 640, 677, kN}},
    {1.40, 343.31f, 0.3102f, {561, 600, 640, 680, kN}},
    {1.20, 361.41f, 0.3387f, {553, 597, 640, 683, kN}},
    {1.00, 382.71f, 0.3721f, {545, 592, 640, 688, kN}},
    {0.80, 408.47f, 0.4126f, {534, 587, 640, 693, kN}},
    {0.60, 440.67f, 0.4632f, {521, 581, 640, 699, kN}},
    {0.40, 482.52f, 0.5290f, {505, 572, 640, 708, kN}},
    {0.20, 539.31f, 0.6183f, {482, 561, 640, 719, kN}},
    {0.10, 576.01f, 0.6759f, {467, 553.5f, 640, 726.5f, kN}},
    {0.00, 620.58f, 0.7459f, {449, 544.5f, 640, 735.5f, kN}},
};
const std::vector<Row> kHard1 = {
    {1.65, 307.38f, 0.2537f, {575, 608, 640, 672, kN}},
    {1.40, 326.86f, 0.2844f, {567, 604, 640, 676, kN}},
    {1.20, 344.94f, 0.3128f, {560, 600, 640, 680, kN}},
    {1.00, 366.17f, 0.3461f, {551, 596, 640, 684, kN}},
    {0.80, 391.93f, 0.3866f, {541, 591, 640, 689.5f, kN}},
    {0.60, 424.40f, 0.4377f, {528, 584, 640, 696, kN}},
    {0.40, 467.24f, 0.5050f, {511, 575, 640, 705, kN}},
    {0.20, 527.01f, 0.5989f, {487, 563, 640, 717, kN}},
    {0.10, 566.72f, 0.6613f, {471, 555, 640, 725, kN}},
    {0.00, 615.98f, 0.7388f, {451, 545.5f, 640, 734.5f, kN}},
};
const std::vector<Row> kEasy2 = {
    {1.70, 387.58f, 0.2734f, {571, 606, 640, kN, kN}},
    {1.40, 412.55f, 0.3066f, {563, 601, 640, kN, kN}},
    {1.20, 431.34f, 0.3316f, {556.5f, 598, 640, kN, kN}},
    {1.00, 452.39f, 0.3596f, {549, 595, 640, kN, kN}},
    {0.80, 476.52f, 0.3917f, {541, 591, 640, kN, kN}},
    {0.60, 504.73f, 0.4292f, {532, 586, 640, kN, kN}},
    {0.40, 538.58f, 0.4743f, {521, 580, 640, kN, kN}},
    {0.20, 580.36f, 0.5298f, {507, 573, 640, kN, kN}},
    {0.10, 605.39f, 0.5631f, {498, 569, 640, kN, kN}},
    {0.00, 633.99f, 0.6012f, {489, 564, 640, kN, kN}},
};

// The tables' x are given to 0.1 (expert 1p) or to 0.5 / 1 unit (the
// others): the x tolerance is 0.5 plus half the table's step.
bool check(const Globals& g, const char* name, int difficulty, int players, const std::vector<Row>& rows, float xStep, int& bad) {
    Highway2D hw;
    if (!hw.init(g, difficulty, players, 0)) {
        std::printf("gemtest: %s: the highway tables are missing\n", name);
        ++bad;
        return false;
    }
    hw.setContainerX(0);         // the highway's own space (x 640 the centre lane)
    hw.setStart(0, 100000);      // the intro over: the container is up
    hw.setGemOffset(-66);        // the 360's platform gem offset (tapes.md 1: no calibration)
    std::printf("gemtest: %s (travel %.1f ms)\n", name, double(hw.travelMs()));
    std::printf("  tau    y spec/ours mean (d, spread)        scale spec/ours (d)        x spec/ours per lane\n");
    const double now = 50000;
    float worstY = 0, worstS = 0, worstX = 0;
    float worstSpread = 0;
    for (const Row& r : rows) {
        // As the lab's tables: a gem is placed once per frame (1/60 s), and
        // the value at tau is the linear interpolation between the two frames
        // around it; the frames fall at every phase over the many gems. The
        // highway moves a gem one perspective row at a time (rowDepth), so
        // each value here is the mean over kPhases frame phases; `spread`:
        // max - min of the interpolated y over the phases (one gem's).
        constexpr int kPhases = 240;
        constexpr double kFrameMs = 1000.0 / 60.0;
        double ySum = 0, sSum = 0, xSum[5] = {};
        float yMin = 1e9f, yMax = -1e9f;
        bool on = true;
        const int32_t noteMs = int32_t(now);
        for (int j = 0; j < kPhases && on; ++j) {
            const double phase = kFrameMs * (j + 0.5) / kPhases;  // tau's distance from the earlier frame
            const double atA = double(noteMs) - (r.tau * 1000.0 + phase), atB = atA + kFrameMs;
            const float w = float(phase / kFrameMs);
            for (int k = 0; k < 5; ++k) {
                float xa = 0, ya = 0, sa = 0, xb = 0, yb = 0, sb = 0;
                on = hw.gemAt(noteMs, k, atA, xa, ya, sa) && hw.gemAt(noteMs, k, atB, xb, yb, sb) && on;
                xSum[k] += xa + (xb - xa) * w;
                if (k) continue;
                const float yy = ya + (yb - ya) * w;
                ySum += yy, sSum += sa + (sb - sa) * w, yMin = std::min(yMin, yy), yMax = std::max(yMax, yy);
            }
        }
        const float y = float(ySum / kPhases), s = float(sSum / kPhases);
        float xs[5];
        for (int k = 0; k < 5; ++k) xs[k] = float(xSum[k] / kPhases);
        worstSpread = std::max(worstSpread, yMax - yMin);
        if (!on) {
            std::printf("  %.2f  not on the highway\n", r.tau);
            ++bad;
            continue;
        }
        std::printf("  %.2f  %7.2f/%7.2f (%+5.2f, spread %.2f)  %.4f/%.4f (%+.4f) ", r.tau, double(r.y), double(y), double(y - r.y),
                    double(yMax - yMin), double(r.scale), double(s), double(s - r.scale));
        worstY = std::max(worstY, std::fabs(y - r.y)), worstS = std::max(worstS, std::fabs(s - r.scale));
        for (int k = 0; k < 5; ++k) {
            if (std::isnan(r.x[k])) continue;
            std::printf(" %.1f/%.1f", double(r.x[k]), double(xs[k]));
            worstX = std::max(worstX, std::fabs(xs[k] - r.x[k]));
        }
        std::printf("\n");
    }
    // The spec: every gem's y at a tau within 0.5 unit of the others (spread).
    const bool ok = worstY <= 0.5f && worstSpread <= 0.5f && worstS <= 0.0005f && worstX <= 0.5f + xStep / 2;
    std::printf("gemtest: %s: worst |dy| %.2f, |dscale| %.4f, |dx| %.2f (one sample's y spread up to %.2f): %s\n", name, double(worstY),
                double(worstS), double(worstX), double(worstSpread), ok ? "within" : "OFF");
    if (!ok) ++bad;
    return ok;
}

// Face-off (gameplay-2p.md 2, "Gems drawn per player"): each highway draws
// the notes of its player's sections only, a note in both players' sections
// on both. Dreampolice guitar expert, the first 40 s (the lab: 53 / 53 /
// 35 on both = 176 gems). The highway draws the match's per-player track
// (Match: faceOffTrack), so the track is what is counted: one gem per fret.
bool faceOffGems(const Globals& g, const Disc& disc, int& bad) {
    SongDb songs;
    Tuning tu;
    if (!songs.load(g) || !tu.load(g)) {
        std::printf("gemtest: face-off: songs / tuning missing\n");
        return ++bad, false;
    }
    const SongInfo* song = nullptr;
    for (const SongInfo& s : songs.songs())
        if (s.name == "dreampolice") song = &s;
    if (!song) {
        std::printf("gemtest: face-off: no dreampolice\n");
        return ++bad, false;
    }
    Chart chart;
    try {
        chart = loadChart(disc, song->name);
    } catch (const std::exception& e) {
        std::printf("gemtest: face-off: chart: %s\n", e.what());
        return ++bad, false;
    }
    const float scale = song->hammerOnMeasureScale > 0 ? song->hammerOnMeasureScale : tu.defaultHammerOnMeasureScale;
    const NoteTrack full = buildTrack(chart, Part::Guitar, 3, tu, scale);
    const NoteTrack t1 = faceOffTrack(full, chart.faceOffP1), t2 = faceOffTrack(full, chart.faceOffP2);
    auto gems = [](const NoteTrack& t, int32_t from, int32_t to, const NoteTrack* other, int mode) {
        // mode 0: all; 1: only notes not in `other`; 2: notes also in `other`.
        int n = 0;
        for (const TrackNote& a : t.notes) {
            if (a.time < from || a.time >= to) continue;
            bool both = false;
            if (other)
                for (const TrackNote& b : other->notes) both = both || (b.time == a.time && b.frets == a.frets);
            if (mode == 1 && both) continue;
            if (mode == 2 && !both) continue;
            n += a.fretCount();
        }
        return n;
    };
    const int32_t from = 0, to = 40500;
    const int only1 = gems(t1, from, to, &t2, 1), only2 = gems(t2, from, to, &t1, 1), both = gems(t1, from, to, &t2, 2);
    const int total1 = gems(t1, from, to, nullptr, 0), total2 = gems(t2, from, to, nullptr, 0);
    const int totalAll = total1 + total2;
    const bool ok = only1 == 53 && only2 == 53 && both == 35 && total1 == 88 && total2 == 88 && totalAll == 176;
    std::printf("gemtest: face-off dreampolice first 40 s: p1 only %d (lab 53), p2 only %d (53), both %d on each (35), p1 %d + p2 %d = %d (176): %s\n",
                only1, only2, both, total1, total2, totalAll, ok ? "match" : "OFF");
    if (!ok) ++bad;
    return ok;
}

}  // namespace

int runGemTest(const std::string& discPath) {
    std::string error;
    std::unique_ptr<Disc> disc = Disc::open(discPath, error);
    if (!disc) {
        std::fprintf(stderr, "gemtest: %s\n", error.c_str());
        return 2;
    }
    Globals g;
    try {
        g.load(*disc);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "gemtest: globals: %s\n", e.what());
        return 2;
    }
    int bad = 0;
    check(g, "one player expert", 3, 1, kExpert1, 0.1f, bad);
    check(g, "one player easy", 0, 1, kEasy1, 1.0f, bad);
    check(g, "one player medium", 1, 1, kMedium1, 1.0f, bad);
    check(g, "one player hard", 2, 1, kHard1, 1.0f, bad);
    check(g, "two players easy", 0, 2, kEasy2, 1.0f, bad);
    check(g, "two players expert", 3, 2, kExpert2, 1.0f, bad);
    faceOffGems(g, *disc, bad);
    std::printf("gemtest: %s\n", bad ? "gem positions differ from the measured tables" : "gem positions match the measured tables");
    return bad ? 1 : 0;
}
