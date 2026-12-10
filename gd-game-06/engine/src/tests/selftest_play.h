// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

class Globals;
struct SongInfo;
struct Chart;

// Totals over every chart the self-test plays (printed, so score changes
// show up in diffs; lesson L4).
struct PlayTotals {
    bool rulesImplemented = false;
    bool tuningLoaded = false;
    size_t charts = 0, notes = 0, chords = 0, sustains = 0, hopos = 0, hopoNotes = 0, flagged = 0, phrases = 0;
    size_t phrasesCaptured = 0, failedCharts = 0, faceOffNotes = 0;
    // Two players (game/match.h): co-op charts both autoplayed, their Star
    // Power raised together; battles autoplayed with attacks.
    size_t coopCharts = 0, coopNotes = 0, coopStarPower = 0, coopDrainFrames = 0, battles = 0, battleAttacks = 0, battleKos = 0;
    long long score = 0;
    // GD06-108: sustains cut by an injected overstrum (0x829E4C80) and the
    // charts where the cut did not end the sustain / stop its points.
    size_t coopRuleCases = 0, coopRuleDrain = 0, coopRuleStrums = 0;  // C10-01 / C10-02
    size_t overstrumCuts = 0, overstrumCutFails = 0;
    size_t doubleNotesBuilt = 0;  // battle notes built while Double Notes was on (G-06)
    size_t gemLeadCases = 0;  // the gem lead with the platform gem offset (notes Round 23)
    size_t invincibleCases = 0;  // calc_health_invincible_time per mode and difficulty pair (notes Round 21)
    bool suddenDeathChecked = false;  // battle sudden death restart checked (notes Round 16)
    size_t faceOffVolumeEdges = 0;  // dreampolice's face-off section edges walked by the volume check (notes Round 7)
    // #69: guitar expert played late by a calibrated audio delay (cases run, failed).
    size_t calibrationRuns = 0, calibrationFails = 0;
    // GDALL-039: Enhanced > Accessibility > Easy Chords, off and on (charts checked, failed).
    size_t easyChordRuns = 0, easyChordFails = 0;
    // Per part x difficulty (Part order: guitar, rhythm/bass, co-op guitar,
    // co-op rhythm; easy .. expert): charts played, and charts fully hit both
    // strummed and tapped.
    size_t partCharts[4][4] = {}, partFullyHit[4][4] = {};
};

// Plays every part and difficulty of a chart with the autoplayer; false and
// `why` when a note was not hit.
bool playChart(const Globals& g, const SongInfo& song, const Chart& chart, PlayTotals& totals, std::string& why);
void printPlayTotals(const PlayTotals& t);
