// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>

class Globals;

// GH3's gameplay tuning, read from the QB globals (scripts/guitar/
// guitar_tweaks.qb) [C data]; what each value does is in
// docs/FINDINGS.md "Gameplay". Times in seconds as the data has them.
enum class HealthMode { Normal, Battle, Boss };

struct Tuning {
    float checkTimeEarly = 0, checkTimeLate = 0;
    float hammerTimeEarly = 0, hammerTimeLate = 0;
    float splitLatePercent = 0;
    // GHWT drums (wave 12) [C data guitar_tweaks.qb drum_time_early / _late,
    // drum_tweaks.qb drum_kick_score_mult, drum_orange_cymbal_score_mult,
    // drum_star_power_grace_period (ms)]; defaults as GHWT has them.
    float drumTimeEarly = 0.1f, drumTimeLate = 0.08f;
    float drumKickScoreMult = 1.5f, drumOrangeCymbalScoreMult = 1.2f;
    // An accent: x drum_accent_score_mult when struck at velocity >=
    // drum_accent_hit_velocity_threshold [C data drum_tweaks.qb / guitar_tweaks.qb; 0x8213C638, 0x821201F8].
    float drumAccentScoreMult = 1.5f, drumAccentVelocity = 80;
    float drumStarPowerGraceMs = 250;
    // Metallica: the two cymbals' Star Power window (ms), a global known by
    // its key only (0x98c11bcb) [C 0x82127870, 0x82128300]; 50 as on the disc.
    float drumCymbalWindowMs = 50;
    float defaultHammerOnMeasureScale = 0;
    float strumBeforeForming = 0, formBeforeStrumming = 0, ignoreStrumsAfterHammers = 0;
    bool disallowToleranceStrums = false, clearHistoryOnHit = false;
    int xenonGemOffset = 0, xenonInputOffset = 0;  // ms
    float whammyShorten = 0, whammyCutoff = 0, whammyMinHoldPct = 0, whammyMinHoldMuteMs = 0, whammyMinHoldPctShort = 0;
    // health_change_{bad,good,star}[_battle|_boss]_{easy..expert}
    std::array<float, 4> healthBad{}, healthGood{}, healthStar{};
    std::array<float, 4> healthBadBattle{}, healthGoodBattle{}, healthBadBoss{}, healthGoodBoss{};
    // gh4: the drum and vocal rows of the same tables (wave 12) [C data].
    std::array<float, 4> drumHealthBad{}, drumHealthGood{}, drumHealthStar{}, vocalHealthBad{}, vocalHealthGood{};
    float healthPoorMedium = 0, healthMediumGood = 0, healthRedMulti = 0, healthGreenMulti = 0;
    float healthInvincibleEasy = 0, healthInvincibleMedium = 0, healthInvincibleMinimum = 0;
    float starPowerWhammyAdd = 0, starPowerWhammyAddCoop = 0, starPowerSequenceBonus = 0;
    float starPowerDrainRate = 0, starPowerDrainRateCoop = 0;
    int starPowerCoopTriggerMs = 0, starPowerTriggerFrames = 0;
    float starTiltThreshold = 0;

    // Reads every value; returns false (and logs the name) when one is missing.
    bool load(const Globals& g);
};
