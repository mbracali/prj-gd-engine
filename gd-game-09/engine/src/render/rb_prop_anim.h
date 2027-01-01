// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "data/bytes.h"

// A PropAnim record's keysets, read for RbTrackView and RbHudView.
//
// Rev 5 (Rock Band 1) [C data: all 120 PropAnims of RB1's tracksystem.milo]:
// object header, RndAnimatable part, set count, then per set the target,
// the property path, the key type, 4 x type bytes, the keys, 12 - 4 x type
// bytes.
//
// Rev 9 (Rock Band 2, card C6) [C data: all 571 top-level PropAnims of the
// RB2 disc's 7173 milos, each read to its exact end]:
//   u32 9, u32 2 (object rev), str type, u8 props flag (0 on the disc),
//   str note, u32 anim rev (4), f32 frame range end, u32 rate, u32 sets;
//   per set: u32 key type, u32 the same type again, str target, the
//   property path (u8 0: none; u8 1, u16 nodes, u32 line, per node u32
//   type and a symbol (5, 0x12) or u32), u32 interpolation [I: 0..3; 1
//   on 1293 of 1428 sets], u32 key count, the keys:
//     0 float   f32 value, f32 frame
//     1 colour  f32 r g b a, f32 frame
//     2 object  str directory [I: empty in every track key], str name, f32 frame
//     3 bool    u8, f32 frame
//     4 quat    f32 x y z w, f32 frame
//     5 vector3 f32 x y z, f32 frame
//   No bytes after the last key.
//
// Rev 11 (The Beatles: Rock Band, card C2) [C data: 2465 of the 2467
// PropAnims in the disc's ui/ milos read to their exact end]: rev 9's
// layout, with two more fields per set after the interpolation: a symbol
// (empty on the disc [I: an interpolation handler]) and a u32 (1 on quat
// sets, 2 or 3 on vector3 sets: scale / position, 4 on some object sets,
// else 0 [I: a transform part / exception id]).
namespace rbprop {

struct Key {
    std::array<float, 4> v{};
    std::string name;  // object keys
    float frame = 0;
};
struct KeySet {
    int type = 0;  // 0 float, 1 colour, 2 object, 3 bool, 4 quat, 5 vector3, 6 symbol (gd09)
    std::string target, prop, sub;
    std::vector<Key> keys;
    int interp = -1;  // rev 9's interpolation (0 step [I], 1 linear [I]); -1 rev 5
    int part = 0;     // rev 11's per-set u32 (2 scale, 3 position on vector3 sets [I])
};

// False when the record is not read to the end of its sets (an unknown rev
// or key type); `out` keeps the sets read before it.
inline bool parse(const Bytes& r, std::vector<KeySet>& out, float* endFrame = nullptr, uint32_t* rateOut = nullptr) {
    out.clear();
    size_t p = 0;
    auto u32 = [&](uint32_t& v) {
        if (p + 4 > r.size()) return false;
        v = uint32_t(r[p]) << 24 | uint32_t(r[p + 1]) << 16 | uint32_t(r[p + 2]) << 8 | r[p + 3];
        p += 4;
        return true;
    };
    auto f32 = [&](float& v) {
        uint32_t b;
        if (!u32(b)) return false;
        std::memcpy(&v, &b, 4);
        return true;
    };
    auto str = [&](std::string& s) {
        uint32_t n;
        if (!u32(n) || n > 4096 || p + n > r.size()) return false;
        s.assign(reinterpret_cast<const char*>(r.data() + p), n);
        p += n;
        return true;
    };
    auto path = [&](KeySet& k) {
        if (p >= r.size()) return false;
        uint32_t nodes = 0;
        if (r[p] == 0) {
            ++p;
        } else {
            if (p + 7 > r.size()) return false;
            nodes = uint32_t(r[p + 1]) << 8 | r[p + 2];
            p += 7;
        }
        for (uint32_t i = 0; i < nodes; ++i) {
            uint32_t nt, v;
            std::string s;
            if (!u32(nt)) return false;
            if (nt == 5 || nt == 0x12) {
                if (!str(s)) return false;
            } else if (!u32(v)) {
                return false;
            }
            if (i == 0) k.prop = s;
            else if (i == 1) k.sub = s;
        }
        return true;
    };
    auto keys = [&](KeySet& k, uint32_t count) {
        if (count > 4096) return false;
        k.keys.resize(count);
        for (Key& key : k.keys) {
            const int n = k.type == 0 ? 1 : k.type == 1 || k.type == 4 ? 4 : k.type == 5 ? 3 : 0;
            for (int i = 0; i < n; ++i)
                if (!f32(key.v[size_t(i)])) return false;
            if (k.type == 2) {
                std::string dir;
                if (!str(dir) || !str(key.name)) return false;
            } else if (k.type == 6) {
                if (!str(key.name)) return false;  // gd09 spec 3.3: symbol keys
            } else if (k.type == 3) {
                if (p >= r.size()) return false;
                key.v[0] = r[p++] != 0 ? 1.0f : 0.0f;
            }
            if (!f32(key.frame)) return false;
        }
        return true;
    };
    uint32_t rev, v, sets;
    std::string s;
    if (!u32(rev) || (rev != 5 && rev != 9 && rev != 11) || !u32(v) || !str(s)) return false;
    if (rev == 5) {
        if (!u32(v)) return false;
        ++p;
    } else {
        ++p;  // the props flag
        if (!str(s)) return false;  // the note
    }
    float end;
    uint32_t rate = 0;
    if (!u32(v) || !f32(end) || !u32(rate) || !u32(sets) || sets > 256) return false;
    if (endFrame) *endFrame = end;
    if (rateOut) *rateOut = rate;
    for (uint32_t i = 0; i < sets; ++i) {
        KeySet k;
        uint32_t type, count;
        if (rev == 9 || rev == 11) {
            uint32_t interp;
            if (!u32(type) || !u32(v) || type > 6 || !str(k.target) || !path(k) || !u32(interp)) return false;
            if (rev == 11) {
                std::string handler;
                uint32_t part;
                if (!str(handler) || !u32(part)) return false;
                k.part = int(part);
            }
            if (!u32(count)) return false;
            k.type = int(type);
            k.interp = int(interp);
            if (!keys(k, count)) return false;
        } else {
            // Rev 5 knows types 0..3; an unknown type ends the read (the
            // sets before it are kept, as RB1's reader did).
            if (!str(k.target) || !path(k) || !u32(type)) return false;
            if (type > 3) return true;
            k.type = int(type);
            p += 4 * type;
            if (!u32(count) || !keys(k, count)) return false;
            p += 12 - 4 * type;
            if (p > r.size()) return false;
        }
        out.push_back(std::move(k));
    }
    return true;
}

}  // namespace rbprop
