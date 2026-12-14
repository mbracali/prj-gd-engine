// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

class Disc;

// One song's chart: songs\<name>.mid.qb in SONGS/<name>_song.pak.xen
// (docs/formats.md "Song charts"). Times in ms. Rendering-free (L17).
enum class Part : uint8_t { Guitar, Rhythm, GuitarCoop, RhythmCoop, Count };
constexpr int kDifficulties = 4;  // Easy, Medium, Hard, Expert
const char* partName(Part p);
const char* difficultyName(int d);

struct ChartNote {
    int32_t time = 0, length = 0;
    uint8_t frets = 0;    // bit 0 green .. bit 4 orange [C data: bits 0-4 and 0x20 only]
    bool open = false;    // gh4: an open note (flags 0x20; bass) [I]
    bool flag20 = false;  // mask bit 0x20 [I: GH3's forced (HOPO-flip) flag; confirm in the XEX]
    // gh4: flags 0x40 = the note is a hammer-on, decided when the chart was
    // built (ProcessHammerOns 0x8214EE70 writes the same bit for jam songs:
    // single fret, not the previous note's, within the first beat /
    // default_hammer_on_measure_scale) [C 0x8214EE70; data: 1267 of 1270
    // Enter Sandman expert notes match that rule, the rest forced].
    bool gh4 = false, hopo = false;
};

struct ChartPhrase {
    int32_t time = 0, length = 0;
    int32_t notes = 0;  // Star Power / battle-star phrases: notes in the phrase
};

// GHWT guitar touch strip: a _Tapping span, played by tapping the touch strip
// (no strum) rather than strummed [C data: <song><infix>_<Diff>_Tapping, an
// array of [time, length, count] int triples]. `count` is the taps in the span
// (1, 2 or 4 observed on the disc). Distinct from "tapping HOPOs"
// (hammer-ons/pull-offs), which the strummed guitar judge already handles.
struct TapPhrase {
    int32_t time = 0, length = 0, count = 0;
};

struct TimeSig {
    int32_t time = 0, num = 4, den = 4;
};

struct ChartEvent {  // the *_notes arrays: (time, note, length[, value])
    int32_t time = 0, note = 0, length = 0;
    int32_t value = -1;  // the optional 4th number (-1: none) [I: velocity]
};

struct ChartMarker {
    int32_t time = 0;
    uint32_t text = 0;  // key of the marker's text
};

struct PartChart {
    std::array<std::vector<ChartNote>, kDifficulties> notes;
    std::array<std::vector<ChartPhrase>, kDifficulties> star, starBattle;
    // The GHWT touch-strip tap spans (_Tapping), parsed always (purely
    // additive); the touch-strip subsystem reads them when enable_touch_strip
    // (qb 0x09383b1b) is on. Empty on most songs / difficulties.
    std::array<std::vector<TapPhrase>, kDifficulties> tapping;
    bool empty() const {
        for (const auto& n : notes)
            if (!n.empty()) return false;
        return true;
    }
};

// GHWT drums [C data: <song>_song_drum_<Diff>, (time, packed) pairs as
// gh4's guitar, packed = flags << 16 | length]. The pad bits, matched
// against the drummer's kit-piece notes (_drums_notes) on four songs (wave
// 12, docs/gamepad-profiles.md): 0x01 green (floor tom), 0x02 red (snare),
// 0x04 yellow (hi-hat cymbal), 0x08 blue (tom), 0x10 orange (crash cymbal),
// 0x20 kick.
enum DrumPad : uint8_t { kPadGreen = 0x01, kPadRed = 0x02, kPadYellow = 0x04, kPadBlue = 0x08, kPadOrange = 0x10, kPadKick = 0x20 };
// Accents: flag bit 7 + k marks pad bit k (k 0..4) accented; the kick has
// none and 0x1000 is not read [C 0x82187FB8 (the gem builder keeps bits 7..11
// as gem words 9..13), 0x821213A0 (IsAccent reads word 9 + lane, lane < 5)].
// On the disc an accented gem carries 0x1f80 (or 0x1e80: no red), ~3 % of gems.
struct DrumChartNote {
    int32_t time = 0;
    uint8_t pads = 0;     // DrumPad bits
    uint8_t accents = 0;  // DrumPad bits accented (of `pads`)
};
// GHWT vocals [C data: <song>_song_vocals (time, length, pitch) triples;
// <song>_vocals_phrases (time, kind) pairs; <song>_vocals_note_range
// [low, high]; <song>_vocals_freeform [time, length, ?]; <song>_lyrics
// {time, text} with the text a string key]. Pitch is a MIDI note, except
// 2: a 1 ms connector between two notes of different pitches (a slide), and
// 26: a spoken note (a talkie) [I: from the data of four songs, wave 12].
struct VocalChartNote {
    int32_t time = 0, length = 0;
    int pitch = 0;
    static constexpr int kSlide = 2, kTalkie = 26;
};
struct VocalPhraseMark {
    int32_t time = 0;
    int kind = 0;  // 0 the phrases' end / a gap, 1 and 2 alternate [I]
};
struct LyricLine {
    int32_t time = 0;
    uint32_t text = 0;  // a string key
};

struct Chart {
    std::string song;
    // GHWT's drum part per difficulty, its Star Power phrases and drum fills ([start, end]).
    std::array<std::vector<DrumChartNote>, kDifficulties> drumNotes;
    std::array<std::vector<ChartPhrase>, kDifficulties> drumStar, drumFill;
    // GHWT's vocal part (one chart for every difficulty).
    std::vector<VocalChartNote> vocals;
    std::vector<VocalPhraseMark> vocalPhrases;
    std::vector<ChartPhrase> vocalFreeform;
    std::vector<LyricLine> lyrics;
    int vocalLow = 0, vocalHigh = 0;
    std::array<PartChart, size_t(Part::Count)> parts;
    std::vector<ChartPhrase> faceOffP1, faceOffP2, bossP1, bossP2;
    std::vector<TimeSig> timesig;
    std::vector<int32_t> fretbars;
    std::vector<ChartMarker> markers;
    // The event arrays by their suffix (scripts, anim, triggers, cameras,
    // lightshow, crowd, drums, performance).
    std::vector<ChartEvent> cameras, lightshow, crowd, drums, anim, scriptsNotes, triggers, performanceNotes;
    // <song>_scripts: scripts run at a time ({time, scr}), e.g. the boss
    // songs' boss_battle_begin_deathlick [C data].
    struct TimedScript {
        int32_t time = 0;
        uint32_t script = 0;
    };
    std::vector<TimedScript> scripts;

    const std::vector<ChartNote>& notes(Part p, int diff) const { return parts[size_t(p)].notes[size_t(diff)]; }
};

// Loads a song's chart from the disc; throws std::runtime_error.
Chart loadChart(const Disc& disc, const std::string& songName);
