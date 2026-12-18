// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// A small, forgiving Atom feed reader for the News widget (GitHub Discussions
// category feeds). No XML library: it scans <entry> blocks for the few
// elements it needs and never reads past the end of a malformed document.
#include <cstdint>
#include <string>
#include <vector>

namespace gd00 {

struct NewsPost {
    std::string title;    // plain text
    std::string link;     // the post's URL (rel="alternate")
    std::string author;   // author name
    std::string excerpt;  // plain text from <content> / <summary>: unescaped, tags stripped, whitespace collapsed
    int64_t updated = 0;  // unix seconds (UTC), 0 when unknown
};

struct AtomFeed {
    bool valid = false;  // a <feed> element was found
    std::vector<NewsPost> posts;
};

// Parses an Atom document; posts are sorted by `updated`, most recent first.
// `keep` > 0 keeps only that many.
AtomFeed parseAtom(const std::string& xml, size_t keep = 0);

// XML / HTML entities (&amp; &lt; &#39; &#x2019; &nbsp; ...) to UTF-8.
std::string unescapeEntities(const std::string& s);
// HTML to plain text: unescape, drop tags (and <script>/<style> bodies),
// collapse whitespace; block tags become a space.
std::string htmlToText(const std::string& html);
// "2026-12-14T10:20:30Z" / "...+01:00" / "...123Z" to unix seconds; 0 on failure.
int64_t parseIso8601(const std::string& s);
// "just now", "5 min ago", "3 hours ago", "yesterday", "2 days ago", "3 weeks ago", "4 months ago", "2 years ago".
std::string relativeTime(int64_t then, int64_t now);

}  // namespace gd00
