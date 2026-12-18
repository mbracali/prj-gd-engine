// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "core/json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace gd00 {

namespace {

const Json& nullJson() {
    static const Json n;
    return n;
}

struct Parser {
    const std::string& s;
    size_t i = 0;
    std::string err;

    void ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
    }
    bool fail(const char* what) {
        if (err.empty()) err = std::string(what) + " at " + std::to_string(i);
        return false;
    }
    bool lit(const char* w) {
        size_t n = 0;
        while (w[n]) ++n;
        if (s.compare(i, n, w) != 0) return false;
        i += n;
        return true;
    }
    static void utf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += char(cp);
        else if (cp < 0x800) out += char(0xC0 | (cp >> 6)), out += char(0x80 | (cp & 0x3F));
        else if (cp < 0x10000) out += char(0xE0 | (cp >> 12)), out += char(0x80 | ((cp >> 6) & 0x3F)), out += char(0x80 | (cp & 0x3F));
        else
            out += char(0xF0 | (cp >> 18)), out += char(0x80 | ((cp >> 12) & 0x3F)), out += char(0x80 | ((cp >> 6) & 0x3F)),
                out += char(0x80 | (cp & 0x3F));
    }
    bool hex4(unsigned& v) {
        if (i + 4 > s.size()) return false;
        v = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= unsigned(c - '0');
            else if (c >= 'a' && c <= 'f') v |= unsigned(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= unsigned(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool str(std::string& out) {
        if (i >= s.size() || s[i] != '"') return fail("expected a string");
        ++i;
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c != '\\') {
                out += c;
                continue;
            }
            if (i >= s.size()) return fail("bad escape");
            c = s[i++];
            switch (c) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    unsigned cp;
                    if (!hex4(cp)) return fail("bad \\u escape");
                    if (cp >= 0xD800 && cp < 0xDC00 && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        i += 2;
                        unsigned lo;
                        if (!hex4(lo)) return fail("bad \\u escape");
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(out, cp);
                    break;
                }
                default: out += c; break;  // \" \\ \/
            }
        }
        if (i >= s.size()) return fail("unterminated string");
        ++i;
        return true;
    }
    bool value(Json& out, int depth) {
        if (depth > 64) return fail("too deep");
        ws();
        if (i >= s.size()) return fail("unexpected end");
        const char c = s[i];
        if (c == '{') {
            ++i;
            out = Json::object();
            ws();
            if (i < s.size() && s[i] == '}') return ++i, true;
            for (;;) {
                ws();
                std::string k;
                if (!str(k)) return false;
                ws();
                if (i >= s.size() || s[i] != ':') return fail("expected ':'");
                ++i;
                Json v;
                if (!value(v, depth + 1)) return false;
                out.set(k, std::move(v));
                ws();
                if (i < s.size() && s[i] == ',') {
                    ++i;
                    continue;
                }
                if (i < s.size() && s[i] == '}') return ++i, true;
                return fail("expected ',' or '}'");
            }
        }
        if (c == '[') {
            ++i;
            out = Json::array();
            ws();
            if (i < s.size() && s[i] == ']') return ++i, true;
            for (;;) {
                Json v;
                if (!value(v, depth + 1)) return false;
                out.push(std::move(v));
                ws();
                if (i < s.size() && s[i] == ',') {
                    ++i;
                    continue;
                }
                if (i < s.size() && s[i] == ']') return ++i, true;
                return fail("expected ',' or ']'");
            }
        }
        if (c == '"') {
            std::string v;
            if (!str(v)) return false;
            out = Json(std::move(v));
            return true;
        }
        if (lit("true")) return out = Json(true), true;
        if (lit("false")) return out = Json(false), true;
        if (lit("null")) return out = Json(), true;
        const char* b = s.c_str() + i;
        char* e = nullptr;
        const double d = std::strtod(b, &e);
        if (e == b) return fail("unexpected character");
        i += size_t(e - b);
        out = Json(d);
        return true;
    }
};

void quote(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\t') out += "\\t";
        else if (c == '\r') out += "\\r";
        else if (c < 0x20) {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", c);
            out += b;
        } else out += char(c);
    }
    out += '"';
}

}  // namespace

const Json& Json::operator[](size_t i) const { return type_ == Type::Array && i < items_.size() ? items_[i] : nullJson(); }

const Json& Json::get(const std::string& key) const {
    if (type_ == Type::Object)
        for (const auto& [k, v] : members_)
            if (k == key) return v;
    return nullJson();
}

bool Json::has(const std::string& key) const {
    if (type_ == Type::Object)
        for (const auto& kv : members_)
            if (kv.first == key) return true;
    return false;
}

void Json::set(const std::string& key, Json v) {
    for (auto& kv : members_)
        if (kv.first == key) {
            kv.second = std::move(v);
            return;
        }
    members_.emplace_back(key, std::move(v));
}

bool Json::parse(const std::string& text, Json& out, std::string* error) {
    Parser p{text, 0, {}};
    Json v;
    if (!p.value(v, 0)) {
        if (error) *error = p.err;
        return false;
    }
    p.ws();
    if (p.i != text.size()) {
        if (error) *error = "trailing characters at " + std::to_string(p.i);
        return false;
    }
    out = std::move(v);
    return true;
}

std::string Json::dump(int indent) const {
    std::string out;
    const std::string pad(size_t(indent + 2), ' '), end(size_t(indent), ' ');
    switch (type_) {
        case Type::Null: return "null";
        case Type::Bool: return b_ ? "true" : "false";
        case Type::Number: {
            char b[32];
            if (std::fabs(n_) < 1e15 && n_ == std::floor(n_)) std::snprintf(b, sizeof b, "%lld", (long long)n_);
            else std::snprintf(b, sizeof b, "%.9g", n_);
            return b;
        }
        case Type::String: quote(out, s_); return out;
        case Type::Array: {
            if (items_.empty()) return "[]";
            // Short arrays of scalars / small objects stay on one line.
            bool flat = items_.size() <= 4;
            for (const Json& v : items_) flat = flat && (v.type_ != Type::Array) && (v.type_ != Type::Object || v.members_.size() <= 3);
            out += '[';
            for (size_t k = 0; k < items_.size(); ++k) {
                if (k) out += flat ? ", " : ",";
                if (!flat) out += "\n" + pad;
                out += flat ? items_[k].dumpFlat() : items_[k].dump(indent + 2);
            }
            if (!flat) out += "\n" + end;
            out += ']';
            return out;
        }
        case Type::Object: {
            if (members_.empty()) return "{}";
            out += '{';
            for (size_t k = 0; k < members_.size(); ++k) {
                if (k) out += ',';
                out += "\n" + pad;
                quote(out, members_[k].first);
                out += ": " + members_[k].second.dump(indent + 2);
            }
            out += "\n" + end + '}';
            return out;
        }
    }
    return "null";
}

std::string Json::dumpFlat() const {
    if (type_ == Type::Array) {
        std::string out = "[";
        for (size_t k = 0; k < items_.size(); ++k) out += (k ? ", " : "") + items_[k].dumpFlat();
        return out + "]";
    }
    if (type_ == Type::Object) {
        std::string out = "{";
        for (size_t k = 0; k < members_.size(); ++k) {
            if (k) out += ", ";
            quote(out, members_[k].first);
            out += ": " + members_[k].second.dumpFlat();
        }
        return out + "}";
    }
    return dump(0);
}

}  // namespace gd00
