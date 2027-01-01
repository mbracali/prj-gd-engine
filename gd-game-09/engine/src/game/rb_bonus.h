// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <string>
#include <vector>

#include "game/chart.h"
#include "game/player.h"
#include "game/rules.h"

// Rock Band's bonuses on top of a gem player's judge (GD09-019, wave 02),
// rendering-free (L17). It reads the player's events each frame:
//
// - Solos (pitch 103 spans [C RB 0x8249F990]): at the end of a solo, the
//   share of its gems hit picks scoring.dtb's (solo (guitar (awards
//   (percent bonus name) ...))) [C data]; the bonus is that award's points
//   per gem hit [I: the multiplication is not read in the XEX].
// - Drum fills (pitches 120..124 before the [coda] [C data]): player.dta's
//   enable_drum_fills runs {$this enable_fills 2400} once the energy reaches
//   half (and again at stop_deploy with half left) [C data]: a fill shows
//   when it starts at least kFillLeadMs after that [I: 2400 read as ms].
//   Every gem of a shown fill is freestyle (not judged, not drawn: modes.dta
//   dont_show_gems_in_fills), its last row too; after crash_fill_ready_hits
//   pad strikes in it the last row's gems come back as the crash, whose hit
//   deploys. Card C20, measured on the original's drums run (autoplay, no pad
//   strikes in fills): 14 of 15 fills shown (not the one 0.08 s after the
//   meter reached half), no deploy, 942 of 1195 gems in the streak, final
//   99,925 [captures].
// - The Big Rock Ending (the [coda] on, the 120..124 lanes): every hit
//   inside it adds (coda (point_rate 100)) to a pot, at most one per lane
//   per (max_mash_ms 1500) [I: the pot's maths]; the pot is banked when the
//   song's last gem after the coda is hit, else lost.
// - Stars: the score against the base score and star_thresholds.dtb's
//   (thresholds ...) [C data: the thresholds; I: one star per threshold
//   passed, the sixth the gold stars].
class RbBonus {
public:
    struct Notice {
        std::string text;  // what the HUD shows ("PERFECT SOLO!", "100%", "BIG ROCK ENDING!")
        float ms = 0;
    };
    RbBonus(Song& song, Part part, Difficulty difficulty, const Rules& rules);
    // One frame: the player's events (as App took them) at song time t.
    void update(Player& player, const std::vector<PlayerEvent>& events, float t);
    // A strike in the coda (any fret or pad, lane 0..4).
    void codaStrike(int lane, float t);
    int bonusTotal() const { return bonus_; }
    int solosDone() const { return solosDone_; }
    // A3-113: the solos' share hit, in whole percent, over the solos ended
    // so far (performance_awards.dta's {$my_player solo_percentage}: 100 =
    // Solo Legend, 95..99 Awesome Solo); -1 without one [I: over all the
    // song's solos together].
    int soloPercentage() const {
        long hits = 0, gems = 0;
        for (size_t i = 0; i < soloGems_.size() && int(i) < solosDone_; ++i) hits += soloHits_[i], gems += soloGems_[i];
        return gems > 0 ? int(100 * hits / gems) : -1;
    }
    // Audit 3 D1: the last solo's award token and bonus.
    const std::string& lastSoloToken() const { return lastSoloToken_; }
    int lastSoloPoints() const { return lastSoloPoints_; }
    int fillsShown() const { return fillsShown_; }
    int fillsDeployed() const { return fillsDeployed_; }
    int codaPot() const { return codaPot_; }
    bool codaBanked() const { return codaBanked_; }
    // The band's ending (RB 0x82440838) [C]: the band waits until every
    // member hit or blew the last coda gem; then all bank (0x8245B710) or
    // all lose (coda_blown, 0x8243FB28). setDeferCoda(true) leaves it to the band.
    void setDeferCoda(bool on) { deferCoda_ = on; }
    bool hasCoda() const { return codaMs_ >= 0 && codaLastGem_ >= 0; }
    bool codaResolved() const { return codaDone_; }
    bool codaHit() const { return codaHit_; }
    void bankCoda(Player& player, float t);
    void loseCoda(float t);
    bool inSolo(float t) const;
    // The current solo's share hit so far (-1 outside a solo).
    float soloShare(float t) const;
    bool inCoda(float t) const { return codaMs_ >= 0 && t >= codaMs_; }
    // The coda's lanes (A3): from the [coda] to the 120..124 notes' end.
    bool inCodaLanes(float t) const { return codaMs_ >= 0 && t >= codaMs_ && t <= lanesEndMs_; }
    float codaStartMs() const { return codaMs_; }
    float codaLanesEndMs() const { return lanesEndMs_; }
    bool codaLost() const { return codaLost_; }
    // The hidden gems' times (the autoplay's lane strikes, A6).
    const std::vector<float>& codaHiddenMs() const { return hiddenMs_; }
    // The lanes last struck (ms), for the track's lit lane.
    float codaLaneStruck(int lane) const { return lane >= 0 && lane < 5 ? laneLast_[lane] : -1e9f; }
    static bool breLegacy();
    void autoplayCoda(float t);
    bool fillActive(float t) const;
    // The shown fills' spans (ms), for the track's mash lanes.
    const std::vector<Span>& shownFills() const { return shownFills_; }
    // The lead player.dta's enable_fills gives (2400) [C data; I: ms].
    static constexpr float kFillLeadMs = 2400.0f;
    const std::vector<Notice>& notices() const { return notices_; }
    // Stars for `score` against the base score (0..6, 6 = gold).
    static int stars(const Rules& rules, int score, int baseScore);
    // RB's stars (RB 0x82435A00, 0x82435918) [C]: level i (1..7) needs score
    // >= band_thresholds[the band's instrument set][i] x base + bonus_thresholds[i]
    // x bonusBase, and the difficulty_thresholds' difficulty; 6 = gold.
    static int stars(const Rules& rules, int score, int baseScore, int bonusBase, std::vector<std::string> instruments, int difficulty);
    // The stars as the scoreboard shows them (card C16): the whole stars
    // above, plus the share of the way to the next threshold (the current
    // star's sweep.mnm; the original sweeps it [captures]).
    static float starProgress(const Rules& rules, int score, int baseScore, int bonusBase, std::vector<std::string> instruments, int difficulty);
    // The most solo bonus the chart can give (the stars' bonus base) [I: RB's bonus base may add the coda's].
    int soloBonusMax() const;

private:
    Chart& chart_;
    const Rules& rules_;
    Part part_;
    std::vector<int> soloHits_, soloGems_;
    size_t nextSolo_ = 0;
    int bonus_ = 0, solosDone_ = 0, fillsShown_ = 0, fillsDeployed_ = 0;
    // Fills.
    size_t nextFill_ = 0;
    int activeFill_ = -1, fillLastGem_ = -1, fillHits_ = 0;
    float fillsEnabledAt_ = -1;   // when enable_fills ran (-1: disabled)
    std::vector<int> fillCrash_;  // the active fill's last row (freestyle until the crash shows)
    std::vector<Span> shownFills_;
    bool wasActive_ = false;
    // The coda.
    float codaMs_ = -1;
    int codaPot_ = 0, codaLastGem_ = -1, codaFinalLast_ = -1;
    float lanesEndMs_ = -1;
    std::vector<float> hiddenMs_;
    size_t autoNext_ = 0;
    float autoLastMs_ = -1e30f;  // audit 3 batch 4: the autoplay's previous coda strike (frame rule)
    bool codaBanked_ = false, codaDone_ = false, codaHit_ = false, deferCoda_ = false, codaLost_ = false;
    float laneLast_[5] = {-1e9f, -1e9f, -1e9f, -1e9f, -1e9f};
    std::vector<Notice> notices_;
    std::string lastSoloToken_;
    int lastSoloPoints_ = 0;
};
