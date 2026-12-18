// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The text entry dialog (ui/text_entry.h): one field, OK / CANCEL.
//
// While the field has focus the App hands it the keyboard first
// (App::textInput): typed text arrives as SDL text input, Enter / Esc /
// Backspace / Tab are the dialog's, and no key turns into a menu Action except
// Up / Down (they drive the digital wheel like a strum). Guitars, drum kits
// and gamepads use the digital input, as in Guitar Hero / Rock Band's name
// entry: a letter wheel at the end of the text (Up / Down), green adds it,
// blue erases, yellow jumps between ABC / abc / 123 / symbols, orange is OK,
// red leaves the field (the buttons take the focus).
#include "ui/text_entry.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <vector>

#include "app/app.h"
#include "app/registry.h"
#include "app/screen.h"
#include "audio/sfx.h"
#include "core/math.h"
#include "input/pads.h"
#include "render/font.h"
#include "ui/widgets.h"

namespace gd00 {

namespace {

const Color kOrange = Color::hex(0xf27a1a);
const Color kOrangeHi = Color::hex(0xffa24a);
const Color kCream = Color::hex(0xf2f0ea);
const Color kInk = Color::hex(0x141210);

// ---- UTF-8 helpers ------------------------------------------------------------------

size_t u8count(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s)
        if ((c & 0xC0) != 0x80) ++n;
    return n;
}

void u8popBack(std::string& s) {
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
    if (!s.empty()) s.pop_back();
}

// Appends the code points of `in` that fit in `max` (control characters
// dropped); true when anything was added.
bool u8append(std::string& s, const std::string& in, size_t max) {
    size_t n = u8count(s);
    bool any = false;
    for (size_t i = 0; i < in.size();) {
        unsigned char c = static_cast<unsigned char>(in[i]);
        size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
        if (i + len > in.size()) break;
        if (c >= 0x80 && len == 1) {  // a stray continuation byte
            ++i;
            continue;
        }
        if (c < 0x20 || c == 0x7f) {
            ++i;
            continue;
        }
        if (n >= max) break;
        s.append(in, i, len);
        ++n, any = true;
        i += len;
    }
    return any;
}

std::string trimmed(const std::string& s) {
    size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// ---- the digital wheel's characters ---------------------------------------------------

const std::vector<std::string>& wheel() {
    static const std::vector<std::string> w = [] {
        std::vector<std::string> v;
        for (char c = 'A'; c <= 'Z'; ++c) v.emplace_back(1, c);
        for (char c = 'a'; c <= 'z'; ++c) v.emplace_back(1, c);
        for (char c = '0'; c <= '9'; ++c) v.emplace_back(1, c);
        for (const char* s : {" ", "!", "?", "&", "'", "-", ".", ",", ":", "#", "@", "$", "*", "+", "/", "(", ")"})
            v.emplace_back(s);
        return v;
    }();
    return w;
}
constexpr int kGroupStart[] = {0, 26, 52, 62};  // ABC, abc, 123, symbols
const char* const kGroupName[] = {"ABC", "abc", "123", "#!?"};
int groupOf(int i) {
    int g = 0;
    for (int k = 0; k < 4; ++k)
        if (i >= kGroupStart[k]) g = k;
    return g;
}

// ---- the dialog ----------------------------------------------------------------------

enum Focus { kField, kOk, kCancel };

class TextEntry : public Screen {
public:
    TextEntry(App& app, TextEntryOptions o) : app_(app), opt_(std::move(o)) {
        if (opt_.maxLength == 0) opt_.maxLength = 1;
        u8append(text_, opt_.initial, opt_.maxLength);
        // A guitar / drum kit / gamepad opened the dialog: show its letter wheel at once.
        const std::string& dev = pads().lastDevice();
        digital_ = !dev.empty() && dev != Pads::kKeyboard;
        focusField();
    }
    ~TextEntry() override { unhook(); }

    // ------------------------------------------------------------ keyboard

    void hook() {
        if (hooked_) return;
        hooked_ = true;
        if (app_.window()) SDL_StartTextInput(app_.window());
        app_.textInput = [this](const SDL_Event& e) { return onKey(e); };
    }
    void unhook() {
        if (!hooked_) return;
        hooked_ = false;
        if (app_.window()) SDL_StopTextInput(app_.window());
        app_.textInput = nullptr;
    }

    bool onKey(const SDL_Event& e) {
        if (app_.top() != this || focus_ != kField || closing_) return false;
        if (e.type == SDL_EVENT_TEXT_INPUT) {
            if (!e.text.text) return true;
            std::string before = text_;
            if (u8append(text_, e.text.text, opt_.maxLength)) {
                digital_ = false;
                typed_ = 1;
                changed();
            } else if (text_ == before && u8count(text_) >= opt_.maxLength) {
                full();
            }
            return true;
        }
        switch (e.key.key) {
            case SDLK_UP:
            case SDLK_DOWN: return false;  // the Pads make them Up / Down: the wheel
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                if (!e.key.repeat) accept();
                return true;
            case SDLK_ESCAPE:
                if (!e.key.repeat) cancel();
                return true;
            case SDLK_BACKSPACE:
            case SDLK_DELETE: erase(); return true;
            case SDLK_TAB:
                if (!e.key.repeat) leaveField();
                return true;
            default: return true;  // letters and the rest come as text input
        }
    }

    // ------------------------------------------------------------ editing

    void focusField() {
        focus_ = kField;
        caret_ = 0;
        hook();
    }
    void leaveField() {
        focus_ = kOk;
        unhook();
        sfx(Sfx::Back);
    }
    void changed() {
        caret_ = 0;
        if (opt_.onChange) opt_.onChange(app_, text_);
    }
    void full() {
        sfx(Sfx::Oops);
        shake_ = 1;
    }
    void erase() {
        if (text_.empty()) return sfx(Sfx::BadChoice);
        u8popBack(text_);
        sfx(Sfx::Back);
        changed();
    }
    void addCandidate() {
        digital_ = true;
        if (u8count(text_) >= opt_.maxLength) return full();
        text_ += wheel()[size_t(cand_)];
        added_ = 1;
        sfx(Sfx::Select);
        changed();
    }
    void turn(int d) {
        const int n = int(wheel().size());
        digital_ = true;
        cand_ = (cand_ + d + n) % n;
        spin_ = float(-d);  // the wheel glides from the old letter
        sfx(d < 0 ? Sfx::Up : Sfx::Down);
    }
    void nextGroup() {
        digital_ = true;
        int g = (groupOf(cand_) + 1) % 4;
        cand_ = kGroupStart[g];
        spin_ = 1;
        sfx(Sfx::Down);
    }
    bool canOk() const { return opt_.allowEmpty || !trimmed(text_).empty(); }

    void accept() {
        if (closing_) return;
        if (!canOk()) {
            sfx(Sfx::BadChoice);
            shake_ = 1;
            return;
        }
        close();
        sfx(Sfx::Confirm);
        if (opt_.onOk) opt_.onOk(app_, trimmed(text_));
    }
    void cancel() {
        if (closing_) return;
        close();
        sfx(Sfx::Back);
        if (opt_.onCancel) opt_.onCancel(app_);
    }
    void close() {
        closing_ = true;
        unhook();
    }

    // ------------------------------------------------------------ actions

    void onAction(App&, Action a) override {
        if (closing_) return;
        if (focus_ == kField) {
            switch (a) {
                case Action::Up: turn(-1); break;
                case Action::Down: turn(+1); break;
                case Action::Confirm:
                case Action::Right: addCandidate(); break;
                case Action::Blue:
                case Action::Left: erase(); break;
                case Action::Gamepads: nextGroup(); break;
                case Action::Orange:
                case Action::Start: accept(); break;
                case Action::Back: leaveField(); break;
                default: break;
            }
            return;
        }
        switch (a) {
            case Action::Left:
            case Action::Right:
                focus_ = focus_ == kOk ? kCancel : kOk;
                sfx(a == Action::Left ? Sfx::Up : Sfx::Down);
                break;
            case Action::Up:
            case Action::Blue: focusField(), sfx(Sfx::Up); break;
            case Action::Confirm: focus_ == kOk ? accept() : cancel(); break;
            case Action::Orange:
            case Action::Start: accept(); break;
            case Action::Back: cancel(); break;
            default: break;
        }
    }

    // ------------------------------------------------------------ update

    void update(App& app, float dt) override {
        t_ += dt, caret_ += dt;
        show_ = approach(show_, closing_ ? 0.f : 1.f, dt, closing_ ? 0.045f : 0.06f);
        if (closing_ && show_ < 0.02f) done_ = true;
        spin_ = approach(spin_, 0, dt, 0.035f);
        shake_ = approach(shake_, 0, dt, 0.08f);
        added_ = approach(added_, 0, dt, 0.06f);
        typed_ = approach(typed_, 0, dt, 0.06f);
        layout(app.gfx());
        const Pointer& p = app.pointer();
        const bool front = app.top() == this && !closing_;
        const bool in = front && (p.visible || p.touch);
        const bool overOk = in && ok_.contains(p.x, p.y), overCancel = in && cancel_.contains(p.x, p.y);
        const bool overField = in && field_.contains(p.x, p.y);
        hoverOk_ = approach(hoverOk_, overOk ? 1.f : 0.f, dt, 0.05f);
        hoverCancel_ = approach(hoverCancel_, overCancel ? 1.f : 0.f, dt, 0.05f);
        hoverField_ = approach(hoverField_, overField && focus_ != kField ? 1.f : 0.f, dt, 0.05f);
        if (!front) return;
        // hovering a button focuses it (as on every menu); a click acts
        if (p.moved && focus_ != kField) {
            if (overOk && focus_ != kOk) focus_ = kOk, sfx(Sfx::Up);
            if (overCancel && focus_ != kCancel) focus_ = kCancel, sfx(Sfx::Down);
        }
        if (p.clicked) {
            if (overField && focus_ != kField) focusField(), sfx(Sfx::Select);
            else if (overOk) accept();
            else if (overCancel) cancel();
        }
    }

    void layout(const Gfx& g) {
        const float W = g.canvasW(), H = g.canvasH();
        const float pw = 1040, ph = 500;
        panel_ = {(W - pw) * 0.5f, (H - ph) * 0.5f - 40, pw, ph};
        field_ = {panel_.x + 56, panel_.y + 168, pw - 112, 112};
        const float bw = 230, bh = 66, by = panel_.y + ph - bh - 40;
        ok_ = {panel_.x + pw - 56 - bw, by, bw, bh};
        cancel_ = {ok_.x - 20 - bw, by, bw, bh};
    }

    // ------------------------------------------------------------ draw

    void draw(App&, Gfx& g) override {
        Fonts& f = fonts();
        const float e = easeOutCubic(show_);
        if (e <= 0.002f) return;
        layout(g);
        const float W = g.canvasW(), H = g.canvasH();
        g.rect(0, 0, W, H, Color(0, 0, 0, 0.62f * e));
        const float dy = (1 - e) * 50, dx = std::sin(t_ * 70) * 12 * shake_;
        Rect P = panel_;
        P.y += dy, P.x += dx;
        auto A = [&](Color c) { return c.alpha(e); };

        // the panel: dark glass, the orange accent line, the cream bars
        g.glow(P.x, P.y, P.w, P.h, 20, 80, Color(0, 0, 0, 0.65f * e));
        g.glow(P.x, P.y, P.w, P.h, 20, 50, kOrange.alpha(0.16f * e));
        g.roundRect(P.x, P.y, P.w, P.h, 20, Color(0.075f, 0.07f, 0.065f, 0.985f * e));
        g.roundRectOutline(P.x, P.y, P.w, P.h, 20, 1.5f, Color(1, 0.9f, 0.8f, 0.08f * e));
        g.rectGradientH(P.x + 24, P.y, P.w * 0.6f, 3, A(kOrange), kOrange.alpha(0));

        // title (an edit icon before it), the subtitle under it
        TextStyle st;
        st.size = 44, st.color = A(kOrange), st.align = kLeft | kBaseline;
        f.icons.draw(g, f.icon("edit"), P.x + 52, P.y + 98, st);
        st.size = 60, st.tracking = 0.02f, st.color = A(kCream);
        f.title.draw(g, opt_.title, P.x + 108, P.y + 100, st);
        if (!opt_.subtitle.empty()) {
            st.size = 26, st.tracking = 0.02f, st.color = A(kCream.alpha(0.6f));
            f.body.draw(g, opt_.subtitle, P.x + 110, P.y + 138, st);
        }

        drawField(g, P, e);

        // the hint and the counter under the field
        Rect F = field_;
        F.x += dx, F.y += dy;
        TextStyle hs;
        hs.size = 22, hs.align = kLeft | kMiddle, hs.color = A(kCream.alpha(0.55f));
        const float hy = F.y + F.h + 34;
        if (focus_ == kField) {
            std::string hint = digital_ ? "UP / DOWN pick  \xC2\xB7  GREEN add  \xC2\xB7  BLUE erase  \xC2\xB7  YELLOW " +
                                              std::string(kGroupName[(groupOf(cand_) + 1) % 4]) + "  \xC2\xB7  RED done"
                                        : "Type with the keyboard  \xC2\xB7  ENTER ok  \xC2\xB7  ESC cancel  \xC2\xB7  UP / DOWN letter wheel";
            TextStyle is = hs;
            is.size = 26, is.color = A(kOrange.alpha(0.8f));
            f.icons.draw(g, f.icon(digital_ ? "queue_music" : "keyboard"), F.x + 2, hy, is);
            f.body.draw(g, hint, F.x + 38, hy, hs);
        } else {
            f.body.draw(g, "Click the field or press UP to type again", F.x + 2, hy, hs);
        }
        char buf[32];
        std::snprintf(buf, sizeof buf, "%zu / %zu", u8count(text_), opt_.maxLength);
        hs.align = kRight | kMiddle;
        hs.color = u8count(text_) >= opt_.maxLength ? A(kOrangeHi) : A(kCream.alpha(0.45f));
        f.bold.draw(g, buf, F.x + F.w, hy, hs);

        drawButton(g, cancel_, dx, dy, e, "CANCEL", focus_ == kCancel, hoverCancel_, App::fretColor(Action::Back), true);
        drawButton(g, ok_, dx, dy, e, opt_.okLabel, focus_ == kOk, hoverOk_, App::fretColor(Action::Orange), canOk());
    }

    void drawField(Gfx& g, const Rect& P, float e) {
        Fonts& f = fonts();
        Rect F = field_;
        F.x += P.x - panel_.x, F.y += P.y - panel_.y;
        const bool focused = focus_ == kField;
        auto A = [&](Color c) { return c.alpha(e); };
        const float pulse = 0.5f + 0.5f * std::sin(t_ * 4.2f);
        if (focused) g.glow(F.x, F.y, F.w, F.h, 14, 22 + 8 * pulse, kOrange.alpha((0.30f + 0.15f * typed_) * e));
        g.roundRect(F.x, F.y, F.w, F.h, 14, Color(0.02f, 0.018f, 0.016f, 0.85f * e));
        g.roundRectOutline(F.x, F.y, F.w, F.h, 14, focused ? 2.5f : 1.5f,
                           focused ? A(kOrange) : A(lerp(kCream.alpha(0.15f), kOrange.alpha(0.7f), hoverField_)));

        const float size = 60, cy = F.y + F.h * 0.5f + 2;
        const float tw = f.bold.measure(text_, size, 0.01f);
        const bool wheelOn = focused && digital_;
        const float candW = wheelOn ? 74 : 0;
        // long texts scroll left so the end (and the wheel) stays in view
        const float room = F.w - 56 - candW;
        const float x0 = F.x + 28 - std::max(0.f, tw - room);
        g.pushClip(F.x + 6, F.y, F.w - 12, F.h);
        TextStyle st;
        st.size = size, st.tracking = 0.01f, st.align = kLeft | kMiddle, st.color = A(kCream);
        if (text_.empty() && !opt_.placeholder.empty() && !wheelOn) {
            st.color = A(kCream.alpha(0.28f));
            f.bold.draw(g, opt_.placeholder, F.x + 46, cy, st);
            st.color = A(kCream);
        }
        g.pushClip(F.x + 6, F.y, F.w - 12, F.h);
        f.bold.draw(g, text_, x0, cy, st);
        g.popClip();
        const float endX = x0 + tw + 4;
        if (focused && !wheelOn) {  // the keyboard caret
            const float on = std::fmod(caret_, 1.0f) < 0.55f ? 1.f : 0.f;
            g.rect(endX + 2, F.y + 24, 4, F.h - 48, kOrange.alpha(on * e));
        }
        if (wheelOn) drawWheel(g, endX + 6, F, e);
        g.popClip();
    }

    // The letter wheel: the candidate in an orange slot, its neighbours above
    // and below fading out, chevrons on the slot.
    void drawWheel(Gfx& g, float x, const Rect& F, float e) {
        Fonts& f = fonts();
        const auto& w = wheel();
        const int n = int(w.size());
        const float sw = 64, sh = F.h - 22, sy = F.y + 11;
        const float pulse = 0.5f + 0.5f * std::sin(t_ * 5);
        const float pop = 1 + 0.12f * added_;
        g.glow(x, sy, sw, sh, 10, 16 + 8 * pulse, kOrange.alpha(0.5f * e));
        g.roundRect(x - (pop - 1) * sw * 0.5f, sy - (pop - 1) * sh * 0.5f, sw * pop, sh * pop, 10,
                    lerp(kOrange, kOrangeHi, pulse * 0.4f).alpha(e));
        // the neighbours peek in the slot, above and below the candidate
        g.pushClip(x - (pop - 1) * sw * 0.5f, sy, sw * pop, sh);
        const float pitch = 36;
        for (int k = -2; k <= 2; ++k) {
            const int i = ((cand_ + k) % n + n) % n;
            const float off = (float(k) + spin_) * pitch;
            const float cy = sy + sh * 0.5f + off + 2;
            const float d = std::fabs(float(k) + spin_);
            const float a = clampf(1 - d * 0.62f, 0, 1);
            if (a <= 0.01f) continue;
            TextStyle st;
            st.align = kCenter | kMiddle, st.size = lerpf(54, 24, clampf(d, 0, 1));
            st.color = kInk.alpha(a * e);
            if (w[size_t(i)] == " ") {
                st.size *= 0.8f;
                f.icons.draw(g, f.icon("space_bar"), x + sw * 0.5f, cy, st);
            } else {
                f.bold.draw(g, w[size_t(i)], x + sw * 0.5f, cy, st);
            }
        }
        g.popClip();
        // the group, small, right of the slot
        TextStyle gs;
        gs.align = kLeft | kMiddle, gs.size = 18, gs.tracking = 0.1f, gs.color = kCream.alpha(0.4f * e);
        f.bold.draw(g, kGroupName[groupOf(cand_)], x + sw + 10, F.y + F.h - 22, gs);
    }

    void drawButton(Gfx& g, const Rect& r0, float dx, float dy, float e, const std::string& label, bool focused,
                    float hover, Color fret, bool enabled) {
        Fonts& f = fonts();
        Rect r = r0;
        r.x += dx, r.y += dy;
        const float en = enabled ? 1.f : 0.4f;
        if (focused) {
            g.glow(r.x, r.y, r.w, r.h, 12, 26, kOrange.alpha(0.5f * e * en));
            g.rectGradientH(r.x, r.y, r.w, r.h, kOrange.alpha(e * en), kOrangeHi.alpha(0.9f * e * en));
        } else {
            g.roundRect(r.x, r.y, r.w, r.h, 12, Color(1, 1, 1, (0.05f + 0.05f * hover) * e));
            g.roundRectOutline(r.x, r.y, r.w, r.h, 12, 1.5f, lerp(kCream.alpha(0.14f), kOrange.alpha(0.8f), hover).alpha(e));
        }
        // the fret pill that also presses it
        g.glow(r.x + 16, r.y + 16, 10, r.h - 32, 4, 8, fret.alpha(0.4f * e));
        g.roundRect(r.x + 16, r.y + 16, 10, r.h - 32, 4, fret.alpha(e));
        TextStyle st;
        st.align = kCenter | kMiddle, st.size = 32, st.tracking = 0.16f;
        st.color = (focused ? kInk : kCream).alpha(e * en);
        f.bold.draw(g, label, r.x + r.w * 0.5f + 8, r.y + r.h * 0.5f + 1, st);
    }

    std::vector<LegendItem> legend() const override {
        if (focus_ == kField)
            return {{Action::Confirm, "ADD LETTER"},
                    {Action::Back, "DONE TYPING"},
                    {Action::Gamepads, kGroupName[(groupOf(cand_) + 1) % 4]},
                    {Action::Blue, "ERASE"},
                    {Action::Orange, opt_.okLabel}};
        return {{Action::Confirm, "SELECT"}, {Action::Back, "CANCEL"}, {Action::Blue, "TYPE"}, {Action::Orange, opt_.okLabel}};
    }
    bool finished() const override { return done_; }

private:
    App& app_;
    TextEntryOptions opt_;
    std::string text_;
    int focus_ = kField;
    int cand_ = 0;
    bool digital_ = false, hooked_ = false, closing_ = false, done_ = false;
    float t_ = 0, caret_ = 0, show_ = 0, spin_ = 0, shake_ = 0, added_ = 0, typed_ = 0;
    float hoverOk_ = 0, hoverCancel_ = 0, hoverField_ = 0;
    Rect panel_, field_, ok_, cancel_;
};

SelfTest tUtf8("text entry: UTF-8 aware length, erase and trim", [] {
    std::string s;
    bool a = u8append(s, "Mot\xC3\xB6rhead!\n", 8);  // ö is 2 bytes; the newline is dropped
    bool ok = a && s == "Mot\xC3\xB6rhea" && u8count(s) == 8;
    u8popBack(s);
    u8popBack(s), u8popBack(s), u8popBack(s);
    ok = ok && s == "Mot\xC3\xB6";
    u8popBack(s);
    ok = ok && s == "Mot";
    std::string t = "ab";
    ok = ok && !u8append(t, "\x01\x02", 10) && t == "ab";
    return ok && trimmed("  The Jam  ") == "The Jam" && trimmed("   ").empty() && wheel().size() == 79 &&
           wheel()[size_t(kGroupStart[2])] == "0" && wheel()[size_t(kGroupStart[3])] == " " && groupOf(30) == 1;
});

}  // namespace

std::unique_ptr<Screen> makeTextEntryScreen(App& app, TextEntryOptions opt) {
    return std::make_unique<TextEntry>(app, std::move(opt));
}

}  // namespace gd00
