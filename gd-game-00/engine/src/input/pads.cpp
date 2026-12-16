// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "input/pads.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

#include "core/json.h"
#include "gd/core/inputs/devices.h"
#include "gd/core/inputs/drums.h"

namespace gd00 {

namespace {

using K = gi::Source::Kind;
using C = gi::Control;

constexpr int kCaptureMove = 19660;  // 0.6 of the range from rest: an axis is captured
constexpr float kExitHoldSecs = 1.0f;
constexpr float kDrumSettle = 0.04f;  // a drum hit's buttons arrive in a few events

uint32_t bit(Action a) { return 1u << unsigned(a); }

// The fixed menu helpers: never rebound, and they win over a binding of the same source.
Action helperKey(SDL_Keycode k) {
    switch (k) {
        case SDLK_UP: case SDLK_W: return Action::Up;
        case SDLK_DOWN: case SDLK_S: return Action::Down;
        case SDLK_LEFT: case SDLK_A: return Action::Left;
        case SDLK_RIGHT: case SDLK_D: return Action::Right;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: return Action::Confirm;
        case SDLK_ESCAPE: case SDLK_BACKSPACE: case SDLK_AC_BACK: return Action::Back;
        case SDLK_F2: case SDLK_Y: return Action::Gamepads;
        case SDLK_TAB: case SDLK_X: return Action::Blue;
        case SDLK_Q: return Action::Orange;
        default: return Action::None;
    }
}

Action helperButton(int b) {
    switch (b) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return Action::Up;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return Action::Down;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return Action::Left;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return Action::Right;
        case SDL_GAMEPAD_BUTTON_SOUTH: return Action::Confirm;
        case SDL_GAMEPAD_BUTTON_EAST: return Action::Back;
        case SDL_GAMEPAD_BUTTON_NORTH: return Action::Gamepads;
        case SDL_GAMEPAD_BUTTON_WEST: return Action::Blue;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return Action::Orange;
        case SDL_GAMEPAD_BUTTON_START: return Action::Start;
        case SDL_GAMEPAD_BUTTON_BACK: return Action::Back;
        default: return Action::None;
    }
}

// The menu action of a bound control, by the device's instrument type.
Action controlAction(C c, gi::InstrumentType t) {
    if (t == gi::InstrumentType::Vocals) {
        switch (c) {
            case C::VoxConfirm: return Action::Confirm;
            case C::VoxCancel: return Action::Back;
            case C::VoxStart: return Action::Start;
            case C::VoxUp: return Action::Up;
            case C::VoxDown: return Action::Down;
            default: return Action::None;
        }
    }
    switch (c) {
        case C::Start: return Action::Start;
        case C::MenuUp: return Action::Up;
        case C::MenuDown: return Action::Down;
        default: break;
    }
    if (t == gi::InstrumentType::Gamepad) return Action::None;  // its frets sit on the triggers and A
    switch (c) {
        case C::GuitarStart: return Action::Start;
        case C::StrumUp: return Action::Up;
        case C::StrumDown: return Action::Down;
        case C::Green: return Action::Confirm;
        case C::Red: return Action::Back;
        case C::Yellow: return Action::Gamepads;
        case C::Blue: return Action::Blue;
        case C::Orange: return Action::Orange;
        default: return Action::None;
    }
}

bool isStickAxis(int a) { return a == SDL_GAMEPAD_AXIS_LEFTX || a == SDL_GAMEPAD_AXIS_LEFTY; }

bool isHelper(const gi::Source& s) {
    if (s.kind == K::Key) return helperKey(SDL_Keycode(s.index)) != Action::None;
    if (s.kind == K::Button) return helperButton(s.index) != Action::None;
    if (s.kind == K::AxisPos || s.kind == K::AxisNeg || s.kind == K::AxisAny) return isStickAxis(s.index);
    return false;
}

const char* const kButtonNames[] = {"A", "B", "X", "Y", "Back", "Guide", "Start", "Left Stick", "Right Stick", "LB", "RB",
                                    "D-Pad Up", "D-Pad Down", "D-Pad Left", "D-Pad Right", "Misc", "Paddle 1", "Paddle 2",
                                    "Paddle 3", "Paddle 4", "Touchpad", "Misc 2", "Misc 3", "Misc 4", "Misc 5", "Misc 6"};
const char* const kAxisNames[] = {"Left Stick X", "Left Stick Y", "Right Stick X", "Right Stick Y", "LT", "RT"};
const char* const kHitNames[] = {"Red Pad", "Yellow Pad", "Blue Pad", "Green Pad", "Kick", "Yellow Cymbal", "Blue Cymbal", "Green Cymbal"};
const char* const kSoloNames[] = {"Solo Green", "Solo Red", "Solo Yellow", "Solo Blue", "Solo Orange"};

}  // namespace

Pads& pads() {
    static Pads p;
    return p;
}

// ---------------------------------------------------------------- devices

gi::GameCaps Pads::caps() {
    gi::GameCaps c;
    c.players = kPlayers, c.drums = true, c.vocals = true, c.rockBandGuitar = true;
    return c;
}

std::vector<gi::InstrumentType> Pads::instrumentsOffered() {
    std::vector<gi::InstrumentType> v = gi::instrumentsOffered(caps());
    v.erase(std::remove(v.begin(), v.end(), gi::InstrumentType::Midi), v.end());  // no MIDI input yet
    return v;
}

Pads::Dev* Pads::dev(const std::string& id) {
    for (Dev& d : devs_)
        if (d.id == id) return &d;
    return nullptr;
}
const Pads::Dev* Pads::dev(const std::string& id) const {
    for (const Dev& d : devs_)
        if (d.id == id) return &d;
    return nullptr;
}
Pads::Dev* Pads::devByJoystick(SDL_JoystickID jid) {
    for (Dev& d : devs_)
        if (!d.keyboard && d.jid == jid) return &d;
    return nullptr;
}

void Pads::start(const std::string& saveDir) {
    stop();
    path_ = saveDir.empty() ? std::string() : saveDir + "controllers.json";
    Dev kb;
    kb.id = kKeyboard, kb.name = "Keyboard", kb.keyboard = true, kb.profile = gi::ProfileId::Keyboard;
    devs_.push_back(kb);
    load();
    // Dev aid (screenshots without the hardware): GD00_FAKE_PAD=<profile key>
    // adds a controller of that profile that never presses anything.
    if (const char* fake = SDL_getenv("GD00_FAKE_PAD")) {
        gi::ProfileId p;
        if (gi::profileFromKey(fake, p)) addFakeDevice(std::string("fake-") + fake, p);
    }
    int n = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&n)) {
        for (int i = 0; i < n; ++i) open(ids[i]);
        SDL_free(ids);
    }
}

void Pads::stop() {
    for (Dev& d : devs_)
        if (d.pad) SDL_CloseGamepad(d.pad);
    devs_.clear();
    editId_.clear(), capturing_ = false, detect_ = -1;
}

void Pads::reset() {
    stop();
    conf_.clear();
    player_ = {kKeyboard, "", "", ""};
    on_ = {true, true, false, false};
    assignSaved_ = false, menuInput_ = true, exitHold_ = 0, exitSent_ = false;
    path_.clear();
    Dev kb;
    kb.id = kKeyboard, kb.name = "Keyboard", kb.keyboard = true, kb.profile = gi::ProfileId::Keyboard;
    devs_.push_back(kb);
}

std::string Pads::addFakeDevice(const std::string& id, gi::ProfileId p) {
    Dev d;
    d.id = id, d.name = gi::profileInfo(p).name, d.profile = p;
    d.jid = SDL_JoystickID(0x7000 + devs_.size());
    devs_.push_back(d);
    autoAssign(id);
    return id;
}

void Pads::open(SDL_JoystickID jid) {
    if (devByJoystick(jid)) return;
    gi::normalizeGuitarLayout(jid);
    SDL_Gamepad* p = SDL_OpenGamepad(jid);
    if (!p) return;
    const gi::DeviceIdentity ident = gi::identify(jid);
    char guid[64] = {};
    SDL_GUIDToString(SDL_GetJoystickGUIDForID(jid), guid, sizeof guid);
    std::string id = guid;
    for (int n = 2; dev(id); ++n) id = std::string(guid) + "#" + std::to_string(n);  // two of the same model
    Dev d;
    d.id = id, d.pad = p, d.jid = jid, d.name = gi::displayName(ident);
    auto it = conf_.find(id);
    d.profile = (it != conf_.end() && it->second.hasProfile) ? it->second.profile : gi::detectProfile(ident);
    conf_[id].name = d.name;
    devs_.push_back(d);
    autoAssign(id);
    SDL_Log("gd00: controller \"%s\" (%s), player %d", d.name.c_str(), gi::profileInfo(d.profile).name, playerOf(id) + 1);
}

void Pads::autoAssign(const std::string& id) {
    if (playerOf(id) >= 0) return;
    // A first pad takes player 1 from the keyboard until a player is chosen in the menu.
    if (!assignSaved_ && player_[0] == kKeyboard) {
        player_[0] = id;
        return;
    }
    for (int p = 0; p < kPlayers; ++p)
        if (playerOn(p) && (player_[size_t(p)].empty() || !connected(player_[size_t(p)]))) {
            player_[size_t(p)] = id;
            return;
        }
}

std::vector<std::string> Pads::devices() const {
    std::vector<std::string> v;
    for (const Dev& d : devs_) v.push_back(d.id);
    return v;
}

std::string Pads::name(const std::string& id) const {
    if (const Dev* d = dev(id)) return d->name;
    auto it = conf_.find(id);
    return it != conf_.end() && !it->second.name.empty() ? it->second.name : std::string("Controller");
}

bool Pads::connected(const std::string& id) const { return dev(id) != nullptr; }

gi::ProfileId Pads::profile(const std::string& id) const {
    if (const Dev* d = dev(id)) return d->profile;
    auto it = conf_.find(id);
    if (it != conf_.end() && it->second.hasProfile) return it->second.profile;
    return id == kKeyboard ? gi::ProfileId::Keyboard : gi::ProfileId::XInputGamepad;
}

// ---------------------------------------------------------------- players

void Pads::setPlayerOn(int p, bool on) {
    if (p <= 0 || p >= kPlayers) return;
    on_[size_t(p)] = on;
    save();
}

void Pads::setPlayerDevice(int p, const std::string& id) {
    if (p < 0 || p >= kPlayers) return;
    if (!id.empty())
        for (auto& d : player_)
            if (d == id) d.clear();
    player_[size_t(p)] = id;
    assignSaved_ = true;
    save();
}

int Pads::playerOf(const std::string& id) const {
    for (int p = 0; p < kPlayers; ++p)
        if (!id.empty() && player_[size_t(p)] == id) return p;
    return -1;
}

gi::InstrumentType Pads::instrument(const std::string& id) const {
    auto it = conf_.find(id);
    if (it != conf_.end() && it->second.hasType) return it->second.type;
    return gi::profileInfo(profile(id)).type;
}

void Pads::setInstrument(const std::string& id, gi::InstrumentType t) {
    Conf& c = conf_[id];
    c.hasType = true, c.type = t;
    save();
}

// ---------------------------------------------------------------- bindings

const gi::Bindings& Pads::bindings(const std::string& id) const {
    if (!editId_.empty() && id == editId_) return edit_;
    auto it = conf_.find(id);
    if (it != conf_.end() && it->second.hasBindings) return it->second.bindings;
    static std::map<gi::ProfileId, gi::Bindings> defs;
    const gi::ProfileId p = profile(id);
    auto d = defs.find(p);
    if (d == defs.end()) d = defs.emplace(p, gi::defaults(p)).first;
    return d->second;
}

bool Pads::requireStrum(const std::string& id) const {
    if (!editId_.empty() && id == editId_) return editStrum_;
    auto it = conf_.find(id);
    if (it != conf_.end() && it->second.hasStrum) return it->second.requireStrum;
    return gi::profileInfo(profile(id)).requireStrum;
}

void Pads::setRequireStrum(const std::string& id, bool on) {
    if (!editId_.empty() && id == editId_) {
        editStrum_ = on;
        return;
    }
    Conf& c = conf_[id];
    c.hasStrum = true, c.requireStrum = on;
    save();
}

std::string Pads::sourceName(const std::string& id, const gi::Source& s) const {
    switch (s.kind) {
        case K::Key: {
            const char* n = SDL_GetKeyName(SDL_Keycode(s.index));
            return n && *n ? std::string(n) : "Key " + std::to_string(s.index);
        }
        case K::Button: {
            if (const Dev* d = dev(id); d && d->pad && s.index <= SDL_GAMEPAD_BUTTON_NORTH) {
                switch (SDL_GetGamepadButtonLabel(d->pad, SDL_GamepadButton(s.index))) {
                    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross";
                    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle";
                    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square";
                    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
                    default: break;
                }
            }
            return s.index >= 0 && s.index < int(std::size(kButtonNames)) ? kButtonNames[s.index] : "Button " + std::to_string(s.index);
        }
        case K::AxisPos:
        case K::AxisNeg:
        case K::AxisAny: {
            std::string n = s.index >= 0 && s.index < int(std::size(kAxisNames)) ? kAxisNames[s.index] : "Axis " + std::to_string(s.index);
            if (s.index >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER) return n;  // triggers: one way
            return n + (s.kind == K::AxisPos ? " +" : s.kind == K::AxisNeg ? " -" : "");
        }
        case K::DrumHit: return s.index >= 0 && s.index < int(std::size(kHitNames)) ? kHitNames[s.index] : "Drum hit";
        case K::SoloFret: return s.index >= 0 && s.index < int(std::size(kSoloNames)) ? kSoloNames[s.index] : "Solo fret";
        case K::MidiNote: return "Note " + std::to_string(s.index);
        case K::MidiCc: return "CC " + std::to_string(s.index);
    }
    return "?";
}

void Pads::beginEdit(const std::string& id) {
    edit_ = bindings(id);
    editStrum_ = requireStrum(id);
    editId_ = id;
    capturing_ = false;
}

bool Pads::editDirty() const {
    if (editId_.empty()) return false;
    const std::string id = editId_;
    auto it = conf_.find(id);
    const gi::Bindings saved = (it != conf_.end() && it->second.hasBindings) ? it->second.bindings : gi::defaults(profile(id));
    const bool strum = (it != conf_.end() && it->second.hasStrum) ? it->second.requireStrum : gi::profileInfo(profile(id)).requireStrum;
    return saved != edit_ || strum != editStrum_;
}

void Pads::commitEdit() {
    if (editId_.empty()) return;
    Conf& c = conf_[editId_];
    c.hasBindings = true, c.bindings = edit_;
    c.hasStrum = true, c.requireStrum = editStrum_;
    editId_.clear();
    capturing_ = false;
    save();
}

void Pads::discardEdit() {
    editId_.clear();
    capturing_ = false;
}

void Pads::beginCapture(gi::Control c, size_t slot) {
    if (editId_.empty()) return;
    capturing_ = true;
    captureControl_ = c, captureSlot_ = std::min(slot, kSlots - 1);
    captureDrumWait_ = -1;
    if (const Dev* d = dev(editId_)) {
        captureRest_ = d->axes;
        captureDrums_ = drumBits(*d);
    }
}

void Pads::clearBinding(gi::Control c, size_t slot) {
    if (editId_.empty()) return;
    auto& list = edit_[size_t(c)];
    if (slot < list.size()) list.erase(list.begin() + long(slot));
}

void Pads::resetBindings() {
    if (editId_.empty()) return;
    edit_ = gi::defaults(profile(editId_));
    editStrum_ = gi::profileInfo(profile(editId_)).requireStrum;
}

bool Pads::takeCaptured(gi::Control& c, bool& bound) {
    if (!captured_) return false;
    captured_ = false;
    c = capturedControl_, bound = capturedBound_;
    return true;
}

// ---------------------------------------------------------------- state

bool Pads::isDrums(const Dev& d) const {
    return d.profile == gi::ProfileId::XInputDrums || d.profile == gi::ProfileId::XInputDrumsCymbals;
}

uint32_t Pads::drumBits(const Dev& d) const {
    if (d.keyboard || !isDrums(d)) return 0;
    gi::DrumButtons b;
    b.a = d.buttons[SDL_GAMEPAD_BUTTON_SOUTH], b.b = d.buttons[SDL_GAMEPAD_BUTTON_EAST];
    b.x = d.buttons[SDL_GAMEPAD_BUTTON_WEST], b.y = d.buttons[SDL_GAMEPAD_BUTTON_NORTH];
    b.leftShoulder = d.buttons[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER], b.leftStick = d.buttons[SDL_GAMEPAD_BUTTON_LEFT_STICK];
    b.rightShoulder = d.buttons[SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER], b.rightStick = d.buttons[SDL_GAMEPAD_BUTTON_RIGHT_STICK];
    b.dpadUp = d.buttons[SDL_GAMEPAD_BUTTON_DPAD_UP], b.dpadDown = d.buttons[SDL_GAMEPAD_BUTTON_DPAD_DOWN];
    return gi::decodeDrums(b, d.profile == gi::ProfileId::XInputDrumsCymbals);
}

uint32_t Pads::soloBits(const Dev& d) const {
    if (d.keyboard) return 0;
    gi::GuitarButtons g;
    g.a = d.buttons[SDL_GAMEPAD_BUTTON_SOUTH], g.b = d.buttons[SDL_GAMEPAD_BUTTON_EAST];
    g.y = d.buttons[SDL_GAMEPAD_BUTTON_NORTH], g.x = d.buttons[SDL_GAMEPAD_BUTTON_WEST];
    g.leftShoulder = d.buttons[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER], g.leftStick = d.buttons[SDL_GAMEPAD_BUTTON_LEFT_STICK];
    return gi::decodeSoloFrets(g);
}

bool Pads::sourceHeldAt(const Dev& d, const gi::Source& s, float threshold) const {
    const int t = int(threshold * 32767);
    switch (s.kind) {
        case K::Key: return d.keyboard && d.keys.count(SDL_Keycode(s.index)) > 0;
        case K::Button: return !d.keyboard && s.index >= 0 && s.index < SDL_GAMEPAD_BUTTON_COUNT && d.buttons[size_t(s.index)];
        case K::AxisPos: return !d.keyboard && s.index >= 0 && s.index < SDL_GAMEPAD_AXIS_COUNT && d.axes[size_t(s.index)] > t;
        case K::AxisNeg: return !d.keyboard && s.index >= 0 && s.index < SDL_GAMEPAD_AXIS_COUNT && d.axes[size_t(s.index)] < -t;
        case K::AxisAny: return !d.keyboard && s.index >= 0 && s.index < SDL_GAMEPAD_AXIS_COUNT && std::abs(int(d.axes[size_t(s.index)])) > t;
        case K::DrumHit: return gi::hitHeld(drumBits(d), gi::DrumHit(s.index));
        case K::SoloFret: return (soloBits(d) >> unsigned(s.index)) & 1u;
        default: return false;
    }
}

bool Pads::sourceHeld(const Dev& d, const gi::Source& s) const { return sourceHeldAt(d, s, 0.5f); }

bool Pads::controlDown(const std::string& id, gi::Control c) const {
    const Dev* d = dev(id);
    if (!d) return false;
    for (const gi::Source& s : bindings(id)[size_t(c)])
        if (sourceHeld(*d, s)) return true;
    return false;
}

float Pads::controlValue(const std::string& id, gi::Control c) const {
    const Dev* d = dev(id);
    if (!d) return 0;
    float v = 0;
    for (const gi::Source& s : bindings(id)[size_t(c)]) {
        if (s.kind == K::AxisAny || s.kind == K::AxisPos || s.kind == K::AxisNeg) {
            if (d->keyboard || s.index < 0 || s.index >= SDL_GAMEPAD_AXIS_COUNT) continue;
            const float a = d->axes[size_t(s.index)] / 32767.f;
            v = std::max(v, s.kind == K::AxisAny ? std::fabs(a) : s.kind == K::AxisPos ? std::max(0.f, a) : std::max(0.f, -a));
        } else if (sourceHeld(*d, s)) v = 1;
    }
    return std::min(1.f, v);
}

std::vector<std::string> Pads::rawPressed(const std::string& id) const {
    std::vector<std::string> v;
    const Dev* d = dev(id);
    if (!d) return v;
    if (d->keyboard) {
        for (SDL_Keycode k : d->keys) v.push_back(sourceName(id, {K::Key, int(k)}));
        return v;
    }
    for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
        if (d->buttons[size_t(b)]) v.push_back(sourceName(id, {K::Button, b}));
    const uint32_t hits = drumBits(*d);
    for (int h = 0; h < int(gi::DrumHit::Count); ++h)
        if ((hits >> unsigned(h)) & 1u) v.push_back(kHitNames[h]);
    return v;
}

std::vector<std::pair<std::string, float>> Pads::rawAxes(const std::string& id) const {
    std::vector<std::pair<std::string, float>> v;
    const Dev* d = dev(id);
    if (!d || d->keyboard) return v;
    for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a) v.emplace_back(kAxisNames[a], d->axes[size_t(a)] / 32767.f);
    return v;
}

bool Pads::rawButton(const std::string& id, int button) const {
    const Dev* d = dev(id);
    return d && !d->keyboard && button >= 0 && button < SDL_GAMEPAD_BUTTON_COUNT && d->buttons[size_t(button)];
}

float Pads::rawAxis(const std::string& id, int axis) const {
    const Dev* d = dev(id);
    return d && !d->keyboard && axis >= 0 && axis < SDL_GAMEPAD_AXIS_COUNT ? d->axes[size_t(axis)] / 32767.f : 0.f;
}

// ---------------------------------------------------------------- menus

uint32_t Pads::menuMask(const Dev& d) const {
    auto muted = [&](const gi::Source& s) { return std::find(d.muted.begin(), d.muted.end(), s) != d.muted.end(); };
    uint32_t m = 0;
    if (!menuInput_) {
        // The test view: only Esc / Backspace leave (and the hold in update()).
        if (d.keyboard)
            for (SDL_Keycode k : d.keys)
                if ((k == SDLK_ESCAPE || k == SDLK_BACKSPACE) && !muted({K::Key, int(k)})) m |= bit(Action::Back);
        return m;
    }
    if (d.keyboard) {
        for (SDL_Keycode k : d.keys)
            if (Action a = helperKey(k); a != Action::None && !muted({K::Key, int(k)})) m |= bit(a);
    } else {
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
            if (d.buttons[size_t(b)] && !muted({K::Button, b}))
                if (Action a = helperButton(b); a != Action::None) m |= bit(a);
        // The left stick as a d-pad: on past half range, off below a third.
        auto stick = [&](int axis, Action neg, Action pos) {
            const float v = d.axes[size_t(axis)] / 32767.f;
            const bool wasNeg = d.menu & bit(neg), wasPos = d.menu & bit(pos);
            if ((v < -0.5f || (wasNeg && v < -0.33f)) && !muted({K::AxisNeg, axis})) m |= bit(neg);
            if ((v > 0.5f || (wasPos && v > 0.33f)) && !muted({K::AxisPos, axis})) m |= bit(pos);
        };
        stick(SDL_GAMEPAD_AXIS_LEFTY, Action::Up, Action::Down);
        stick(SDL_GAMEPAD_AXIS_LEFTX, Action::Left, Action::Right);
    }
    const gi::InstrumentType t = instrument(d.id);
    const gi::Bindings& b = bindings(d.id);
    for (size_t c = 0; c < gi::kControls; ++c) {
        const Action a = controlAction(C(c), t);
        if (a == Action::None || (m & bit(a))) continue;
        for (const gi::Source& s : b[c])
            if (!isHelper(s) && !muted(s) && sourceHeld(d, s)) {
                m |= bit(a);
                break;
            }
    }
    return m;
}

void Pads::releaseMuted(Dev& d) {
    d.muted.erase(std::remove_if(d.muted.begin(), d.muted.end(), [&](const gi::Source& s) { return !sourceHeldAt(d, s, 0.33f); }),
                  d.muted.end());
}

void Pads::muteHeld(Dev& d) {
    auto add = [&](gi::Source s) {
        if (std::find(d.muted.begin(), d.muted.end(), s) == d.muted.end()) d.muted.push_back(s);
    };
    if (d.keyboard) {
        for (SDL_Keycode k : d.keys) add({K::Key, int(k)});
        return;
    }
    for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
        if (d.buttons[size_t(b)]) add({K::Button, b});
    for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a) {
        if (d.axes[size_t(a)] > 10000) add({K::AxisPos, a});
        if (d.axes[size_t(a)] < -10000) add({K::AxisNeg, a});
        if (std::abs(int(d.axes[size_t(a)])) > 10000) add({K::AxisAny, a});
    }
    const uint32_t hits = drumBits(d);
    for (int h = 0; h < int(gi::DrumHit::Count); ++h)
        if ((hits >> unsigned(h)) & 1u) add({K::DrumHit, h});
    const uint32_t solo = soloBits(d);
    for (int f = 0; f < 5; ++f)
        if ((solo >> unsigned(f)) & 1u) add({K::SoloFret, f});
}

void Pads::refresh(Dev& d, std::vector<Edge>& out) {
    releaseMuted(d);
    if (capturing_ || detect_ >= 0) return;  // the next input is the capture's / the detect's
    const uint32_t m = menuMask(d);
    for (unsigned a = 1; a <= unsigned(Action::Orange); ++a) {
        const uint32_t b = 1u << a;
        if ((m & b) && !(d.menu & b)) out.push_back({Action(a), true});
        if (!(m & b) && (d.menu & b)) out.push_back({Action(a), false});
    }
    d.menu = m;
}

void Pads::setMenuInput(bool on) {
    menuInput_ = on;
    exitHold_ = 0, exitSent_ = false;
    for (Dev& d : devs_) muteHeld(d);  // what is held now does nothing in the other mode
}

// Ends a capture or detect: what is held stays quiet until released.
void Pads::endInputGrab(std::vector<Edge>& out) {
    capturing_ = false, detect_ = -1, captureDrumWait_ = -1;
    for (Dev& d : devs_) {
        muteHeld(d);
        refresh(d, out);
    }
}

bool Pads::tryCapture(Dev& d, const gi::Source& s) {
    if (!capturing_ || d.id != editId_) return false;
    auto& list = edit_[size_t(captureControl_)];
    list.erase(std::remove(list.begin(), list.end(), s), list.end());
    if (captureSlot_ < list.size()) list[captureSlot_] = s;
    else list.push_back(s);
    if (list.size() > kSlots) list.resize(kSlots);
    captured_ = true, capturedBound_ = true, capturedControl_ = captureControl_;
    return true;
}

bool Pads::handle(const SDL_Event& e, std::vector<Edge>& out) {
    switch (e.type) {
        case SDL_EVENT_GAMEPAD_ADDED: open(e.gdevice.which); return true;
        case SDL_EVENT_GAMEPAD_REMOVED: {
            for (size_t i = 0; i < devs_.size(); ++i)
                if (!devs_[i].keyboard && devs_[i].jid == e.gdevice.which) {
                    for (unsigned a = 1; a <= unsigned(Action::Orange); ++a)
                        if (devs_[i].menu & (1u << a)) out.push_back({Action(a), false});
                    SDL_Log("gd00: controller \"%s\" removed", devs_[i].name.c_str());
                    if (devs_[i].pad) SDL_CloseGamepad(devs_[i].pad);
                    if (devs_[i].id == editId_) capturing_ = false;
                    devs_.erase(devs_.begin() + long(i));
                    break;
                }
            return true;
        }
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            if (e.key.repeat) return true;  // the App repeats held directions itself
            Dev* d = dev(kKeyboard);
            if (!d) return false;
            const SDL_Keycode k = e.key.key;
            const bool down = e.type == SDL_EVENT_KEY_DOWN;
            if (down) d->keys.insert(k);
            else d->keys.erase(k);
            if (down) {
                lastDevice_ = kKeyboard;
                if ((capturing_ || detect_ >= 0) && k == SDLK_ESCAPE) {
                    if (capturing_) captured_ = true, capturedBound_ = false, capturedControl_ = captureControl_;
                    endInputGrab(out);
                    return true;
                }
                if (capturing_ && editId_ == kKeyboard) {
                    if (k == SDLK_DELETE) {
                        clearBinding(captureControl_, captureSlot_);
                        captured_ = true, capturedBound_ = false, capturedControl_ = captureControl_;
                    } else tryCapture(*d, {K::Key, int(k)});
                    endInputGrab(out);
                    return true;
                }
                if (detect_ >= 0) {
                    setPlayerDevice(detect_, kKeyboard);
                    endInputGrab(out);
                    return true;
                }
            }
            refresh(*d, out);
            return true;
        }
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP: {
            Dev* d = devByJoystick(e.gbutton.which);
            if (!d || e.gbutton.button >= SDL_GAMEPAD_BUTTON_COUNT) return d != nullptr;
            const bool down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            d->buttons[e.gbutton.button] = down;
            if (down) {
                lastDevice_ = d->id;
                if (capturing_ && d->id == editId_) {
                    if (isDrums(*d)) {
                        // A drum hit is a few buttons: decide once they have all arrived.
                        captureButton_ = e.gbutton.button;
                        if (captureDrumWait_ < 0) captureDrumWait_ = kDrumSettle;
                        return true;
                    }
                    tryCapture(*d, {K::Button, int(e.gbutton.button)});
                    endInputGrab(out);
                    return true;
                }
                if (detect_ >= 0) {
                    setPlayerDevice(detect_, d->id);
                    endInputGrab(out);
                    return true;
                }
            }
            refresh(*d, out);
            return true;
        }
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
            Dev* d = devByJoystick(e.gaxis.which);
            if (!d || e.gaxis.axis >= SDL_GAMEPAD_AXIS_COUNT) return d != nullptr;
            d->axes[e.gaxis.axis] = e.gaxis.value;
            const int axis = e.gaxis.axis;
            if (capturing_ && d->id == editId_) {
                const int delta = int(e.gaxis.value) - int(captureRest_[size_t(axis)]);
                if (std::abs(delta) > kCaptureMove) {
                    K kind = delta > 0 ? K::AxisPos : K::AxisNeg;
                    if (axis >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER) kind = K::AxisPos;
                    else if (captureControl_ == C::Whammy || captureControl_ == C::Gyro) kind = K::AxisAny;
                    tryCapture(*d, {kind, axis});
                    endInputGrab(out);
                }
                return true;
            }
            if (detect_ >= 0) {
                if (std::abs(int(e.gaxis.value)) > kCaptureMove && axis >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER) {
                    setPlayerDevice(detect_, d->id);
                    endInputGrab(out);
                }
                return true;
            }
            refresh(*d, out);
            return true;
        }
        default: return false;
    }
}

void Pads::update(float dt, std::vector<Edge>& out) {
    if (capturing_ && captureDrumWait_ >= 0) {
        captureDrumWait_ -= dt;
        if (captureDrumWait_ < 0) {
            if (Dev* d = dev(editId_)) {
                const uint32_t hits = drumBits(*d) & ~captureDrums_;
                int best = -1;
                for (int h = int(gi::DrumHit::Count) - 1; h >= 0 && best < 0; --h)  // a cymbal over its pad
                    if ((hits >> unsigned(h)) & 1u) best = h;
                if (best >= 0) tryCapture(*d, {K::DrumHit, best});
                else tryCapture(*d, {K::Button, captureButton_});
            }
            endInputGrab(out);
        }
    }
    if (!menuInput_) {
        bool held = false;
        for (const Dev& d : devs_)
            if (!d.keyboard && (d.buttons[SDL_GAMEPAD_BUTTON_START] || d.buttons[SDL_GAMEPAD_BUTTON_BACK])) held = true;
        if (!held) exitHold_ = 0, exitSent_ = false;
        else if (!exitSent_) {
            exitHold_ += dt;
            if (exitHold_ >= kExitHoldSecs) {
                exitSent_ = true;
                out.push_back({Action::Back, true});
                out.push_back({Action::Back, false});
            }
        }
    }
}

// ---------------------------------------------------------------- controllers.json

void Pads::load() {
    if (path_.empty()) return;
    size_t size = 0;
    void* data = SDL_LoadFile(path_.c_str(), &size);
    if (!data) return;  // first run: the defaults
    std::string text(static_cast<const char*>(data), size);
    SDL_free(data);
    Json root;
    std::string err;
    if (!Json::parse(text, root, &err) || !root.isObject()) {
        SDL_Log("gd00: controllers.json: %s", err.c_str());
        return;
    }
    const Json& players = root.get("players");
    if (players.isArray()) {
        assignSaved_ = true;
        for (size_t p = 0; p < size_t(kPlayers) && p < players.size(); ++p) {
            if (p > 0) on_[p] = players[p].get("on").asBool(on_[p]);
            player_[p] = players[p].get("device").asString();
        }
    }
    const Json& devs = root.get("devices");
    for (const auto& [id, d] : devs.members()) {
        if (!d.isObject()) continue;
        Conf c;
        c.name = d.get("name").asString();
        if (gi::profileFromKey(d.get("profile").asString(), c.profile)) c.hasProfile = true;
        if (gi::instrumentTypeFromKey(d.get("instrument").asString(), c.type)) c.hasType = true;
        if (d.get("require_strum").type() == Json::Type::Bool) c.hasStrum = true, c.requireStrum = d.get("require_strum").asBool();
        const Json& bj = d.get("bindings");
        if (bj.isObject()) {
            // A control saved empty stays unbound; one missing takes the default.
            const gi::ProfileId p = c.hasProfile ? c.profile : id == kKeyboard ? gi::ProfileId::Keyboard : gi::ProfileId::XInputGamepad;
            const gi::Bindings def = gi::defaults(p);
            c.hasBindings = true;
            for (size_t k = 0; k < gi::kControls; ++k) {
                const Json& list = bj.get(gi::controlKey(C(k)));
                if (!list.isArray()) {
                    c.bindings[k] = def[k];
                    continue;
                }
                for (size_t i = 0; i < list.size() && c.bindings[k].size() < kSlots; ++i) {
                    K kind;
                    if (gi::sourceKindFromKey(list[i].get("kind").asString(), kind) && list[i].get("index").type() == Json::Type::Number)
                        c.bindings[k].push_back({kind, list[i].get("index").asInt()});
                }
            }
        }
        conf_[id] = c;
    }
}

bool Pads::save() const {
    if (path_.empty()) return false;
    Json root = Json::object();
    root.set("version", 2);
    Json players = Json::array();
    for (int p = 0; p < kPlayers; ++p) {
        Json pj = Json::object();
        pj.set("on", playerOn(p));
        pj.set("device", player_[size_t(p)]);
        players.push(pj);
    }
    root.set("players", players);
    Json devs = Json::object();
    for (const auto& [id, c] : conf_) {
        Json d = Json::object();
        if (!c.name.empty()) d.set("name", c.name);
        if (c.hasProfile) d.set("profile", gi::profileInfo(c.profile).key);
        if (c.hasType) d.set("instrument", gi::instrumentTypeKey(c.type));
        if (c.hasStrum) d.set("require_strum", c.requireStrum);
        if (c.hasBindings) {
            Json bj = Json::object();
            for (size_t k = 0; k < gi::kControls; ++k) {
                Json list = Json::array();
                for (const gi::Source& s : c.bindings[k]) {
                    Json sj = Json::object();
                    sj.set("kind", gi::sourceKindKey(s.kind));
                    sj.set("index", s.index);
                    list.push(sj);
                }
                bj.set(gi::controlKey(C(k)), list);
            }
            d.set("bindings", bj);
        }
        devs.set(id, d);
    }
    root.set("devices", devs);
    const std::string tmp = path_ + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            SDL_Log("gd00: could not write %s", tmp.c_str());
            return false;
        }
        out << root.dump() << "\n";
        if (!out) return false;
    }
    std::remove(path_.c_str());
    if (std::rename(tmp.c_str(), path_.c_str()) != 0) {
        SDL_Log("gd00: could not save %s", path_.c_str());
        return false;
    }
    return true;
}

}  // namespace gd00
