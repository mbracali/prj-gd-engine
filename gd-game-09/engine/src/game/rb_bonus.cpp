// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/rb_bonus.h"

#include <algorithm>
#include <cmath>

#include <SDL3/SDL.h>

namespace {

std::string upper(std::string s) {
    for (char& c : s) c = c == '_' ? ' ' : char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

RbBonus::RbBonus(Song& song, Part part, Difficulty difficulty, const Rules& rules)
    : chart_(song.charts[size_t(part)][size_t(difficulty)]), rules_(rules), part_(part) {
    soloHits_.assign(chart_.solos.size(), 0);
    soloGems_.assign(chart_.solos.size(), 0);
    for (const Gem& g : chart_.gems)
        if (g.solo >= 0 && size_t(g.solo) < soloGems_.size()) ++soloGems_[size_t(g.solo)];
    if (song.codaTick >= 0) {
        codaMs_ = float(song.tempo.tickToMs(uint32_t(song.codaTick)));
        // The ending's last gem: the first gem after the coda's lanes end
        // (the final chord) [I].
        float lanesEnd = codaMs_;
        for (const Span& f : chart_.fills)
            if (f.startMs >= codaMs_ - 1) lanesEnd = std::max(lanesEnd, f.endMs);
        for (size_t i = 0; i < chart_.gems.size(); ++i)
            if (chart_.gems[i].ms >= lanesEnd - 1) {
                codaLastGem_ = int(i);
                break;
            }
        if (lanesEnd <= codaMs_) codaMs_ = -1;  // a [coda] without ending lanes: no Big Rock Ending
        lanesEndMs_ = lanesEnd;
        // Audit 3 A2 (A3-056): modes.dta dont_show_gems_in_fills TRUE: the
        // gems from the [coda] tick (that one included) to the lanes' end are
        // not shown and not judged (players 0x80, as a shown drum fill's);
        // only the final gems after the lanes are played. A5: the coda
        // resolves on every final gem (the last gem of the track), all hit
        // = success. GD09_BRE_LEGACY=1: the gems stay, the first final gem
        // alone decides.
        if (codaMs_ >= 0 && !breLegacy()) {
            for (size_t i = 0; i < chart_.gems.size(); ++i) {
                Gem& g = chart_.gems[i];
                if (g.ms >= codaMs_ - 0.5f && g.ms < lanesEnd - 1) {
                    if (g.players != 0x80) hiddenMs_.push_back(g.ms);
                    g.players = 0x80;
                }
            }
            if (codaLastGem_ >= 0) codaFinalLast_ = int(chart_.gems.size()) - 1;
        }
        if (static const bool log = SDL_getenv("GD09_SCORELOG") != nullptr; log)
            SDL_Log("coda: tick %d at %.0f ms, lanes end %.0f, final gems %d..%d, %d hidden", song.codaTick, double(codaMs_), double(lanesEnd), codaLastGem_,
                    codaFinalLast_, int(hiddenMs_.size()));
    }
}

// The autoplay in the coda (audit 3 A6): the original's autoplay strikes
// the green lane on every game frame from the [coda] on (the green lane
// lit in every capture frame; the counter climbs by 8 about every 83 ms,
// 158 at 228.87 .. 849 at 236.14, Pretend We're Dead Expert guitar, so
// the emulator ran the game at ~12 frames a second). Ours strikes green
// every kAutoCodaStepMs over the lanes (the emulator's step; on hardware
// the same rule at 60 fps would give 1 a strike) [I: the step measured].
void RbBonus::autoplayCoda(float t) {
    if (codaMs_ < 0) return;
    // Audit 3 batch 4 (rules3 1.3): the frame rule: inside the coda's lanes,
    // strike lane 0 when this frame's time is more than 80 ms after the
    // previous autoplay strike (at most one a frame), scoring the real gap
    // (60 fps: every 5th frame, 83.3 ms, 8 a strike; 30 fps: 100 ms, 10).
    // GD09_CODAAUTO_LEGACY=1: the fixed 83.33 ms grid.
    static const bool gridLegacy = [] { const char* e = SDL_getenv("GD09_CODAAUTO_LEGACY"); return e && *e && *e != '0'; }();
    if (!gridLegacy) {
        if (t < codaMs_ || t > lanesEndMs_) return;
        if (t - autoLastMs_ > 80.0f) {
            codaStrike(0, t);
            autoLastMs_ = t;
        }
        return;
    }
    constexpr float kAutoCodaStepMs = 1000.0f / 12.0f;
    for (;;) {
        const float at = codaMs_ + float(autoNext_) * kAutoCodaStepMs;
        if (at > t || at > lanesEndMs_) break;
        codaStrike(0, at);
        ++autoNext_;
    }
}

bool RbBonus::breLegacy() {
    static const bool legacy = SDL_getenv("GD09_BRE_LEGACY") != nullptr;
    return legacy;
}

bool RbBonus::inSolo(float t) const {
    for (const Span& s : chart_.solos)
        if (t >= s.startMs && t <= s.endMs) return true;
    return false;
}

float RbBonus::soloShare(float t) const {
    for (size_t i = 0; i < chart_.solos.size(); ++i) {
        const Span& s = chart_.solos[i];
        if (t >= s.startMs && t <= s.endMs) return soloGems_[i] ? float(soloHits_[i]) / float(soloGems_[i]) : 0.0f;
    }
    return -1;
}

bool RbBonus::fillActive(float t) const {
    return activeFill_ >= 0 && t >= chart_.fills[size_t(activeFill_)].startMs && t <= chart_.fills[size_t(activeFill_)].endMs + 200;
}

void RbBonus::codaStrike(int lane, float t) {
    // A pad hit in a shown fill (the drum watcher's freestyle count, RB 0x824C1370) [C].
    if (fillActive(t) && fillLastGem_ >= 0 && t < chart_.gems[size_t(fillLastGem_)].ms - 100.0f) {
        // After crash_fill_ready_hits strikes the crash shows (the fill's
        // last row comes back as gems to hit; set_drum_fill_complete.trig).
        if (++fillHits_ == rules_.solo.starPower.crashFillReadyHits)
            for (int k : fillCrash_) chart_.gems[size_t(k)].players = 0;
    }
    if (!inCoda(t) || codaDone_ || lane < 0 || lane > 4) return;
    if (codaLastGem_ >= 0 && t >= chart_.gems[size_t(codaLastGem_)].ms - 200) return;  // the final chord is judged
    // RB 0x8245EF20 [C]: each strike adds trunc(min(now - the lane's last
    // strike, max_mash_ms) x point_rate / 1000): 100 points a second a lane.
    // Audit 3 A4: a lane's first strike counts from "long ago" (the full
    // 150, measured); GD09_BRE_LEGACY=1: from the [coda].
    const float since = std::min(t - (breLegacy() ? std::max(laneLast_[lane], codaMs_) : laneLast_[lane]), float(rules_.rb.codaMaxMashMs));
    laneLast_[lane] = t;
    codaPot_ += int(std::max(0.0f, since) * float(rules_.rb.codaPointRate) * 0.001f);
}

void RbBonus::update(Player& player, const std::vector<PlayerEvent>& events, float t) {
    for (const PlayerEvent& e : events) {
        if (e.kind != PlayerEvent::Kind::Hit || e.gem < 0 || size_t(e.gem) >= chart_.gems.size()) continue;
        const Gem& g = chart_.gems[size_t(e.gem)];
        if (g.solo >= 0 && size_t(g.solo) < soloHits_.size()) ++soloHits_[size_t(g.solo)];
        // The crash deploys once crash_fill_ready_hits fill notes were hit
        // before it (RB 0x824C1530 -> 0x8245EDD0) [C; the off-by-one: I].
        if (activeFill_ >= 0 && std::find(fillCrash_.begin(), fillCrash_.end(), e.gem) != fillCrash_.end() && fillHits_ >= rules_.solo.starPower.crashFillReadyHits) {
            // The fill's crash: Overdrive deployed.
            player.starPowerButton(t);
            player.starPowerEngage(false, t);
            ++fillsDeployed_;
            notices_.push_back({"OVERDRIVE!", t});
        }
        if (codaMs_ >= 0 && !codaDone_ && e.gem == codaLastGem_ && codaFinalLast_ < 0) {
            codaDone_ = codaHit_ = true;
            if (!deferCoda_) bankCoda(player, t);
        }
    }
    // A5: success once every final gem is hit; a final gem passed unhit
    // blows it (the counter drops to 0 at that moment, measured).
    if (codaMs_ >= 0 && !codaDone_ && codaLastGem_ >= 0 && codaFinalLast_ >= 0) {
        bool all = true, blown = false;
        for (int i = codaLastGem_; i <= codaFinalLast_; ++i) {
            if (!player.owned(i) || player.gemHit(i)) continue;
            all = false;
            if (t > chart_.gems[size_t(i)].ms + 150) blown = true;  // past the hit window [I: the watcher's slop]
        }
        if (all) {
            codaDone_ = codaHit_ = true;
            if (!deferCoda_) bankCoda(player, t);
        } else if (blown) {
            codaDone_ = true;
            if (!deferCoda_) loseCoda(t);
        }
    }
    // A missed final chord loses the pot.
    if (codaMs_ >= 0 && !codaDone_ && codaLastGem_ >= 0 && codaFinalLast_ < 0) {
        const Gem& last = chart_.gems[size_t(codaLastGem_)];
        if (t > last.ms + 250 && !player.gemHit(codaLastGem_)) {
            codaDone_ = true;
            notices_.push_back({"ENDING MISSED", t});
        }
    }
    // Solos end: the award.
    // At the solo's end (RB 0x8245F268): truncate(hit x 100 / total), the
    // highest award at or below it (0x82435BD0), bonus x the solo's gems
    // (0x8245DF78) [C].
    while (nextSolo_ < chart_.solos.size() && chart_.solos[nextSolo_].endMs < t) {
        const size_t i = nextSolo_++;
        if (!soloGems_[i]) continue;
        const int pct = int(std::floor(100.0f * float(soloHits_[i]) / float(soloGems_[i])));
        const RbScoring::Award* award = nullptr;
        for (const RbScoring::Award& a : rules_.rb.guitarSolo)
            if (pct >= a.percent) award = &a;
        const int points = award ? award->bonus * soloGems_[i] : 0;
        player.addBonus(points);
        bonus_ += points;
        lastSoloToken_ = award ? award->name : std::string(), lastSoloPoints_ = points;
        ++solosDone_;
        notices_.push_back({std::to_string(pct) + "% " + (award ? upper(award->name) : std::string("SOLO")) + (points ? " +" + std::to_string(points) : ""), t});
    }
    // Drum fills (card C20): enable_fills runs when the energy reaches half
    // (and at stop_deploy with half left), deploying disables them; a fill
    // shows when it starts kFillLeadMs or more after enable_fills.
    if (part_ == Part::Drums) {
        const bool active = player.starPowerActive();
        if (active) fillsEnabledAt_ = -1;
        else if (fillsEnabledAt_ < 0 && player.starPowerReady()) fillsEnabledAt_ = t;
        wasActive_ = active;
        while (nextFill_ < chart_.fills.size() && chart_.fills[nextFill_].startMs - kFillLeadMs <= t) {
            const size_t i = nextFill_++;
            const Span& f = chart_.fills[i];
            if (codaMs_ >= 0 && f.startMs >= codaMs_ - 1) continue;
            if (fillsEnabledAt_ < 0 || fillsEnabledAt_ + kFillLeadMs > f.startMs + 0.5f) continue;
            // Freestyle: every gem of the fill, its last row until the crash shows.
            activeFill_ = int(i), fillLastGem_ = -1, fillHits_ = 0;
            fillCrash_.clear();
            for (size_t k = 0; k < chart_.gems.size(); ++k)
                if (chart_.gems[k].ms >= f.startMs - 1 && chart_.gems[k].ms <= f.endMs + 1) fillLastGem_ = int(k);
            for (size_t k = 0; k < chart_.gems.size(); ++k) {
                Gem& g = chart_.gems[k];
                if (g.ms < f.startMs - 1 || g.ms > f.endMs + 1 || player.gemHit(int(k))) continue;
                g.players = 0x80;
                if (fillLastGem_ >= 0 && std::fabs(g.ms - chart_.gems[size_t(fillLastGem_)].ms) < 0.5f) fillCrash_.push_back(int(k));
            }
            shownFills_.push_back(f);
            ++fillsShown_;
        }
        if (activeFill_ >= 0 && t > chart_.fills[size_t(activeFill_)].endMs + 300) activeFill_ = -1, fillLastGem_ = -1, fillCrash_.clear();
    }
}

int RbBonus::stars(const Rules& rules, int score, int baseScore) {
    if (baseScore <= 0) return 0;
    const float r = float(score) / float(baseScore);
    int n = 0;
    for (float th : rules.rb.starThresholds)
        if (r >= th) ++n;
    return std::min(n, 6);
}

int RbBonus::soloBonusMax() const {
    int top = 0;
    for (const RbScoring::Award& a : rules_.rb.guitarSolo) top = std::max(top, a.bonus);
    int n = 0;
    for (int g : soloGems_) n += g;
    return top * n;
}

int RbBonus::stars(const Rules& rules, int score, int baseScore, int bonusBase, std::vector<std::string> instruments, int difficulty) {
    if (baseScore <= 0) return 0;
    std::sort(instruments.begin(), instruments.end());
    const std::vector<float>* th = nullptr;
    for (const auto& [who, v] : rules.rb.bandStarThresholds) {
        std::vector<std::string> w = who;
        std::sort(w.begin(), w.end());
        if (w == instruments) th = &v;
    }
    if (!th) return stars(rules, score, baseScore);
    int n = 0;
    for (size_t i = 0; i < th->size(); ++i) {
        const float bonus = i < rules.rb.bonusStarThresholds.size() ? rules.rb.bonusStarThresholds[i] : 0.0f;
        if (float(score) < (*th)[i] * float(baseScore) + bonus * float(bonusBase)) break;
        if (i < rules.rb.difficultyStarThresholds.size() && difficulty < rules.rb.difficultyStarThresholds[i]) break;
        n = int(i) + 1;
    }
    return std::min(n, 6);
}

float RbBonus::starProgress(const Rules& rules, int score, int baseScore, int bonusBase, std::vector<std::string> instruments, int difficulty) {
    const int n = stars(rules, score, baseScore, bonusBase, instruments, difficulty);
    if (baseScore <= 0 || n >= 5) return float(n);
    std::sort(instruments.begin(), instruments.end());
    const std::vector<float>* th = nullptr;
    for (const auto& [who, v] : rules.rb.bandStarThresholds) {
        std::vector<std::string> w = who;
        std::sort(w.begin(), w.end());
        if (w == instruments) th = &v;
    }
    const std::vector<float>& t = th ? *th : rules.rb.starThresholds;
    auto need = [&](int i) {  // the score star i + 1 needs
        if (i < 0) return 0.0f;
        if (size_t(i) >= t.size()) return -1.0f;
        const float bonus = th && size_t(i) < rules.rb.bonusStarThresholds.size() ? rules.rb.bonusStarThresholds[size_t(i)] : 0.0f;
        return t[size_t(i)] * float(baseScore) + bonus * float(bonusBase);
    };
    const float lo = need(n - 1), hi = need(n);
    if (hi <= lo) return float(n);
    return float(n) + std::clamp((float(score) - lo) / (hi - lo), 0.0f, 0.999f);
}

void RbBonus::bankCoda(Player& player, float t) {
    if (codaBanked_) return;
    codaBanked_ = true;
    player.addBonus(codaPot_);
    bonus_ += codaPot_;
    notices_.push_back({"BIG ROCK ENDING! +" + std::to_string(codaPot_), t});
}

void RbBonus::loseCoda(float t) {
    if (codaBanked_ || codaLost_) return;
    codaLost_ = true;
    if (!breLegacy()) codaPot_ = 0;  // A5: every player's coda points become 0
    notices_.push_back({"ENDING BLOWN", t});
}
