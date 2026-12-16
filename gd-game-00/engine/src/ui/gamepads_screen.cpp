// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Gamepads > Configure gamepads / Test gamepads: the universal Gamepad menu
// (universal_mechanisms.md 1.2.1, docs/spec-gamepad-menu.md; gd-game-10's
// port_gamepads.cpp is the model) in The Jam!'s look, an overlay panel like
// the Enhanced menu, with the instrument pictures (res/instruments,
// res/controllers) showing which button is which.
//
// CONFIGURE: left, the four players as cards (the focused one opens: on / off,
// Instrument, Bind to with Detect..., Customize inputs). Right, the player's
// instrument picture (a guitar tinted in the player's colour, the drum kit, a
// drawn gamepad, a microphone) with what is pressed lit live, and the main
// bindings as chips. Customize inputs slides the cards away: the picture
// moves left and INPUTS MAPPING comes in on the right (two slots per
// control, Require Strum, Reset to Defaults, Save / Discard); the focused
// control is ringed on the picture. Confirm on a slot waits for the next
// input of that controller (Esc cancels, Delete clears); Blue clears a slot,
// Orange saves, Back discards. Yellow opens the test view.
//
// TEST: keys and pads stop driving the menu (Esc, the mouse, or holding
// Start / Select for a second leave). The last controller touched is shown:
// its picture lights every control held, with its raw buttons and axes.
//
// Dev aid: GD00_PADS_DEMO=detect | customize[:n] | capture[:n] opens the
// configure view in that state (n: rows down the mapping), for screenshots;
// GD00_FAKE_PAD=<profile key> adds a controller (input/pads.cpp).
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/screen.h"
#include "audio/sfx.h"
#include "core/math.h"
#include "gd/core/inputs/controls.h"
#include "gd/core/inputs/drums.h"
#include "input/pads.h"
#include "render/font.h"
#include "render/gfx.h"
#include "ui/widgets.h"

namespace gd00 {
namespace {

using Ctl = gi::Control;
using IT = gi::InstrumentType;

constexpr unsigned kOrange = 0xf27a1a;
constexpr unsigned kCream = 0xf2f0ea;
const Color kPanel(0.075f, 0.07f, 0.065f, 0.985f);

constexpr unsigned kFretGreen = 0x2fbf4a, kFretRed = 0xe0332e, kFretYellow = 0xf2c81f, kFretBlue = 0x2f7fe0;
constexpr unsigned kPlayerColor[4] = {kFretBlue, kFretGreen, kFretRed, kOrange};

constexpr float kCardH = 78, kCardFieldH = 50, kCardGap = 12;
constexpr float kRowH = 52, kHeadH = 48, kRowGap = 6;

// ------------------------------------------------------------ the pictures

enum class Art { Guitar, Drums, ProDrums, Gamepad, Mic };

struct Spot {
    Ctl control;
    float x, y, r;  // in the picture's 1600 x 900 space
};

// Where each control sits on res/instruments/gd00_instrument_guitar.png.
const std::vector<Spot>& guitarSpots() {
    static const std::vector<Spot> s = {
        {Ctl::Green, 285, 470, 34}, {Ctl::Red, 353, 470, 34}, {Ctl::Yellow, 417, 470, 34}, {Ctl::Blue, 477, 470, 34},
        {Ctl::Orange, 535, 470, 34}, {Ctl::SoloGreen, 790, 470, 22}, {Ctl::SoloRed, 840, 470, 22},
        {Ctl::SoloYellow, 890, 470, 22}, {Ctl::SoloBlue, 940, 470, 22}, {Ctl::SoloOrange, 990, 470, 22},
        {Ctl::StrumUp, 1207, 449, 30}, {Ctl::StrumDown, 1207, 489, 30}, {Ctl::MenuUp, 1267, 346, 20},
        {Ctl::MenuDown, 1267, 384, 20}, {Ctl::Select, 1368, 345, 24}, {Ctl::GuitarSelect, 1368, 345, 24},
        {Ctl::Start, 1411, 321, 24}, {Ctl::GuitarStart, 1411, 321, 24}, {Ctl::Gyro, 1460, 297, 24},
        {Ctl::EffectUp, 1317, 452, 18}, {Ctl::EffectDown, 1355, 488, 18}, {Ctl::Whammy, 1487, 627, 30},
    };
    return s;
}

// res/controllers/gd00_controller_(pro_)drums.png.
const std::vector<Spot>& drumSpots() {
    static const std::vector<Spot> s = {
        {Ctl::DrumRed, 444, 618, 92}, {Ctl::DrumYellow, 668, 528, 92}, {Ctl::DrumBlue, 932, 528, 92},
        {Ctl::DrumGreen, 1155, 620, 92}, {Ctl::Kick, 1330, 828, 60}, {Ctl::CymbalYellow, 400, 248, 120},
        {Ctl::CymbalBlue, 800, 158, 120}, {Ctl::CymbalGreen, 1200, 248, 120}, {Ctl::Start, 808, 388, 12},
        {Ctl::Select, 792, 388, 12}, {Ctl::MenuUp, 760, 404, 14}, {Ctl::MenuDown, 760, 438, 14},
        {Ctl::Green, 838, 437, 12}, {Ctl::Red, 856, 420, 12}, {Ctl::Yellow, 838, 402, 12}, {Ctl::Blue, 820, 420, 12},
    };
    return s;
}

// The drawn gamepad: where each SDL button / axis sits (1600 x 900 space).
struct PadPoint {
    float x, y, r;
};
PadPoint padButtonPoint(int b) {
    switch (b) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return {1040, 467, 28};
        case SDL_GAMEPAD_BUTTON_EAST: return {1097, 410, 28};
        case SDL_GAMEPAD_BUTTON_WEST: return {983, 410, 28};
        case SDL_GAMEPAD_BUTTON_NORTH: return {1040, 353, 28};
        case SDL_GAMEPAD_BUTTON_BACK: return {740, 410, 18};
        case SDL_GAMEPAD_BUTTON_GUIDE: return {800, 348, 24};
        case SDL_GAMEPAD_BUTTON_START: return {860, 410, 18};
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return {560, 410, 56};
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return {920, 530, 52};
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return {575, 282, 30};
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return {1025, 282, 30};
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return {680, 490, 20};
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return {680, 570, 20};
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return {640, 530, 20};
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return {720, 530, 20};
        default: return {-1, -1, 0};
    }
}
PadPoint padAxisPoint(int a) {
    switch (a) {
        case SDL_GAMEPAD_AXIS_LEFTX:
        case SDL_GAMEPAD_AXIS_LEFTY: return {560, 410, 56};
        case SDL_GAMEPAD_AXIS_RIGHTX:
        case SDL_GAMEPAD_AXIS_RIGHTY: return {920, 530, 52};
        case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return {575, 212, 32};
        case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return {1025, 212, 32};
        default: return {-1, -1, 0};
    }
}

// The part of each picture worth showing (image pixels).
struct Crop {
    float x0, y0, x1, y1;
};
Crop cropOf(Art a) {
    switch (a) {
        case Art::Guitar: return {30, 190, 1590, 750};
        case Art::Drums:
        case Art::ProDrums: return {200, 90, 1480, 895};
        case Art::Gamepad: return {390, 160, 1210, 730};
        case Art::Mic: return {500, 150, 1100, 750};
    }
    return {0, 0, 1600, 900};
}

Color controlColor(Ctl c) {
    switch (c) {
        case Ctl::Green: case Ctl::SoloGreen: case Ctl::DrumGreen: case Ctl::CymbalGreen: return Color::hex(kFretGreen);
        case Ctl::Red: case Ctl::SoloRed: case Ctl::DrumRed: return Color::hex(kFretRed);
        case Ctl::Yellow: case Ctl::SoloYellow: case Ctl::DrumYellow: case Ctl::CymbalYellow: return Color::hex(kFretYellow);
        case Ctl::Blue: case Ctl::SoloBlue: case Ctl::DrumBlue: case Ctl::CymbalBlue: return Color::hex(kFretBlue);
        case Ctl::Orange: case Ctl::SoloOrange: case Ctl::Kick: return Color::hex(kOrange);
        default: return Color::hex(kCream);
    }
}

const char* instrumentIcon(IT t) {
    switch (t) {
        case IT::Guitar5: return "music_note";
        case IT::Drums: return "album";
        case IT::Vocals: return "mic";
        case IT::Gamepad: return "sports_esports";
        default: return "piano";
    }
}

std::string upper(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return s;
}

// ------------------------------------------------------------ the screen

class GamepadsScreen : public Screen {
public:
    GamepadsScreen(App& app, bool test) : app_(app), test_(test) {
        if (test_) pads().setMenuInput(false);
        knownDevices_ = pads().devices().size();
        if (const char* demo = std::getenv("GD00_PADS_DEMO"); demo && !test_) demo_ = demo;
    }
    ~GamepadsScreen() override {
        pads().setMenuInput(true);
        if (pads().editing()) pads().discardEdit();
        pads().cancelDetect();
        Gfx& g = app_.gfx();
        for (Image* i : {&guitarBase_, &guitarOverlay_, &drums_, &proDrums_}) g.destroyImage(*i);
    }

    void prepare(App& app) override {
        if (loaded_) return;
        loaded_ = true;
        Gfx& g = app.gfx();
        const std::string r = app.resDir();
        guitarBase_ = g.loadImage(r + "/instruments/gd00_instrument_guitar_base.png");
        guitarOverlay_ = g.loadImage(r + "/instruments/gd00_instrument_guitar_overlay.png");
        drums_ = g.loadImage(r + "/controllers/gd00_controller_drums.png");
        proDrums_ = g.loadImage(r + "/controllers/gd00_controller_pro_drums.png");
    }

    bool finished() const override { return closing_ && anim_ <= 0.f; }

    std::vector<LegendItem> legend() const override {
        if (test_) return {{Action::Back, "BACK  (OR HOLD START)"}};
        if (pads().capturing()) return {{Action::Back, "ESC  CANCEL"}, {Action::Blue, "DELETE  CLEAR"}};
        if (pads().detecting() >= 0) return {{Action::Back, "ESC  CANCEL"}};
        if (pads().editing()) {
            std::vector<LegendItem> l;
            const Item& it = items_.empty() ? Item{} : items_[size_t(std::clamp(rsel_, 0, int(items_.size()) - 1))];
            if (it.kind == Item::Binding) l.push_back({Action::Confirm, "BIND"});
            else if (it.kind != Item::Heading) l.push_back({Action::Confirm, "SELECT"});
            if (it.kind == Item::Binding) l.push_back({Action::Blue, "CLEAR"});
            l.push_back({Action::Orange, "SAVE"});
            l.push_back({Action::Back, "DISCARD"});
            return l;
        }
        std::vector<LegendItem> l;
        const Field f = field(lsel_);
        switch (f.kind) {
            case Field::Header: l.push_back({Action::Confirm, f.player == 0 ? "PLAYER 1" : pads().playerOn(f.player) ? "TURN OFF" : "TURN ON"}); break;
            case Field::Instrument: l.push_back({Action::Confirm, "CHANGE"}); break;
            case Field::BindTo: l.push_back({Action::Confirm, "DETECT"}); break;
            case Field::Customize: l.push_back({Action::Confirm, "CUSTOMIZE"}); break;
        }
        l.push_back({Action::Back, "BACK"});
        l.push_back({Action::Gamepads, "TEST"});
        return l;
    }

    // -------------------------------------------------------- input

    void onAction(App& app, Action a) override {
        if (closing_ || anim_ < 0.15f) return;
        if (test_) {
            if (a == Action::Back) close();
            return;
        }
        if (pads().editing()) return editAction(app, a);
        leftAction(app, a);
    }

    void update(App& app, float dt) override {
        t_ += dt;
        anim_ = closing_ ? std::max(0.f, anim_ - dt / 0.22f) : std::min(1.f, anim_ + dt / 0.32f);
        editAnim_ = approach(editAnim_, pads().editing() ? 1.f : 0.f, dt, 0.06f);
        toastT_ = std::max(0.f, toastT_ - dt);
        pulse_ = std::max(0.f, pulse_ - dt * 5);
        shake_ = std::max(0.f, shake_ - dt * 3);
        flash_ = std::max(0.f, flash_ - dt * 3);
        if (!demo_.empty() && anim_ >= 1.f) runDemo();

        // Hot plug.
        const size_t n = pads().devices().size();
        if (n != knownDevices_) {
            if (n > knownDevices_) {
                const auto ids = pads().devices();
                sfx(Sfx::LoadData);
                toast(upper(pads().name(ids.back())) + " CONNECTED");
            } else {
                sfx(Sfx::Oops);
                toast("A CONTROLLER WAS DISCONNECTED");
            }
            knownDevices_ = n;
            if (pads().editing() && !pads().connected(pads().editId())) {
                pads().discardEdit();
                rebuildItems();
            }
        }
        // A capture or a detect ended.
        Ctl c;
        bool bound;
        if (pads().takeCaptured(c, bound)) {
            sfx(bound ? Sfx::Confirm2 : Sfx::Oops);
            if (bound) flash_ = 1, flashControl_ = c;
        }
        if (wasDetecting_ >= 0 && pads().detecting() < 0) {
            const std::string id = pads().playerDevice(wasDetecting_);
            sfx(Sfx::Confirm2);
            if (!id.empty()) toast("PLAYER " + std::to_string(wasDetecting_ + 1) + "  \xC2\xB7  " + upper(pads().name(id)));
        }
        wasDetecting_ = pads().detecting();
        if (test_) {
            const std::string& last = pads().lastDevice();
            if (!last.empty() && pads().connected(last)) testDevice_ = last;
            if (testDevice_.empty() || !pads().connected(testDevice_)) {
                const std::string& p1 = pads().playerDevice(0);
                testDevice_ = pads().connected(p1) ? p1 : Pads::kKeyboard;
            }
        }

        // Smooth highlights and scrolling.
        listScroll_ = approach(listScroll_, listScrollTarget_, dt, 0.06f);
        pointer(app);
    }

    // -------------------------------------------------------- draw

    void draw(App& app, Gfx& g) override {
        (void)app;
        const float e = easeOutCubic(anim_);
        a_ = e;
        if (a_ <= 0.001f) return;
        Fonts& f = fonts();
        hits_.clear();

        g.rect(0, 0, g.canvasW(), g.canvasH(), Color(0, 0, 0, 0.55f * e));
        pw_ = std::min(1760.f, g.canvasW() - 80), ph_ = 880;
        px_ = (g.canvasW() - pw_) * 0.5f, py_ = 66 + (1 - e) * 46;
        g.glow(px_, py_, pw_, ph_, 18, 60, Color(0, 0, 0, 0.7f * e));
        g.roundRect(px_, py_, pw_, ph_, 18, kPanel.alpha(e));
        g.rectGradient(px_ + 18, py_, pw_ - 36, 150, Color(1, 1, 1, 0.035f * e), Color(1, 1, 1, 0));
        g.roundRectOutline(px_, py_, pw_, ph_, 18, 1.5f, Color(1, 1, 1, 0.08f * e));

        // Header.
        g.glow(px_ + 56, py_ + 44, 8, 70, 4, 14, C(kOrange, 0.5f));
        g.roundRect(px_ + 56, py_ + 44, 8, 70, 4, C(kOrange));
        TextStyle st;
        st.size = 64, st.color = C(kCream), st.align = kLeft | kTop, st.tracking = 0.04f;
        const char* title = test_ ? "TEST GAMEPADS" : pads().editing() ? "INPUTS MAPPING" : "GAMEPADS";
        f.title.draw(g, title, px_ + 84, py_ + 38, st);
        st = TextStyle{};
        st.size = 27, st.color = C(kCream, 0.55f), st.align = kLeft | kTop;
        std::string sub = test_ ? "Press anything on any controller: it lights up here."
                        : pads().editing() ? "Choose a control, press CONFIRM, then press the button you want for it."
                                           : "Players, instruments and buttons. Saved for each controller.";
        f.body.draw(g, sub, px_ + 86, py_ + 108, st);
        drawToast(g, px_ + pw_ - 48, py_ + 76);

        if (test_) drawTest(g);
        else drawConfigure(g);
    }

private:
    // -------------------------------------------------------- the left side

    struct Field {
        enum Kind { Header, Instrument, BindTo, Customize } kind = Header;
        int player = 0;
    };
    std::vector<Field> fields() const {
        std::vector<Field> v;
        const int open = field(lsel_).player;
        for (int p = 0; p < Pads::kPlayers; ++p) {
            v.push_back({Field::Header, p});
            if (p == open && pads().playerOn(p)) {
                v.push_back({Field::Instrument, p});
                v.push_back({Field::BindTo, p});
                v.push_back({Field::Customize, p});
            }
        }
        return v;
    }
    // lsel_ indexes a flat list where every player has its 4 rows (stable when cards open / close).
    static Field field(int sel) { return {Field::Kind(sel & 3), std::clamp(sel >> 2, 0, Pads::kPlayers - 1)}; }
    static int index(Field f) { return f.player * 4 + int(f.kind); }

    std::vector<std::string> bindOptions(int p) const {
        std::vector<std::string> v = pads().devices();
        const std::string cur = pads().playerDevice(p);
        if (!cur.empty() && std::find(v.begin(), v.end(), cur) == v.end()) v.push_back(cur);  // disconnected
        if (p > 0) v.push_back("");                                                         // none
        v.push_back("?detect");
        return v;
    }
    int bindIndex(int p) const {
        const auto v = bindOptions(p);
        auto it = std::find(v.begin(), v.end(), pads().playerDevice(p));
        return it == v.end() ? 0 : int(it - v.begin());
    }

    void moveLeft(int dir) {
        std::vector<Field> v = fields();
        int at = 0;
        for (size_t i = 0; i < v.size(); ++i)
            if (index(v[i]) == lsel_) at = int(i);
        const int to = at + dir;
        if (to < 0 || to >= int(v.size())) {
            sfx(Sfx::Oops);
            return;
        }
        sfx(dir < 0 ? Sfx::Up : Sfx::Down);
        lsel_ = index(v[size_t(to)]);
    }

    void stepField(Field f, int dir) {
        const int p = f.player;
        if (f.kind == Field::Instrument) {
            const std::string id = pads().playerDevice(p);
            if (id.empty()) return refuse("BIND A CONTROLLER FIRST");
            const auto types = Pads::instrumentsOffered();
            auto it = std::find(types.begin(), types.end(), pads().instrument(id));
            int k = it == types.end() ? 0 : int(it - types.begin());
            k = (k + dir + int(types.size())) % int(types.size());
            pads().setInstrument(id, types[size_t(k)]);
            sfx(dir < 0 ? Sfx::Up : Sfx::Down);
            pulse_ = 1;
        } else if (f.kind == Field::BindTo) {
            const auto v = bindOptions(p);
            int k = bindIndex(p);
            for (int n = 0; n < int(v.size()); ++n) {  // skip Detect while stepping
                k = (k + dir + int(v.size())) % int(v.size());
                if (v[size_t(k)] != "?detect") break;
            }
            pads().setPlayerDevice(p, v[size_t(k)]);
            sfx(dir < 0 ? Sfx::Up : Sfx::Down);
            pulse_ = 1;
        }
    }

    void leftAction(App& app, Action a) {
        Field f = field(lsel_);
        switch (a) {
            case Action::Up: moveLeft(-1); break;
            case Action::Down: moveLeft(1); break;
            case Action::Left:
            case Action::Right:
                if (f.kind == Field::Instrument || f.kind == Field::BindTo) stepField(f, a == Action::Left ? -1 : 1);
                else if (f.kind == Field::Header && f.player > 0) togglePlayer(f.player);
                break;
            case Action::Confirm: confirmField(f); break;
            case Action::Gamepads:
                sfx(Sfx::Important);
                app.push(makeGamepadsScreen(app, true));
                break;
            case Action::Back: close(); break;
            default: break;
        }
    }

    void togglePlayer(int p) {
        if (p == 0) return refuse("PLAYER 1 IS ALWAYS ON");
        pads().setPlayerOn(p, !pads().playerOn(p));
        sfx(Sfx::Select);
    }

    void confirmField(Field f) {
        switch (f.kind) {
            case Field::Header: togglePlayer(f.player); break;
            case Field::Instrument: stepField(f, 1); break;
            case Field::BindTo:
                sfx(Sfx::Select);
                pads().beginDetect(f.player);
                wasDetecting_ = f.player;
                break;
            case Field::Customize: {
                const std::string id = pads().playerDevice(f.player);
                if (id.empty() || !pads().connected(id)) return refuse("CONNECT AND BIND A CONTROLLER FIRST");
                sfx(Sfx::Important);
                pads().beginEdit(id);
                editPlayer_ = f.player;
                rebuildItems();
                rsel_ = firstSelectable();
                listScroll_ = listScrollTarget_ = 0;
                break;
            }
        }
    }

    void refuse(const std::string& why) {
        sfx(Sfx::BadChoice);
        toast(why);
        shake_ = 1;
    }

    // -------------------------------------------------------- INPUTS MAPPING

    struct Item {
        enum Kind { Heading, Binding, Strum, Reset, Save, Discard } kind = Heading;
        gi::Section section = gi::Section::General;
        Ctl control = Ctl::Start;
        float y = 0, h = 0;
    };

    void rebuildItems() {
        items_.clear();
        if (!pads().editing()) return;
        const IT t = pads().instrument(pads().editId());
        float y = 0;
        auto add = [&](Item it, float h) {
            it.y = y, it.h = h;
            y += h + kRowGap;
            items_.push_back(it);
        };
        for (const gi::Row& r : gi::mappingRows(t, Pads::caps())) {
            if (r.kind == gi::Row::Kind::MicSelect) continue;
            if (r.kind == gi::Row::Kind::Heading) add({Item::Heading, r.section, Ctl::Start}, kHeadH);
            else add({Item::Binding, r.section, r.control}, kRowH);
        }
        add({Item::Heading, gi::Section::General, Ctl::Count}, kHeadH);  // OPTIONS
        if (t == IT::Guitar5 || t == IT::Gamepad) add({Item::Strum}, kRowH);
        add({Item::Reset}, kRowH);
        listH_ = y;
        add({Item::Save}, kRowH);
        add({Item::Discard}, kRowH);
    }
    int firstSelectable() const {
        for (size_t i = 0; i < items_.size(); ++i)
            if (items_[i].kind != Item::Heading) return int(i);
        return 0;
    }
    bool pinned(const Item& it) const { return it.kind == Item::Save || it.kind == Item::Discard; }

    void editAction(App&, Action a) {
        if (items_.empty()) rebuildItems();
        if (pads().capturing()) return;
        Item& it = items_[size_t(rsel_)];
        switch (a) {
            case Action::Up:
            case Action::Down: {
                const int dir = a == Action::Up ? -1 : 1;
                int k = rsel_ + dir;
                while (k >= 0 && k < int(items_.size()) && items_[size_t(k)].kind == Item::Heading) k += dir;
                if (k < 0 || k >= int(items_.size())) {
                    sfx(Sfx::Oops);
                    break;
                }
                rsel_ = k;
                sfx(dir < 0 ? Sfx::Up : Sfx::Down);
                break;
            }
            case Action::Left:
            case Action::Right:
                if (it.kind == Item::Binding) {
                    const size_t want = a == Action::Left ? 0 : 1;
                    if (want != slot_) slot_ = want, sfx(a == Action::Left ? Sfx::Up : Sfx::Down);
                } else if (it.kind == Item::Strum) {
                    pads().setRequireStrum(pads().editId(), !pads().requireStrum(pads().editId()));
                    sfx(Sfx::Select);
                } else if (it.kind == Item::Save || it.kind == Item::Discard) {
                    rsel_ = int(items_.size()) - (a == Action::Left ? 2 : 1);
                    sfx(a == Action::Left ? Sfx::Up : Sfx::Down);
                }
                break;
            case Action::Confirm:
                switch (it.kind) {
                    case Item::Binding:
                        sfx(Sfx::Select);
                        pads().beginCapture(it.control, slot_);
                        break;
                    case Item::Strum:
                        pads().setRequireStrum(pads().editId(), !pads().requireStrum(pads().editId()));
                        sfx(Sfx::Select);
                        break;
                    case Item::Reset:
                        pads().resetBindings();
                        sfx(Sfx::Confirm2);
                        toast("DEFAULTS RESTORED (SAVE TO KEEP THEM)");
                        break;
                    case Item::Save: save(); break;
                    case Item::Discard: discard(); break;
                    default: break;
                }
                break;
            case Action::Blue:
                if (it.kind == Item::Binding) {
                    pads().clearBinding(it.control, slot_);
                    sfx(Sfx::Back);
                }
                break;
            case Action::Orange: save(); break;
            case Action::Back: discard(); break;
            default: break;
        }
        keepVisible();
    }

    void save() {
        const bool changed = pads().editDirty();
        pads().commitEdit();
        sfx(Sfx::Confirm);
        toast(changed ? "BINDINGS SAVED" : "NOTHING CHANGED");
        items_.clear();
    }
    void discard() {
        const bool changed = pads().editDirty();
        pads().discardEdit();
        sfx(Sfx::Back);
        if (changed) toast("CHANGES DISCARDED");
        items_.clear();
    }

    void keepVisible() {
        if (items_.empty()) return;
        const Item& it = items_[size_t(rsel_)];
        if (pinned(it)) return;
        float top = it.y;
        // Keep the section heading in view with its first row.
        if (rsel_ > 0 && items_[size_t(rsel_ - 1)].kind == Item::Heading) top = items_[size_t(rsel_ - 1)].y;
        const float viewH = listViewH_;
        if (top < listScrollTarget_) listScrollTarget_ = top;
        if (it.y + it.h + 14 > listScrollTarget_ + viewH) listScrollTarget_ = it.y + it.h + 14 - viewH;
        listScrollTarget_ = std::clamp(listScrollTarget_, 0.f, std::max(0.f, listH_ - viewH));
    }

    // -------------------------------------------------------- mouse

    struct Hit {
        float x, y, w, h;
        int kind;  // 0 left field, 1 mapping item, 2 slot
        int index;
        int slot;
    };

    void pointer(App& app) {
        const Pointer& p = app.pointer();
        if (!p.visible || closing_ || anim_ < 0.6f || test_ || pads().capturing() || pads().detecting() >= 0) return;
        if (p.wheel != 0 && pads().editing()) {
            listScrollTarget_ = std::clamp(listScrollTarget_ - p.wheel * 90.f, 0.f, std::max(0.f, listH_ - listViewH_));
        }
        const Hit* hit = nullptr;
        for (const Hit& h : hits_)
            if (p.x >= h.x && p.x <= h.x + h.w && p.y >= h.y && p.y <= h.y + h.h) hit = &h;
        if (!hit) return;
        if (hit->kind == 0 && !pads().editing()) {
            if (p.moved && hit->index != lsel_) {
                sfx(hit->index < lsel_ ? Sfx::Up : Sfx::Down);
                lsel_ = hit->index;
            }
            if (p.clicked) {
                const Field f = field(hit->index);
                if (f.kind == Field::Instrument || f.kind == Field::BindTo) {
                    const bool left = p.x < hit->x + hit->w * 0.62f;
                    if (f.kind == Field::BindTo && p.x > hit->x + hit->w - 60) confirmField(f);  // the detect icon
                    else stepField(f, left ? -1 : 1);
                } else confirmField(f);
            }
        } else if (hit->kind >= 1 && pads().editing()) {
            if (p.moved && (hit->index != rsel_ || (hit->kind == 2 && size_t(hit->slot) != slot_))) {
                sfx(hit->index < rsel_ || (hit->index == rsel_ && hit->slot == 0) ? Sfx::Up : Sfx::Down);
                rsel_ = hit->index;
                if (hit->kind == 2) slot_ = size_t(hit->slot);
            }
            if (p.clicked) editAction(app, Action::Confirm);
        }
    }

    // -------------------------------------------------------- drawing helpers

    Color C(unsigned hex, float a = 1) const { return Color::hex(hex, a * a_); }
    Color C(Color c) const { return c.alpha(a_); }

    void toast(const std::string& s) {
        toast_ = s;
        toastT_ = 2.6f;
    }

    void drawToast(Gfx& g, float xRight, float cy) {
        if (toastT_ <= 0) return;
        Fonts& f = fonts();
        const float life = 2.6f - toastT_;
        const float k = std::min(1.f, life / 0.18f) * std::min(1.f, toastT_ / 0.4f);
        const float slide = (1 - easeOutCubic(std::min(1.f, life / 0.25f))) * 24;
        const float size = 26, h = 50;
        const float w = f.bold.measure(toast_, size, 0.04f) + 32 + 42;
        const float x = xRight - w + slide;
        g.glow(x, cy - h * 0.5f, w, h, h * 0.5f, 26, C(kOrange, 0.45f * k));
        g.roundRect(x, cy - h * 0.5f, w, h, h * 0.5f, C(Color::hex(kOrange, k)));
        TextStyle st;
        st.size = 30, st.align = kLeft | kMiddle, st.color = C(Color(0.08f, 0.06f, 0.05f, k));
        f.icons.draw(g, f.icon("sports_esports"), x + 14, cy, st);
        st.size = size, st.tracking = 0.04f;
        f.bold.draw(g, toast_, x + 52, cy + 1, st);
    }

    void chevrons(Gfx& g, float x, float cy, float w, float hl, bool canL = true, bool canR = true) {
        Fonts& f = fonts();
        TextStyle as;
        as.size = 32, as.align = kCenter | kMiddle;
        Color ac = lerp(Color::hex(kCream, 0.5f), Color::hex(kOrange), hl);
        as.color = C(ac.alpha(canL ? 1.f : 0.25f));
        f.icons.draw(g, f.icon("chevron_left"), x + 18, cy, as);
        as.color = C(ac.alpha(canR ? 1.f : 0.25f));
        f.icons.draw(g, f.icon("chevron_right"), x + w - 18, cy, as);
    }

    // -------------------------------------------------------- configure

    void drawConfigure(Gfx& g) {
        const float ea = easeInOutCubic(editAnim_);
        const float top = py_ + 158;
        // The cards slide away while editing.
        const float cx = px_ + 48 - ea * 560, cw = 500;
        if (ea < 0.99f) drawCards(g, cx, top, cw, 1 - ea);

        // The picture: right of the cards, or left of the mapping list while editing.
        const float listW = 640;
        const float rx0 = px_ + 48 + cw + 48, rw0 = px_ + pw_ - 48 - rx0;
        const float rx1 = px_ + 48, rw1 = pw_ - 96 - listW - 44;
        const float pxr = lerpf(rx0, rx1, ea), pwr = lerpf(rw0, rw1, ea);
        const float phr = lerpf(430, 560, ea), pyr = lerpf(top, top + 70, ea);
        const std::string id = pads().editing() ? pads().editId() : pads().playerDevice(field(lsel_).player);
        const int player = pads().editing() ? editPlayer_ : field(lsel_).player;
        Ctl focus = Ctl::Count;
        if (pads().editing() && !items_.empty() && items_[size_t(rsel_)].kind == Item::Binding) focus = items_[size_t(rsel_)].control;
        drawArtBox(g, pxr, pyr, pwr, phr, id, player, focus);

        // Under the picture: the main bindings as chips (not while editing).
        if (ea < 0.99f) drawChips(g, rx0, top + 430 + 26, rw0, py_ + ph_ - 40 - (top + 430 + 26), id, 1 - ea);
        // The edited player above the picture.
        if (ea > 0.01f) drawEditBanner(g, rx1, top, rw1, id, player, ea);
        if (ea > 0.01f) drawMapping(g, px_ + pw_ - 48 - listW + (1 - ea) * 80, top, listW, py_ + ph_ - 40 - top, id, ea);
    }

    void drawCards(Gfx& g, float x, float y, float w, float alpha) {
        Fonts& f = fonts();
        const int open = field(lsel_).player;
        const bool locked = pads().editing();
        for (int p = 0; p < Pads::kPlayers; ++p) {
            const bool on = pads().playerOn(p);
            const bool isOpen = p == open && on;
            const float h = kCardH + (isOpen ? 3 * (kCardFieldH + 8) + 10 : 0);
            const float sx = (p == open) ? std::sin(shake_ * 30) * 10 * shake_ : 0;
            const float x0 = x + sx;
            const Color pc = Color::hex(kPlayerColor[p]);
            const float k = alpha * (on ? 1.f : 0.55f);
            // Card.
            const bool hdrSel = lsel_ == index({Field::Header, p});
            if (p == open) g.glow(x0, y, w, h, 14, 24, C(pc.alpha(0.22f * alpha)));
            g.roundRect(x0, y, w, h, 14, C(Color(1, 1, 1, (p == open ? 0.06f : 0.035f) * alpha)));
            g.roundRectOutline(x0, y, w, h, 14, 1.5f, C(pc.alpha((p == open ? 0.55f : 0.18f) * alpha)));
            g.roundRect(x0 + 12, y + 14, 6, kCardH - 28, 3, C(pc.alpha(k)));
            // Header row.
            if (hdrSel && !locked) {
                g.roundRect(x0 + 4, y + 4, w - 8, kCardH - 8, 11, C(Color(0.2f, 0.16f, 0.13f, 0.9f * alpha)));
                g.roundRectOutline(x0 + 4, y + 4, w - 8, kCardH - 8, 11, 2, C(kOrange, 0.9f * alpha));
            }
            TextStyle st;
            st.size = 30, st.align = kLeft | kMiddle, st.tracking = 0.06f, st.color = C(Color::hex(kCream, k));
            const float hy = y + kCardH * 0.5f;
            f.title.draw(g, "PLAYER " + std::to_string(p + 1), x0 + 34, hy - 12, st);
            // The device and instrument under the title.
            const std::string dev = pads().playerDevice(p);
            std::string line = !on ? "Off" : dev.empty() ? "No controller" : pads().name(dev);
            if (on && !dev.empty() && !pads().connected(dev)) line += "  (disconnected)";
            st = TextStyle{};
            st.size = 23, st.align = kLeft | kMiddle, st.color = C(Color::hex(kCream, 0.6f * k));
            f.body.draw(g, fit(line, 23, w - 200), x0 + 34, hy + 18, st);
            if (on && !dev.empty()) {
                TextStyle is;
                is.size = 30, is.align = kRight | kMiddle, is.color = C(pc.alpha(0.9f * k));
                f.icons.draw(g, f.icon(instrumentIcon(pads().instrument(dev))), x0 + w - 116, hy, is);
            }
            // On / off pill.
            {
                const float tw = 74, th = 34, tx = x0 + w - tw - 20, ty = hy - th * 0.5f;
                Color fill = on ? pc : Color(0.24f, 0.22f, 0.2f, 1);
                g.roundRect(tx, ty, tw, th, th * 0.5f, C(fill.alpha(alpha * (p == 0 ? 0.6f : 1.f))));
                TextStyle ps;
                ps.size = 19, ps.align = kCenter | kMiddle, ps.tracking = 0.1f;
                ps.color = C(on ? Color(0.06f, 0.05f, 0.04f, alpha) : Color::hex(kCream, 0.6f * alpha));
                f.bold.draw(g, on ? "ON" : "OFF", tx + tw * 0.5f, hy + 1, ps);
            }
            hits_.push_back({x0, y, w, kCardH, 0, index({Field::Header, p}), 0});

            if (isOpen) {
                float fy = y + kCardH + 4;
                for (Field::Kind kd : {Field::Instrument, Field::BindTo, Field::Customize}) {
                    drawField(g, x0 + 16, fy, w - 32, {kd, p}, alpha);
                    hits_.push_back({x0 + 16, fy, w - 32, kCardFieldH, 0, index({kd, p}), 0});
                    fy += kCardFieldH + 8;
                }
            }
            y += h + kCardGap;
        }
    }

    std::string fit(const std::string& s, float size, float maxW) const {
        Fonts& f = fonts();
        if (f.body.measure(s, size) <= maxW) return s;
        std::string t = s;
        while (!t.empty() && f.body.measure(t + "...", size) > maxW) t.pop_back();
        return t + "...";
    }

    void drawField(Gfx& g, float x, float y, float w, Field fd, float alpha) {
        Fonts& f = fonts();
        const bool sel = lsel_ == index(fd) && !pads().editing();
        const float h = kCardFieldH, cy = y + h * 0.5f;
        const int p = fd.player;
        if (sel) {
            g.glow(x, y, w, h, 10, 18, C(kOrange, 0.35f * alpha));
            g.roundRect(x, y, w, h, 10, C(Color(0.2f, 0.16f, 0.13f, 0.98f * alpha)));
            g.roundRectOutline(x, y, w, h, 10, 2, C(kOrange, 0.9f * alpha));
        } else {
            g.roundRect(x, y, w, h, 10, C(Color(0, 0, 0, 0.22f * alpha)));
        }
        TextStyle st;
        st.size = 20, st.align = kLeft | kMiddle, st.tracking = 0.12f;
        st.color = C(Color::hex(sel ? kOrange : kCream, (sel ? 1.f : 0.5f) * alpha));
        const std::string dev = pads().playerDevice(p);
        if (fd.kind == Field::Customize) {
            TextStyle is;
            is.size = 28, is.align = kLeft | kMiddle, is.color = C(Color::hex(sel ? kOrange : kCream, 0.8f * alpha));
            f.icons.draw(g, f.icon("tune"), x + 16, cy, is);
            st.size = 24, st.color = C(Color::hex(kCream, (sel ? 1.f : 0.85f) * alpha));
            f.bold.draw(g, "CUSTOMIZE INPUTS", x + 54, cy + 1, st);
            return;
        }
        f.bold.draw(g, fd.kind == Field::Instrument ? "INSTRUMENT" : "BIND TO", x + 16, cy + 1, st);
        const float vx = x + 160, vw = w - 160 - 8;
        std::string value;
        if (fd.kind == Field::Instrument) value = dev.empty() ? "-" : gi::instrumentTypeName(pads().instrument(dev));
        else if (pads().detecting() == p) value = "Press a button...";
        else value = dev.empty() ? "None" : pads().name(dev);
        if (fd.kind == Field::BindTo && pads().detecting() == p) {
            const float pulse = 0.55f + 0.45f * std::sin(t_ * 6);
            g.roundRect(vx, cy - 19, vw, 38, 19, C(Color::hex(kOrange, 0.25f * pulse * alpha)));
        }
        TextStyle vs;
        vs.size = 24, vs.align = kCenter | kMiddle, vs.color = C(Color::hex(sel ? 0xffffff : kCream, (sel ? 1.f : 0.85f) * alpha));
        const float pulseK = sel ? pulse_ : 0;
        vs.size += 2 * pulseK;
        f.bold.draw(g, fit(value, 24, vw - 120), vx + (vw - (fd.kind == Field::BindTo ? 44 : 0)) * 0.5f, cy + 1, vs);
        chevrons(g, vx, cy, vw - (fd.kind == Field::BindTo ? 44 : 0), sel ? 1.f : 0.f);
        if (fd.kind == Field::BindTo) {
            TextStyle is;
            is.size = 28, is.align = kCenter | kMiddle;
            is.color = C(Color::hex(sel ? kOrange : kCream, (sel ? 1.f : 0.5f) * alpha));
            f.icons.draw(g, f.icon("search"), x + w - 30, cy, is);
        }
    }

    // The main bindings of the player's instrument, as chips.
    void drawChips(Gfx& g, float x, float y, float w, float h, const std::string& id, float alpha) {
        Fonts& f = fonts();
        if (id.empty()) return;
        const IT t = pads().instrument(id);
        gi::Section sec = t == IT::Drums ? gi::Section::Drums : t == IT::Vocals ? gi::Section::Vocals : gi::Section::Guitar5;
        TextStyle st;
        st.size = 22, st.align = kLeft | kMiddle, st.tracking = 0.16f, st.color = C(Color::hex(kOrange, alpha));
        const float tw = f.title.draw(g, gi::sectionTitle(sec), x + 4, y + 14, st);
        g.rectGradientH(x + tw + 20, y + 14, w - tw - 20, 2, C(kOrange, 0.45f * alpha), C(kOrange, 0.f));
        const gi::Bindings& b = pads().bindings(id);
        const int cols = 3;
        const float gap = 10, cwid = (w - gap * (cols - 1)) / cols, ch = 44;
        int n = 0;
        for (size_t c = 0; c < gi::kControls; ++c) {
            if (gi::sectionOf(Ctl(c)) != sec) continue;
            const float cx = x + float(n % cols) * (cwid + gap), cy = y + 36 + float(n / cols) * (ch + gap);
            if (cy + ch > y + h) break;
            ++n;
            const bool down = pads().controlDown(id, Ctl(c));
            const Color cc = controlColor(Ctl(c));
            if (down) g.glow(cx, cy, cwid, ch, 10, 16, C(cc.alpha(0.5f * alpha)));
            g.roundRect(cx, cy, cwid, ch, 10, C(down ? Color(cc.r * 0.35f, cc.g * 0.35f, cc.b * 0.35f, 0.95f * alpha) : Color(1, 1, 1, 0.04f * alpha)));
            g.roundRect(cx + 10, cy + 11, 6, ch - 22, 3, C(cc.alpha(alpha)));
            TextStyle ns;
            ns.size = 21, ns.align = kLeft | kMiddle, ns.color = C(Color::hex(kCream, 0.75f * alpha));
            f.bold.draw(g, fit(upper(gi::controlName(Ctl(c))), 21, cwid * 0.5f), cx + 26, cy + ch * 0.5f + 1, ns);
            std::string v;
            for (const gi::Source& s : b[c]) v += (v.empty() ? "" : " \xC2\xB7 ") + pads().sourceName(id, s);
            ns.align = kRight | kMiddle, ns.color = C(Color::hex(kCream, (v.empty() ? 0.3f : 0.95f) * alpha));
            f.body.draw(g, fit(v.empty() ? "-" : v, 21, cwid * 0.5f - 34), cx + cwid - 12, cy + ch * 0.5f + 1, ns);
        }
    }

    void drawEditBanner(Gfx& g, float x, float y, float w, const std::string& id, int player, float alpha) {
        Fonts& f = fonts();
        const Color pc = Color::hex(kPlayerColor[player & 3]);
        g.roundRect(x, y, w, 56, 12, C(Color(1, 1, 1, 0.05f * alpha)));
        g.roundRect(x + 12, y + 12, 6, 32, 3, C(pc.alpha(alpha)));
        TextStyle st;
        st.size = 28, st.align = kLeft | kMiddle, st.tracking = 0.06f, st.color = C(Color::hex(kCream, alpha));
        const float tw = f.title.draw(g, "PLAYER " + std::to_string(player + 1), x + 32, y + 28, st);
        st = TextStyle{};
        st.size = 24, st.align = kLeft | kMiddle, st.color = C(Color::hex(kCream, 0.65f * alpha));
        f.body.draw(g, pads().name(id) + "  \xC2\xB7  " + gi::instrumentTypeName(pads().instrument(id)), x + 32 + tw + 22, y + 29, st);
        if (pads().editDirty()) {
            const float pulse = 0.65f + 0.35f * std::sin(t_ * 4.f);
            const std::string b = "UNSAVED";
            TextStyle bs;
            bs.size = 20, bs.tracking = 0.1f, bs.align = kCenter | kMiddle, bs.color = C(Color(0.08f, 0.06f, 0.05f, alpha));
            const float bw = f.bold.measure(b, 20, 0.1f) + 26;
            g.glow(x + w - bw - 14, y + 12, bw, 32, 16, 12, C(kOrange, 0.35f * pulse * alpha));
            g.roundRect(x + w - bw - 14, y + 12, bw, 32, 16, C(kOrange, 0.9f * alpha));
            f.bold.draw(g, b, x + w - 14 - bw * 0.5f, y + 29, bs);
        }
    }

    void drawMapping(Gfx& g, float x, float y, float w, float h, const std::string& id, float alpha) {
        Fonts& f = fonts();
        if (items_.empty() && pads().editing()) {
            rebuildItems();
            rsel_ = std::clamp(rsel_, 0, std::max(0, int(items_.size()) - 1));
        }
        if (items_.empty()) return;
        const float buttonsH = kRowH + 18;
        listViewH_ = h - buttonsH;
        g.pushClip(x - 20, y, w + 40, listViewH_);
        const float slotW = 170, nameW = w - 2 * slotW - 40;
        for (size_t i = 0; i < items_.size(); ++i) {
            const Item& it = items_[i];
            if (pinned(it)) continue;
            const float ry = y + it.y - listScroll_;
            if (ry + it.h < y - 10 || ry > y + listViewH_ + 10) continue;
            const bool sel = int(i) == rsel_;
            if (it.kind == Item::Heading) {
                TextStyle st;
                st.size = 24, st.color = C(Color::hex(kOrange, alpha)), st.align = kLeft | kMiddle, st.tracking = 0.16f;
                const char* t = it.control == Ctl::Count ? "OPTIONS" : gi::sectionTitle(it.section);
                const float tw = f.title.draw(g, t, x + 4, ry + it.h * 0.5f + 4, st);
                g.rectGradientH(x + tw + 20, ry + it.h * 0.5f + 4, w - tw - 20, 2, C(kOrange, 0.5f * alpha), C(kOrange, 0.f));
                continue;
            }
            const float cy = ry + it.h * 0.5f;
            if (sel) {
                g.glow(x, ry, w, it.h, 12, 20, C(kOrange, 0.38f * alpha));
                g.roundRect(x, ry, w, it.h, 12, C(Color(0.2f, 0.16f, 0.13f, 0.98f * alpha)));
                g.roundRectOutline(x, ry, w, it.h, 12, 2, C(kOrange, 0.9f * alpha));
                g.roundRect(x + 10, ry + 12, 5, it.h - 24, 2.5f, C(kOrange, alpha));
            } else {
                g.roundRect(x, ry, w, it.h, 12, C(Color(1, 1, 1, 0.035f * alpha)));
            }
            if (it.kind == Item::Binding && flash_ > 0 && it.control == flashControl_)
                g.roundRect(x, ry, w, it.h, 12, C(kOrange, 0.5f * flash_ * flash_ * alpha));
            TextStyle st;
            st.size = 25, st.align = kLeft | kMiddle, st.tracking = 0.02f;
            st.color = C(Color::hex(sel ? 0xffffff : kCream, (sel ? 1.f : 0.85f) * alpha));
            if (it.kind == Item::Binding) {
                const Color cc = controlColor(it.control);
                g.roundRect(x + 26, cy - 9, 18, 18, 5, C(cc.alpha((pads().controlDown(id, it.control) ? 1.f : 0.55f) * alpha)));
                f.bold.draw(g, fit(gi::controlName(it.control), 25, nameW - 60), x + 56, cy + 1, st);
                const auto& list = pads().bindings(id)[size_t(it.control)];
                for (size_t s = 0; s < Pads::kSlots; ++s) {
                    const float sx = x + nameW + float(s) * (slotW + 10), sw = slotW;
                    const bool slotSel = sel && s == slot_;
                    const bool cap = pads().capturingSlot(it.control, s);
                    Color bg = slotSel ? Color(0.33f, 0.21f, 0.1f, 1) : Color(0, 0, 0, 0.3f);
                    if (cap) {
                        const float pulse = 0.5f + 0.5f * std::sin(t_ * 7);
                        bg = lerp(Color(0.33f, 0.21f, 0.1f, 1), Color::hex(kOrange), pulse);
                        g.glow(sx, cy - 19, sw, 38, 10, 16, C(kOrange, 0.5f * alpha));
                    }
                    g.roundRect(sx, cy - 19, sw, 38, 10, C(bg.alpha(alpha)));
                    if (slotSel) g.roundRectOutline(sx, cy - 19, sw, 38, 10, 2, C(kOrange, alpha));
                    TextStyle vs;
                    vs.size = 21, vs.align = kCenter | kMiddle;
                    std::string v = cap ? "PRESS..." : s < list.size() ? pads().sourceName(id, list[s]) : "-";
                    vs.color = C(cap ? Color(0.08f, 0.06f, 0.05f, alpha) : Color::hex(kCream, (s < list.size() ? 0.95f : 0.3f) * alpha));
                    (cap ? f.bold : f.body).draw(g, fit(v, 21, sw - 16), sx + sw * 0.5f, cy + 1, vs);
                    hits_.push_back({sx, std::max(y, cy - 19), sw, 38, 2, int(i), int(s)});
                }
                hits_.push_back({x, std::max(y, ry), nameW, it.h, 1, int(i), int(slot_)});
            } else {
                const bool strum = it.kind == Item::Strum;
                TextStyle is;
                is.size = 28, is.align = kLeft | kMiddle, is.color = C(Color::hex(kOrange, 0.8f * alpha));
                f.icons.draw(g, f.icon(strum ? "swap_vert" : "restart_alt"), x + 24, cy, is);
                f.bold.draw(g, strum ? "Require Strum" : "Reset to Defaults", x + 64, cy + 1, st);
                if (strum) {
                    const bool on = pads().requireStrum(id);
                    const float tw = 80, th = 36, tx = x + w - tw - 20, ty = cy - th * 0.5f;
                    g.roundRect(tx, ty, tw, th, th * 0.5f, C((on ? Color::hex(kOrange) : Color(0.24f, 0.22f, 0.2f, 1)).alpha(alpha)));
                    const float kx = on ? tx + tw - th + 4 : tx + 4;
                    g.roundRect(kx, ty + 4, th - 8, th - 8, (th - 8) * 0.5f, C(Color::hex(kCream, alpha)));
                }
                hits_.push_back({x, std::max(y, ry), w, it.h, 1, int(i), 0});
            }
        }
        g.popClip();
        if (listScroll_ > 1) g.rectGradient(x - 20, y, w + 40, 22, kPanel.alpha(a_ * alpha), kPanel.alpha(0));
        if (listScroll_ < listH_ - listViewH_ - 1)
            g.rectGradient(x - 20, y + listViewH_ - 22, w + 40, 22, kPanel.alpha(0), kPanel.alpha(a_ * alpha));

        // Save / Discard, pinned.
        const float by = y + h - kRowH, bw = (w - 14) * 0.5f;
        for (int k = 0; k < 2; ++k) {
            const int idx = int(items_.size()) - 2 + k;
            const bool sel = rsel_ == idx;
            const bool isSave = k == 0;
            const float bx = x + float(k) * (bw + 14);
            const Color base = isSave ? Color::hex(kOrange) : Color(0.24f, 0.22f, 0.2f, 1);
            if (sel) g.glow(bx, by, bw, kRowH, 12, 22, C((isSave ? Color::hex(kOrange) : Color::hex(kCream)).alpha(0.4f * alpha)));
            g.roundRect(bx, by, bw, kRowH, 12, C(base.alpha((sel ? 1.f : isSave ? 0.75f : 0.8f) * alpha)));
            if (sel) g.roundRectOutline(bx, by, bw, kRowH, 12, 2, C(Color(1, 1, 1, 0.85f * alpha)));
            TextStyle st;
            st.size = 26, st.align = kCenter | kMiddle, st.tracking = 0.1f;
            st.color = C(isSave ? Color(0.08f, 0.06f, 0.05f, alpha) : Color::hex(kCream, alpha));
            f.bold.draw(g, isSave ? "SAVE" : "DISCARD", bx + bw * 0.5f, by + kRowH * 0.5f + 1, st);
            hits_.push_back({bx, by, bw, kRowH, 1, idx, 0});
        }
    }

    // -------------------------------------------------------- pictures

    Art artFor(const std::string& id) const {
        if (id.empty()) return Art::Guitar;
        switch (pads().instrument(id)) {
            case IT::Drums: return pads().profile(id) == gi::ProfileId::XInputDrums ? Art::Drums : Art::ProDrums;
            case IT::Vocals: return Art::Mic;
            case IT::Gamepad: return id == Pads::kKeyboard ? Art::Guitar : Art::Gamepad;
            default: return Art::Guitar;
        }
    }

    // The picture fitted into a box, with what is held lit and `focus` ringed.
    void drawArtBox(Gfx& g, float bx, float by, float bw, float bh, const std::string& id, int player, Ctl focus) {
        Fonts& f = fonts();
        g.roundRect(bx, by, bw, bh, 16, C(Color(0, 0, 0, 0.25f)));
        // A soft spotlight behind the instrument.
        const Color pc = Color::hex(kPlayerColor[player & 3]);
        g.glow(bx + bw * 0.25f, by + bh * 0.3f, bw * 0.5f, bh * 0.4f, bh * 0.2f, bh * 0.35f, C(pc.alpha(0.10f)), 1.f);
        if (id.empty()) {
            TextStyle st;
            st.size = 28, st.align = kCenter | kMiddle, st.color = C(kCream, 0.45f);
            f.body.draw(g, "No controller for this player: BIND TO one, or DETECT it.", bx + bw * 0.5f, by + bh * 0.5f, st);
            return;
        }
        const Art art = artFor(id);
        const Crop cr = cropOf(art);
        const float cw = cr.x1 - cr.x0, ch = cr.y1 - cr.y0;
        const float s = std::min((bw - 40) / cw, (bh - 30) / ch);
        const float ox = bx + (bw - cw * s) * 0.5f, oy = by + (bh - ch * s) * 0.5f;
        auto map = [&](float x, float y) { return std::pair<float, float>{ox + (x - cr.x0) * s, oy + (y - cr.y0) * s}; };
        auto uv = [&](const Image& img, Color tint) {
            if (!img.valid()) return;
            g.image(img, ox, oy, cw * s, ch * s, C(tint), cr.x0 / 1600.f, cr.y0 / 900.f, cr.x1 / 1600.f, cr.y1 / 900.f);
        };
        switch (art) {
            case Art::Guitar:
                // The body takes the player's colour (the base layer is a white mask).
                uv(guitarBase_, Color(pc.r * 0.85f + 0.05f, pc.g * 0.85f + 0.05f, pc.b * 0.85f + 0.05f, 1));
                uv(guitarOverlay_, Color(1, 1, 1, 1));
                break;
            case Art::Drums: uv(drums_, Color(1, 1, 1, 1)); break;
            case Art::ProDrums: uv(proDrums_, Color(1, 1, 1, 1)); break;
            case Art::Gamepad: drawGamepad(g, map, s, pc); break;
            case Art::Mic: {
                TextStyle is;
                is.size = 300 * s * 1.6f, is.align = kCenter | kMiddle, is.color = C(pc.alpha(0.9f));
                auto [mx, my] = map(800, 450);
                f.icons.draw(g, f.icon("mic"), mx, my, is);
                break;
            }
        }

        // Lit controls and the focus ring.
        struct Mark {
            float x, y, r;
            Color c;
            float lit;
            Ctl control;
        };
        std::vector<Mark> marks;
        if (art == Art::Gamepad) {
            // By source: every raw button / axis held, and the focused control's sources.
            const gi::Bindings& b = pads().bindings(id);
            for (int k = 0; k < SDL_GAMEPAD_BUTTON_COUNT; ++k) {
                PadPoint pt = padButtonPoint(k);
                if (pt.r <= 0) continue;
                Ctl owner = Ctl::Count;
                for (size_t c = 0; c < gi::kControls && owner == Ctl::Count; ++c)
                    for (const gi::Source& src : b[c])
                        if (src.kind == gi::Source::Kind::Button && src.index == k && gi::sectionOf(Ctl(c)) != gi::Section::General) owner = Ctl(c);
                const bool held = rawButtonHeld(id, k);
                const bool foc = focus != Ctl::Count && boundTo(b, focus, gi::Source::Kind::Button, k);
                if (held || foc) marks.push_back({pt.x, pt.y, pt.r, owner == Ctl::Count ? Color::hex(kCream) : controlColor(owner), held ? 1.f : 0.f, foc ? focus : Ctl::Count});
            }
            for (int k = 0; k < SDL_GAMEPAD_AXIS_COUNT; ++k) {
                PadPoint pt = padAxisPoint(k);
                const float v = rawAxis(id, k);
                const bool foc = focus != Ctl::Count && (boundTo(b, focus, gi::Source::Kind::AxisPos, k) || boundTo(b, focus, gi::Source::Kind::AxisNeg, k) ||
                                                       boundTo(b, focus, gi::Source::Kind::AxisAny, k));
                const float lit = std::clamp((std::fabs(v) - 0.2f) / 0.6f, 0.f, 1.f);
                if (lit > 0 || foc) marks.push_back({pt.x, pt.y, pt.r, foc ? controlColor(focus) : Color::hex(kCream), lit, foc ? focus : Ctl::Count});
            }
        } else if (art != Art::Mic) {
            const auto& spots = art == Art::Guitar ? guitarSpots() : drumSpots();
            for (const Spot& sp : spots) {
                if (art == Art::Drums && (sp.control == Ctl::CymbalYellow || sp.control == Ctl::CymbalBlue || sp.control == Ctl::CymbalGreen)) continue;
                const float v = sp.control == Ctl::Whammy ? pads().controlValue(id, sp.control) : pads().controlDown(id, sp.control) ? 1.f : 0.f;
                const bool foc = sp.control == focus;
                if (v > 0.05f || foc) marks.push_back({sp.x, sp.y, sp.r, controlColor(sp.control), v, foc ? focus : Ctl::Count});
            }
        }
        g.setAdditive(true);
        for (const Mark& m : marks) {
            if (m.lit <= 0) continue;
            auto [mx, my] = map(m.x, m.y);
            const float r = std::max(10.f, m.r * s);
            g.glow(mx - r, my - r, 2 * r, 2 * r, r, r * 1.4f, C(m.c.alpha(0.85f * m.lit)), 1.f);
            g.roundRect(mx - r * 0.8f, my - r * 0.8f, 1.6f * r, 1.6f * r, r * 0.8f, C(m.c.alpha(0.45f * m.lit)));
        }
        g.setAdditive(false);
        for (const Mark& m : marks) {
            if (m.control == Ctl::Count) continue;
            auto [mx, my] = map(m.x, m.y);
            const float pulse = 0.5f + 0.5f * std::sin(t_ * 5);
            const float r = std::max(12.f, m.r * s) + 6 + 4 * pulse;
            g.roundRectOutline(mx - r, my - r, 2 * r, 2 * r, r, 3, C(Color::hex(kOrange, 0.6f + 0.4f * pulse)));
            // A tag over the picture naming it.
            const std::string label = upper(gi::controlName(m.control));
            TextStyle ts;
            ts.size = 22, ts.tracking = 0.08f, ts.align = kCenter | kMiddle, ts.color = C(Color(0.08f, 0.06f, 0.05f, 1));
            const float tw = f.bold.measure(label, 22, 0.08f) + 28;
            float tx = std::clamp(mx - tw * 0.5f, bx + 10, bx + bw - tw - 10);
            float ty = my - r - 46;
            if (ty < by + 8) ty = my + r + 12;
            g.line(mx, my - r, tx + tw * 0.5f, ty + 34, 2, C(kOrange, 0.8f));
            g.glow(tx, ty, tw, 34, 17, 12, C(kOrange, 0.35f));
            g.roundRect(tx, ty, tw, 34, 17, C(kOrange));
            f.bold.draw(g, label, tx + tw * 0.5f, ty + 18, ts);
            break;  // one tag (a control can sit on two sources)
        }
    }

    static bool boundTo(const gi::Bindings& b, Ctl c, gi::Source::Kind k, int index) {
        for (const gi::Source& s : b[size_t(c)])
            if (s.kind == k && s.index == index) return true;
        return false;
    }
    static bool rawButtonHeld(const std::string& id, int b) { return pads().rawButton(id, b); }
    static float rawAxis(const std::string& id, int a) { return pads().rawAxis(id, a); }

    template <class Map>
    void drawGamepad(Gfx& g, Map map, float s, Color pc) {
        auto rr = [&](float x, float y, float w, float h, float r, Color c) {
            auto [mx, my] = map(x, y);
            g.roundRect(mx, my, w * s, h * s, r * s, C(c));
        };
        auto circle = [&](float x, float y, float r, Color c) { rr(x - r, y - r, 2 * r, 2 * r, r, c); };
        const Color body(0.17f, 0.165f, 0.16f, 1), edge(0.3f, 0.29f, 0.28f, 1), dark(0.075f, 0.075f, 0.075f, 1);
        // Triggers, then shoulders, behind the body.
        rr(510, 182, 130, 70, 28, Color(0.24f, 0.23f, 0.22f, 1)), rr(960, 182, 130, 70, 28, Color(0.24f, 0.23f, 0.22f, 1));
        rr(475, 258, 200, 52, 24, edge), rr(925, 258, 200, 52, 24, edge);
        // Grips and body, one silhouette.
        rr(452, 420, 210, 250, 105, body), rr(938, 420, 210, 250, 105, body);
        rr(440, 298, 720, 304, 150, body);
        {
            auto [mx, my] = map(440, 298);
            g.roundRectOutline(mx, my, 720 * s, 304 * s, 150 * s, 2, C(pc.alpha(0.55f)));
        }
        // Sticks, d-pad, face buttons, the middle buttons.
        circle(560, 410, 60, dark), circle(560, 410, 42, edge);
        circle(920, 530, 56, dark), circle(920, 530, 38, edge);
        rr(660, 470, 40, 120, 9, dark), rr(620, 510, 120, 40, 9, dark);
        circle(1040, 467, 28, Color::hex(kFretGreen, 0.9f)), circle(1097, 410, 28, Color::hex(kFretRed, 0.9f));
        circle(983, 410, 28, Color::hex(kFretBlue, 0.9f)), circle(1040, 353, 28, Color::hex(kFretYellow, 0.9f));
        rr(717, 399, 46, 22, 11, dark), rr(837, 399, 46, 22, 11, dark);
        circle(800, 348, 24, dark), circle(800, 348, 15, pc.alpha(0.9f));
    }

    // -------------------------------------------------------- test view

    void drawTest(Gfx& g) {
        Fonts& f = fonts();
        const float top = py_ + 158, x = px_ + 48, w = 500;
        // The controllers, the one shown lit.
        float y = top;
        for (const std::string& id : pads().devices()) {
            const bool cur = id == testDevice_;
            const int pl = pads().playerOf(id);
            const Color pc = pl >= 0 ? Color::hex(kPlayerColor[pl]) : Color::hex(kCream, 0.5f);
            if (cur) g.glow(x, y, w, 70, 14, 22, C(pc.alpha(0.3f)));
            g.roundRect(x, y, w, 70, 14, C(Color(1, 1, 1, cur ? 0.07f : 0.035f)));
            if (cur) g.roundRectOutline(x, y, w, 70, 14, 2, C(pc.alpha(0.8f)));
            g.roundRect(x + 12, y + 14, 6, 42, 3, C(pc));
            TextStyle st;
            st.size = 26, st.align = kLeft | kMiddle, st.color = C(kCream, cur ? 1.f : 0.75f);
            f.bold.draw(g, fit(pads().name(id), 26, w - 190), x + 34, y + 24, st);
            st.size = 20, st.color = C(kCream, 0.5f);
            f.body.draw(g, gi::profileInfo(pads().profile(id)).name, x + 34, y + 50, st);
            TextStyle ps;
            ps.size = 20, ps.align = kRight | kMiddle, ps.tracking = 0.1f, ps.color = C(pc);
            f.bold.draw(g, pl >= 0 ? "PLAYER " + std::to_string(pl + 1) : "NO PLAYER", x + w - 18, y + 35, ps);
            y += 70 + 10;
        }
        // Hold to leave.
        if (pads().exitHold() > 0) {
            const float k = std::min(1.f, pads().exitHold());
            g.roundRect(x, py_ + ph_ - 80, w, 10, 5, C(Color(1, 1, 1, 0.08f)));
            g.roundRect(x, py_ + ph_ - 80, w * k, 10, 5, C(kOrange));
            TextStyle st;
            st.size = 22, st.align = kLeft | kBaseline, st.color = C(kCream, 0.7f);
            f.bold.draw(g, "KEEP HOLDING TO LEAVE", x, py_ + ph_ - 90, st);
        }

        const float rx = x + w + 48, rw = px_ + pw_ - 48 - rx;
        const int pl = std::max(0, pads().playerOf(testDevice_));
        drawArtBox(g, rx, top, rw, 470, testDevice_, pl, Ctl::Count);

        // Raw input under the picture.
        float ry = top + 470 + 26;
        TextStyle hs;
        hs.size = 22, hs.align = kLeft | kMiddle, hs.tracking = 0.16f, hs.color = C(kOrange);
        float tw = f.title.draw(g, "PRESSED", rx + 4, ry + 12, hs);
        g.rectGradientH(rx + tw + 20, ry + 12, rw - tw - 20, 2, C(kOrange, 0.45f), C(kOrange, 0.f));
        float cx = rx;
        const auto pressed = pads().rawPressed(testDevice_);
        if (pressed.empty()) {
            TextStyle st;
            st.size = 23, st.align = kLeft | kMiddle, st.color = C(kCream, 0.4f);
            f.body.draw(g, "Nothing held", rx + 4, ry + 52, st);
        }
        for (const std::string& s : pressed) {
            TextStyle st;
            st.size = 22, st.align = kCenter | kMiddle, st.color = C(Color(0.08f, 0.06f, 0.05f, 1));
            const float cw = f.bold.measure(s, 22) + 30;
            if (cx + cw > rx + rw) break;
            g.roundRect(cx, ry + 34, cw, 36, 18, C(kOrange));
            f.bold.draw(g, s, cx + cw * 0.5f, ry + 53, st);
            cx += cw + 10;
        }
        const auto axes = pads().rawAxes(testDevice_);
        if (!axes.empty()) {
            ry += 96;
            tw = f.title.draw(g, "AXES", rx + 4, ry + 12, hs);
            g.rectGradientH(rx + tw + 20, ry + 12, rw - tw - 20, 2, C(kOrange, 0.45f), C(kOrange, 0.f));
            const float bw = (rw - 20) / 3;
            for (size_t i = 0; i < axes.size(); ++i) {
                const float ax = rx + float(i % 3) * (bw + 10), ay = ry + 34 + float(i / 3) * 44;
                TextStyle st;
                st.size = 19, st.align = kLeft | kMiddle, st.color = C(kCream, 0.6f);
                f.body.draw(g, axes[i].first, ax, ay + 12, st);
                const float bx = ax + 150, bwid = bw - 160;
                g.roundRect(bx, ay + 6, bwid, 12, 6, C(Color(1, 1, 1, 0.08f)));
                const float v = std::clamp(axes[i].second, -1.f, 1.f), mid = bx + bwid * 0.5f;
                const float x0 = std::min(mid, mid + v * bwid * 0.5f), x1 = std::max(mid, mid + v * bwid * 0.5f);
                g.roundRect(x0, ay + 6, std::max(2.f, x1 - x0), 12, 6, C(kOrange, 0.4f + 0.6f * std::fabs(v)));
            }
        }
    }

    // -------------------------------------------------------- misc

    void close() {
        if (closing_) return;
        sfx(Sfx::Back);
        pads().setMenuInput(true);
        closing_ = true;
    }

    void runDemo() {
        // "detect", or "customize[:n]" / "capture[:n]": n rows down the mapping first.
        std::string d = demo_;
        demo_.clear();
        int downs = 0;
        if (size_t c = d.find(':'); c != std::string::npos) downs = std::atoi(d.c_str() + c + 1), d.resize(c);
        if (d == "detect") return confirmField({Field::BindTo, 0});
        lsel_ = index({Field::Customize, 0});
        confirmField({Field::Customize, 0});
        if (!pads().editing()) return;
        for (int i = 0; i < downs; ++i) editAction(app_, Action::Down);
        if (d == "capture") pads().beginCapture(items_[size_t(rsel_)].control, 0);
    }

    App& app_;
    bool test_ = false;
    std::string demo_;
    bool loaded_ = false;
    Image guitarBase_, guitarOverlay_, drums_, proDrums_;

    float t_ = 0, anim_ = 0, a_ = 1, editAnim_ = 0;
    bool closing_ = false;
    float px_ = 0, py_ = 0, pw_ = 0, ph_ = 0;

    int lsel_ = 0;  // index(Field)
    float pulse_ = 0, shake_ = 0;
    int editPlayer_ = 0;
    int wasDetecting_ = -1;

    std::vector<Item> items_;
    int rsel_ = 0;
    size_t slot_ = 0;
    float listH_ = 0, listViewH_ = 400, listScroll_ = 0, listScrollTarget_ = 0;
    float flash_ = 0;
    Ctl flashControl_ = Ctl::Green;

    std::string toast_;
    float toastT_ = 0;
    size_t knownDevices_ = 0;
    std::string testDevice_;
    std::vector<Hit> hits_;
};

}  // namespace

std::unique_ptr<Screen> makeGamepadsScreen(App& app, bool test) { return std::make_unique<GamepadsScreen>(app, test); }

}  // namespace gd00
