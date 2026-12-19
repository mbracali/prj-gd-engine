// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The Standard MIDI File reader and tempo map (game/midi.h).
#include "game/midi.h"

#include <algorithm>

namespace gd00::midi {

namespace {

// A bounds-checked cursor: every read reports failure instead of running off the end.
struct Cursor {
    const uint8_t* p;
    size_t n, i = 0;
    bool ok = true;
    size_t left() const { return n - i; }
    uint8_t u8() {
        if (i >= n) return ok = false, 0;
        return p[i++];
    }
    uint32_t be(int bytes) {
        uint32_t v = 0;
        for (int k = 0; k < bytes; ++k) v = (v << 8) | u8();
        return v;
    }
    uint32_t var() {
        uint32_t v = 0;
        for (int k = 0; k < 4; ++k) {
            const uint8_t c = u8();
            v = (v << 7) | (c & 0x7F);
            if (!(c & 0x80)) return v;
        }
        ok = false;  // longer than 4 bytes: corrupt
        return v;
    }
    bool skip(size_t k) {
        if (k > left()) return ok = false;
        i += k;
        return true;
    }
};

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// One MTrk body; false when it ended early or broke.
bool parseTrack(Cursor c, Track& t) {
    uint32_t tick = 0;
    uint8_t running = 0;
    while (c.left()) {
        tick += c.var();
        if (!c.ok) return false;
        Event e;
        e.tick = tick;
        const uint8_t b = c.u8();
        if (!c.ok) return false;
        if (b == 0xFF) {
            e.status = 0xFF;
            e.d1 = c.u8();
            const uint32_t len = c.var();
            if (!c.ok || len > c.left()) return false;
            e.text.assign(reinterpret_cast<const char*>(c.p + c.i), len);
            c.i += len;
            if (e.d1 == 0x2F) return true;  // end of track
            if (e.d1 == 0x03 && t.name.empty()) t.name = e.text;
            t.events.push_back(std::move(e));
            continue;
        }
        if (b == 0xF0 || b == 0xF7) {  // sysex: skipped
            const uint32_t len = c.var();
            if (!c.ok || !c.skip(len)) return false;
            running = 0;
            continue;
        }
        if (b >= 0xF1) return false;  // not valid in a file: stop this track
        if (b & 0x80) {
            running = b;
            e.d1 = c.u8();
        } else {
            if (!running) return false;  // a data byte without a status
            e.d1 = b;
        }
        e.status = running;
        const uint8_t kind = running & 0xF0;
        if (kind != 0xC0 && kind != 0xD0) e.d2 = c.u8();
        if (!c.ok) return false;
        e.d1 &= 0x7F, e.d2 &= 0x7F;
        t.events.push_back(std::move(e));
    }
    return true;  // no end-of-track meta: tolerated
}

}  // namespace

const Track* File::track(const std::string& name) const {
    for (const Track& t : tracks)
        if (trim(t.name) == name) return &t;
    return nullptr;
}

bool parse(const uint8_t* data, size_t size, File& out, std::string* error) {
    out = {};
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    if (!data || size < 14) return fail("not a MIDI file (too short)");
    Cursor c{data, size};
    if (c.be(4) != 0x4D546864u) return fail("not a MIDI file (no MThd)");
    const uint32_t hlen = c.be(4);
    c.be(2);  // format: 0 and 1 read the same way here
    const uint32_t ntracks = c.be(2);
    out.division = uint16_t(c.be(2));
    if (out.division & 0x8000) return fail("SMPTE MIDI timing is not supported");
    if (out.division == 0) return fail("MIDI division is 0");
    if (hlen < 6 || !c.skip(hlen - 6)) return fail("truncated MIDI header");
    while (out.tracks.size() < ntracks && c.left() >= 8) {
        const uint32_t id = c.be(4), len = c.be(4);
        const size_t avail = std::min<size_t>(len, c.left());
        if (avail < len) out.truncated = true;
        if (id == 0x4D54726Bu) {  // MTrk
            Track t;
            if (!parseTrack(Cursor{c.p + c.i, avail}, t)) out.truncated = true;
            out.tracks.push_back(std::move(t));
        }
        c.i += avail;
    }
    if (out.tracks.size() < ntracks) out.truncated = true;
    return true;
}

void TempoMap::build(const File& f) {
    division_ = f.division ? f.division : 480;
    tempos_ = {{0, 0, 500000}};
    if (f.tracks.empty()) return;
    for (const Event& e : f.tracks[0].events) {
        if (e.status != 0xFF || e.d1 != 0x51 || e.text.size() != 3) continue;
        const double us = double((uint8_t(e.text[0]) << 16) | (uint8_t(e.text[1]) << 8) | uint8_t(e.text[2]));
        if (us <= 0) continue;
        const double sec = seconds(e.tick);
        if (tempos_.back().tick == double(e.tick)) tempos_.pop_back();
        tempos_.push_back({double(e.tick), sec, us});
    }
}

double TempoMap::seconds(double tick) const {
    auto it = std::upper_bound(tempos_.begin(), tempos_.end(), tick, [](double t, const Tempo& x) { return t < x.tick; });
    const Tempo& t = *(it == tempos_.begin() ? it : it - 1);
    return t.sec + (tick - t.tick) * t.usPerBeat / division_ / 1e6;
}

}  // namespace gd00::midi
