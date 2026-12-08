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
    size_t coopCharts = 0, coopNotes = 0, coopStarPower = 0, battles = 0, battleAttacks = 0, battleKos = 0;
    long long score = 0;
    // GD10-108: sustains cut by an injected overstrum (0x829E4C80) and the
    // charts where the cut did not end the sustain / stop its points.
    size_t overstrumCuts = 0, overstrumCutFails = 0;
    // #69: guitar expert played late by a calibrated audio delay (cases run, failed).
    size_t calibrationRuns = 0, calibrationFails = 0;
    // GDALL-039: Enhanced > Accessibility > Easy Chords, off and on (charts checked, failed).
    size_t easyChordRuns = 0, easyChordFails = 0;
    // gh4 drum part (wave 12): the real <song>_song_drum_<Diff> charts played by the drum player.
    size_t drumCharts = 0, drumChartGems = 0, drumChartHit = 0, drumChartFails = 0, drumPhrases = 0, drumStarPower = 0;
    // gh4 vocals parsed (wave 12).
    size_t bandSongs = 0, bandNotes = 0, bandFails = 0;  // gh4 band (wave 12): guitar + drums + bass
    // The band meter's rules (game/match.h): hit gains checked against
    // health_band_multiplier (and how many differed); runs with the drummer
    // idle (its meter reached 0, never went below, the band meter fell with
    // it; errors; runs the band failed); the band meter's formula checked;
    // Star Power revives checked (and failed).
    size_t bandGainChecks = 0, bandGainFails = 0, bandDeadRuns = 0, bandDeadMembers = 0, bandMeterFails = 0, bandFailedRuns = 0;
    size_t bandFormulaFails = 0, bandRevives = 0, bandReviveFails = 0;
    // The band's Star Power pool (game/player.h BandStarPower): frames where a
    // phrase or a deploy changed it, checked against + bonus / 3 and - 100 / 6;
    // the deploy gate and length checks.
    size_t bandPoolChecks = 0, bandPoolPhrases = 0, bandPoolDeploys = 0, bandPoolFails = 0, bandPoolDeployChecks = 0, bandPoolDeployFails = 0;
    // Drum accents (chart.h DrumChartNote::accents): charts checked, accented
    // pads on Expert (and songs with any), pads marked on Easy (which never
    // count), failures.
    size_t accentCharts = 0, accentPads = 0, accentSongs = 0, accentEasyMarked = 0, accentFails = 0;
    size_t vocalSongs = 0, vocalNotes = 0, vocalLyrics = 0, vocalPhrases = 0, vocalTop = 0, vocalFails = 0;
    size_t vocalFreeform = 0, vocalFreeformScored = 0, vocalFreeformFails = 0, vocalRuleChecks = 0;
};

// Plays every part and difficulty of a chart with the autoplayer; false and
// `why` when a note was not hit.
bool playChart(const Globals& g, const SongInfo& song, const Chart& chart, PlayTotals& totals, std::string& why);
void printPlayTotals(const PlayTotals& t);
