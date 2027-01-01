// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "data/game_data.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <cstring>
#include <optional>
#include <stdexcept>

#include "data/crypt.h"

namespace fs = std::filesystem;
namespace plat = gd::core::platform;

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}

// Case-insensitive child lookup, since extracted copies may change the case.
std::optional<fs::path> findChild(const fs::path& dir, const std::string& name) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (lower(e.path().filename().string()) == lower(name)) return e.path();
    }
    return std::nullopt;
}

std::string partName(size_t i) { return "main_" + std::to_string(i) + ".ark"; }

// The header's file names, the first found: RB1 gen/main.hdr, RB2 gen/main_xbox.hdr.
const char* const kHeaderNames[] = {"main.hdr", "main_xbox.hdr"};

// Version 5 headers list each archive's path ("gen/main_xbox_0.ark"); version 3
// headers do not, so the part name is main_<n>.ark. Returns the bare file names.
std::vector<std::string> partNames(const Bytes& plainHdr) {
    ByteReader r(plainHdr);
    const uint32_t version = r.u32le();
    const uint32_t count = r.u32le();
    std::vector<std::string> names;
    if (version >= 5) {
        uint32_t n = r.u32le();
        r.skip(size_t(n) * 4);  // archive sizes
        n = r.u32le();
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t len = r.u32le();
            std::string p(reinterpret_cast<const char*>(r.ptr()), len);
            r.skip(len);
            size_t slash = p.find_last_of("/\\");
            names.push_back(slash == std::string::npos ? p : p.substr(slash + 1));
        }
        if (names.size() == count) return names;
        names.clear();
    }
    for (size_t i = 0; i < count; ++i) names.push_back(partName(i));
    return names;
}

// gd-engine-core's file (UTF-8 / wide paths, content URIs, the launcher's
// disc descriptors), shared by the archive parts and DiscFiles.
std::shared_ptr<plat::RandomAccessFile> openFile(const std::string& path) {
    return std::shared_ptr<plat::RandomAccessFile>(plat::RandomAccessFile::open(path));
}

void readExactly(plat::RandomAccessFile& f, uint64_t offset, void* dst, size_t n) {
    if (offset + n > f.size() || !f.read(offset, dst, n)) throw std::runtime_error("read beyond end of file");
}

}  // namespace

GameData::GameData(const std::string& path) {
    std::error_code ec;
    Bytes hdr;

    if (fs::is_directory(path, ec)) {
        auto gen = findChild(path, "gen");
        std::optional<fs::path> hdrPath;
        for (const char* h : kHeaderNames)
            if (!hdrPath && gen) hdrPath = findChild(*gen, h);
        if (!hdrPath) throw std::runtime_error("No gen/main.hdr or gen/main_xbox.hdr found in folder: " + path);
        auto f = openFile(hdrPath->string());
        if (!f) throw std::runtime_error("Cannot open " + hdrPath->string());
        Bytes raw(f->size());
        readExactly(*f, 0, raw.data(), raw.size());
        hdr = harmonixDecrypt(raw);
        for (const std::string& part : partNames(hdr)) {
            auto p = findChild(*gen, part);
            auto pf = p ? openFile(p->string()) : nullptr;
            if (!pf) throw std::runtime_error("Missing archive part gen/" + part);
            parts_.push_back({pf.get(), 0, pf->size()});
            files_.push_back(std::move(pf));
        }
        description_ = "folder " + path;
        folder_ = path;
    } else {
        auto image = openFile(path);
        if (!image) throw std::runtime_error("Cannot open " + path);
        auto disc = plat::openXdvdfs(image);  // gd-engine-core's XDVDFS (the 360's game partition)
        if (!disc) throw std::runtime_error("Not a folder or an Xbox 360 disc image: " + path);
        plat::DiscEntry hdrEntry;
        bool found = false;
        for (const char* h : kHeaderNames)
            if (!found) found = disc->find(std::string("gen/") + h, hdrEntry) && !hdrEntry.isDir;
        if (!found)
            throw std::runtime_error("Disc image has no gen/main.hdr (not Rock Band?): " + path);
        Bytes raw(hdrEntry.size);
        readExactly(*image, hdrEntry.offset, raw.data(), raw.size());
        hdr = harmonixDecrypt(raw);
        for (const std::string& part : partNames(hdr)) {
            plat::DiscEntry e;
            if (!disc->find("gen/" + part, e) || e.isDir) throw std::runtime_error("Disc image is missing gen/" + part);
            parts_.push_back({image.get(), e.offset, e.size});
        }
        image_ = image;
        disc_ = std::move(disc);
        files_.push_back(std::move(image));
        description_ = "disc image " + path;
    }
    loadHeader(hdr);
}

// The decrypted index [C] (tools/ark.py). Version 3 (RB1): u32 version, u32
// archive count, u32 n + n archive sizes, u32 string table size + the table
// (NUL-terminated names), u32 n + n offsets into the table, u32 entry count +
// entries of five u32: offset across the archive set, file name index,
// directory name index, size, inflated size (0 = stored). Version 5 (RB2) adds
// u32 n + n x (u32 length, chars) archive paths after the sizes, and its
// entries are 24 bytes: u64 offset, then the same four u32.
void GameData::loadHeader(const Bytes& hdr) {
    ByteReader r(hdr);
    const uint32_t version = r.u32le();
    if (version != 3 && version != 5)
        throw std::runtime_error("Unsupported ARK version " + std::to_string(version) + " (expected 3 or 5)");
    r.u32le();  // archive count, repeated below as the size list length
    uint32_t sizeCount = r.u32le();
    for (uint32_t i = 0; i < sizeCount; ++i) r.u32le();
    if (version >= 5) {
        uint32_t pathCount = r.u32le();
        for (uint32_t i = 0; i < pathCount; ++i) r.skip(r.u32le());
    }
    uint32_t tableSize = r.u32le();
    const char* table = reinterpret_cast<const char*>(r.ptr());
    r.skip(tableSize);
    std::vector<uint32_t> offsets(r.u32le());
    for (auto& o : offsets) o = r.u32le();
    auto name = [&](uint32_t idx) {
        if (idx >= offsets.size() || offsets[idx] >= tableSize) throw std::runtime_error("Corrupt ARK string index");
        const char* s = table + offsets[idx];
        return std::string(s, strnlen(s, tableSize - offsets[idx]));
    };
    uint32_t count = r.u32le();
    for (uint32_t i = 0; i < count; ++i) {
        uint64_t offset = version >= 5 ? r.u64le() : r.u32le();
        uint32_t nameIdx = r.u32le(), dirIdx = r.u32le(), size = r.u32le(), inflated = r.u32le();
        std::string dir = name(dirIdx);
        std::string full = dir.empty() || dir == "." ? name(nameIdx) : dir + "/" + name(nameIdx);
        entries_[lower(full)] = {offset, size, inflated};
    }
}

const GameData::Entry& GameData::entry(const std::string& arkPath) const {
    auto it = entries_.find(lower(arkPath));
    if (it == entries_.end()) throw std::runtime_error("File not in archive: " + arkPath);
    return it->second;
}

bool GameData::exists(const std::string& arkPath) const { return entries_.count(lower(arkPath)) != 0; }

uint64_t GameData::fileSize(const std::string& arkPath) const { return entry(arkPath).size; }

void GameData::readSpan(uint64_t offset, uint8_t* dst, size_t n) const {
    size_t done = 0;
    for (const Part& p : parts_) {
        if (done == n) break;
        if (offset >= p.size) {
            offset -= p.size;
            continue;
        }
        size_t k = static_cast<size_t>(std::min<uint64_t>(p.size - offset, n - done));
        readExactly(*p.file, p.base + offset, dst + done, k);
        done += k;
        offset = 0;
    }
    if (done != n) throw std::runtime_error("Archive entry runs past the end of the archives");
}

Bytes GameData::read(const std::string& arkPath) const {
    const Entry& e = entry(arkPath);
    // No entry of GH2's archive is compressed (every inflated size is 0 [C],
    // checked over all 7912 entries), so the decoder for them is left out
    // until a file needs it (Q: zlib or raw deflate).
    if (e.inflated != 0) throw std::runtime_error("Compressed archive entries are not supported yet: " + arkPath);
    Bytes out(e.size);
    readSpan(e.offset, out.data(), out.size());
    return out;
}

size_t GameData::readRange(const std::string& arkPath, uint64_t offset, uint8_t* dst, size_t n) const {
    const Entry& e = entry(arkPath);
    if (offset >= e.size) return 0;
    n = static_cast<size_t>(std::min<uint64_t>(n, e.size - offset));
    readSpan(e.offset + offset, dst, n);
    return n;
}

std::vector<std::string> GameData::paths() const {
    std::vector<std::string> out;
    out.reserve(entries_.size());
    for (const auto& [path, entry] : entries_) out.push_back(path);
    return out;
}

size_t DiscFile::read(uint64_t offset, void* dst, size_t n) {
    if (offset >= size_) return 0;
    n = static_cast<size_t>(std::min<uint64_t>(n, size_ - offset));
    if (n) readExactly(*file_, base_ + offset, dst, n);
    return n;
}

std::unique_ptr<DiscFile> GameData::openDiscFile(const std::string& discPath) const {
    // The Beatles: Rock Band keeps its videos inside the archive
    // (videos/intro_cinematic.bik ...) [C data: the archive index]: a path
    // the archive holds (stored, in one part) is read from there.
    if (auto it = entries_.find(lower(discPath)); it != entries_.end() && it->second.inflated == 0) {
        uint64_t off = it->second.offset;
        for (const Part& p : parts_) {
            if (off >= p.size) {
                off -= p.size;
                continue;
            }
            if (off + it->second.size > p.size) break;  // spans two parts: not done
            std::shared_ptr<plat::RandomAccessFile> f = image_ && image_.get() == p.file ? image_ : nullptr;
            for (const auto& sp : files_)
                if (!f && sp.get() == p.file) f = sp;
            if (f) return std::make_unique<DiscFile>(f, p.base + off, it->second.size);
            break;
        }
    }
    if (disc_) {
        plat::DiscEntry e;
        if (!disc_->find(discPath, e) || e.isDir) return nullptr;
        return std::make_unique<DiscFile>(image_, e.offset, e.size);
    }
    fs::path p = folder_;
    for (size_t at = 0; at <= discPath.size();) {
        size_t slash = discPath.find('/', at);
        if (slash == std::string::npos) slash = discPath.size();
        if (slash > at) {
            auto child = findChild(p, discPath.substr(at, slash - at));
            if (!child) return nullptr;
            p = *child;
        }
        at = slash + 1;
    }
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) return nullptr;
    auto f = openFile(p.string());
    if (!f) return nullptr;
    const uint64_t size = f->size();
    return std::make_unique<DiscFile>(std::move(f), 0, size);
}
