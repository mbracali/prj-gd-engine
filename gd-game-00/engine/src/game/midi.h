// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// A small Standard MIDI File reader (format 0 / 1, running status, meta and
// sysex skipped) and a tempo map, for the songs' Harmonix MIDI (game/chart_build).
// Defensive: a truncated or garbled file yields the events read so far, never
// a crash.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gd00::midi {

struct Event {
    uint32_t tick = 0;   // absolute
    uint8_t status = 0;  // 0xFF meta; else the channel status (running status resolved)
    uint8_t d1 = 0;      // note / controller; meta: the meta type
    uint8_t d2 = 0;      // velocity / value
    std::string text;    // meta payload

    bool noteOn() const { return (status & 0xF0) == 0x90 && d2 != 0; }
    bool noteOff() const { return (status & 0xF0) == 0x80 || ((status & 0xF0) == 0x90 && d2 == 0); }
    bool note() const { return (status & 0xF0) == 0x80 || (status & 0xF0) == 0x90; }
};

struct Track {
    std::string name;  // the first track-name meta (0x03)
    std::vector<Event> events;  // file order, ticks absolute
};

struct File {
    uint16_t division = 480;  // ticks per quarter note
    std::vector<Track> tracks;
    bool truncated = false;   // the data ended (or broke) early; what was read is kept

    // The track named `name` (surrounding spaces ignored), or nullptr.
    const Track* track(const std::string& name) const;
};

// False (with a reason) when the bytes are not a usable MIDI file at all
// (no header, SMPTE timing). A damaged track ends early (File::truncated).
bool parse(const uint8_t* data, size_t size, File& out, std::string* error = nullptr);

// Ticks -> seconds from the tempo events (meta 0x51) of track 0, 120 BPM
// until the first one: the same map as gd-engine-core's readers.
class TempoMap {
public:
    void build(const File& f);
    double seconds(double tick) const;

private:
    struct Tempo {
        double tick, sec, usPerBeat;
    };
    std::vector<Tempo> tempos_{{0, 0, 500000}};
    int division_ = 480;
};

}  // namespace gd00::midi
