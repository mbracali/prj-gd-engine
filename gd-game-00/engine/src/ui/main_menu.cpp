// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The Jam!'s main menu: the owner's option tree as a row of tilted 3D
// columns. Choosing an entry with children slides the camera right and the
// child column comes in next to its (dimmed) parent; Back slides it left.
// Each level remembers its last option. Around it: the cover wall
// (background), the logo top-right, News & Updates center-right, the jukebox
// bottom-right, the legend bottom-left (drawn by App).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <vector>

#include "audio/sfx.h"
#include "app/app.h"
#include "app/registry.h"
#include "career/band.h"
#include "core/math.h"
#include "render/font.h"
#include "songs/library.h"
#include "ui/text_entry.h"
#include "ui/widgets.h"

namespace gd00 {

namespace {

const Color kOrange = Color::hex(0xf27a1a);
const Color kOrangeHi = Color::hex(0xffa24a);
const Color kCream = Color::hex(0xf2f0ea);
const Color kCreamBar = Color::hex(0xe6dcc4);
const Color kInk = Color::hex(0x141210);

// ---------------------------------------------------------------- the tree

struct Node {
    std::string label;
    std::string id;  // leaves: what Confirm opens
    std::vector<Node> kids;
    int sel = 0;     // remembered selection on this level
};

Node leaf(const char* label, const char* id) { return {label, id, {}, 0}; }
Node branch(const char* label, std::vector<Node> kids) { return {label, "", std::move(kids), 0}; }

// A band's own menu (Career > Select a band > the band): its node's id is
// "band:<the band's id>", its label the band's name.
std::vector<Node> bandMenuKids() {
    return {
        leaf("JAM SESSION", "career.jam"),
        leaf("BOOK A SHOW", "career.book"),
        leaf("GO ON TOUR", "career.tour"),
        leaf("RECORD A CLIP", "career.clip"),
        leaf("MANAGE MONEY", "career.money"),
        branch("MANAGE BAND", {
            leaf("CREATE A ROCKSTAR", "career.band.create"),
            branch("HIRE A ROCKSTAR", {
                leaf("HIRE A KNOWN ROCKSTAR", "career.band.hire_known"),
                leaf("AUDITION A ROCKSTAR", "career.band.audition"),
            }),
            leaf("BAND BEHAVIOR", "career.band.behavior"),
        }),
        branch("SET THE CREW", {
            leaf("AGENT & CONTACTS", "career.crew.agent"),
            leaf("MARKET & MERCHANDISING", "career.crew.market"),
            leaf("ROADIES & TRANSPORT", "career.crew.roadies"),
            leaf("RECORD LABEL", "career.crew.label"),
        }),
        branch("INSTRUMENTS & GIGS", {
            leaf("BUY NEW", "career.gear.buy"),
        }),
        leaf("BAND LOG", "career.log"),
    };
}
constexpr const char* kBandPrefix = "band:";
constexpr const char* kSelectBand = "career.select";
constexpr const char* kNewBand = "career.new_band";
bool isBandNode(const Node& n) { return n.id.rfind(kBandPrefix, 0) == 0; }

// Select a band's column: the saved bands (oldest first), then CREATE NEW BAND.
std::vector<Node> bandListKids(const std::vector<CareerBand>& bands) {
    // CREATE NEW BAND first, then the bands (sorted by name by refreshBands).
    std::vector<Node> kids;
    kids.push_back(leaf("CREATE NEW BAND", kNewBand));
    for (const CareerBand& b : bands) kids.push_back({b.name, kBandPrefix + b.id, bandMenuKids(), 0});
    return kids;
}

Node buildTree() {
    Node select = branch("SELECT A BAND", bandListKids({}));
    select.id = kSelectBand;
    return branch("THE JAM!", {
        branch("CAREER", {
            select,
            leaf("CREATE A NEW BAND", kNewBand),
        }),
        branch("QUICKPLAY", {
            leaf("SINGLE PLAYER", "quickplay.single"),
            leaf("BAND PLAY", "quickplay.band"),
        }),
        branch("ONLINE", {
            leaf("FIND A BAND", "online.find"),
            leaf("SCOREBOARDS", "online.scores"),
        }),
        branch("GAMEPADS", {
            leaf("CONFIGURE GAMEPADS", "pads.configure"),
            leaf("TEST GAMEPADS", "pads.test"),
        }),
        branch("OPTIONS", {
            leaf("LAG CALIBRATION", "options.lag"),
            leaf("GRAPHICS", "options.graphics"),
            leaf("VOLUME MIX", "options.volume"),
            leaf("MANAGE BANDS", "options.bands"),
            leaf("MANAGE CHARACTERS", "options.characters"),
            leaf("MANAGE SONGS", "options.songs"),
        }),
    });
}

// ---------------------------------------------------------------- "coming soon"

// The page of an entry this wave does not build yet: a panel over the menu.
class ComingSoon : public Screen {
public:
    ComingSoon(std::string title, std::string path, std::string note)
        : title_(std::move(title)), path_(std::move(path)), note_(std::move(note)) {}
    void update(App& app, float dt) override {
        t_ += dt;
        // a click anywhere closes the page (as BACK)
        if (app.top() == this && app.pointer().clicked && !closing_) closing_ = true, sfx(Sfx::Back);
        show_ = approach(show_, closing_ ? 0.f : 1.f, dt, 0.06f);
        if (closing_ && show_ < 0.02f) done_ = true;
    }
    void onAction(App&, Action a) override {
        if ((a == Action::Back || a == Action::Confirm) && !closing_) closing_ = true, sfx(Sfx::Back);
    }
    void draw(App& app, Gfx& g) override {
        Fonts& f = fonts();
        float e = easeOutCubic(show_);
        g.rect(0, 0, g.canvasW(), g.canvasH(), Color(0, 0, 0, 0.5f * e));
        float w = 900, h = 420, x = (g.canvasW() - w) * 0.5f, y = 330 + (1 - e) * 60;
        g.glow(x, y, w, h, 18, 60, kOrange.alpha(0.25f * e));
        g.roundRect(x, y, w, h, 18, Color(0.075f, 0.07f, 0.065f, 0.97f * e));
        g.rect(x, y, w, 10, kCreamBar.alpha(e));
        g.rect(x, y + h - 10, w, 10, kCreamBar.alpha(e));
        TextStyle st;
        st.size = 26, st.tracking = 0.08f, st.color = kOrange.alpha(e);
        f.bold.draw(g, path_, x + 50, y + 50, st);
        st.size = 70, st.tracking = 0.02f, st.color = kCream.alpha(e);
        f.title.draw(g, title_, x + 50, y + 86, st);
        st.size = 34, st.color = kOrange.alpha(e * (0.75f + 0.25f * std::sin(t_ * 3)));
        f.icons.draw(g, f.icon("construction"), x + 50, y + 210, st);
        st.size = 32, st.tracking = 0, st.color = Color(0.85f, 0.82f, 0.77f, e);
        f.body.draw(g, note_, x + 100, y + 212, st);
        (void)app;
    }
    std::vector<LegendItem> legend() const override { return {{Action::Back, "BACK"}}; }
    bool finished() const override { return done_; }

private:
    std::string title_, path_, note_;
    float t_ = 0, show_ = 0;
    bool closing_ = false, done_ = false;
};

// ---------------------------------------------------------------- the menu

constexpr float kColW = 520;     // column width
constexpr float kColPitch = 580; // distance between columns
constexpr float kRowsH = 600;    // the height the rows of a column may take
constexpr float kMenuX = 110;    // the root column's left edge
constexpr float kMenuY = 330;    // first row's top

class MainMenu : public Screen {
public:
    explicit MainMenu(App& app) : root_(buildTree()) {
        bg_ = Background::create(app);
        news_ = NewsWidget::create(app);
        music_ = MusicWidget::create(app);
        band_ = BandPanel::create(app);
        music_->onGoToQuickplay = [this, &app](const std::string& key) { goToQuickplay(app, key); };
        logo_ = app.gfx().loadImage(app.resDir() + "/logo/gd00_logo.png");
        Background* bg = bg_.get();
        app.drawBackground = [bg](Gfx& g) { bg->draw(g); };
        path_.push_back(&root_);
    }
    ~MainMenu() override {}

    // ------------------------------------------------------------ actions

    void onAction(App& app, Action a) override {
        Node* n = path_.back();
        int count = int(n->kids.size());
        switch (a) {
            case Action::Up: move(-1, count); break;
            case Action::Down: move(+1, count); break;
            case Action::Confirm:
            case Action::Start:
            case Action::Right: enter(app); break;
            case Action::Back:
            case Action::Left:
                if (path_.size() > 1) {
                    path_.pop_back();
                    kick_ = -1;
                    sfx(Sfx::Back);
                } else if (a == Action::Back) {
                    app.rootBack();
                }
                break;
            case Action::Gamepads: {  // yellow: straight to the Gamepads menu
                path_.resize(1);
                for (size_t i = 0; i < root_.kids.size(); ++i)
                    if (root_.kids[i].label == "GAMEPADS") root_.sel = int(i);
                enter(app);
                break;
            }
            case Action::Orange: music_->togglePlay(), sfx(Sfx::Select); break;
            case Action::Blue: music_->next(), sfx(Sfx::Down); break;
            default: break;
        }
    }

    void move(int d, int count) {
        if (count == 0) return;
        Node* n = path_.back();
        n->sel = (n->sel + d + count) % count;
        tick_ = 1;
        sfx(d < 0 ? Sfx::Up : Sfx::Down);
    }

    void enter(App& app) {
        Node* n = path_.back();
        if (n->kids.empty()) return;
        Node& k = n->kids[size_t(n->sel)];
        if (k.id == kSelectBand) refreshBands(app, k, career().band ? career().band->id : std::string());
        if (isBandNode(k)) chooseBand(k);
        if (!k.kids.empty()) {
            path_.push_back(&k);
            kick_ = +1;
            sfx(Sfx::Select);
            return;
        }
        open(app, k);
    }

    std::string breadcrumb(const Node* last) const {
        std::string s;
        for (size_t i = 1; i < path_.size(); ++i) s += path_[i]->label + "  \xE2\x80\xBA  ";  // ›
        return s + (last ? last->label : "");
    }

    // ------------------------------------------------------------ career bands

    // Reads the bands folder into Select a band's column; `selectId` keeps
    // that band selected. Only while no band level is on path_ (the band
    // nodes are rebuilt).
    void refreshBands(App& app, Node& select, const std::string& selectId) {
        bands_ = loadBands(bandsDir(app.saveDir()));
        std::stable_sort(bands_.begin(), bands_.end(), [](const CareerBand& a, const CareerBand& b) {
            auto lower = [](std::string s) {
                for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
                return s;
            };
            return lower(a.name) < lower(b.name);
        });
        select.kids = bandListKids(bands_);
        select.sel = 0;
        for (size_t i = 0; i < bands_.size(); ++i)
            if (bands_[i].id == selectId) select.sel = int(i) + 1;  // after CREATE NEW BAND
    }

    // Entering a band's menu: that band is the career context.
    void chooseBand(const Node& k) {
        const std::string id = k.id.substr(std::string(kBandPrefix).size());
        for (const CareerBand& b : bands_)
            if (b.id == id) career().band = b;
    }

    bool inBand() const {
        for (const Node* n : path_)
            if (isBandNode(*n)) return true;
        return false;
    }

    // CREATE NEW BAND: name it (the text entry dialog), save it, open its menu.
    void newBand(App& app) {
        sfx(Sfx::Select);
        TextEntryOptions o;
        o.title = "NAME YOUR BAND";
        o.subtitle = "Every legend starts with a name.";
        o.placeholder = "The band's name";
        o.okLabel = "CREATE";
        o.maxLength = 24;
        o.onOk = [this](App& a, const std::string& name) { createAndEnter(a, name); };
        app.push(makeTextEntryScreen(app, std::move(o)));
    }

    void createAndEnter(App& app, const std::string& name) {
        CareerBand b;
        std::string err;
        if (!createBand(bandsDir(app.saveDir()), name, b, &err)) {
            SDL_Log("gd00: can't create the band: %s", err.c_str());
            sfx(Sfx::Bug);
            app.push(std::make_unique<ComingSoon>("CAN'T SAVE THE BAND", "CAREER", err));
            return;
        }
        // Career > Select a band > the new band
        Node* careerNode = nullptr;
        for (size_t i = 0; i < root_.kids.size(); ++i)
            if (root_.kids[i].label == "CAREER") careerNode = &root_.kids[i], root_.sel = int(i);
        if (!careerNode) return;
        Node* select = nullptr;
        for (size_t i = 0; i < careerNode->kids.size(); ++i)
            if (careerNode->kids[i].id == kSelectBand) select = &careerNode->kids[i], careerNode->sel = int(i);
        if (!select) return;
        path_ = {&root_, careerNode, select};
        refreshBands(app, *select, b.id);
        Node& k = select->kids[size_t(select->sel)];
        chooseBand(k);
        path_.push_back(&k);
        kick_ = +1;
        sfx(Sfx::Important);
    }

    void open(App& app, const Node& k) {
        if (k.id == kNewBand) {
            newBand(app);
            return;
        }
        if (k.id == "options.graphics") {
            sfx(Sfx::Important);  // a big screen
            app.push(makeEnhancedScreen(app));
            return;
        }
        if (k.id == "options.volume") {
            sfx(Sfx::Select);
            app.push(makeVolumeMixScreen(app));
            return;
        }
        if (k.id == "quickplay.single") {
            openQuickplay(app, "");
            return;
        }
        if (k.id == "pads.configure" || k.id == "pads.test") {
            sfx(Sfx::Important);
            app.push(makeGamepadsScreen(app, k.id == "pads.test"));
            return;
        }
        sfx(Sfx::Select);
        app.push(std::make_unique<ComingSoon>(k.label, breadcrumb(nullptr),
                                              "Coming in a later wave of The Jam!"));
    }

    // Quickplay's song list (ui/song_list.cpp); a song picked goes to the play setup.
    void openQuickplay(App& app, const std::string& selectKey) {
        sfx(Sfx::Important);
        SongListOptions o;
        o.title = "QUICKPLAY";
        o.selectKey = selectKey;
        o.onPick = [](App& a, const SongInfo& s) { a.push(makePlaySetupScreen(a, s)); };
        app.push(makeSongListScreen(app, std::move(o)));
    }

    // The jukebox's "Go to Quickplay!": the list with that song selected.
    void goToQuickplay(App& app, const std::string& key) { openQuickplay(app, key); }

    // ------------------------------------------------------------ update

    void update(App& app, float dt) override {
        t_ += dt;
        intro_ = std::min(1.f, intro_ + dt / 1.4f);
        bg_->update(app, dt);
        // camera: the active column takes exactly the place of the one that
        // opened it (owner 12-16); the parent slides off to the left
        float depth = float(path_.size() - 1);
        float camTarget = depth * kColPitch;
        cam_ = approach(cam_, camTarget, dt, 0.07f);
        tick_ = approach(tick_, 0, dt, 0.05f);
        kick_ = approach(kick_, 0, dt, 0.09f);
        // the selection bar of each visible level
        for (size_t lv = 0; lv < path_.size(); ++lv) {
            if (barY_.size() <= lv) barY_.push_back(float(path_[lv]->sel));
            barY_[lv] = approach(barY_[lv], float(path_[lv]->sel), dt, 0.035f);
        }
        barY_.resize(path_.size());
        for (auto& r : rowAnim_) r = approach(r, 0, dt, 0.08f);
        // The mouse belongs to the screen on top: under a panel (the Enhanced
        // menu, a coming-soon page) the menu and its widgets ignore it.
        const bool front = app.top() == this;
        if (front) pointer(app);
        float W = app.gfx().canvasW(), H = app.gfx().canvasH();
        newsRect_ = {W - 720, 330, 640, 420};
        musicRect_ = {W - 720, H - 300, 640, 200};
        float wIn = easeOutCubic(clampf((intro_ - 0.35f) / 0.65f, 0, 1));
        newsRect_.x += (1 - wIn) * 120;
        musicRect_.x += (1 - wIn) * 120;
        // A band chosen: News & Updates scrolls away to the right and the band's
        // card comes in its place; back out of the band, the other way round
        // (the camera's glide, then an ease on each half).
        const bool band = inBand();
        if (!band && career().band) career().band.reset();
        bandShow_ = approach(bandShow_, band ? 1.f : 0.f, dt, 0.07f);
        const float off = W - newsRect_.x + 80;
        bandRect_ = newsRect_;
        newsRect_.x += easeInOutCubic(clampf(bandShow_ / 0.55f, 0, 1)) * off;
        bandRect_.x += (1 - easeOutCubic(clampf((bandShow_ - 0.45f) / 0.55f, 0, 1))) * off;
        const Rect away{-100000, -100000, 0, 0};  // no hover, no clicks
        news_->update(app, dt, front && bandShow_ < 0.3f ? newsRect_ : away);
        band_->update(app, dt, front && bandShow_ > 0.7f ? bandRect_ : away, career().band ? &*career().band : nullptr);
        music_->update(app, dt, front ? musicRect_ : away);
    }

    void prepare(App& app) override {
        bg_->prepare(app);
        music_->prepare(app);
    }

    // Mouse: hover selects the row under the pointer (hit-tested through the
    // 3D tilt), a click confirms it; clicking a parent column goes back.
    void pointer(App& app) {
        const Pointer& p = app.pointer();
        if (!p.visible || (!p.moved && !p.clicked)) return;
        Vec2 m{p.x, p.y};
        Mat4 t = tilt(app.gfx());
        int active = int(path_.size()) - 1;
        for (int lv = std::max(0, active - 1); lv <= active; ++lv) {
            Node* n = path_[size_t(lv)];
            float cx = colX(lv) - (1 - easeOutCubic(clampf(intro_ / 0.9f, 0, 1))) * 700;  // as drawn
            int count = int(n->kids.size());
            for (size_t i = 0; i < n->kids.size(); ++i) {
                float y = rowY(int(i), count), h = rowH(count);
                Vec2 a = projectPoint(t, cx, y), b = projectPoint(t, cx + kColW, y);
                Vec2 c = projectPoint(t, cx + kColW, y + h), d = projectPoint(t, cx, y + h);
                if (!pointInQuad(m, a, b, c, d)) continue;
                if (lv < active) {
                    if (p.clicked) {
                        sfx(Sfx::Back);
                        while (int(path_.size()) - 1 > lv) path_.pop_back();
                        n->sel = int(i);
                        kick_ = -1;
                    }
                    return;
                }
                if (n->sel != int(i)) {
                    sfx(int(i) < n->sel ? Sfx::Up : Sfx::Down);  // hovering an option (owner 12-16)
                    n->sel = int(i);
                    tick_ = 1;
                }
                if (p.clicked) enter(app);
                return;
            }
        }
    }

    float colX(int level) const { return kMenuX + float(level) * kColPitch - cam_; }
    // Long columns get shorter rows so every entry stays on screen.
    static float pitch(int count) { return std::min(86.f, kRowsH / float(std::max(1, count))); }
    static float rowH(int count) { return pitch(count) - 10; }
    float rowY(int i, int count) const { return kMenuY + float(i) * pitch(count); }

    // The whole menu leans back to the right (Rock Band style), with a slow sway.
    Mat4 tilt(const Gfx&) const {
        float sway = std::sin(t_ * 0.45f) * 0.012f;
        float yaw = -0.30f + sway + kick_ * 0.05f;
        float pitch = 0.06f + std::sin(t_ * 0.31f) * 0.008f;
        return tiltTransform(kMenuX, 560, yaw, pitch, 1500);
    }

    // ------------------------------------------------------------ draw

    void draw(App& app, Gfx& g) override {
        float W = g.canvasW(), H = g.canvasH();
        // the cover wall stays very dim; floor shadow + gradients so the menu reads over it
        g.rect(0, 0, W, H, Color(0, 0, 0, 0.28f));
        g.rectGradientH(0, 0, W * 0.55f, H, Color(0, 0, 0, 0.62f), Color(0, 0, 0, 0));
        g.rectGradient(0, H - 260, W, 260, Color(0, 0, 0, 0), Color(0, 0, 0, 0.7f));
        g.rectGradient(0, 0, W, 260, Color(0, 0, 0, 0.55f), Color(0, 0, 0, 0));

        drawLogo(g);
        drawMenu(app, g);

        float wIn = easeOutCubic(clampf((intro_ - 0.35f) / 0.65f, 0, 1));
        if (newsRect_.x < W) news_->draw(g, newsRect_, wIn);
        if (bandRect_.x < W) band_->draw(g, bandRect_, wIn);
        music_->draw(g, musicRect_, wIn);
    }

    // 0..1: two quick bumps (0.6 then 0.35 high) every 7 s; 0 before t = 0.
    static float logoBeat(float t) {
        if (t < 0) return 0;
        const float p = std::fmod(t, 7.f);
        auto bump = [](float x, float len) { return x > 0 && x < len ? std::sin(3.14159f * x / len) : 0.f; };
        const float b = bump(p, 0.22f) + 0.6f * bump(p - 0.3f, 0.26f);
        return b * b;
    }

    void drawLogo(Gfx& g) {
        if (!logo_.valid()) return;
        float e = clampf(intro_ / 0.6f, 0, 1);
        // a drop-in with a little overshoot, then a slow breath on the glow
        float s = 1 + (1 - easeOutCubic(e)) * 0.35f - std::sin(e * 3.14159f) * 0.04f;
        float w = 620 * s, h = 248 * s;
        float cx = g.canvasW() - 400, cy = 150;
        float breath = 0.5f + 0.5f * std::sin(t_ * 1.6f);
        // Every few seconds a small double beat (a kick and its echo), once the intro has settled.
        const float beat = logoBeat(t_ - 1.5f);
        w *= 1 + 0.045f * beat, h *= 1 + 0.045f * beat;
        g.glow(cx - w * 0.36f, cy - h * 0.18f, w * 0.72f, h * 0.36f, 40, 90,
               kOrange.alpha((0.10f + 0.08f * breath + 0.22f * beat) * e), 1.f);
        g.image(logo_, cx - w * 0.5f, cy - h * 0.5f, w, h, Color(1, 1, 1, e));
    }

    void drawMenu(App& app, Gfx& g) {
        Fonts& f = fonts();
        Mat4 t = tilt(g);
        g.setTransform(t);
        int active = int(path_.size()) - 1;
        float menuIn = easeOutCubic(clampf(intro_ / 0.9f, 0, 1));

        for (int lv = std::max(0, active - 1); lv <= active; ++lv) {
            Node* n = path_[size_t(lv)];
            bool isActive = lv == active;
            float x = colX(lv) - (1 - menuIn) * 700;
            float dim = isActive ? 1.f : 0.45f;
            int count = int(n->kids.size());
            float kRowH = rowH(count);
            float top = rowY(0, count), bottom = rowY(count - 1, count) + kRowH;

            // column card with the GH-style cream bars
            g.roundRect(x - 26, top - 92, kColW + 52, bottom - top + 132, 14,
                        Color(0.05f, 0.046f, 0.042f, 0.78f * menuIn));
            g.rect(x - 26, top - 92, kColW + 52, 9, kCreamBar.alpha(0.95f * dim * menuIn));
            g.rect(x - 26, bottom + 31, kColW + 52, 9, kCreamBar.alpha(0.95f * dim * menuIn));
            TextStyle hs;
            hs.size = 26, hs.tracking = 0.12f, hs.color = kOrange.alpha(dim * menuIn);
            f.bold.draw(g, lv == 0 ? "MAIN MENU" : n->label, x, top - 60, hs);

            // the selection bar (glides between rows)
            float by = kMenuY + barY_[size_t(lv)] * pitch(count);
            float pulse = 0.5f + 0.5f * std::sin(t_ * 4.2f);
            if (isActive) {
                g.glow(x - 10, by, kColW + 20, kRowH, 10, 26 + 8 * pulse, kOrange.alpha(0.55f * menuIn));
                g.rectGradientH(x - 10, by, kColW + 20, kRowH, kOrange.alpha(menuIn), kOrangeHi.alpha(0.85f * menuIn));
                // a shimmer sweeping over the bar every few seconds
                float sw = std::fmod(t_ * 0.55f, 2.2f) - 0.3f;
                if (sw > 0 && sw < 1) {
                    g.setAdditive(true);
                    float sx = x - 10 + sw * (kColW - 100);
                    g.rectGradientH(sx, by, 50, kRowH, Color(1, 1, 1, 0), Color(1, 1, 1, 0.22f));
                    g.rectGradientH(sx + 50, by, 50, kRowH, Color(1, 1, 1, 0.22f), Color(1, 1, 1, 0));
                    g.setAdditive(false);
                }
            } else {
                g.roundRect(x - 10, by, kColW + 20, kRowH, 8, Color::hex(0x5a4a3a, 0.8f * menuIn));
            }

            for (int i = 0; i < count; ++i) {
                const Node& k = n->kids[size_t(i)];
                bool sel = i == n->sel;
                // rows arrive one after the other when a column opens
                float y = rowY(i, count);
                float stagger = isActive ? clampf(kick_ > 0 ? 1 - kick_ * (1 + i * 0.25f) : 1, 0, 1) : 1;
                float rowIn = clampf((menuIn - i * 0.06f) / (1 - 0.3f), 0, 1) * stagger;
                float slide = (1 - easeOutCubic(rowIn)) * 140 + (sel && isActive ? 18 + tick_ * 10 : 0);
                TextStyle st;
                st.size = 54 * std::min(1.f, kRowH / 70.f), st.tracking = 0.01f, st.align = kLeft | kMiddle;
                float room = kColW - 40 - (k.kids.empty() ? 0 : 50) - (sel && isActive ? 28 : 0);
                float tw = f.title.measure(k.label, st.size, st.tracking);
                if (tw > room) st.size *= room / tw;
                Color c = sel && isActive ? kInk : sel ? kCream : Color(0.80f, 0.77f, 0.72f, 1);
                st.color = c.alpha(c.a * dim * rowIn);
                f.title.draw(g, k.label, x + 14 + slide, y + kRowH * 0.5f + 2, st);
                if (!k.kids.empty()) {
                    TextStyle ic = st;
                    ic.size = 50 * std::min(1.f, kRowH / 70.f), ic.align = kRight | kMiddle;
                    float nudge = sel && isActive ? std::sin(t_ * 5) * 4 : 0;
                    f.icons.draw(g, f.icon("chevron_right"), x + kColW - 4 + nudge, y + kRowH * 0.5f + 2, ic);
                }
            }
        }
        g.resetTransform();

        // breadcrumb under the logo line, above the menu
        if (active > 0) {
            TextStyle bs;
            bs.size = 28, bs.tracking = 0.08f, bs.color = Color(0.85f, 0.82f, 0.77f, 0.8f);
            std::string crumb;
            for (int lv = 1; lv <= active; ++lv) crumb += (lv > 1 ? "  \xE2\x80\xBA  " : "") + path_[size_t(lv)]->label;
            f.bold.draw(g, crumb, kMenuX, 150, bs);
        }
        (void)app;
    }

    std::vector<LegendItem> legend() const override {
        return {{Action::Confirm, "SELECT"},
                {Action::Back, path_.size() > 1 ? "BACK" : "QUIT"},
                {Action::Gamepads, "GAMEPADS"},
                {Action::Blue, "NEXT SONG"},
                {Action::Orange, "PLAY / PAUSE"}};
    }

    bool opaque() const override { return true; }

private:
    Node root_;
    std::vector<Node*> path_;
    std::vector<float> barY_;
    std::vector<float> rowAnim_;
    float t_ = 0, intro_ = 0, cam_ = 0, tick_ = 0, kick_ = 0;
    std::unique_ptr<Background> bg_;
    std::unique_ptr<NewsWidget> news_;
    std::unique_ptr<MusicWidget> music_;
    std::unique_ptr<BandPanel> band_;
    std::vector<CareerBand> bands_;
    float bandShow_ = 0;
    Rect newsRect_, musicRect_, bandRect_;
    Image logo_;
};

SelfTest tTree("main menu: the owner's option tree", [] {
    Node r = buildTree();
    auto find = [](const Node& n, const char* label) -> const Node* {
        for (const auto& k : n.kids)
            if (k.label == label) return &k;
        return nullptr;
    };
    const Node* careerNode = find(r, "CAREER");
    const Node* select = careerNode ? find(*careerNode, "SELECT A BAND") : nullptr;
    // Select a band: CREATE NEW BAND, then the saved bands; each band opens its menu
    CareerBand b;
    b.id = "the-jam", b.name = "The Jam";
    Node band{b.name, "band:the-jam", bandMenuKids(), 0};
    std::vector<Node> list = bandListKids({b});
    const Node* manage = find(band, "MANAGE BAND");
    const Node* hire = manage ? find(*manage, "HIRE A ROCKSTAR") : nullptr;
    const Node* options = find(r, "OPTIONS");
    return r.kids.size() == 5 && select && select->id == kSelectBand && select->kids.size() == 1 &&
           select->kids[0].id == kNewBand && list.size() == 2 && isBandNode(list[1]) && list[1].kids.size() == 9 &&
           list[0].id == kNewBand && band.kids.size() == 9 && hire && hire->kids.size() == 2 && options &&
           options->kids.size() == 6 && find(*options, "GRAPHICS");
});

}  // namespace

std::unique_ptr<Screen> makeMainMenu(App& app) {
    sfxStart(app.resDir());  // the sound pack (res/audio_effects)
    onShutdown([] { sfxStop(); });
    return std::make_unique<MainMenu>(app);
}

}  // namespace gd00
