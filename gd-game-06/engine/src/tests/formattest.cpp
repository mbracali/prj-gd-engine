// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/formattest.h"

#include <SDL3/SDL_log.h>

#include <algorithm>
#include <array>
#include <unordered_map>
#include <cctype>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "data/anim.h"
#include "data/disc.h"
#include "data/font.h"
#include "data/fsb.h"
#include "data/inflate.h"
#include "data/matlib.h"
#include "data/pak.h"
#include "data/qb.h"
#include "data/qbkey.h"
#include "data/texture.h"
#include "tests/format_checks.h"

// --formattest <disc>: every file on the disc, the loose ones and every file
// inside every archive, read by type with our reader for that format, to its
// last byte (gd-game-06/docs/spec/formats.md). A file is "read" when the
// spec accounts for every byte of it (consumed bytes == file size, or the
// spec's padding rule) and our reader parses it; "not covered" when the spec
// lacks what that needs (no layout, no size / padding rule: a spec gap, the
// reason is printed; our reader still runs and its problems count); a
// "problem" when our reader or the spec's rule fails on it. Fields the spec
// marks UNKNOWN are kept as raw bytes of their size (listed per type).
namespace {

uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint16_t be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
size_t align(size_t v, size_t a) { return (v + a - 1) / a * a; }
bool allBytes(const uint8_t* p, size_t from, size_t to, uint8_t v) {
    for (size_t i = from; i < to; ++i)
        if (p[i] != v) return false;
    return true;
}
std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
bool endsWith(const std::string& s, const char* t) {
    const size_t n = std::strlen(t);
    return s.size() >= n && s.compare(s.size() - n, n, t) == 0;
}

// One file's outcome: read to its last byte, not covered by the spec (why),
// or a problem (what).
struct Outcome {
    enum Kind { Read, NotCovered, Problem } kind = Read;
    std::string why;
};
Outcome read() { return {}; }
Outcome gap(std::string why) { return {Outcome::NotCovered, std::move(why)}; }
Outcome problem(std::string what) { return {Outcome::Problem, std::move(what)}; }

struct Row {
    size_t files = 0, read = 0, notCovered = 0, problems = 0;
    uint64_t bytes = 0;
    std::map<std::string, size_t> gaps;  // reason -> files
    std::string unknownRaw;              // the spec's UNKNOWN fields, kept raw
    int printed = 0;                     // problems printed (5 a type)
};

class Test {
public:
    explicit Test(Disc& disc) : disc_(disc) {}
    int run();

private:
    Disc& disc_;
    std::vector<std::string> order_;
    std::map<std::string, Row> rows_;
    int printed_ = 0;
    FormatStats stats_;
    // compress.toc.xen: key -> (inflated size, disc size)
    std::map<uint32_t, std::pair<uint32_t, uint32_t>> toc_;
    size_t streams_ = 0, shaders_ = 0;
    // 8.9: template key -> its first pass record's bytes 0x1C-0x3B (8.5)
    std::unordered_map<uint32_t, std::array<uint8_t, 32>> passInputs_;
    bool haveMatlib_ = false;
    // Scene name keys not in the name lists when the scene was read:
    // (type, path, keys), checked after every .dbg is read.
    std::vector<std::pair<uint32_t, std::string>> sceneUnknown_;
    struct PendingNames {
        std::string type, path;
        std::vector<std::pair<uint32_t, std::string>> keys;
    };
    std::vector<PendingNames> pending_;
    std::map<std::string, size_t> sceneSpec_;  // spec statements the data contradict -> count

    Row& row(const std::string& type, const char* unknown = nullptr) {
        if (!rows_.count(type)) order_.push_back(type);
        Row& r = rows_[type];
        if (unknown && r.unknownRaw.empty()) r.unknownRaw = unknown;
        return r;
    }
    void add(const std::string& type, const std::string& path, uint64_t bytes, const Outcome& o, const char* unknown = nullptr) {
        Row& r = row(type, unknown);
        ++r.files, r.bytes += bytes;
        switch (o.kind) {
        case Outcome::Read: ++r.read; break;
        case Outcome::NotCovered: ++r.notCovered, ++r.gaps[o.why]; break;
        case Outcome::Problem:
            ++r.problems;
            if (++r.printed <= 5) std::printf("PROBLEM %s %s: %s\n", type.c_str(), path.c_str(), o.why.c_str());
            break;
        }
    }

    Bytes readFile(const std::string& path, const std::string& type, Outcome& o);
    Outcome toc(const Bytes& b);
    Outcome tocList(const Bytes& b);
    void pak(const std::string& path);
    void inner(const Pak& pak, const PakEntry& e);
    Outcome img(const uint8_t* p, size_t n, bool loose);
    Outcome tex(const uint8_t* p, size_t n);
    Outcome fnt(const uint8_t* p, size_t n);
    Outcome pfx(const uint8_t* p, size_t n);
    Outcome wav(const uint8_t* p, size_t n);
    Outcome fsb(const std::string& path);
    Outcome dat(const Bytes& b, const std::string& path);
    Outcome bik(const Bytes& b);
    Outcome png(const Bytes& b);
    Outcome standardKey(const Bytes& b);
    Outcome qbFile(const uint8_t* p, size_t n);
    Outcome ska(const uint8_t* p, size_t n);
    Outcome havok(const uint8_t* p, size_t n);
    Outcome dbg(const uint8_t* p, size_t n);
    Outcome matlib(const Bytes& b);
    Outcome scene(const uint8_t* p, size_t n, int kind);  // 0 .scn, 1 .mdl, 2 .skin
    Outcome pakLayout(const Pak& p, size_t headerSize, bool hasPab);
};

// A stored file: the raw deflate stream inflated (spec 3.1: the stream ends
// on the file's last byte, it inflates to the TOC's size, the TOC's disc
// size is the file's), else the bytes as stored.
Bytes Test::readFile(const std::string& path, const std::string& type, Outcome& o) {
    if (!disc_.compressed(path)) return disc_.readRaw(path);
    const Bytes raw = disc_.readRaw(path);
    size_t used = 0;
    Bytes out;
    try {
        out = inflateRaw(raw.data(), raw.size(), &used);
    } catch (const std::exception& ex) {
        o = problem(std::string("deflate: ") + ex.what());
        return {};
    }
    ++streams_;
    std::string rel = lower(path.substr(std::strlen("DATA/COMPRESSED/")));
    std::replace(rel.begin(), rel.end(), '/', '\\');
    const auto it = toc_.find(qbkey::key(rel));
    if (used != raw.size()) o = problem("deflate stream ends at " + std::to_string(used) + " of " + std::to_string(raw.size()) + " bytes");
    else if (it == toc_.end()) o = problem("not in compress.toc.xen");
    else if (it->second.first != out.size()) o = problem("inflated " + std::to_string(out.size()) + " bytes, TOC says " + std::to_string(it->second.first));
    else if (it->second.second != raw.size()) o = problem("disc size differs from the TOC");
    (void)type;
    return out;
}

// 3.2: TOC1, count, first entry offset, u32 UNKNOWN, 16 zero bytes, entries
// of 16 bytes (key, inflated size, disc size, u32 UNKNOWN) sorted by key,
// then zero to the end of the file.
Outcome Test::toc(const Bytes& b) {
    const uint8_t* p = b.data();
    if (b.size() < 0x20 || std::memcmp(p, "TOC1", 4) != 0) return problem("no TOC1 header");
    const uint32_t count = be32(p + 4), first = be32(p + 8);
    if (first != 0x20 || !allBytes(p, 0x10, 0x20, 0)) return problem("header");
    const size_t end = first + 16 * size_t(count);
    if (end > b.size()) return problem("entries past the end");
    uint32_t prev = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* e = p + first + 16 * size_t(i);
        const uint32_t key = be32(e);
        if (i && key <= prev) return problem("entries not sorted by key");
        prev = key;
        toc_[key] = {be32(e + 4), be32(e + 8)};
    }
    if (!allBytes(p, end, b.size(), 0)) return problem("non-zero bytes after the entries");
    return read();
}

// 3.3: lines "Name: <path> <disc size> <key in lower-case hex>" CR LF, the
// TOC's set.
Outcome Test::tocList(const Bytes& b) {
    size_t lines = 0;
    std::set<uint32_t> seen;
    for (size_t o = 0; o < b.size();) {
        size_t e = o;
        while (e + 1 < b.size() && !(b[e] == '\r' && b[e + 1] == '\n')) ++e;
        if (e + 1 >= b.size()) return problem("line " + std::to_string(lines + 1) + " does not end in CR LF");
        const std::string line(b.begin() + long(o), b.begin() + long(e));
        char path[512];
        unsigned long size = 0;
        unsigned key = 0;
        int used = 0;
        if (line.rfind("Name: ", 0) != 0 || std::sscanf(line.c_str() + 6, "%511s %lu %x%n", path, &size, &key, &used) != 3 ||
            size_t(6 + used) != line.size())
            return problem("line " + std::to_string(lines + 1) + " is not \"Name: <path> <size> <key>\"");
        const auto it = toc_.find(key);
        if (it == toc_.end() || it->second.second != size || qbkey::key(lower(path)) != key)
            return problem(std::string("line for ") + path + " does not match the TOC");
        seen.insert(key);
        ++lines;
        o = e + 2;
    }
    if (seen.size() != toc_.size()) return problem("lists " + std::to_string(seen.size()) + " of the TOC's " + std::to_string(toc_.size()) + " files");
    return read();
}

// 5: a QB file; every byte accounted for (qb::decode's unused bytes).
Outcome Test::qbFile(const uint8_t* p, size_t n) {
    size_t unused = 0;
    try {
        qb::decode(p, n, &unused);
    } catch (const std::exception& ex) {
        return problem(ex.what());
    }
    if (unused) return problem(std::to_string(unused) + " bytes not accounted for");
    return read();
}

// 8.1: the texel data starts at 0x1000 and is "texel data size" (0x20)
// bytes: the file ends there.
Outcome Test::img(const uint8_t* p, size_t n, bool loose) {
    gh3tex::Texture t;
    try {
        t = gh3tex::decodeImg(p, n);
    } catch (const std::exception& ex) {
        return problem(ex.what());
    }
    (void)loose;
    // End rule: the header page is 4,096 bytes, the file is 4,096 + (texel
    // data size) / (mip level count); mip and base data offsets 0.
    const uint32_t dataSize = be32(p + 0x20), mips = p[0x14];
    if (be32(p + 0x18) || be32(p + 0x24)) return problem("mip / base data offset not 0");
    if (!mips || dataSize % mips) return problem("texel data size is not a multiple of the mip count");
    if (0x1000 + size_t(dataSize / mips) != n)
        return problem("file length " + std::to_string(n) + ", spec says 4096 + " + std::to_string(dataSize) + " / " + std::to_string(mips));
    return read();
}

// 8.2: the dictionary ends with its last texture's data (base data offset
// 0x24 + texel data size 0x20 of the image headers, counted from the start).
Outcome Test::tex(const uint8_t* p, size_t n) {
    std::vector<gh3tex::Texture> ts;
    try {
        ts = gh3tex::decodeTexDict(p, n);
    } catch (const std::exception& ex) {
        return problem(ex.what());
    }
    const uint16_t count = be16(p + 6);
    // The hash table: 0x1C to the image-header table, 28 + 12 x 2^bits bytes
    // of 0xEF; bits = 1 for 0 or 1 textures, else bitlength(count - 1) + 1.
    uint32_t wantBits = 1;
    if (count > 1) {
        wantBits = 1;
        for (uint32_t v = uint32_t(count - 1); v; v >>= 1) ++wantBits;
    }
    const uint32_t bits = be32(p + 0x14), table = be32(p + 8);  // the header's own layout (8.2: after the s32 -1); its "word at 0x18" is the 0x1C word
    if (bits != wantBits) return problem("hash table bits " + std::to_string(bits) + ", spec says " + std::to_string(wantBits));
    if (size_t(table) != 0x1C + 28 + 12 * (size_t(1) << bits) || !allBytes(p, 0x1C, table, 0xEF)) return problem("hash table");
    if (!count) {  // empty: both table offsets 0x50, then zero bytes to 4,096
        if (table != 0x50 || be32(p + 12) != 0x50 || n != 4096 || !allBytes(p, 0x50, n, 0)) return problem("empty dictionary layout");
        return read();
    }
    size_t end = 0;
    for (uint32_t i = 0; i < count; ++i) end = std::max(end, size_t(be32(p + table + 0x28 * i + 0x24)) + be32(p + table + 0x28 * i + 0x20));
    if (end == n) return read();
    return problem("the last texture ends at " + std::to_string(end) + " of " + std::to_string(n));
}

// 8.6: header, map, button map, glyphs (0x24 each) up to the texture,
// texture header, texels from the next 4,096-byte boundary to the end.
Outcome Test::fnt(const uint8_t* p, size_t n) {
    try {
        const font::Font f = font::parseFont(p, n);
        const gh3tex::Texture t = font::decodeFontTexture(f, p, n);
        if (t.width != f.texWidth || t.height != f.texHeight) return problem("font page size");
        if (be32(p + 0x10) != 0x200A4) return problem("glyph table offset");
        if (be32(p + 0x20054) != 0x0001DEAD || be32(p + 0x20058) != 0xFFFFFFFFu) return problem("0x20054 words");
        if (!allBytes(p, 0x20060, 0x200A0, 0)) return problem("0x20060-0x2009F not zero");
        // Glyph count = 1 + the largest value of the character and button maps.
        uint32_t top = 0;
        for (size_t i = 0; i < 65536 + 32; ++i) top = std::max<uint32_t>(top, be16(p + 0x14 + 2 * i));
        const size_t glyphEnd = 0x200A4 + 0x24 * (size_t(top) + 1);
        const uint32_t texAt = be32(p + 0x200A0);
        if (texAt != align(glyphEnd, 0x1000) || !allBytes(p, glyphEnd, texAt, 0)) return problem("texture offset is not the 4,096 boundary after the glyphs");
        if (be32(p + texAt) != 0x0A281102u || be32(p + texAt + 0x1C) != 0x28) return problem("texture header");
        const size_t px = align(size_t(texAt) + 0x28 + 0x34, 0x1000);
        if (!allBytes(p, texAt + 0x28 + 0x34, px, 0)) return problem("texture header padding");
        // "format code 2, one byte per texel": the image header's class byte
        // (0x03) is 2 and bits per texel (0x15) 8 in all 16 (the compression
        // code at 0x16 is 5, DXT5).
        if (p[texAt + 3] != 2 || p[texAt + 0x15] != 8) return problem("texture class / bits per texel");
        const size_t w = be16(p + texAt + 8), h = be16(p + texAt + 10);
        if (n - px != align(w, 128) * align(h, 128)) return problem("texel bytes are not roundup(w,128) x roundup(h,128)");
    } catch (const std::exception& ex) {
        return problem(ex.what());
    }
    return read();
}

// 8.8 .pfx: u32 node array key, u32 count, count x {key, byte offset into
// the index list, index count} sorted by key, then the u16 node indices.
Outcome Test::pfx(const uint8_t* p, size_t n) {
    if (n < 8) return problem("short");
    const uint32_t count = be32(p + 4);
    const size_t list = 8 + 12 * size_t(count);
    if (list > n) return problem("table past the end");
    size_t end = list;
    uint32_t prev = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint8_t* e = p + 8 + 12 * size_t(i);
        if (i && be32(e) <= prev) return problem("prefixes not sorted by key");
        prev = be32(e);
        end = std::max(end, list + be32(e + 4) + 2 * size_t(be32(e + 8)));
    }
    if (end > n) return problem("indices past the end");
    if (end == n) return read();
    return gap("8.8: .pfx padding after the index list (" + std::to_string(n - end) + " bytes) has no rule");
}

// 9.3: RIFF/WAVE, exactly fmt (32 bytes), data (whole 2,048-byte packets),
// seek (u32 1, u32 packet count, packet-count x u32 non-decreasing from 0).
Outcome Test::wav(const uint8_t* p, size_t n) {
    std::string what;
    if (!checkWavSpec(p, n, what)) return problem(what);
    return read();
}

// 9.1: FSB3 (song banks decrypted), 24 + headers + data = file size; the
// sample headers padded with zeros to 16 bytes.
Outcome Test::fsb(const std::string& path) {
    FsbBank bank;
    try {
        bank = loadFsb(disc_, path, "");
    } catch (const std::exception& ex) {
        return problem(ex.what());
    }
    uint8_t head[24];
    disc_.readRange(path, 0, head, sizeof head);
    if (bank.encrypted) fsbDecrypt(head, sizeof head, 0);
    const uint32_t count = le32(head + 4), shdr = le32(head + 8);
    if (le32(head + 16) != 0x00030001u) return problem("version");
    Bytes h(shdr);
    disc_.readRange(path, 24, h.data(), h.size());
    if (bank.encrypted) fsbDecrypt(h.data(), h.size(), 24);
    size_t o = 0;
    for (uint32_t i = 0; i < count; ++i) {
        // Codec data: six u32 (0x20, ?, ?, codec size - 16, 1, packet
        // count = stored / 2,048), then one seek u32 a packet, the first 0,
        // non-decreasing; codec size = 24 + 4 x packets.
        if (o + 80 > h.size()) return problem("sample header past the headers");
        const uint8_t* sh = h.data() + o;
        const size_t hs = le16(sh), codec = hs - 80, stored = le32(sh + 36);
        if (hs < 80 + 24 || o + hs > h.size()) return problem("sample " + std::to_string(i) + ": header size");
        const uint8_t* c = sh + 80;
        const size_t packets = stored / 2048;
        if (stored % 2048 || le32(c) != 0x20 || le32(c + 12) != codec - 16 || le32(c + 16) != 1 || le32(c + 20) != packets || codec != 24 + 4 * packets)
            return problem("sample " + std::to_string(i) + ": codec data head");
        for (size_t k = 0; k < packets; ++k)
            if (k ? le32(c + 24 + 4 * k) < le32(c + 20 + 4 * k) : le32(c + 24) != 0) return problem("sample " + std::to_string(i) + ": seek table");
        o += hs;
    }
    if (align(o, 16) != shdr && align(24 + o, 16) - 24 != shdr) return problem("sample headers end at " + std::to_string(o) + " of " + std::to_string(shdr));
    if (!allBytes(h.data(), o, shdr, 0)) return problem("sample header padding not zero");
    return read();
}

// 9.2: u32 count, u32 bank size, count x 20 bytes (key, index, 12 zero).
Outcome Test::dat(const Bytes& b, const std::string& path) {
    if (b.size() < 8) return problem("short");
    const uint32_t count = be32(b.data());
    if (8 + 20 * size_t(count) != b.size()) return problem("size is not 8 + 20 x count");
    const std::string fsbPath = path.substr(0, path.size() - std::strlen(".dat.xen")) + ".fsb.xen";
    const auto bank = disc_.size(fsbPath);
    if (!bank) return problem("no " + fsbPath + " beside it (9.2: the index of that bank)");
    if (be32(b.data() + 4) != *bank) return problem("bank size differs from the .fsb.xen");
    for (uint32_t i = 0; i < count; ++i)
        if (!allBytes(b.data(), 8 + 20 * size_t(i) + 8, 8 + 20 * size_t(i) + 20, 0)) return problem("entry padding not zero");
    return read();
}

// 10: Bink 1 "BIKi" header (LE): the size field is the file size - 8; the
// rest is Bink's bit-stream, kept raw.
Outcome Test::bik(const Bytes& b) {
    if (b.size() < 44 || std::memcmp(b.data(), "BIKi", 4) != 0) return problem("not a BIKi file");
    if (le32(b.data() + 4) + 8ull != b.size()) return problem("size field is not the file size - 8");
    if (le32(b.data() + 8) != le32(b.data() + 16)) return problem("the two frame counts differ");
    return read();
}

// 11: PNG: the signature, then chunks (u32 length, type, data, CRC) up to
// IEND, the file's last chunk.
Outcome Test::png(const Bytes& b) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (b.size() < 8 || std::memcmp(b.data(), sig, 8) != 0) return problem("no PNG signature");
    for (size_t o = 8; o < b.size();) {
        if (o + 12 > b.size()) return problem("chunk header past the end");
        const size_t len = be32(b.data() + o);
        if (o + 12 + len > b.size()) return problem("chunk past the end");
        const bool iend = std::memcmp(b.data() + o + 4, "IEND", 4) == 0;
        o += 12 + len;
        if (iend) return o == b.size() ? read() : problem("bytes after IEND");
    }
    return problem("no IEND");
}

// 8.4: 2,048 bytes, 256 x 4 u16 LE (0, 0, 0, i).
Outcome Test::standardKey(const Bytes& b) {
    if (b.size() != 2048) return problem("not 2,048 bytes");
    for (size_t i = 0; i < 256; ++i)
        if (le16(&b[8 * i]) || le16(&b[8 * i + 2]) || le16(&b[8 * i + 4]) || le16(&b[8 * i + 6]) != i) return problem("entry " + std::to_string(i));
    return read();
}

// 8.3, after the translation size table (its offset + 2 x bone count):
// without flag 0x80000 word 0x18 is -1 and zero bytes run to the next
// multiple of 4, the end; with it, zero bytes to the next multiple of 4,
// where word 0x18 points: u32 bone count, (count + 31) / 32 words, bit i
// = bone i has a key (every clip without flag 0x10000000), unused high bits
// 1; the file ends after the last word.
Outcome Test::ska(const uint8_t* p, size_t n) {
    const uint32_t flags = be32(p + 0x24), w18 = be32(p + 0x18);
    const size_t nb = be16(p + 0x2C), tail = size_t(be32(p + 0x64)) + 2 * nb, m = align(tail, 4);
    if (m > n || !allBytes(p, tail, m, 0)) return problem("padding after the size tables");
    if (!(flags & 0x80000)) {
        if (w18 != 0xFFFFFFFFu) return problem("word 0x18 is not -1 without flag 0x80000");
        return n == m ? read() : problem("the file does not end at the next multiple of 4 after the size tables");
    }
    if (w18 != m) return problem("word 0x18 does not point at the mask");
    const size_t words = (nb + 31) / 32;
    if (m + 4 + 4 * words != n) return problem("the file does not end after the mask");
    if (be32(p + m) != nb) return problem("mask count is not the bone count");
    anim::Clip c;
    try {
        c = anim::parseClip(p, n);
    } catch (const std::exception& ex) {
        return problem(ex.what());
    }
    for (size_t i = nb; i < words * 32; ++i)
        if (!((be32(p + m + 4 + 4 * (i / 32)) >> (i % 32)) & 1u)) return problem("unused mask bits not 1");
    if (!(flags & 0x10000000))
        for (size_t i = 0; i < nb; ++i) {
            const bool bit = (be32(p + m + 4 + 4 * (i / 32)) >> (i % 32)) & 1u;
            if (bit != (!c.bones[i].rot.empty() || !c.bones[i].pos.empty())) return problem("mask bit " + std::to_string(i) + " is not the bone's has-keys");
        }
    return read();
}

// 8.7 padding: sections back to back from the end of the records, each
// data part ending on 16; each fix-up table its entries, then 0xFF to the
// next 16 from the section start (__data__'s global table one extra 12-byte
// 0xFF entry first); a source of 0xFFFFFFFF ends a table; the file ends at
// the last section's last table. The record's fields are read as our
// reader reads them (the spec names the record, not its fields).
Outcome Test::havok(const uint8_t* p, size_t n) {
    if (n < 0x40) return problem("short");
    const uint32_t nsec = be32(p + 20);
    size_t pos = 0x40 + 0x30 * size_t(nsec);
    for (uint32_t k = 0; k < nsec; ++k) {
        const uint8_t* r = p + 0x40 + 0x30 * size_t(k);
        const size_t start = be32(r + 20);
        uint32_t off[6];
        for (int j = 0; j < 6; ++j) off[j] = be32(r + 24 + 4 * j);
        if (start != pos) return problem("section " + std::to_string(k) + " does not start where the previous one ends");
        if (start % 16 || off[0] % 16) return problem("section data does not end on 16");
        for (int kind = 0; kind < 3; ++kind) {
            const size_t lo = start + off[kind], hi = start + off[kind + 1], width = kind == 0 ? 8 : 12;
            size_t e = lo;
            while (e + width <= hi && be32(p + e) != 0xFFFFFFFFu) e += width;
            const size_t extra = (k == 1 && kind == 1) ? 12 : 0;
            if (hi != start + align(e + extra - start, 16) || !allBytes(p, e, hi, 0xFF))
                return problem("fix-up table " + std::to_string(kind) + " of section " + std::to_string(k) + " is not its entries + 0xFF to 16");
        }
        if (off[3] != off[5] || off[4] != off[5]) return problem("bytes after the virtual fix-ups");
        pos = start + off[5];
    }
    return pos == n ? read() : problem("the file does not end at the last section's last table");
}

// 8.8 .dbg: CRLF text: [LineNumbers], "<name> <n> " + n x "(<offset>,<line>) "
// (offsets increasing), an empty line, [Checksums], "0x<8 lower hex> <text>"
// lines, then two empty lines.
Outcome Test::dbg(const uint8_t* p, size_t n) {
    std::vector<std::string> lines;
    for (size_t o = 0; o < n;) {
        size_t e = o;
        while (e + 1 < n && !(p[e] == '\r' && p[e + 1] == '\n')) ++e;
        if (e + 1 >= n) return problem("a line does not end in CR LF");
        lines.emplace_back(reinterpret_cast<const char*>(p + o), e - o);
        o = e + 2;
    }
    size_t i = 0;
    if (lines.empty() || lines[i++] != "[LineNumbers]") return problem("no [LineNumbers]");
    for (; i < lines.size() && !lines[i].empty(); ++i) {
        const std::string& l = lines[i];
        const size_t sp = l.find(' ');
        if (sp == std::string::npos || sp == 0) return problem("line number line " + std::to_string(i));
        char* q = nullptr;
        const long cnt = std::strtol(l.c_str() + sp + 1, &q, 10);
        if (q == l.c_str() + sp + 1 || *q != ' ') return problem("line number count " + std::to_string(i));
        ++q;
        long prev = -1;
        for (long k = 0; k < cnt; ++k) {
            long a = 0, b = 0;
            int used = 0;
            if (std::sscanf(q, "(%ld,%ld) %n", &a, &b, &used) != 2 || used == 0 || q[used - 1] != ' ' || a <= prev)
                return problem("pair " + std::to_string(k) + " of line " + std::to_string(i));
            prev = a, q += used;
        }
        if (*q) return problem("text after the pairs of line " + std::to_string(i));
    }
    if (i >= lines.size() || !lines[i].empty()) return problem("no empty line after the line numbers");
    ++i;
    if (i >= lines.size() || lines[i++] != "[Checksums]") return problem("no [Checksums]");
    for (; i < lines.size() && !lines[i].empty(); ++i) {
        const std::string& l = lines[i];
        if (l.size() < 11 || l.compare(0, 2, "0x") != 0 || l[10] != ' ') return problem("checksum line " + std::to_string(i));
        for (size_t k = 2; k < 10; ++k)
            if (!std::isdigit(static_cast<unsigned char>(l[k])) && !(l[k] >= 'a' && l[k] <= 'f')) return problem("checksum digits " + std::to_string(i));
    }
    // "then two empty lines (the file ends with CRLF CRLF)": on the disc the
    // last checksum line's CR LF and one empty line's, the file's last 4 bytes.
    if (lines.size() - i != 1 || !lines[i].empty()) return problem("the file does not end with CR LF CR LF after the checksums");
    return read();
}

// 8.9: MATL 2, count, 0, a base word, 0, offsets[count] (0x28 x (i + 1) for
// all but one); template records (0x28) right after, offsets from R (the
// end of the offsets table); pass records (440 bytes) right after the
// templates, the templates' blocks in order; state records (0xA8) right after
// the passes, in pass order; technique slots naming shader starts; parameter
// lists; the string table (names back to back, then 0xCD to the first
// shader); shaders back to back; 8 bytes 0xCD end. Keeps each template's
// first pass input descriptor (pass bytes 0x1C-0x3B) for the scenes (8.5).
Outcome Test::matlib(const Bytes& b) {
    const uint8_t* p = b.data();
    const size_t n = b.size();
    try {
        matlib::Library lib;
        lib.parse(p, n);
    } catch (const std::exception& ex) {
        return problem(ex.what());
    }
    if (n < 0x18 || std::memcmp(p, "MATL", 4) != 0 || be32(p + 4) != 2 || be32(p + 12) || be32(p + 20)) return problem("header");
    const size_t count = be32(p + 8), R = 0x18 + 4 * count, recEnd = R + 0x28 * count;
    if (recEnd > n || n < 8) return problem("template records past the end");
    if (!allBytes(p, n - 8, n, 0xCD)) return problem("the file does not end with 8 bytes 0xCD");
    size_t offsetsMatching = 0;
    for (size_t i = 0; i < count; ++i) offsetsMatching += be32(p + 0x18 + 4 * i) == 0x28 * (i + 1);
    if (count && offsetsMatching + 1 != count) return problem("offsets table: " + std::to_string(offsetsMatching) + " of " + std::to_string(count) + " hold 0x28 x (i + 1)");
    // Shaders: the first chain of shaders that ends 8 bytes before the end.
    std::map<size_t, std::pair<uint32_t, size_t>> shaders;  // start -> (magic, length)
    auto chain = [&](size_t o) -> bool {
        std::map<size_t, std::pair<uint32_t, size_t>> m;
        while (o < n - 8) {
            if (o + 0x10 > n) return false;
            const uint32_t magic = be32(p + o);
            if ((magic != 0x102A1101u && magic != 0x102A1100u) || be32(p + o + 0x0C) != 0x24) return false;
            const size_t len = size_t(be32(p + o + 4)) + be32(p + o + 8);
            if (!len) return false;
            m[o] = {magic, len};
            o += len;
        }
        if (o != n - 8) return false;
        shaders = std::move(m);
        return true;
    };
    size_t first = 0;
    for (size_t o = recEnd; o + 4 <= n - 8 && !first; o += 4) {
        const uint32_t w = be32(p + o);
        if ((w == 0x102A1101u || w == 0x102A1100u) && chain(o)) first = o;
    }
    if (!first) return problem("no chain of shaders ends 8 bytes before the end");
    shaders_ = shaders.size();
    // Names: offsets from R, NUL-terminated inside the string table.
    std::map<size_t, size_t> strings;  // start -> end (after the NUL)
    std::string err;
    auto name = [&](uint32_t off, std::string& out) -> bool {
        const size_t o = R + off;
        if (o >= first) return false;
        const void* z = std::memchr(p + o, 0, first - o);
        if (!z) return false;
        const size_t e = size_t(static_cast<const uint8_t*>(z) - p);
        out.assign(reinterpret_cast<const char*>(p + o), e - o);
        strings[o] = e + 1;
        return true;
    };
    auto keyed = [&](size_t at, const char* what) -> bool {  // name offset, then its QB key
        std::string s;
        if (!name(be32(p + at), s) || qbkey::key(s) != be32(p + at + 4)) {
            err = std::string(what) + " at " + std::to_string(at) + ": name / key";
            return false;
        }
        return true;
    };
    auto isShader = [&](uint32_t off, size_t len, uint32_t magic) {
        auto it = shaders.find(first + off);
        return it != shaders.end() && it->second.first == magic && it->second.second == len;
    };
    passInputs_.clear();
    size_t passAt = recEnd, passes = 0;
    std::vector<size_t> passList;
    std::vector<std::pair<size_t, size_t>> paramLists;  // (start, count)
    for (size_t i = 0; i < count; ++i) {
        const uint8_t* t = p + R + 0x28 * i;
        if (be32(t) || be32(t + 0x14)) return problem("template " + std::to_string(i) + ": words 0x00 / 0x14");
        if (!keyed(R + 0x28 * i + 4, "template")) return problem(err);
        const uint32_t P = be32(t + 0x18), pc = be32(t + 0x20), po = be32(t + 0x24);
        if (P < 1 || R + be32(t + 0x1C) != passAt) return problem("template " + std::to_string(i) + ": pass records not back to back");
        if (pc > 3 || (pc == 0) != (po == 0xFFFFFFFFu)) return problem("template " + std::to_string(i) + ": parameter count / offset");
        if (pc) paramLists.push_back({R + po, pc});
        if (passAt + 0x1B8 * size_t(P) > n) return problem("pass records past the end");
        std::array<uint8_t, 32> in;
        std::memcpy(in.data(), p + passAt + 0x1C, 32);
        passInputs_[be32(t + 8)] = in;
        for (uint32_t k = 0; k < P; ++k, passAt += 0x1B8) passList.push_back(passAt);
        passes += P;
    }
    const size_t statesAt = passAt, statesEnd = statesAt + 0xA8 * passes;
    if (statesEnd > first) return problem("state records past the first shader");
    size_t techEnd = 0, techStart = SIZE_MAX;
    for (size_t k = 0; k < passList.size(); ++k) {
        const size_t a = passList[k];
        const uint8_t* q = p + a;
        const std::string at = "pass " + std::to_string(k);
        if (!keyed(a, "pass")) return problem(err);
        if (be32(q + 0x0C) != 1) return problem(at + ": word 0x0C");
        if (R + be32(q + 0x10) != statesAt + 0xA8 * k) return problem(at + ": state record not in pass order");
        const uint32_t w14 = be32(q + 0x14), w18 = be32(q + 0x18);
        if (!((w14 == 0 && w18 == 0xFFFFFFFFu) || (w14 == 1 && w18 != 0xFFFFFFFFu))) return problem(at + ": words 0x14 / 0x18");
        const size_t c = q[0x4C];
        if (c > 16 || q[0x4D] != 0xCD || q[0x4E] != 0xCD || q[0x4F] != 0xCD) return problem(at + ": input count / 0xCD");
        for (size_t i = 0; i < 16; ++i) {
            const uint8_t u = q[0x1C + i];
            if (i < c ? !(u <= 3 || (u >= 5 && u <= 7) || u == 10) : (u || q[0x2C + i] || q[0x3C + i])) return problem(at + ": input " + std::to_string(i));
        }
        for (int s = 0; s < 5; ++s) {
            const uint8_t* t = q + 0x50 + 0x48 * s;
            const std::string ts = at + " slot " + std::to_string(s);
            if (!isShader(be32(t + 8), be32(t), 0x102A1101u)) return problem(ts + ": vertex shader");
            const uint32_t pl = be32(t + 0x10), po = be32(t + 0x18);
            if (po == 0xFFFFFFFFu ? pl != 0 : (s == 1 || !isShader(po, pl, 0x102A1100u))) return problem(ts + ": pixel shader");
            for (int l = 0; l < 5; ++l) {
                const uint32_t lc = be32(t + 0x20 + 8 * l), lo = be32(t + 0x24 + 8 * l);
                if (lc && lo == 0xFFFFFFFFu) return problem(ts + ": list " + std::to_string(l) + " count without offset");
                if (lo != 0xFFFFFFFFu) {
                    if (R + lo + 12 * size_t(lc) > first) return problem(ts + ": list past the strings");
                    techStart = std::min(techStart, R + lo), techEnd = std::max(techEnd, R + lo + 12 * size_t(lc));
                }
            }
        }
    }
    for (size_t k = 0; k < passes; ++k) {
        std::string s;
        if (!name(be32(p + statesAt + 0xA8 * k), s) || (s != "P0" && s != "Pass0")) return problem("state record " + std::to_string(k) + ": name");
    }
    size_t paramStart = SIZE_MAX, paramEnd = 0;
    for (auto [a, c] : paramLists) {
        for (size_t k = 0; k < c; ++k) {
            if (!keyed(a + 0x14 * k, "parameter")) return problem(err);
            if (be32(p + a + 0x14 * k + 8) != 4) return problem("parameter type");
        }
        paramStart = std::min(paramStart, a), paramEnd = std::max(paramEnd, a + 0x14 * c);
    }
    // Order: passes, states, (UNKNOWN area), technique lists, parameter lists, strings, shaders.
    const size_t strStart = strings.begin()->first;
    if (techStart < statesEnd || (paramLists.size() && (paramStart < techEnd || paramEnd > strStart)) || (!paramLists.size() && techEnd > strStart))
        return problem("parts out of order");
    // The table holds more names than the parts above name (annotation names
    // such as UIMax, EntryVertexShader, read through the UNKNOWN parts): walk
    // it as printable names back to back; every name read above starts one.
    std::set<size_t> starts;
    size_t at = strStart;
    while (at < first && p[at] != 0xCD) {
        size_t e = at;
        while (e < first && p[e] >= 0x20 && p[e] < 0x7F) ++e;
        if (e == at || e >= first || p[e] != 0) return problem("string table: not a NUL-terminated name at " + std::to_string(at));
        starts.insert(at);
        at = e + 1;
    }
    for (auto [o, e] : strings)
        if (!starts.count(o)) return problem("string table: a name read at " + std::to_string(o) + " does not start a name");
    if (!allBytes(p, at, first, 0xCD)) return problem("bytes between the string table and the first shader are not 0xCD");
    return read();
}

// Bytes per vertex of the stored streams from the flags (8.5): {first
// stream, second stream (skinned only, else 0)}.
std::pair<size_t, size_t> vertexStrides(uint32_t fl) {
    size_t off = (((fl >> 12) & 3) + 1) * ((fl & 1) ? 16 : 12);
    if (fl & 8) off += (fl & 0x28) == 0x28 ? 4 : 12;
    off += 4 * (((fl >> 10) & 3) + ((fl >> 8) & 3));
    size_t first = 0;
    if (!(fl & 0x80)) {
        off += (fl & 2) ? 4 : 0;
        off += (fl & 4) ? 4 : 0;
    } else {
        first = off, off = 0;
    }
    off += (fl & 0x10) ? 4 : 0;
    off += (fl & 0x4000) ? 4 : 0;
    for (int i = 0; i < 8; ++i) {
        const uint32_t c = (fl >> (16 + 2 * i)) & 3;
        if (c) off += (fl & 0x40) ? (c == 3 ? 8 : 4) : 4 * c;
    }
    return (fl & 0x80) ? std::pair{first, off} : std::pair{off, size_t(0)};
}

// 8.5: the whole file, every field the spec fixes, every padding rule.
Outcome Test::scene(const uint8_t* p, size_t n, int kind) {
    const bool skin = kind == 2;
    // "in the disc's name lists": taken as the 1,267 .dbg files; a key not
    // known yet is checked again once every archive's .dbg is read (run()).
    sceneUnknown_.clear();
    auto known = [this](uint32_t k, std::string what) {
        if (!qbkey::names().find(k)) sceneUnknown_.push_back({k, std::move(what)});
        return true;
    };
    auto hex = [](uint32_t v) { char t[16]; std::snprintf(t, sizeof t, "0x%X", v); return std::string(t); };
    if (n < 0x30) return problem("shorter than the header");
    if (be32(p) != (skin ? uint32_t(n - 0x30) : 0)) return problem("word 0x00");
    for (int i = 0; i < 7; ++i)
        if (be32(p + 4 + 4 * i) != 0xFAAABACAu) return problem("0x04: 7 x 0xFAAABACA");
    if (p[0x20] != 4 || p[0x21] != 0x10 || be32(p + 0x28) != 0x10 || be32(p + 0x2C) != 0xFFFFFFFFu) return problem("material header");
    const size_t nmat = be16(p + 0x22), secEnd = 0x20 + size_t(be32(p + 0x24));
    if (secEnd + 16 > n) return problem("material section past the end");
    std::map<uint32_t, uint32_t> shaderOf;  // material key -> shader key
    size_t m = 0x30;
    for (size_t i = 0; i < nmat; ++i) {
        const std::string at = "material " + std::to_string(i);
        if (m + 0x100 > secEnd) return problem(at + ": past the section");
        const uint8_t* q = p + m;
        const uint32_t nA = be32(q + 0xA8), nB = be32(q + 0xB0), nT = be32(q + 0xB8), S = be32(q + 0xC4);
        if (!known(be32(q), "material name")) return problem(at + ": name key not in the name lists");
        if (!allBytes(q, 4, 0xA0, 0) || be32(q + 0xA4) || be32(q + 0xC0) || be32(q + 0xD0) || be32(q + 0xE0) || !allBytes(q, 0xF0, 0x100, 0))
            return problem(at + ": zero fields");
        if (be32(q + 0xAC) != 0x100 || be32(q + 0xB4) != 0x100 + 16 * nA || be32(q + 0xBC) != 0x100 + 16 * (nA + nB)) return problem(at + ": array offsets");
        const size_t texEnd = 0x100 + 16 * size_t(nA + nB) + 4 * size_t(nT);
        if (S != align(texEnd, 16) || be32(q + 0xE4) != S || m + S > secEnd) return problem(at + ": size S");
        const uint32_t c8 = be32(q + 0xC8), d8 = be32(q + 0xD8), dc = be32(q + 0xDC);
        const uint32_t d4bits = be32(q + 0xD4);
        float d4;
        std::memcpy(&d4, &d4bits, 4);
        if (!(c8 == 0 || c8 == 1 || c8 == 3 || c8 == 5) || !(d4 >= 0 && d4 == float(int(d4))) || d8 > 3 || d8 == 2 || dc > 1)
            return problem(at + ": 0xC8 " + hex(c8) + ", 0xD4 " + std::to_string(d4) + ", 0xD8 " + hex(d8) + ", 0xDC " + hex(dc));
        // The spec's measured ranges of two UNKNOWN words: counted, not a problem.
        if (be32(q + 0xCC) > 71) ++sceneSpec_["material 0xCC above 71 (spec: 0 to 71)"];
        if (d4 > 12) ++sceneSpec_["material 0xD4 above 12 (spec: whole numbers 0 to 12)"];
        for (size_t k = 0; k < nT; ++k)
            if (!known(be32(q + 0x100 + 16 * (nA + nB) + 4 * k), "texture")) return problem(at + ": texture key not in the name lists");
        if (!allBytes(q, texEnd, S, 0)) return problem(at + ": padding to S");
        const uint32_t shader = be32(q + 0xA0);
        if (shader && haveMatlib_ && !passInputs_.count(shader)) return problem(at + ": shader key is no MaterialLibrary template");
        shaderOf[be32(q)] = shader;
        m += S;
    }
    if (m != secEnd) return problem("materials end at " + std::to_string(m) + ", the section at " + std::to_string(secEnd));
    if (be32(p + m) != 0xBABEFACEu) return problem("0xBABEFACE");
    const size_t gapN = be32(p + m + 4);
    if (gapN < 4 || gapN % 4 || m + 8 + gapN > n || !allBytes(p, m + 8, m + 4 + gapN, 0) || be32(p + m + 4 + gapN) != 0xEA) return problem("between materials and scene");
    const size_t B = m + 8 + gapN;
    if (B % 16) return problem("scene base not a multiple of 16");
    if (B + 0x90 > n) return problem("scene header past the end");
    const uint8_t* h = p + B;
    const size_t sceneEnd = skin ? n - 16 : n;
    auto at = [&](size_t o) { return be32(h + o); };
    const size_t ns = at(0x6C), nm = at(0x4C);
    const size_t geo = 0x90 + 0x60 * ns, rec = geo + 0x60 * ns, mesh = align(rec + 0x14 * ns, 16), T = mesh + 0x80 * nm;
    if (at(0x0C) || at(0x1C) || at(0x30) != 0x000E0090u || at(0x34) || at(0x38) || at(0x40) || at(0x44) != 0xFFFFFFFFu || !allBytes(h, 0x54, 0x64, 0) ||
        at(0x64) != 0xFFFFFFFFu || at(0x68) || at(0x78) != 0xFFFFFFFFu || at(0x84) || at(0x88))
        return problem("scene header fixed fields");
    if (at(0x3C) + 0x20 != sceneEnd) return problem("scene header 0x3C " + hex(at(0x3C)) + ", scene end " + hex(uint32_t(sceneEnd)) + " (B " + hex(uint32_t(B)) + ")");
    if (at(0x70) != 0x90 || at(0x74) != geo || at(0x7C) != rec || at(0x80) != mesh || at(0x8C) != T || at(0x48) != T + 4 * nm || at(0x50) != T + 8 * nm)
        return problem("scene header offsets");
    const size_t tablesEnd = T + 12 * nm, firstBlock = align(tablesEnd, 32);
    if (B + firstBlock > sceneEnd) return problem("tables past the scene end");
    for (size_t k = 0; k < ns; ++k) {
        const uint8_t* q = h + 0x90 + 0x60 * k;
        const uint32_t idx = be32(q + 0x0C);
        if (be32(q) || !known(be32(q + 4), "sector name") || (idx != k && idx != 0xFFFFFFFFu) || be32(q + 0x10) != 0xFFFFFFFFu || !allBytes(q, 0x14, 0x40, 0) || !allBytes(q, 0x50, 0x60, 0))
            return problem("sector " + std::to_string(k));
    }
    size_t nextMesh = 0;
    for (size_t k = 0; k < ns; ++k) {
        const uint8_t* q = h + geo + 0x60 * k;
        if (be32(q) != 0x60 * ns || be32(q + 4) || be32(q + 8) || be32(q + 0x0C) != 0x100 || be32(q + 0x1C) || be32(q + 0x2C) || !allBytes(q, 0x30, 0x48, 0) ||
            !allBytes(q, 0x50, 0x5C, 0) || be32(q + 0x48) != nextMesh)
            return problem("geometry " + std::to_string(k));
        nextMesh += be32(q + 0x4C);
    }
    if (nextMesh != nm) return problem("geometries cover " + std::to_string(nextMesh) + " of " + std::to_string(nm) + " meshes");
    if (!allBytes(h, rec, mesh, 0)) return problem("per-sector records not zero");
    std::vector<bool> seen(nm, false);
    for (size_t j = 0; j < nm; ++j) {
        const uint32_t o = be32(h + T + 4 * nm + 4 * j);
        if (be32(h + T + 4 * j) != 0xEAEAEAEAu || be32(h + T + 8 * nm + 4 * j) != 0xFFFFFFFFu || o >= nm || seen[o]) return problem("mesh tables");
        seen[o] = true;
    }
    if (!allBytes(h, tablesEnd, firstBlock, 0xAA)) return problem("0xAA padding after the mesh tables");
    size_t pos = firstBlock;  // from B
    for (size_t j = 0; j < nm; ++j) {
        const uint8_t* q = h + mesh + 0x80 * j;
        const std::string mat = "mesh " + std::to_string(j);
        const uint32_t w10 = be32(q + 0x10), fl = be32(q + 0x1C), w58 = be32(q + 0x58), w68 = be32(q + 0x68);
        const size_t ic = be16(q + 0x24), vc = be16(q + 0x26);
        if (!(w10 == 0x20042 || w10 == 0x20002 || w10 == 0x42 || w10 == 2) || be32(q + 0x20) != 0xFF000000u || be32(q + 0x28) != 6 || !allBytes(q, 0x2C, 0x40, 0) ||
            be32(q + 0x44) != 0xFFFFFFFFu || be32(q + 0x48) != 0xFFFFFFFFu || be32(q + 0x50) || be32(q + 0x54) || w58 < 0x10C00 || w58 > 0x13000 || w58 % 0x400 ||
            be32(q + 0x64) || !allBytes(q, 0x6C, 0x78, 0) || be32(q + 0x7C) || be32(q + 0x78) != (skin ? 0x05000000u : 0) ||
            (skin ? (w68 & 0xFFFF) != 0 : w68 != 0) || (!skin && be32(q + 0x60) != 0xFFFFFFFFu))
            return problem(mat + ": fixed fields");
        if (bool(fl & 0x80) != skin) return problem(mat + ": skinned flag 0x80 in a " + (skin ? "" : "non-") + "skin file");
        auto sh = shaderOf.find(be32(q + 0x14));
        if (sh == shaderOf.end()) return problem(mat + ": material key is not a material of the file");
        const auto [s1, s2] = vertexStrides(fl);
        const size_t stride = skin ? s2 : s1;
        if (skin && s1 != 24) return problem(mat + ": first stream " + std::to_string(s1) + " bytes, not 24");
        const size_t vbytes = be32(q + 0x4C);
        if (vbytes != stride * vc) return problem(mat + ": vertex bytes " + std::to_string(vbytes) + ", flags " + hex(fl) + " give " + std::to_string(stride) + " x " + std::to_string(vc));
        // the vertex block
        const size_t v = be32(q + 0x40);
        if (v != (j ? align(pos, 16) : pos)) return problem(mat + ": vertex block at " + std::to_string(v) + ", spec places it at " + std::to_string(j ? align(pos, 16) : pos));
        if (!allBytes(h, pos, v, 0)) return problem(mat + ": padding before the vertex block not zero");
        if (B + v + 0x20 + vbytes + 0x20 > sceneEnd) return problem(mat + ": blocks past the scene end");
        const uint8_t* vd = h + v;
        if (haveMatlib_) {
            auto in = passInputs_.find(sh->second);
            if (in == passInputs_.end()) return problem(mat + ": material has no MaterialLibrary template");
            if (std::memcmp(vd, in->second.data(), 32) != 0) return problem(mat + ": vertex descriptor differs from its template's first pass bytes 0x1C-0x3B");
        }
        const size_t x = v + 0x20 + vbytes;
        if (be32(q + 0x5C) != x) return problem(mat + ": index block offset");
        const uint8_t* xd = h + x;
        for (int i = 0; i < 16; ++i)
            if (xd[i] != vd[31 - i]) return problem(mat + ": index descriptor first 16 bytes");
        size_t end = x + 0x20 + 2 * ic;
        if (B + end > sceneEnd) return problem(mat + ": indices past the scene end");
        for (size_t i = 0; i < ic; ++i) {
            const uint16_t k = be16(h + x + 0x20 + 2 * i);
            if (k != 0x7FFF && k >= vc) return problem(mat + ": index " + std::to_string(k) + " of " + std::to_string(vc) + " vertices");
        }
        if (!skin) {
            for (int i = 0; i < 16; ++i)
                if (xd[16 + i] != vd[15 - i]) return problem(mat + ": index descriptor last 16 bytes");
        } else {
            const size_t R2 = 2 * size_t(w68 >> 16);
            if (B + end + R2 > sceneEnd || !allBytes(h, end, end + R2, 0)) return problem(mat + ": 2 x R zero bytes before the skin block");
            const size_t sk = align(end + R2, 0x1000);
            if (!allBytes(h, end + R2, std::min(sk, sceneEnd - B), 0xEE)) return problem(mat + ": 0xEE padding before the skin block");
            if (be32(q + 0x60) != sk) return problem(mat + ": skin block at " + hex(be32(q + 0x60)) + ", spec places it at " + hex(uint32_t(sk)));
            if (B + sk + 0x20 > sceneEnd) return problem(mat + ": skin block past the scene end");
            const uint8_t* s = h + sk;
            for (int i = 0; i < 4; ++i)
                if (be32(s + 4 * i) != 0xCAFEBAB4u) return problem(mat + ": skin block magic");
            uint32_t c[4];
            for (int i = 0; i < 4; ++i) c[i] = be32(s + 16 + 4 * i);
            for (int i = 0; i < 4; ++i)
                if (be32(xd + 16 + 4 * i) != c[3 - i]) return problem(mat + ": index descriptor last 16 bytes (group counts c3 first)");
            if (c[0]) return problem(mat + ": c0 not 0");
            size_t g = sk + 0x20, verts = 0;
            for (int bones = 1; bones <= 3; ++bones)
                for (uint32_t k = 0; k < c[bones]; ++k) {
                    if (B + g + 16 > sceneEnd) return problem(mat + ": skin group past the scene end");
                    const size_t gv = be32(h + g);
                    for (int bi = bones; bi < 4; ++bi)
                        if (h[g + 4 + bi]) return problem(mat + ": unused bone index not 0");
                    if (be32(h + g + 8) != 0xFACEF000u || be32(h + g + 12) != 0xFACEF001u) return problem(mat + ": skin group markers");
                    g += 16;
                    if (B + g + 32 * gv > sceneEnd) return problem(mat + ": skin vertices past the scene end");
                    for (size_t i = 0; i < gv; ++i)
                        if (be32(h + g + 32 * i + 28) != 0xBAADF00Du) return problem(mat + ": skin vertex +28 not 0xBAADF00D");
                    g += 32 * gv, verts += gv;
                }
            if (verts != vc) return problem(mat + ": skin groups cover " + std::to_string(verts) + " of " + std::to_string(vc) + " vertices");
            end = g;
        }
        pos = end;
    }
    const size_t last = nm ? align(pos, 16) : firstBlock;
    if (B + last != sceneEnd) return problem("scene ends at " + hex(uint32_t(B + last)) + ", the file's scene end is " + hex(uint32_t(sceneEnd)));
    if (!allBytes(h, pos, last, 0)) return problem("padding after the last block not zero");
    if (skin) {
        static const uint8_t trailer[16] = {1, 0x10, 0, 0xFE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10};
        if (std::memcmp(p + n - 16, trailer, 16) != 0) return problem(".skin trailer");
    }
    return read();
}

// 4, placement and padding: the table, zero bytes to the next 4,096 (with a
// pab the pak ends there and the data start at the pab's byte 0), the data
// in table order each at the first offset at or after the previous end
// that fits its type (4,096 for .img .tex .fnt .scn .skin .mdl, 128 for
// .ska, 32 for the others, .wav at 1,988 mod 2,048, a .last after a .wav
// at the first multiple of 32 at or after (end of the .wav + k), k 9 to 12,
// every k giving the same offset), zero bytes between; the .last data AB
// AB AB AB, zero bytes to the next 16, 0xAB bytes to the next 4,096: the
// buffer's end.
Outcome Test::pakLayout(const Pak& p, size_t headerSize, bool hasPab) {
    const Bytes& b = p.buffer();
    const PakEntry& last = p.last();
    if (last.type != qbkey::key(".last")) return problem("table not ended by .last");
    if (last.size != 4 || last.flags) return problem(".last: size / flags");
    const size_t tableEnd = last.pos + 32;
    if (tableEnd > headerSize) return problem("table past the pak");
    const size_t page = align(tableEnd, 4096);
    if (hasPab && headerSize != page) return problem("the pak is not its table padded to 4,096");
    if (!allBytes(b.data(), tableEnd, std::min(page, b.size()), 0)) return problem("bytes after the table are not zero");
    const size_t first = hasPab ? headerSize : page;
    auto alignOf = [](uint32_t t) -> size_t {
        for (const char* k : {".img", ".tex", ".fnt", ".scn", ".skin", ".mdl"})
            if (t == qbkey::key(k)) return 4096;
        return t == qbkey::key(".ska") ? 128 : 32;
    };
    size_t prevEnd = 0;
    bool any = false, prevWav = false;
    auto place = [&](uint32_t type) -> size_t {
        if (!any) return first;
        if (type == qbkey::key(".wav")) return prevEnd + (1988 + 2048 - prevEnd % 2048) % 2048;
        if (type == qbkey::key(".last") && prevWav) return align(prevEnd + 12, 32);
        return align(prevEnd, alignOf(type));
    };
    size_t i = 0;
    for (const PakEntry& e : p.entries()) {
        const size_t want = place(e.type), a = e.dataOffset();
        if (a != want)
            return problem("entry " + std::to_string(i) + " (" + qbkey::name(e.type) + ") data at " + std::to_string(a) + ", spec places it at " + std::to_string(want));
        if (any && !allBytes(b.data(), prevEnd, a, 0)) return problem("padding before entry " + std::to_string(i) + " is not zero");
        prevEnd = a + e.size, any = true, prevWav = e.type == qbkey::key(".wav");
        ++i;
    }
    const size_t la = last.dataOffset(), want = place(last.type);
    if (la != want) return problem(".last data at " + std::to_string(la) + ", spec places it at " + std::to_string(want));
    if (prevWav)
        for (size_t k = 9; k <= 12; ++k)
            if (align(prevEnd + k, 32) != la) return problem(".last after a .wav: k = " + std::to_string(k) + " places it elsewhere");
    if (any && !allBytes(b.data(), prevEnd, la, 0)) return problem("padding before the .last data is not zero");
    if (la + 4 > b.size() || !allBytes(b.data(), la, la + 4, 0xAB)) return problem(".last data is not AB AB AB AB");
    const size_t z = align(la + 4, 16), end = align(z, 4096);
    if (b.size() != end) return problem("buffer ends at " + std::to_string(b.size()) + ", spec says " + std::to_string(end));
    if (!allBytes(b.data(), la + 4, z, 0) || !allBytes(b.data(), z, end, 0xAB)) return problem("tail after the .last data");
    return read();
}

void Test::pak(const std::string& path) {
    const std::string pabPath = path.substr(0, path.size() - std::strlen(".pak.xen")) + ".pab.xen";
    const bool hasPab = disc_.exists(pabPath);
    const uint64_t pakBytes = *disc_.size(path), pabBytes = hasPab ? *disc_.size(pabPath) : 0;
    Outcome o;
    Bytes header = readFile(path, ".pak.xen", o);
    Outcome po;
    Bytes pab;
    if (hasPab) pab = readFile(pabPath, ".pab.xen", po);
    if (o.kind == Outcome::Problem || po.kind == Outcome::Problem) {
        add(".pak.xen", path, pakBytes, o.kind == Outcome::Problem ? o : read());
        if (hasPab) add(".pab.xen", pabPath, pabBytes, po);
        return;
    }
    const size_t headerSize = header.size();
    header.insert(header.end(), pab.begin(), pab.end());
    std::optional<Pak> pk;
    try {
        pk = Pak::fromBytes(std::move(header), headerSize, path);
    } catch (const std::exception& ex) {
        o = problem(ex.what());
    }
    if (pk) {
        const Pak& p = *pk;
        o = pakLayout(p, headerSize, hasPab);
        for (const PakEntry& e : p.entries()) inner(p, e);
    }
    add(".pak.xen", path, pakBytes, o, "entry +12 (which entries carry 0), the meaning of flag 4 (+28)");
    if (hasPab) add(".pab.xen", pabPath, pabBytes, o.kind == Outcome::Problem ? read() : o);
}

void Test::inner(const Pak& pak, const PakEntry& e) {
    const std::string type = qbkey::name(e.type);
    const std::string path = pak.name() + ":" + qbkey::name(e.fullName);
    auto [p, n] = pak.data(e);
    // Our reader of the type (format_checks.cpp: the decoders the game uses).
    std::string what;
    const bool ok = checkPakFile(pak, e, stats_, what);
    if (!ok) return add(type, path, n, problem(what));
    if (e.type == qbkey::key(".qb") || e.type == qbkey::key(".nqb")) {
        add(type, path, n, read());  // qb::decode: no byte left unaccounted (5)
    } else if (e.type == qbkey::key(".img")) {
        add(type, path, n, img(p, n, false), "image header 0x17 (0), the fetch constant's fields (24 bytes)");
    } else if (e.type == qbkey::key(".tex")) {
        add(type, path, n, tex(p, n), "image header class, the fetch constants");
    } else if (e.type == qbkey::key(".fnt")) {
        add(type, path, n, fnt(p, n), "glyph records (7 f32 + 2 s32 each)");
    } else if (e.type == qbkey::key(".pfx")) {
        add(type, path, n, pfx(p, n));
    } else if (e.type == qbkey::key(".wav")) {
        add(type, path, n, wav(p, n), "fmt +6 u16, +12 u32, +28 u8");
    } else if (e.type == qbkey::key(".table")) {
        add(type, path, n, n == 4 ? read() : problem("not one u32"), "the u32 (0xE5F50254)");
    } else if (e.type == qbkey::key(".ske")) {
        // anim::parseSkeleton: the tables, the flags (u8 a bone), zero padding to 4 (8.4).
        add(type, path, n, read(), "+4 u32 (a hash), the per-bone flags");
    } else if (e.type == qbkey::key(".ska")) {
        add(type, path, n, ska(p, n), "0x2E u16, 0x30 / 0x40 4 x f32, 0x50 u16; the float-key times of the 7 multi-key clips");
    } else if (e.type == qbkey::key(".scn") || e.type == qbkey::key(".mdl") || e.type == qbkey::key(".skin")) {
        const int kind = e.type == qbkey::key(".skin") ? 2 : e.type == qbkey::key(".mdl") ? 1 : 0;
        const Outcome o = scene(p, n, kind);
        add(type, path, n, o,
            "material 0xC8-0xEC words, arrays A and B, sector flags, geometry 0x5C, mesh 0x10 / 0x18 / 0x58, the mesh order table, strip winding");
        if (o.kind == Outcome::Read && !sceneUnknown_.empty()) pending_.push_back({type, path, sceneUnknown_});
    } else if (e.type == qbkey::key(".hkc") || e.type == qbkey::key(".rag")) {
        add(type, path, n, havok(p, n), "the section record's fields (name, start, 6 offsets: from our reader, not the spec)");
    } else if (e.type == qbkey::key(".dbg")) {
        qbkey::names().addDebugText(std::string_view(reinterpret_cast<const char*>(p), n));  // the name lists (8.5)
        add(type, path, n, dbg(p, n));
    } else {
        add(type, path, n, gap("4: the type is not in the spec"));
    }
}

int Test::run() {
    std::vector<std::string> files = disc_.list();
    // The TOC first: every compressed file is checked against it.
    for (const std::string& f : files)
        if (lower(f) == "data/compressed/compress.toc.xen") {
            const Bytes b = disc_.readRaw(f);
            add("compress.toc.xen", f, b.size(), toc(b), "0x0C u32, entry +12 u32 (3)");
        }
    // Then MaterialLibrary: the scenes' vertex descriptors are checked against its passes (8.5).
    for (const std::string& f : files)
        if (endsWith(lower(f), "materiallibrary.bin.xen")) {
            Outcome o;
            Bytes b;
            try {
                b = readFile(f, "", o);
            } catch (const std::exception& ex) {
                o = problem(ex.what());
            }
            if (o.kind != Outcome::Problem) o = matlib(b), haveMatlib_ = o.kind == Outcome::Read;
            add("MaterialLibrary.bin.xen", f, disc_.size(f).value_or(0), o,
                "template words 0x0C / 0x10, pass words 0x08 / 0x3C-0x4B, technique slot words 0x04 / 0x0C / 0x14 / 0x1C, the lists' entries, state records after word 0, the area after the states, the shader microcode");
        }
    if (!haveMatlib_) std::printf("MaterialLibrary not read: scene vertex descriptors not checked\n");
    for (const std::string& f : files) {
        const std::string l = lower(f);
        const uint64_t size = disc_.size(f).value_or(0);
        if (l == "data/compressed/compress.toc.xen") continue;
        if (l == "default.xex") {
            add("default.xex", f, size, gap("2: the executable: only its header is in the spec, the code is out of its scope (not read in the clean room)"));
            continue;
        }
        if (l.rfind("$systemupdate/", 0) == 0) {
            add("$SYSTEMUPDATE", f, size, gap("1: console system update, not read by the game: out of scope"));
            continue;
        }
        if (endsWith(l, "materiallibrary.bin.xen")) continue;  // read first, above
        if (endsWith(l, ".pak.xen")) {
            pak(f);
            continue;
        }
        if (endsWith(l, ".pab.xen")) continue;  // with its pak
        if (endsWith(l, ".fsb.xen")) {
            const std::string datPath = f.substr(0, f.size() - std::strlen(".fsb.xen")) + ".dat.xen";
            if (!disc_.exists(datPath)) {  // 9.1 / 9.2: every bank has its index
                add(".fsb.xen", f, size, problem("no " + datPath + " beside it (9.2)"));
                continue;
            }
            add(".fsb.xen", f, size, fsb(f), "codec head words 1 and 2, the seek values' unit");
            continue;
        }
        Outcome o;
        Bytes b;
        try {
            b = readFile(f, "", o);
        } catch (const std::exception& ex) {
            o = problem(ex.what());
        }
        if (l == "data/compressed/compress.toc.lst.xen") add("compress.toc.lst.xen", f, size, o.kind == Outcome::Problem ? o : tocList(b));
        else if (o.kind == Outcome::Problem) add("(read)", f, size, o);
        else if (endsWith(l, ".img.xen")) add(".img.xen (loose)", f, size, img(b.data(), b.size(), true), "image header 0x17 (0), the fetch constant's fields");
        else if (endsWith(l, "standardkeyq.bin.xen") || endsWith(l, "standardkeyt.bin.xen")) {
            add("standardkey?.bin.xen", f, size, standardKey(b));
        } else if (endsWith(l, ".qb.xen")) {
            add(".qb.xen", f, size, qbFile(b.data(), b.size()));
        } else if (endsWith(l, ".dat.xen")) {
            add(".dat.xen", f, size, dat(b, f));
        } else if (endsWith(l, ".bik.xen")) {
            add(".bik.xen", f, size, bik(b), "the Bink 1 bit-stream after the header (Bink's), flag 0x100000, the audio track layout");
        } else if (endsWith(l, ".png")) {
            add(".png", f, size, png(b));
        } else {
            add("(other)", f, size, gap("no spec section for this file"));
        }
    }

    // Scene keys against the name lists of every .dbg on the disc: the spec
    // says every material, texture and sector key is in them; counted.
    for (const PendingNames& pn : pending_)
        for (const auto& [k, what] : pn.keys)
            if (!qbkey::names().find(k)) ++sceneSpec_[what + (k ? " key (non-zero) not in the .dbg name lists" : " key 0 (not in the name lists)")];

    // The table.
    std::printf("\n%-22s %7s %14s %7s %12s %9s\n", "type", "files", "bytes", "read", "not covered", "problems");
    Row total;
    for (const std::string& t : order_) {
        const Row& r = rows_[t];
        std::printf("%-22s %7zu %14llu %7zu %12zu %9zu\n", t.c_str(), r.files, (unsigned long long)r.bytes, r.read, r.notCovered, r.problems);
        total.files += r.files, total.bytes += r.bytes, total.read += r.read, total.notCovered += r.notCovered, total.problems += r.problems;
    }
    std::printf("%-22s %7zu %14llu %7zu %12zu %9zu\n", "total", total.files, (unsigned long long)total.bytes, total.read, total.notCovered,
                total.problems);
    std::printf("\nMaterialLibrary: %zu shaders back to back\n", shaders_);
    if (!sceneSpec_.empty()) {
        std::printf("\nscenes: spec statements the data contradict (8.5):\n");
        for (const auto& [what, k] : sceneSpec_) std::printf("  %6zu  %s\n", k, what.c_str());
    }
    std::printf("\ndeflate: %zu streams end on their file's last byte and inflate to the TOC's size\n", streams_);
    std::printf("\nUNKNOWN fields kept raw:\n");
    for (const std::string& t : order_)
        if (!rows_[t].unknownRaw.empty()) std::printf("  %-22s %s\n", t.c_str(), rows_[t].unknownRaw.c_str());
    std::printf("\nnot covered (spec gaps):\n");
    for (const std::string& t : order_)
        for (const auto& [why, n] : rows_[t].gaps) std::printf("  %-22s %6zu  %s\n", t.c_str(), n, why.c_str());
    printFormatStats(stats_);
    std::printf("\nformattest: %zu of %zu files read, %zu problems\n", total.read, total.files, total.problems);
    return total.problems ? 1 : 0;
}

}  // namespace

int runFormatTest(const std::string& discPath) {
    std::string error;
    auto disc = Disc::open(discPath, error);
    if (!disc) {
        std::fprintf(stderr, "formattest: %s\n", error.c_str());
        return 2;
    }
    disc->loadNames();
    std::printf("formattest: %s, %zu names\n", discPath.c_str(), qbkey::names().size());
    Test t(*disc);
    return t.run();
}
