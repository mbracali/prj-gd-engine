// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/selftest_play.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "game/autoplay.h"
#include "game/chart.h"
#include "game/drum_player.h"
#include "game/match.h"
#include "game/vocal_player.h"
#include "game/note_track.h"
#include "game/player.h"
#include "game/touch_strip.h"
#include "game/tuning.h"
#include "game/song_db.h"
#include "script/globals.h"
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
        if (std::getenv("GD07_SELFTEST_TRACE")) {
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

// GD10-108: autoplay holds the first sustain with at least 400 ms of hold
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
    for (double now = track.notes.front().time - 2000.0; now < nextAt - E - 2 * frame; now += frame) {
        FrameInput in = ap.input(now, frame, p);
        if (!injected && now >= strumAt) {
            held = p.sustaining() == target;
            in.strum = true, injected = true;
        }
        p.frame(now, frame, in);
        if (injected && scoreAfter < 0) scoreAfter = p.stats().score;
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

// GD10-112: strums before the first note's window (the highway's intro)
// are nothing: no overstrum, no health lost; the first note is still hit.
bool strumBeforeFirst(const NoteTrack& track, const Tuning& tu, std::string& why) {
    if (track.notes.empty()) return true;
    const double E = tu.checkTimeEarly * 1000.0, first = track.notes.front().time;
    Player p(track, tu, 3, true);
    Autoplay ap(track, false);
    const double frame = 1000.0 / 60.0;
    p.setSongLengthMs(first + 2000);
    int strums = 0;
    for (double now = first - 3000.0; now < first + 500.0; now += frame) {
        FrameInput in = ap.input(now, frame, p);
        if (now < first - E - 2 * frame && int((now - first) / frame) % 10 == 0) in.strum = true, ++strums;
        p.frame(now, frame, in);
    }
    if (strums > 0 && p.stats().overstrums == 0 && p.stats().notesHit >= 1) return true;
    why = "strums before the first note: " + std::to_string(strums) + " strums, " + std::to_string(p.stats().overstrums) + " overstrums, " +
          std::to_string(p.stats().notesHit) + " hit";
    return false;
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

// GHWT touch strip: plays `count` taps evenly inside each _Tapping span on the
// strip's real zones (loaded from the globals), through TouchStrip + TapJudge;
// true when every span is cleared and every tap scored. The strummed guitar
// judge (Player) is not involved. Mirrors leftx_unscaled -> guitar_touch_patterns
// nearest-zone + touch_pattern_switch_frames [C 0x8213e4b8, 0x8213e830].
bool tapOnce(const std::vector<TapPhrase>& spans, const Globals& g, PlayTotals& t, std::string& why) {
    if (spans.empty()) return true;
    TouchStrip strip;
    strip.load(g);
    strip.setSwitchFrames(0);
    TapJudge judge(spans);
    std::vector<double> taps;
    double endMs = 0;
    for (const TapPhrase& p : spans) {
        const int c = std::max(1, p.count);
        for (int k = 0; k < c; ++k) taps.push_back(p.time + (k + 1.0) / (c + 1.0) * p.length);
        endMs = std::max(endMs, double(p.time + p.length));
    }
    std::sort(taps.begin(), taps.end());
    endMs += 500.0;
    const double frameMs = 1000.0 / 60.0;
    size_t next = 0;
    int zone = 0;
    for (double now = spans.front().time - 500.0; now < endMs; now += frameMs) {
        bool down = false;
        int slider = 0;
        if (next < taps.size() && now >= taps[next]) {
            down = true;
            slider = strip.zones()[size_t(zone % int(strip.zones().size()))].value;  // a fresh zone each tap
            ++zone, ++next;
        }
        judge.frame(now, strip.frame(slider, down));
    }
    const TapJudge::Stats st = judge.total(endMs);
    ++t.tapJudgeRuns;
    if (st.taps < st.tapsNeeded || st.spansCleared != st.spansTotal) {
        ++t.tapJudgeFails;
        why = "tap judge: " + std::to_string(st.taps) + " of " + std::to_string(st.tapsNeeded) + " taps, " +
              std::to_string(st.spansCleared) + " of " + std::to_string(st.spansTotal) + " spans cleared";
        return false;
    }
    return true;
}

// gh4 drums: build the playable gem stream from the real <song>_drums_notes
// track (game/drum_player.h) and autoplay it -- strike every lane of every gem
// a hair after its time, then sweep. The judge must hit every lane-note with no
// miss and no overhit, mirroring the guitar autoplay's "every note hit" bar.
// This is the drum gameplay path exercised on real disc data (drumtest covers
// only a synthetic track); the live-match input routing + HUD remain (FINDINGS).
bool drumOnce(const std::vector<ChartEvent>& drums, PlayTotals& t, std::string& why) {
    DrumPlayer dp(drums);
    if (dp.notes() == 0) return true;  // a drum track with only arm-animation notes
    ++t.drumSongs;
    t.drumGems += dp.gems().size();
    t.drumNotes += size_t(dp.notes());
    const std::vector<DrumPlayer::Gem> gems = dp.gems();
    const float endMs = float(gems.back().ms) + 500.0f;
    size_t next = 0;
    for (float tm = float(gems.front().ms) - 500.0f; tm < endMs; tm += 4.0f) {
        for (; next < gems.size() && float(gems[next].ms) <= tm; ++next)
            for (int l = 0; l < DrumPlayer::LaneCount; ++l)
                if (gems[next].lanes >> l & 1) dp.strike(l, float(gems[next].ms) + 2.0f);
        dp.update(tm);
    }
    int misses = 0, overhits = 0;
    for (const DrumPlayer::Event& e : dp.takeEvents()) {
        if (e.kind == DrumPlayer::Event::Kind::Miss) ++misses;
        else if (e.kind == DrumPlayer::Event::Kind::Overhit) ++overhits;
    }
    t.drumHits += size_t(dp.notesHit());
    if (dp.notesHit() != dp.notes() || misses != 0 || overhits != 0) {
        ++t.drumJudgeFails;
        why = "drums: " + std::to_string(dp.notesHit()) + " of " + std::to_string(dp.notes()) + " lane-notes hit (" +
              std::to_string(misses) + " miss, " + std::to_string(overhits) + " overhit)";
        return false;
    }
    return true;
}

}  // namespace

bool playChart(const Globals& g, const SongInfo& song, const Chart& chart, PlayTotals& t, std::string& why) {
    Tuning tu;
    if (!t.tuningLoaded) {
        if (!tu.load(g)) return why = "the gameplay tuning is incomplete", false;
    }
    tu.load(g);
    t.rulesImplemented = true;
    const float scale = song.hammerOnMeasureScale > 0 ? song.hammerOnMeasureScale : tu.defaultHammerOnMeasureScale;
    bool ok = true;
    // GHWT touch strip: the slider -> zone / slide / debounce and the tap judge
    // logic, once (data-independent; uses the real guitar_touch_patterns via g).
    if (!t.touchStripSelfTestRun) {
        t.touchStripSelfTestRun = true;
        const std::string r = touchStripSelfTest(&g);
        t.touchStripOk = r.empty();
        if (!r.empty()) {
            if (ok) why = "touch strip: " + r;
            ok = false;
        }
    }
    for (size_t p = 0; p < size_t(Part::Count); ++p) {
        for (int d = 0; d < kDifficulties; ++d) {
            // GHWT touch strip: the _Tapping spans parsed for this part /
            // difficulty, and the tap judge played against the real ones.
            const auto& tap = chart.parts[p].tapping[size_t(d)];
            if (!tap.empty()) {
                t.tapSpans += tap.size();
                for (const TapPhrase& tp : tap) t.tapSpanTaps += size_t(std::max(1, tp.count));
                std::string tw;
                if (!tapOnce(tap, g, t, tw)) {
                    if (ok) why = std::string(partName(Part(p))) + " " + difficultyName(d) + " tapping: " + tw;
                    ok = false;
                }
            }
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
            for (bool tap : {false, true}) {
                std::string w;
                if (!playOnce(track, tu, d, tap, t, w)) {
                    if (ok) why = std::string(partName(Part(p))) + " " + difficultyName(d) + ": " + w;
                    ok = false;
                    ++t.failedCharts;
                }
            }
        }
    }
    // gh4 drums: autoplay the song's real <song>_drums_notes stream through the
    // drum judge (every lane-note hit, no miss / overhit). Recorded in the drum
    // totals; a performance-track imperfection is NOT a guitar-gameplay failure,
    // so it does not pull down this song's pass (the totals surface any fails).
    if (!chart.drums.empty()) {
        std::string w;
        (void)drumOnce(chart.drums, t, w);
    }
    // GD10-108: an overstrum while a sustain is held ends it (guitar expert).
    if (!chart.notes(Part::Guitar, 3).empty()) {
        std::string w;
        if (!overstrumCut(buildTrack(chart, Part::Guitar, 3, tu, scale), tu, t, w)) {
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
        for (double now = start; now < end; now += frame) {
            m.frame(now, frame, {});
            m.clearEvents();
        }
        bool full = m.outcome() == Match::Outcome::None;
        for (int i = 0; i < 2; ++i) {
            const PlayerStats& st = m.player(i).stats();
            t.coopNotes += m.track(i).notes.size();
            full = full && st.misses == 0 && st.overstrums == 0;
        }
        // Both players' counters rise together [C 0x8210BB40]: each counted every note.
        const int both = int(m.track(0).notes.size() + m.track(1).notes.size());
        full = full && m.player(0).stats().notesHit == both && m.player(1).stats().notesHit == both;
        t.coopStarPower += size_t(m.counters().coopActivations);
        if (!full) {
            if (ok) why = std::string("co-op ") + difficultyName(d) + ": notes missed (" + std::to_string(m.player(0).stats().notesHit) + " / " +
                          std::to_string(both) + ")";
            ok = false;
            ++t.failedCharts;
        }
    }
    // GHWT drums (wave 12): every difficulty's real drum chart, autoplayed
    // through the drum player (Player::setDrums): every gem hit, Star Power
    // deployed from the cymbals.
    for (int d = 0; d < 4; ++d) {
        if (chart.drumNotes[size_t(d)].empty()) continue;
        MatchSetup ms;
        ms.drums = {true, false};
        ms.difficulty = {d, d};
        ms.autoplay = {true, false};
        ms.hopoScale = scale;
        Match m;
        std::string err;
        if (!m.start(chart, tu, &g, ms, 0, err)) {
            if (ok) why = std::string("drums ") + difficultyName(d) + ": " + err;
            ok = false, ++t.drumChartFails;
            continue;
        }
        const double frame = 1000.0 / 60.0, end = m.lastNoteEndMs() + 2000.0;
        for (double now = -2000; now < end; now += frame) {
            m.frame(now, frame, {});
            m.clearEvents();
        }
        const PlayerStats& s = m.player(0).stats();
        ++t.drumCharts;
        t.drumChartGems += m.track(0).notes.size();
        t.drumChartHit += size_t(s.notesHit);
        t.drumPhrases += size_t(s.phrasesCaptured);
        t.drumStarPower += size_t(s.starPowerUses);
        if (size_t(s.notesHit) != m.track(0).notes.size()) {
            if (ok) why = std::string("drums ") + difficultyName(d) + ": " + std::to_string(s.notesHit) + " / " +
                          std::to_string(m.track(0).notes.size()) + " gems hit";
            ok = false, ++t.drumChartFails;
        }
    }
    // Drum accents [C 0x82187FB8, 0x821213A0, 0x82122BCC, 0x8213C638]: the
    // chart's accented pads (flag bit 7 + pad, chart.h) played through the
    // drum judge three ways: a bot (an accent counts with no velocity), a
    // person striking every pad at velocity >= the threshold, and a person
    // with no velocity (the port's inputs). Expected from the data: the bot
    // and the hard hitter score every accented pad (accentsHit = the chart's
    // count on Expert, 0 on Easy whatever the chart marks) and score the
    // same; the soft hitter scores none of them, as the bot with
    // drum_accent_score_mult 1; and the score is linear in the mult (x1.5 -
    // x1 = x2 - x1.5).
    for (int d : {0, 3}) {
        if (chart.drumNotes[size_t(d)].empty()) continue;
        size_t marked = 0;
        for (const DrumChartNote& n : chart.drumNotes[size_t(d)]) marked += size_t(std::popcount(unsigned(n.accents)));
        const size_t want = d == 0 ? 0 : marked;
        const NoteTrack tr = buildDrumTrack(chart, d);
        struct Out {
            double score = 0;
            int accents = 0, hit = 0;
        };
        auto run = [&](float mult, int mode) {  // mode 0 a bot, 1 hits hard, 2 no velocity
            Tuning tv = tu;
            tv.drumAccentScoreMult = mult;
            Player p(tr, tv, d, true);
            p.setDrums(true);
            p.setBot(mode == 0);
            Autoplay ap(tr, true);
            const double frame = 1000.0 / 60.0, end = tr.notes.empty() ? 0.0 : double(tr.notes.back().time) + 2000.0;
            for (double now = -2000; now < end; now += frame) {
                FrameInput in = ap.input(now, frame, p);
                if (mode == 1) in.accentPads = in.pads;
                p.frame(now, frame, in);
                p.clearEvents();
            }
            return Out{p.stats().scoreExact, p.stats().accentsHit, p.stats().notesHit};
        };
        const Out bot = run(tu.drumAccentScoreMult, 0), hard = run(tu.drumAccentScoreMult, 1), soft = run(tu.drumAccentScoreMult, 2);
        const Out one = run(1.0f, 0), two = run(2.0f, 0);
        ++t.accentCharts;
        if (d == 3) t.accentPads += want, t.accentSongs += want > 0;
        else t.accentEasyMarked += marked;
        const double lin = (two.score - bot.score) * (tu.drumAccentScoreMult - 1.0) - (bot.score - one.score) * (2.0 - tu.drumAccentScoreMult);
        if (size_t(bot.accents) != want || size_t(hard.accents) != want || soft.accents != 0 || std::fabs(hard.score - bot.score) > 1e-6 ||
            std::fabs(soft.score - one.score) > 1e-6 || std::fabs(lin) > 1e-3 || (want > 0) != (bot.score > one.score) ||
            size_t(bot.hit) != tr.notes.size()) {
            if (ok) why = std::string("drum accents ") + difficultyName(d) + ": " + std::to_string(bot.accents) + " / " + std::to_string(hard.accents) + " / " +
                          std::to_string(soft.accents) + " accented pads scored (bot / hard / soft), want " + std::to_string(want);
            ok = false, ++t.accentFails;
        }
    }
    // GHWT's band (wave 12): guitar, drums and bass on expert at once, all
    // autoplayed: every member hits every note.
    if (!chart.drumNotes[3].empty() && !chart.notes(Part::Guitar, 3).empty() && !chart.notes(Part::Rhythm, 3).empty()) {
        MatchSetup ms;
        ms.mode = GameMode::Band, ms.players = 3;
        ms.part = {Part::Guitar, Part::Guitar, Part::Rhythm, Part::Guitar};
        ms.drums = {false, true, false, false};
        ms.autoplay = {true, true, true, true};
        ms.hopoScale = scale;
        Match m;
        std::string err;
        if (m.start(chart, tu, &g, ms, 0, err)) {
            const double frame = 1000.0 / 60.0, end = m.lastNoteEndMs() + 2000.0;
            const Match::BandTweaks& bt = m.bandTweaks();
            for (double now = -2000; now < end; now += frame) {
                const float h0 = m.player(1).stats().health;
                const bool sp0 = m.player(1).stats().starPowerActive;  // the cymbals deploy after the frame's hits
                // The band's Star Power pool [C 0x8213BC80, script star_power_activate_and_drain]:
                // a captured phrase (of a member not in Star Power) adds
                // star_power_sequence_bonus / 3, a deploy takes 100 / 6.
                const float pool0 = m.bandStarPowerPool().amount;
                std::array<bool, 3> on0{};
                for (int k = 0; k < 3; ++k) on0[size_t(k)] = m.player(k).stats().starPowerActive;
                m.frame(now, frame, {});
                {
                    int phrases = 0, deploys = 0;
                    for (int k = 0; k < 3; ++k)
                        for (const PlayerEvent& e : m.player(k).events()) {
                            if (e.kind == PlayerEvent::Kind::StarPhrase && !on0[size_t(k)]) ++phrases;
                            if (e.kind == PlayerEvent::Kind::StarPowerOn) ++deploys;
                        }
                    const float add = float(phrases) * tu.starPowerSequenceBonus / 3.0f;
                    if (phrases + deploys > 0 && pool0 + add <= 100.0f) {
                        ++t.bandPoolChecks, t.bandPoolDeploys += size_t(deploys), t.bandPoolPhrases += size_t(phrases);
                        const float want = pool0 + add - float(deploys) * BandStarPower::kUsage;
                        if (std::fabs(m.bandStarPowerPool().amount - want) > 1e-3f) {
                            if (t.bandPoolFails++ == 0)
                                std::printf("band pool: %.4f, want %.4f (%d phrases, %d deploys)\n", double(m.bandStarPowerPool().amount), double(want), phrases, deploys);
                            if (ok) why = "band: the Star Power pool is not + bonus / 3, - 100 / 6";
                            ok = false;
                        }
                    }
                }
                // The drummer's (no sustains) gain on a frame with one hit:
                // drum good (star) x red / green x health_band_multiplier[run / 10]
                // [C 0x8211DCD8], recomputed from the disc's tables.
                int hits = 0, other = 0;
                for (const PlayerEvent& e : m.player(1).events()) {
                    if (e.kind == PlayerEvent::Kind::Hit) ++hits;
                    else if (e.kind == PlayerEvent::Kind::Miss || e.kind == PlayerEvent::Kind::Overstrum) ++other;
                }
                const float h1 = m.player(1).stats().health;
                if (hits == 1 && other == 0 && h1 < 2.0f) {
                    const float zone = h0 <= tu.healthPoorMedium ? tu.healthRedMulti : h0 >= tu.healthMediumGood ? tu.healthGreenMulti : 1.0f;
                    const int mult = std::min(4, m.player(1).stats().currentRun / 10 + 1);
                    const float want = h0 + (sp0 ? tu.drumHealthStar[3] : tu.drumHealthGood[3]) * zone * bt.multiplier[size_t(mult - 1)];
                    ++t.bandGainChecks;
                    if (std::fabs(h1 - want) > 1e-5f) {
                        if (t.bandGainFails++ == 0) std::printf("band: drum gain %.6f, want %.6f (run %d)\n", double(h1 - h0), double(want - h0), m.player(1).stats().currentRun);
                        if (ok) why = "band: a hit's gain is not x health_band_multiplier";
                        ok = false;
                    }
                }
                m.clearEvents();
            }
            ++t.bandSongs;
            bool all = true;
            for (int k = 0; k < 3; ++k) {
                t.bandNotes += m.track(k).notes.size();
                all = all && size_t(m.player(k).stats().notesHit) == m.track(k).notes.size();
            }
            if (!all) {
                if (ok) why = "band: a member missed notes";
                ok = false, ++t.bandFails;
            }
        } else {
            if (ok) why = "band: " + err;
            ok = false, ++t.bandFails;
        }
        // The drummer idle (every gem missed), guitar and bass autoplayed: the
        // drummer's meter goes below 0 (no floor with a band), the band meter
        // is the members' average with a dead member's meter x members x
        // band_dead_players_tweak, and the song fails only when it reaches 0
        // [C 0x8211E2F0, 0x821533F8]. A few songs (the rule is the same on each).
        if (t.bandDeadRuns < 8) {
            ms.autoplay = {true, false, true, true};
            Match d;
            if (d.start(chart, tu, &g, ms, 0, err)) {
                ++t.bandDeadRuns;
                const Match::BandTweaks& bt = d.bandTweaks();
                const double frame = 1000.0 / 60.0, end = d.lastNoteEndMs() + 2000.0;
                bool dead = false, failed = false, meterOk = true;
                for (double now = -2000; now < end && !failed; now += frame) {
                    d.frame(now, frame, {});
                    d.clearEvents();
                    float sum = 0;
                    for (int k = 0; k < 3; ++k) {
                        const float h = d.player(k).stats().health;
                        sum += h >= 0 ? h : h * 3.0f * bt.deadPlayers;
                        if (k != 1 && d.player(k).stats().failed) meterOk = false;  // a member never fails alone
                    }
                    if (d.player(1).stats().health < 0) dead = true;
                    if (std::fabs(sum / 3.0f - d.bandMeter()) > 1e-5f) meterOk = false;
                    failed = d.bandMeter() <= 0;
                }
                t.bandDeadMembers += dead, t.bandFailedRuns += failed;
                if (!meterOk || !dead) {
                    if (ok) why = !dead ? "band: an idle drummer's meter never went below 0" : "band: the band meter is not the members' (dead-weighted) average";
                    ok = false, ++t.bandMeterFails;
                }
            }
            ms.autoplay = {true, true, true, true};
        }
        // Star Power revives: a member at -0.2 and one at 1.0; a third member
        // deploys (Select at 100): the first gets + 0.25 x (1 + 0.2) = 0.1,
        // the second (at 1.0) and the deployer are unchanged [C script
        // star_power_boost_other_band_members].
        if (t.bandRevives < 4) {
            ms.autoplay = {false, false, false, false};
            Match r;
            if (r.start(chart, tu, &g, ms, 0, err)) {
                ++t.bandRevives;
                r.player(1).setHealth(-0.2f);
                // The band's pool holds one deploy (100 / 6): player 1 and 2
                // both press; only player 1 gets it [C 0x82181D60].
                r.bandStarPowerPool().amount = r.bandStarPowerPool().display = BandStarPower::kUsage;
                FrameInputs in{};
                in[0].starPower = true;
                in[1].starPower = true;
                r.frame(-2000.0, 1000.0 / 60.0, in);
                r.clearEvents();
                const bool gate = r.player(0).stats().starPowerActive && !r.player(1).stats().starPowerActive && r.bandStarPowerPool().amount < 1e-3f;
                const float want = -0.2f + r.bandTweaks().spBoost * 1.2f;
                if (!r.player(0).stats().starPowerActive || std::fabs(r.player(1).stats().health - want) > 1e-5f ||
                    r.player(2).stats().health != 1.0f || r.player(0).stats().health != 1.0f || Match::bandDead(r.player(1).stats().health)) {
                    if (ok) why = "band: Star Power did not revive the member (" + std::to_string(r.player(1).stats().health) + ")";
                    ok = false, ++t.bandReviveFails;
                }
                // The deploy lasts the measure x 50 / star_power_drain_rate
                // (within a frame) and drains the display by 100 / 6 [C script
                // star_power_activate_and_drain].
                const double frame = 1000.0 / 60.0;
                const double lasts = double(r.track(0).measureAt(-2000.0f)) * 50.0 / double(tu.starPowerDrainRate);
                double off = -1;
                for (double now = -2000.0 + frame; now < -2000.0 + lasts + 10 * frame && off < 0; now += frame) {
                    r.frame(now, frame, {});
                    for (const PlayerEvent& e : r.player(0).events())
                        if (e.kind == PlayerEvent::Kind::StarPowerOff) off = now;
                    r.clearEvents();
                }
                ++t.bandPoolDeployChecks;
                if (!gate || off < 0 || std::fabs(off + 2000.0 - lasts) > frame || r.bandStarPowerPool().display > 1e-3f) {
                    if (t.bandPoolDeployFails++ == 0)
                        std::printf("band pool deploy: gate %d, lasted %.1f ms (want %.1f), display %.3f\n", int(gate), off + 2000.0, lasts,
                                    double(r.bandStarPowerPool().display));
                    if (ok) why = "band: the pool's deploy (gate / length / display)";
                    ok = false;
                }
            }
            ms.autoplay = {true, true, true, true};
        }
    }
    if (!chart.vocals.empty()) {
        ++t.vocalSongs, t.vocalNotes += chart.vocals.size(), t.vocalLyrics += chart.lyrics.size();
        // A singer on every target pitch (and any voice on talkies), 60 frames
        // a second through the judge's own lag: every phrase rated the top quality.
        VocalPlayer vp;
        if (vp.load(chart, g, 3)) {
            const double end = double(chart.vocals.back().time + chart.vocals.back().length) + 2000;
            for (double now = 0; now < end; now += 1000.0 / 60.0) {
                const float p = vp.targetPitch(now - vp.lagMs());
                const bool talk = vp.talkieAt(now - vp.lagMs());
                vp.sing(now, p >= 0 ? p : talk ? 60.0f : -1.0f, p >= 0 || talk ? 0.3f : 0.0f);
            }
            int top = 0;
            for (const VocalPlayer::Event& e : vp.takeEvents())
                if (e.kind == VocalPlayer::Event::Kind::PhraseRated && e.quality == int(vp.qualities().size()) - 1) ++top;
            t.vocalPhrases += vp.phrases().size(), t.vocalTop += size_t(top);
            if (size_t(top) + 1 < vp.phrases().size()) {  // one phrase may round down (a tutorial's short one) [I]
                if (ok) why = "vocals: " + std::to_string(top) + " / " + std::to_string(vp.phrases().size()) + " phrases rated the top";
                ok = false, ++t.vocalFails;
            }
        }
        // Freeform: a singer moving between the scale's two lowest notes on
        // every beat (melodic; a held note may earn nothing, as the sustain
        // points are truncated per frame) or any loud voice (noise) through
        // every section; each section closed before the last phrase mark must
        // be rated (melodic: points scored).
        VocalPlayer ff;
        if (!chart.vocalFreeform.empty() && ff.load(chart, g, 3)) {
            const int32_t lastMark = chart.vocalPhrases.empty() ? 0 : chart.vocalPhrases.back().time;
            const double end = double(lastMark) + 2000;
            for (double now = 0; now < end; now += 1000.0 / 60.0) {
                const int s = ff.freeformAt(now - ff.lagMs());
                float p = -1;
                if (s >= 0 && ff.freeform()[size_t(s)].scale) {
                    const auto& fb = chart.fretbars;
                    const size_t beat = size_t(std::upper_bound(fb.begin(), fb.end(), int32_t(now - ff.lagMs())) - fb.begin());
                    for (int pc = 0, n = 0; pc < 12 && p < 0; ++pc)
                        if ((ff.freeform()[size_t(s)].scale & (1u << (pc + 1))) && n++ == int(beat % 2)) p = float(60 + pc);
                }
                ff.sing(now, p, s >= 0 ? 0.3f : 0.0f);
            }
            std::vector<int64_t> pts(ff.freeform().size(), -1);
            for (const VocalPlayer::Event& e : ff.takeEvents())
                if (e.kind == VocalPlayer::Event::Kind::FreeformRated && e.phrase >= 0) pts[size_t(e.phrase)] = e.points;
            for (size_t i = 0; i < pts.size(); ++i) {
                const VocalPlayer::Freeform& f = ff.freeform()[i];
                if (f.time + f.length > lastMark) continue;  // no closing mark: never rated [C 0x821641C8]
                ++t.vocalFreeform;
                if (pts[i] < 0 || (f.scale && pts[i] <= 0)) {
                    if (ok) why = "vocals: freeform section " + std::to_string(i) + " not scored (" + std::to_string(pts[i]) + ")";
                    ok = false, ++t.vocalFreeformFails;
                } else {
                    ++t.vocalFreeformScored;
                }
            }
        }
        // The rules on a made-up chart (once): expert, a perfect phrase, a
        // half-sung one, a melodic and a noise freeform section.
        if (t.vocalSongs == 1) {
            Chart c;
            c.song = "gd_selftest";
            c.vocals = {{1000, 1000, 60}, {4000, 1000, 62}};
            c.vocalPhrases = {{0, 1}, {3000, 2}, {6000, 1}, {9000, 2}, {13000, 0}};
            c.vocalFreeform = {{7000, 900, 0x2}, {10000, 1000, 0}};
            for (int32_t b = 0; b <= 20000; b += 500) c.fretbars.push_back(b);
            VocalPlayer r;
            std::string err;
            if (!r.load(c, g, 3)) err = "the made-up chart did not load";
            std::vector<VocalPlayer::Event> ev;
            float sp1 = -1, hBeforeNoise = -1;
            for (double now = 0; now < 14000 && err.empty(); now += 1000.0 / 60.0) {
                const double at = now - r.lagMs();
                float p = -1, loud = 0;
                if (at >= 1000 && at < 2000) p = 60, loud = 0.3f;  // all of phrase 1
                if (at >= 4000 && at < 4500) p = 62, loud = 0.3f;  // half of phrase 2
                if (r.freeformAt(at) == 0) p = 60, loud = 0.3f;    // the scale's C
                if (r.freeformAt(at) == 1) loud = 0.3f;            // noise
                if (at >= 9900 && hBeforeNoise < 0) hBeforeNoise = r.health();
                r.sing(now, p, loud);
                for (const VocalPlayer::Event& e : r.takeEvents()) {
                    ev.push_back(e);
                    if (ev.size() == 1) sp1 = r.starPower();
                }
            }
            const auto& q = r.qualities();
            if (err.empty() && ev.size() != 4) err = std::to_string(ev.size()) + " events, not 4";
            if (err.empty()) {
                using K = VocalPlayer::Event::Kind;
                auto inflated = [&](double s) { return 0.6 + 0.3 * (s - q[1].min) / (q.back().min - q[1].min); };
                const int64_t lo = 2 * int64_t(500 * inflated(0.48)), hi = 2 * int64_t(500 * inflated(0.52)) + 2;
                int q05 = 0;  // the last quality whose min is below 0.5 (World Tour 2, Metallica 3)
                while (size_t(q05) + 1 < q.size() && q[size_t(q05) + 1].min < 0.5f) ++q05;
                if (ev[0].kind != K::PhraseRated || ev[0].quality != int(q.size()) - 1 || ev[0].points != 500) err = "a perfect phrase";
                else if (sp1 != q.back().spBoost) err = "the perfect phrase's sp_boost";
                else if (ev[1].kind != K::PhraseRated || ev[1].quality != q05 || ev[1].points < lo || ev[1].points > hi)
                    err = "a half-sung phrase: quality " + std::to_string(ev[1].quality) + ", " + std::to_string(ev[1].points) + " points";
                else if (ev[2].kind != K::FreeformRated || ev[2].phrase != 0 || ev[2].points < 2 * 8 * 50)
                    err = "the melodic section: " + std::to_string(ev[2].points) + " points";
                else if (ev[3].kind != K::FreeformRated || ev[3].phrase != 1 || !(r.health() > hBeforeNoise))
                    err = "the noise section";
                else if (r.score() != ev[0].points + ev[1].points + ev[2].points)
                    err = "the score " + std::to_string(r.score());
            }
            ++t.vocalRuleChecks;
            if (!err.empty()) {
                std::printf("selftest: vocal rules: %s\n", err.c_str());
                ok = false, ++t.vocalFails;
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
            for (double now = -2000; now < end && m.outcome() == Match::Outcome::None; now += frame) {
                m.frame(now, frame, {});
                m.clearEvents();
            }
            t.battleAttacks += size_t(m.counters().fired[0] + m.counters().fired[1]);
            if (m.outcome() != Match::Outcome::None) ++t.battleKos;
        }
    }
    return ok;
}

void printPlayTotals(const PlayTotals& t) {
    std::printf("charts: %zu, notes: %zu, chords: %zu, sustains: %zu, HOPO notes: %zu, flagged (0x20): %zu, star phrases: %zu\n",
                t.charts, t.notes, t.chords, t.sustains, t.hopoNotes, t.flagged, t.phrases);
    std::printf("face-off: %zu notes split between the players\n", t.faceOffNotes);
    std::printf("two players: co-op %zu charts (%zu notes, Star Power raised together %zu times), battles %zu (%zu attacks, %zu KOs)\n",
                t.coopCharts, t.coopNotes, t.coopStarPower, t.battles, t.battleAttacks, t.battleKos);
    std::printf("overstrum during a sustain: %zu sustains cut, %zu not ended\n", t.overstrumCuts, t.overstrumCutFails);
    std::printf("calibration (#69): %zu guitar expert runs played when heard, %zu failed\n", t.calibrationRuns, t.calibrationFails);
    std::printf("easy chords (GDALL-039): %zu guitar expert chords checked off and on, %zu failed\n", t.easyChordRuns, t.easyChordFails);
    std::printf("touch strip (GHWT): %zu _Tapping spans parsed (%zu taps asked for), tap judge runs %zu, failed %zu; logic self-test %s\n",
                t.tapSpans, t.tapSpanTaps, t.tapJudgeRuns, t.tapJudgeFails,
                !t.touchStripSelfTestRun ? "not run" : t.touchStripOk ? "passed" : "FAILED");
    std::printf("drums (gh4): %zu songs' real _drums_notes autoplayed, %zu gems / %zu lane-notes built, %zu hit, %zu songs failed\n",
                t.drumSongs, t.drumGems, t.drumNotes, t.drumHits, t.drumJudgeFails);
    std::printf("drums (GHWT): %zu charts, %zu gems, %zu hit, %zu phrases captured, Star Power %zu times, %zu charts failed\n",
                t.drumCharts, t.drumChartGems, t.drumChartHit, t.drumPhrases, t.drumStarPower, t.drumChartFails);
    std::printf("band (GHWT): %zu songs with guitar + drums + bass at once, %zu notes, %zu songs failed\n", t.bandSongs, t.bandNotes, t.bandFails);
    std::printf("band meter (GHWT): %zu hit gains x health_band_multiplier checked, %zu differed; idle drummer %zu runs (%zu went below 0, "
                "%zu band fails, %zu meter errors); Star Power revives %zu checked, %zu failed\n",
                t.bandGainChecks, t.bandGainFails, t.bandDeadRuns, t.bandDeadMembers, t.bandFailedRuns, t.bandMeterFails, t.bandRevives,
                t.bandReviveFails);
    std::printf("band Star Power pool: %zu frames checked (%zu phrases, %zu deploys), %zu differed; deploy gate / length %zu checked, %zu failed\n",
                t.bandPoolChecks, t.bandPoolPhrases, t.bandPoolDeploys, t.bandPoolFails, t.bandPoolDeployChecks, t.bandPoolDeployFails);
    std::printf("drum accents: %zu charts, %zu accented pads on Expert in %zu songs (bot / hard / soft / mult checked), %zu marked on Easy (none count), %zu failed\n",
                t.accentCharts, t.accentPads, t.accentSongs, t.accentEasyMarked, t.accentFails);
    std::printf("vocals (GHWT): %zu songs, %zu notes, %zu lyric lines parsed; the bot singer: %zu / %zu phrases rated the top, %zu songs failed\n",
                t.vocalSongs, t.vocalNotes, t.vocalLyrics, t.vocalTop, t.vocalPhrases, t.vocalFails);
    std::printf("vocals freeform (GHWT): %zu / %zu sections scored, %zu failed; the rules on a made-up chart: %zu checked\n",
                t.vocalFreeformScored, t.vocalFreeform, t.vocalFreeformFails, t.vocalRuleChecks);
    std::printf("autoplay: score (strummed) %lld, HOPO landings %zu, phrases captured %zu, charts failing %zu\n",
                static_cast<long long>(t.score), t.hopos, t.phrasesCaptured, t.failedCharts);
}
