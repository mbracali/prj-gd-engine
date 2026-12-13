// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/selftest_play.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "game/faceoff_volume.h"
#include "game/autoplay.h"
#include "game/chart.h"
#include "game/match.h"
#include "game/note_track.h"
#include "game/player.h"
#include "game/tuning.h"
#include "game/song_db.h"
#include "script/globals.h"
#include "script/natives_core.h"
#include "script/vm.h"
#include "ui/song_screen.h"

namespace {

// Plays one part / difficulty at 60 Hz from 2 s before the first note to 3 s
// after the last; true when every note was hit with no overstrum.
bool playOnce(const NoteTrack& track, const Tuning& tu, int diff, bool tap, PlayTotals& t, std::string& why) {
    Player p(track, tu, diff, false);
    Autoplay ap(track, tap);
    if (track.notes.empty()) return true;
    const double frame = 1000.0 / 60.0;
    const double start = track.notes.front().time - 2000.0, end = track.notes.back().time + track.notes.back().length + 3000.0;
    p.setSongLengthMs(end);
    for (double now = start; now < end; now += frame) p.frame(now, frame, ap.input(now, frame, p));
    const PlayerStats& s = p.stats();
    if (s.notesHit != int(track.notes.size()) || s.misses || s.overstrums || s.failed) {
        why = std::string(tap ? "tapping HOPOs" : "strumming") + ": hit " + std::to_string(s.notesHit) + " of " +
              std::to_string(track.notes.size()) + ", " + std::to_string(s.misses) + " missed, " + std::to_string(s.overstrums) +
              " overstrums";
        if (std::getenv("GD06_SELFTEST_TRACE")) {
            int first = -1;
            for (const PlayerEvent& e : p.events())
                if (e.kind == PlayerEvent::Kind::Miss || e.kind == PlayerEvent::Kind::Overstrum) { first = e.note; break; }
            for (const PlayerEvent& e : p.events())
                if (e.note >= first - 3 && e.note <= first + 3)
                    std::printf("  trace: event %d note %d at %.1f ms\n", int(e.kind), e.note, e.atMs);
        }
        for (const PlayerEvent& e : p.events())
            if (e.kind == PlayerEvent::Kind::Miss || e.kind == PlayerEvent::Kind::Overstrum) {
                why += ", first at note " + std::to_string(e.note) + " (" + std::to_string(e.note >= 0 && size_t(e.note) < track.notes.size() ? track.notes[size_t(e.note)].time : -1) + " ms)";
                break;
            }
        return false;
    }
    if (tap) t.hopos += size_t(s.hopoHits);
    else t.score += s.score;
    t.phrasesCaptured += size_t(s.phrasesCaptured);
    return true;
}

// #69: Enhanced > Audio / Video Calibration with a large heard delay
// (wireless headphones, a soundbar). The judge's input offset is the
// song's - (lag_calibration + the audio delay), as the app sets it; the
// notes are played when they are heard (note time + the audio delay):
// every note hit, and the highway drawn at the song time - the audio delay
// + the video delay (the note on the line when heard). No delay: no change.
// Played on the chart's time under +180 ms, notes are missed.
int playLate(const NoteTrack& track, const Tuning& tu, double audioMs, double playedLateMs) {
    Player p(track, tu, 3, true, float(0.0 - audioMs));
    Autoplay ap(track, false);
    const double frame = 1000.0 / 60.0;
    const double start = track.notes.front().time - 2000.0, end = track.notes.back().time + track.notes.back().length + 3000.0 + audioMs;
    p.setSongLengthMs(end);
    for (double now = start; now < end; now += frame) p.frame(now, frame, ap.input(now - playedLateMs, frame, p));
    const PlayerStats& s = p.stats();
    return s.misses || s.overstrums ? -1 : s.notesHit;
}

bool calibration(const NoteTrack& track, const Tuning& tu, PlayTotals& t, std::string& why) {
    if (track.notes.empty()) return true;
    const int total = int(track.notes.size());
    struct Case { double audio, video; } cases[] = {{0, 0}, {180, 0}, {180, 60}, {-60, 0}, {300, 100}};
    for (const Case& c : cases) {
        ++t.calibrationRuns;
        SongSetup setup;
        setup.audioOffsetMs = c.audio, setup.videoOffsetMs = c.video;
        const double gem = track.notes[track.notes.size() / 2].time;
        const double drawn = (gem + c.audio) + setup.drawOffsetMs();  // the highway's time when the note is heard
        const int hit = playLate(track, tu, c.audio, c.audio);
        if (hit != total || std::abs(drawn - (gem + c.video)) > 0.01) {
            ++t.calibrationFails;
            why = "calibration audio " + std::to_string(int(c.audio)) + " ms, video " + std::to_string(int(c.video)) + " ms: hit " +
                  std::to_string(hit) + " of " + std::to_string(total) + ", drawn " + std::to_string(drawn - gem) + " ms off";
            return false;
        }
    }
    ++t.calibrationRuns;
    if (playLate(track, tu, 180, 0) == total || SongSetup{}.drawOffsetMs() != 0.0) {
        ++t.calibrationFails;
        why = "calibration: +180 ms played on the chart's time still hit every note";
        return false;
    }
    return true;
}

// GD06-108: autoplay holds the first sustain with at least 400 ms of hold
// and no note within check_time_early of its middle; one extra strum there
// is an overstrum that ends the sustain (0x829E4C80 -> 0x8211C9D0's
// released path [C 0x8211FA14, 0x8211C9D0]): one overstrum, the note's
// SustainLost, no sustain held after it and no score until the next note.
// True when the chart has no such sustain or the cut behaves.
bool overstrumCut(const NoteTrack& track, const Tuning& tu, PlayTotals& t, std::string& why) {
    const double E = tu.checkTimeEarly * 1000.0;
    int target = -1;
    double strumAt = 0;
    for (size_t i = 0; i + 1 < track.notes.size(); ++i) {
        const TrackNote& n = track.notes[i];
        if (!n.sustain || n.holdMs < 400) continue;
        const double mid = n.time + n.holdMs / 2.0;
        if (double(track.notes[i + 1].time) - mid <= E + 100) continue;
        target = int(i), strumAt = mid;
        break;
    }
    if (target < 0) return true;
    Player p(track, tu, 3, true);
    Autoplay ap(track, false);
    const double frame = 1000.0 / 60.0;
    const double nextAt = track.notes[size_t(target) + 1].time;
    p.setSongLengthMs(nextAt + 1000);
    bool injected = false, held = false;
    long long scoreAfter = -1;
    int afterFrames = 0;
    for (double now = track.notes.front().time - 2000.0; now < nextAt - E - 2 * frame; now += frame) {
        FrameInput in = ap.input(now, frame, p);
        if (!injected && now >= strumAt) {
            held = p.sustaining() == target;
            in.strum = true, injected = true;
        }
        p.frame(now, frame, in);
        // The hold step of the frame after the overstrum still runs steps 1
        // and 2 (the kill takes the released path, G-33 frame order); from
        // then on nothing is paid.
        if (injected && ++afterFrames == 2) scoreAfter = p.stats().score;
    }
    bool lost = false;
    for (const PlayerEvent& e : p.events()) lost = lost || (e.kind == PlayerEvent::Kind::SustainLost && e.note == target);
    ++t.overstrumCuts;
    if (held && p.stats().overstrums == 1 && lost && p.sustaining() < 0 && p.stats().score == scoreAfter) return true;
    ++t.overstrumCutFails;
    why = "overstrum during the sustain of note " + std::to_string(target) + ": held " + std::to_string(held) + ", overstrums " +
          std::to_string(p.stats().overstrums) + ", lost " + std::to_string(lost) + ", still held " + std::to_string(p.sustaining() >= 0) +
          ", score " + std::to_string(scoreAfter) + " -> " + std::to_string(p.stats().score);
    return false;
}

// C10-01 / C10-02 (gameplay-bass.md 2, gameplay-guitar.md 11, gameplay-2p.md 5):
// two players on one track, partnered with the co-op rules.
//  - p2_career (coopWhammyAdd false): each star power gain stays with its
//    player (p2 misses every 2nd note, so the meters part) and p1 drains at
//    the one-player rate; p2_coop / p2_quickplay (true): the meters stay equal.
//  - Either: an overstrum by p1 sets both players' runs to 0 and changes no
//    note count of the partner.
bool coopRules(const NoteTrack& track, const Tuning& tu, PlayTotals& t, std::string& why) {
    if (track.notes.size() < 20) return true;
    const double frame = 1000.0 / 60.0, E = tu.checkTimeEarly * 1000.0;
    double strumAt = -1;
    for (size_t i = 8; i + 1 < track.notes.size(); ++i) {
        const TrackNote& n = track.notes[i];
        if (n.sustain || double(track.notes[i + 1].time) - double(n.time) < 2 * E + 300) continue;
        strumAt = (double(n.time) + double(track.notes[i + 1].time)) / 2.0;
        break;
    }
    const double end = track.notes.back().time + track.notes.back().length + 3000.0, start = track.notes.front().time - 2000.0;
    for (bool shared : {false, true}) {
        PlayerRules r;
        r.coop = true, r.negativeHealth = true, r.canFail = false, r.coopWhammyAdd = shared;
        Player a(track, tu, 3, true), b(track, tu, 3, true);
        a.setRules(r), b.setRules(r), a.setPartner(&b), b.setPartner(&a);
        a.setSongLengthMs(end), b.setSongLengthMs(end);
        Autoplay pa(track, false), pb(track, false);
        int unequal = 0, drainFrames = 0, drainWrong = 0, runsBefore = 0, runsAfterA = -1, runsAfterB = -1, hitB = 0, totalB = 0, overB = 0, overA = 0, totA = 0, hitA = 0;
        bool strummed = false, activated = false;
        for (double now = start; now < end; now += frame) {
            pb.setMissEvery(strumAt >= 0 && now > strumAt - 1500 && now < strumAt + 200 ? 0 : 2);  // p2 plays clean around the strum
            FrameInput ia = pa.input(now, frame, a), ib = pb.input(now, frame, b);
            if (!strummed && strumAt >= 0 && now >= strumAt && a.stats().currentRun > 0 && b.stats().currentRun > 0 && now < strumAt + 3 * frame) {
                runsBefore = std::min(a.stats().currentRun, b.stats().currentRun);
                hitB = b.stats().notesHit, totalB = b.stats().totalNotes, overB = b.stats().overstrums;
                ia.strum = true, strummed = true;
            }
            const float sp0 = a.stats().starPower;
            const bool act0 = a.stats().starPowerActive;
            a.frame(now, frame, ia), b.frame(now, frame, ib);
            if (strummed && runsAfterA < 0) runsAfterA = a.stats().currentRun, runsAfterB = b.stats().currentRun, overA = b.stats().overstrums, totA = b.stats().totalNotes, hitA = b.stats().notesHit;
            if (a.stats().starPower != b.stats().starPower) ++unequal;
            if (act0 && a.stats().starPowerActive && a.stats().starPower < sp0) {
                const float measure = std::max(1.0f, track.measureAt(float(now - frame + 50.0)));
                const float rate = shared ? tu.starPowerDrainRateCoop : tu.starPowerDrainRate;
                const float want = std::max(0.0f, sp0 - (rate * 1000.0f) * (float(frame / 1000.0) / measure));
                ++drainFrames, drainWrong += a.stats().starPower != want ? 1 : 0;
            }
            if (!activated && a.stats().starPower >= 50 && !a.stats().starPowerActive) { a.activateStarPower(now); if (shared) b.activateStarPower(now); activated = true; }
            a.clearEvents(), b.clearEvents();
        }
        ++t.coopRuleCases;
        const char* mode = shared ? "co-op" : "co-op career";
        if (shared ? unequal != 0 : (unequal == 0 && !track.phrases.empty())) {
            why = std::string(mode) + ": star power meters " + (shared ? "differ on " + std::to_string(unequal) + " frames" : "never part");
            return false;
        }
        if (drainWrong) {
            why = std::string(mode) + ": " + std::to_string(drainWrong) + " of " + std::to_string(drainFrames) + " drain frames off the " + (shared ? "co-op" : "one-player") + " rate";
            return false;
        }
        t.coopRuleDrain += size_t(drainFrames);
        if (strummed) ++t.coopRuleStrums;
        if (strummed && (runsBefore <= 0 || runsAfterA != 0 || runsAfterB != 0 || overA != overB || totA != totalB || hitA != hitB)) {
            why = std::string(mode) + ": an overstrum by player 1 left runs " + std::to_string(runsAfterA) + " / " + std::to_string(runsAfterB) +
                  " (want 0 / 0), strummed " + std::to_string(strummed) + ", before " + std::to_string(runsBefore) + ", b overstrums " + std::to_string(b.stats().overstrums) + " vs " + std::to_string(overB) + ", total " + std::to_string(totA) + " vs " + std::to_string(totalB);
            return false;
        }
    }
    return true;
}

// Input during the lead-in (gameplay-guitar.md 1): the frames from line 0
// (-8.0 s + delta) on, as the tapes step them. Frets, whammy and Star Power
// presses every frame change nothing; a strum every 30 lines does nothing
// while the song time is not above 0, and from the first frame above 0 each
// one before the first note's window is a wrong strum (-0.048 each, no
// other change). The first note is still hit.
bool strumBeforeFirst(const NoteTrack& track, const Tuning& tu, std::string& why) {
    if (track.notes.empty()) return true;
    const double E = tu.checkTimeEarly * 1000.0, first = track.notes.front().time;
    Player p(track, tu, 3, false);
    Autoplay ap(track, false);
    const double dt = double(1.0f / 60.0f) * 1000.0;  // the float32 1/60 s
    p.setSongLengthMs(first + 2000);
    int before = 0, after = 0;
    bool changedBefore = false;
    double t = -8.0;
    for (long line = 0;; ++line) {
        t += double(1.0f / 60.0f);
        const double now = t * 1000.0;
        if (now >= first + 500.0) break;
        FrameInput in = ap.input(now, dt, p);
        const bool lead = now < first - E - 2 * dt;
        if (lead) {
            in.frets = uint8_t(line % 32), in.whammy = float(line % 7) / 7.0f, in.starPower = line % 3 == 0;
            if (line % 30 == 0 && (now <= 0 || after < 3)) in.strum = true, ++(now > 0 ? after : before);  // 3 after 0: the meter far from 0
        }
        const PlayerStats s0 = p.stats();
        p.frame(now, dt, in);
        const PlayerStats& s = p.stats();
        if (lead && now <= 0 && (s.health != s0.health || s.overstrums != s0.overstrums || s.score != s0.score || s.currentRun != s0.currentRun ||
                                 s.starPower != s0.starPower))
            changedBefore = true;
    }
    const PlayerStats& s = p.stats();
    if (before > 0 && after > 0 && !changedBefore && s.overstrums == after && s.notesHit >= 1 && s.starPower == 0) return true;
    why = "lead-in input: " + std::to_string(before) + " strums at song time <= 0 (changed something: " + std::to_string(changedBefore) +
          "), " + std::to_string(after) + " after 0, " + std::to_string(s.overstrums) + " overstrums, " + std::to_string(s.notesHit) +
          " hit";
    return false;
}

// G-21 tilt (gameplay-guitar.md 11, the tilt tapes), at star power 50 before
// the first note, fed raw right stick Y: tiltReading's table points (b1 0, 1
// -1.0; 2 -0.987012982; 77 -0.012987013; 78 .. 178 0; 179 0.012987013; 255
// +1.0); RY 32767 or 32256 (-1.0) on 3 frames in a row deploys on the 3rd, 2
// frames do not; RY 32000 (-0.987) and -32768 (+1.0) on 6 frames never; a
// frame off -1.0 resets the count; a kind B controller does not.
// G-28 grace / G-34 window: easy misses with the meter <= 0.5 before 20% of
// the song end do nothing; at speed 0.5 a strum 80 ms early (window 58 ms)
// is a wrong strum, at 1.0 a hit.
bool tiltGraceSpeed(const NoteTrack& track, const Tuning& tu, std::string& why) {
    if (track.notes.size() < 2 || track.notes.front().time < 3000) return true;
    const double dt = 1000.0 / 60.0, first = track.notes.front().time;
    auto tiltRun = [&](std::initializer_list<int> vals, bool device) {
        Player p(track, tu, 3, true);
        p.setStarPowerAmount(50);
        double now = first - 2000;
        int frame = 0, at = -1;
        for (int ry : vals) {
            FrameInput in;
            in.tiltDevice = device, in.tiltValue = tiltReading(ry);
            p.frame(now, dt, in);
            if (at < 0 && p.stats().starPowerActive) at = frame;
            now += dt, ++frame;
        }
        return at;
    };
    {
        // b1 = (32767 - RY) >> 8: RY = 32767 - 256 x b1 gives that b1.
        const struct { int b1; float want; } pts[] = {{0, -1.0f}, {1, -1.0f}, {2, -0.987012982f}, {77, -0.012987013f}, {78, 0.0f},
                                                     {128, 0.0f}, {178, 0.0f}, {179, 0.012987013f}, {255, 1.0f}};
        for (const auto& pt : pts)
            if (const float got = tiltReading(32767 - 256 * pt.b1); got != pt.want)
                return why = "tilt: b1 " + std::to_string(pt.b1) + " reads " + std::to_string(got), false;
        if (tiltReading(-32768) != 1.0f || tiltReading(32256) != -1.0f || tiltReading(32255) == -1.0f)
            return why = "tilt: RY edges (-32768, 32256, 32255)", false;
    }
    if (int a = tiltRun({0, 32767, 32767}, true); a != -1) return why = "tilt: 2 frames deployed on frame " + std::to_string(a), false;
    if (int a = tiltRun({0, 32767, 32767, 32767, 0}, true); a != 3) return why = "tilt: 3 frames deployed on frame " + std::to_string(a) + ", want 3", false;
    if (int a = tiltRun({0, 32256, 32256, 32256}, true); a != 3) return why = "tilt: RY 32256 deployed on frame " + std::to_string(a) + ", want 3", false;
    if (int a = tiltRun({32000, 32000, 32000, 32000, 32000, 32000}, true); a != -1) return why = "tilt: -0.987 deployed on frame " + std::to_string(a), false;
    if (int a = tiltRun({-32768, -32768, -32768, -32768, -32768, -32768}, true); a != -1) return why = "tilt: +1.0 deployed on frame " + std::to_string(a), false;
    if (int a = tiltRun({32767, 32767, 32000, 32767, 32767, 32767}, true); a != 5) return why = "tilt: a frame off -1.0 did not reset (frame " + std::to_string(a) + ")", false;
    if (int a = tiltRun({32767, 32767, 32767, 32767, 32767}, false); a != -1) return why = "tilt: a kind B controller deployed", false;
    // Grace: easy, meter 0.5, a miss at song time 0 + note: no change below 20% of E.
    {
        Player p(track, tu, 0, false);
        p.setSongLengthMs(first * 20.0);  // 20% of E = 4 x first: the first miss is inside
        p.setHealth(0.5f);
        for (double now = first - 1000; now < first + 400; now += dt) p.frame(now, dt, FrameInput{});
        if (p.stats().misses < 1 || p.stats().health != 0.5f) return why = "grace: easy miss at meter 0.5 changed it to " + std::to_string(p.stats().health), false;
        Player q(track, tu, 0, false);
        q.setSongLengthMs(first * 20.0);
        q.setHealth(0.51f);
        for (double now = first - 1000; now < first + 400; now += dt) q.frame(now, dt, FrameInput{});
        if (q.stats().health >= 0.51f) return why = "grace: easy miss at meter 0.51 did not lose", false;
    }
    // Window x speed: strum the first note 80 ms early.
    for (float speed : {1.0f, 0.5f}) {
        Player p(track, tu, 3, true);
        p.setSpeed(speed);
        p.setSongLengthMs(first + 2000);
        const double strumAt = first - 80;
        for (double now = first - 1000; now < first + 30; now += dt) {
            FrameInput in;
            if (now >= strumAt && now < strumAt + dt) in.frets = track.notes.front().frets, in.strum = true;
            p.frame(now, dt, in);
        }
        const bool hit = p.stats().notesHit >= 1;
        if (hit != (speed == 1.0f))
            return why = "speed " + std::to_string(speed) + ": a strum 80 ms early " + (hit ? "hit" : "did not hit"), false;
    }
    return true;
}

// Enhanced > Accessibility > Easy Chords (GDALL-039): the first chord with
// room around it, strummed with `frets` held. Off (the default, as the
// original) one fret of the chord misses; on, any part of it hits and scores
// as the whole chord, a fret outside it misses, and the chord's sustain lasts
// on one of its frets. True when the chart has no such chord or every case holds.
bool easyChords(const NoteTrack& track, const Tuning& tu, PlayTotals& t, std::string& why) {
    int target = -1;
    for (size_t i = 1; i + 1 < track.notes.size(); ++i) {
        const TrackNote& n = track.notes[i];
        if (!n.chord() || n.hopo || n.frets == 0x1f || n.time - track.notes[i - 1].time < 400 || track.notes[i + 1].time - n.time < 400 ||
            (n.sustain && track.notes[i + 1].time - (n.time + n.holdMs) < 200))
            continue;
        target = int(i);
        break;
    }
    if (target < 0) return true;
    const TrackNote& n = track.notes[size_t(target)];
    const double frame = 1000.0 / 60.0, at = n.time;
    uint8_t low = 0;
    for (int b = 0; b < 5 && !low; ++b)
        if (n.frets & (1u << b)) low = uint8_t(1u << b);
    uint8_t outside = 0;
    for (int b = 0; b < 5 && !outside; ++b)
        if (!(n.frets & (1u << b))) outside = uint8_t(1u << b);
    struct Run { bool hit; long long score; };
    // `release`: the frets let go after 50 ms (the sustain's test).
    auto run = [&](bool easy, uint8_t frets, uint8_t release = 0) {
        const bool keep = Player::easyChords;
        Player::easyChords = easy;
        Player p(track, tu, 3, true);
        p.setSongLengthMs(at + 4000);
        p.startAt(at - 300);  // the notes before it are not played
        bool strummed = false;
        const double end = n.sustain ? at + n.holdMs + 50 : at + 300;
        for (double now = at - 600; now < end; now += frame) {
            FrameInput in;
            if (now >= at - 50) in.frets = frets;
            if (release && now >= at + 50) in.frets = uint8_t(frets & ~release);
            if (!strummed && now >= at) in.strum = true, strummed = true;
            p.frame(now, frame, in);
        }
        Player::easyChords = keep;
        bool hit = false;
        for (const PlayerEvent& e : p.events()) hit = hit || (e.kind == PlayerEvent::Kind::Hit && e.note == target);
        return Run{hit, (long long)p.stats().score};
    };
    std::string bad;
    const Run full = run(false, n.frets), offOne = run(false, low), onFull = run(true, n.frets), onOne = run(true, low);
    if (!full.hit) bad += "off: the whole chord missed; ";
    if (offOne.hit) bad += "off: one fret of the chord hit; ";
    if (!onFull.hit || onFull.score != full.score) bad += "on: the whole chord changed; ";
    if (!onOne.hit || onOne.score != full.score) bad += "on: one fret did not hit as the whole chord; ";
    if (run(true, uint8_t(low | outside)).hit) bad += "on: a fret outside the chord hit; ";
    if (run(true, outside).hit) bad += "on: only a fret outside the chord hit; ";
    if (n.sustain && n.holdMs >= 300) {
        const Run cutOn = run(true, n.frets, uint8_t(n.frets & ~low)), cutOff = run(false, n.frets, uint8_t(n.frets & ~low));
        if (cutOn.score != full.score || cutOff.score >= full.score) bad += "on: the sustain did not last on one of its frets; ";
    }
    {
        // Frets that strum (a joypad, Require Strum off): the chord's first fret
        // hits it, the next fret of it pressed two frames later is no overstrum.
        const bool keep = Player::easyChords;
        Player::easyChords = true;
        Player p(track, tu, 3, true);
        p.setSongLengthMs(at + 4000);
        p.startAt(at - 300);
        uint8_t second = uint8_t(n.frets & ~low);
        second = uint8_t(second & (~second + 1));
        uint8_t held = 0;
        int step = 0;
        for (double now = at - 600; now < at + 300; now += frame) {
            FrameInput in;
            bool press = false;
            if (now >= at - 10 && step == 0) held |= low, press = true, step = 1;
            else if (step >= 1 && step < 3) ++step;
            else if (step == 3) held |= second, press = true, step = 4;
            in.frets = held, in.strum = press, in.fretStrum = press;
            p.frame(now, frame, in);
        }
        Player::easyChords = keep;
        bool hit = false;
        for (const PlayerEvent& e : p.events()) hit = hit || (e.kind == PlayerEvent::Kind::Hit && e.note == target);
        if (!hit || p.stats().overstrums != 0) bad += "on, frets that strum: the chord's next fret was an overstrum; ";
    }
    ++t.easyChordRuns;
    if (bad.empty()) return true;
    ++t.easyChordFails;
    why = "easy chords (note " + std::to_string(target) + "): " + bad;
    return false;
}

}  // namespace

// The guitar input step's rows (gameplay-notes-r2.md R3, guitar controller),
// on the chart's own notes, one scenario a fresh player:
// G-08: frets formed 1 / 2 / 3 frames after the strum: hit, hit, no hit; one
//   frame before: hit; only 2 frames before (33 ms > 25): no hit.
// G-16: a wrong-fret strum with the note in reach: no event when its 34 ms
//   run out; two wrong strums 1 frame apart: one missed_note, the note not
//   passed (a right strum 4 frames later hits it).
// G-09: a chord strummed with an extra higher fret: no hit; a single note
//   with an extra lower fret: hit.
// G-26: a hit while star power is active gains health_change_star.
// G-23 round 9: an overstrum with no note in reach mid phrase loses the
// phrase (keyed on the window: the last passed note is inside the current one).
// G-17 / G-19: a single move of the bar on a held star sustain gains 5 frames.
bool inputRows(const NoteTrack& track, const Tuning& tu, std::string& why) {
    const auto& notes = track.notes;
    const double dt = 1000.0 / 60.0;
    auto spaced = [&](size_t i) {
        return (i == 0 || notes[i].time - notes[i - 1].time >= 1000) && (i + 1 >= notes.size() || notes[i + 1].time - notes[i].time >= 400);
    };
    // Plays note i's surroundings to `until`, starting 900 ms before it (the
    // earlier notes skipped, startAt); `feed(rel, in)` gives every frame's
    // input, frame 0 the first at note - 30 ms or later; `setup` runs first.
    float preHealth = 0;  // the meter before frame 0
    auto run = [&](size_t i, double until, auto feed, auto setup) {
        Player p(track, tu, 3, false);
        p.setSongLengthMs(notes.back().time + 3000.0);
        p.startAt(notes[i].time - 900.0);
        setup(p);
        std::vector<double> nows;
        for (double now = notes[i].time - 900.0; now < until; now += dt) nows.push_back(now);
        const long zero = long(std::find_if(nows.begin(), nows.end(), [&](double v) { return v >= notes[i].time - 30.0; }) - nows.begin());
        for (long j = 0; j < long(nows.size()); ++j) {
            FrameInput in{};
            const long rel = j - zero;
            if (rel == 0) preHealth = p.stats().health;
            feed(rel, in);
            p.frame(nows[size_t(j)], dt, in);
        }
        return p.stats();
    };
    auto none = [](Player&) {};
    // A single spaced note below orange, not first.
    size_t single = notes.size();
    for (size_t i = 1; i < notes.size(); ++i)
        if (!notes[i].chord() && !notes[i].sustain && notes[i].frets < 16 && spaced(i)) {
            single = i;
            break;
        }
    if (single < notes.size()) {
        const size_t i = single;
        const uint8_t fret = notes[i].frets, wrong = uint8_t(fret << 1);
        const double until = notes[i].time + 50.0;
        // G-08: frets formed k frames after the strum (k < 0: before);
        // k = -2 held on that frame only (33 ms before: not a candidate).
        for (int k : {-2, -1, 1, 2, 3}) {
            const PlayerStats st = run(i, until, [&](long f, FrameInput& in) {
                in.strum = f == 0;
                if (k == -2 ? f == -2 : f >= k) in.frets = fret;
            }, none);
            const bool want = k == -1 || k == 1 || k == 2;
            if ((st.notesHit == 1 && st.misses == 0) != want || st.overstrums != 0) {
                why = "G-08: frets " + std::to_string(k) + " frames from the strum: " + std::to_string(st.notesHit) + " hit, " +
                      std::to_string(st.misses) + " misses, " + std::to_string(st.overstrums) + " overstrums, want hit " + std::to_string(want);
                return false;
            }
        }
        {
            const PlayerStats st = run(i, until, [&](long f, FrameInput& in) {
                in.strum = f == 0;
                in.frets = wrong;
            }, none);
            if (st.overstrums != 0 || st.misses != 0 || st.notesHit != 0) {
                why = "G-16: a wrong-fret strum in reach: " + std::to_string(st.overstrums) + " overstrums, " + std::to_string(st.misses) +
                      " misses, want none";
                return false;
            }
        }
        {
            // The right strum on frame 5, once the second strum's 34 ms ran
            // out (frames +2, +3), before the late miss (note + 100 ms).
            const PlayerStats st = run(i, notes[i].time + 95.0, [&](long f, FrameInput& in) {
                in.strum = f == 0 || f == 1 || f == 5;
                in.frets = f >= 5 ? fret : wrong;
            }, none);
            if (st.misses != 1 || st.notesHit != 1 || st.overstrums != 0) {
                why = "G-16: two wrong strums 1 frame apart, then a right one: " + std::to_string(st.misses) + " misses, " +
                      std::to_string(st.notesHit) + " hit, " + std::to_string(st.overstrums) + " overstrums, want 1, 1, 0";
                return false;
            }
        }
        if (fret > 1) {
            const PlayerStats st = run(i, until, [&](long f, FrameInput& in) {
                in.strum = f == 0;
                in.frets = uint8_t(fret | 1);
            }, none);
            if (st.notesHit != 1) {
                why = "G-09: a single note with an extra lower fret not hit";
                return false;
            }
        }
        {
            // G-26: star power deployed 40 frames before.
            const PlayerStats st = run(i, until, [&](long f, FrameInput& in) {
                in.starPower = f == -40;
                in.strum = f == 0;
                if (f >= -1) in.frets = fret;
            }, [](Player& p) { p.setStarPowerAmount(100); });
            const float h0 = preHealth;
            float want = tu.healthStar[3];
            if (h0 <= tu.healthPoorMedium) want *= tu.healthRedMulti;
            else if (h0 >= tu.healthMediumGood) want *= tu.healthGreenMulti;
            want = std::min(2.0f, h0 + want);
            if (!st.starPowerActive || st.notesHit != 1 || st.health != want) {
                why = "G-26: a hit with star power active: health " + std::to_string(st.health) + ", want " + std::to_string(want) +
                      " (active " + std::to_string(st.starPowerActive) + ", hit " + std::to_string(st.notesHit) + ")";
                return false;
            }
        }
    }
    // G-17 / G-19: a held star sustain; the bar moved once (rest -> full)
    // 10 frames after the strike gains on exactly 5 frames; held at full from
    // the strike on (no change) it never gains.
    for (size_t i = 1; i < notes.size(); ++i) {
        const TrackNote& sn = notes[i];
        if (sn.phrase < 0 || notes[i - 1].phrase == sn.phrase || !sn.sustain || sn.chord() || sn.holdMs < 600 || !spaced(i)) continue;
        for (int mode : {0, 1, 2}) {  // moved once, held still, moved once from the live bar
            const bool still = mode == 1;
            int gains = 0;
            float last = -1;
            long frame = 0;
            Player p(track, tu, 3, false);
            p.setSongLengthMs(notes.back().time + 3000.0);
            p.startAt(sn.time - 900.0);
            bool struck = false;
            for (double now = sn.time - 900.0; now < sn.time + 400.0; now += dt) {
                FrameInput in{};
                in.frets = sn.frets;
                if (!struck && now >= sn.time - 30.0) in.strum = true, struck = true;
                if (struck) ++frame;
                in.whammy = still || frame > 11 ? 1.0f : 0.0f;
                if (mode == 2) in.whammy = liveWhammyAxis(in.whammy);  // the song screen's feed (Round 28 1)
                p.frame(now, dt, in);
                if (frame > 1 && p.stats().starPower > last) ++gains;
                last = p.stats().starPower;
            }
            const int want = still ? 0 : 5;
            if (gains != want) {
                why = std::string("G-17: star whammy ") + (still ? "held still" : mode == 2 ? "moved once (live bar)" : "moved once") + ": " + std::to_string(gains) +
                      " gain frames, want " + std::to_string(want);
                return false;
            }
        }
        break;
    }
    // G-17 follow-up: the bar moving 5 byte steps a frame (from v = 60 up)
    // gains on every frame after the first two; 4 steps a frame never gains.
    for (size_t i = 1; i < notes.size(); ++i) {
        const TrackNote& sn = notes[i];
        if (sn.phrase < 0 || notes[i - 1].phrase == sn.phrase || !sn.sustain || sn.chord() || sn.holdMs < 600 || !spaced(i)) continue;
        for (int step : {5, 4}) {
            int gains = 0, moving = 0;
            float last = -1;
            long frame = 0;
            Player p(track, tu, 3, false);
            p.setSongLengthMs(notes.back().time + 3000.0);
            p.startAt(sn.time - 900.0);
            bool struck = false;
            for (double now = sn.time - 900.0; now < sn.time + 250.0; now += dt) {
                FrameInput in{};
                in.frets = sn.frets;
                if (!struck && now >= sn.time - 30.0) in.strum = true, struck = true;
                if (struck) ++frame;
                const int v = 60 + step * int(std::min<long>(frame, 12));
                in.whammy = float(v * 256) / 32768.0f;
                p.frame(now, dt, in);
                if (frame > 2 && frame <= 12) {
                    ++moving;
                    if (p.stats().starPower > last) ++gains;
                }
                last = p.stats().starPower;
            }
            const int want = step == 5 ? moving : 0;
            if (gains != want) {
                why = "G-17: whammy " + std::to_string(step) + " byte steps a frame: " + std::to_string(gains) + " gain frames of " +
                      std::to_string(moving) + ", want " + std::to_string(want);
                return false;
            }
        }
        break;
    }
    // G-09: a chord with an extra higher fret, strummed.
    for (size_t i = 1; i < notes.size(); ++i) {
        if (!notes[i].chord() || notes[i].frets >= 16 || !spaced(i)) continue;
        const uint8_t extra = uint8_t(notes[i].frets | 16);
        const PlayerStats st = run(i, notes[i].time + 50.0, [&](long f, FrameInput& in) {
            in.strum = f == 0;
            in.frets = extra;
        }, none);
        if (st.notesHit != 0) {
            why = "G-09: a chord strummed with an extra higher fret was hit";
            return false;
        }
        break;
    }
    // G-23 round 9: an overstrum between two notes of one phrase, no note in
    // reach, the phrase still the current window: it is given up (its last
    // note pays no award).
    for (size_t i = 0; i + 1 < notes.size(); ++i) {
        const TrackNote& a = notes[i];
        if (a.phrase < 0 || notes[i + 1].phrase != a.phrase || a.sustain || notes[i + 1].time - a.time < 500) continue;
        const double mid = (a.time + notes[i + 1].time) / 2.0;
        if (notes[i + 1].time - mid <= tu.checkTimeEarly * 1000.0 + 2 * dt) continue;
        // The phrase still the current window: no gem made past its end yet
        // (gems are made 1500 ms ahead, the Player's default lead).
        const ChartPhrase& ph = track.phrases[size_t(a.phrase)];
        bool current = double(a.time) >= ph.time && double(a.time) < double(ph.time) + ph.length;
        for (size_t j = i + 1; j < notes.size() && notes[j].time <= mid + 1500.0 && current; ++j)
            current = notes[j].time < ph.time + ph.length;
        if (!current) continue;
        // The phrase's award: the hit of its last note (StarPhrase), with
        // and without the overstrum (later phrases may differ: the meter).
        size_t z = i + 1;
        while (z + 1 < notes.size() && notes[z + 1].phrase == a.phrase) ++z;
        auto play = [&](bool inject, bool& paid) {
            Player p(track, tu, 3, false);
            Autoplay ap(track, false);
            p.setSongLengthMs(notes.back().time + 3000.0);
            bool done = false;
            paid = false;
            for (double now = notes.front().time - 2000.0; now < notes[z].time + 500.0; now += dt) {
                FrameInput in = ap.input(now, dt, p);
                if (inject && !done && now >= mid) in.strum = true, done = true;
                p.frame(now, dt, in);
                for (const PlayerEvent& e : p.events())
                    if (e.kind == PlayerEvent::Kind::StarPhrase && e.note == int(z)) paid = true;
                p.clearEvents();
            }
            return p.stats();
        };
        bool basePaid = false, hitPaid = false;
        play(false, basePaid);
        const PlayerStats hit = play(true, hitPaid);
        if (hit.overstrums != 1 || !basePaid || hitPaid) {
            why = "G-23: an overstrum mid phrase: " + std::to_string(hit.overstrums) + " overstrums, phrase paid " + std::to_string(hitPaid) +
                  " (without the overstrum " + std::to_string(basePaid) + "), want 0 (1)";
            return false;
        }
        break;
    }
    // G-23 change_stars_to_gems: star power active over a phrase's first two
    // notes, ending before the third; the star hits under star power turn
    // the phrase's gems on screen plain for good: the rest draw plain and the
    // last note pays no +25 (the same phrase without star power pays it).
    for (size_t a = 1; a + 3 < notes.size(); ++a) {
        const int ph = notes[a].phrase;
        if (ph < 0 || notes[a - 1].phrase == ph) continue;
        size_t z = a;
        while (z + 1 < notes.size() && notes[z + 1].phrase == ph) ++z;
        if (z - a < 3 || notes[z].time - notes[a].time > 1400 || !notes[z].phraseLast) continue;
        bool ok = z + 1 >= notes.size() || notes[z + 1].time - notes[z].time >= 400;
        for (size_t k = a; k <= z && ok; ++k) ok = (k == a || notes[k].time - notes[k - 1].time >= 4 * dt);
        if (!ok) continue;
        struct Out { bool phrase = false, activeAtSecond = false, activeAtLast = true; int hits = 0; std::vector<bool> plain; };
        auto play = [&](bool sp) {
            Out o;
            Player p(track, tu, 3, false);
            p.setSongLengthMs(notes.back().time + 3000.0);
            const double t0 = notes[a].time - 900.0;
            p.startAt(t0);
            if (sp) p.setStarPowerAmount(100);
            size_t next = a;
            uint8_t held = 0;
            long f = 0;
            for (double now = t0; now < notes[z].time + 200.0; now += dt, ++f) {
                FrameInput in{};
                in.starPower = sp && f == 2;
                if (next <= z && double(notes[next].time) <= now + dt * 0.5) held = notes[next].frets, in.strum = true, ++next;
                in.frets = held;
                p.frame(now, dt, in);
                for (const PlayerEvent& e : p.events()) {
                    if (e.kind == PlayerEvent::Kind::StarPhrase) o.phrase = true;
                    if (e.kind != PlayerEvent::Kind::Hit || e.note < int(a) || e.note > int(z)) continue;
                    ++o.hits;
                    if (e.note == int(a) + 1) {
                        o.activeAtSecond = p.stats().starPowerActive;
                        if (sp) p.setStarPowerAmount(0.001f);  // drains out on the next frame
                    }
                    if (e.note == int(z)) o.activeAtLast = p.stats().starPowerActive;
                }
                p.clearEvents();
            }
            for (size_t k = a; k <= z; ++k) o.plain.push_back(p.gemPlain(int(k)));
            return o;
        };
        const Out base = play(false), sp = play(true);
        bool restPlain = true;
        for (size_t k = 2; k < sp.plain.size(); ++k) restPlain = restPlain && sp.plain[k];
        if (!base.phrase || base.hits != int(z - a + 1) || sp.hits != int(z - a + 1) || !sp.activeAtSecond || sp.activeAtLast || sp.phrase ||
            !restPlain) {
            why = "G-23: star power ending mid phrase: phrase paid " + std::to_string(sp.phrase) + " (without star power " +
                  std::to_string(base.phrase) + "), hits " + std::to_string(sp.hits) + "/" + std::to_string(z - a + 1) +
                  ", active at the 2nd " + std::to_string(sp.activeAtSecond) + ", at the last " + std::to_string(sp.activeAtLast) +
                  ", rest plain " + std::to_string(restPlain);
            return false;
        }
        break;
    }
    return true;
}

// Sudden death's save through the disc's own script (gameplay-notes-r2.md
// Round 22): the hands written to current_powerups_p1 / _p2 (three slots,
// as the front end writes them), GuitarEvent_SongWon run in p2_battle with
// no battle_win; its `change save_current_powerups_pN = <current_powerups_pN>`
// (a global reference, 0x1A) stores the live hands. The hands are then
// zeroed as restart_song does; the saves must stay. Out: the saved hands.
bool saveThroughScript(const Globals& g, const std::array<std::vector<int>, 2>& hands, std::array<std::vector<int>, 2>& saved,
                       std::string& why) {
    Globals gc = g;
    qs::Vm vm(gc);
    qs::addCoreNatives(vm);
    vm.setGlobal(qbkey::key("game_mode"), qs::Vm::makeKey(qbkey::key("p2_battle")));
    const char* const kHand[2] = {"current_powerups_p1", "current_powerups_p2"};
    const char* const kSave[2] = {"save_current_powerups_p1", "save_current_powerups_p2"};
    for (int p = 0; p < 2; ++p) {
        qb::Value a;
        a.type = qb::Type::Array;
        a.arr = std::make_shared<qb::Array>();
        for (size_t i = 0; i < 3; ++i) a.arr->values.push_back(qs::Vm::makeInt(i < hands[size_t(p)].size() ? hands[size_t(p)][i] : 0));
        vm.setGlobal(qbkey::key(kHand[p]), a);
    }
    if (!vm.run(qbkey::key("GuitarEvent_SongWon"), qb::Struct{})) return why = "sudden death: GuitarEvent_SongWon is not a script", false;
    for (int f = 0; f < 3; ++f) vm.update(1000.0 / 60.0);
    // restart_song's `change current_powerups_pN = [0, 0, 0]`.
    for (int p = 0; p < 2; ++p) {
        qb::Value z;
        z.type = qb::Type::Array;
        z.arr = std::make_shared<qb::Array>();
        for (int i = 0; i < 3; ++i) z.arr->values.push_back(qs::Vm::makeInt(0));
        vm.setGlobal(qbkey::key(kHand[p]), z);
    }
    for (int p = 0; p < 2; ++p) {
        const qb::Value* s = vm.global(qbkey::key(kSave[p]));
        if (!s || s->type != qb::Type::Array || !s->arr || s->arr->values.size() != 3)
            return why = std::string("sudden death: ") + kSave[p] + " is not a 3-slot array after GuitarEvent_SongWon", false;
        saved[size_t(p)].clear();
        for (size_t i = 0; i < 3; ++i) {
            const int want = i < hands[size_t(p)].size() ? hands[size_t(p)][i] : 0;
            const int got = int(s->arr->values[i].number());
            if (got != want)
                return why = std::string("sudden death: ") + kSave[p] + "[" + std::to_string(i) + "] = " + std::to_string(got) + ", the live hand had " +
                             std::to_string(want) + " (Round 22: the 0x1A reference copies the live hand)",
                       false;
            if (i < hands[size_t(p)].size()) saved[size_t(p)].push_back(got);
        }
    }
    return true;
}

bool playChart(const Globals& g, const SongInfo& song, const Chart& chart, PlayTotals& t, std::string& why) {
    // Face-off guitar volume (notes Rounds 7, 15). First UpdateGuitarVolume's
    // table on hit / miss writes alone. Then dreampolice's sections at 60 fps:
    // with no hits, the hand-off at 6,961 ms (p1's end and p2's start on one
    // frame: p2 start mutes p1 and saves 100, then p1's end with p2 in saves
    // p1's 0) leaves p1's last_faceoff_note 0, so p1's next start (10,418 ms)
    // does not restore it: both 0 there. With a hit by the player alone in a
    // section on every frame, that player is at 100 centred (85 / 85) and
    // the other muted (0 / 0).
    if (song.name == "dreampolice" && !chart.faceOffP1.empty() && !chart.faceOffP2.empty()) {
        {
            FaceOffVolume v;
            struct Want { const char* what; float l1, r1, ramp1, l2, r2, ramp2; };
            auto check = [&](const Want& w) {
                const auto& a1 = v.level(0);
                const auto& a2 = v.level(1);
                if (a1.left != w.l1 || a1.right != w.r1 || a1.ramp != w.ramp1 || a2.left != w.l2 || a2.right != w.r2 || a2.ramp != w.ramp2) {
                    why = std::string("face-off UpdateGuitarVolume after ") + w.what + ": p1 (" + std::to_string(a1.left) + ", " +
                          std::to_string(a1.right) + ", " + std::to_string(a1.ramp) + "), p2 (" + std::to_string(a2.left) + ", " +
                          std::to_string(a2.right) + ", " + std::to_string(a2.ramp) + ")";
                    return false;
                }
                return true;
            };
            const float up = FaceOffVolume::kRampUp, down = FaceOffVolume::kRampDown;
            v.init();
            if (!check({"init", 1, 0, up, 0, 1, up})) return false;
            v.miss(1);
            if (!check({"p2 miss", 0.85f, 0.85f, down, 0, 0, down})) return false;
            v.hit(1);
            if (!check({"p2 hit", 1, 0, up, 0, 1, up})) return false;
            v.miss(0);
            if (!check({"p1 miss", 0, 0, down, 0.85f, 0.85f, down})) return false;
            v.miss(1);
            if (!check({"p2 miss with p1 off", 0, 0, 0, 0, 0, down})) return false;
            v.hit(0);
            if (!check({"p1 hit with p2 off", 0.85f, 0.85f, up, 0, 0, 0})) return false;
        }
        {
            FaceOffVolume q(chart.faceOffP1, chart.faceOffP2, 0.0);
            q.init();
            double at = 0;
            for (; at < 10440.0; at += 1000.0 / 60.0) q.step(at);
            if (chart.faceOffP1.size() > 1 && chart.faceOffP1[1].time == 10418 && chart.faceOffP2[0].time == 6961 &&
                (q.volume(0) != 0 || q.volume(1) != 0 || q.lastNote(0) != 0)) {
                why = "face-off volume without hits at " + std::to_string(int(at)) + " ms: volumes " + std::to_string(int(q.volume(0))) + " / " +
                      std::to_string(int(q.volume(1))) + ", p1 last_faceoff_note " + std::to_string(int(q.lastNote(0))) + ", want 0 / 0, 0";
                return false;
            }
        }
        FaceOffVolume v(chart.faceOffP1, chart.faceOffP2, 0.0);
        v.init();
        bool prev[2] = {false, false};
        double end = 0;
        for (const auto* list : {&chart.faceOffP1, &chart.faceOffP2})
            for (const ChartPhrase& c : *list) end = std::max(end, double(c.time) + c.length);
        for (double now = 0; now < end + 1000.0; now += 1000.0 / 60.0) {
            v.step(now);
            for (int p = 0; p < 2; ++p)
                if (v.inside(p) != prev[p]) ++t.faceOffVolumeEdges, prev[p] = v.inside(p);
            if (v.inside(0) != v.inside(1)) {
                const int a = v.inside(0) ? 0 : 1;
                v.hit(a);
                const auto& la = v.level(a);
                const auto& lb = v.level(1 - a);
                if (v.volume(a) != 100 || v.volume(1 - a) != 0 || la.left != 0.85f || la.right != 0.85f || lb.left != 0 || lb.right != 0) {
                    why = "face-off volume at " + std::to_string(int(now)) + " ms: p" + std::to_string(a + 1) + " alone in a section, volumes " +
                          std::to_string(int(v.volume(0))) + " / " + std::to_string(int(v.volume(1))) + ", levels " + std::to_string(la.left) +
                          "/" + std::to_string(la.right) + " and " + std::to_string(lb.left) + "/" + std::to_string(lb.right) +
                          ", want it 100 centred at 85 and the other 0";
                    return false;
                }
            }
        }
        if (t.faceOffVolumeEdges == 0) return why = "face-off volume: no section edge walked on dreampolice", false;
    }
    Tuning tu;
    if (!t.tuningLoaded) {
        if (!tu.load(g)) return why = "the gameplay tuning is incomplete", false;
    }
    tu.load(g);
    // calc_health_invincible_time (notes Round 21): 0 in every mode but one
    // player (quickplay / career: own difficulty, easy 20 %, medium 10 %; not
    // in training, tutorial or sudden death) and co-op (p2_quickplay /
    // p2_coop: shared, both easy 20 %, both at most medium 10 %; not p2_career).
    if (tu.healthInvincibleEasy != 20.0f || tu.healthInvincibleMedium != 10.0f)
        return why = "health_invincible_time_easy / _medium are not 20 / 10", false;
    // The gem lead (notes Round 23): (scroll - destroy) x 1000 + gem_offset,
    // gem_offset = xenon_gem_offset (-66, an integer) on the 360; the
    // input array 1000 ms more; slowed training -66 + 53 = -13; a
    // calibration c > 999 adds video - audio.
    if (t.gemLeadCases == 0) {
        if (tu.xenonGemOffset != -66) return why = "xenon_gem_offset is not -66", false;
        const double base = platformGemOffset(&g, tu, 0, false), slow = platformGemOffset(&g, tu, 0, true);
        if (base != -66.0 || slow != -13.0)
            return why = "platform gem offset " + std::to_string(base) + " / slowed training " + std::to_string(slow) + ", want -66 / -13", false;
        const double one[4] = {2434, 1934, 1684, 1434}, two[4] = {1734, 1334, 1134, 934};
        for (int d = 0; d < 4; ++d)
            for (int p = 0; p < 2; ++p) {
                const double want = p ? two[d] : one[d];
                const double got = gemLeadMs(&g, d, p == 1, 0, base);
                const double cal = gemLeadMs(&g, d, p == 1, 2050, base);  // audio 1, video 50: +49
                const double trn = gemLeadMs(&g, d, p == 1, 0, slow);
                t.gemLeadCases += 3;
                if (std::fabs(got - want) > 1e-3 || std::fabs(cal - (want + 49)) > 1e-3 || std::fabs(trn - (want + 53)) > 1e-3)
                    return why = std::string("gem lead ") + difficultyName(d) + (p ? " 2p" : " 1p") + ": " + std::to_string(got) + " / calibrated " +
                                 std::to_string(cal) + " / slowed training " + std::to_string(trn) + " ms, want " + std::to_string(want) + " / +49 / +53",
                           false;
            }
    }
    for (int mode = 0; mode < 6 && t.invincibleCases < 576; ++mode)
        for (int flag = 0; flag < 3; ++flag)  // 0 none, 1 training / p2_career, 2 sudden death
            for (int a = 0; a < 4; ++a)
                for (int b = 0; b < 4; ++b)
                    for (int p = 0; p < 2; ++p) {
                        MatchSetup ms;
                        ms.mode = GameMode(mode);
                        ms.training = flag == 1 && ms.mode == GameMode::Solo;
                        ms.coopCareer = flag == 1 && ms.mode == GameMode::Coop;
                        ms.suddenDeath = flag == 2;
                        float want = 0;
                        if (ms.mode == GameMode::Solo && flag == 0) {
                            const int d = p == 0 ? a : b;
                            want = d == 0 ? 20.0f : d == 1 ? 10.0f : 0.0f;
                        } else if (ms.mode == GameMode::Coop && flag != 1) {
                            want = (a == 0 && b == 0) ? 20.0f : (a <= 1 && b <= 1) ? 10.0f : 0.0f;
                        }
                        const float got = invinciblePercent(ms, tu, a, b, p);
                        ++t.invincibleCases;
                        if (got != want)
                            return why = std::string("invincible time: ") + gameModeName(ms.mode) + " flag " + std::to_string(flag) + " diffs " +
                                         std::to_string(a) + "/" + std::to_string(b) + " p" + std::to_string(p + 1) + ": " +
                                         std::to_string(got) + " %, want " + std::to_string(want) + " %",
                                   false;
                    }
    t.rulesImplemented = true;
    const float scale = song.hammerOnMeasureScale > 0 ? song.hammerOnMeasureScale : tu.defaultHammerOnMeasureScale;
    bool ok = true;
    for (size_t p = 0; p < size_t(Part::Count); ++p) {
        for (int d = 0; d < kDifficulties; ++d) {
            const auto& notes = chart.parts[p].notes[size_t(d)];
            if (notes.empty()) continue;
            ++t.charts;
            NoteTrack track = buildTrack(chart, Part(p), d, tu, scale);
            for (const TrackNote& n : track.notes) {
                ++t.notes;
                if (n.chord()) ++t.chords;
                if (n.hopo) ++t.hopoNotes;
                if (n.sustain) ++t.sustains;
            }
            for (const ChartNote& n : notes)
                if (n.flag20) ++t.flagged;
            t.phrases += chart.parts[p].star[size_t(d)].size();
            bool full = true;
            for (bool tap : {false, true}) {
                std::string w;
                if (!playOnce(track, tu, d, tap, t, w)) {
                    if (ok) why = std::string(partName(Part(p))) + " " + difficultyName(d) + ": " + w;
                    ok = false, full = false;
                    ++t.failedCharts;
                }
            }
            if (p < 4) ++t.partCharts[p][d], t.partFullyHit[p][d] += full ? 1 : 0;
        }
    }
    // GD06-108: an overstrum while a sustain is held ends it (guitar expert).
    if (!chart.notes(Part::Guitar, 3).empty()) {
        std::string w;
        if (!overstrumCut(buildTrack(chart, Part::Guitar, 3, tu, scale), tu, t, w)) {
            if (ok) why = "guitar expert: " + w;
            ok = false;
        }
    }
    if (!chart.notes(Part::Guitar, 3).empty()) {
        std::string w;
        if (!coopRules(buildTrack(chart, Part::Guitar, 3, tu, scale), tu, t, w)) {
            if (ok) why = "guitar expert: " + w;
            ok = false;
        }
    }
    if (!chart.notes(Part::Guitar, 3).empty()) {
        std::string w;
        if (!tiltGraceSpeed(buildTrack(chart, Part::Guitar, 3, tu, scale), tu, w)) {
            if (ok) why = "guitar expert: " + w;
            ok = false;
        }
    }
    if (!chart.notes(Part::Guitar, 3).empty()) {
        std::string w;
        if (!strumBeforeFirst(buildTrack(chart, Part::Guitar, 3, tu, scale), tu, w)) {
            if (ok) why = "guitar expert: " + w;
            ok = false;
        }
    }
    if (!chart.notes(Part::Guitar, 3).empty()) {
        std::string w;
        if (!inputRows(buildTrack(chart, Part::Guitar, 3, tu, scale), tu, w)) {
            if (ok) why = "guitar expert: " + w;
            ok = false;
        }
    }
    if (!chart.notes(Part::Guitar, 3).empty()) {
        std::string w;
        if (!calibration(buildTrack(chart, Part::Guitar, 3, tu, scale), tu, t, w)) {
            if (ok) why = "guitar expert: " + w;
            ok = false;
        }
    }
    if (!chart.notes(Part::Guitar, 3).empty()) {
        std::string w;
        if (!easyChords(buildTrack(chart, Part::Guitar, 3, tu, scale), tu, t, w)) {
            if (ok) why = "guitar expert: " + w;
            ok = false;
        }
    }
    // Face-off: each player's notes (guitar, every difficulty) [C 0x82104558].
    for (int d = 0; d < kDifficulties; ++d) {
        if (chart.notes(Part::Guitar, d).empty() || chart.faceOffP1.empty()) continue;
        NoteTrack full = buildTrack(chart, Part::Guitar, d, tu, scale);
        for (const auto* sections : {&chart.faceOffP1, &chart.faceOffP2}) {
            NoteTrack fo = faceOffTrack(full, *sections);
            t.faceOffNotes += fo.notes.size();
            std::string w;
            if (!playOnce(fo, tu, d, false, t, w)) {
                if (ok) why = std::string("face-off ") + difficultyName(d) + ": " + w;
                ok = false;
                ++t.failedCharts;
            }
        }
    }
    // Co-op: lead and bass / rhythm, both autoplayed, at every difficulty;
    // every note of both hit, the shared Star Power raised [C docs/modes.md].
    for (int d = 0; d < kDifficulties; ++d) {
        MatchSetup ms;
        ms.mode = GameMode::Coop, ms.players = 2;
        ms.part = {Part::Guitar, Part::Rhythm};
        ms.difficulty = {d, d};
        ms.autoplay = {true, true};
        ms.hopoScale = scale;
        ms.useCoopTracks = song.useCoopNotetracks;
        Match m;
        std::string err;
        if (chart.notes(Part::Guitar, d).empty() || (chart.notes(Part::Rhythm, d).empty() && chart.notes(Part::RhythmCoop, d).empty()) ||
            !m.start(chart, tu, &g, ms, 0, err))
            continue;
        ++t.coopCharts;
        const double frame = 1000.0 / 60.0, end = m.lastNoteEndMs() + 3000.0;
        double start = 1e18;
        for (int i = 0; i < 2; ++i)
            if (!m.track(i).notes.empty()) start = std::min(start, double(m.track(i).notes.front().time) - 2000.0);
        // gameplay-bass.md 2: every star power gain goes to both players, the
        // deploy is for both, so the two meters stay equal on every frame;
        // the drain while active is star_power_drain_rate_coop (16.6666) x
        // delta / measure (float32, gameplay-guitar.md 7 order).
        int unequal = 0, drainFrames = 0, drainWrong = 0;
        for (double now = start; now < end; now += frame) {
            const float sp0 = m.player(0).stats().starPower;
            const bool act0 = m.player(0).stats().starPowerActive;
            m.frame(now, frame, {});
            const float sp1 = m.player(0).stats().starPower;
            if (m.player(0).stats().starPower != m.player(1).stats().starPower) ++unequal;
            if (act0 && m.player(0).stats().starPowerActive && sp1 < sp0) {
                const float measure = std::max(1.0f, m.track(0).measureAt(float(now - frame + 50.0)));  // MATCH G-22
                const float a = tu.starPowerDrainRateCoop * 1000.0f, b = float(frame / 1000.0) / measure;  // gameplay-notes-r2.md D
                const float want = std::max(0.0f, sp0 - a * b);
                ++drainFrames, drainWrong += sp1 != want ? 1 : 0;
            }
            m.clearEvents();
        }
        t.coopDrainFrames += size_t(drainFrames);
        bool full = m.outcome() == Match::Outcome::None;
        if (unequal || drainWrong) {
            if (ok) why = std::string("co-op ") + difficultyName(d) + ": star power " + std::to_string(unequal) + " frames unequal, drain " +
                          std::to_string(drainWrong) + " of " + std::to_string(drainFrames) + " frames off the co-op rate";
            ok = false;
        }
        // The co-op note tracks when the song asks for them (gameplay-bass.md 2).
        if (song.useCoopNotetracks && !chart.notes(Part::GuitarCoop, d).empty() && m.track(0).notes.size() != chart.notes(Part::GuitarCoop, d).size()) {
            if (ok) why = std::string("co-op ") + difficultyName(d) + ": player 1 not on the guitarcoop chart";
            ok = false;
        }
        for (int i = 0; i < 2; ++i) {
            const PlayerStats& st = m.player(i).stats();
            t.coopNotes += m.track(i).notes.size();
            full = full && st.misses == 0 && st.overstrums == 0;
        }
        // Each player's own counters (gameplay-notes-r2.md C2): its own notes, every one hit.
        const int both = int(m.track(0).notes.size() + m.track(1).notes.size());
        full = full && m.player(0).stats().notesHit == int(m.track(0).notes.size()) && m.player(1).stats().notesHit == int(m.track(1).notes.size());
        t.coopStarPower += size_t(m.counters().coopActivations);
        if (!full) {
            if (ok) why = std::string("co-op ") + difficultyName(d) + ": notes missed (" + std::to_string(m.player(0).stats().notesHit) + " / " +
                          std::to_string(both) + ")";
            ok = false;
            ++t.failedCharts;
        }
    }
    // Co-op deploy (gameplay-notes-r2.md B, B3), before the first note: one
    // player presses, the other `gap` ms later; both at 60 unless noted. The
    // deploy lands on the second press's frame, whichever player presses
    // second (gameplay-guitar.md 11); p2_coop offline never deploys; the
    // window is showing_raise_axe in frames (Round 13).
    if (!chart.notes(Part::Guitar, 3).empty() && !chart.notes(Part::Rhythm, 3).empty()) {
        // want: the deploy frame less the second press's frame, or none (-1).
        struct Case { double gap; float sp2; bool p1Second; bool network; int want; };
        for (const Case& c : {Case{500, 60, false, false, 0}, Case{900, 60, false, false, 0}, Case{1100, 60, false, false, 0},
                              Case{1300, 60, false, false, -1}, Case{500, 40, false, false, -1}, Case{500, 60, true, false, 0},
                              Case{1100, 60, true, false, 0}, Case{500, 60, false, true, -1}, Case{500, 60, true, true, -1},
                              // Round 13: showing_raise_axe is 1 on frames P+1 .. P+67 (60 fps):
                              // 67 frames apart deploys, 68 does not; both on frame P does not.
                              Case{67 * 1000.0 / 60.0 - 0.5, 60, false, false, 0}, Case{68 * 1000.0 / 60.0 - 0.5, 60, false, false, -1},
                              Case{67 * 1000.0 / 60.0 - 0.5, 60, true, false, 0}, Case{68 * 1000.0 / 60.0 - 0.5, 60, true, false, -1},
                              Case{0, 60, false, false, -1}}) {
            MatchSetup ms;
            ms.mode = GameMode::Coop, ms.players = 2;
            ms.coopNetworkDeploy = c.network;
            ms.part = {Part::Guitar, Part::Rhythm};
            ms.difficulty = {3, 3};
            ms.hopoScale = scale;
            Match m;
            std::string err;
            if (!m.start(chart, tu, &g, ms, 0, err)) break;
            const double frame = 1000.0 / 60.0, first = std::min(m.track(0).notes.front().time, m.track(1).notes.front().time);
            const double t0 = first - 2500.0;
            if (t0 < 0) break;
            m.player(0).setStarPowerAmount(60), m.player(1).setStarPowerAmount(c.sp2);
            const int a = c.p1Second ? 1 : 0, b = 1 - a;  // first and second presser
            long f = 0, secondFrame = -1, deployFrame = -1;
            for (double now = t0; now < first - 100.0; now += frame, ++f) {
                std::array<FrameInput, 2> in{};
                in[size_t(a)].starPower = f == 0;
                if (secondFrame < 0 && now >= t0 + c.gap) in[size_t(b)].starPower = true, secondFrame = f;
                m.frame(now, frame, in);
                if (deployFrame < 0 && m.player(0).stats().starPowerActive) deployFrame = f;
                m.clearEvents();
            }
            const long got = deployFrame < 0 ? -1 : deployFrame - secondFrame;
            const bool both = m.player(0).stats().starPowerActive == m.player(1).stats().starPowerActive;
            if (got != c.want || !both) {
                if (ok) why = std::string("co-op deploy") + (c.network ? " (p2_coop)" : "") + ": p" + std::to_string(b + 1) + " " +
                              std::to_string(int(c.gap)) + " ms after p" + std::to_string(a + 1) + " at " + std::to_string(int(c.sp2)) +
                              ": deploy " + std::to_string(got) + " frames after the second press, want " + std::to_string(c.want) +
                              (both ? "" : ", not both");
                ok = false;
            }
        }
    }
    // Battle (expert, both autoplayed): cards, attacks, the KO or sudden death.
    if (!chart.notes(Part::Guitar, 3).empty()) {
        MatchSetup ms;
        ms.mode = GameMode::Battle, ms.players = 2;
        ms.autoplay = {true, true};
        ms.hopoScale = scale;
        Match m;
        std::string err;
        if (m.start(chart, tu, &g, ms, 0, err)) {
            ++t.battles;
            const double frame = 1000.0 / 60.0, end = m.lastNoteEndMs() + 3000.0;
            // G-06: a note built while Double Notes is on (doubleUntil not -1)
            // never gets the HOPO flag.
            std::array<size_t, 2> built{m.track(0).notes.size(), m.track(1).notes.size()};
            for (double now = -2000; now < end && m.outcome() == Match::Outcome::None; now += frame) {
                const std::array<bool, 2> dbl{m.battle(0).doubleUntil >= 0, m.battle(1).doubleUntil >= 0};
                m.frame(now, frame, {});
                m.clearEvents();
                for (int i = 0; i < 2; ++i) {
                    const auto& ns = m.track(i).notes;
                    for (size_t k = built[size_t(i)]; k < ns.size(); ++k) {
                        if (!dbl[size_t(i)]) continue;
                        ++t.doubleNotesBuilt;
                        if (ns[k].hopo) {
                            if (ok) why = "battle: a note built during Double Notes has the HOPO flag (G-06)";
                            ok = false;
                        }
                    }
                    built[size_t(i)] = ns.size();
                }
            }
            t.battleAttacks += size_t(m.counters().fired[0] + m.counters().fired[1]);
            if (m.outcome() != Match::Outcome::None) ++t.battleKos;
        }
    }
    // Sudden death (gameplay-notes-r2.md Round 16), dreampolice: two bots
    // holding their cards play to the end with no fail; the restart from
    // -3.0 s keeps each meter and gives the saved cards back, in order, at
    // the HUD move (no "attack ready" text); every new card is DeathLick.
    if (song.name == "dreampolice" && !chart.notes(Part::Guitar, 3).empty()) {
        MatchSetup ms;
        ms.mode = GameMode::Battle, ms.players = 2;
        ms.autoplay = {true, true};
        ms.autoplayFires = {false, false};
        ms.hopoScale = scale;
        Match m;
        std::string err;
        const double frame = 1000.0 / 60.0;
        if (m.start(chart, tu, &g, ms, 0, err)) {
            for (double now = -2000; now < m.lastNoteEndMs() + 1000.0 && m.outcome() == Match::Outcome::None; now += frame) {
                m.frame(now, frame, {});
                m.clearEvents();
            }
            if (m.outcome() != Match::Outcome::None) {
                if (ok) why = "sudden death: the first pass ended in a KO";
                ok = false;
            } else {
                MatchSetup sd = ms;
                sd.suddenDeath = true;
                std::array<std::vector<int>, 2> hands{m.battle(0).cards, m.battle(1).cards};
                for (int i = 0; i < 2; ++i) sd.startHealth[size_t(i)] = m.player(i).stats().health;
                // The save through the script (Round 22), then given back as saved.
                std::string swhy;
                if (!saveThroughScript(g, hands, sd.savedCards, swhy)) {
                    if (ok) why = swhy;
                    ok = false;
                }
                if (hands[0].empty() && hands[1].empty()) {
                    if (ok) why = "sudden death: both hands empty at the song end, the save is not exercised";
                    ok = false;
                }
                sd.savedCardsAtMs = -1500.0;
                Match r;
                if (!r.start(chart, tu, &g, sd, 0, err)) {
                    if (ok) why = "sudden death: cannot restart: " + err;
                    ok = false;
                } else {
                    std::string bad;
                    for (int i = 0; i < 2; ++i)
                        if (r.player(i).stats().health != sd.startHealth[size_t(i)]) bad += " p" + std::to_string(i + 1) + " health not kept;";
                    bool before = true, given = false, deathLick = false;
                    std::array<size_t, 2> handAt{};
                    for (double now = -3000.0; now < r.lastNoteEndMs() + 1000.0 && r.outcome() == Match::Outcome::None; now += frame) {
                        r.frame(now, frame, {});
                        r.clearEvents();
                        for (int i = 0; i < 2; ++i) {
                            const auto& cards = r.battle(i).cards;
                            if (now < sd.savedCardsAtMs && !cards.empty()) before = false;
                            if (!given && now >= sd.savedCardsAtMs) {
                                if (cards != sd.savedCards[size_t(i)] || !r.battle(i).text.empty()) bad += " p" + std::to_string(i + 1) + " cards not restored as saved;";
                                handAt[size_t(i)] = size_t(r.counters().cards[size_t(i)]);
                            }
                            if (given && size_t(r.counters().cards[size_t(i)]) > handAt[size_t(i)] && !cards.empty()) {
                                if (cards.back() != kDeathLick) bad += " a new card is not DeathLick;";
                                deathLick = true;
                                handAt[size_t(i)] = size_t(r.counters().cards[size_t(i)]);
                            }
                        }
                        if (now >= sd.savedCardsAtMs) given = true;
                        if (!bad.empty()) break;
                    }
                    if (!before) bad += " cards before the HUD move;";
                    if (!deathLick) bad += " no new card drawn;";
                    if (!bad.empty()) {
                        if (ok) why = "sudden death:" + bad;
                        ok = false;
                    }
                    t.suddenDeathChecked = bad.empty();
                }
            }
        }
    }
    // The battle Whammy repair from live input (Round 28 1): player 2's bot
    // fires a saved Whammy at a live player 1, who works the port's bar
    // (0 rest .. 1 pressed, fed as the song screen feeds it, liveWhammyAxis):
    // the attack must be repaired.
    if (song.name == "dreampolice" && !chart.notes(Part::Guitar, 3).empty()) {
        MatchSetup ms;
        ms.mode = GameMode::Battle, ms.players = 2;
        ms.autoplay = {false, true};
        ms.hopoScale = scale;
        ms.suddenDeath = true;
        ms.savedCards[1] = {kWhammy};
        ms.savedCardsAtMs = -1500.0;
        Match m;
        std::string err;
        const double frame = 1000.0 / 60.0;
        if (m.start(chart, tu, &g, ms, 0, err)) {
            long f = 0;
            bool hit = false;
            for (double now = -3000.0; now < 60000.0 && m.outcome() == Match::Outcome::None; now += frame, ++f) {
                FrameInput live{};
                live.whammy = liveWhammyAxis((f / 2) % 2 ? 1.0f : 0.0f);  // pressed 2 frames, at rest 2 frames
                m.frame(now, frame, {live, FrameInput{}});
                m.clearEvents();
                hit = hit || m.battle(0).whammyLeft > 0;
                if (hit && m.counters().repaired[0] > 0) break;
            }
            if (!hit || m.counters().repaired[0] < 1) {
                if (ok) why = std::string("battle Whammy repair from live input: ") + (hit ? "never repaired" : "the attack never landed");
                ok = false;
            }
            std::printf("battle Whammy repair from live input: %s\n", hit && m.counters().repaired[0] > 0 ? "repaired" : "FAILED");
        }
    }
    return ok;
}

void printPlayTotals(const PlayTotals& t) {
    // Every chart of every part and difficulty, fully hit (strummed and tapped).
    std::printf("fully hit / charts, per part x difficulty (easy medium hard expert):\n");
    for (size_t p = 0; p < 4; ++p) {
        std::printf("  %-12s", partName(Part(p)));
        for (int d = 0; d < kDifficulties; ++d) std::printf(" %3zu/%-3zu", t.partFullyHit[p][size_t(d)], t.partCharts[p][size_t(d)]);
        std::printf("\n");
    }
    std::printf("charts: %zu, notes: %zu, chords: %zu, sustains: %zu, HOPO notes: %zu, flagged (0x20): %zu, star phrases: %zu\n",
                t.charts, t.notes, t.chords, t.sustains, t.hopoNotes, t.flagged, t.phrases);
    std::printf("face-off: %zu notes split between the players\n", t.faceOffNotes);
    std::printf("two players: co-op %zu charts (%zu notes, Star Power raised together %zu times), battles %zu (%zu attacks, %zu KOs)\n",
                t.coopCharts, t.coopNotes, t.coopStarPower, t.battles, t.battleAttacks, t.battleKos);
    std::printf("battle Double Notes (G-06): %zu notes built while on, none flagged HOPO\n", t.doubleNotesBuilt);
    std::printf("gem lead (notes Round 23): %zu cases, xenon_gem_offset -66 in the create_gem / fill_input_array leads\n", t.gemLeadCases);
    std::printf("invincible time (notes Round 21): %zu mode / difficulty cases checked\n", t.invincibleCases);
    std::printf("battle sudden death (notes Round 16): %s\n", t.suddenDeathChecked ? "dreampolice restart from -3.0 s keeps health and cards, new cards DeathLick" : "not checked");
    std::printf("face-off volume (notes Rounds 7, 15): %zu section edges on dreampolice, the player alone in a section at 100 (85 / 85), the other 0 (0 / 0); UpdateGuitarVolume table checked\n", t.faceOffVolumeEdges);
    std::printf("co-op star power (gameplay-bass.md 2): meters equal on every frame, %zu drain frames at the co-op rate %s\n", t.coopDrainFrames,
                t.coopDrainFrames ? "checked" : "(none)");
    std::printf("co-op rules (C10-01, C10-02): %zu cases, %zu overstrums (career meters part, one-player drain over %zu frames; co-op overstrum resets both runs)\n", t.coopRuleCases, t.coopRuleStrums, t.coopRuleDrain);
    std::printf("overstrum during a sustain: %zu sustains cut, %zu not ended\n", t.overstrumCuts, t.overstrumCutFails);
    std::printf("calibration (#69): %zu guitar expert runs played when heard, %zu failed\n", t.calibrationRuns, t.calibrationFails);
    std::printf("easy chords (GDALL-039): %zu guitar expert chords checked off and on, %zu failed\n", t.easyChordRuns, t.easyChordFails);
    std::printf("autoplay: score (strummed) %lld, HOPO landings %zu, phrases captured %zu, charts failing %zu\n",
                static_cast<long long>(t.score), t.hopos, t.phrasesCaptured, t.failedCharts);
}
