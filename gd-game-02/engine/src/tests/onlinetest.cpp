// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/onlinetest.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <thread>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "data/midi.h"
#include "game/band_performer.h"
#include "game/chart.h"
#include "game/player.h"
#include "game/rules.h"
#include "net/coop_sim.h"
#include "net/lobby_text.h"
#include "net/online.h"
#include "net/online_lobby.h"

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("  %-64s %s\n", what, ok ? "ok" : "FAILED");
    if (!ok) ++failures;
}

// ---- The premise of the online mode: a second Player that replays the other
// machine's inputs, later and in different frame steps, ends exactly where the
// original did (needs no disc: a synthetic song, the real Player and Rules).

struct Lcg {
    uint32_t s;
    float next() { return float((s = s * 1664525u + 1013904223u) >> 8) / float(1u << 24); }  // 0..1
};

Song syntheticSong() {
    Song song;
    song.tempo.build(MidiFile{});  // 480 ticks a beat, 120 bpm
    Chart& chart = song.charts[size_t(Part::Guitar)][size_t(Difficulty::Expert)];
    song.hasPart[size_t(Part::Guitar)] = true;
    const uint8_t masks[] = {1, 2, 4, 8, 16, 3, 6, 12, 24, 5, 2, 1, 7, 16, 8, 4};
    const int count = 72;
    for (int i = 0; i < count; ++i) {
        Gem g;
        g.ms = 2000.0f + float(i) * 400.0f;
        g.tick = int(g.ms * 0.96f);  // 480 ticks per 500 ms
        g.frets = masks[i % 16];
        g.hopo = i % 11 == 6;
        if (i % 5 == 2) g.durationMs = 250.0f, g.durationTicks = 240;
        else g.noSustain = true;
        g.phrase = -1;
        chart.gems.push_back(g);
    }
    for (int p = 0; p * 12 + 6 < count; ++p) {  // a Star Power phrase of four gems every twelve
        StarPhrase ph;
        ph.firstGem = p * 12 + 2, ph.lastGem = p * 12 + 5;
        ph.startTick = chart.gems[size_t(ph.firstGem)].tick - 10;
        ph.endTick = chart.gems[size_t(ph.lastGem)].tick + 50;
        for (int g = ph.firstGem; g <= ph.lastGem; ++g) chart.gems[size_t(g)].phrase = p;
        chart.phrases.push_back(ph);
    }
    song.endMs = chart.gems.back().ms + 3000.0f;
    return song;
}

struct Ev {
    float t;
    online::Input::Kind kind;
    float value;
};

// A player's performance: mostly good, some late, some missed, some wrong.
std::vector<Ev> syntheticInputs(const Chart& chart, uint32_t seed, bool whammy, bool starPower) {
    using K = online::Input::Kind;
    Lcg rng{seed};
    std::vector<Ev> evs;
    for (size_t i = 0; i < chart.gems.size(); ++i) {
        const Gem& g = chart.gems[i];
        if (i % 9 == 4) continue;  // never played
        float strumAt = g.ms - 25.0f + rng.next() * 60.0f;
        if (i % 13 == 7) strumAt += 130.0f;  // too late
        uint8_t frets = g.frets;
        if (i % 17 == 3) frets = uint8_t(frets ^ 1);  // wrong frets
        for (int f = 0; f < 5; ++f)
            if (frets & (1 << f)) evs.push_back({g.ms - 40.0f, K::FretDown, float(f)});
        if (!g.hopo) evs.push_back({strumAt, K::Strum, 0});
        const float release = g.ms + g.durationMs + 20.0f + rng.next() * 20.0f;
        for (int f = 0; f < 5; ++f)
            if (frets & (1 << f)) evs.push_back({release, K::FretUp, float(f)});
        if (whammy && g.durationMs > 0)  // a whammy wave along the sustain
            for (int k = 0; k < 6; ++k)
                evs.push_back({g.ms + 40.0f + float(k) * 30.0f, K::WhammyValue, 0.5f + 0.5f * std::sin(float(k) * 1.3f)});
        if (starPower && i % 24 == 21) {  // Star Power, if it is ready
            evs.push_back({g.ms + 100.0f, K::StarPower, 1});
            evs.push_back({g.ms + 260.0f, K::StarPower, 0});
        }
    }
    std::stable_sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.t < b.t; });
    return evs;
}

void dispatch(Player& p, const Ev& e, float t) {
    using K = online::Input::Kind;
    switch (e.kind) {
    case K::FretDown: p.fretDown(int(e.value), t); break;
    case K::FretUp: p.fretUp(int(e.value), t); break;
    case K::Strum: p.strum(t); break;
    case K::StarPower: p.starPowerEngage(e.value > 0.5f, t); break;
    case K::WhammyKey: p.setWhammy(e.value > 0.5f); break;
    case K::WhammyValue: p.setWhammyValue(e.value, t); break;
    }
}

struct Outcome {
    int score, streak, longest, notes, passes, penalties, perfect, good, stars;
    float rock, star;
    // Everything that decides the score must match exactly; the Star Power
    // meter within `starTolerance`.
    bool matches(const Outcome& o, float starTolerance) const {
        return score == o.score && streak == o.streak && longest == o.longest && notes == o.notes && passes == o.passes &&
               penalties == o.penalties && perfect == o.perfect && good == o.good && stars == o.stars &&
               std::fabs(rock - o.rock) < 1e-4f && std::fabs(star - o.star) <= starTolerance;
    }
};

Outcome outcomeOf(const Player& p) {
    return {p.score(), p.streak(), p.longestStreak(), p.notesHit(), p.passes(), p.penalties(), p.perfectHits(), p.goodHits(), p.stars(),
            p.rockMeter(), p.starMeter()};
}

void printOutcome(const char* who, const Outcome& o) {
    std::printf("    %-8s score %d, streak %d (longest %d), hit %d, passed %d, penalties %d, rock %.4f, star %.4f\n", who, o.score,
                o.streak, o.longest, o.notes, o.passes, o.penalties, double(o.rock), double(o.star));
}

// `lagMs` and the frame steps are those of App::updateRemote / applyRemote.
struct Variant {
    bool whammy = false, starPower = false;
    float starTolerance = 1e-4f;
};

bool replayMatches(uint32_t seed, float calibrationMs, float lagMs, bool joypad, const Variant& v) {
    const Song song = syntheticSong();
    const Rules rules;
    const ControllerMode mode = joypad ? ControllerMode::Joypad : ControllerMode::Guitar;
    const Chart& chart = song.chart(Part::Guitar, Difficulty::Expert);
    const std::vector<Ev> evs = syntheticInputs(chart, seed, v.whammy, v.starPower);
    const float endMs = song.endMs;

    Player live(song, Part::Guitar, Difficulty::Expert, rules, mode, true);
    live.setCalibrationMs(calibrationMs);
    Player replay(song, Part::Guitar, Difficulty::Expert, rules, mode, true);
    replay.setCalibrationMs(calibrationMs);

    // The local machine: frames of 5 to 15 ms; every input judged at its own time.
    Lcg frames{seed ^ 0x9e3779b9u};
    size_t k = 0;
    for (float t = 0; t < endMs; t += 5.0f + frames.next() * 10.0f) {
        while (k < evs.size() && evs[k].t <= t) dispatch(live, evs[k], evs[k].t), ++k;
        live.update(t);
    }
    while (k < evs.size()) dispatch(live, evs[k], evs[k].t), ++k;
    live.update(endMs);

    // The remote machine: other frame steps, `lagMs` behind, as the app does.
    Lcg frames2{seed ^ 0x85ebca6bu};
    float clock = -1e9f;
    size_t q = 0;
    auto apply = [&](const Ev& e) {
        float te = e.t;
        if (te < clock) te = clock;
        replay.update(te);
        clock = te;
        dispatch(replay, e, te);
    };
    for (float tf = 0; tf < endMs + lagMs; tf += 8.0f + frames2.next() * 17.0f) {
        const float tr = tf - lagMs;
        while (q < evs.size() && evs[q].t <= tr) apply(evs[q++]);
        if (tr > clock) replay.update(tr), clock = tr;
    }
    while (q < evs.size()) apply(evs[q++]);
    replay.update(endMs);

    const Outcome a = outcomeOf(live), b = outcomeOf(replay);
    const bool same = a.matches(b, v.starTolerance);
    if (!same) printOutcome("live", a), printOutcome("replay", b);
    else if (seed == 1) printOutcome("both", a);
    return same;
}


// ---- Online co-op: two machines with other frame rates and a delay on the wire
// must end with the same band (score, streak, multiplier, rock meter, Star Power).

struct CoopMachine {
    const Song& song;
    Rules rules;
    Player p0, p1;
    BandPerformer band;
    StarMeter meter;
    CoopSim sim;
    CoopMachine(const Song& s, int localSlot, bool joypad)
        : song(s),
          p0(s, Part::Guitar, Difficulty::Expert, rules, joypad ? ControllerMode::Joypad : ControllerMode::Guitar, true, -1, &rules.coop),
          p1(s, Part::Guitar, Difficulty::Expert, rules, ControllerMode::Guitar, true, -1, &rules.coop),
          band(s, rules, Difficulty::Expert, Difficulty::Expert, "synthetic"),
          sim(p0, p1, band, s.endMs, localSlot) {
        p1.setNumber(1);
        normaliseScores(p0, p1);
        linkCoop(p0, p1, band, meter);
    }
};

struct CoopResult {
    int score, streak, longest, stars, s0, s1, n0, n1;
    float rock, star;
    bool failed;
    bool operator==(const CoopResult& o) const {
        return score == o.score && streak == o.streak && longest == o.longest && stars == o.stars && s0 == o.s0 && s1 == o.s1 && n0 == o.n0 &&
               n1 == o.n1 && std::fabs(rock - o.rock) < 1e-6f && std::fabs(star - o.star) < 1e-6f && failed == o.failed;
    }
};

CoopResult coopOutcome(CoopMachine& m) {
    return {m.band.score(), m.band.streak(), m.band.longestStreak(), m.band.stars(), m.p0.score(), m.p1.score(), m.p0.notesHit(), m.p1.notesHit(),
            m.band.rockMeter(), m.p0.starMeter(), m.band.failed()};
}

// One machine's whole song: frames of `lo`..`hi` ms, the local inputs as they happen and the
// other's arriving `wireMs` (+ jitter) later; the sim `delayMs` behind the song clock. `spikeAtMs`..+60: the
// wire stalls `spikeMs` more there (a hitch on the other machine or a lost packet's retransmission), and
// TCP keeps the order. With `watermark` the sim goes only as far as the other's clock messages say, as the game does.
CoopResult runCoopMachine(const Song& song, int localSlot, const std::vector<Ev>& mine, const std::vector<Ev>& theirs, float lo, float hi,
                          float wireMs, float delayMs, uint32_t seed, bool joypad, float spikeAtMs = -1, float spikeMs = 0, bool watermark = true,
                          int* lateOut = nullptr) {
    CoopMachine m(song, localSlot, joypad);
    Lcg frames{seed}, wire{seed ^ 0x51ed270bu};
    struct Msg {
        float sent, arrive, value;
        int idx;  // an input's index, or -1 for a clock message
    };
    std::vector<Msg> msgs;
    for (size_t i = 0; i < theirs.size(); ++i) msgs.push_back({theirs[i].t, 0, 0, int(i)});
    const float endT = song.endMs + delayMs + 800.0f;
    for (float s = -5000; s < endT; s += 16.0f) msgs.push_back({s, 0, s - 1.0f, -1});
    msgs.push_back({endT, 0, 1e9f, -1});
    std::stable_sort(msgs.begin(), msgs.end(), [](const Msg& a, const Msg& b) { return a.sent < b.sent; });
    float prev = -1e9f;
    for (Msg& g : msgs) {
        g.arrive = g.sent + wireMs + wire.next() * 20.0f;
        if (g.sent >= spikeAtMs && g.sent < spikeAtMs + 60.0f) g.arrive += spikeMs;
        g.arrive = std::max(g.arrive, prev), prev = g.arrive;  // TCP keeps the order
    }
    size_t k = 0, q = 0;
    float wm = -5000.0f;
    for (float t = 0; t < endT + 300.0f; t += lo + frames.next() * (hi - lo)) {
        while (k < mine.size() && mine[k].t <= t) m.sim.pushLocal({mine[k].kind, mine[k].t, mine[k].value}), ++k;
        while (q < msgs.size() && msgs[q].arrive <= t) {
            const Msg& g = msgs[q++];
            if (g.idx >= 0) m.sim.pushRemote({theirs[size_t(g.idx)].kind, theirs[size_t(g.idx)].t, theirs[size_t(g.idx)].value});
            else wm = std::max(wm, g.value);
        }
        float upTo = t - delayMs;
        if (watermark && wm < upTo && upTo - wm < 2000.0f) upTo = wm;
        m.sim.advance(upTo);
    }
    if (lateOut) *lateOut = m.sim.lateInputs();
    else if (m.sim.lateInputs() != 0) std::printf("    (%d late inputs)\n", m.sim.lateInputs());
    return coopOutcome(m);
}

void coopChecks() {
    std::printf("online: co-op simulation\n");
    const Song song = syntheticSong();
    const Chart& chart = song.chart(Part::Guitar, Difficulty::Expert);
    for (uint32_t seed : {1u, 2u, 3u}) {
        const std::vector<Ev> host = syntheticInputs(chart, seed * 11, true, true);
        const std::vector<Ev> guest = syntheticInputs(chart, seed * 11 + 5, true, true);
        const CoopResult a = runCoopMachine(song, 0, host, guest, 5, 15, 40, 120, seed, false);
        const CoopResult b = runCoopMachine(song, 1, guest, host, 8, 30, 70, 120, seed + 100, false);
        const CoopResult c = runCoopMachine(song, 0, host, guest, 16, 17, 10, 120, seed + 200, false);
        char what[96];
        std::snprintf(what, sizeof what, "seed %u: host and guest agree on the band (%d points, %d stars)", seed, a.score, a.stars);
        check(a == b, what);
        check(a == c, "...and a third machine with other frames and a faster wire gives the same");
        if (!(a == b)) std::printf("    host %d/%d/%d rock %.4f star %.4f   guest %d/%d/%d rock %.4f star %.4f\n", a.score, a.s0, a.s1, double(a.rock),
                                   double(a.star), b.score, b.s0, b.s1, double(b.rock), double(b.star));
        check(a.score > 0 && a.s0 > 0 && a.s1 > 0, "...and both players scored");
    }
    // A stall on the wire longer than the delay: without the watermark the late inputs are applied at the wrong
    // time on one machine and the bands differ; with it both machines wait and agree.
    {
        const std::vector<Ev> h = syntheticInputs(chart, 41, true, true);
        const std::vector<Ev> g = syntheticInputs(chart, 46, true, true);
        int lateOld = 0, lateNew = 0;
        const CoopResult oldH = runCoopMachine(song, 0, h, g, 5, 15, 40, 150, 3, false, 20000, 600, false, &lateOld);
        const CoopResult oldG = runCoopMachine(song, 1, g, h, 8, 30, 45, 150, 4, false, 35000, 600, false);
        const CoopResult newH = runCoopMachine(song, 0, h, g, 5, 15, 40, 150, 3, false, 20000, 600, true, &lateNew);
        const CoopResult newG = runCoopMachine(song, 1, g, h, 8, 30, 45, 150, 4, false, 35000, 600, true);
        std::printf("    without the watermark: %d late inputs, band %d / %d; with it: %d late inputs, band %d / %d\n", lateOld, oldH.score, oldG.score,
                    lateNew, newH.score, newG.score);
        check(lateNew == 0, "a 600 ms stall on the wire: no input is late with the watermark");
        check(newH == newG, "...and the two bands agree");
    }
    // The local highway's copy takes the band's Star Power (it has no partner or meter of its own).
    {
        CoopMachine m(song, 0, false);
        m.p0.mirrorStarPower(false, true, 0.6f);
        check(m.p0.starPowerReady() && !m.p0.starPowerActive() && std::fabs(m.p0.starMeter() - 0.6f) < 1e-6f, "a mirrored Star Power: ready, not active, at the meter's level");
        m.p0.mirrorStarPower(true, false, 1.5f);
        check(m.p0.starPowerActive() && !m.p0.starPowerReady() && m.p0.starMeter() == 1.0f, "...then active (the meter stops at 1)");
        check(!m.p0.starPowerEngaged() && !m.p1.starPowerEngaged(), "nobody is holding the Star Power button until the input arrives");
        m.sim.pushLocal({online::Input::Kind::StarPower, 100.0f, 1.0f});
        m.sim.advance(200.0f);
        check(m.p0.starPowerEngaged() && !m.p1.starPowerEngaged(), "a Star Power input engages that player alone: the other is waiting");
    }
    // Online co-op's Star Power: a press waits up to the window for the partner's, it does not have to be at once.
    {
        auto run = [&](float partnerAtMs, float window) {
            CoopMachine m(song, 0, false);
            m.p0.setStarPowerWindow(window), m.p1.setStarPowerWindow(window);
            m.meter.value = 0.9f;
            m.sim.advance(500.0f);  // both polls: the meter is past ready_level
            m.sim.pushLocal({online::Input::Kind::StarPower, 1000.0f, 1.0f});
            m.sim.pushLocal({online::Input::Kind::StarPower, 1100.0f, 0.0f});  // let go of it
            m.sim.pushRemote({online::Input::Kind::StarPower, partnerAtMs, 1.0f});
            m.sim.advance(partnerAtMs + 200.0f);
            return m.p0.starPowerActive() && m.p1.starPowerActive();
        };
        check(run(1050.0f, 0), "the game's way (no window): both holding at once starts it");
        check(!run(1200.0f, 0), "...but one who let go before the other pressed does not");
        check(run(4000.0f, 5000.0f), "with the window: the partner pressing 3 s later starts it for both");
        check(run(5900.0f, 5000.0f), "...up to the window (4.9 s after)");
        check(!run(6600.0f, 5000.0f), "...but not after it (5.6 s)");
    }
    // The band's score is more than the two players' parts apart: the shared streak and multiplier matter.
    const std::vector<Ev> host = syntheticInputs(chart, 99, false, false);
    const std::vector<Ev> guest = syntheticInputs(chart, 123, false, false);
    check(runCoopMachine(song, 0, host, guest, 5, 15, 40, 120, 7, true) == runCoopMachine(song, 1, guest, host, 9, 25, 60, 120, 8, true),
          "a joypad's rules on the host's player: still the same on both machines");
}

// The lobby's text (accents on an ASCII-only font) and its settings.
void lobbyChecks() {
    std::printf("online: accents\n");
    const lobbytext::Layout utf8 = lobbytext::layout("M\xC3\xB6tley Cr\xC3\xBC" "e");  // "Mötley Crüe" in UTF-8
    const lobbytext::Layout latin1 = lobbytext::layout("M\xF6tley Cr\xFC" "e");        // the same, one byte a letter
    check(utf8.ascii == "Motley Crue" && utf8.glyphs == 11, "a UTF-8 title keeps one glyph a letter");
    check(utf8.marks.size() == 4, "each diaeresis is two pixels above its letter");
    check(latin1.ascii == utf8.ascii && latin1.marks.size() == utf8.marks.size(), "a Latin-1 title gives the same");
    const lobbytext::Layout pt = lobbytext::layout("A\xC3\xA7\xC3\xA3o");  // "Ação"
    check(pt.ascii == "Acao" && pt.marks.size() == 7, "a cedilla (3 pixels) and a tilde (4) in Portuguese");
    check(lobbytext::layout("\xE6\x97\xA5").ascii == "?", "a letter the font cannot show is a '?'");
    check(lobbytext::layout("a\xE2").glyphs == 2, "a cut-off UTF-8 sequence does not break the layout");
    check(lobbytext::layout("").glyphs == 0, "an empty text is empty");

    std::printf("online: lobby settings\n");
    OnlineLobby l;
    l.outfits = {"", "punk1", "rockabill1", "grim1"};
    l.grimOutfits = {"grim1"};
    l.guitars = {{}, {"sg", {"sg_black", "sg_red"}}, {"flyingv", {"flyingv_a"}}};
    l.grimGuitars = {{}, {"scythe", {}}};
    check(l.rows(true).size() == 8 && l.rows(false).size() == 6, "the host has eight settings, the guest six");
    check(l.focusedRow(true) == OnlineLobby::Row::Mode, "the mode comes first");
    check(!l.change(true, 1) && l.mode == 1, "Right on the mode: pro face-off");
    l.change(true, 1);
    check(l.mode == 2, "then co-op");
    l.change(true, 1);
    check(l.mode == 0, "and back to face-off");
    l.change(true, -1);
    check(l.mode == 2, "Left from face-off: co-op");
    l.change(true, 1);
    l.nextRow(true);
    l.difficulty = 3;
    l.change(true, 1);
    check(l.difficulty == 3, "the difficulty stops at Expert");
    l.change(true, -1);
    check(l.difficulty == 2, "Left lowers it");
    l.nextRow(true);
    check(l.focusedRow(true) == OnlineLobby::Row::Part && l.part == 0 && l.myLook().part == 0, "the co-op part follows, on the guitar");
    check(l.change(true, 1) && l.part == 1 && l.myLook().part == 1, "Right: bass / rhythm (and the other side is told, as it is in the look)");
    check(l.change(true, -1) && l.part == 0, "Left: back to the guitar, whatever the other player picked");
    l.nextRow(true);
    check(l.change(true, 1) && l.myOutfit() == "punk1", "Right on the character picks the next one (and says it changed)");
    l.change(true, 1);
    l.change(true, 1);
    check(l.myOutfit() == "grim1", "...up to the last");
    l.change(true, 1);
    check(l.myOutfit().empty(), "after the last one comes the song's own look");
    l.change(true, -1);
    check(l.myOutfit() == "grim1", "Left from it wraps to the last");
    l.change(true, -1);
    check(l.myOutfit() == "rockabill1", "...and goes back");
    // The guitar and its skin.
    l.nextRow(true);
    check(l.focusedRow(true) == OnlineLobby::Row::Guitar && l.myGuitar().empty() && l.mySkin().empty(), "the guitar starts on the song's own, with no skin");
    check(l.change(true, 1) && l.myGuitar() == "sg" && l.mySkin() == "sg_black", "Right picks the first guitar and its first skin");
    l.nextRow(true);
    check(l.focusedRow(true) == OnlineLobby::Row::Skin && l.change(true, 1) && l.mySkin() == "sg_red", "the skin row changes the skin");
    check(l.myLook() == online::Look{"rockabill1", "sg", "sg_red"}, "the look gathers the three");
    l.change(true, 1);
    check(l.mySkin() == "sg_black", "the skins wrap");
    l.nextRow(true);
    check(l.focusedRow(true) == OnlineLobby::Row::Hyper, "the hyperspeed row follows");
    l.focus = 3;
    l.change(true, 1);  // the character: rockabill1 -> grim1
    check(l.myOutfit() == "grim1" && l.myGuitar().empty(), "a guitar the grim cannot use falls back to the song's own");
    l.focus = 4;
    check(l.change(true, 1) && l.myGuitar() == "scythe", "the grim picks the scythe only");
    l.change(true, 1);
    check(l.myGuitar().empty(), "...its only other choice is the song's own");
    l.focus = 3;
    l.change(true, -1);  // back to rockabill1
    check(l.myOutfit() == "rockabill1" && l.myGuitar().empty(), "leaving the grim drops the scythe");
    l.guitar = 1, l.skin = 1;
    l.focus = 3;
    l.change(true, 1);
    l.change(true, -1);  // away and back
    l.focus = 6;
    check(!l.change(true, 1) && l.hyper, "hyperspeed turns on (it is only this screen's: nothing to tell the other side)");
    l.nextRow(true);
    check(l.focusedRow(true) == OnlineLobby::Row::MissSound && l.missSound, "the miss sound comes last, on by default");
    check(!l.change(true, 1) && !l.missSound, "it turns off (only this machine's: nothing to tell the other side)");
    l.nextRow(true);
    check(l.focusedRow(true) == OnlineLobby::Row::Mode, "the focus wraps to the first setting");
    l.focus = 0;
    check(l.focusedRow(false) == OnlineLobby::Row::Part, "the guest starts on his co-op part (his settings are his own)");
    OnlineLobby none;
    check(!none.change(true, 1) && none.myOutfit().empty(), "with no characters to pick the look stays the song's");
    none.focus = 4;
    check(!none.change(true, 1) && none.myGuitar().empty() && none.mySkin().empty(), "with no guitars to pick it stays the song's too");
    check(OnlineLobby::plainLabel("sg") == "SG" && OnlineLobby::plainLabel("flyingv_v2") == "Flyingv v2" && OnlineLobby::plainLabel("") == "Padr\xC3\xA3o",
          "a guitar's name reads as a label");
    check(OnlineLobby::outfitLabel("alterna1") == "Alterna 1" && OnlineLobby::outfitLabel("death_metal2") == "Death metal 2",
          "an outfit's name reads as a label");
    check(OnlineLobby::outfitLabel("") == "Padr\xC3\xA3o da m\xC3\xBAsica", "the song's own look has a label");
    OnlineLobby typed;
    typed.typeText("26.221.122.245:59654 <x>");
    check(typed.ip == "26.221.122.245:59654x", "typing an address keeps only what an address can hold");
}

void replayChecks() {
    std::printf("online: the replayed player agrees with the original\n");
    // Plain play: everything agrees exactly, the Star Power meter too.
    const Variant plain;
    check(replayMatches(1, 0, 130, false, plain), "same score, streak and meters, 130 ms behind");
    check(replayMatches(2, 0, 300, false, plain), "...with a longer delay (300 ms)");
    check(replayMatches(3, 25, 130, false, plain), "...with a calibration on both sides");
    check(replayMatches(4, -40, 200, false, plain), "...with a negative calibration");
    check(replayMatches(5, 0, 130, true, plain), "...with a joypad's rules");
    // What the frames of each machine sample differently only moves the Star
    // Power meter, by a hair; the score, streak, hits and rock meter still match
    // exactly. The whammy bar feeds the meter by when a frame looks at it (the
    // bar "moved within 500 ms" test) ...
    Variant whammy;
    whammy.whammy = true, whammy.starTolerance = 0.01f;
    check(replayMatches(6, 0, 130, false, whammy), "with the whammy bar: score exact, Star Power within 0.01");
    check(replayMatches(7, 20, 250, false, whammy), "...with a calibration and a longer delay");
    // ... and a deployed Star Power drains by the time since the last frame, so
    // the two machines can differ by up to one frame of drain (about 0.0006).
    Variant deploy;
    deploy.starPower = true, deploy.starTolerance = 0.002f;
    check(replayMatches(8, 0, 130, false, deploy), "with Star Power deployed: score exact, meter within 0.002");
    check(replayMatches(9, -20, 200, false, deploy), "...with a calibration and a longer delay");
    Variant everything;
    everything.whammy = everything.starPower = true, everything.starTolerance = 0.01f;
    check(replayMatches(10, 10, 160, false, everything), "whammy and Star Power together: score exact");
}

// Polls both sessions until `done` or the time runs out.
bool pump(online::Session& a, online::Session& b, const std::function<bool()>& done, int timeoutMs = 4000) {
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start < std::chrono::milliseconds(timeoutMs)) {
        a.poll(), b.poll();
        if (done()) return true;
        // Yield, not sleep: Windows sleeps in steps of about 15 ms, which makes one
        // side answer a ping a whole step late and skews the clock estimate by
        // half of it (the loopback offset and start checks would then fail).
        std::this_thread::yield();
    }
    return false;
}

}  // namespace

int runOnlineChecks() {
    failures = 0;
    constexpr uint16_t port = 28931;
    std::string err;

    std::printf("online: connection and handshake\n");
    online::Session host, guest;
    host.setLocalCalibrationMs(12.5f);
    guest.setLocalCalibrationMs(-30.0f);
    check(host.host(port, err), "the host listens");
    check(guest.join("127.0.0.1", port, err), "the guest starts connecting");
    check(pump(host, guest, [&] { return host.connected() && guest.connected(); }), "both sides reach the lobby");
    check(host.remoteCalibrationMs() == -30.0f && guest.remoteCalibrationMs() == 12.5f, "each side learns the other's calibration");
    check(pump(host, guest, [&] { return host.clockReady() && guest.clockReady(); }), "the clock estimate gets its first samples");
    check(guest.rttMs() < 50.0, "the loopback round trip is small");
    check(std::llabs(guest.offsetNs()) < 5000000 && std::llabs(host.offsetNs()) < 5000000, "the loopback clock offset is under 5 ms");
    check(guest.delayMs() >= 120.0f && guest.delayMs() <= 600.0f, "the remote delay stays within its limits");

    std::printf("online: song, ready and start\n");
    host.sendSetup({"yyz", 2, 1});
    std::optional<online::Setup> setup;
    pump(host, guest, [&] { return (setup = guest.takeSetup()).has_value(); });
    check(setup && setup->songId == "yyz" && setup->difficulty == 2, "the guest receives the song and difficulty");
    check(setup && setup->mode == 1, "the guest receives the mode (pro face-off)");

    std::printf("online: looks\n");
    guest.sendLook({"rockabill1", "sg", "sg_red", 1});
    check(pump(host, guest, [&] { return host.remoteLook() == online::Look{"rockabill1", "sg", "sg_red", 1}; }), "the host sees the guest's character, guitar, skin and co-op part");
    host.sendLook({"punk1", "", ""});
    check(pump(host, guest, [&] { return guest.remoteLook() == online::Look{"punk1", "", ""}; }), "the guest sees the host's look");
    guest.sendLook({"../not an outfit", "sg", ""});
    guest.sendLook({"punk1", std::string(60, 'a'), ""});
    guest.sendLook({"punk1", "sg", "a b"});
    pump(host, guest, [] { return false; }, 150);
    check(host.remoteLook() == online::Look{"rockabill1", "sg", "sg_red", 1}, "a name that is not an outfit's, guitar's or skin's is ignored");
    guest.sendLook({});
    check(pump(host, guest, [&] { return host.remoteLook().empty(); }), "an empty one means the song's own look");
    std::printf("online: setlist\n");
    host.sendSetlist({{"yyz", 0}, {"mississippi", 1}});
    std::optional<std::vector<online::SetlistItem>> list;
    check(pump(host, guest, [&] { return (list = guest.takeSetlist()).has_value(); }), "the guest receives the host's setlist");
    check(list && list->size() == 2 && (*list)[0].song == "yyz" && (*list)[0].owner == 0 && (*list)[1].song == "mississippi" && (*list)[1].owner == 1,
          "...in order, with who added each");
    host.sendSetlist({});
    check(pump(host, guest, [&] { return (list = guest.takeSetlist()).has_value(); }) && list && list->empty(), "an empty setlist arrives as empty");
    guest.sendSetlistReq({online::SetlistReq::Add, "stricken"});
    guest.sendSetlistReq({online::SetlistReq::Add, "arsonist"});
    guest.sendSetlistReq({online::SetlistReq::RemoveLast, ""});
    std::vector<online::SetlistReq> reqs;
    pump(host, guest, [&] {
        while (auto q = host.takeSetlistReq()) reqs.push_back(*q);
        return reqs.size() >= 3;
    });
    check(reqs.size() == 3 && reqs[0].op == online::SetlistReq::Add && reqs[0].song == "stricken" && reqs[1].song == "arsonist" &&
              reqs[2].op == online::SetlistReq::RemoveLast,
          "the host receives the guest's requests, none lost, in order");
    guest.sendSetlistReq({online::SetlistReq::Add, "../x"});
    guest.sendSetlistReq({online::SetlistReq::Add, ""});
    pump(host, guest, [] { return false; }, 150);
    check(!host.takeSetlistReq().has_value(), "a request with a name that is not a song's is ignored");
    std::vector<online::SetlistItem> tooMany;
    for (int i = 0; i < 11; ++i) tooMany.push_back({"song" + std::to_string(i), 0});
    host.sendSetlist(tooMany);  // the sender cuts it to the limit
    check(pump(host, guest, [&] { return (list = guest.takeSetlist()).has_value(); }) && list && list->size() == online::kMaxSetlist,
          "a setlist is cut to ten songs");

    // The career co-op's menus: a big blob in chunks, the start, and the ordered events.
    {
        std::string big;
        for (int i = 0; i < 5000; ++i) big += char('a' + i % 26);  // five chunks of 900 bytes
        host.sendBlob(online::kBlobCareer, big);
        std::optional<std::pair<uint8_t, std::string>> blob;
        check(pump(host, guest, [&] { return (blob = guest.takeBlob()).has_value(); }) && blob && blob->first == online::kBlobCareer && blob->second == big,
              "a blob bigger than a frame arrives whole");
        host.sendBlob(online::kBlobCareer, "");
        check(pump(host, guest, [&] { return (blob = guest.takeBlob()).has_value(); }) && blob && blob->second.empty(), "an empty blob arrives as empty");
        host.sendMenuStart({0xabcdef01u, 2});
        std::optional<online::MenuStart> ms;
        check(pump(host, guest, [&] { return (ms = guest.takeMenuStart()).has_value(); }) && ms && ms->seed == 0xabcdef01u && ms->slot == 2,
              "the menus' start carries the seed and the profile");
        guest.sendMenuInput({0, 11, true, 1, ""});
        guest.sendMenuInput({0, 11, false, 1, ""});
        std::vector<online::MenuEvent> got;
        pump(host, guest, [&] {
            for (auto& e : host.takeMenuInputs()) got.push_back(e);
            return got.size() >= 2;
        });
        check(got.size() == 2 && got[0].action == 11 && got[0].down && !got[1].down && got[0].player == 1, "the guest's presses reach the host in order");
        host.sendMenuLog({7, 12, true, 0, "main_screen"});
        host.sendMenuLog({8, 12, false, 1, "main_screen"});
        got.clear();
        pump(host, guest, [&] {
            for (auto& e : guest.takeMenuLog()) got.push_back(e);
            return got.size() >= 2;
        });
        check(got.size() == 2 && got[0].seq == 7 && got[1].seq == 8 && got[1].player == 1 && got[0].screen == "main_screen", "the host's log reaches the guest in order, with the screen");
        host.sendMenuSync("selpart_screen", 0x1234u);
        std::optional<online::Session::MenuSync> sy;
        check(pump(host, guest, [&] { return (sy = guest.takeMenuSync()).has_value(); }) && sy && sy->screen == "selpart_screen" && sy->hash == 0x1234u,
              "the host's health check reaches the guest");
    }

    guest.sendReady({0xdeadbeef, true, "", 1, true, -12.5f});
    std::optional<online::Ready> ready;
    pump(host, guest, [&] { return (ready = host.takeReady()).has_value(); });
    check(ready && ready->ok && ready->hash == 0xdeadbeef, "the host receives the guest's chart hash");
    check(ready && ready->controller == 1 && ready->forgiving && ready->calibrationMs == -12.5f, "the judging settings travel with it");
    guest.sendReady({1, false, "no such song on this disc", 0, false, 0});
    pump(host, guest, [&] { return (ready = host.takeReady()).has_value(); });
    check(ready && !ready->ok && ready->note == "no such song on this disc", "a failed load carries its reason");
    const uint64_t hostStart = host.sendStart(500.0f, 150.0f);
    std::optional<uint64_t> guestStart;
    pump(host, guest, [&] { return (guestStart = guest.takeStart()).has_value(); });
    check(guestStart.has_value(), "the guest receives the start");
    check(guest.startDelayMs() == 150.0f, "...with the co-op delay the host chose");
    check(host.coopDelayMs() >= 150.0f && host.coopDelayMs() <= 500.0f, "the host proposes a co-op delay between 150 and 500 ms");
    if (guestStart) {
        const double diffMs = std::fabs(double(int64_t(*guestStart) - int64_t(hostStart))) / 1e6;
        std::printf("    host and guest start times differ by %.3f ms\n", diffMs);
        check(diffMs < 5.0, "both start at the same instant (loopback, under 5 ms)");
    }
    host.sendAbort("test");
    std::optional<std::string> why;
    pump(host, guest, [&] { return (why = guest.takeAbort()).has_value(); });
    check(why && *why == "test", "an abort arrives with its reason");

    std::printf("online: inputs\n");
    constexpr int count = 2000;
    for (int i = 0; i < count; ++i)
        host.sendInput({online::Input::Kind(1 + i % 6), float(i) * 0.5f, float(i % 5)});
    std::vector<online::Input> got;
    pump(host, guest, [&] {
        auto v = guest.takeInputs();
        got.insert(got.end(), v.begin(), v.end());
        return int(got.size()) >= count;
    });
    bool inOrder = int(got.size()) == count;
    for (int i = 0; inOrder && i < count; ++i)
        inOrder = got[size_t(i)].t == float(i) * 0.5f && int(got[size_t(i)].kind) == 1 + i % 6 && got[size_t(i)].value == float(i % 5);
    check(inOrder, "2000 inputs arrive complete and in order");
    host.sendEnd({123456, 800, 77});
    std::optional<online::Result> end;
    pump(host, guest, [&] { return (end = guest.takeEnd()).has_value(); });
    check(end && end->score == 123456 && end->notes == 800 && end->longestStreak == 77, "the final result arrives");

    std::printf("online: leaving\n");
    host.close();
    check(pump(host, guest, [&] { return guest.state() == online::State::Closed; }), "a goodbye ends the other side without an error");
    check(!guest.failed(), "a goodbye is not a failure");
    guest.close();

    std::printf("online: bad peers\n");
    {
        online::Session h;
        check(h.host(port + 1, err), "a host listens again");
        net::TcpSocket raw;
        check(raw.connectTo("127.0.0.1", uint16_t(port + 1), err), "a raw client connects");
        online::Session dummy;
        for (int i = 0; i < 200 && h.state() != online::State::Handshake; ++i) {
            h.poll();
            std::string e;
            raw.connected(e);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const uint8_t garbage[] = {0xff, 0xff, 1, 2, 3};  // a frame longer than any message
        raw.send(garbage, sizeof garbage);
        pump(h, dummy, [&] { return h.failed(); }, 2000);
        check(h.failed(), "an oversized frame is refused");
        raw.close();
    }
    {
        online::Session h;
        check(h.host(port + 2, err), "a host listens (wrong-game test)");
        net::TcpSocket raw;
        raw.connectTo("127.0.0.1", uint16_t(port + 2), err);
        online::Session dummy;
        for (int i = 0; i < 200 && h.state() != online::State::Handshake; ++i) {
            h.poll();
            std::string e;
            raw.connected(e);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const uint8_t hello[] = {0x0c, 0x00, 1, 'N', 'O', 'P', 'E', 1, 0, 0, 0, 0, 0, 0};  // a hello with the wrong magic
        raw.send(hello, sizeof hello);
        pump(h, dummy, [&] { return h.failed(); }, 2000);
        check(h.failed() && h.error().find("não é um jogo Guitar Dream") != std::string::npos, "another program on the port is recognised");
    }
    {
        online::Session g;
        online::Session dummy;
        check(g.join("127.0.0.1", 28999, err), "a guest starts connecting to a closed port");
        pump(g, dummy, [&] { return g.failed(); }, 3000);
        check(g.failed(), "a closed port is reported as a failure");
        std::printf("    message: %s\n", g.error().c_str());
    }
    {
        online::Session g;
        check(!g.join("this-host-does-not-exist.invalid", port, err) || true, "an unknown host name does not hang");
    }

    lobbyChecks();
    coopChecks();
    replayChecks();

    std::printf("online: %d failed check(s)\n", failures);
    return failures;
}
