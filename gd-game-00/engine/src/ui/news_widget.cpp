// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// "News & Updates": the 3 latest posts of The Jam! discussions category on
// GitHub, read from its public Atom feed.
//
// A worker thread fetches the feed (net/http: the system curl, 8 s timeout)
// at start and every 15 minutes, and hands the result to the main thread with
// App::post. The last good feed is cached as <saveDir>/news_cache.xml and shown
// at once on the next start. The widget never blocks the UI.
//
// Dev overrides (environment):
//   GD00_NEWS_FIXTURE=<file.xml>  read this Atom file instead of the network
//                                 (visual checks with data; the cache is untouched)
//   GD00_NEWS_URL=<url>           fetch another feed URL (e.g. an invalid host to
//                                 see the offline state)
#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <ctime>
#include <mutex>
#include <thread>
#include <vector>

#include "app/app.h"
#include "app/registry.h"
#include "audio/sfx.h"
#include "net/atom.h"
#include "net/http.h"
#include "render/font.h"
#include "ui/widgets.h"

namespace gd00 {

namespace {

constexpr const char* kCategoryUrl = "https://github.com/mbracali/prj-gd-engine/discussions/categories/the-jam";
constexpr const char* kFeedUrl = "https://github.com/mbracali/prj-gd-engine/discussions/categories/the-jam.atom";
constexpr int kTimeoutSec = 8;
constexpr int kRefreshSec = 15 * 60;
constexpr size_t kMaxPosts = 3;

const Color kOrange = Color::hex(0xf27a1a);
const Color kCream = Color::hex(0xf2f0ea);
const Color kCard = Color(0.07f, 0.065f, 0.06f, 0.82f);

int64_t nowUnix() { return int64_t(std::time(nullptr)); }

// ---- the data (main thread only: the worker posts its results) -------------------

struct NewsModel {
    enum class Net { Fetching, Ok, Failed };
    Net net = Net::Fetching;
    bool haveData = false;  // posts come from the network or the cache
    bool fromCache = false;
    std::vector<NewsPost> posts;
    int64_t fetchedAt = 0;  // last good network fetch (unix s)
    int generation = 0;     // bumps when `posts` changes
};

bool samePosts(const std::vector<NewsPost>& a, const std::vector<NewsPost>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].link != b[i].link || a[i].title != b[i].title || a[i].updated != b[i].updated ||
            a[i].excerpt != b[i].excerpt)
            return false;
    return true;
}

// ---- the worker -------------------------------------------------------------------

class NewsService {
public:
    NewsService(App& app) : model(std::make_shared<NewsModel>()), app_(app) {
        // getenv on the main thread, before the worker starts
        if (const char* f = SDL_getenv("GD00_NEWS_FIXTURE"); f && *f) fixture_ = f;
        const char* u = SDL_getenv("GD00_NEWS_URL");
        url_ = (u && *u) ? u : kFeedUrl;
        cachePath_ = app.saveDir() + "news_cache.xml";
        tmpPath_ = app.saveDir() + "news_fetch.tmp";
    }
    ~NewsService() { stop(); }

    void start() { thread_ = std::thread([this] { run(); }); }
    void stop() {
        {
            std::lock_guard<std::mutex> lk(mutex_);
            stop_ = true;
        }
        cv_.notify_all();
        if (thread_.joinable()) thread_.join();
    }

    std::shared_ptr<NewsModel> model;

private:
    void publish(std::function<void(NewsModel&)> fn) {
        std::shared_ptr<NewsModel> m = model;
        app_.post([m, fn = std::move(fn)] { fn(*m); });
    }
    bool sleepFor(int ms) {  // false when stopping
        std::unique_lock<std::mutex> lk(mutex_);
        return !cv_.wait_for(lk, std::chrono::milliseconds(ms), [this] { return stop_.load(); });
    }

    void run() {
        // 1. the cache, at once
        std::string body;
        if (fixture_.empty() && readFile(cachePath_, body)) {
            AtomFeed f = parseAtom(body, kMaxPosts);
            if (f.valid)
                publish([posts = std::move(f.posts)](NewsModel& m) mutable {
                    if (m.haveData) return;
                    m.haveData = true, m.fromCache = true;
                    m.posts = std::move(posts);
                    ++m.generation;
                });
        }
        // 2. the network, now and every 15 minutes
        while (!stop_) {
            publish([](NewsModel& m) { m.net = NewsModel::Net::Fetching; });
            std::string error;
            body.clear();
            bool ok;
            if (!fixture_.empty()) {
                ok = readFile(fixture_, body);
                if (!sleepFor(900)) return;  // let the loading state show
            } else {
                ok = httpGet(url_, tmpPath_, kTimeoutSec, &stop_, body, error);
            }
            if (stop_) return;
            AtomFeed f;
            if (ok) f = parseAtom(body, kMaxPosts);
            ok = ok && f.valid;
            if (ok && fixture_.empty()) writeFileAtomic(cachePath_, body);
            if (!ok) SDL_Log("gd00: news: %s", error.empty() ? "not an Atom feed" : error.c_str());
            int64_t now = nowUnix();
            publish([ok, now, posts = std::move(f.posts)](NewsModel& m) mutable {
                if (!ok) {
                    m.net = NewsModel::Net::Failed;
                    return;
                }
                m.net = NewsModel::Net::Ok;
                m.fetchedAt = now;
                m.fromCache = false;
                if (!m.haveData || !samePosts(m.posts, posts)) {
                    m.posts = std::move(posts);
                    ++m.generation;
                }
                m.haveData = true;
            });
            if (!sleepFor(kRefreshSec * 1000)) return;
        }
    }

    App& app_;
    std::string fixture_, url_, cachePath_, tmpPath_;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::atomic<bool> stop_{false};
};

// ---- text helpers -----------------------------------------------------------------

size_t prevCodepoint(const std::string& s, size_t end) {
    if (end == 0) return 0;
    size_t i = end - 1;
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
    return i;
}

// `s` cut to `maxW` with an ellipsis.
std::string ellipsize(Font& f, const std::string& s, float size, float tracking, float maxW) {
    if (f.measure(s, size, tracking) <= maxW) return s;
    static const std::string kDots = "\xE2\x80\xA6";
    size_t end = s.size();
    while (end > 0) {
        end = prevCodepoint(s, end);
        std::string t = s.substr(0, end);
        while (!t.empty() && t.back() == ' ') t.pop_back();
        if (f.measure(t + kDots, size, tracking) <= maxW) return t + kDots;
    }
    return kDots;
}

// Word-wraps `s` to at most `maxLines` lines of `maxW`; the last one ends with
// an ellipsis when text is left over.
std::vector<std::string> wrap(Font& f, const std::string& s, float size, float maxW, int maxLines) {
    std::vector<std::string> lines;
    if (maxLines <= 0) return lines;
    std::vector<std::string> words;
    for (size_t p = 0; p < s.size();) {
        size_t q = s.find(' ', p);
        if (q == std::string::npos) q = s.size();
        if (q > p) words.push_back(s.substr(p, q - p));
        p = q + 1;
    }
    std::string cur;
    size_t i = 0;
    for (; i < words.size(); ++i) {
        std::string t = cur.empty() ? words[i] : cur + " " + words[i];
        if (cur.empty() || f.measure(t, size) <= maxW) {
            cur = t;
            continue;
        }
        lines.push_back(cur);
        cur = words[i];
        if (int(lines.size()) == maxLines) break;
    }
    if (int(lines.size()) < maxLines) {
        if (!cur.empty()) lines.push_back(cur);
        i = words.size();
    }
    if (lines.empty()) return lines;
    bool more = i < words.size();
    std::string& last = lines.back();
    if (more) last += " \xE2\x80\xA6";  // force the ellipsis
    last = ellipsize(f, last, size, 0, maxW);
    return lines;
}

// ---- the widget -------------------------------------------------------------------

class News : public NewsWidget {
public:
    explicit News(App& app) : service_(std::make_shared<NewsService>(app)) {
        model_ = service_->model;
        std::shared_ptr<NewsService> s = service_;
        onShutdown([s] { s->stop(); });
        service_->start();
    }
    ~News() override { service_->stop(); }

    void update(App& app, float dt, const Rect& r) override {
        t_ += dt;
        appear_ += dt;
        const NewsModel& m = *model_;
        int view = showRows() ? 1 : !m.haveData && m.net != NewsModel::Net::Failed ? 0 : !m.haveData ? 2 : 3;
        if (m.generation != seenGeneration_ || view != seenView_) {
            seenGeneration_ = m.generation, seenView_ = view;
            appear_ = 0;  // rows / message fade and slide in
        }
        Layout L = layout(r);
        const Pointer& p = app.pointer();
        bool pointerIn = p.visible || p.touch;
        int rows = showRows() ? int(m.posts.size()) : 0;
        int hot = -1;
        for (int i = 0; i < 3; ++i) {
            bool over = i < rows && pointerIn && L.rows[i].contains(p.x, p.y);
            if (over) hot = i;
            hover_[i] = approach(hover_[i], over ? 1.f : 0.f, dt, 0.05f);
            if (over && p.clicked && !m.posts[i].link.empty()) sfx(Sfx::Select), SDL_OpenURL(m.posts[i].link.c_str());
        }
        bool overLink = pointerIn && L.viewAll.contains(p.x, p.y);
        if (overLink) hot = 3;
        // a hover sound when the pointer reaches a post or VIEW ALL (as on the menus)
        if (hot != hot_ && hot >= 0) sfx(hot < hot_ || hot_ < 0 ? Sfx::Up : Sfx::Down);
        hot_ = hot;
        linkHover_ = approach(linkHover_, overLink ? 1.f : 0.f, dt, 0.05f);
        if (overLink && p.clicked) SDL_OpenURL(kCategoryUrl);
    }

    void draw(Gfx& g, const Rect& r, float alpha) override {
        a_ = clampf(alpha, 0, 1);
        if (a_ <= 0.001f) return;
        const NewsModel& m = *model_;
        Layout L = layout(r);

        // card
        g.glow(r.x, r.y, r.w, r.h, 14, 26, Color(0, 0, 0, 0.45f * a_));
        g.roundRect(r.x, r.y, r.w, r.h, 14, C(kCard));
        g.roundRectOutline(r.x, r.y, r.w, r.h, 14, 1.5f, C(kCream.alpha(0.06f)));

        drawHeader(g, r, m);

        if (showRows()) {
            drawRows(g, L, m);
        } else if (!m.haveData && m.net != NewsModel::Net::Failed) {
            drawLoading(g, L);
        } else if (!m.haveData) {
            drawMessage(g, L, "cloud_off", "Can't reach GitHub right now", "We'll keep trying in the background.", false);
        } else {
            drawMessage(g, L, "campaign", "No news yet \xE2\x80\x94 stay tuned!",
                        "Posts from The Jam! team will show up here.", true);
        }
        drawFooter(g, r, L, m);
    }

private:
    struct Layout {
        float pad = 26, top = 0, bottom = 0;
        Rect rows[3];
        Rect viewAll;
    };

    bool showRows() const { return model_->haveData && !model_->posts.empty(); }
    Color C(Color c) const { return c.alpha(a_); }

    Layout layout(const Rect& r) const {
        Layout L;
        L.top = r.y + 80;
        L.bottom = r.y + r.h - 48;
        float rowH = (L.bottom - L.top) / 3.f;
        for (int i = 0; i < 3; ++i) L.rows[i] = {r.x + 12, L.top + i * rowH + 2, r.w - 24, rowH - 4};
        float lw = fonts().bold.measure("VIEW ALL", 21, 0.12f) + 34;
        L.viewAll = {r.x + r.w - L.pad - lw - 10, r.y + r.h - 48, lw + 20, 38};
        return L;
    }

    // A Material icon centred on (cx, cy).
    void icon(Gfx& g, const char* name, float cx, float cy, float size, Color c, float glow = 0) {
        TextStyle st;
        st.size = size, st.color = c, st.align = kCenter | kBaseline, st.glow = glow;
        fonts().icons.draw(g, fonts().icon(name), cx, cy + size * 0.5f, st);
    }

    void drawHeader(Gfx& g, const Rect& r, const NewsModel& m) {
        float cy = r.y + 42, x = r.x + L0.pad;
        icon(g, "newspaper", x + 17, cy, 34, C(kOrange.alpha(0.5f)), 0.3f);
        icon(g, "newspaper", x + 17, cy, 34, C(kOrange));
        TextStyle st;
        st.size = 30, st.color = C(kCream), st.align = kLeft | kMiddle, st.tracking = 0.06f;
        float tw = fonts().bold.draw(g, "NEWS & UPDATES", x + 46, cy, st);
        // the accent: a thin orange underline under icon + title, a faint rule to the right
        float uy = r.y + 70, uw = 46 + tw;
        g.line(x, uy, r.x + r.w - L0.pad, uy, 1, C(kCream.alpha(0.07f)));
        g.glow(x, uy - 1.5f, uw, 3, 1.5f, 10, C(kOrange.alpha(0.35f)));
        g.rectGradientH(x, uy - 1.5f, uw, 3, C(kOrange), C(kOrange.alpha(0.15f)));

        // status at the right of the header
        TextStyle s2;
        s2.size = 18, s2.align = kRight | kMiddle, s2.tracking = 0.08f;
        float rx = r.x + r.w - L0.pad;
        if (m.net == NewsModel::Net::Failed && m.haveData) {
            s2.color = C(kCream.alpha(0.45f));
            float w = fonts().bold.draw(g, "OFFLINE", rx, cy, s2);
            icon(g, "cloud_off", rx - w - 16, cy, 20, C(kCream.alpha(0.45f)));
        } else if (m.net == NewsModel::Net::Fetching && m.haveData) {
            float pulse = 0.35f + 0.35f * (0.5f + 0.5f * std::sin(t_ * 5.f));
            g.glow(rx - 10, cy - 4, 8, 8, 4, 8, C(kOrange.alpha(pulse * 0.6f)));
            g.roundRect(rx - 10, cy - 4, 8, 8, 4, C(kOrange.alpha(pulse + 0.2f)));
        }
    }

    void drawRows(Gfx& g, const Layout& L, const NewsModel& m) {
        int64_t now = nowUnix();
        Font& bold = fonts().bold;
        Font& body = fonts().body;
        for (size_t i = 0; i < m.posts.size() && i < 3; ++i) {
            const NewsPost& p = m.posts[i];
            float k = easeOutCubic((appear_ - 0.1f * float(i)) / 0.5f);
            if (k <= 0) continue;
            float ra = a_ * k;
            Rect row = L.rows[i];
            row.x += 28 * (1 - k);
            float h = hover_[i];
            auto A = [&](Color c) { return c.alpha(ra); };

            // separator between rows
            if (i > 0) g.line(row.x + 14, row.y - 2, row.x + row.w - 14, row.y - 2, 1, A(kCream.alpha(0.06f * (1 - h))));
            if (h > 0.01f) {
                g.glow(row.x, row.y, row.w, row.h, 10, 18, A(kOrange.alpha(0.30f * h)));
                g.roundRect(row.x, row.y, row.w, row.h, 10, A(Color(0.95f, 0.48f, 0.1f, 0.10f * h)));
                g.roundRectOutline(row.x, row.y, row.w, row.h, 10, 1.5f, A(kOrange.alpha(0.75f * h)));
            }
            // accent bar
            g.roundRect(row.x + 6, row.y + 14, 3, row.h - 28, 1.5f, A(kOrange.alpha(0.35f + 0.65f * h)));

            float x = row.x + 22, right = row.x + row.w - 16 - 30;
            float maxW = right - x;
            float y = row.y + 7;
            TextStyle st;
            st.size = 28, st.color = A(lerp(kCream, Color::hex(0xffffff), h)), st.align = kLeft | kTop;
            bold.draw(g, ellipsize(bold, p.title.empty() ? "(untitled)" : p.title, 28, 0, maxW), x, y, st);

            std::string meta = relativeTime(p.updated, now);
            if (!p.author.empty()) meta += (meta.empty() ? "" : "  \xC2\xB7  ") + p.author;
            TextStyle sm;
            sm.size = 20, sm.color = A(kCream.alpha(0.5f)), sm.align = kLeft | kTop;
            body.draw(g, ellipsize(body, meta, 20, 0, maxW), x, y + 31, sm);

            float ey = y + 54;
            int lines = int((row.y + row.h - 4 - ey) / 24.f);
            lines = std::max(0, std::min(2, lines));
            TextStyle se;
            se.size = 22, se.color = A(kCream.alpha(0.72f)), se.align = kLeft | kTop;
            for (const std::string& line : wrap(body, p.excerpt, 22, maxW, lines)) {
                body.draw(g, line, x, ey, se);
                ey += 24;
            }
            // "open" hint on hover
            icon(g, "open_in_new", row.x + row.w - 28, row.y + row.h * 0.5f, 24, A(kOrange.alpha(h)));
        }
        // fewer than 3 posts: a quiet "more soon" in the free space
        size_t n = std::min<size_t>(m.posts.size(), 3);
        if (n < 3) {
            float k = easeOutCubic((appear_ - 0.1f * float(n) - 0.2f) / 0.6f);
            if (k > 0) {
                const Rect& first = L.rows[n];
                float top = first.y, bottom = L.rows[2].y + L.rows[2].h;
                float cx = first.x + first.w * 0.5f, cy = (top + bottom) * 0.5f;
                g.line(first.x + 14, top - 2, first.x + first.w - 14, top - 2, 1, C(kCream.alpha(0.06f * k)));
                TextStyle st;
                st.size = 21, st.color = C(kCream.alpha(0.32f * k)), st.align = kLeft | kMiddle;
                const char* text = "More news soon \xE2\x80\x94 stay tuned!";
                float tw = fonts().body.measure(text, 21);
                float x0 = cx - (tw + 30) * 0.5f;
                icon(g, "campaign", x0 + 11, cy, 22, C(kOrange.alpha(0.45f * k)));
                fonts().body.draw(g, text, x0 + 30, cy, st);
            }
        }
    }

    void drawLoading(Gfx& g, const Layout& L) {
        for (int i = 0; i < 3; ++i) {
            const Rect& row = L.rows[i];
            float x = row.x + 22, w = row.w - 60;
            struct Bar {
                float dy, h, w;
            } bars[3] = {{14, 20, 0.62f - 0.08f * i}, {48, 12, 0.32f}, {72, 12, 0.86f - 0.05f * i}};
            for (int b = 0; b < 3; ++b) {
                float by = row.y + bars[b].dy;
                if (by + bars[b].h > row.y + row.h) continue;
                float bw = w * bars[b].w;
                g.roundRect(x, by, bw, bars[b].h, bars[b].h * 0.5f, C(kCream.alpha(0.07f)));
                // the shimmer: a soft band sweeping left to right, rows slightly staggered
                float phase = std::fmod(t_ * 0.7f + 0.12f * i, 1.4f) - 0.2f;
                float band = 160, bx = row.x + phase * (row.w + band) - band;
                g.pushClip(x, by, bw, bars[b].h);
                g.rectGradientH(bx, by, band * 0.5f, bars[b].h, C(kCream.alpha(0)), C(kCream.alpha(0.10f)));
                g.rectGradientH(bx + band * 0.5f, by, band * 0.5f, bars[b].h, C(kCream.alpha(0.10f)), C(kCream.alpha(0)));
                g.popClip();
            }
        }
    }

    void drawMessage(Gfx& g, const Layout& L, const char* iconName, const char* title, const char* sub, bool warm) {
        float k = easeOutCubic(appear_ / 0.6f);
        float cx = (L.rows[0].x + L.rows[0].x + L.rows[0].w) * 0.5f;
        float cy = (L.top + L.bottom) * 0.5f - 34 + 10 * (1 - k);
        float aa = a_ * k;
        auto A = [&](Color c) { return c.alpha(aa); };
        float breathe = 0.5f + 0.5f * std::sin(t_ * 1.6f);
        Color tint = warm ? kOrange : kCream.alpha(0.55f);
        // a soft halo + ring behind the icon
        float rr = 46;
        g.glow(cx - rr, cy - rr, rr * 2, rr * 2, rr, 26 + 8 * breathe, A(tint.alpha((warm ? 0.22f : 0.08f) + 0.08f * breathe)));
        g.roundRect(cx - rr, cy - rr, rr * 2, rr * 2, rr, A(Color(1, 1, 1, 0.035f)));
        g.roundRectOutline(cx - rr, cy - rr, rr * 2, rr * 2, rr, 1.5f, A(tint.alpha(0.35f)));
        if (warm) icon(g, iconName, cx, cy, 52, A(kOrange.alpha(0.6f)), 0.3f);
        icon(g, iconName, cx, cy, 52, A(tint));

        TextStyle st;
        st.size = 30, st.color = A(kCream), st.align = kCenter | kTop;
        fonts().bold.draw(g, title, cx, cy + rr + 18, st);
        TextStyle s2;
        s2.size = 21, s2.color = A(kCream.alpha(0.5f)), s2.align = kCenter | kTop;
        fonts().body.draw(g, sub, cx, cy + rr + 54, s2);
    }

    void drawFooter(Gfx& g, const Rect& r, const Layout& L, const NewsModel& m) {
        float cy = L.viewAll.y + L.viewAll.h * 0.5f;
        // status, left
        std::string status;
        if (m.net == NewsModel::Net::Failed)
            status = m.haveData ? (m.posts.empty() ? "Can't reach GitHub right now" : "Offline \xC2\xB7 showing saved news") : "";
        else if (m.net == NewsModel::Net::Ok && m.fetchedAt > 0)
            status = "Updated " + relativeTime(m.fetchedAt, nowUnix());
        else if (m.net == NewsModel::Net::Fetching)
            status = "Checking GitHub\xE2\x80\xA6";
        if (!status.empty()) {
            TextStyle st;
            st.size = 18, st.color = C(kCream.alpha(0.38f)), st.align = kLeft | kMiddle;
            float maxW = L.viewAll.x - (r.x + L.pad) - 12;
            fonts().body.draw(g, ellipsize(fonts().body, status, 18, 0, maxW), r.x + L.pad, cy, st);
        }
        // VIEW ALL, right
        float h = linkHover_;
        Color c = lerp(kOrange.alpha(0.85f), Color::hex(0xffa25a), h);
        TextStyle st;
        st.size = 21, st.color = C(c), st.align = kRight | kMiddle, st.tracking = 0.12f;
        float ix = r.x + r.w - L.pad - 11 + 4 * h;
        icon(g, "arrow_forward", ix, cy, 22, C(c));
        float tx = r.x + r.w - L.pad - 28;
        float tw = fonts().bold.draw(g, "VIEW ALL", tx, cy, st);
        if (h > 0.01f) {
            st.glow = 0.3f, st.color = C(kOrange.alpha(0.6f * h));
            fonts().bold.draw(g, "VIEW ALL", tx, cy, st);
            g.rect(tx - tw, cy + 13, tw * h, 2, C(c));
        }
    }

    std::shared_ptr<NewsService> service_;
    std::shared_ptr<NewsModel> model_;
    Layout L0;  // default paddings
    float t_ = 0, appear_ = 0, a_ = 1;
    int seenGeneration_ = -1, seenView_ = -1;
    float hover_[3] = {0, 0, 0};
    int hot_ = -1;  // the post (0..2) or VIEW ALL (3) under the pointer
    float linkHover_ = 0;
};

}  // namespace

std::unique_ptr<NewsWidget> NewsWidget::create(App& app) { return std::make_unique<News>(app); }

// ---- self-tests (pure: no fonts) ---------------------------------------------------
namespace {
SelfTest tNewsModel("news: unchanged feed keeps rows (no re-animation)", [] {
    NewsPost a;
    a.title = "x", a.link = "l", a.updated = 5;
    std::vector<NewsPost> v1{a}, v2{a};
    v2[0].excerpt = "changed";
    return samePosts(v1, v1) && !samePosts(v1, v2) && !samePosts(v1, {});
});
}  // namespace

}  // namespace gd00
