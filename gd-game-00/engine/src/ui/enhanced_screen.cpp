// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Options > Graphics: the Enhanced menu, an overlay over the main menu.
//
// The rows come from the settings table (settings/settings.h): its sections
// (MODES, CONTROLS, PERFORMANCE & GRAPHICS) are non-selectable headers; Modes
// are buttons that apply a preset; checks are pill toggles; choices step with
// Left / Right and open a dropdown on Confirm (choices not built yet are greyed
// and cannot be picked); sliders (VOLUME MIX) are bars set with Left / Right
// or a click / drag, applied at once (not part of the APPLY draft). The
// selected option's help shows in the right pane.
// "Audio / Video Calibration" opens a small "coming soon" panel for now.
//
// Input: Up/Down (and the wheel) move, Left/Right change, Confirm selects /
// toggles / applies, Back closes (the dropdown first), Blue restores the
// option's default. Mouse: hover selects, click acts, click on the arrows
// steps, a click outside the panel closes it, right click is Back (App).
// The selected row is remembered between openings.
//
// Dev aid: GD00_ENHANCED_DEMO=dropdown | calib | bottom | mode | restart
// opens the screen in that state (for screenshots; mode / restart change and
// save settings).
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "audio/sfx.h"
#include "app/app.h"
#include "render/font.h"
#include "settings/settings.h"
#include "ui/volume_slider.h"
#include "ui/widgets.h"

namespace gd00 {
namespace {

constexpr unsigned kOrange = 0xf27a1a;
constexpr unsigned kCream = 0xf2f0ea;
const Color kPanel(0.075f, 0.07f, 0.065f, 0.985f);

constexpr float kRowH = 58, kRowGap = 6, kHeaderH = 64, kHeaderGap = 4;
constexpr float kValueW = 330;   // the choice's "‹ value ›" area
constexpr float kArrowW = 46;    // one arrow's hit box
constexpr float kDdRowH = 50;

// The row the menu remembers between openings (an option key).
std::string g_lastKey;

// The value at the first opening: options that apply on restart compare to it.
std::string g_startGraphics, g_startAudio;
bool g_startCaptured = false;

bool needsRestart(const std::string& key) { return key == "graphics_backend" || key == "audio_backend"; }

// Decorative icons for the button rows (Material Icons names).
std::string rowIcon(const std::string& key) {
    if (key == "mode_potato") return "eco";
    if (key == "mode_steam_deck") return "sports_esports";
    if (key == "mode_comfort") return "weekend";
    if (key == "mode_comfort_plus") return "star";
    if (key == "mode_max_hd") return "hd";
    if (key == "mode_max_4k") return "4k";
    if (key == "mode_good_old_days") return "camera_roll";
    if (key == "calibrate") return "tune";
    return "";
}

std::vector<std::string> wrapText(Font& f, const std::string& text, float size, float maxW) {
    std::vector<std::string> lines;
    std::string line, word;
    auto flushWord = [&] {
        if (word.empty()) return;
        std::string cand = line.empty() ? word : line + " " + word;
        if (!line.empty() && f.measure(cand, size) > maxW) {
            lines.push_back(line);
            line = word;
        } else {
            line = cand;
        }
        word.clear();
    };
    for (char c : text) {
        if (c == ' ') flushWord();
        else if (c == '\n') flushWord(), lines.push_back(line), line.clear();
        else word += c;
    }
    flushWord();
    if (!line.empty()) lines.push_back(line);
    return lines;
}

const Choice* findChoice(const Option& o, const std::string& id) {
    for (const auto& c : o.choices)
        if (c.id == id) return &c;
    return nullptr;
}

class EnhancedScreen : public Screen {
public:
    explicit EnhancedScreen(App& app) {
        if (!g_startCaptured) {
            g_startCaptured = true;
            g_startGraphics = settings().get("graphics_backend");
            g_startAudio = settings().get("audio_backend");
        }
        // Changes go to a draft; APPLY (orange) makes them real (owner 12-16).
        draft_ = settings();
        draft_.detach();
        float y = 0;
        const auto& opts = draft_.options();
        for (size_t i = 0; i < opts.size(); ++i) {
            Row r;
            r.opt = int(i);
            r.header = opts[i].kind == OptKind::Section;
            if (r.header && i > 0) y += 18;  // air before a section
            r.y = y;
            r.h = r.header ? kHeaderH : kRowH;
            y += r.h + (r.header ? kHeaderGap : kRowGap);
            rows_.push_back(r);
        }
        contentH_ = y + 24;  // room for the last row's glow
        sel_ = firstSelectable();
        for (size_t i = 0; i < rows_.size(); ++i)
            if (!rows_[i].header && opt(int(i)).key == g_lastKey) sel_ = int(i);
        for (auto& r : rows_) r.knob = r.header ? 0.f : (draft_.on(optOf(r).key) ? 1.f : 0.f);
        rows_[size_t(sel_)].hl = 0.6f;
        jumpScroll_ = true;

        if (const char* demo = SDL_getenv("GD00_ENHANCED_DEMO")) {
            demo_ = demo;
            if (demo_ == "dropdown") selectKey("ai_upscaling");
            else if (demo_ == "bottom") selectKey("light_dust");
            else if (demo_ == "calib") selectKey("calibrate");
            else if (demo_ == "volume") selectKey("vol_master");
            else if (demo_ == "restart") selectKey("graphics_backend"), draft_.step("graphics_backend", 1);
        }
        (void)app;
    }

    // ---------------------------------------------------------------- update

    void update(App& app, float dt) override {
        t_ += dt;
        anim_ = closing_ ? std::max(0.f, anim_ - dt / 0.22f) : std::min(1.f, anim_ + dt / 0.32f);
        if (closing_) return;

        if (!demo_.empty() && t_ > 0.45f && !demoDone_) {
            demoDone_ = true;
            if (demo_ == "dropdown") openDropdown();
            else if (demo_ == "calib") calib_ = true;
            else if (demo_ == "mode") selectKey("mode_comfort_plus"), activate(app);
        }

        L_ = layout(app.gfx());
        handlePointer(app);

        // Selection highlight, knobs, flashes.
        for (size_t i = 0; i < rows_.size(); ++i) {
            Row& r = rows_[i];
            if (r.header) continue;
            r.hl = approach(r.hl, int(i) == sel_ ? 1.f : 0.f, dt, 0.045f);
            r.knob = approach(r.knob, draft_.on(optOf(r).key) ? 1.f : 0.f, dt, 0.04f);
            r.flash = std::max(0.f, r.flash - dt / 0.7f);
            r.shake = std::max(0.f, r.shake - dt / 0.35f);
        }
        panelFlash_ = std::max(0.f, panelFlash_ - dt / 0.6f);
        toastT_ = std::max(0.f, toastT_ - dt);
        if (toastT_ <= 0) discardWarned_ = false;
        applyFlash_ = std::max(0.f, applyFlash_ - dt * 2.5f);
        ddAnim_ = approach(ddAnim_, dd_ ? 1.f : 0.f, dt, 0.035f);
        calibAnim_ = approach(calibAnim_, calib_ ? 1.f : 0.f, dt, 0.045f);

        // Keep the selection visible (keyboard / pad moves only).
        if (ensureVisible_ || jumpScroll_) {
            const Row& r = rows_[size_t(sel_)];
            float top = r.y, bottom = r.y + r.h;
            if (sel_ == firstSelectable()) top = 0;
            else if (sel_ > 0 && rows_[size_t(sel_) - 1].header) top = rows_[size_t(sel_) - 1].y;
            const float margin = 28;
            if (top - margin < scrollTarget_) scrollTarget_ = top - margin;
            if (bottom + margin > scrollTarget_ + L_.lh) scrollTarget_ = bottom + margin - L_.lh;
            scrollTarget_ = clampf(scrollTarget_, 0, maxScroll());
            if (jumpScroll_) scroll_ = scrollTarget_;
            ensureVisible_ = jumpScroll_ = false;
        }
        scrollTarget_ = clampf(scrollTarget_, 0, maxScroll());
        scroll_ = approach(scroll_, scrollTarget_, dt, 0.05f);
        if (std::fabs(scroll_ - scrollTarget_) < 0.2f) scroll_ = scrollTarget_;
    }

    void onAction(App& app, Action a) override {
        if (closing_ || anim_ < 0.15f) return;
        if (calib_) {
            if (a == Action::Confirm || a == Action::Back) calib_ = false, sfx(Sfx::Back);
            return;
        }
        if (dd_) {
            const Option& o = opt(sel_);
            int n = int(o.choices.size());
            if (a == Action::Up || a == Action::Down) {
                int d = a == Action::Down ? 1 : -1;
                for (int k = 1; k <= n; ++k) {
                    int i = ((ddFocus_ + d * k) % n + n) % n;
                    if (o.choices[size_t(i)].built) {
                        ddFocus_ = i;
                        sfx(d < 0 ? Sfx::Up : Sfx::Down);
                        break;
                    }
                }
            } else if (a == Action::Confirm) {
                pickDropdown(ddFocus_);
            } else if (a == Action::Back) {
                dd_ = false;
                sfx(Sfx::Back);
            }
            return;
        }
        switch (a) {
            case Action::Up: move(-1); break;
            case Action::Down: move(1); break;
            case Action::Left:
            case Action::Right: change(a == Action::Right ? 1 : -1); break;
            case Action::Confirm: activate(app); break;
            case Action::Back: requestClose(); break;
            case Action::Blue: restoreDefault(); break;
            case Action::Orange: apply(); break;
            default: break;
        }
    }

    bool finished() const override { return closing_ && anim_ <= 0.f; }

    std::vector<LegendItem> legend() const override {
        if (calib_) return {{Action::Confirm, "OK"}, {Action::Back, "BACK"}};
        if (dd_) return {{Action::Confirm, "CHOOSE"}, {Action::Back, "CLOSE"}};
        const Option& o = opt(sel_);
        std::vector<LegendItem> l;
        switch (o.kind) {
            case OptKind::Check: l.push_back({Action::Confirm, "TOGGLE"}); break;
            case OptKind::Choice: l.push_back({Action::Confirm, "SELECT"}); break;
            case OptKind::Slider: break;  // Left / Right
            case OptKind::Button: l.push_back({Action::Confirm, o.key == "calibrate" ? "OPEN" : "CHOOSE"}); break;
            default: break;
        }
        l.push_back({Action::Back, "BACK"});
        if (o.kind == OptKind::Check || o.kind == OptKind::Choice || o.kind == OptKind::Slider)
            l.push_back({Action::Blue, "DEFAULT"});
        if (dirty()) l.push_back({Action::Orange, "APPLY"});
        return l;
    }

    // ---------------------------------------------------------------- draw

    void draw(App& app, Gfx& g) override {
        L_ = layout(g);
        const float e = easeOutCubic(anim_);
        a_ = e;
        if (a_ <= 0.001f) return;
        Fonts& f = fonts();

        g.rect(0, 0, g.canvasW(), g.canvasH(), Color(0, 0, 0, 0.55f * e));

        const float dy = (1 - e) * 46;
        const float px = L_.px, py = L_.py + dy, pw = L_.pw, ph = L_.ph;
        g.glow(px, py, pw, ph, 18, 60, Color(0, 0, 0, 0.7f * e));
        if (panelFlash_ > 0) g.glow(px, py, pw, ph, 18, 46, Color::hex(kOrange, 0.55f * panelFlash_ * e));
        g.roundRect(px, py, pw, ph, 18, kPanel.alpha(e));
        g.rectGradient(px + 18, py, pw - 36, 150, Color(1, 1, 1, 0.035f * e), Color(1, 1, 1, 0));
        g.roundRectOutline(px, py, pw, ph, 18, 1.5f, Color(1, 1, 1, 0.08f * e));

        // Header.
        g.glow(px + 56, py + 44, 8, 70, 4, 14, Color::hex(kOrange, 0.5f * e));
        g.roundRect(px + 56, py + 44, 8, 70, 4, Color::hex(kOrange, e));
        TextStyle st;
        st.size = 64, st.color = Color::hex(kCream, e), st.align = kLeft | kTop, st.tracking = 0.04f;
        f.title.draw(g, "ENHANCED", px + 84, py + 38, st);
        st = TextStyle{};
        st.size = 27, st.color = Color::hex(kCream, 0.55f * e), st.align = kLeft | kTop;
        f.body.draw(g, "Graphics, sound, controls and performance. Changes take effect when you APPLY them.", px + 86, py + 108, st);
        // Unapplied changes: a pulsing orange badge after the title (the
        // legend shows the orange APPLY); a warm flash when applied.
        const float tw = f.title.measure("ENHANCED", 64, 0.04f);
        if (dirty()) {
            const float pulse = 0.65f + 0.35f * std::sin(t_ * 4.f);
            const std::string b = "UNAPPLIED CHANGES";
            const float bw = f.bold.measure(b, 22, 0.08f) + 28;
            const float bx = px + 84 + tw + 26, by = py + 56;
            g.glow(bx, by, bw, 34, 17, 14, Color::hex(kOrange, 0.35f * pulse * e));
            g.roundRect(bx, by, bw, 34, 17, Color::hex(kOrange, 0.9f * e));
            TextStyle bs;
            bs.size = 22, bs.tracking = 0.08f, bs.align = kCenter | kMiddle, bs.color = Color(0.08f, 0.06f, 0.05f, e);
            f.bold.draw(g, b, bx + bw * 0.5f, by + 18, bs);
        }
        if (applyFlash_ > 0) g.glow(px, py, pw, ph, 18, 40, Color::hex(kOrange, 0.45f * applyFlash_ * e));

        drawToast(g, px + pw - 48, py + 60);

        // List.
        const float lx = L_.lx, ly = L_.ly + dy, lw = L_.lw, lh = L_.lh;
        g.pushClip(lx - 30, ly, lw + 60, lh);
        for (size_t i = 0; i < rows_.size(); ++i) {
            const Row& r = rows_[i];
            float y = ly + r.y - scroll_;
            if (y + r.h < ly - 40 || y > ly + lh + 40) continue;
            if (r.header) drawHeader(g, optOf(r), lx, y, lw - 26);
            else drawRow(app, g, int(i), lx, y, lw - 26);
        }
        g.popClip();
        // Fades at the clipped edges and the scrollbar.
        if (scroll_ > 1) g.rectGradient(lx, ly, lw, 26, kPanel.alpha(e), kPanel.alpha(0));
        if (scroll_ < maxScroll() - 1) g.rectGradient(lx, ly + lh - 26, lw, 26, kPanel.alpha(0), kPanel.alpha(e));
        if (maxScroll() > 0) {
            float tx = lx + lw - 8, th = std::max(60.f, lh * lh / contentH_);
            float ty = ly + (lh - th) * (scroll_ / maxScroll());
            g.roundRect(tx, ly, 6, lh, 3, Color(1, 1, 1, 0.06f * e));
            g.roundRect(tx, ty, 6, th, 3, Color::hex(kCream, 0.4f * e));
        }

        drawHelp(app, g, L_.hx, L_.hy + dy, L_.hw, L_.hh);

        if (ddAnim_ > 0.01f) drawDropdown(g, dy);
        if (calibAnim_ > 0.01f) drawCalib(g);
    }

private:
    struct Row {
        int opt = 0;
        bool header = false;
        float y = 0, h = 0;
        float hl = 0, knob = 0, flash = 0, shake = 0;
    };
    struct Layout {
        float px, py, pw, ph;  // panel
        float lx, ly, lw, lh;  // list
        float hx, hy, hw, hh;  // help pane
    };

    static Layout layout(const Gfx& g) {
        Layout l;
        l.pw = std::min(1400.f, g.canvasW() - 80);
        l.ph = 880;
        l.px = (g.canvasW() - l.pw) * 0.5f;
        l.py = 66;
        l.lx = l.px + 56;
        l.ly = l.py + 168;
        l.lh = l.ph - 168 - 40;
        l.hw = std::max(300.f, l.pw * 0.29f);
        l.hx = l.px + l.pw - 40 - l.hw;
        l.hy = l.ly;
        l.hh = l.lh;
        l.lw = l.hx - 36 - l.lx;
        return l;
    }

    const Option& opt(int row) const { return draft_.options()[size_t(rows_[size_t(row)].opt)]; }
    const Option& optOf(const Row& r) const { return draft_.options()[size_t(r.opt)]; }
    float maxScroll() const { return std::max(0.f, contentH_ - L_.lh); }

    int firstSelectable() const {
        for (size_t i = 0; i < rows_.size(); ++i)
            if (!rows_[i].header) return int(i);
        return 0;
    }
    void setSel(int i) {
        sel_ = i;
        g_lastKey = opt(i).key;
    }
    void selectKey(const std::string& key) {
        for (size_t i = 0; i < rows_.size(); ++i)
            if (!rows_[i].header && opt(int(i)).key == key) setSel(int(i)), jumpScroll_ = true;
    }
    void move(int d) {
        for (int i = sel_ + d; i >= 0 && i < int(rows_.size()); i += d)
            if (!rows_[size_t(i)].header) {
                setSel(i);
                ensureVisible_ = true;
                sfx(d < 0 ? Sfx::Up : Sfx::Down);
                return;
            }
        sfx(Sfx::Oops);  // the end of the list
    }
    bool editable(const Option& o) const { return o.built; }
    void refuse() { rows_[size_t(sel_)].shake = 1, sfx(Sfx::BadChoice); }

    void change(int dir) {
        const Option& o = opt(sel_);
        if (o.kind != OptKind::Check && o.kind != OptKind::Choice && o.kind != OptKind::Slider) return;
        if (!editable(o)) return refuse();
        std::string before = draft_.get(o.key);
        draft_.step(o.key, dir);
        live(o.key);
        if (o.kind != OptKind::Check && draft_.get(o.key) == before) refuse();  // at the end
        else sfx(dir < 0 ? Sfx::Up : Sfx::Down);  // (a volume: heard at the new level)
    }

    // The Volume Mix applies at once (heard while it changes), outside the draft.
    void live(const std::string& key) {
        if (Settings::isVolume(key)) settings().set(key, draft_.get(key));
    }
    void setSlider(int row, int pct) {
        const Option& o = opt(row);
        if (!editable(o)) return;
        const std::string before = draft_.get(o.key);
        draft_.set(o.key, std::to_string(pct));
        live(o.key);
        if (draft_.get(o.key) != before) sfx(pct < std::atoi(before.c_str()) ? Sfx::Up : Sfx::Down);
    }
    float sliderBarX() const { return rowRight() - 20 - kValueW + 10; }
    float sliderBarW() const { return kValueW - 100; }

    void activate(App& app) {
        (void)app;
        const Option& o = opt(sel_);
        if (!editable(o)) return refuse();
        Row& r = rows_[size_t(sel_)];
        switch (o.kind) {
            case OptKind::Check: draft_.step(o.key, 1), sfx(Sfx::Select); break;
            case OptKind::Choice: openDropdown(); break;
            case OptKind::Slider: break;  // Left / Right, or the bar
            case OptKind::Button:
                if (o.key == "calibrate") {
                    calib_ = true;
                    sfx(Sfx::Select);
                } else if (draft_.applyMode(o.key)) {
                    r.flash = 1;
                    panelFlash_ = 1;
                    sfx(Sfx::Confirm2);
                    toast("Mode chosen: " + o.label + ". Press APPLY to use it.");
                }
                break;
            default: break;
        }
    }

    void restoreDefault() {
        const Option& o = opt(sel_);
        if (o.kind != OptKind::Check && o.kind != OptKind::Choice && o.kind != OptKind::Slider) return;
        if (!editable(o)) return refuse();
        const std::string& d = draft_.defaultOf(o.key);
        if (d.empty()) return;
        draft_.set(o.key, d);
        live(o.key);
        rows_[size_t(sel_)].flash = 0.7f;
        sfx(Sfx::Confirm2);
        toast("Default restored: " + o.label);
    }

    void openDropdown() {
        const Option& o = opt(sel_);
        if (o.kind != OptKind::Choice || o.choices.empty()) return;
        dd_ = true;
        sfx(Sfx::Select);
        ddFocus_ = draft_.level(o.key);
        ddAnim_ = 0;
    }
    void pickDropdown(int i) {
        const Option& o = opt(sel_);
        if (i < 0 || i >= int(o.choices.size()) || !o.choices[size_t(i)].built) return;
        draft_.set(o.key, o.choices[size_t(i)].id);
        dd_ = false;
        rows_[size_t(sel_)].flash = 0.5f;
        sfx(Sfx::Select);
    }

    void close() {
        if (!closing_) sfx(Sfx::Back);
        dd_ = calib_ = false;
        closing_ = true;
    }

    // Unapplied changes since the draft was taken (or last applied).
    bool dirty() const { return !draft_.sameValues(settings()); }

    void apply() {
        if (!dirty()) return;
        settings().adopt(draft_);
        sfx(Sfx::Confirm);
        discardWarned_ = false;
        applyFlash_ = 1.f;
        toast("Settings applied");
    }

    // BACK with unapplied changes warns once; BACK again leaves without them.
    void requestClose() {
        if (dirty() && !discardWarned_) {
            discardWarned_ = true;
            sfx(Sfx::Oops);
            toast("Changes not applied: APPLY to keep them, BACK again to discard");
            return;
        }
        close();
    }

    void toast(const std::string& s) {
        toast_ = s;
        toastT_ = 2.6f;
    }

    // ---------------------------------------------------------------- geometry

    float rowScreenY(int i) const { return L_.ly + rows_[size_t(i)].y - scroll_; }
    float rowRight() const { return L_.lx + L_.lw - 26; }

    struct DdBox {
        float x, y, w, h;
    };
    DdBox ddBox() const {
        const Option& o = opt(sel_);
        DdBox b;
        b.w = kValueW + 40;
        b.x = rowRight() - b.w + 10;
        b.h = float(o.choices.size()) * kDdRowH + 16;
        float ry = rowScreenY(sel_);
        b.y = ry + kRowH + 6;
        if (b.y + b.h > L_.py + L_.ph - 16) b.y = ry - 6 - b.h;
        b.y = std::max(b.y, L_.py + 16);
        return b;
    }

    // ---------------------------------------------------------------- pointer

    void handlePointer(App& app) {
        const Pointer& p = app.pointer();
        if (app.top() != this) return;  // the mouse belongs to the screen on top
        if (anim_ < 0.6f) return;       // not the click that opened the screen
        if (!p.visible && !p.touch && !p.clicked) return;
        const bool inPanel = p.x >= L_.px && p.x <= L_.px + L_.pw && p.y >= L_.py && p.y <= L_.py + L_.ph;
        if (calib_) {
            if (p.clicked) calib_ = false;
            return;
        }
        if (dd_) {
            DdBox b = ddBox();
            const Option& o = opt(sel_);
            int hit = -1;
            if (p.x >= b.x && p.x <= b.x + b.w && p.y >= b.y + 8 && p.y < b.y + b.h - 8)
                hit = int((p.y - b.y - 8) / kDdRowH);
            if (hit >= int(o.choices.size())) hit = -1;
            if (hit >= 0 && p.moved && o.choices[size_t(hit)].built && hit != ddFocus_)
                sfx(hit < ddFocus_ ? Sfx::Up : Sfx::Down), ddFocus_ = hit;
            if (p.clicked) {
                if (hit >= 0) pickDropdown(hit);
                else if (!(p.x >= b.x && p.x <= b.x + b.w && p.y >= b.y && p.y <= b.y + b.h)) dd_ = false;
            }
            return;
        }
        // A slider's bar: a press drags it until released.
        if (!p.down) dragRow_ = -1;
        if (dragRow_ >= 0) {
            setSlider(dragRow_, volumeBarPercent(p.x, sliderBarX(), sliderBarW()));
            wasDown_ = p.down;
            return;
        }
        const bool pressed = p.down && !wasDown_;
        wasDown_ = p.down;
        if (p.clicked && !inPanel) return requestClose();
        // The list.
        if (p.x < L_.lx || p.x > rowRight() || p.y < L_.ly || p.y > L_.ly + L_.lh) return;
        int hit = -1;
        for (size_t i = 0; i < rows_.size(); ++i) {
            float y = rowScreenY(int(i));
            if (!rows_[i].header && p.y >= y && p.y <= y + rows_[i].h) hit = int(i);
        }
        if (hit < 0) return;
        if ((p.moved || p.clicked) && hit != sel_) sfx(hit < sel_ ? Sfx::Up : Sfx::Down);  // hovering an option (owner 12-16)
        if (p.moved || p.clicked || pressed) setSel(hit);
        const Option& o = opt(hit);
        if (o.kind == OptKind::Slider && p.x >= sliderBarX() - 20 && p.x <= sliderBarX() + sliderBarW() + 20) {
            if (pressed && editable(o)) dragRow_ = hit, setSlider(hit, volumeBarPercent(p.x, sliderBarX(), sliderBarW()));
            if (p.clicked) {
                if (!editable(o)) return refuse();
                setSlider(hit, volumeBarPercent(p.x, sliderBarX(), sliderBarW()));
            }
            return;
        }
        if (!p.clicked) return;
        if (o.kind == OptKind::Choice) {
            float vx = rowRight() - 20 - kValueW;
            if (p.x >= vx - 6 && p.x <= vx + kArrowW) return change(-1);
            if (p.x >= vx + kValueW - kArrowW && p.x <= vx + kValueW + 20) return change(1);
        }
        activate(app);
    }

    // ---------------------------------------------------------------- drawing

    Color C(unsigned hex, float a = 1) const { return Color::hex(hex, a * a_); }
    Color C(Color c) const { return c.alpha(a_); }

    void drawHeader(Gfx& g, const Option& o, float x, float y, float w) {
        Fonts& f = fonts();
        TextStyle st;
        st.size = 30, st.color = C(kOrange), st.align = kLeft | kMiddle, st.tracking = 0.16f;
        float cy = y + kHeaderH * 0.5f + 4;
        float tw = f.title.draw(g, o.label, x + 4, cy, st);
        g.rectGradientH(x + tw + 24, cy, w - tw - 24, 2, C(kOrange, 0.5f), C(kOrange, 0.f));
    }

    void tag(Gfx& g, float xRight, float cy, const std::string& icon, const std::string& text, Color c) {
        Fonts& f = fonts();
        const float size = 20, h = 30;
        float tw = f.bold.measure(text, size, 0.06f);
        float w = tw + 22 + (icon.empty() ? 0 : 26);
        float x = xRight - w;
        g.roundRect(x, cy - h * 0.5f, w, h, h * 0.5f, c.alpha(0.14f));
        g.roundRectOutline(x, cy - h * 0.5f, w, h, h * 0.5f, 1.5f, c.alpha(0.7f));
        TextStyle st;
        st.size = size, st.color = c, st.align = kLeft | kMiddle, st.tracking = 0.06f;
        float tx = x + 11;
        if (!icon.empty()) {
            TextStyle is = st;
            is.size = 20, is.tracking = 0;
            f.icons.draw(g, f.icon(icon), tx, cy, is);
            tx += 26;
        }
        f.bold.draw(g, text, tx, cy + 1, st);
    }

    void drawRow(App& app, Gfx& g, int i, float x, float y, float w) {
        Fonts& f = fonts();
        const Row& r = rows_[size_t(i)];
        const Option& o = opt(i);
        const bool built = o.built;
        const float dim = built ? 1.f : 0.4f;
        x += std::sin(r.shake * 30) * 10 * r.shake;
        const float h = r.h, cy = y + h * 0.5f;

        // Background, selection glow, flash.
        if (r.hl > 0.01f) g.glow(x, y, w, h, 12, 22, C(kOrange, 0.42f * r.hl));
        g.roundRect(x, y, w, h, 12, C(lerp(Color(1, 1, 1, 0.035f), Color(0.2f, 0.16f, 0.13f, 0.98f), r.hl)));
        if (r.flash > 0) g.roundRect(x, y, w, h, 12, C(kOrange, 0.55f * r.flash * r.flash));
        if (r.hl > 0.01f) {
            g.roundRectOutline(x, y, w, h, 12, 2, C(kOrange, 0.9f * r.hl));
            g.roundRect(x + 10, y + 12, 5, h - 24, 2.5f, C(kOrange, r.hl));
        }

        // Label (with an icon on the buttons).
        TextStyle st;
        st.size = 30, st.align = kLeft | kMiddle, st.tracking = 0.02f;
        st.color = C(lerp(Color::hex(kCream, 0.88f), Color::hex(0xffffff), r.hl).alpha(dim));
        float lx = x + 30;
        std::string ic = rowIcon(o.key);
        if (!ic.empty()) {
            TextStyle is;
            is.size = 32, is.align = kLeft | kMiddle;
            is.color = C(lerp(Color::hex(kOrange, 0.75f), Color::hex(0xffb070), r.hl).alpha(dim));
            f.icons.draw(g, f.icon(ic), lx, cy, is);
            lx += 46;
        }
        f.bold.draw(g, o.label, lx, cy + 1, st);

        // The value.
        const float rx = x + w - 20;
        float tagRight = rx;
        if (o.kind == OptKind::Check) {
            const float tw = 80, th = 38, tx = rx - tw, ty = cy - th * 0.5f;
            Color off(0.24f, 0.22f, 0.2f, 1), on = Color::hex(kOrange);
            Color fill = lerp(off, on, r.knob);
            if (r.knob > 0.5f) g.glow(tx, ty, tw, th, th * 0.5f, 12, C(kOrange, 0.35f * r.knob * dim));
            g.roundRect(tx, ty, tw, th, th * 0.5f, C(fill.alpha(dim)));
            float kx = tx + 4 + (tw - th) * r.knob;
            g.roundRect(kx, ty + 4, th - 8, th - 8, (th - 8) * 0.5f, C(lerp(Color::hex(kCream, 0.8f), Color(1, 1, 1), r.knob).alpha(dim)));
            TextStyle vs;
            vs.size = 22, vs.align = kRight | kMiddle, vs.tracking = 0.08f;
            vs.color = C(Color::hex(kCream, (0.45f + 0.4f * r.hl) * dim));
            f.bold.draw(g, draft_.on(o.key) ? "ON" : "OFF", tx - 14, cy + 1, vs);
            tagRight = tx - 70;
        } else if (o.kind == OptKind::Choice) {
            const float vx = rx - kValueW;
            const int lvl = draft_.level(o.key);
            bool canL = false, canR = false;
            for (int k = 0; k < int(o.choices.size()); ++k)
                if (o.choices[size_t(k)].built) (k < lvl ? canL : canR) |= (k != lvl);
            g.roundRect(vx, cy - 21, kValueW, 42, 21, C(Color(0, 0, 0, 0.28f + 0.12f * r.hl)));
            TextStyle as;
            as.size = 36, as.align = kCenter | kMiddle;
            Color ac = lerp(Color::hex(kCream, 0.5f), Color::hex(kOrange), r.hl);
            as.color = C(ac.alpha((canL ? 1.f : 0.25f) * dim));
            f.icons.draw(g, f.icon("chevron_left"), vx + 24, cy, as);
            as.color = C(ac.alpha((canR ? 1.f : 0.25f) * dim));
            f.icons.draw(g, f.icon("chevron_right"), vx + kValueW - 24, cy, as);
            const Choice* c = findChoice(o, draft_.get(o.key));
            TextStyle vs;
            vs.size = 28, vs.align = kCenter | kMiddle, vs.tracking = 0.02f;
            vs.color = C(Color::hex(kCream, dim));
            std::string v = c ? c->label : draft_.get(o.key);
            float maxW = kValueW - 2 * kArrowW - 8;
            if (f.bold.measure(v, vs.size) > maxW) vs.size *= maxW / f.bold.measure(v, vs.size);
            f.bold.draw(g, v, vx + kValueW * 0.5f, cy + 1, vs);
            tagRight = vx - 14;
        } else if (o.kind == OptKind::Slider) {
            const float vx = rx - kValueW;
            const int pct = draft_.intValue(o.key, 0);
            VolumeBarStyle bs;
            bs.hl = r.hl, bs.dim = dim, bs.alpha = a_, bs.knob = built ? 24 : 0;
            drawVolumeBar(g, vx + 10, cy, kValueW - 100, float(pct) / 100.f, bs);
            TextStyle vs;
            vs.size = 28, vs.align = kRight | kMiddle, vs.tracking = 0.02f;
            vs.color = C(Color::hex(kCream, dim));
            f.bold.draw(g, volumePercentText(pct), rx, cy + 1, vs);
            tagRight = vx - 14;
        } else if (o.kind == OptKind::Button) {
            const bool calib = o.key == "calibrate";
            std::string text = calib ? "OPEN" : "APPLY";
            std::string icn = calib ? "open_in_new" : "bolt";
            float tw = f.bold.measure(text, 24, 0.1f) + 34 + 34;
            float bx = rx - tw, bh = 40, by = cy - bh * 0.5f;
            Color fill = lerp(Color(1, 1, 1, 0.06f), Color::hex(kOrange), r.hl);
            g.roundRect(bx, by, tw, bh, bh * 0.5f, C(fill.alpha(dim)));
            g.roundRectOutline(bx, by, tw, bh, bh * 0.5f, 1.5f, C(kOrange, (0.6f - 0.6f * r.hl) * dim));
            Color tc = lerp(Color::hex(kOrange), Color(0.08f, 0.06f, 0.05f, 1), r.hl);
            TextStyle is;
            is.size = 24, is.align = kLeft | kMiddle, is.color = C(tc.alpha(dim));
            f.icons.draw(g, f.icon(icn), bx + 16, cy, is);
            TextStyle ts = is;
            ts.tracking = 0.1f;
            f.bold.draw(g, text, bx + 46, cy + 1, ts);
            tagRight = bx - 14;
        }

        // Tags.
        if (!built) {
            tag(g, tagRight, cy, "construction", "NOT AVAILABLE YET", C(Color::hex(kCream, 0.6f)));
        } else if (pendingRestart(app, o.key)) {
            tag(g, tagRight, cy, "restart_alt", "APPLIES ON RESTART", C(kOrange));
        }
    }

    bool pendingRestart(App& app, const std::string& key) const {
        // Changed since the game started (and, for graphics, not the backend
        // already running: the start value may have fallen back to it).
        if (!needsRestart(key)) return false;
        const std::string& v = draft_.get(key);
        if (key == "graphics_backend") return v != g_startGraphics && v != app.backendName();
        return v != g_startAudio;
    }

    void drawHelp(App& app, Gfx& g, float x, float y, float w, float h) {
        Fonts& f = fonts();
        g.roundRect(x, y, w, h, 14, C(Color(1, 1, 1, 0.035f)));
        g.roundRectOutline(x, y, w, h, 14, 1.5f, C(Color(1, 1, 1, 0.06f)));
        const Option& o = opt(sel_);
        const float pad = 28, tw = w - 2 * pad;
        float cy = y + pad;
        TextStyle st;
        st.size = 22, st.color = C(kOrange), st.align = kLeft | kTop, st.tracking = 0.16f;
        TextStyle is = st;
        is.size = 24, is.tracking = 0;
        f.icons.draw(g, f.icon("info"), x + pad, cy - 1, is);
        f.bold.draw(g, "ABOUT THIS OPTION", x + pad + 32, cy, st);
        cy += 46;

        st = TextStyle{};
        st.size = 40, st.color = C(kCream), st.align = kLeft | kTop;
        for (const auto& line : wrapText(f.bold, o.label, st.size, tw)) {
            f.bold.draw(g, line, x + pad, cy, st);
            cy += 42;
        }
        g.rect(x + pad, cy + 8, 56, 3, C(kOrange, 0.8f));
        cy += 30;

        st.size = 29, st.color = C(Color::hex(kCream, 0.78f));
        std::string help = o.help;
        if (o.kind == OptKind::Button && o.key != "calibrate")
            help += "\n\nA preset: it sets many options below at once. You can fine-tune them afterwards.";
        for (const auto& line : wrapText(f.body, help, st.size, tw)) {
            f.body.draw(g, line, x + pad, cy, st);
            cy += 35;
        }

        // Facts at the bottom.
        std::vector<std::pair<std::string, std::string>> facts;
        if (o.kind == OptKind::Check || o.kind == OptKind::Choice || o.kind == OptKind::Slider) {
            auto label = [&](const std::string& id) {
                const Choice* c = findChoice(o, id);
                return c ? c->label : id;
            };
            facts.push_back({"Current", label(draft_.get(o.key))});
            facts.push_back({"Default", label(draft_.defaultOf(o.key))});
            if (o.key == "graphics_backend") {
                const Choice* c = findChoice(o, app.backendName());
                facts.push_back({"Running now", c ? c->label : app.backendName()});
            }
        }
        float fy = y + h - pad - float(facts.size()) * 38;
        if (!o.built || pendingRestart(app, o.key)) {
            const bool nb = !o.built;
            float bh = 76, by = fy - bh - 14;
            Color c = nb ? Color::hex(kCream, 0.7f) : Color::hex(kOrange);
            g.roundRect(x + pad, by, tw, bh, 10, C(c.alpha(0.1f)));
            g.roundRectOutline(x + pad, by, tw, bh, 10, 1.5f, C(c.alpha(0.5f)));
            TextStyle ws;
            ws.size = 28, ws.align = kLeft | kMiddle, ws.color = C(c);
            f.icons.draw(g, f.icon(nb ? "construction" : "restart_alt"), x + pad + 16, by + bh * 0.5f, ws);
            ws.size = 24;
            f.body.draw(g, nb ? "Not available yet: coming in a later wave." : "Restart the game to apply this change.",
                        x + pad + 56, by + bh * 0.5f + 1, ws);
        }
        for (const auto& [k, v] : facts) {
            TextStyle ks;
            ks.size = 25, ks.align = kLeft | kTop, ks.color = C(Color::hex(kCream, 0.5f)), ks.tracking = 0.04f;
            f.body.draw(g, k, x + pad, fy, ks);
            ks.align = kRight | kTop, ks.color = C(kCream), ks.size = 27;
            f.bold.draw(g, v, x + w - pad, fy - 1, ks);
            fy += 38;
        }
    }

    void drawToast(Gfx& g, float xRight, float cy) {
        if (toastT_ <= 0) return;
        Fonts& f = fonts();
        float life = 2.6f - toastT_;
        float k = std::min(1.f, life / 0.18f) * std::min(1.f, toastT_ / 0.4f);
        float slide = (1 - easeOutCubic(std::min(1.f, life / 0.25f))) * 24;
        const float size = 28, h = 52;
        float tw = f.bold.measure(toast_, size, 0.02f);
        float w = tw + 32 + 42;
        float x = xRight - w + slide;
        g.glow(x, cy - h * 0.5f, w, h, h * 0.5f, 26, C(kOrange, 0.45f * k));
        g.roundRect(x, cy - h * 0.5f, w, h, h * 0.5f, C(Color::hex(kOrange, k)));
        TextStyle st;
        st.size = 30, st.align = kLeft | kMiddle, st.color = C(Color(0.08f, 0.06f, 0.05f, k));
        f.icons.draw(g, f.icon("check_circle"), x + 16, cy, st);
        st.size = size, st.tracking = 0.02f;
        f.bold.draw(g, toast_, x + 54, cy + 1, st);
    }

    void drawDropdown(Gfx& g, float dy) {
        Fonts& f = fonts();
        const Option& o = opt(sel_);
        DdBox b = ddBox();
        const float k = easeOutCubic(ddAnim_);
        b.y += dy + (1 - k) * -10;
        Color bgc(0.115f, 0.105f, 0.098f, 0.99f);
        g.glow(b.x, b.y, b.w, b.h, 14, 40, C(Color(0, 0, 0, 0.75f * k)));
        g.roundRect(b.x, b.y, b.w, b.h, 14, C(bgc.alpha(k)));
        g.roundRectOutline(b.x, b.y, b.w, b.h, 14, 2, C(kOrange, 0.6f * k));
        const std::string& cur = draft_.get(o.key);
        for (size_t i = 0; i < o.choices.size(); ++i) {
            const Choice& c = o.choices[i];
            float ry = b.y + 8 + float(i) * kDdRowH;
            bool focus = int(i) == ddFocus_;
            if (focus) {
                g.glow(b.x + 8, ry + 2, b.w - 16, kDdRowH - 4, 10, 12, C(kOrange, 0.35f * k));
                g.roundRect(b.x + 8, ry + 2, b.w - 16, kDdRowH - 4, 10, C(kOrange, k));
            }
            float cy = ry + kDdRowH * 0.5f;
            Color tc = focus ? Color(0.08f, 0.06f, 0.05f, 1) : Color::hex(kCream, c.built ? 0.92f : 0.35f);
            TextStyle st;
            st.size = 28, st.align = kLeft | kMiddle, st.color = C(tc.alpha(k));
            if (c.id == cur) {
                TextStyle is = st;
                is.size = 26;
                if (!focus) is.color = C(kOrange, k);
                f.icons.draw(g, f.icon("check"), b.x + 20, cy, is);
            }
            f.bold.draw(g, c.label, b.x + 56, cy + 1, st);
            if (!c.built) {
                TextStyle ts;
                ts.size = 19, ts.align = kRight | kMiddle, ts.tracking = 0.06f;
                ts.color = C(Color::hex(kCream, 0.4f * k));
                f.bold.draw(g, "NOT AVAILABLE YET", b.x + b.w - 22, cy + 1, ts);
            }
        }
    }

    void drawCalib(Gfx& g) {
        Fonts& f = fonts();
        const float k = easeOutCubic(calibAnim_);
        g.rect(0, 0, g.canvasW(), g.canvasH(), Color(0, 0, 0, 0.45f * k * a_));
        const float w = 680, h = 330;
        const float x = (g.canvasW() - w) * 0.5f, y = (g.canvasH() - h) * 0.5f + (1 - k) * 30;
        g.glow(x, y, w, h, 18, 50, C(Color(0, 0, 0, 0.8f * k)));
        g.roundRect(x, y, w, h, 18, C(Color(0.1f, 0.093f, 0.087f, 0.99f * k)));
        g.roundRectOutline(x, y, w, h, 18, 2, C(kOrange, 0.55f * k));
        TextStyle st;
        st.size = 64, st.align = kCenter | kMiddle, st.color = C(kOrange, k);
        f.icons.draw(g, f.icon("tune"), x + w * 0.5f, y + 72, st);
        st.size = 40, st.color = C(kCream, k), st.tracking = 0.06f;
        f.title.draw(g, "COMING SOON", x + w * 0.5f, y + 142, st);
        st = TextStyle{};
        st.size = 28, st.align = kCenter | kTop, st.color = C(Color::hex(kCream, 0.72f * k));
        float ty = y + 180;
        for (const auto& line : wrapText(f.body,
                                         "The audio / video calibration tool arrives in a later wave: it will "
                                         "measure your setup's lag so notes and sound line up.",
                                         28, w - 100)) {
            f.body.draw(g, line, x + w * 0.5f, ty, st);
            ty += 34;
        }
        const float bw = 140, bh = 44, bx = x + (w - bw) * 0.5f, by = y + h - bh - 24;
        g.roundRect(bx, by, bw, bh, bh * 0.5f, C(kOrange, k));
        st.size = 26, st.align = kCenter | kMiddle, st.color = C(Color(0.08f, 0.06f, 0.05f, k)), st.tracking = 0.1f;
        f.bold.draw(g, "OK", bx + bw * 0.5f, by + bh * 0.5f + 1, st);
    }

    std::vector<Row> rows_;
    float contentH_ = 0;
    int sel_ = 0;
    float scroll_ = 0, scrollTarget_ = 0;
    bool ensureVisible_ = false, jumpScroll_ = false;
    float t_ = 0, anim_ = 0, a_ = 1;
    bool closing_ = false;
    bool dd_ = false;
    int ddFocus_ = 0;
    float ddAnim_ = 0;
    bool calib_ = false;
    float calibAnim_ = 0;
    float panelFlash_ = 0;
    std::string toast_;
    float toastT_ = 0;
    Settings draft_;            // what the menu shows and changes
    bool discardWarned_ = false;  // BACK pressed once with unapplied changes
    float applyFlash_ = 0;
    Layout L_{};
    std::string demo_;
    bool demoDone_ = false;
    int dragRow_ = -1;      // a slider's bar held down
    bool wasDown_ = false;  // the pointer's button, last frame
};

}  // namespace

std::unique_ptr<Screen> makeEnhancedScreen(App& app) { return std::make_unique<EnhancedScreen>(app); }

}  // namespace gd00
