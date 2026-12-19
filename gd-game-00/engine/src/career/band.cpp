// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "career/band.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>

#include "app/registry.h"

namespace gd00 {

// ---- TOML ------------------------------------------------------------------------------

namespace {

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

void putUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6)), out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12)), out += char(0x80 | ((cp >> 6) & 0x3F)), out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | (cp >> 18)), out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F)), out += char(0x80 | (cp & 0x3F));
    }
}

// Reads a basic string starting at s[i] == '"'; i ends after the closing quote.
bool readBasic(const std::string& s, size_t& i, std::string& out) {
    ++i;
    while (i < s.size()) {
        char c = s[i++];
        if (c == '"') return true;
        if (c != '\\') {
            out += c;
            continue;
        }
        if (i >= s.size()) return false;
        char e = s[i++];
        switch (e) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u':
            case 'U': {
                size_t n = e == 'u' ? 4 : 8;
                if (i + n > s.size()) return false;
                uint32_t cp = 0;
                for (size_t k = 0; k < n; ++k) {
                    char h = s[i + k];
                    int v = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
                    if (v < 0) return false;
                    cp = cp * 16 + uint32_t(v);
                }
                i += n;
                putUtf8(out, cp);
                break;
            }
            default: return false;
        }
    }
    return false;
}

bool isBareKeyChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
}

}  // namespace

std::string tomlQuote(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\t': o += "\\t"; break;
            case '\r': o += "\\r"; break;
            default:
                if (c < 0x20 || c == 0x7f) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04X", unsigned(c));
                    o += buf;
                } else {
                    o += char(c);
                }
        }
    }
    return o + "\"";
}

std::string tomlValue(const TomlValue& v) {
    switch (v.kind) {
        case TomlValue::Kind::String: return tomlQuote(v.str);
        case TomlValue::Kind::Integer: return std::to_string(v.num);
        case TomlValue::Kind::Bool: return v.num ? "true" : "false";
        case TomlValue::Kind::Raw: return v.str;
    }
    return v.str;
}

bool parseToml(const std::string& text, std::map<std::string, TomlValue>& out, std::string* err) {
    std::istringstream in(text);
    std::string line, table;
    int no = 0;
    auto fail = [&](const char* what) {
        if (err) *err = "line " + std::to_string(no) + ": " + what;
        return false;
    };
    while (std::getline(in, line)) {
        ++no;
        std::string l = trim(line);
        if (l.empty() || l[0] == '#') continue;
        if (l[0] == '[') {
            size_t e = l.find(']');
            if (e == std::string::npos) return fail("an unclosed [table]");
            table = trim(l.substr(1, e - 1));
            continue;
        }
        size_t i = 0;
        std::string key;
        if (l[0] == '"') {
            if (!readBasic(l, i, key)) return fail("a bad quoted key");
        } else {
            while (i < l.size() && isBareKeyChar(l[i])) key += l[i++];
        }
        while (i < l.size() && (l[i] == ' ' || l[i] == '\t')) ++i;
        if (key.empty() || i >= l.size() || l[i] != '=') return fail("expected key = value");
        ++i;
        while (i < l.size() && (l[i] == ' ' || l[i] == '\t')) ++i;
        if (i >= l.size()) return fail("a key without a value");
        TomlValue v;
        if (l[i] == '"') {
            if (!readBasic(l, i, v.str)) return fail("a bad string");
        } else if (l[i] == '\'') {
            size_t e = l.find('\'', i + 1);
            if (e == std::string::npos) return fail("an unclosed literal string");
            v.str = l.substr(i + 1, e - i - 1);
            i = e + 1;
        } else {
            // a bare value up to a comment
            size_t e = l.find('#', i);
            std::string raw = trim(l.substr(i, e == std::string::npos ? std::string::npos : e - i));
            i = l.size();
            if (raw == "true" || raw == "false") {
                v.kind = TomlValue::Kind::Bool, v.num = raw == "true";
            } else {
                std::string digits;
                for (char c : raw)
                    if (c != '_') digits += c;
                char* end = nullptr;
                long long n = digits.empty() ? 0 : std::strtoll(digits.c_str(), &end, 10);
                if (!digits.empty() && end && *end == 0) v.kind = TomlValue::Kind::Integer, v.num = n;
                else v.kind = TomlValue::Kind::Raw, v.str = raw;
            }
        }
        // only a comment may follow
        std::string rest = trim(l.substr(std::min(i, l.size())));
        if (!rest.empty() && rest[0] != '#') return fail("text after the value");
        out[table.empty() ? key : table + "." + key] = v;
    }
    return true;
}

// ---- bands -------------------------------------------------------------------------------

std::string bandToToml(const CareerBand& b) {
    std::string s = "# The Jam! band (one file per band; more of the band's info will live here)\n";
    s += "format = 1\n";
    s += "name = " + tomlQuote(b.name) + "\n";
    s += "created = " + (b.created.empty() ? std::string("\"\"") : b.created) + "\n";
    s += "money = " + std::to_string(b.money) + "\n";
    // newer keys, kept as they were (top-level first, then by table)
    std::string lastTable;
    for (const auto& [k, v] : b.extra)
        if (k.find('.') == std::string::npos) s += k + " = " + tomlValue(v) + "\n";
    for (const auto& [k, v] : b.extra) {
        size_t dot = k.rfind('.');
        if (dot == std::string::npos) continue;
        std::string table = k.substr(0, dot);
        if (table != lastTable) s += "\n[" + table + "]\n", lastTable = table;
        s += k.substr(dot + 1) + " = " + tomlValue(v) + "\n";
    }
    return s;
}

bool bandFromToml(const std::string& text, CareerBand& b, std::string* err) {
    std::map<std::string, TomlValue> kv;
    if (!parseToml(text, kv, err)) return false;
    auto it = kv.find("name");
    if (it == kv.end() || it->second.kind != TomlValue::Kind::String || trim(it->second.str).empty()) {
        if (err) *err = "no band name";
        return false;
    }
    b.name = it->second.str;
    kv.erase(it);
    if ((it = kv.find("created")) != kv.end()) b.created = it->second.str, kv.erase(it);
    if ((it = kv.find("money")) != kv.end()) {
        b.money = it->second.kind == TomlValue::Kind::Integer ? it->second.num : 0;
        kv.erase(it);
    }
    kv.erase("format");
    b.extra = std::move(kv);
    return true;
}

std::string bandSlug(const std::string& name) {
    std::string s;
    for (unsigned char c : name) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) s += char(c);
        else if (c >= 'A' && c <= 'Z') s += char(c - 'A' + 'a');
        else if (!s.empty() && s.back() != '-') s += '-';
        if (s.size() >= 40) break;
    }
    while (!s.empty() && s.back() == '-') s.pop_back();
    return s.empty() ? "band" : s;
}

std::string bandDateLabel(const std::string& created) {
    int y = 0, m = 0, d = 0, hh = 0, mm = 0, ss = 0;
    if (std::sscanf(created.c_str(), "%4d-%2d-%2d", &y, &m, &d) != 3 || m < 1 || m > 12) return created;
    // a UTC time: the player's own day
    if (created.size() == 20 && created[19] == 'Z' &&
        std::sscanf(created.c_str() + 11, "%2d:%2d:%2d", &hh, &mm, &ss) == 3) {
        std::tm tm{};
        tm.tm_year = y - 1900, tm.tm_mon = m - 1, tm.tm_mday = d, tm.tm_hour = hh, tm.tm_min = mm, tm.tm_sec = ss;
#if defined(_WIN32)
        std::time_t t = _mkgmtime(&tm);
        std::tm lt{};
        localtime_s(&lt, &t);
#else
        std::time_t t = timegm(&tm);
        std::tm lt{};
        localtime_r(&t, &lt);
#endif
        y = lt.tm_year + 1900, m = lt.tm_mon + 1, d = lt.tm_mday;
    }
    static const char* months[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    char buf[32];
    std::snprintf(buf, sizeof buf, "%s %d, %d", months[m - 1], d, y);
    return buf;
}

std::string moneyLabel(int64_t money) {
    std::string digits = std::to_string(money < 0 ? -money : money), o;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) o += ',';
        o += digits[i];
    }
    return (money < 0 ? "-$" : "$") + o;
}

std::string nowIso8601() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

std::string bandsDir(const std::string& saveDir) {
    std::string d;
    if (const char* e = SDL_getenv("GD00_BANDS_DIR"); e && *e) d = e;
    else d = saveDir + "bands";
    if (!d.empty() && d.back() != '/' && d.back() != '\\') d += '/';
    return d;
}

namespace {
bool readFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}
bool exists(const std::string& path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path.c_str(), &info);
}
}  // namespace

std::vector<CareerBand> loadBands(const std::string& dir) {
    std::vector<CareerBand> bands;
    if (dir.empty()) return bands;
    int count = 0;
    char** names = SDL_GlobDirectory(dir.c_str(), "*.toml", 0, &count);
    if (!names) return bands;
    for (int i = 0; i < count; ++i) {
        std::string file = names[i];
        std::string text, err;
        CareerBand b;
        b.id = file.substr(0, file.size() - 5);
        if (!readFile(dir + file, text) || !bandFromToml(text, b, &err)) {
            SDL_Log("gd00: band file %s%s skipped: %s", dir.c_str(), file.c_str(), err.empty() ? "unreadable" : err.c_str());
            continue;
        }
        bands.push_back(std::move(b));
    }
    SDL_free(names);
    std::sort(bands.begin(), bands.end(), [](const CareerBand& a, const CareerBand& b) {
        return a.created != b.created ? a.created < b.created : a.id < b.id;
    });
    return bands;
}

bool saveBand(const std::string& dir, const CareerBand& b, std::string* err) {
    if (dir.empty() || b.id.empty()) {
        if (err) *err = "no bands folder";
        return false;
    }
    SDL_CreateDirectory(dir.c_str());
    const std::string path = dir + b.id + ".toml", tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) {
            if (err) *err = "can't write " + tmp;
            return false;
        }
        f << bandToToml(b);
        if (!f.good()) {
            if (err) *err = "can't write " + tmp;
            return false;
        }
    }
    if (!SDL_RenamePath(tmp.c_str(), path.c_str())) {
        if (err) *err = std::string("can't save ") + path + ": " + SDL_GetError();
        SDL_RemovePath(tmp.c_str());
        return false;
    }
    return true;
}

bool createBand(const std::string& dir, const std::string& name, CareerBand& out, std::string* err) {
    CareerBand b;
    b.name = trim(name);
    if (b.name.empty()) {
        if (err) *err = "no band name";
        return false;
    }
    const std::string slug = bandSlug(b.name);
    b.id = slug;
    for (int n = 2; exists(dir + b.id + ".toml"); ++n) b.id = slug + "-" + std::to_string(n);
    b.created = nowIso8601();
    b.money = 0;
    if (!saveBand(dir, b, err)) return false;
    out = b;
    return true;
}

CareerContext& career() {
    static CareerContext c;
    return c;
}

// ---- self-tests ----------------------------------------------------------------------------

namespace {
SelfTest tToml("bands: TOML strings, integers, tables and comments", [] {
    std::map<std::string, TomlValue> kv;
    const char* text =
        "# a comment\n"
        "name = \"Say \\\"hi\\\"\\n\\u00F6\"  # trailing\n"
        "money = -1_000\n"
        "on = true\n"
        "created = 2026-12-17T14:03:11Z\n"
        "lit = 'C:\\path'\n"
        "[gear]\n"
        "amps = 2\n";
    bool ok = parseToml(text, kv) && kv["name"].str == "Say \"hi\"\n\xC3\xB6" && kv["money"].num == -1000 &&
              kv["money"].kind == TomlValue::Kind::Integer && kv["on"].kind == TomlValue::Kind::Bool && kv["on"].num == 1 &&
              kv["created"].kind == TomlValue::Kind::Raw && kv["created"].str == "2026-12-17T14:03:11Z" &&
              kv["lit"].str == "C:\\path" && kv["gear.amps"].num == 2;
    std::map<std::string, TomlValue> bad;
    std::string err;
    ok = ok && !parseToml("name \"x\"\n", bad, &err) && err.find("line 1") == 0 && !parseToml("a = \"open\n", bad);
    // quoting round trip
    std::map<std::string, TomlValue> rt;
    std::string tricky = "a\"b\\c\td\x01";
    ok = ok && parseToml("k = " + tomlQuote(tricky) + "\n", rt) && rt["k"].str == tricky;
    return ok;
});
SelfTest tBandRoundTrip("bands: a band file round trip keeps unknown keys", [] {
    CareerBand b;
    b.id = "x", b.name = "Mot\xC3\xB6rhead \"Live\"", b.created = "2026-12-17T14:03:11Z", b.money = 1234567;
    b.extra["fans"] = {TomlValue::Kind::Integer, "", 42};
    b.extra["gear.amp"] = {TomlValue::Kind::String, "Marshall", 0};
    CareerBand c;
    bool ok = bandFromToml(bandToToml(b), c) && c.name == b.name && c.created == b.created && c.money == b.money &&
              c.extra.size() == 2 && c.extra["fans"].num == 42 && c.extra["gear.amp"].str == "Marshall";
    CareerBand none;
    ok = ok && !bandFromToml("money = 3\n", none) && !bandFromToml("name = \"  \"\n", none);
    return ok && bandSlug("The Rockers!") == "the-rockers" && bandSlug("  ??  ") == "band" &&
           bandSlug("AC/DC & Co.") == "ac-dc-co" && bandDateLabel("2026-12-17T14:03:11Z") == "DEC 17, 2026" &&
           moneyLabel(0) == "$0" && moneyLabel(1234567) == "$1,234,567" && moneyLabel(-500) == "-$500" &&
           nowIso8601().size() == 20;
});
SelfTest tBandFiles("bands: create, unique file names, load all", [] {
    char tmpl[64];
    std::snprintf(tmpl, sizeof tmpl, "gd00-bands-selftest-%u", unsigned(SDL_GetTicksNS() & 0xffffffu));
    std::string root;
    if (const char* t = SDL_getenv("TMPDIR"); t && *t) root = t;
    else root = "/tmp/";
    if (root.back() != '/' && root.back() != '\\') root += '/';
    const std::string dir = root + tmpl + "/";
    CareerBand a, b, c;
    std::string err;
    bool ok = createBand(dir, " The Jam ", a, &err) && createBand(dir, "the jam", b, &err) &&
              !createBand(dir, "   ", c, &err) && a.id == "the-jam" && b.id == "the-jam-2" && a.name == "The Jam" &&
              a.money == 0;
    std::vector<CareerBand> all = loadBands(dir);
    ok = ok && all.size() == 2 && all[0].name == "The Jam" && all[1].name == "the jam";
    for (const CareerBand& x : all) SDL_RemovePath((dir + x.id + ".toml").c_str());
    SDL_RemovePath(dir.c_str());
    return ok && loadBands(dir).empty();
});
}  // namespace

}  // namespace gd00
