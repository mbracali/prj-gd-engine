// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Self-tests of the play rules (game/rules.*) on small made-up tracks.
#include <cmath>
#include <cstdio>

#include "app/registry.h"
#include "game/band.h"
#include "game/rules.h"

namespace gd00 {

namespace {

constexpr uint8_t G = 1, R = 2, Y = 4, B = 8, O = 16;

Note note(double t, uint8_t lanes, bool hopo = false, int phrase = -1, double len = 0) {
    Note n;
    n.time = t, n.lanes = lanes, n.hopo = hopo, n.phrase = phrase, n.length = len;
    return n;
}

// Steps the rules from `from` to `to` every 1/120 s with the same frets.
void run(PlayRules& r, double from, double to, uint8_t frets) {
    for (double t = from; t < to; t += 1.0 / 120) {
        PlayInput in;
        in.frets = frets;
        r.update(t, in);
    }
}
void strum(PlayRules& r, double t, uint8_t frets) {
    PlayInput in;
    in.frets = frets, in.strum = true;
    r.update(t, in);
}
void hit(PlayRules& r, double t, uint8_t pads) {
    PlayInput in;
    in.hits = pads;
    r.update(t, in);
}

bool check(bool ok, const char* what) {
    if (!ok) std::printf("  rules: %s\n", what);
    return ok;
}

SelfTest tStrumHopo("rules: guitar strum, HOPO tap, no double strum", [] {
    Track t;
    t.notes = {note(1.0, G), note(1.5, R), note(1.6, Y, true)};
    std::vector<Beat> beats;
    auto r = PlayRules::make(Part::Guitar, t, beats);
    run(*r, 0.9, 1.0, G);
    strum(*r, 1.0, G);
    run(*r, 1.0, 1.5, R);
    strum(*r, 1.5, R);
    run(*r, 1.51, 1.59, R);
    run(*r, 1.59, 1.62, Y);  // the HOPO: fret alone
    strum(*r, 1.63, Y);      // its strum: ignored
    run(*r, 1.64, 1.8, Y);
    const PlayStats& s = r->stats();
    return check(s.hit == 3, "3 hits") && check(s.overstrums == 0, "no overstrum") && check(s.streak == 3, "streak 3") &&
           check(r->stemOn(), "stem on");
});

// All five frets at once: a five-note chord (bits 0..4) is hit with all five
// held, sustained, and missed with four; held as a sustain it keeps scoring.
SelfTest tFiveChord("rules: a five-note chord (all lanes) hits and sustains", [] {
    Track t;
    const uint8_t all = G | R | Y | B | O;
    t.notes = {note(1.0, all, false, -1, 1.0), note(3.0, all), note(4.0, all)};
    std::vector<Beat> beats;
    auto r = PlayRules::make(Part::Guitar, t, beats);
    run(*r, 0.9, 1.0, all);
    strum(*r, 1.0, all);
    run(*r, 1.01, 1.5, all);
    bool ok = check(r->notes()[0].hitLanes == all, "chord hit") && check(r->notes()[0].sustaining, "sustaining");
    const int64_t mid = r->stats().score;
    run(*r, 1.5, 2.1, all);
    ok = ok && check(r->stats().score > mid, "sustain scores") && check(r->notes()[0].sustainCut < 0, "not cut");
    strum(*r, 3.0, all);
    run(*r, 3.01, 3.9, all);
    strum(*r, 4.0, all & ~O);  // four of five: wrong
    run(*r, 4.01, 4.3, 0);
    const PlayStats& s = r->stats();
    return ok && check(s.hit == 2, "2 hits") && check(r->notes()[2].missed, "4 of 5 frets misses");
});

SelfTest tOverstrumMiss("rules: guitar overstrum and miss", [] {
    Track t;
    t.notes = {note(1.0, G), note(4.0, B)};
    std::vector<Beat> beats;
    auto r = PlayRules::make(Part::Guitar, t, beats);
    strum(*r, 1.0, G);
    run(*r, 1.01, 2.0, 0);
    strum(*r, 2.0, 0);  // nothing there
    run(*r, 2.01, 4.3, 0);
    const PlayStats& s = r->stats();
    return check(s.hit == 1, "1 hit") && check(s.overstrums == 1, "1 overstrum") && check(s.missed == 1, "1 miss") &&
           check(!r->stemOn(), "stem off") && check(r->notes()[1].missed, "note 2 missed");
});

SelfTest tAnchoring("rules: anchoring on single notes, exact chords", [] {
    Track t;
    t.notes = {note(1.0, R), note(2.0, G | R)};
    std::vector<Beat> beats;
    auto r = PlayRules::make(Part::Guitar, t, beats);
    strum(*r, 1.0, G | R);      // lower fret held: OK
    run(*r, 1.01, 2.0, 0);
    strum(*r, 2.0, G | R | Y);  // an extra fret on a chord: no
    run(*r, 2.01, 2.3, 0);
    return check(r->notes()[0].hitLanes == R, "anchored single hit") && check(r->notes()[1].missed, "chord with extra fret missed");
});

SelfTest tMultipliers("rules: 4x guitar, 6x bass, Star Power doubles", [] {
    Track t;
    for (int i = 0; i < 60; ++i) t.notes.push_back(note(1.0 + i * 0.25, G, false, i < 4 ? i / 2 : -1));
    t.phrases = {{1.0, 1.25}, {1.5, 1.75}};
    std::vector<Beat> beats;
    bool ok = true;
    for (Part p : {Part::Guitar, Part::Bass}) {
        auto r = PlayRules::make(p, t, beats);
        for (int i = 0; i < 60; ++i) strum(*r, 1.0 + i * 0.25, G), run(*r, 1.01 + i * 0.25, 1.2 + i * 0.25, G);
        const PlayStats& s = r->stats();
        ok = ok && check(s.multiplier == (p == Part::Bass ? 6 : 4), "max multiplier") && check(s.energy >= 0.499f, "two phrases = half a meter");
        PlayInput in;
        in.sp = true;
        r->update(16.0, in);
        ok = ok && check(r->stats().active && r->stats().multiplier == (p == Part::Bass ? 12 : 8), "Star Power doubles");
    }
    return ok;
});

SelfTest tSustain("rules: a held sustain scores, a released one is cut", [] {
    Track t;
    t.notes = {note(1.0, G, false, -1, 1.0), note(3.0, G, false, -1, 1.0)};
    std::vector<Beat> beats;
    auto r = PlayRules::make(Part::Guitar, t, beats);
    strum(*r, 1.0, G);
    run(*r, 1.01, 2.2, G);
    const int64_t held = r->stats().score;  // 50 + 2 beats (0.5 s each) * 25
    strum(*r, 3.0, G);
    run(*r, 3.01, 3.3, G);
    run(*r, 3.3, 4.2, 0);
    return check(held >= 95 && held <= 105, "50 + 50 points") && check(r->notes()[1].sustainCut > 3.2, "cut when let go");
});

SelfTest tDrums("rules: drums gems, free overhits, fill activation", [] {
    Track t;
    t.notes = {note(1.0, kKick | R), note(1.5, Y), note(5.5, B), note(6.0, O), note(8.0, R)};
    t.phrases = {{1.0, 1.5}, {1.5, 1.5}};
    t.notes[0].phrase = 0, t.notes[1].phrase = 1;
    t.fills = {{5.0, 6.0}};
    std::vector<Beat> beats;
    auto r = PlayRules::make(Part::Drums, t, beats);
    hit(*r, 1.0, kKick);
    hit(*r, 1.02, R);
    hit(*r, 1.2, Y);  // nothing there: free
    hit(*r, 1.5, Y);
    for (double x = 1.6; x < 5.9; x += 0.01) hit(*r, x, 0);
    const bool shown = r->fillShown(0) && r->notes()[2].hidden;
    hit(*r, 6.0, O);  // the crash closing the fill
    for (double x = 6.1; x < 8.5; x += 0.01) hit(*r, x, 0);
    const PlayStats& s = r->stats();
    return check(s.hit == 3, "3 gems hit") && check(shown, "fill shown, its notes free") && check(s.phrasesHit == 2, "2 phrases") &&
           check(s.active, "Overdrive from the fill") && check(s.missed == 1, "the last red missed");
});

SelfTest tWhammy("rules: whammy moves fill Star Power on a phrase sustain, a still bar does not", [] {
    Track t;
    t.notes = {note(1.0, G, false, 0, 4.0), note(6.0, G, false, -1, 4.0)};
    t.phrases = {{1.0, 5.0}};
    std::vector<Beat> beats;
    auto still = PlayRules::make(Part::Guitar, t, beats);
    auto moved = PlayRules::make(Part::Guitar, t, beats);
    for (PlayRules* r : {still.get(), moved.get()}) {
        PlayInput in;
        in.frets = G, in.strum = true;
        r->update(1.0, in);
    }
    bool sawWhammy = false;
    for (double x = 1.0 + 1.0 / 240; x < 4.9; x += 1.0 / 240) {  // a slow push at 240 FPS: under 0.004 a frame
        PlayInput in;
        in.frets = G, in.whammy = 1.0f;  // held all the way down: no move
        still->update(x, in);
        in.whammy = 0.5f + 0.5f * float(std::sin(x * 3.0));
        moved->update(x, in);
        sawWhammy = sawWhammy || moved->whammying();
    }
    return check(sawWhammy, "a slow whammy counts as moving") && check(!still->whammying(), "a still bar is not whammying") &&
           check(moved->stats().energy > still->stats().energy + 0.2f, "whammy fills the meter") &&
           check(still->stats().energy < 0.26f, "no whammy: the phrase's quarter only");
});

// Player 0 misses everything and fails; player 1 completes two phrases, then
// their Star Power saves player 0. Saves run out after kMaxSaves; alone, a fail
// is the band's.
SelfTest tBandSave("rules: band, a failed player saved by a teammate's Star Power", [] {
    Track ta, tb;
    for (int i = 0; i < 40; ++i) ta.notes.push_back(note(1.0 + i * 0.2, G));
    tb.notes = {note(1.0, G, false, 0), note(1.5, G, false, 1)};
    tb.phrases = {{1.0, 1.0}, {1.5, 1.5}};
    std::vector<Beat> beats;
    Band band;
    band.add(PlayRules::make(Part::Guitar, ta, beats));
    band.add(PlayRules::make(Part::Guitar, tb, beats));
    std::vector<PlayInput> in(2);
    bool wentOut = false;
    for (double x = 0.9; x < 6.0; x += 1.0 / 120) {
        in[1] = {};
        in[1].frets = G;
        in[1].strum = std::fabs(x - 1.0) < 0.004 || std::fabs(x - 1.5) < 0.004;
        in[1].sp = std::fabs(x - 5.5) < 0.004;
        band.update(x, in);
        wentOut = wentOut || band.out(0);
    }
    bool saved = false;
    for (const BandEvent& e : band.takeBandEvents()) saved = saved || (e.kind == BandEvent::Saved && e.player == 0 && e.by == 1);
    const bool ok = check(wentOut, "player 0 went out") && check(saved && !band.out(0), "saved by player 1") &&
                    check(!band.player(0).stats().failed, "player 0 back in") && check(band.savesLeft() == 1, "one save left") &&
                    check(!band.failed(), "the band plays on");

    // Nobody saves: the band fails after the window.
    Band late;
    late.add(PlayRules::make(Part::Guitar, ta, beats));
    late.add(PlayRules::make(Part::Guitar, tb, beats));
    std::vector<PlayInput> none(2);
    double outAt = -1;
    for (double x = 0.9; x < 30 && !late.failed(); x += 1.0 / 60) {
        late.update(x, none);
        if (outAt < 0 && late.out(0)) outAt = x;
    }
    // Alone: failing is the band failing, at once.
    Band solo;
    solo.add(PlayRules::make(Part::Guitar, ta, beats));
    double soloFail = -1;
    for (double x = 0.9; x < 10 && soloFail < 0; x += 1.0 / 60) {
        solo.update(x, none);
        if (solo.failed()) soloFail = x;
    }
    return ok && check(late.failed() && outAt > 0, "unsaved: the band fails") && check(soloFail > 0 && soloFail < 4.5, "solo fail = band fail");
});

}  // namespace

}  // namespace gd00
