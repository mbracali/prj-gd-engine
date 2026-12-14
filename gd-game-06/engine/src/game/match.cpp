// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "game/match.h"

#include <algorithm>
#include <cmath>

#include "data/qbkey.h"
#include "script/globals.h"

// The rules are docs/modes.md's, each with its source there.
namespace {

uint32_t K(const char* s) { return qbkey::key(s); }
const char* const kDiffKey[4] = {"easy", "medium", "hard", "expert"};

float numField(const Globals& g, const qb::Struct& st, const char* name, float fallback) {
    const qb::Value* v = g.field(st, K(name));
    if (v) v = g.resolve(*v);
    return v && (v->type == qb::Type::Int || v->type == qb::Type::Float) ? v->number() : fallback;
}

// A per-difficulty struct {easy = .. expert = ..}.
std::array<float, 4> perDiff(const Globals& g, const qb::Struct& st, const char* name) {
    std::array<float, 4> out{};
    const qb::Value* v = g.field(st, K(name));
    if (v) v = g.resolve(*v);
    if (v && v->st)
        for (int d = 0; d < 4; ++d) out[size_t(d)] = numField(g, *v->st, kDiffKey[d], 0);
    return out;
}

}  // namespace

const char* gameModeName(GameMode m) {
    switch (m) {
    case GameMode::Solo: return "solo";
    case GameMode::Coop: return "co-op";
    case GameMode::FaceOff: return "face-off";
    case GameMode::ProFaceOff: return "pro face-off";
    case GameMode::Battle: return "battle";
    case GameMode::Boss: return "boss battle";
    }
    return "?";
}

GameMode gameModeFromKey(uint32_t m, bool boss) {
    if (boss) return GameMode::Boss;
    // Co-op (gameplay-notes-r2.md B3): p2_quickplay = the local multiplayer
    // menu's co-op (setup_coop_quickplay), p2_career = co-op career, p2_coop =
    // online / debug only (MatchSetup::coopNetworkDeploy). The disc's game_mode_names:
    // p1_career, p1_quickplay, p2_quickplay, p2_faceoff, p2_pro_faceoff,
    // p2_battle, p2_coop; besides p2_career, p1_training, training and
    // tutorial are compared in the scripts. p1_* / training / tutorial: one player.
    if (m == K("p2_career") || m == K("p2_coop") || m == K("p2_quickplay")) return GameMode::Coop;
    if (m == K("p2_faceoff")) return GameMode::FaceOff;
    if (m == K("p2_pro_faceoff")) return GameMode::ProFaceOff;
    if (m == K("p2_battle")) return GameMode::Battle;
    return GameMode::Solo;
}

bool BattleData::load(const Globals& g) {
    powerups.clear();
    const qb::Value* a = g.find(K("battlemode_powerups"));
    if (!a || a->type != qb::Type::Array || !a->arr) return false;
    for (const qb::Value& e : a->arr->values) {
        if (!e.st) continue;
        BattlePowerup p;
        if (const qb::Value* v = g.field(*e.st, K("name"))) p.name = v->key;
        if (const qb::Value* v = g.field(*e.st, K("name_text"))) p.text = v->str;
        if (const qb::Value* v = g.field(*e.st, K("alt_name_text"))) p.altText = v->str;
        if (const qb::Value* v = g.field(*e.st, K("card_texture"))) p.cardTexture = v->key;
        p.weight = int(numField(g, *e.st, "weight", 0));
        p.weightLow = int(numField(g, *e.st, "weight_low", 0));
        p.weightLosing = int(numField(g, *e.st, "weight_losing", 0));
        p.drainMs = int(numField(g, *e.st, "drain_time", 5000));
        p.immediate = numField(g, *e.st, "immediate", 0) != 0;
        p.noAiDamage = numField(g, *e.st, "no_ai_damage", 0) != 0;
        p.fireBolt = numField(g, *e.st, "fire_bolt", 0) != 0;
        for (int d = 0; d < 4; ++d) {
            const std::string dn = kDiffKey[d];
            p.flicker[size_t(d)] = int(numField(g, *e.st, (dn + "_flicker").c_str(), float(p.flicker[size_t(d)])));
            p.repair[size_t(d)] = int(numField(g, *e.st, (dn + "_repair").c_str(), 0));
            p.killRate[size_t(d)] = numField(g, *e.st, (dn + "_kill_rate").c_str(), p.killRate[size_t(d)]);
        }
        powerups.push_back(p);
    }
    for (int d = 0; d < 4; ++d)
        drainOffset[size_t(d)] = int(qbNumber(g, K(("battle_" + std::string(kDiffKey[d]) + "_drain_offset").c_str()), float(drainOffset[size_t(d)])));
    maxCards = std::max(1, qbInt(g, K("max_num_powerups"), 3));
    return powerups.size() == size_t(kAttacks);
}

bool BattleData::loadBoss(const Globals& g, uint32_t key, BossProps& out) const {
    const qb::Value* v = g.find(key);
    if (!v || !v->st) return false;
    out = BossProps{};
    out.key = key;
    if (const qb::Value* n = g.field(*v->st, K("character_name"))) out.name = n->str;
    out.gain = perDiff(g, *v->st, "gainpernote");
    out.loss = perDiff(g, *v->st, "losspernote");
    out.powerUpMissed = perDiff(g, *v->st, "PowerUpMissedNote");
    out.whammySpeed = perDiff(g, *v->st, "WhammySpeed");
    out.brokenSpeed = perDiff(g, *v->st, "BrokenStringSpeed");
    out.brokenMissed = perDiff(g, *v->st, "BrokenStringMissedNote");
    if (const qb::Value* p = g.field(*v->st, K("PowerUps")); p && p->arr)
        for (const qb::Value& k : p->arr->values)
            for (size_t i = 0; i < powerups.size(); ++i)
                if (powerups[i].name == k.key) out.powerUps.push_back(int(i));
    return true;
}

Match::Match() = default;

float invinciblePercent(const MatchSetup& setup, const Tuning& tuning, int diffP1, int diffP2, int player) {
    // 0 first, for every player in every mode; then only these get time.
    switch (setup.mode) {
    case GameMode::Solo: {
        // p1_quickplay / p1_career: the player's own difficulty; none in
        // training, tutorial or sudden death.
        if (setup.training || setup.suddenDeath) return 0;
        const int d = player == 0 ? diffP1 : diffP2;
        return d == 0 ? tuning.healthInvincibleEasy : d == 1 ? tuning.healthInvincibleMedium : 0;
    }
    case GameMode::Coop:
        // p2_coop / p2_quickplay: one shared value from both difficulties
        // (both easy 20 %, both at most medium 10 %); p2_career: none.
        if (setup.coopCareer) return 0;
        return (diffP1 == 0 && diffP2 == 0) ? tuning.healthInvincibleEasy
               : (diffP1 <= 1 && diffP2 <= 1) ? tuning.healthInvincibleMedium
                                              : 0;
    case GameMode::FaceOff:
    case GameMode::ProFaceOff:
    case GameMode::Battle:
    case GameMode::Boss: return 0;  // face-off, pro face-off, battle, a boss battle: none
    }
    return 0;
}
Match::~Match() = default;

double gemLeadMs(const Globals* g, int difficulty, bool twoPlayers, double lagCalibration, std::optional<double> gemOffsetMs) {
    // A note's gems are made when song time + T reaches its time (gameplay-
    // notes-r2.md G-23 follow-up 2): T = (scroll_time - destroy_time) x 1000
    // + the gem offset. scroll_time: the difficulty's, x p2_scroll_time_factor
    // with two players, x the Hyperspeed cheat's scale.
    static const char* const kDiff[4] = {"easy", "medium", "hard", "expert"};
    static constexpr float kDefault[4] = {3.5f, 3.0f, 2.75f, 2.5f};
    static constexpr float kHyper[5] = {0.88f, 0.83f, 0.78f, 0.73f, 0.68f};
    const int d = std::clamp(difficulty, 0, 3);
    auto num = [&](const char* name, float def) {
        const qb::Value* v = g ? g->find(qbkey::key(name)) : nullptr;
        return v && (v->type == qb::Type::Float || v->type == qb::Type::Int) ? v->number() : def;
    };
    float scroll = kDefault[d];
    if (const qb::Value* props = g ? g->find(qbkey::key("difficulty_list_props")) : nullptr; props && props->st)
        if (const qb::Value* dv = g->field(*props->st, qbkey::key(kDiff[d])); dv && dv->st)
            if (const qb::Value* sv = dv->st->find(qbkey::key("scroll_time"))) scroll = sv->number();
    if (twoPlayers) scroll *= num("p2_scroll_time_factor", 0.8f);
    if (const int level = int(num("Cheat_Hyperspeed", -1)); level >= 1 && level <= 5) scroll *= kHyper[level - 1];
    // gem_scroller's gem_offset (Round 23): time_gem_offset (on the 360
    // default_gem_offset = xenon_gem_offset -66 + the song's), plus, with a
    // calibration value c > 999, video - audio (video = c mod 1000, at most
    // 250 - audio; audio = trunc(c / 1000) - 1); otherwise unchanged.
    double offset = gemOffsetMs ? *gemOffsetMs : double(num("time_gem_offset", 0.0f));
    if (lagCalibration > 999) {
        const int c = int(lagCalibration);
        const int audio = c / 1000 - 1;
        const int video = std::min(c % 1000, 250 - audio);
        offset += video - audio;
    }
    return double((scroll - num("destroy_time", 1.0f)) * 1000.0f) + offset;
}

double platformGemOffset(const Globals* g, const Tuning& tuning, int songGemOffset, bool slowedTraining) {
    double off = double(tuning.xenonGemOffset) + songGemOffset;
    if (slowedTraining) {
        const qb::Value* v = g ? g->find(qbkey::key("xenon_practice_mode_geminput_offset")) : nullptr;
        off += v && (v->type == qb::Type::Float || v->type == qb::Type::Int) ? double(v->number()) : 53.0;
    }
    return off;
}

bool Match::start(const Chart& chart, const Tuning& tuning, const Globals* g, const MatchSetup& setup, uint32_t bossProps, std::string& err) {
    setup_ = setup;
    tuning_ = &tuning;
    // points_per_note / points_per_note_per_beat for the global
    // current_difficulty (player 1's): CalcSongScoreInfo reads them so
    // (gameplay-notes-r2.md Round 14).
    {
        static const char* const kDiff[4] = {"easy", "medium", "hard", "expert"};
        const uint32_t dk = qbkey::key(kDiff[std::clamp(setup.difficulty[0], 0, 3)]);
        auto byDiff = [&](const char* name, float def) {
            const qb::Value* v = g ? g->find(qbkey::key(name)) : nullptr;
            const qb::Value* f = v && v->st ? g->field(*v->st, dk) : nullptr;
            return f && (f->type == qb::Type::Float || f->type == qb::Type::Int) ? f->number() : def;
        };
        simPpn_ = byDiff("points_per_note", 50.0f), simPpnpb_ = byDiff("points_per_note_per_beat", 25.0f);
    }
    rng_.seed(setup.seed);
    n_ = setup.mode == GameMode::Solo ? 1 : 2;
    const bool battle = setup.mode == GameMode::Battle || setup.mode == GameMode::Boss;
    if (battle) {
        if (!g || !data_.load(*g)) {
            err = "the battle tables (battlemode_powerups) are missing";
            return false;
        }
        if (setup.mode == GameMode::Boss && !data_.loadBoss(*g, bossProps, boss_)) {
            err = "the boss props " + qbkey::name(bossProps) + " are missing";
            return false;
        }
    }
    for (int i = 0; i < n_; ++i) {
        Side& s = sides_[size_t(i)];
        s.diff = s.curDiff = std::clamp(setup.difficulty[size_t(i)], 0, 3);
        Part part = setup.part[size_t(i)];
        // Co-op on a song with use_coop_notetracks: the co-op parts [C setup_gemarrays].
        if (setup.mode == GameMode::Coop && setup.useCoopTracks) part = part == Part::Rhythm ? Part::RhythmCoop : Part::GuitarCoop;
        if (setup.mode == GameMode::Boss) part = i == 0 ? Part::Guitar : Part::Rhythm;  // bossbattle_init [C]
        if (chart.parts[size_t(part)].notes[size_t(s.diff)].empty() && (part == Part::GuitarCoop || part == Part::RhythmCoop))
            part = part == Part::GuitarCoop ? Part::Guitar : Part::Rhythm;
        if (battle) {
            // Every difficulty's chart, read by the fill as GH3's steppers do (Difficulty Up) [C gem_iterator].
            s.incremental = true;
            int offset = 0;
            s.live = NoteTrack{};
            for (int d = 0; d < 4; ++d) {
                s.src[size_t(d)] = buildTrack(chart, part, d, tuning, setup.hopoScale, true);
                s.phraseOffset[size_t(d)] = offset;
                offset += int(s.src[size_t(d)].phrases.size());
                for (const ChartPhrase& p : s.src[size_t(d)].phrases) s.live.phrases.push_back(p);
            }
            const NoteTrack& base = s.src[size_t(s.diff)];
            s.live.fretbars = base.fretbars, s.live.timesig = base.timesig, s.live.firstBeatMs = base.firstBeatMs;
            s.live.notes.reserve(base.notes.size() * 2);
            s.battle.phraseCard.assign(s.live.phrases.size(), -1);
            scoreInfo(s, base);
            s.phraseCount = int(base.phrases.size());
            if (!base.notes.empty()) lastNoteEnd_ = std::max(lastNoteEnd_, double(base.notes.back().time + base.notes.back().length));
        } else {
            s.live = buildTrack(chart, part, s.diff, tuning, setup.hopoScale);
            if (setup.mode == GameMode::FaceOff) s.live = faceOffTrack(s.live, i == 0 ? chart.faceOffP1 : chart.faceOffP2);
            scoreInfo(s, s.live);
            int last = -1;
            for (const TrackNote& n : s.live.notes)
                if (n.phrase >= 0 && n.phrase != last) last = n.phrase, ++s.phraseCount;
            if (!s.live.notes.empty()) lastNoteEnd_ = std::max(lastNoteEnd_, double(s.live.notes.back().time + s.live.notes.back().length));
        }
        if (s.live.notes.empty() && !s.incremental && setup.mode != GameMode::FaceOff) {
            err = std::string(partName(part)) + " " + difficultyName(s.diff) + " has no notes";
            return false;
        }
        s.player = std::make_unique<Player>(s.live, tuning, s.diff, setup.noFail && !(setup.mode == GameMode::Boss && i == 1),
                                            setup.inputOffsetMs);
        // scroll_time x p2_scroll_time_factor with 2 players (boss included)
        // or during end credits (difficulty_setup, Round 24 (c)).
        s.player->setGemLeadMs(gemLeadMs(g, s.diff, n_ > 1 || setup.endCredits, setup.lagCalibration, setup.gemOffsetMs));
        if (s.incremental) s.player->setPhraseRange(size_t(s.phraseOffset[size_t(s.diff)]), s.src[size_t(s.diff)].phrases.size());
    }
    // The rules per mode.
    for (int i = 0; i < n_; ++i) {
        Side& s = sides_[size_t(i)];
        PlayerRules r;
        switch (setup.mode) {
        case GameMode::Solo: break;
        case GameMode::Coop: {
            r.coop = true, r.negativeHealth = true, r.canFail = false;  // the Match fails on the average
            r.coopWhammyAdd = !setup.coopCareer;
            break;
        }
        case GameMode::FaceOff:
        case GameMode::ProFaceOff:
            r.canFail = false;
            break;
        case GameMode::Battle:
            r.health = HealthMode::Battle, r.starPower = false;
            break;
        case GameMode::Boss:
            r.starPower = false;
            if (i == 0) {
                r.health = HealthMode::Boss;
            } else {
                // The boss: its props by current_difficulty (player 1's) x 0.02 [C 0x8210F6A0].
                const size_t d = size_t(sides_[0].diff);
                r.boss = true, r.bossGain = boss_.gain[d] * 0.02f, r.bossLoss = boss_.loss[d] * 0.02f;
                s.bot = true;
            }
            break;
        }
        // Face-off's score scale (gameplay-notes-r2.md Round 14): h =
        // f32(f32(s2 + s1) x 0.5), scale = f32(h / s_own), each sim_bot_score
        // a float32; p2_faceoff and p2_pro_faceoff.
        if ((setup.mode == GameMode::FaceOff || setup.mode == GameMode::ProFaceOff) && s.simBotScore > 0) {
            const float h = float(float(float(sides_[1].simBotScore) + float(sides_[0].simBotScore)) * 0.5f);
            r.scoreScale = h / float(s.simBotScore);
        }
        r.endCredits = setup.endCredits;
        // The invincible time (calc_health_invincible_time, Round 21).
        r.invinciblePct = invinciblePercent(setup, tuning, sides_[0].diff, n_ > 1 ? sides_[1].diff : sides_[0].diff, i);
        s.player->setRules(r);
        s.player->setSongLengthMs(SongEnd::endTimeMs(chart, setup.useCoopTracks));
        if (setup.mode == GameMode::Battle) s.player->setHealth(setup.startHealth[size_t(i)]);
        if (setup.mode == GameMode::Coop) s.player->setPartner(sides_[size_t(1 - i)].player.get());
        if (setup.autoplay[size_t(i)] && !s.bot) {
            s.autoplay = std::make_unique<Autoplay>(s.live, true);
            if (i == 1 && Autoplay::missEveryP2() >= 0) s.autoplay->setMissEvery(Autoplay::missEveryP2());
        }
    }
    for (int i = 0; i < n_; ++i) sides_[size_t(i)].player->setSongLengthMs(SongEnd::endTimeMs(chart, setup.useCoopTracks)), sides_[size_t(i)].player->setSpeed(setup.speed);
    if (setup.mode == GameMode::Boss)
        for (const Chart::TimedScript& t : chart.scripts)
            if (t.script == K("boss_battle_begin_deathlick") && t.time >= setup.startMs) deathLickAt_ = t.time;
    // A mid-song start: the notes before it are not in play (the fill starts
    // there; the judge and autoplay skip them) [C gem_iterator starttime].
    if (setup.startMs > 0)
        for (int i = 0; i < n_; ++i) {
            Side& s = sides_[size_t(i)];
            if (s.incremental) s.filledTo = setup.startMs - 0.5;
            else s.player->startAt(setup.startMs);
            if (s.autoplay) s.autoplay->skipTo(setup.startMs);
        }
    return true;
}

void Match::scoreInfo(Side& s, const NoteTrack& t) const {
    // CalcSongScoreInfo (gameplay-notes-r2.md Round 14). base_score as
    // measured (G-30, MATCH.md): 50 x gems + each note's baseSustainPoints.
    s.baseScore = baseScore(t);
    // sim_bot_score, float32 throughout: the notes counted (face-off: the
    // player's own sections, the track already filtered; time >= the start
    // time), the multiplier by the counted note's number (1-9 x1, 10-19 x2,
    // 20-29 x3, then x4); each gem f32(ppn x mult + sim); a sustain (L > 0.5
    // x the first spacing and L > that x whammy_shorten) its fractional
    // beats of the full length over the fret-bar grid, each piece
    // f32(f32(piece / spacing) x ppnpb + acc), rounded half up once, then
    // f32(points x mult + sim).
    const float first = float(t.firstBeatMs);
    const float shorten = tuning_ ? tuning_->whammyShorten : 0.25f;
    const auto& fb = t.fretbars;
    float sim = 0;
    int c = 0;
    for (const TrackNote& n : t.notes) {
        if (double(n.time) < setup_.startMs) continue;
        ++c;
        const float mult = c < 10 ? 1.0f : c < 20 ? 2.0f : c < 30 ? 3.0f : 4.0f;
        for (int g = 0; g < n.fretCount(); ++g) sim = std::fma(simPpn_, mult, sim);
        const float L = float(n.length);
        if (L > 0.5f * first && L - first * shorten > 0 && fb.size() >= 2) {
            size_t i = 0;
            while (i + 1 < fb.size() && fb[i + 1] <= n.time) ++i;
            float acc = 0;
            double rem = n.length, pos = n.time;
            while (rem > 0 && i + 1 < fb.size()) {
                const double piece = std::min(double(fb[i + 1]) - pos, rem);
                const float q = float(piece) / float(fb[i + 1] - fb[i]);
                acc = std::fma(q, simPpnpb_, acc);
                rem -= piece, pos = fb[i + 1], ++i;
            }
            const int points = int(acc + 0.5f);
            sim = std::fma(float(points), mult, sim);
        }
    }
    s.simBotScore = sim;
    s.maxNotes = int(t.notes.size());
}

double Match::baseScore(const NoteTrack& t) {
    long long b = 0;
    for (const TrackNote& n : t.notes) b += 50LL * n.fretCount() + n.baseSustainPoints;
    return double(b);
}

int Match::stars(double score, double baseScore) {
    // G-29, the disc's song-won script: both compares >=, the 2.8 factor the
    // float32 2.79999995; score and base_score as the script's floats.
    const float sc = float(score), base = float(baseScore);
    if (sc >= 2.79999995f * base) return 5;
    if (sc >= 2.0f * base) return 4;
    return 3;
}

uint8_t Match::doubled(uint8_t f, int diff) const {
    // Double Notes: a fret added per GH3's table, by the victim's difficulty [C 0x82104970-0x82104AF4].
    enum : uint8_t { G = 1, R = 2, Y = 4, B = 8, O = 16 };
    const bool easy = diff == 0, medium = diff == 1;
    switch (f) {
    case G: return G | R;
    case R: return R | Y;
    case Y: return easy ? (R | Y) : (Y | B);
    case B: return easy ? B : medium ? (Y | B) : (B | O);
    case O: return (easy || medium) ? O : (Y | O);
    case G | R: return G | R | Y;
    case G | Y: return easy ? (G | R | Y) : (G | Y | B);
    case R | Y: return easy ? (G | R | Y) : (R | Y | B);
    case G | B: return G | R | B;
    case R | B: return medium ? (R | Y | B) : (R | B | O);
    case Y | B: return medium ? (R | Y | B) : (Y | B | O);
    case B | O: return Y | B | O;
    case Y | O: return R | Y | O;
    case R | O: return R | B | O;
    default: return f;
    }
}

void Match::fill(Side& s, double now) {
    if (!s.incremental) return;
    // fill_input_array: a note enters the input array (T + 1000) ms before
    // its time, T the gem lead ((scroll_time - destroy_time) x 1000 + gem
    // offset), from the chart of the difficulty in force (gameplay-notes-r2.md
    // G-23 follow-up 2 and the face-off notes: the same offset as the
    // section iterator).
    const double horizon = now + s.player->gemLeadMs() + 1000.0;
    BattleSide& b = s.battle;
    for (;;) {
        const NoteTrack& src = s.src[size_t(s.curDiff)];
        size_t& p = s.pos[size_t(s.curDiff)];
        if (p >= src.notes.size() || src.notes[p].time > horizon) break;
        TrackNote n = src.notes[p++];
        if (n.time <= s.filledTo) continue;  // passed while another difficulty was read
        if (n.phrase >= 0) n.phrase += s.phraseOffset[size_t(s.curDiff)];
        if (b.doubleUntil >= 0) {
            // Double Notes: HOPOs off, a fret added [C 0x821044C8].
            n.frets = doubled(n.frets, s.diff);
            n.hopo = false;
        }
        // Difficulty Up waits for the sustains already on the highway [C 0x821213A8].
        if (n.sustain) b.holdDiffUp = std::max(b.holdDiffUp, double(n.time) + n.length);
        s.live.notes.push_back(n);
        b.flicker.push_back(0);
        s.botMiss.push_back(0);
        s.filledTo = n.time;
    }
}

int Match::select(int who) {
    // battlemode_select / bossbattle_select [C scripts].
    const Side& me = sides_[size_t(who)];
    const int victimDiff = sides_[size_t(other(who))].diff;
    const int top = me.battle.cards.empty() ? -1 : me.battle.cards.back();
    const bool bossRules = setup_.mode == GameMode::Boss;
    std::array<int, kAttacks> w{};
    int total = 0;
    for (int i = 0; i < kAttacks && i < int(data_.powerups.size()); ++i) {
        const BattlePowerup& p = data_.powerups[size_t(i)];
        if (victimDiff == 3 && i == kDifficultyUp) continue;
        if (bossRules && std::find(boss_.powerUps.begin(), boss_.powerUps.end(), i) == boss_.powerUps.end()) continue;
        if (bossRules || me.player->stats().health > 0.5f) w[size_t(i)] = (i == me.battle.lastSelected || i == top) ? p.weightLow : p.weight;
        else w[size_t(i)] = p.weightLosing;
        total += w[size_t(i)];
    }
    if (total <= 0) return 0;
    // One random integer in [0, total - 1] (gameplay-2p.md 3: battlemode_select's draw, generator A).
    int r = random().pick(ScriptRandom::Pick::Attack, total);
    // Sudden death: the draw is still made (generator A stays in step), then
    // the first loop step picks entry 7, DeathLick (gameplay-notes-r2.md Round 16).
    if (setup_.suddenDeath && setup_.mode == GameMode::Battle) return kDeathLick;
    for (int i = 0; i < kAttacks; ++i) {
        r -= w[size_t(i)];
        if (r < 0) {
            sides_[size_t(who)].battle.lastSelected = i;
            return i;
        }
    }
    return 0;
}

void Match::award(int who, int card, double now, bool steal, bool text) {
    // battlemode_ready: a stack of max_num_powerups, a full hand loses its top [C script].
    if (card < 0 || card >= int(data_.powerups.size())) return;
    BattleSide& b = sides_[size_t(who)].battle;
    if (int(b.cards.size()) >= data_.maxCards) b.cards.pop_back();
    b.cards.push_back(card);
    ++counters_.cards[size_t(who)];
    if (steal) ++counters_.stolen[size_t(who)];
    // The attack's name, 0.3 s later for 3 s (Lefty: "Righty Flip" while the victim is flipped).
    const BattlePowerup& p = data_.powerups[size_t(card)];
    // attack_ready_text: Lefty Flip's alt_name_text when the victim is
    // flipped (lefty_notes on and its buttons not lefty, or off and they
    // are) [C script; I: the player's own lefty option left out].
    const BattleSide& v = sides_[size_t(other(who))].battle;
    const bool flipped = (v.leftyUntil >= 0 || v.leftyEnd >= 0) ? !v.leftyButtons : v.leftyButtons;
    if (!text) return;
    b.text = (card == kLefty && flipped && !p.altText.empty()) ? p.altText : p.text;
    b.textAt = now + 300;
}

void Match::fire(int who, double now) {
    // battle_trigger_on / bossbattle_trigger_on: the top card on the other player [C scripts].
    BattleSide& b = sides_[size_t(who)].battle;
    if (b.cards.empty()) return;
    const int card = b.cards.back();
    b.cards.pop_back();
    const int victim = other(who);
    const int vdiff = sides_[size_t(victim)].diff;
    const int drain = data_.powerups[size_t(card)].drainMs + (setup_.mode == GameMode::Boss ? 0 : data_.drainOffset[size_t(vdiff)]);
    b.finalBlow = card;
    ++b.attacks;
    // attack_bolt: fire_bolt cards (60 deg), Death Drain's own (80 deg) [C scripts battle_trigger_on, battle_death_lick].
    if (data_.powerups[size_t(card)].fireBolt) b.boltAt = now, b.boltAngle = 60;
    if (card == kDeathLick) b.boltAt = now, b.boltAngle = 80;
    ++counters_.fired[size_t(who)];
    ++counters_.byAttack[size_t(who)][size_t(card)];
    startAttack(victim, card, drain, now);
    if (setup_.mode == GameMode::Boss && who == 0 && !data_.powerups[size_t(card)].noAiDamage) bossDamage(card, drain, now);
}

void Match::startAttack(int v, int card, int drain, double now) {
    now = std::floor(now);  // attack times on the integer ms song clock (gameplay-2p.md 3)
    Side& s = sides_[size_t(v)];
    BattleSide& b = s.battle;
    const int d = s.diff;
    const BattlePowerup& p = data_.powerups[size_t(card)];
    ++b.received;
    ++counters_.received[size_t(v)];
    b.highwayPushAt = now;  // hammer_highway: every attack [C script battle_trigger_on]
    const double L = setup_.travelMs[size_t(v)];
    auto extend = [&](double& until) { until = until > now ? until + drain : now + drain; };
    switch (card) {
    case kLightning:  // Amp Overload [C battle_lightning]
        extend(b.shakeUntil);
        b.flickerF = p.flicker[size_t(d)];
        break;
    case kDifficultyUp:  // [C battle_up_difficulty]: expert gets Double Notes
        if (d >= 3) {
            extend(b.doubleUntil);
        } else if (b.diffUpWaiting || b.diffUpActive) {
            b.diffUpUntil += drain;
        } else {
            b.diffUpWaiting = true;
            b.diffUpUntil = drain;  // a length until the switch
        }
        break;
    case kDoubleNotes: extend(b.doubleUntil); break;
    case kSteal:  // [C battle_steal -> animate_steal: Wait 1 gameframe, the open hand 0.5 s, then the card]
        b.stealOpenAt = now + 1000.0 / 60;
        b.stealAt = b.stealOpenAt + 500;
        break;
    case kLefty:  // [C battle_lefty_notes]
        if (b.leftyUntil > now) {
            b.leftyUntil += drain;
        } else if (b.leftyEnd < 0) {
            b.leftyGems = !b.leftyGems;
            b.leftyUntil = now + drain;
            b.leftyButtonsAt = now + L - 500;
        }
        break;
    case kBrokenString: {  // [C battle_broken_string]
        const int lanes = d == 0 ? 3 : d == 1 ? 4 : 5;
        std::vector<int> free;
        for (int k = 0; k < lanes; ++k)
            if (b.broken[size_t(k)] == 0) free.push_back(k);
        if (free.empty())
            for (int k = 0; k < lanes; ++k) free.push_back(k);
        // A revision 2 tape's `gen:<value>@string`: taken as the index into
        // the unbroken frets (how the script forms the fret from the value:
        // UNKNOWN, tapes.md "Random column revisions"); else the old draw.
        const int k = random().fed(ScriptRandom::Pick::String)
                          ? free[size_t(std::clamp(int(random().pick(ScriptRandom::Pick::String, int(free.size()))), 0, int(free.size()) - 1))]
                          : free[size_t(std::uniform_int_distribution<int>(0, int(free.size()) - 1)(rng_))];
        b.broken[size_t(k)] += p.repair[size_t(d)];
        break;
    }
    case kWhammy:  // [C battle_whammy_attack]
        if (b.whammyLeft < 1) b.whammyLeft = p.repair[size_t(d)];
        else if (b.whammyLeft < 15) b.whammyLeft += p.repair[size_t(d)];
        break;
    case kDeathLick:  // [C battle_death_lick]
        if (b.deathLickRate < 0) b.deathLickRate = p.killRate[size_t(d)], b.deathLickNext = now, b.deathAt = now;
        else b.deathLickRate *= 0.5;
        break;
    default: break;
    }
}

void Match::bossDamage(int card, int drain, double now) {
    // bossbattle_ai_damage [C script].
    Side& bot = sides_[1];
    const size_t d = size_t(sides_[0].diff);
    BossDamage bd;
    bd.card = card;
    if (data_.powerups[size_t(card)].immediate) bd.start = now, bd.startIndex = bot.lastResponse;
    else bd.start = now + setup_.travelMs[1] + 1000.0, bd.startIndex = bot.live.notes.size();
    bd.end = bd.start + drain;
    bd.pct = boss_.powerUpMissed[d];
    if (card == kBrokenString) bd.end = bd.start + 60000, bd.pct = boss_.brokenMissed[d];
    bd.nextAt = bd.start;
    bossDamage_.push_back(bd);
}

void Match::applyBossMisses(double now) {
    Side& bot = sides_[1];
    for (size_t k = 0; k < bossDamage_.size();) {
        BossDamage& bd = bossDamage_[k];
        if (now <= bd.nextAt - 200) {
            ++k;
            continue;
        }
        bool stop = false;
        if (bd.card == kBrokenString) {
            stop = true;
            for (int c : bot.battle.broken) stop = stop && c < 3;
        }
        if (!stop) {
            // ApplyBossBattleGemMisses: pct % of the fret-gems in [start, end) left out [C 0x82103EB8].
            std::vector<std::pair<size_t, uint8_t>> gems;
            for (size_t i = bd.startIndex; i < bot.live.notes.size(); ++i) {
                const TrackNote& n = bot.live.notes[i];
                if (n.time < bd.start || n.time >= bd.end) continue;
                for (int f = 0; f < 5; ++f)
                    if ((n.frets >> f) & 1) gems.push_back({i, uint8_t(1u << f)});
            }
            const float want = float(gems.size()) * bd.pct * 0.01f + bd.fraction;
            int count = int(want);
            bd.fraction = want - float(count);
            std::shuffle(gems.begin(), gems.end(), rng_);
            for (int c = 0; c < count && c < int(gems.size()); ++c) {
                bot.botMiss[gems[size_t(c)].first] |= gems[size_t(c)].second;
                ++counters_.forcedMisses[1];
            }
            bd.start = now + setup_.travelMs[1] + 1000.0;
            bd.nextAt = bd.start;
            bd.startIndex = bot.live.notes.size();
            if (bd.card != kBrokenString && bd.start >= bd.end) stop = true;
        }
        if (stop) bossDamage_.erase(bossDamage_.begin() + std::ptrdiff_t(k));
        else ++k;
    }
}

void Match::bossInput(Side& s, double now, double dtMs, FrameInput& in) {
    // CheckButtonsBoss: each planned note as it reaches the early edge of
    // the window; HOPO runs tapped 4 times, strummed on the 5th; the frets
    // held for the length + 1 s (CheckBossCutoff) [C 0x821096E8, 0x82109A78].
    // The early edge is check_time_early x 1000 + input_offset, as for every
    // button checker (gameplay-notes-r2.md Round 23, "Which iterators use them").
    const double early = tuning_->checkTimeEarly * 1000.0 + double(setup_.inputOffsetMs);
    if (s.botNext < s.live.notes.size() && s.live.notes[s.botNext].time <= now + early) {
        const TrackNote& n = s.live.notes[s.botNext];
        s.lastResponse = s.botNext;
        s.botPattern = uint8_t(n.frets & ~s.botMiss[s.botNext]);
        if (n.hopo && s.botHammer < 4) ++s.botHammer, s.botStrum = false;
        else s.botStrum = true, s.botHammer = 0;
        // A note with any response entry at -2 is not strummed (Round 30 2).
        // UNKNOWN: what writes -2 (probably the forced misses of
        // ApplyBossBattleGemMisses); we mark those as botMiss, so they count
        // here; no other source is modelled.
        if (s.botMiss[s.botNext] != 0) s.botStrum = false;
        s.botHold = n.length > 60 ? n.length / 1000.0 + 1.0 : 1.0;
        ++s.botNext;
    } else {
        s.botHold -= dtMs / 1000.0;
        if (s.botHold <= 0) s.botPattern = 0;
    }
    in = FrameInput{};
    in.frets = s.botLateFrets;
    in.strum = s.botLateStrum;
    s.botLateFrets = s.botPattern, s.botLateStrum = s.botStrum;
    s.botStrum = false;
    // The boss's repairs (battle_whammy_attack / battle_broken_string, boss branches) [C].
    BattleSide& b = s.battle;
    const size_t d = size_t(sides_[0].diff);
    if (b.whammyLeft > 0) {
        // The bar down between the boss's repairs, at rest (pushed, the dead
        // zone, Round 28 1) on each one: one rising edge per repair.
        in.whammy = -1.0f;
        if (now - s.botWhammyAt > boss_.whammySpeed[d]) s.botWhammyAt = now, in.whammy = 0.0f;
    } else if (b.brokenMask && now - s.botBrokenAt > boss_.brokenSpeed[d]) {
        s.botBrokenAt = now;
        in.frets = b.brokenMask;  // each broken fret pressed once
        b.lastRaw = 0;
    }
    // Boss firing (Round 30 1): the boss's check counts 100 frames from the
    // frame after its card is given and fires on the next one, before player
    // 1's input step. Our fires are applied after both input steps, so a
    // card given on frame A fires here on A + 100 (the counter at 1), which
    // player 1's judge sees from A + 101. A second card: at once.
    in.starPower = false;
    const size_t cards = b.cards.size();
    if (cards == 0) s.botDelay = 100;
    else if (cards == 1) {
        if (s.botDelay > 1) --s.botDelay;
        else in.starPower = true;
    } else if (cards == 2) {
        in.starPower = true;
    }
    // A press (the trigger fires on the edge): released every other frame.
    if (in.starPower && s.lastIn.starPower) in.starPower = false;
}

bool Match::gemHidden(int side, size_t note) const {
    const BattleSide& b = sides_[size_t(side)].battle;
    return note < b.flicker.size() && b.flicker[note] > 0;
}

void Match::battleFrame(double now, double dt, std::array<FrameInput, 2>& in) {
    (void)dt;
    // An attack ends on the first frame whose integer ms song time is past its end (gameplay-2p.md 3).
    now = std::floor(now);
    for (int i = 0; i < n_; ++i) {
        Side& s = sides_[size_t(i)];
        BattleSide& b = s.battle;
        // Amp Overload: every 3 frames the gems flicker in runs of [F, 2F-1] [C 0x821195C0].
        if (b.shakeUntil >= 0) {
            if (now > b.shakeUntil) {
                b.shakeUntil = -1;
                std::fill(b.flicker.begin(), b.flicker.end(), int8_t(0));
            } else if (++b.flickerFrame % 3 == 0) {
                const int F = std::max(1, b.flickerF);
                std::uniform_int_distribution<int> r(0, F - 1);
                for (size_t k = s.player->current(); k < b.flicker.size(); ++k) {
                    int8_t& c = b.flicker[k];
                    if (c == 0) c = int8_t(std::uniform_int_distribution<int>(0, 1)(rng_) ? F + r(rng_) : -(F + r(rng_)));
                    if (c > 0) {
                        if (--c == 0) c = int8_t(-(F + r(rng_)));
                    } else if (c < 0) {
                        if (++c == 0) c = int8_t(F + r(rng_));
                    }
                }
            }
        }
        if (b.doubleUntil >= 0 && now > b.doubleUntil) b.doubleUntil = -1;
        // Difficulty Up: the switch after the held sustains, back after the drain [C battle_up_difficulty].
        if (b.diffUpWaiting && now > b.holdDiffUp) {
            b.diffUpWaiting = false, b.diffUpActive = true;
            s.curDiff = std::min(3, s.diff + 1);
            b.diffUpUntil = now + b.diffUpUntil;
        }
        if (b.diffUpActive && now > b.diffUpUntil) b.diffUpActive = false, s.curDiff = s.diff, b.diffUpUntil = -1;
        // Lefty Flip: gems at once, the buttons a highway later, both back after the drain [C battle_lefty_notes].
        if (b.leftyButtonsAt >= 0 && now > b.leftyButtonsAt) b.leftyButtons = !b.leftyButtons, b.leftyButtonsAt = -1;
        if (b.leftyUntil >= 0 && now > b.leftyUntil) {
            b.leftyUntil = -1;
            b.leftyGems = !b.leftyGems;
            b.leftyEnd = now + setup_.travelMs[size_t(i)];
        }
        if (b.leftyEnd >= 0 && now > b.leftyEnd - 500) {
            if (b.leftyButtonsAt >= 0) b.leftyButtonsAt = -1;
            else b.leftyButtons = !b.leftyButtons;
            b.leftyEnd = -1;
        }
        // Steal [C battle_steal]. animate_steal: the top card leaves the victim's hand when the open
        // hand reaches it and is the thief's (battlemode_ready steal = 1)
        // 0.5 s later, when the closing hand has carried it over [C script].
        if (b.stealAt >= 0 && now >= b.stealAt - 0.5) {
            b.stealAt = -1;
            if (!b.cards.empty()) {
                b.stealCard = b.cards.back();
                b.cards.pop_back();
                b.stealTakeAt = now, b.stealGiveAt = now + 500;
            }
        }
        if (b.stealGiveAt >= 0 && now >= b.stealGiveAt - 0.5) {
            b.stealGiveAt = -1;
            award(other(i), b.stealCard, now, true);
        }
        // Broken String: each broken fret pressed down N times (no strum) [C update_broken_button].
        const uint8_t raw = in[size_t(i)].frets;
        const uint8_t pressed = uint8_t(raw & ~b.lastRaw);
        b.lastRaw = raw;
        // The fret's last press calls repair_string, then the loop waits one
        // game frame before clearing its bit in the mask (gameplay-notes-r2.md
        // Round 28 4): dead for the rest of this frame, live from the next
        // (this loop runs before the input steps). The clear also needs no
        // Whammy attack active (whammy_attack < 1); with one active every fret
        // is dead anyway, and what happens to the bit when that attack ends is
        // UNKNOWN, so it is cleared here as before.
        b.brokenMending = 0;
        for (int k = 0; k < 5; ++k)
            if (b.broken[size_t(k)] > 0 && ((pressed >> k) & 1))
                if (--b.broken[size_t(k)] == 0) ++counters_.repaired[size_t(i)], b.brokenMending |= uint8_t(1u << k);
        // Whammy: all frets dead until whammied past half N times [C battle_whammy_attack].
        // Its own repair end (whammy_attack reaching 0) also ends with a
        // one-frame wait; whether the frets come back a frame later too is
        // UNKNOWN (Round 28 4), so they come back on the frame of the last push.
        // The bar reads as pushed when len = (rightx + 1) / 2 >= 0.5, rightx
        // after the 50-step dead zone (Round 28 1): the whole dead zone counts.
        const bool up = (stickReading(in[size_t(i)].whammy) + 1.0f) / 2.0f >= 0.5f;
        if (b.whammyLeft > 0 && up && b.whammyUp) {
            if (--b.whammyLeft == 0) b.whammyLeft = -1, ++counters_.repaired[size_t(i)];
        }
        b.whammyUp = !up;
        b.brokenMask = b.brokenMending;
        for (int k = 0; k < 5; ++k)
            if (b.broken[size_t(k)] > 0) b.brokenMask |= uint8_t(1u << k);
        s.player->setDeadFrets(uint8_t(b.brokenMask | (b.whammyLeft > 0 ? 0x1F : 0)));
        // Death Drain: a miss's worth of health every kill_rate s until the victim dies [C battle_death_lick].
        if (b.deathLickRate > 0 && now >= b.deathLickNext && s.player->stats().health > 0) {
            s.player->damage(now);
            b.deathLickNext = now + b.deathLickRate * 1000.0;
        }
    }
    if (setup_.mode == GameMode::Boss) {
        // The boss song's scripted Death Drain on the player (0.1 s) [C boss_battle_begin_deathlick].
        if (deathLickAt_ >= 0 && now >= deathLickAt_) {
            BattleSide& b = sides_[0].battle;
            if (b.deathLickRate < 0) b.deathLickRate = 0.1, b.deathLickNext = now, b.deathAt = now;
            sides_[1].battle.boltAt = now, sides_[1].battle.boltAngle = 80;
            deathLickAt_ = -1;
        }
        applyBossMisses(now);
    }
}

void Match::frame(double now, double dt, const std::array<FrameInput, 2>& live) {
    std::array<FrameInput, 2> in = live;
    for (int i = 0; i < n_; ++i) fill(sides_[size_t(i)], now);
    for (int i = 0; i < n_; ++i) {
        Side& s = sides_[size_t(i)];
        if (s.bot) bossInput(s, now, dt, in[size_t(i)]);
        else if (s.autoplay) {
            in[size_t(i)] = s.autoplay->input(now, dt, *s.player);
            if (battleMode()) {
                // Autoplay fires its cards as they come (a press every other
                // frame) and repairs as a player would: the broken frets
                // pressed, the whammy worked (every other frame).
                in[size_t(i)].starPower = setup_.autoplayFires[size_t(i)] && !s.battle.cards.empty() && !s.lastIn.starPower;
                const bool odd = (s.battle.flickerFrame++ & 1) != 0;
                if (s.battle.brokenMask && odd) in[size_t(i)].frets |= s.battle.brokenMask;
                if (s.battle.whammyLeft > 0) in[size_t(i)].whammy = odd ? 0.0f : -1.0f;  // rest (pushed) / full down
            } else if (setup_.mode == GameMode::Coop) {
                // Co-op autoplay: raise the axe when both can (the prompt's rule).
                in[size_t(i)].starPower = s.player->stats().starPower >= 50.0f && !s.player->stats().starPowerActive && !s.lastIn.starPower;
            }
        }
    }
    // Sudden death: restore_saved_powerups at the intro's HUD move, the saved
    // cards in saved order, no "attack ready" text (Round 16).
    if (setup_.mode == GameMode::Battle && setup_.suddenDeath && !savedCardsGiven_ && now >= setup_.savedCardsAtMs) {
        savedCardsGiven_ = true;
        for (int i = 0; i < n_; ++i)
            for (int card : setup_.savedCards[size_t(i)]) award(i, card, now, false, false);
    }
    if (battleMode()) battleFrame(now, dt, in);
    // Player 2's input step runs before player 1's every frame, in every
    // two-player mode (gameplay-notes-r2.md C3, Round 7; the co-op tape,
    // line 777: a hit's multiplier includes the hits judged earlier in the
    // frame).
    // Before them, every player's hold step (check_note_hold /
    // star_power_whammy are newer than both input steps), the most recently
    // started sustain first; two started on the same frame: player 1's first
    // (its input step, which spawned it, runs after player 2's)
    // (gameplay-notes-r2.md G-33 follow-up 2).
    // The gem iterator (per-frame update, before the scripts): the attack a
    // phrase awards is chosen when its gems are created (gameplay-notes-r2.md
    // G-23 follow-up 2 and the battle choice: battlemode_select at gem
    // creation). battlemode_creation_selection: a phrase gem made while it
    // is -1 rolls it (battlemode_select / bossbattle_select); every phrase
    // gem carries it as battle_gem, and the hit of the last one awards the
    // last one's. A gem outside the phrases and a completed phrase set it
    // back to -1, so a phrase made before the one ahead of it completes
    // keeps that one's card. Player 1, then player 2 (order: UNKNOWN).
    if (battleMode())
        for (int i = 0; i < n_; ++i) {
            Side& s = sides_[size_t(i)];
            s.player->makeGems(now);
            BattleSide& b = s.battle;
            for (; b.gemsSeen < s.player->gemsMade(); ++b.gemsSeen) {
                const TrackNote& n = s.live.notes[b.gemsSeen];
                if (n.phrase >= 0) {
                    if (b.selection < 0) b.selection = select(i);
                    if (size_t(n.phrase) < b.phraseCard.size()) b.phraseCard[size_t(n.phrase)] = b.selection;
                } else {
                    b.selection = -1;
                }
            }
        }
    if (n_ > 1) {
        std::array<int, 2> order{0, 1};
        if (sides_[1].player->holdSpawnFrame() > sides_[0].player->holdSpawnFrame()) order = {1, 0};
        for (int i : order) sides_[size_t(i)].player->holdStep(now, dt, in[size_t(i)]);
    }
    for (int k = 0; k < n_; ++k) {
        const int i = n_ - 1 - k;
        Side& s = sides_[size_t(i)];
        s.player->frame(now, dt, in[size_t(i)]);
        s.lastIn = in[size_t(i)];
    }
    // Co-op star power deploy (gameplay-notes-r2.md B).
    if (setup_.mode == GameMode::Coop) {
        // The prompt script show_coop_raise_axe_for_starpower (gameplay-notes-
        // r2.md Round 13): queued by the first press, it first runs on the
        // next frame, before the checks (newest script first): showing_raise_
        // axe = 1, then waits 0.2 s and 8 x 0.13 s (each wait counts its start
        // frame's delta and ends on the frame its sum reaches the length; the
        // next starts on that frame), then showing_raise_axe = 0 at once. At
        // 60 fps: 1 on frames P+1 .. P+67, 0 from P+68.
        {
            const float step = float(dt / 1000.0);
            if (raiseAxeQueued_) {
                raiseAxeQueued_ = false;
                raiseAxeShowing_ = true, raiseAxeStart_ = now, ++counters_.raiseAxe;
                raiseAxeWait_ = 0, raiseAxeAcc_ = step;
            } else if (raiseAxeShowing_) {
                raiseAxeAcc_ += step;
            }
            static constexpr float kWaits[9] = {0.2f, 0.13f, 0.13f, 0.13f, 0.13f, 0.13f, 0.13f, 0.13f, 0.13f};
            while (raiseAxeShowing_ && raiseAxeAcc_ >= kWaits[raiseAxeWait_]) {
                if (++raiseAxeWait_ == 9) {
                    raiseAxeShowing_ = false, raiseAxeStart_ = -1;
                    break;
                }
                raiseAxeAcc_ = step;  // the next wait starts on this frame, its delta counted
            }
        }
        // star_power_coop_trigger_ms (1,000): both flags cleared when a frame
        // step is over it (a stall guard, not the window).
        if ((starReady_[0] || starReady_[1]) && dt > double(tuning_->starPowerCoopTriggerMs)) starReady_ = {false, false};
        // Each player's check (gameplay-guitar.md 11, two players): with
        // showing_raise_axe 0 the player's own ready flag is cleared; then an
        // accepted press (>= 50 of the presser's own amount) marks the player
        // ready and queues the prompt unless the presser's star power is in
        // use or the prompt is already running (a second press does not
        // restart it).
        bool anyPress = false;
        for (int k = 0; k < 2; ++k) {
            const Player& pl = *sides_[size_t(k)].player;
            if (!raiseAxeShowing_) starReady_[size_t(k)] = false;
            bool pressed = false;
            for (const PlayerEvent& e : pl.events())
                if (e.kind == PlayerEvent::Kind::Trigger && pl.stats().starPower >= 50.0f) pressed = true;
            if (!pressed) continue;
            anyPress = true;
            starReady_[size_t(k)] = true;
            if (!raiseAxeShowing_ && !raiseAxeQueued_ && !pl.stats().starPowerActive) raiseAxeQueued_ = true, raiseAxeBy_ = k;
        }
        // After both checks: both ready while the prompt shows deploys for
        // both on this frame, whichever player pressed second. p2_coop
        // (online / debug) never deploys here (gameplay-notes-r2.md B3).
        if (anyPress && !setup_.coopNetworkDeploy && starReady_[0] && starReady_[1] && raiseAxeShowing_ &&
            !sides_[0].player->stats().starPowerActive && !sides_[1].player->stats().starPowerActive) {
            // After both players' frame steps: the drain starts 2 frames
            // after the deploy frame (MATCH G-22), as in one player.
            sides_[0].player->activateStarPower(now, true);
            sides_[1].player->activateStarPower(now, true);
            ++counters_.coopActivations;
            starReady_ = {false, false};
        }
    }
    if (battleMode()) {
        for (int i = 0; i < n_; ++i) {
            Side& s = sides_[size_t(i)];
            for (const PlayerEvent& e : s.player->events()) {
                if (e.kind == PlayerEvent::Kind::BattlePhrase && e.note >= 0) {
                    const int ph = s.live.notes[size_t(e.note)].phrase;
                    if (ph >= 0) award(i, s.battle.phraseCard[size_t(ph)], now, false);
                    s.battle.selection = -1;  // battlemode_creation_selection [C 0x8211E870]
                } else if (e.kind == PlayerEvent::Kind::Trigger) {
                    fire(i, now);
                }
            }
        }
    }
    // Decided early?
    if (outcome_ == Outcome::None) {
        const float h1 = sides_[0].player->stats().health, h2 = n_ > 1 ? sides_[1].player->stats().health : 1.0f;
        switch (setup_.mode) {
        case GameMode::Solo:
            if (sides_[0].player->stats().failed) outcome_ = Outcome::Failed;
            break;
        case GameMode::Coop:
            // Fail on the average [C 0x8210FD18].
            if (!setup_.noFail && (h1 + h2) * 0.5f <= 0) outcome_ = Outcome::Failed;
            break;
        case GameMode::Battle:
            // KO: a player at 0 and the healths differ [C 0x8210FD18, GuitarEvent_SongFailed].
            if ((h1 <= 0 || h2 <= 0) && h1 != h2) outcome_ = h2 > h1 ? Outcome::P2Wins : Outcome::P1Wins;
            break;
        case GameMode::Boss:
            if (h2 <= 0) outcome_ = Outcome::P1Wins;  // song_wonp2 [C]
            else if (h1 <= 0 && !setup_.noFail) outcome_ = Outcome::Failed;
            break;
        default: break;
        }
    }
}

int Match::winnerAtEnd() const {
    if (n_ < 2) return 0;
    if (setup_.mode == GameMode::FaceOff || setup_.mode == GameMode::ProFaceOff) {
        const int64_t a = sides_[0].player->stats().score, b = sides_[1].player->stats().score;
        return a > b ? 0 : b > a ? 1 : -1;
    }
    if (setup_.mode == GameMode::Battle || setup_.mode == GameMode::Boss)
        return sides_[1].player->stats().health > sides_[0].player->stats().health ? 1 : 0;
    return 0;
}

double SongEnd::endTimeMs(const Chart& chart, bool useCoopNotetracks) {
    if (!chart.markers.empty() && chart.markers.back().text == qbkey::key("_ENDOFSONG")) return double(chart.markers.back().time);
    double e = 2.0;
    for (Part p : {Part::Guitar, Part::Rhythm, Part::GuitarCoop, Part::RhythmCoop}) {
        if ((p == Part::GuitarCoop || p == Part::RhythmCoop) && !useCoopNotetracks) continue;
        const std::vector<ChartNote>& n = chart.notes(p, 3);
        if (!n.empty()) e = std::max(e, double(n.back().time) + double(n.back().length));
    }
    return e;
}

double SongEnd::winDelayMs(const Globals& g) {
    const qb::Value* d = g.find(qbkey::key("Song_Win_Delay"));
    return (d && (d->type == qb::Type::Int || d->type == qb::Type::Float) ? double(d->number()) : 2.0) * 1000.0;
}

double SongEnd::wonTransitionMs(const Globals& g) {
    if (const qb::Value* tr = g.find(qbkey::key("Default_SongWon_Transition")); tr && tr->st)
        if (const qb::Value* tm = tr->st->find(qbkey::key("time"))) return tm->number();
    return 8000.0;
}

double SongEnd::lostTransitionMs(const Globals& g) {
    if (const qb::Value* tr = g.find(qbkey::key("Default_SongLost_Transition")); tr && tr->st)
        if (const qb::Value* tm = tr->st->find(qbkey::key("time"))) return tm->number();
    return 8000.0;
}

bool SongEnd::frame(float deltaS, Match& m, double clockS) {
    switch (stage_) {
    case Stage::Start:
        // win_song's wait to E (E - lead-in start) as a float32 countdown
        // (gameplay-notes-r2.md Round 26): it ticks twice on the song's first
        // replay frame (the fit to every tape at 1.0), then once a frame; the
        // song-win delay ticks once on its start frame. At speed 0.8 this is
        // one frame late against bot-slow (song_won 18728, tape 18727): open.
        countdown(Stage::ToEnd, endMs_ - leadInStartMs_);
        if (tick(deltaS) || tick(deltaS)) return longWaitEnded();
        return false;
    case Stage::ToEnd:
        if (tick(deltaS)) return longWaitEnded();
        return false;
    case Stage::MovieStop:  // the win movie preloaded; the song-win delay counts this frame
        countdown(Stage::WinDelay, winDelayMs_);
        tick(deltaS);
        return false;
    case Stage::WinDelay:
        if (!tick(deltaS)) return false;
        stage_ = Stage::Transition;  // song_won; the transition's scripts run next frame
        // The song-won transition's 8,000 ms wait reads the song clock
        // (gameplay-notes-r2.md E4): t0 = float32(float32(clock s) x 1000) on
        // the song-won frame.
        wonT0_ = float(clockS) * 1000.0f, wonTimed_ = true;
        // Round 29: the transition's time-0 scripts start on this same frame.
        // Its runner reads time = float32(float32(clock s) x 1000 - t0); if
        // that is >= 0, play_outro clears star power now, else one frame later
        // (the Transition stage below). The sudden-death branch has no outro.
        if (!(battle_ && !lostOutro_) && std::fma(float(clockS), 1000.0f, -wonT0_) >= 0.0f) {
            for (int i = 0; i < m.players(); ++i) m.player(i).clearStarPower();
            stage_ = Stage::TransitionWait;
        }
        return true;
    case Stage::Transition:
        if (battle_ && !lostOutro_) {
            // The sudden-death branch (Round 17): Wait 0.1 s skips its start
            // frame (the song-won frame) and counts from this one.
            wait(Stage::BattleShort, 100);
            if (add(deltaS)) {
                wait(Stage::BattleLong, 6000);
                if (add(deltaS)) stage_ = Stage::Paused;
            }
            return false;
        }
        // The song-won transition's scripts: star power 0 for both players.
        for (int i = 0; i < m.players(); ++i) m.player(i).clearStarPower();
        if (!wonTimed_) wonT0_ = float(clockS) * 1000.0f, wonTimed_ = true;  // a walk's forced end
        stage_ = Stage::TransitionWait;
        [[fallthrough]];
    case Stage::TransitionWait:
        if (lostOutro_) {
            // play_outro (F1): star power 0 for both players. Round 29 notes the
            // song_lost runner follows the same time >= 0 test, but no fail tape
            // checks it, so the fail frame is left unchanged.
            for (int i = 0; i < m.players(); ++i) m.player(i).clearStarPower();
            lostOutro_ = false;
        }
        if (wonTimed_) {
            // Each frame after the start: time = float32(float32(clock s) x
            // 1000 - t0), one fused single-precision multiply-add; the game
            // pauses on the first frame with 8,000 <= time (E4: 481 frames on
            // dreampolice and movinout, 480 on kingofrock).
            const float time = std::fma(float(clockS), 1000.0f, -wonT0_);
            if (float(transitionMs_) <= time) stage_ = Stage::Paused;
            return false;
        }
        return false;
    case Stage::BattleShort:
        if (add(deltaS)) {
            wait(Stage::BattleLong, 6000);  // its start frame counted
            if (add(deltaS)) stage_ = Stage::Paused;
        }
        return false;
    case Stage::BattleLong:
        if (add(deltaS)) stage_ = Stage::Paused;  // pausegame: the timer holds from the next frame
        return false;
    case Stage::Paused: return false;
    case Stage::BossKoWait:
        // The 0.2 s wait ends: UnPauseGame, then Transition_Play songlost.
        if (tick(deltaS)) {
            stage_ = Stage::TransitionWait, lostOutro_ = true;
            wonT0_ = float(clockS) * 1000.0f, wonTimed_ = true;
        }
        return false;
    }
    return false;
}

bool SongEnd::tick(float deltaS) {
    // Round 26: the countdown loses the frame's delta (float32) while at
    // least one delta is left; the tick that finds less ends the wait (the
    // fit to every tape with the start-frame rules above: the E wait ticks
    // twice on its first frame, the song-win delay once on its start frame).
    if (remainS_ < deltaS) return true;
    remainS_ = remainS_ - deltaS;
    return false;
}

bool SongEnd::longWaitEnded() {
    // win_song's KillMovie (texture slot 1) holds the script one frame: it
    // goes on on the next frame, which preloads the win movie and starts
    // the song-win delay (gameplay-guitar.md 8).
    stage_ = Stage::MovieStop;
    return false;
}

void SongEnd::forceWon() {
    if (stage_ < Stage::Transition) stage_ = Stage::Transition;
}
