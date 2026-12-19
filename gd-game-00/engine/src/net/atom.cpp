// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "net/atom.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "app/registry.h"

namespace gd00 {

namespace {

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += char(cp);
    } else if (cp < 0x800) {
        out += char(0xC0 | (cp >> 6));
        out += char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += char(0xE0 | (cp >> 12));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    } else {
        out += char(0xF0 | (cp >> 18));
        out += char(0x80 | ((cp >> 12) & 0x3F));
        out += char(0x80 | ((cp >> 6) & 0x3F));
        out += char(0x80 | (cp & 0x3F));
    }
}

struct Named {
    const char* name;
    uint32_t cp;
};
const Named kNamed[] = {
    {"amp", '&'},       {"lt", '<'},         {"gt", '>'},         {"quot", '"'},       {"apos", '\''},
    {"nbsp", 0xA0},     {"hellip", 0x2026},  {"mdash", 0x2014},   {"ndash", 0x2013},   {"lsquo", 0x2018},
    {"rsquo", 0x2019},  {"ldquo", 0x201C},   {"rdquo", 0x201D},   {"middot", 0xB7},    {"bull", 0x2022},
    {"copy", 0xA9},     {"reg", 0xAE},       {"trade", 0x2122},   {"eacute", 0xE9},    {"egrave", 0xE8},
    {"aacute", 0xE1},   {"agrave", 0xE0},    {"atilde", 0xE3},    {"acirc", 0xE2},     {"ccedil", 0xE7},
    {"oacute", 0xF3},   {"otilde", 0xF5},    {"ocirc", 0xF4},     {"iacute", 0xED},    {"uacute", 0xFA},
    {"uuml", 0xFC},     {"ouml", 0xF6},      {"auml", 0xE4},      {"szlig", 0xDF},     {"ntilde", 0xF1},
    {"Eacute", 0xC9},   {"Aacute", 0xC1},    {"Ccedil", 0xC7},    {"Atilde", 0xC3},    {"Otilde", 0xD5},
    {"times", 0xD7},    {"rarr", 0x2192},    {"larr", 0x2190},    {"deg", 0xB0},
};

// Finds "<name" followed by whitespace, '>' or '/' in [from, end).
size_t findTag(const std::string& s, const char* name, size_t from, size_t end) {
    size_t n = std::strlen(name);
    while (from < end) {
        size_t p = s.find('<', from);
        if (p == std::string::npos || p + 1 + n > end) return std::string::npos;
        if (s.compare(p + 1, n, name) == 0) {
            size_t q = p + 1 + n;
            if (q < end && (isSpace(s[q]) || s[q] == '>' || s[q] == '/')) return p;
        }
        from = p + 1;
    }
    return std::string::npos;
}

// One element in [from, end): its attribute text and raw inner text.
struct Elem {
    size_t start = std::string::npos, after = std::string::npos;  // '<' and just past the element
    std::string attrs, inner;
    bool found() const { return start != std::string::npos; }
};

Elem findElem(const std::string& s, const char* name, size_t from, size_t end) {
    Elem e;
    size_t p = findTag(s, name, from, end);
    if (p == std::string::npos) return e;
    size_t gt = s.find('>', p);
    if (gt == std::string::npos || gt >= end) return e;
    size_t an = p + 1 + std::strlen(name);
    bool selfClosing = gt > p && s[gt - 1] == '/';
    e.attrs = s.substr(an, (selfClosing ? gt - 1 : gt) - an);
    e.start = p;
    if (selfClosing) {
        e.after = gt + 1;
        return e;
    }
    std::string close = std::string("</") + name;
    size_t c = s.find(close, gt + 1);
    if (c == std::string::npos || c >= end) return Elem{};  // unterminated: ignore it
    e.inner = s.substr(gt + 1, c - gt - 1);
    size_t cgt = s.find('>', c);
    e.after = (cgt == std::string::npos || cgt >= end) ? end : cgt + 1;
    return e;
}

std::string attr(const std::string& attrs, const char* name) {
    size_t n = std::strlen(name);
    for (size_t p = 0; (p = attrs.find(name, p)) != std::string::npos; p += n) {
        if (p > 0 && !isSpace(attrs[p - 1])) continue;
        size_t q = p + n;
        while (q < attrs.size() && isSpace(attrs[q])) ++q;
        if (q >= attrs.size() || attrs[q] != '=') continue;
        ++q;
        while (q < attrs.size() && isSpace(attrs[q])) ++q;
        if (q >= attrs.size() || (attrs[q] != '"' && attrs[q] != '\'')) continue;
        char quote = attrs[q];
        size_t e = attrs.find(quote, q + 1);
        if (e == std::string::npos) return {};
        return unescapeEntities(attrs.substr(q + 1, e - q - 1));
    }
    return {};
}

// Raw XML text to its characters: CDATA sections as is, the rest unescaped.
std::string xmlText(const std::string& raw) {
    std::string out;
    size_t p = 0;
    while (p < raw.size()) {
        size_t c = raw.find("<![CDATA[", p);
        if (c == std::string::npos) {
            out += unescapeEntities(raw.substr(p));
            break;
        }
        out += unescapeEntities(raw.substr(p, c - p));
        size_t e = raw.find("]]>", c + 9);
        if (e == std::string::npos) {
            out += raw.substr(c + 9);
            break;
        }
        out += raw.substr(c + 9, e - c - 9);
        p = e + 3;
    }
    return out;
}

std::string collapse(const std::string& s) {
    std::string out;
    bool space = false;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        bool sp = isSpace(c);
        if (!sp && c == '\xC2' && i + 1 < s.size() && s[i + 1] == '\xA0') sp = true, ++i;  // nbsp
        if (sp) {
            space = !out.empty();
        } else {
            if (space) out += ' ';
            space = false;
            out += c;
        }
    }
    return out;
}

// The text of an Atom text construct (title, content, summary).
std::string textConstruct(const Elem& e) {
    std::string type = attr(e.attrs, "type");
    if (type == "html") return htmlToText(xmlText(e.inner));
    if (type == "xhtml") return htmlToText(e.inner);
    return collapse(xmlText(e.inner));
}

int64_t daysFromCivil(int64_t y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = unsigned(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + int64_t(doe) - 719468;
}

}  // namespace

std::string unescapeEntities(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '&') {
            out += s[i];
            continue;
        }
        size_t semi = s.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 12) {
            out += '&';
            continue;
        }
        std::string ent = s.substr(i + 1, semi - i - 1);
        uint32_t cp = 0;
        bool ok = false;
        if (ent.size() >= 2 && ent[0] == '#') {
            bool hex = ent[1] == 'x' || ent[1] == 'X';
            const char* digits = ent.c_str() + (hex ? 2 : 1);
            ok = *digits != 0;
            for (const char* d = digits; *d && ok; ++d) {
                int v = (*d >= '0' && *d <= '9') ? *d - '0'
                        : hex && (*d >= 'a' && *d <= 'f') ? *d - 'a' + 10
                        : hex && (*d >= 'A' && *d <= 'F') ? *d - 'A' + 10
                                                          : -1;
                if (v < 0 || cp > 0x10FFFF) ok = false;
                else cp = cp * (hex ? 16 : 10) + uint32_t(v);
            }
            if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) ok = false;
        } else {
            for (const Named& n : kNamed)
                if (ent == n.name) {
                    cp = n.cp, ok = true;
                    break;
                }
        }
        if (!ok) {
            out += '&';
            continue;
        }
        appendUtf8(out, cp);
        i = semi;
    }
    return out;
}

std::string htmlToText(const std::string& html) {
    static const char* kBlock[] = {"p", "br", "div", "li", "ul", "ol", "h1", "h2", "h3", "h4", "h5", "h6",
                                   "tr", "td", "th", "blockquote", "pre", "hr", "img", "table", "section"};
    std::string text;
    size_t i = 0;
    while (i < html.size()) {
        char c = html[i];
        bool tagStart = c == '<' && i + 1 < html.size() &&
                        (std::isalpha((unsigned char)html[i + 1]) || html[i + 1] == '/' || html[i + 1] == '!' || html[i + 1] == '?');
        if (!tagStart) {
            text += c;
            ++i;
            continue;
        }
        if (html.compare(i, 4, "<!--") == 0) {
            size_t e = html.find("-->", i + 4);
            if (e == std::string::npos) break;
            i = e + 3;
            continue;
        }
        size_t gt = html.find('>', i);
        if (gt == std::string::npos) break;  // a broken tag: drop the rest
        size_t n0 = i + 1 + (html[i + 1] == '/' ? 1 : 0), n1 = n0;
        while (n1 < gt && std::isalnum((unsigned char)html[n1])) ++n1;
        std::string name = html.substr(n0, n1 - n0);
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch) { return char(std::tolower(ch)); });
        i = gt + 1;
        if ((name == "script" || name == "style") && html[n0 - 1] != '/') {
            size_t e = html.find("</" + name, i);
            if (e == std::string::npos) break;
            size_t eg = html.find('>', e);
            i = eg == std::string::npos ? html.size() : eg + 1;
            continue;
        }
        for (const char* b : kBlock)
            if (name == b) {
                text += ' ';
                break;
            }
    }
    return collapse(unescapeEntities(text));
}

int64_t parseIso8601(const std::string& s) {
    auto num = [&](size_t p, size_t n, int& out) {
        if (p + n > s.size()) return false;
        out = 0;
        for (size_t k = p; k < p + n; ++k) {
            if (s[k] < '0' || s[k] > '9') return false;
            out = out * 10 + (s[k] - '0');
        }
        return true;
    };
    int Y, M, D, h = 0, m = 0, sec = 0;
    if (!num(0, 4, Y) || s.size() < 10 || s[4] != '-' || !num(5, 2, M) || s[7] != '-' || !num(8, 2, D)) return 0;
    if (M < 1 || M > 12 || D < 1 || D > 31) return 0;
    size_t p = 10;
    int64_t offset = 0;
    if (p < s.size() && (s[p] == 'T' || s[p] == 't' || s[p] == ' ')) {
        if (!num(p + 1, 2, h) || s.size() < p + 6 || s[p + 3] != ':' || !num(p + 4, 2, m)) return 0;
        p += 6;
        if (p < s.size() && s[p] == ':') {
            if (!num(p + 1, 2, sec)) return 0;
            p += 3;
        }
        if (p < s.size() && s[p] == '.')
            for (++p; p < s.size() && s[p] >= '0' && s[p] <= '9'; ++p) {
            }
        if (p < s.size() && (s[p] == '+' || s[p] == '-')) {
            int oh = 0, om = 0;
            if (!num(p + 1, 2, oh)) return 0;
            size_t q = p + 3;
            if (q < s.size() && s[q] == ':') ++q;
            num(q, 2, om);
            offset = (s[p] == '+' ? 1 : -1) * (int64_t(oh) * 3600 + int64_t(om) * 60);
        }
    }
    return daysFromCivil(Y, unsigned(M), unsigned(D)) * 86400 + int64_t(h) * 3600 + int64_t(m) * 60 + sec - offset;
}

std::string relativeTime(int64_t then, int64_t now) {
    if (then <= 0) return {};
    int64_t d = now - then;
    auto unit = [](int64_t n, const char* one, const char* many) {
        return n == 1 ? std::string(one) : std::to_string(n) + " " + many;
    };
    if (d < 60) return "just now";
    if (d < 3600) return std::to_string(d / 60) + " min ago";
    if (d < 86400) return unit(d / 3600, "1 hour ago", "hours ago");
    int64_t days = d / 86400;
    if (days == 1) return "yesterday";
    if (days < 7) return std::to_string(days) + " days ago";
    if (days < 30) return unit(days / 7, "1 week ago", "weeks ago");
    if (days < 365) return unit(std::max<int64_t>(1, days / 30), "1 month ago", "months ago");
    return unit(days / 365, "1 year ago", "years ago");
}

AtomFeed parseAtom(const std::string& xml, size_t keep) {
    AtomFeed feed;
    feed.valid = findTag(xml, "feed", 0, xml.size()) != std::string::npos;
    if (!feed.valid) return feed;
    size_t pos = 0;
    while (true) {
        size_t b = findTag(xml, "entry", pos, xml.size());
        if (b == std::string::npos) break;
        size_t e = xml.find("</entry>", b);
        if (e == std::string::npos) break;  // truncated: drop the partial entry
        pos = e + 8;
        NewsPost post;
        if (Elem t = findElem(xml, "title", b, e); t.found()) post.title = textConstruct(t);
        // link: rel="alternate" (or no rel) wins
        for (size_t lp = b;;) {
            Elem l = findElem(xml, "link", lp, e);
            if (!l.found()) break;
            lp = l.after;
            std::string rel = attr(l.attrs, "rel");
            std::string href = attr(l.attrs, "href");
            if (!href.empty() && (rel.empty() || rel == "alternate")) {
                post.link = href;
                break;
            }
            if (post.link.empty()) post.link = href;
        }
        if (Elem a = findElem(xml, "author", b, e); a.found()) {
            Elem n = findElem(a.inner, "name", 0, a.inner.size());
            if (n.found()) post.author = collapse(xmlText(n.inner));
        }
        Elem u = findElem(xml, "updated", b, e);
        if (u.found()) post.updated = parseIso8601(collapse(xmlText(u.inner)));
        if (post.updated == 0)
            if (Elem pb = findElem(xml, "published", b, e); pb.found()) post.updated = parseIso8601(collapse(xmlText(pb.inner)));
        Elem c = findElem(xml, "content", b, e);
        if (!c.found()) c = findElem(xml, "summary", b, e);
        if (c.found()) post.excerpt = textConstruct(c);
        if (post.excerpt.size() > 600) post.excerpt.resize(600);  // the widget shows two lines at most
        // never cut a UTF-8 sequence in half
        while (!post.excerpt.empty() && (post.excerpt.back() & 0xC0) == 0x80) post.excerpt.pop_back();
        if (!post.excerpt.empty() && (unsigned char)post.excerpt.back() >= 0xC0) post.excerpt.pop_back();
        if (post.title.empty() && post.link.empty()) continue;
        feed.posts.push_back(std::move(post));
    }
    std::stable_sort(feed.posts.begin(), feed.posts.end(),
                     [](const NewsPost& a, const NewsPost& b) { return a.updated > b.updated; });
    if (keep > 0 && feed.posts.size() > keep) feed.posts.resize(keep);
    return feed;
}

// ---- self-tests ------------------------------------------------------------------
namespace {

const char* kFixture4 = R"(<?xml version="1.0" encoding="UTF-8"?>
<feed xmlns="http://www.w3.org/2005/Atom" xml:lang="en-US">
  <id>tag:github.com,2008:/discussions</id>
  <title>Recent discussions</title>
  <updated>2026-12-15T09:00:00Z</updated>
  <entry>
    <id>a</id>
    <updated>2026-12-01T10:00:00Z</updated>
    <link rel="alternate" type="text/html" href="https://example.com/d/1"/>
    <title>Oldest post</title>
    <content type="html">&lt;p&gt;old&lt;/p&gt;</content>
    <author><name>alice</name></author>
  </entry>
  <entry>
    <id>b</id>
    <updated>2026-12-15T08:30:00Z</updated>
    <link rel="alternate" type="text/html" href="https://example.com/d/4?a=1&amp;b=2"/>
    <title>Rock &amp; Roll &lt;3 it&#39;s here</title>
    <content type="html">&lt;h2&gt;Big   news&lt;/h2&gt;
&lt;p&gt;Wave &lt;strong&gt;01&lt;/strong&gt; is&amp;nbsp;out &amp;amp; ready.&lt;br&gt;Enjoy&amp;#39;s&lt;/p&gt;&lt;script&gt;x()&lt;/script&gt;</content>
    <author><name>mbracali</name><uri>https://github.com/mbracali</uri></author>
  </entry>
  <entry>
    <id>c</id>
    <updated>2026-12-10T12:00:00+02:00</updated>
    <link rel="alternate" type="text/html" href="https://example.com/d/3"/>
    <title><![CDATA[CDATA & title]]></title>
    <content type="html">third</content>
    <author><name>bob</name></author>
  </entry>
  <entry>
    <id>d</id>
    <updated>2026-12-05T00:00:00Z</updated>
    <link rel="alternate" type="text/html" href="https://example.com/d/2"/>
    <title>Second oldest</title>
    <content type="html">second</content>
    <author><name>carol</name></author>
  </entry>
</feed>)";

SelfTest tAtomParse("news: atom parse, order, top 3, unescape, tag stripping", [] {
    AtomFeed f = parseAtom(kFixture4, 3);
    if (!f.valid || f.posts.size() != 3) return false;
    const NewsPost& p = f.posts[0];
    bool ok = p.title == "Rock & Roll <3 it's here" && p.link == "https://example.com/d/4?a=1&b=2" && p.author == "mbracali" &&
              p.excerpt == "Big news Wave 01 is out & ready. Enjoy's" && p.updated == parseIso8601("2026-12-15T08:30:00Z");
    ok = ok && f.posts[1].title == "CDATA & title" && f.posts[1].updated == parseIso8601("2026-12-10T10:00:00Z");
    ok = ok && f.posts[2].title == "Second oldest";
    AtomFeed all = parseAtom(kFixture4);
    return ok && all.posts.size() == 4 && all.posts[3].title == "Oldest post";
});

SelfTest tAtomEmpty("news: empty feed and malformed XML", [] {
    AtomFeed e = parseAtom(R"(<?xml version="1.0"?><feed xmlns="http://www.w3.org/2005/Atom"><title>x</title></feed>)");
    if (!e.valid || !e.posts.empty()) return false;
    if (parseAtom("").valid || parseAtom("<html><body>502</body></html>").valid) return false;
    // truncated / broken documents must not crash nor read out of bounds
    std::string full = kFixture4;
    for (size_t n = 0; n < full.size(); n += 7) parseAtom(full.substr(0, n), 3);
    parseAtom("<feed><entry><title>unterminated</entry>");
    parseAtom("<feed><entry><title type=\"html\">&lt;p&gt;a &amp;#x;&amp;#99999999;&amp;</title><link href='x/></entry></feed>");
    AtomFeed t = parseAtom(full.substr(0, full.find("<id>c</id>")));
    return t.posts.size() == 2 && htmlToText("a <b>b</b> <i") == "a b" && htmlToText("1 < 2 &lt;tag&gt;") == "1 < 2 <tag>";
});

SelfTest tRelative("news: relative dates", [] {
    int64_t now = parseIso8601("2026-12-16T12:00:00Z");
    return parseIso8601("1970-01-02T00:00:00Z") == 86400 && parseIso8601("2026-12-16T13:00:00+01:00") == now &&
           parseIso8601("garbage") == 0 && relativeTime(now - 10, now) == "just now" &&
           relativeTime(now + 500, now) == "just now" && relativeTime(now - 300, now) == "5 min ago" &&
           relativeTime(now - 3600, now) == "1 hour ago" && relativeTime(now - 3 * 3600, now) == "3 hours ago" &&
           relativeTime(now - 86400 - 5, now) == "yesterday" && relativeTime(now - 2 * 86400, now) == "2 days ago" &&
           relativeTime(now - 8 * 86400, now) == "1 week ago" && relativeTime(now - 21 * 86400, now) == "3 weeks ago" &&
           relativeTime(now - 65 * 86400, now) == "2 months ago" && relativeTime(now - 800 * 86400, now) == "2 years ago" &&
           relativeTime(0, now).empty();
});

}  // namespace

}  // namespace gd00
