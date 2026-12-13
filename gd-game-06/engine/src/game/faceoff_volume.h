// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "game/chart.h"

// p2_faceoff's guitar volume (gameplay-notes-r2.md P-07 follow-up, Rounds
// 7 and 15). Each player has a guitar_volume (100 / 0) and its own guitar
// stream instance; UpdateGuitarVolume turns the two volumes into each
// instance's (left, right) level: both on, p1 hard left and p2 hard right
// at 100; one on, that one centred at 85 / 85; off, 0 / 0.
//
// The section walk (each player's own <song>_faceoffpN sections, at song
// time + check_time_early x 1000 + the input offset) first updates both
// in-section flags (p1, p2), then handles the edges in the order p1 start,
// p2 end, p2 start, p1 end, each followed by UpdateGuitarVolume. A start
// of A: A back to 100 if A's last_faceoff_note is 100 (then 0); B, not in
// a section, muted (its volume saved in its last_faceoff_note). An end of
// A while B is in a section: A's volume saved, A muted. Hits write 100,
// misses (volume not already 0) and overstrums 0, then UpdateGuitarVolume:
// the last write wins.
class FaceOffVolume {
public:
    // One instance level write: left / right 0..1 and the ramp (s).
    struct Level {
        float left = 0, right = 0, ramp = 0;
    };
    static constexpr float kRampUp = 0.0f;     // guitarvolumeramptimeup
    static constexpr float kRampDown = 0.02f;  // guitarvolumeramptimedown
    static constexpr float kFull = 1.0f;       // guitarvolumefullstereolevel 100
    static constexpr float kPartial = 0.85f;   // guitarvolumepartialstereolevel 85

    FaceOffVolume() = default;
    FaceOffVolume(std::vector<ChartPhrase> p1, std::vector<ChartPhrase> p2, double offsetMs)
        : sections_{std::move(p1), std::move(p2)}, offsetMs_(offsetMs) {}

    // The first UpdateGuitarVolume (both at 100, faceoff_volumes_init): both
    // instances written (what they held before: UNKNOWN, taken as changed).
    void init() {
        applied_ = {-1, -1};
        update();
    }
    // One frame of the section walk at song time `nowMs`.
    void step(double nowMs) {
        const double t = nowMs + offsetMs_;
        std::array<bool, 2> was = inside_;
        std::array<bool, 2> started{false, false}, ended{false, false};
        for (int p = 0; p < 2; ++p) {
            const auto& s = sections_[size_t(p)];
            size_t& k = next_[size_t(p)];
            while (k < s.size() && t >= double(s[k].time) + s[k].length) ++k;
            inside_[size_t(p)] = k < s.size() && t >= double(s[k].time);
            started[size_t(p)] = !was[size_t(p)] && inside_[size_t(p)];
            ended[size_t(p)] = was[size_t(p)] && !inside_[size_t(p)];
        }
        if (started[0]) start(0);
        if (ended[1]) end(1);
        if (started[1]) start(1);
        if (ended[0]) end(0);
    }
    // The hit / miss events (GuitarEvent_HitNotes / _MissedNote / unnecessary note).
    void hit(int p) { write(p, 100); }
    void miss(int p) {
        if (volume_[size_t(p & 1)] != 0) write(p, 0);
    }
    void overstrum(int p) { write(p, 0); }

    float volume(int p) const { return volume_[size_t(p & 1)]; }
    float lastNote(int p) const { return last_[size_t(p & 1)]; }
    bool inside(int p) const { return inside_[size_t(p & 1)]; }
    // The instance levels written so far, and whether this frame wrote any
    // (the caller passes them to the mixer and clears the flag).
    const Level& level(int p) const { return level_[size_t(p & 1)]; }
    bool written(int p) const { return written_[size_t(p & 1)]; }
    void clearWritten() { written_ = {false, false}; }
    int writes() const { return writes_; }

private:
    void start(int a) {
        const int b = 1 - a;
        if (last_[size_t(a)] == 100) last_[size_t(a)] = 0, volume_[size_t(a)] = 100;
        if (!inside_[size_t(b)]) last_[size_t(b)] = volume_[size_t(b)], volume_[size_t(b)] = 0;
        update();
    }
    void end(int a) {
        const int b = 1 - a;
        if (inside_[size_t(b)]) last_[size_t(a)] = volume_[size_t(a)], volume_[size_t(a)] = 0;
        update();
    }
    void write(int p, float v) {
        volume_[size_t(p & 1)] = v;
        update();
    }
    void set(int p, float l, float r, float ramp) {
        level_[size_t(p)] = {l, r, ramp};
        written_[size_t(p)] = true;
        ++writes_;
    }
    // UpdateGuitarVolume, two players on the same part (Round 15 table).
    void update() {
        const float v1 = volume_[0], v2 = volume_[1], o1 = applied_[0], o2 = applied_[1];
        const Level& l1 = level_[0];
        const Level& l2 = level_[1];
        const bool c1 = v1 != o1 || (v1 == 100 && l1.left == 0 && l1.right == 0) || (v1 != 100 && (l1.left > 0 || l1.right > 0));
        const bool c2 = v2 != o2 || (v2 == 100 && l2.left == 0 && l2.right == 0) || (v2 != 100 && (l2.left == 1.0f || l2.right == 1.0f));
        if (!c1 && !c2) return;
        const bool on1 = v1 == 100, on2 = v2 == 100;
        if (c1 && c2) {
            if (on1 && on2) set(0, kFull, 0, kRampUp), set(1, 0, kFull, kRampUp);
            else if (on1) set(0, kPartial, kPartial, kRampUp), set(1, 0, 0, kRampDown);
            else if (on2) set(0, 0, 0, kRampDown), set(1, kPartial, kPartial, kRampUp);
            else set(0, 0, 0, kRampDown), set(1, 0, 0, kRampDown);
        } else if (c2) {
            if (o2 == 100) {  // p2 went off
                if (on1) set(0, kPartial, kPartial, kRampDown);
                else set(0, 0, 0, 0);
                set(1, 0, 0, kRampDown);
            } else {  // p2 went on
                if (on1) set(0, kFull, 0, kRampUp), set(1, 0, kFull, kRampUp);
                else set(0, 0, 0, 0), set(1, kPartial, kPartial, kRampUp);
            }
        } else {
            if (o1 == 100) {  // p1 went off
                set(0, 0, 0, kRampDown);
                if (on2) set(1, kPartial, kPartial, kRampDown);
                else set(1, 0, 0, 0);
            } else {  // p1 went on
                if (on2) set(0, kFull, 0, kRampUp), set(1, 0, kFull, kRampUp);
                else set(0, kPartial, kPartial, kRampUp), set(1, 0, 0, 0);
            }
        }
        applied_ = {v1, v2};
    }

    std::array<std::vector<ChartPhrase>, 2> sections_;
    double offsetMs_ = 0;
    std::array<size_t, 2> next_{0, 0};
    std::array<bool, 2> inside_{false, false};
    std::array<float, 2> volume_{100, 100}, last_{100, 100}, applied_{100, 100};
    std::array<Level, 2> level_{};
    std::array<bool, 2> written_{false, false};
    int writes_ = 0;
};
