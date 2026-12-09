// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/format_checks.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <vector>

#include "data/qb.h"
#include "data/qbkey.h"
#include "data/anim.h"
#include "data/font.h"
#include "data/havok.h"
#include "data/scene.h"
#include "data/texture.h"
#include "render/texture_codec.h"

namespace {

constexpr uint32_t kQb = qbkey::key(".qb");
constexpr uint32_t kMqb = qbkey::key(".mqb");
constexpr uint32_t kSqb = qbkey::key(".sqb");

bool checkQb(const Pak& pak, const PakEntry& e, FormatStats& s, std::string& what) {
    auto span = pak.data(e);
    size_t unused = 0;
    try {
        qb::File f = qb::decode(span.first, span.second, &unused);
        ++s.qbFiles;
        s.qbSections += f.sections.size();
        for (const qb::Section& sec : f.sections)
            if (sec.value.type == qb::Type::Script) ++s.qbScripts;
        s.qbUnused += unused;
        if (f.fileKey != e.fullName && !f.sections.empty()) {
            what = "qb file key differs from the pak entry";
            return false;
        }
        if (unused) {
            what = std::to_string(unused) + " bytes not accounted for";
            return false;
        }
        return true;
    } catch (const std::exception& ex) {
        what = ex.what();
        return false;
    }
}

// Havok packfiles (.hkc, .rag): the packfile checks (data/scene.h) and the
// reflection decode (data/havok.h, GD06-015).
void checkHavok(const uint8_t* p, size_t n, FormatStats& s) {
    scene::parseHavok(p, n);
    const havok::Physics ph = havok::parse(p, n);
    s.havokBodies += ph.bodies.size();
    s.havokConstraints += ph.constraints.size();
    for (const havok::Body& b : ph.bodies)
        if (b.name.compare(0, 8, "Bone_ACC") == 0) ++s.havokAccessoryBodies;
        else if (b.shape.kind == havok::Shape::MoppMesh) s.havokTriangles += b.shape.triangles;
}

// Scenes, models, skins (one format) and Havok collision (data/scene.h).
bool checkScene(const Pak& pak, const PakEntry& e, FormatStats& st, std::string& what) {
    auto [p, n] = pak.data(e);
    try {
        if (e.type == qbkey::key(".hkc")) checkHavok(p, n, st);
        else
            scene::parse(p, n, e.type == qbkey::key(".skin") ? scene::Kind::Skin
                               : e.type == qbkey::key(".mdl") ? scene::Kind::Mdl
                                                              : scene::Kind::Scn);
        return true;
    } catch (const std::exception& ex) {
        what = ex.what();
        return false;
    }
}

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }

// .pfx (spec 8.8): u32 node array key, u32 count, count x {u32 prefix key,
// u32 byte offset into the index list, u32 index count} sorted by key, then
// the u16 node indices; offsets count from the index list's start.
bool checkPfx(const uint8_t* d, size_t n, std::string& what) {
    if (n < 8) return what = "too short", false;
    const uint32_t count = be32(d + 4);
    const size_t list = 8 + size_t(count) * 12;
    if (list > n) return what = "table past the end", false;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* e = d + 8 + 12 * size_t(i);
        if (i && be32(e) <= be32(e - 12)) return what = "prefixes not sorted by key", false;
        if (list + be32(e + 4) + size_t(be32(e + 8)) * 2 > n) return what = "indices past the end", false;
    }
    return true;
}

// Level 0 of a texture decoded to RGBA8 is one colour (every texel the
// same): a blank decode (the tester's "decodes blank" check).
void countSingleColour(const gh3tex::Texture& t, const std::string& type, FormatStats& s) {
    if (t.levels.empty() || !t.supported) return;
    std::vector<uint8_t> rgba;
    if (!gfx::decodeToRgba8(t.format, t.levels[0].data(), t.levels[0].size(), t.width, t.height, rgba) || rgba.size() < 4) return;
    ++s.textures;
    for (size_t i = 4; i < rgba.size(); i += 4)
        if (std::memcmp(&rgba[i], &rgba[0], 4) != 0) return;
    ++s.singleColour, ++s.singleColourByType[type + (std::min(t.width, t.height) <= 16 ? " (<=16)" : " (>16)")];
}

}  // namespace

// .wav (spec 9.3, little-endian): RIFF/WAVE with exactly three chunks in
// this order: fmt (32 bytes: tag 0x165 XMA, 16, ..., stream count 1, ...,
// version 2, ..., channels 1 or 2, u16 0), data (whole 2,048-byte packets),
// seek (u32 1, u32 packet count, packet-count x u32, non-decreasing, first 0).
bool checkWavSpec(const uint8_t* d, size_t n, std::string& what) {
    if (n < 12 || std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0) return what = "not RIFF/WAVE", false;
    if (le32(d + 4) + 8 != n) return what = "RIFF size", false;
    static const char* const kOrder[3] = {"fmt ", "data", "seek"};
    size_t o = 12, packets = 0;
    for (int c = 0; c < 3; ++c) {
        if (o + 8 > n) return what = std::string("no ") + kOrder[c] + " chunk", false;
        if (std::memcmp(d + o, kOrder[c], 4) != 0) return what = std::string("chunk ") + std::to_string(c + 1) + " is not " + kOrder[c], false;
        const uint32_t size = le32(d + o + 4);
        const uint8_t* b = d + o + 8;
        if (o + 8 + size > n) return what = "chunk past the end", false;
        if (c == 0) {
            if (size != 32) return what = "fmt is not 32 bytes", false;
            if (le16(b) != 0x165 || le16(b + 2) != 16) return what = "fmt is not XMA (0x165, 16)", false;
            if (le16(b + 8) != 1 || b[11] != 2) return what = "fmt stream count / version", false;
            if ((b[29] != 1 && b[29] != 2) || le16(b + 30) != 0) return what = "fmt channels", false;
        } else if (c == 1) {
            if (size % 2048) return what = "data is not whole 2048-byte packets", false;
            packets = size / 2048;
        } else {
            if (size < 8 || le32(b) != 1) return what = "seek head", false;
            const uint32_t count = le32(b + 4);
            if (count != packets) return what = "seek count is not the data's packet count", false;
            if (size != 8 + 4 * size_t(count)) return what = "seek size", false;
            for (uint32_t i = 0; i < count; ++i)
                if (i ? le32(b + 8 + 4 * i) < le32(b + 4 + 4 * i) : le32(b + 8) != 0) return what = "seek entries", false;
        }
        o += 8 + size;
    }
    if (o != n) return what = "bytes after the seek chunk", false;
    return true;
}

bool checkPakFile(const Pak& pak, const PakEntry& e, FormatStats& s, std::string& what) {
    const std::string type = qbkey::name(e.type);
    bool ok = true;
    if (e.type == kQb || e.type == kMqb || e.type == kSqb) ok = checkQb(pak, e, s, what);
    else if (e.type == qbkey::key(".scn") || e.type == qbkey::key(".mdl") || e.type == qbkey::key(".skin") ||
             e.type == qbkey::key(".hkc"))
        ok = checkScene(pak, e, s, what);
    else if (e.type == qbkey::key(".rag")) {  // Havok packfile, like .hkc [C data]
        auto [p, n] = pak.data(e);
        try {
            checkHavok(p, n, s);
        } catch (const std::exception& ex) {
            what = ex.what(), ok = false;
        }
    } else if (e.type == qbkey::key(".ska") || e.type == qbkey::key(".ske") || e.type == qbkey::key(".fnt")) {
        auto [p, n] = pak.data(e);
        try {
            if (e.type == qbkey::key(".ska")) anim::parseClip(p, n);
            else if (e.type == qbkey::key(".ske")) anim::parseSkeleton(p, n);
            else {
                const font::Font f = font::parseFont(p, n);
                const gh3tex::Texture t = font::decodeFontTexture(f, p, n);  // its glyph page decodes too
                countSingleColour(t, ".fnt", s);
                if (t.width != f.texWidth || t.height != f.texHeight) throw std::runtime_error("font page size");
            }
        } catch (const std::exception& ex) {
            what = ex.what(), ok = false;
        }
    } else if (e.type == qbkey::key(".nqb")) {  // zone node arrays: ordinary QB [C data]
        auto [p, n] = pak.data(e);
        size_t unused = 0;
        try {
            qb::decode(p, n, &unused);
            if (unused) what = "unused bytes", ok = false;
        } catch (const std::exception& ex) {
            what = ex.what(), ok = false;
        }
    } else if (e.type == qbkey::key(".img") || e.type == qbkey::key(".tex")) {  // textures (data/texture.h)
        auto [p, n] = pak.data(e);
        try {
            std::vector<gh3tex::Texture> ts;
            if (e.type == qbkey::key(".img")) ts.push_back(gh3tex::decodeImg(p, n));
            else ts = gh3tex::decodeTexDict(p, n);
            for (const gh3tex::Texture& t : ts) countSingleColour(t, type, s);
            for (const gh3tex::Texture& t : ts) {
                if (t.depth <= 1) continue;  // volumes: every slice untiled (3D tiling, GD06-014)
                if (int(t.levels.size()) != t.depth) throw std::runtime_error("volume slices");
                for (const Bytes& sl : t.levels) {
                    if (sl.size() != size_t((t.width + 3) / 4) * size_t((t.height + 3) / 4) * 16) throw std::runtime_error("volume slice size");
                    for (uint8_t c : sl) s.volumeHash = (s.volumeHash ^ c) * 0x01000193u;  // FNV-1a, vs tools/img.py
                }
                ++s.volumes;
                s.volumeSlices += size_t(t.depth);
            }
        } catch (const std::exception& ex) {
            what = ex.what(), ok = false;
        }
    } else if (e.type == qbkey::key(".wav")) {
        auto [p, n] = pak.data(e);
        ok = checkWavSpec(p, n, what);
    } else if (e.type == qbkey::key(".pfx")) {
        auto [p, n] = pak.data(e);
        ok = checkPfx(p, n, what);
    } else if (e.type == qbkey::key(".table")) {  // one u32, 0xE5F50254 in all 12 [C data; meaning I]
        auto [p, n] = pak.data(e);
        if (n != 4 || be32(p) != 0xE5F50254u) what = "unexpected .table", ok = false;
    } else if (e.type == qbkey::key(".dbg")) {  // the debug name text (Disc::loadNames)
        auto [p, n] = pak.data(e);
        const std::string text(reinterpret_cast<const char*>(p), n);
        if (text.find("[LineNumbers]") == std::string::npos && text.find("[Checksums]") == std::string::npos)
            what = "not a debug text", ok = false;
    } else {
        ++s.notDecoded[type];
        return true;
    }
    if (ok) ++s.decoded[type];
    return ok;
}

void printFormatStats(const FormatStats& s) {
    for (auto& [t, n] : s.decoded) std::printf("decoded      %-8s %6zu\n", t.c_str(), n);
    std::printf("havok: %zu rigid bodies (%zu accessory bones), %zu constraints, %zu collision triangles\n", s.havokBodies,
                s.havokAccessoryBodies, s.havokConstraints, s.havokTriangles);
    std::printf("volume textures %zu (%zu slices, 3D tiled, FNV-1a %08x)\n", s.volumes, s.volumeSlices, unsigned(s.volumeHash));
    std::printf("textures decoded to one colour (level 0): %zu of %zu", s.singleColour, s.textures);
    for (auto& [t, n] : s.singleColourByType) std::printf(", %s %zu", t.c_str(), n);
    std::printf("\n");
    for (auto& [t, n] : s.notDecoded) std::printf("not decoded  %-8s %6zu (no decoder yet)\n", t.c_str(), n);
}
