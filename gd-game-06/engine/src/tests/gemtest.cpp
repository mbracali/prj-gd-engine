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
    check(g, "two players expert", 3, 2, kExpert2, 1.0f, bad);
    std::printf("gemtest: %s\n", bad ? "gem positions differ from the measured tables" : "gem positions match the measured tables");
    return bad ? 1 : 0;
}
