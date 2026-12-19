// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The chosen band's card (Career), in the News & Updates place: the band's
// name, money and the day it was formed. More will come with the band spec.
#include <cmath>

#include "app/app.h"
#include "career/band.h"
#include "render/font.h"
#include "ui/widgets.h"

namespace gd00 {

namespace {

const Color kOrange = Color::hex(0xf27a1a);
const Color kCream = Color::hex(0xf2f0ea);
const Color kCard = Color(0.07f, 0.065f, 0.06f, 0.82f);

std::string fit(Font& f, const std::string& s, float size, float tracking, float maxW) {
    if (f.measure(s, size, tracking) <= maxW) return s;
    std::string t = s;
    while (!t.empty()) {
        do t.pop_back();
        while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80);
        if (f.measure(t + "\xE2\x80\xA6", size, tracking) <= maxW) break;
    }
    return t + "\xE2\x80\xA6";
}

class Panel : public BandPanel {
public:
    void update(App& app, float dt, const Rect& r, const CareerBand* band) override {
        t_ += dt;
        if (band && (band->id != band_.id || band->name != band_.name || band->money != band_.money)) {
            if (band->id != band_.id) appear_ = 0;
            band_ = *band;
        }
        appear_ += dt;
        const Pointer& p = app.pointer();
        const bool in = p.visible || p.touch;
        for (int i = 0; i < 2; ++i) hover_[i] = approach(hover_[i], in && tile(r, i).contains(p.x, p.y) ? 1.f : 0.f, dt, 0.05f);
    }

    static Rect tile(const Rect& r, int i) {
        const float pad = 26, gap = 16, w = (r.w - pad * 2 - gap) * 0.5f;
        return {r.x + pad + float(i) * (w + gap), r.y + 196, w, 118};
    }

    static void icon(Gfx& g, const char* name, float cx, float cy, float size, Color c, float glow = 0) {
        TextStyle st;
        st.size = size, st.color = c, st.align = kCenter | kBaseline, st.glow = glow;
        fonts().icons.draw(g, fonts().icon(name), cx, cy + size * 0.5f, st);
    }

    void draw(Gfx& g, const Rect& r, float alpha) override {
        const float a = clampf(alpha, 0, 1);
        if (a <= 0.001f || band_.id.empty()) return;
        Fonts& f = fonts();
        auto C = [&](Color c) { return c.alpha(a); };
        const float pad = 26;

        // the card (as News & Updates)
        g.glow(r.x, r.y, r.w, r.h, 14, 26, Color(0, 0, 0, 0.45f * a));
        g.roundRect(r.x, r.y, r.w, r.h, 14, C(kCard));
        g.roundRectOutline(r.x, r.y, r.w, r.h, 14, 1.5f, C(kCream.alpha(0.06f)));

        // header
        const float cy = r.y + 42, x = r.x + pad;
        icon(g, "groups", x + 17, cy, 34, C(kOrange.alpha(0.5f)), 0.3f);
        icon(g, "groups", x + 17, cy, 34, C(kOrange));
        TextStyle st;
        st.size = 30, st.color = C(kCream), st.align = kLeft | kMiddle, st.tracking = 0.06f;
        const float tw = f.bold.draw(g, "YOUR BAND", x + 46, cy, st);
        const float uy = r.y + 70, uw = 46 + tw;
        g.line(x, uy, r.x + r.w - pad, uy, 1, C(kCream.alpha(0.07f)));
        g.glow(x, uy - 1.5f, uw, 3, 1.5f, 10, C(kOrange.alpha(0.35f)));
        g.rectGradientH(x, uy - 1.5f, uw, 3, C(kOrange), C(kOrange.alpha(0.15f)));
        TextStyle s2;
        s2.size = 18, s2.align = kRight | kMiddle, s2.tracking = 0.16f, s2.color = C(kCream.alpha(0.45f));
        f.bold.draw(g, "CAREER", r.x + r.w - pad, cy, s2);

        // the name, sliding in
        const float k = easeOutCubic(appear_ / 0.5f);
        const float nx = x + 28 * (1 - k);
        TextStyle ns;
        ns.size = 58, ns.align = kLeft | kBaseline, ns.color = C(kCream.alpha(k));
        float size = 58;
        const float maxW = r.w - pad * 2;
        if (f.title.measure(band_.name, size) > maxW) size = std::max(36.f, size * maxW / f.title.measure(band_.name, size));
        ns.size = size;
        g.setAdditive(true);
        TextStyle gl = ns;
        gl.glow = 0.25f, gl.color = C(kOrange.alpha(0.35f * k));
        f.title.draw(g, fit(f.title, band_.name, size, 0, maxW), nx, r.y + 146, gl);
        g.setAdditive(false);
        f.title.draw(g, fit(f.title, band_.name, size, 0, maxW), nx, r.y + 146, ns);
        TextStyle sub;
        sub.size = 21, sub.align = kLeft | kBaseline, sub.tracking = 0.14f, sub.color = C(kOrange.alpha(0.85f * k));
        f.bold.draw(g, "ON THE ROAD TO STARDOM", nx + 2, r.y + 178, sub);

        // two tiles: money, formed
        struct T {
            const char* icon;
            const char* label;
            std::string value;
        } tiles[2] = {{"payments", "MONEY", moneyLabel(band_.money)}, {"event", "FORMED", bandDateLabel(band_.created)}};
        for (int i = 0; i < 2; ++i) {
            const float tk = easeOutCubic((appear_ - 0.12f - 0.08f * float(i)) / 0.5f);
            if (tk <= 0) continue;
            Rect t = tile(r, i);
            t.y += 18 * (1 - tk);
            const float h = hover_[i];
            auto A = [&](Color c) { return c.alpha(a * tk); };
            if (h > 0.01f) g.glow(t.x, t.y, t.w, t.h, 10, 18, A(kOrange.alpha(0.3f * h)));
            g.roundRect(t.x, t.y, t.w, t.h, 10, A(Color(1, 1, 1, 0.045f + 0.03f * h)));
            g.roundRectOutline(t.x, t.y, t.w, t.h, 10, 1.5f, A(lerp(kCream.alpha(0.08f), kOrange.alpha(0.75f), h)));
            g.roundRect(t.x + 6, t.y + 16, 3, t.h - 32, 1.5f, A(kOrange.alpha(0.45f + 0.55f * h)));
            icon(g, tiles[i].icon, t.x + 38, t.y + 36, 28, A(kOrange));
            TextStyle ls;
            ls.size = 19, ls.tracking = 0.2f, ls.align = kLeft | kMiddle, ls.color = A(kCream.alpha(0.55f));
            f.bold.draw(g, tiles[i].label, t.x + 62, t.y + 36, ls);
            TextStyle vs;
            vs.size = 40, vs.tracking = 0.02f, vs.align = kLeft | kBaseline, vs.color = A(kCream);
            f.bold.draw(g, fit(f.bold, tiles[i].value, 40, 0.02f, t.w - 44), t.x + 24, t.y + t.h - 22, vs);
        }

        // what comes next, quietly
        const float fk = easeOutCubic((appear_ - 0.35f) / 0.6f);
        if (fk > 0) {
            const float fy = r.y + r.h - 50;
            g.line(x, fy - 18, r.x + r.w - pad, fy - 18, 1, C(kCream.alpha(0.06f * fk)));
            const float pulse = 0.75f + 0.25f * std::sin(t_ * 3);
            icon(g, "construction", x + 12, fy + 6, 22, C(kOrange.alpha(0.5f * fk * pulse)));
            TextStyle q;
            q.size = 21, q.align = kLeft | kMiddle, q.color = C(kCream.alpha(0.38f * fk));
            fonts().body.draw(g, "Members, fans and gigs join this card in a later wave.", x + 32, fy + 6, q);
        }
    }

private:
    CareerBand band_;
    float t_ = 0, appear_ = 0;
    float hover_[2] = {0, 0};
};

}  // namespace

std::unique_ptr<BandPanel> BandPanel::create(App&) { return std::make_unique<Panel>(); }

}  // namespace gd00
