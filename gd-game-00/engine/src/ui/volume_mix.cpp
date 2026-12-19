// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The Volume Mix panel (the pause menu's VOLUME): a compact modal over the
// screen below with the settings' Volume Mix rows. MASTER is a bar the player
// sets (Left / Right, Up / Down or the wheel in 5 % steps; a click or a drag
// on the bar); it applies at once (the same "vol_master" as Options > Volume
// Mix and the jukebox). The mix rows (sound effects, guitar, bass...) are
// shown greyed: not built yet. Back or Confirm closes; Blue restores 80 %; a
// click outside the panel closes it.
//
// Also the shared bar of ui/volume_slider.h.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/screen.h"
#include "audio/sfx.h"
#include "render/font.h"
#include "settings/settings.h"
#include "ui/volume_slider.h"
#include "ui/widgets.h"

namespace gd00 {

// ---------------------------------------------------------------- the bar

namespace {
constexpr unsigned kOrange = 0xf27a1a;
constexpr unsigned kCream = 0xf2f0ea;
}  // namespace

void drawVolumeBar(Gfx& g, float x, float cy, float w, float frac, const VolumeBarStyle& s) {
    frac = std::clamp(frac, 0.f, 1.f);
    const float a = s.alpha, th = s.trackH, ty = cy - th * 0.5f;
    g.roundRect(x, ty, w, th, th * 0.5f, Color(0, 0, 0, 0.45f * a));
    g.roundRectOutline(x, ty, w, th, th * 0.5f, 1, Color(1, 1, 1, (0.08f + 0.06f * s.hl) * a));
    const float fw = w * frac;
    if (fw > 0.5f) {
        // greyed (not built yet): cream, not orange
        const bool grey = s.dim < 0.99f;
        const Color lo = grey ? Color::hex(kCream, 0.18f * a) : Color::hex(0xb8501a, a);
        const Color hi = grey ? Color::hex(kCream, 0.32f * a) : Color::hex(kOrange, a);
        if (s.hl > 0.01f && s.dim > 0.5f) g.glow(x, ty, std::max(th, fw), th, th * 0.5f, 10, Color::hex(kOrange, 0.35f * s.hl * a));
        g.roundRect(x, ty, std::max(th, fw), th, th * 0.5f, lo);
        g.rectGradientH(x + th * 0.5f, ty + 1, std::max(0.f, fw - th), th - 2, lo.alpha(0), hi);
    }
    // ticks every 25 %
    for (int i = 1; i < 4; ++i) {
        const float tx = x + w * float(i) * 0.25f;
        g.rect(tx - 0.75f, ty - 4, 1.5f, 4, Color(1, 1, 1, 0.14f * a));
    }
    if (s.knob > 0) {
        const float k = s.knob, kx = x + fw - k * 0.5f, ky = cy - k * 0.5f;
        g.glow(kx, ky, k, k, k * 0.5f, 6, Color(0, 0, 0, 0.5f * a));
        const Color kc = lerp(Color::hex(kCream, 0.85f), Color(1, 1, 1, 1), s.hl);
        g.roundRect(kx, ky, k, k, k * 0.5f, kc.alpha(s.dim * a));
        g.roundRect(kx + k * 0.3f, ky + k * 0.3f, k * 0.4f, k * 0.4f, k * 0.2f, Color::hex(kOrange, s.dim * a * (0.4f + 0.6f * s.hl)));
    }
}

int volumeBarPercent(float px, float x, float w) {
    const float f = std::clamp((px - x) / std::max(1.f, w), 0.f, 1.f);
    return int(std::lround(f * 20.f)) * 5;
}

std::string volumePercentText(int percent) { return std::to_string(percent) + "%"; }

// ---------------------------------------------------------------- the panel

namespace {

const Color kPanel(0.075f, 0.07f, 0.065f, 0.985f);
constexpr float kPw = 860, kHeadH = 150, kMasterH = 84, kMixHeadH = 58, kRowH = 50, kRowGap = 6, kPad = 48;

std::string volumeIcon(int pct) {
    if (pct <= 0) return "volume_off";
    if (pct < 34) return "volume_mute";
    if (pct < 67) return "volume_down";
    return "volume_up";
}

class VolumeMixScreen : public Screen {
public:
    VolumeMixScreen() {
        for (const auto& o : settings().options())
            if (o.kind == OptKind::Slider && o.key != "vol_master") mix_.push_back(Row{o.key, o.label});
    }

    void update(App& app, float dt) override {
        t_ += dt;
        anim_ = closing_ ? std::max(0.f, anim_ - dt / 0.2f) : std::min(1.f, anim_ + dt / 0.28f);
        if (closing_) return;
        flash_ = std::max(0.f, flash_ - dt / 0.5f);
        shake_ = std::max(0.f, shake_ - dt / 0.35f);
        for (auto& r : mix_) r.shake = std::max(0.f, r.shake - dt / 0.35f);
        pointer(app);
        hl_ = approach(hl_, (hover_ || dragging_ || !app.pointer().visible) ? 1.f : 0.6f, dt, 0.04f);
    }

    void onAction(App&, Action a) override {
        if (closing_ || anim_ < 0.15f) return;
        switch (a) {
            case Action::Left:
            case Action::Down: step(-1); break;
            case Action::Right:
            case Action::Up: step(1); break;
            case Action::Blue: setPercent(80, true); break;
            case Action::Confirm:
            case Action::Back: close(); break;
            default: break;
        }
    }

    void draw(App&, Gfx& g) override {
        const float e = easeOutCubic(anim_);
        if (e <= 0.001f) return;
        Fonts& f = fonts();
        g.rect(0, 0, g.canvasW(), g.canvasH(), Color(0, 0, 0, 0.55f * e));
        const Lay L = layout(g);
        const float dy = (1 - e) * 40;
        const float px = L.x, py = L.y + dy;
        g.glow(px, py, kPw, L.h, 18, 60, Color(0, 0, 0, 0.7f * e));
        g.roundRect(px, py, kPw, L.h, 18, kPanel.alpha(e));
        g.rectGradient(px + 18, py, kPw - 36, 140, Color(1, 1, 1, 0.035f * e), Color(1, 1, 1, 0));
        g.roundRectOutline(px, py, kPw, L.h, 18, 1.5f, Color(1, 1, 1, 0.08f * e));
        if (flash_ > 0) g.glow(px, py, kPw, L.h, 18, 36, Color::hex(kOrange, 0.4f * flash_ * e));

        // Header.
        g.glow(px + kPad, py + 40, 8, 64, 4, 14, Color::hex(kOrange, 0.5f * e));
        g.roundRect(px + kPad, py + 40, 8, 64, 4, Color::hex(kOrange, e));
        TextStyle st;
        st.size = 58, st.color = Color::hex(kCream, e), st.align = kLeft | kTop, st.tracking = 0.04f;
        f.title.draw(g, "VOLUME MIX", px + kPad + 28, py + 34, st);
        st = TextStyle{};
        st.size = 25, st.color = Color::hex(kCream, 0.55f * e), st.align = kLeft | kTop;
        f.body.draw(g, "Changes apply at once. The same mix as Options > Volume Mix.", px + kPad + 30, py + 98, st);

        // MASTER.
        {
            const float x = px + kPad + std::sin(shake_ * 30) * 10 * shake_, y = py + L.masterY, w = kPw - 2 * kPad;
            const float h = kMasterH, cy = y + h * 0.5f;
            g.glow(x, y, w, h, 14, 22, Color::hex(kOrange, 0.4f * hl_ * e));
            g.roundRect(x, y, w, h, 14, lerp(Color(1, 1, 1, 0.035f), Color(0.2f, 0.16f, 0.13f, 0.98f), hl_).alpha(e));
            g.roundRectOutline(x, y, w, h, 14, 2, Color::hex(kOrange, 0.9f * hl_ * e));
            g.roundRect(x + 10, y + 14, 5, h - 28, 2.5f, Color::hex(kOrange, hl_ * e));
            const int pct = settings().intValue("vol_master", 80);
            TextStyle is;
            is.size = 36, is.align = kLeft | kMiddle, is.color = Color::hex(kOrange, e);
            f.icons.draw(g, f.icon(volumeIcon(pct)), x + 30, cy, is);
            TextStyle ls;
            ls.size = 34, ls.align = kLeft | kMiddle, ls.tracking = 0.04f, ls.color = Color::hex(kCream, e);
            f.bold.draw(g, "MASTER", x + 80, cy + 1, ls);
            VolumeBarStyle bs;
            bs.hl = hl_, bs.alpha = e, bs.trackH = 12, bs.knob = 28;
            drawVolumeBar(g, L.barX, cy, L.barW, float(pct) / 100.f, bs);
            ls.align = kRight | kMiddle, ls.size = 34, ls.tracking = 0.02f;
            f.bold.draw(g, volumePercentText(pct), x + w - 26, cy + 1, ls);
        }

        // The mix (not built yet).
        {
            const float x = px + kPad, y = py + L.mixY;
            TextStyle hs;
            hs.size = 24, hs.color = Color::hex(kOrange, e), hs.align = kLeft | kMiddle, hs.tracking = 0.16f;
            const float tw = f.title.draw(g, "THE MIX", x + 4, y + kMixHeadH * 0.5f, hs);
            g.rectGradientH(x + tw + 20, y + kMixHeadH * 0.5f, kPw - 2 * kPad - tw - 250, 2, Color::hex(kOrange, 0.5f * e),
                            Color::hex(kOrange, 0.f));
            // NOT AVAILABLE YET chip
            const std::string chip = "NOT AVAILABLE YET";
            TextStyle cs;
            cs.size = 19, cs.tracking = 0.06f, cs.align = kLeft | kMiddle, cs.color = Color::hex(kCream, 0.6f * e);
            const float cw = f.bold.measure(chip, 19, 0.06f) + 22 + 26, ch = 30, cx = x + kPw - 2 * kPad - cw,
                        ccy = y + kMixHeadH * 0.5f;
            g.roundRect(cx, ccy - ch * 0.5f, cw, ch, ch * 0.5f, Color::hex(kCream, 0.08f * e));
            g.roundRectOutline(cx, ccy - ch * 0.5f, cw, ch, ch * 0.5f, 1.5f, Color::hex(kCream, 0.4f * e));
            TextStyle ic = cs;
            ic.size = 20, ic.tracking = 0;
            f.icons.draw(g, f.icon("construction"), cx + 11, ccy, ic);
            f.bold.draw(g, chip, cx + 37, ccy + 1, cs);

            for (size_t i = 0; i < mix_.size(); ++i) {
                const Row& r = mix_[i];
                const float rx = x + std::sin(r.shake * 30) * 8 * r.shake, ry = y + kMixHeadH + float(i) * (kRowH + kRowGap);
                const float rcy = ry + kRowH * 0.5f, rw = kPw - 2 * kPad;
                g.roundRect(rx, ry, rw, kRowH, 10, Color(1, 1, 1, 0.025f * e));
                TextStyle rs;
                rs.size = 26, rs.align = kLeft | kMiddle, rs.color = Color::hex(kCream, 0.38f * e);
                f.bold.draw(g, r.label, rx + 30, rcy + 1, rs);
                VolumeBarStyle bs;
                bs.dim = 0.4f, bs.alpha = e, bs.trackH = 8, bs.knob = 0;
                const int pct = settings().intValue(r.key, 100);
                drawVolumeBar(g, L.barX, rcy, L.barW, float(pct) / 100.f, bs);
                rs.align = kRight | kMiddle;
                f.bold.draw(g, volumePercentText(pct), rx + rw - 26, rcy + 1, rs);
            }
        }
    }

    std::vector<LegendItem> legend() const override {
        return {{Action::Confirm, "DONE"}, {Action::Back, "BACK"}, {Action::Blue, "DEFAULT"}};
    }
    bool finished() const override { return closing_ && anim_ <= 0.f; }

private:
    struct Row {
        std::string key, label;
        float shake = 0;
    };
    struct Lay {
        float x, y, h;
        float masterY, mixY;
        float barX, barW;
    };
    Lay layout(const Gfx& g) const {
        Lay l;
        l.h = kHeadH + kMasterH + 22 + kMixHeadH + float(mix_.size()) * (kRowH + kRowGap) + 34;
        l.x = (g.canvasW() - kPw) * 0.5f;
        l.y = std::max(24.f, (g.canvasH() - 110 - l.h) * 0.5f);  // above the legend
        l.masterY = kHeadH;
        l.mixY = kHeadH + kMasterH + 22;
        l.barX = l.x + kPad + 250;
        l.barW = kPw - 2 * kPad - 250 - 130;
        return l;
    }

    void setPercent(int pct, bool isDefault = false) {
        pct = std::clamp(pct, 0, 100);
        const int before = settings().intValue("vol_master", 80);
        if (pct == before) {
            if (isDefault) flash_ = 0.6f, sfx(Sfx::Confirm2);
            return;
        }
        settings().set("vol_master", std::to_string(pct));
        if (isDefault) flash_ = 0.6f, sfx(Sfx::Confirm2);
        else sfx(pct < before ? Sfx::Up : Sfx::Down);  // heard at the new volume
    }
    void step(int dir) {
        const int pct = settings().intValue("vol_master", 80);
        if ((dir < 0 && pct <= 0) || (dir > 0 && pct >= 100)) {
            shake_ = 1, sfx(Sfx::BadChoice);
            return;
        }
        setPercent((pct / 5 + dir) * 5);
    }
    void close() {
        if (!closing_) sfx(Sfx::Back);
        closing_ = true;
        dragging_ = false;
    }

    void pointer(App& app) {
        const Pointer& p = app.pointer();
        hover_ = false;
        if (app.top() != this || anim_ < 0.6f) return;
        if (!p.visible && !p.touch && !p.clicked && !p.down) {
            dragging_ = false;
            return;
        }
        const Lay l = layout(app.gfx());
        const bool inPanel = p.x >= l.x && p.x <= l.x + kPw && p.y >= l.y && p.y <= l.y + l.h;
        const float my = l.y + l.masterY;
        const bool onMaster = p.x >= l.x + kPad && p.x <= l.x + kPw - kPad && p.y >= my && p.y <= my + kMasterH;
        const bool onBar = onMaster && p.x >= l.barX - 24 && p.x <= l.barX + l.barW + 24;
        hover_ = onMaster;
        // A press on the bar drags it until released.
        if (p.down && !wasDown_ && onBar) dragging_ = true;
        if (!p.down) dragging_ = false;
        wasDown_ = p.down;
        if (dragging_ || (p.clicked && onBar)) setPercent(volumeBarPercent(p.x, l.barX, l.barW));
        if (!p.clicked || onBar) return;
        if (!inPanel) return close();
        // A greyed mix row: refused.
        const float y0 = l.y + l.mixY + kMixHeadH;
        for (size_t i = 0; i < mix_.size(); ++i) {
            const float ry = y0 + float(i) * (kRowH + kRowGap);
            if (p.y >= ry && p.y <= ry + kRowH) mix_[i].shake = 1, sfx(Sfx::BadChoice);
        }
    }

    std::vector<Row> mix_;
    float t_ = 0, anim_ = 0, hl_ = 1, flash_ = 0, shake_ = 0;
    bool closing_ = false, hover_ = false, dragging_ = false, wasDown_ = false;
};

}  // namespace

std::unique_ptr<Screen> makeVolumeMixScreen(App&) { return std::make_unique<VolumeMixScreen>(); }

}  // namespace gd00
