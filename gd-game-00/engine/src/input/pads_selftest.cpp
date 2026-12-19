// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// Self-tests of the controllers (input/pads.h) and core/json.h: no SDL device
// needed (fake pads, events built by hand).
#include <SDL3/SDL.h>

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "app/registry.h"
#include "core/json.h"
#include "gd/core/inputs/drums.h"
#include "input/pads.h"

namespace gd00 {
namespace {

using K = gi::Source::Kind;
using C = gi::Control;

SDL_Event key(SDL_Keycode k, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.key = k, e.key.down = down;
    return e;
}

SDL_Event button(SDL_JoystickID jid, int b, bool down) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
    e.gbutton.which = jid, e.gbutton.button = Uint8(b), e.gbutton.down = down;
    return e;
}

SDL_Event axis(SDL_JoystickID jid, int a, int v) {
    SDL_Event e{};
    e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    e.gaxis.which = jid, e.gaxis.axis = Uint8(a), e.gaxis.value = Sint16(v);
    return e;
}

// The fake pads get joystick ids 0x7000 + their index (the keyboard is 0).
constexpr SDL_JoystickID kPad1 = 0x7001;

int count(const std::vector<Pads::Edge>& v, Action a, bool down) {
    int n = 0;
    for (const auto& e : v) n += (e.action == a && e.down == down);
    return n;
}

SelfTest tJson("json: parse, escapes, order, dump round trip", [] {
    Json j;
    if (!Json::parse(R"({"b": [1, 2.5, true, null], "a": "x\"é\n", "o": {}})", j)) return false;
    if (j.members().size() != 3 || j.members()[0].first != "b") return false;  // order kept
    if (j.get("b")[1].asNumber() != 2.5 || !j.get("b")[2].asBool() || j.get("b").size() != 4) return false;
    if (j.get("a").asString() != "x\"\xC3\xA9\n") return false;
    Json back;
    if (!Json::parse(j.dump(), back) || back.dump() != j.dump()) return false;
    Json bad;
    return !Json::parse("{\"a\": }", bad) && !Json::parse("[1, 2", bad) && !Json::parse("{} x", bad);
});

SelfTest tMerge("pads: a guitar's frets and the helpers merge (no double input)", [] {
    Pads& p = pads();
    p.reset();
    p.addFakeDevice("guitar", gi::ProfileId::XInputGuitar);
    std::vector<Pads::Edge> out;
    // A is a helper (Confirm) and the green fret: one Confirm.
    p.handle(button(kPad1, SDL_GAMEPAD_BUTTON_SOUTH, true), out);
    bool ok = count(out, Action::Confirm, true) == 1 && out.size() == 1;
    out.clear();
    p.handle(button(kPad1, SDL_GAMEPAD_BUTTON_SOUTH, false), out);
    ok = ok && count(out, Action::Confirm, false) == 1 && out.size() == 1;
    out.clear();
    // D-pad up: strum up, menu up and the helper, one Up.
    p.handle(button(kPad1, SDL_GAMEPAD_BUTTON_DPAD_UP, true), out);
    ok = ok && count(out, Action::Up, true) == 1 && out.size() == 1;
    p.handle(button(kPad1, SDL_GAMEPAD_BUTTON_DPAD_UP, false), out);
    // The whammy (right stick X) is not a menu input.
    out.clear();
    p.handle(axis(kPad1, SDL_GAMEPAD_AXIS_RIGHTX, 30000), out);
    ok = ok && out.empty() && p.controlValue("guitar", C::Whammy) > 0.9f;
    p.reset();
    return ok;
});

SelfTest tGamepadFrets("pads: a gamepad's bound frets drive the menus, helpers win on shared buttons", [] {
    Pads& p = pads();
    p.reset();
    p.addFakeDevice("pad", gi::ProfileId::XInputGamepad);
    std::vector<Pads::Edge> out;
    p.handle(axis(kPad1, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32000), out);  // green fret
    bool ok = count(out, Action::Confirm, true) == 1 && p.controlDown("pad", C::Green);
    p.handle(axis(kPad1, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0), out);
    out.clear();
    p.handle(button(kPad1, SDL_GAMEPAD_BUTTON_SOUTH, true), out);  // orange fret, and the Confirm helper
    ok = ok && count(out, Action::Confirm, true) == 1 && count(out, Action::Orange, true) == 0;
    p.reset();
    return ok;
});

// Five frets held at once on the keyboard (1..5, the Shift whammy too): all down.
SelfTest tFiveKeys("pads: five keyboard frets held at once", [] {
    Pads& p = pads();
    p.reset();
    std::vector<Pads::Edge> out;
    p.setMenuInput(false);
    const C frets[5] = {C::Green, C::Red, C::Yellow, C::Blue, C::Orange};
    for (SDL_Keycode k : {SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_LSHIFT}) p.handle(key(k, true), out);
    bool ok = true;
    for (C c : frets) ok = ok && p.controlDown(Pads::kKeyboard, c);
    ok = ok && p.controlValue(Pads::kKeyboard, C::Whammy) > 0.5f;
    p.handle(key(SDLK_3, false), out);
    ok = ok && !p.controlDown(Pads::kKeyboard, C::Yellow) && p.controlDown(Pads::kKeyboard, C::Orange);
    p.setMenuInput(true);
    p.reset();
    return ok;
});

SelfTest tCapture("pads: capture a key into a slot, Esc cancels, it then drives the menu", [] {
    Pads& p = pads();
    p.reset();
    std::vector<Pads::Edge> out;
    p.beginEdit(Pads::kKeyboard);
    p.beginCapture(C::Green, 1);
    p.handle(key(SDLK_G, true), out);
    const auto& b = p.bindings(Pads::kKeyboard)[size_t(C::Green)];
    bool ok = out.empty() && !p.capturing() && b.size() == 2 && b[1] == gi::Source{K::Key, int(SDLK_G)};
    C c;
    bool bound = false;
    ok = ok && p.takeCaptured(c, bound) && c == C::Green && bound;
    // The captured key is muted until released.
    p.handle(key(SDLK_G, false), out);
    ok = ok && out.empty();
    // Esc cancels without binding Esc or sending Back.
    p.beginCapture(C::Red, 0);
    p.handle(key(SDLK_ESCAPE, true), out);
    p.handle(key(SDLK_ESCAPE, false), out);
    ok = ok && out.empty() && !p.capturing() && p.bindings(Pads::kKeyboard)[size_t(C::Red)][0] == gi::Source{K::Key, int(SDLK_2)};
    ok = ok && p.editDirty();
    p.commitEdit();  // no save path: kept in memory
    // G is the green fret now: Confirm in the menus (not a helper key).
    p.handle(key(SDLK_G, true), out);
    ok = ok && count(out, Action::Confirm, true) == 1;
    p.handle(key(SDLK_G, false), out);
    p.reset();
    return ok;
});

SelfTest tDrums("pads: a drum kit's cymbal hit is captured as a cymbal", [] {
    Pads& p = pads();
    p.reset();
    p.addFakeDevice("kit", gi::ProfileId::XInputDrumsCymbals);
    std::vector<Pads::Edge> out;
    p.beginEdit("kit");
    p.beginCapture(C::CymbalYellow, 0);
    // A Rock Band 2 yellow cymbal: Y + the cymbal flag (RB) + d-pad up, in any order.
    p.handle(button(kPad1, SDL_GAMEPAD_BUTTON_NORTH, true), out);
    p.handle(button(kPad1, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true), out);
    p.handle(button(kPad1, SDL_GAMEPAD_BUTTON_DPAD_UP, true), out);
    p.update(0.1f, out);
    const auto& b = p.bindings("kit")[size_t(C::CymbalYellow)];
    bool ok = out.empty() && !b.empty() && b[0] == gi::Source{K::DrumHit, int(gi::DrumHit::YellowCymbal)};
    ok = ok && p.controlDown("kit", C::CymbalYellow) && !p.controlDown("kit", C::DrumYellow);
    p.discardEdit();
    p.reset();
    return ok;
});

SelfTest tDetect("pads: Detect binds the next device pressed to the player", [] {
    Pads& p = pads();
    p.reset();
    p.addFakeDevice("guitar", gi::ProfileId::CrkdGuitar);  // takes player 1 from the keyboard
    bool ok = p.playerDevice(0) == "guitar";
    p.setPlayerDevice(1, "");
    std::vector<Pads::Edge> out;
    p.beginDetect(1);
    p.handle(button(kPad1, SDL_GAMEPAD_BUTTON_SOUTH, true), out);
    ok = ok && out.empty() && p.detecting() < 0 && p.playerDevice(1) == "guitar" && p.playerDevice(0).empty();
    p.handle(button(kPad1, SDL_GAMEPAD_BUTTON_SOUTH, false), out);
    ok = ok && out.empty();
    p.reset();
    return ok;
});

SelfTest tSave("pads: controllers.json keeps players, instruments and bindings", [] {
    std::error_code ec;
    const std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "gd00_pads_selftest";
    std::filesystem::create_directories(dir, ec);
    const std::string d = dir.string() + "/";
    std::filesystem::remove(dir / "controllers.json", ec);
    Pads& p = pads();
    p.reset();
    p.start(d);
    p.setPlayerOn(2, true);
    p.setInstrument(Pads::kKeyboard, gi::InstrumentType::Drums);
    p.beginEdit(Pads::kKeyboard);
    p.clearBinding(C::Kick, 0);
    p.commitEdit();
    p.stop();
    p.reset();
    p.start(d);
    bool ok = p.playerOn(2) && p.instrument(Pads::kKeyboard) == gi::InstrumentType::Drums &&
              p.bindings(Pads::kKeyboard)[size_t(C::Kick)].empty() &&
              p.bindings(Pads::kKeyboard)[size_t(C::Green)].size() == 2 && p.playerDevice(0) == Pads::kKeyboard;
    p.stop();
    p.reset();
    std::filesystem::remove_all(dir, ec);
    return ok;
});

}  // namespace
}  // namespace gd00
