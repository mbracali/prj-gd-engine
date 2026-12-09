// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "tests/formattest.h"

#include <SDL3/SDL_log.h>

#include <algorithm>
#include <cctype>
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
    size_t streams_ = 0;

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
            if (++printed_ <= 40) std::printf("PROBLEM %s %s: %s\n", type.c_str(), path.c_str(), o.why.c_str());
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
    const uint32_t dataSize = be32(p + 0x20);
    if (0x1000 + size_t(dataSize) == n) return read();
    if (0x1000 + size_t(dataSize) < n) return problem("bytes after the texel data size");
    return gap("8.1: texel data size (0x20) is larger than the file (cube / mipmapped images of global.pak); no end rule");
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
    if (!count) return gap("8.2: an empty dictionary (count 0): no rule for the bytes after its hash table");
    const uint32_t table = be32(p + 8);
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
        const uint32_t texAt = be32(p + 0x200A0);
        if ((texAt - 0x200A4) % 0x24) return gap("8.6: glyph count / the bytes between the glyphs and the texture");
        if (!allBytes(p, 0x20060, 0x200A0, 0)) return problem("0x20060-0x2009F not zero");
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
    for (uint32_t i = 0; i < count; ++i) o += le16(h.data() + o);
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

// 4: the table of 32-byte entries ended by .last (size 4, flags 0), then the
// data; offsets through the pak and its pab as one buffer; data 16-byte
// aligned (.wav 4); none outside the buffer, none overlapping.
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
        const PakEntry& last = p.last();
        if (last.type != qbkey::key(".last")) o = problem("table not ended by .last");
        else if (last.size != 4 || last.flags) o = problem(".last: size / flags");
        else if (last.pos + 32 > headerSize) o = problem("table past the pak");
        else {
            // Every byte: the table, the entries' data, the .last data; what
            // lies between them is padding the spec has no rule for.
            std::vector<std::pair<size_t, size_t>> spans{{0, last.pos + 32}, {last.dataOffset(), last.dataOffset() + 4}};
            for (const PakEntry& e : p.entries()) {
                const size_t a = e.dataOffset();
                if (a % (e.type == qbkey::key(".wav") ? 4 : 16)) o = problem("entry data not aligned");
                spans.push_back({a, a + e.size});
            }
            if (last.dataOffset() + 4 > p.bytes()) o = problem(".last data outside the buffer");
            std::sort(spans.begin(), spans.end());
            size_t at = 0, padding = 0;
            for (auto [a, b] : spans) {
                if (a < at) o = problem("data overlap");
                padding += a > at ? a - at : 0;
                at = std::max(at, b);
            }
            padding += p.bytes() - std::min(at, p.bytes());
            if (o.kind != Outcome::Problem && padding)
                o = gap("4: the bytes between the entries' data (zero) and after the .last data (0xAB / zero) have no padding rule");
        }
        for (const PakEntry& e : p.entries()) inner(p, e);
    }
    add(".pak.xen", path, pakBytes, o, "entry +12 asset name key which-is-0, +28 flag 4, the .last data (4 bytes)");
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
        add(type, path, n, tex(p, n), "the hash table (filled at load), image header class, the fetch constants");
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
        add(type, path, n, gap("8.3: the bytes after the translation size table (padding, and the bone mask the 0x18 word points to) are not in the spec"),
            "0x18 u32, 0x2E u16, 0x30 / 0x40 4 x f32, 0x50 u16");
    } else if (e.type == qbkey::key(".scn") || e.type == qbkey::key(".mdl") || e.type == qbkey::key(".skin")) {
        add(type, path, n, gap("8.5: materials, sectors, geometries, meshes, vertex descriptors and the padding rules are UNKNOWN (phase 2)"));
    } else if (e.type == qbkey::key(".hkc") || e.type == qbkey::key(".rag")) {
        add(type, path, n, gap("8.7: the padding after each fix-up table and after the last section (0xFF bytes) has no rule"));
    } else if (e.type == qbkey::key(".dbg")) {
        add(type, path, n, gap("8.8: .dbg layout UNKNOWN"));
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
            add(".fsb.xen", f, size, fsb(f), "sample header: mode, loop points, volume / pan / priority, distances; the codec data");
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
        else if (endsWith(l, "materiallibrary.bin.xen")) {
            try {
                matlib::Library lib;
                lib.parse(b.data(), b.size());
                add("MaterialLibrary.bin.xen", f, size,
                    gap("8.9: the template records past +12, the technique records, the string table and the shader microcode are UNKNOWN; no end rule"));
            } catch (const std::exception& ex) {
                add("MaterialLibrary.bin.xen", f, size, problem(ex.what()));
            }
        } else if (endsWith(l, "standardkeyq.bin.xen") || endsWith(l, "standardkeyt.bin.xen")) {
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
