// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "input/input.h"

#if defined(__linux__)
#include <fcntl.h>
#include <linux/input.h>
#include <unistd.h>
#endif
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

#include "app_ids.h"
#include "data/json.h"
#include "input/midi_in.h"
#include "gd/core/inputs/devices.h"
#include "gd/core/inputs/profiles.h"
#include "gd/core/inputs/devices.h"
#include "gd/core/inputs/profiles.h"
#include "platform/paths.h"

namespace {

using Kind = Input::Source::Kind;
using C = Input::Control;

std::string lower(const char* s) {
    std::string n = s ? s : "";
    for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return n;
}

// The USB product string of a controller, lower case ("" when unknown or not
// Linux). Wired XInput guitars and drum kits often reuse the Xbox 360 pad's
// USB id (045e:028e) and SDL then names them "Xbox 360 Controller" and types
// them as a plain gamepad; on Linux the xpad driver hides the XInput subtype
// too, and some (the CRKD Guitar) leave it out of their descriptor. Their USB
// product string still says what they are ("CRKD Guitar"), so read it from
// sysfs through the device's /dev/input/eventN path (wave 12,
// docs/gamepad-profiles.md). On Windows XInput reports the subtype, so SDL
// already types such a guitar as GUITAR.
std::string usbProduct(SDL_JoystickID id, bool keepCase = false) {
#if defined(__linux__) && !defined(__ANDROID__)
    const char* path = SDL_GetJoystickPathForID(id);
    if (!path || std::string(path).rfind("/dev/input/", 0) != 0) return "";
    std::string dir = "/sys/class/input/" + std::string(path).substr(11) + "/device";
    for (int up = 0; up < 8; ++up, dir += "/..") {
        std::ifstream vid(dir + "/idVendor");
        if (!vid) continue;
        std::ifstream f(dir + "/product");
        std::string s;
        std::getline(f, s);
        return keepCase ? s : lower(s.c_str());
    }
#else
    (void)id, (void)keepCase;
#endif
    return "";
}

// Xbox 360 guitars, GH2's native controller (joypad.dta's ro_guitar_xbox,
// detected by the XInput guitar type kJoypadXboxGuitar [C]): the Guitar Hero
// (RedOctane 0x1430) and Rock Band (Harmonix 0x1bad) guitars, or anything SDL
// types as a guitar. On Linux
// the xpad driver reports the Rock Band one as a plain Xbox 360 pad (type
// GAMEPAD), so the vendor decides.
bool isXboxGuitar(SDL_JoystickID id) {
    if (SDL_GetJoystickTypeForID(id) == SDL_JOYSTICK_TYPE_GUITAR) return true;
    if (usbProduct(id).find("guitar") != std::string::npos) return true;  // CRKD Guitar & co. on a 045e:028e id
    uint16_t vendor = SDL_GetGamepadVendorForID(id);
    SDL_GamepadType type = SDL_GetGamepadTypeForID(id);
    return (vendor == 0x1bad || vendor == 0x1430) && (type == SDL_GAMEPAD_TYPE_XBOX360 || type == SDL_GAMEPAD_TYPE_XBOXONE);
}

// The HID Rock Band guitars by USB id (Harmonix PS3 / Wii, Mad Catz and PDP
// Rock Band 4 guitars).
bool isHidRockBandGuitar(SDL_JoystickID id) {
    static const std::pair<uint16_t, uint16_t> kIds[] = {
        {0x12ba, 0x0200}, {0x1bad, 0x0004}, {0x1bad, 0x3010}, {0x0738, 0x8261},
        {0x0e6f, 0x0173}, {0x0e6f, 0x0248}, {0x0738, 0x4161}, {0x0e6f, 0x0170}};
    uint16_t vendor = SDL_GetGamepadVendorForID(id), product = SDL_GetGamepadProductForID(id);
    for (const auto& [v, p] : kIds)
        if (vendor == v && product == p) return true;
    return false;
}

// A microphone that reaches SDL as a HID / joystick: the Rock Band and
// SingStar USB mics present a small control interface beside their USB-audio
// one, and SDL enumerates that as a buttonless (or nearly so) "gamepad". It
// must be routed to the Vocals part, never opened as a dead guitar that
// steals a player slot and plays no notes. [I] The reliable signal is the
// device name SDL gives; the USB ids are the common SingStar / Logitech and
// Harmonix Rock Band mics (not all verified on hardware). The voice itself
// is captured through gd-engine-core's audio input (VocalInput), not this
// HID device; this only makes the seat first-class.
bool isRockBandMic(SDL_JoystickID id, const char* name) {
    static const std::pair<uint16_t, uint16_t> kIds[] = {
        {0x1415, 0x0000},  // Sony / Logitech SingStar & Rock Band wired USB mic (Nam Tai)
        {0x12ba, 0x00ff},  // Harmonix / RedOctane USB microphone [I]
    };
    uint16_t vendor = SDL_GetGamepadVendorForID(id), product = SDL_GetGamepadProductForID(id);
    for (const auto& [v, p] : kIds)
        if (vendor == v && product == p) return true;
    const std::string n = lower(name);
    return n.find("microphone") != std::string::npos || n.find("singstar") != std::string::npos ||
           n.find("rock band mic") != std::string::npos;
}

// A PS2 guitar through a USB adapter (GH2's ro_guitar joypad type, played
// as beatmatch_controller.dta's `guitar`): a guitar by name that is neither
// an Xbox nor a Rock Band guitar [I: joypad.dta detects ro_guitar by its
// sticks on PC; SDL only gives the name].
bool isPs2Guitar(SDL_Gamepad* pad) {
    std::string n = lower(SDL_GetGamepadName(pad));
    return n.find("guitar") != std::string::npos && n.find("rock band") == std::string::npos &&
           n.find("harmonix") == std::string::npos && n.find("xbox") == std::string::npos;
}

// Santroller (open-source guitar controller boards): XInput by default, and
// Xbox-guitar buttons in any of its modes. Its drums and other kinds say so by name.
bool isSantrollerGuitar(SDL_Gamepad* pad) {
    std::string n = lower(SDL_GetGamepadName(pad));
    if (n.find("santroller") == std::string::npos) return false;
    for (const char* other : {"drum", "dance", "turntable", "dj", "keyboard", "wheel", "stage kit"})
        if (n.find(other) != std::string::npos) return false;
    return true;
}

// SDL has no gamepad mappings for the HID Rock Band guitars: the Xbox-guitar
// layout (A green, B red, Y yellow, X blue, left shoulder orange, d-pad
// strum, right stick X whammy). [I] Button and axis numbers follow the
// common PS3 / Wii guitar HID report (blue 0, green 1, red 2, yellow 3,
// orange 4, tilt 5, select 8, start 9); not checked on hardware.
const char* const kRockBandMappings[] = {
    "03000000ba1200000002000000000000,Harmonix Guitar for PlayStation 3,a:b1,b:b2,x:b0,y:b3,leftshoulder:b4,"
    "rightshoulder:b5,back:b8,start:b9,guide:b12,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,rightx:a2,righty:a3,",
    "03000000ad1b00000400000000000000,Harmonix Guitar for Nintendo Wii,a:b1,b:b2,x:b0,y:b3,leftshoulder:b4,"
    "rightshoulder:b5,back:b8,start:b9,guide:b12,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,rightx:a2,righty:a3,",
    "03000000ad1b00001030000000000000,Harmonix Guitar for Nintendo Wii (RB2),a:b1,b:b2,x:b0,y:b3,leftshoulder:b4,"
    "rightshoulder:b5,back:b8,start:b9,guide:b12,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,rightx:a2,righty:a3,",
};

// Touch (menu units): the pause corner's area (top right, or mirrored top
// left); the HUD's Star Power meter area deploys.
constexpr float kPauseX0 = 1160, kPauseY1 = 110;
constexpr float kMeterX0 = 900, kMeterX1 = 1200, kMeterY0 = 430;
constexpr uint64_t kChordNs = 30000000;   // fingers this close strum once
constexpr uint64_t kTwoFingerNs = 250000000;
constexpr float kSlide = 22;              // a finger that moves farther slides (no tap)
constexpr float kSwipe = 60;              // a two-finger swipe moves both fingers this far up or down
// [I] The on-screen buttons sit at the right edge, where the menus have the
// least to show (menu units); the song's pause button in the pause corner.
constexpr float kButtonX = 1246, kButtonR = 30, kPauseR = 28;
constexpr uint64_t kSameNs = 80000000;    // the same press from two devices (menus)

// controllers.json, version 2 (0.1.8, the universal controls) by Input::Control.
// controllers.json keys by control: gdcore_inputs (the first 15 as ever).
const char* controlKey(size_t c) { return gd::core::inputs::controlKey(Input::Control(c)); }
// Version 1 (0.1.7 and older) keys that carry over: star_power is the gyro
// trigger, its start both Starts. Its "select" was the menus' confirm, its
// "back" / "menu_left" / "menu_right" are the built-in helpers now: dropped.
const std::pair<const char*, Input::Control> kLegacyKeys[] = {
    {"green", Input::Control::Green},       {"red", Input::Control::Red},         {"yellow", Input::Control::Yellow},
    {"blue", Input::Control::Blue},         {"orange", Input::Control::Orange},   {"strum_up", Input::Control::StrumUp},
    {"strum_down", Input::Control::StrumDown}, {"whammy", Input::Control::Whammy}, {"star_power", Input::Control::Gyro},
    {"start", Input::Control::Start},       {"start", Input::Control::GuitarStart}, {"menu_up", Input::Control::MenuUp},
    {"menu_down", Input::Control::MenuDown}};
const char* const kKindKeys[] = {"button", "axis_pos", "axis_neg", "axis_any", "key", "midi_note", "midi_cc"};
constexpr size_t kKinds = 7;
// controllers.json "type" values, by Input::Profile (Keyboard is not a choice).
const char* const kTypeKeys[] = {"xbox_guitar", "xbox_guitar_old", "ps2_guitar", "rock_band", "gamepad"};
// The profiles a pad can be (owner spec 12-07 §1.1, docs/gamepad-profiles.md):
// the spec's pad profiles from gdcore_inputs, then this game's own guitar
// types. Each sets the pad's layout (its Profile); controllers.json saves the
// key as "profile". The Gamepad menu's Profile row cycles Auto + these.
namespace core = gd::core::inputs;
struct NamedProfile {
    std::string key, name;
    int profile;  // Input::Profile: XboxGuitar 0, XboxGuitarOld 1, Ps2Guitar 2, RockBand 3, Joypad 4
};
const std::vector<NamedProfile>& padProfiles() {
    auto core = [](core::ProfileId id, int p) { return NamedProfile{core::profileInfo(id).key, core::profileInfo(id).name, p}; };
    static const std::vector<NamedProfile> v = {
        core(core::ProfileId::XInputGuitar, 0), core(core::ProfileId::XInputGamepad, 4), core(core::ProfileId::XInput8BitDo, 4),
        core(core::ProfileId::CrkdGuitar, 0),    {"xbox_guitar_old", "Xbox Guitar (old layout)", 1},
        {"ps2_guitar", "PS2 Guitar (adapter)", 2}, {"rock_band_hid", "Rock Band Guitar (PS3 / Wii / RB4)", 3},
    };
    return v;
}
const NamedProfile* padProfile(const std::string& key) {
    for (const NamedProfile& n : padProfiles())
        if (key == n.key) return &n;
    return nullptr;
}
const NamedProfile* padProfileOf(int profile, const std::string& prefer) {
    if (const NamedProfile* n = padProfile(prefer); n && n->profile == profile) return n;
    for (const NamedProfile& n : padProfiles())
        if (n.profile == profile) return &n;
    return nullptr;
}
constexpr size_t kRawEvents = 400;

Input::Source btn(SDL_GamepadButton b) { return {Kind::Button, int(b)}; }
Input::Source axis(Kind k, SDL_GamepadAxis a) { return {k, int(a)}; }
Input::Source key(SDL_Keycode k) { return {Kind::Key, int(k)}; }

}  // namespace

const char* Input::controlName(Control c) { return gd::core::inputs::controlName(c); }

const char* Input::instrumentName(Instrument i) {
    switch (i) {
    case Instrument::Guitar: return "5 Fret Guitar";
    case Instrument::Gamepad: return "Gamepad";
    case Instrument::Midi: return "Generic MIDI";
    case Instrument::Drums: return "Drums";
    case Instrument::Vocals: return "Vocals (microphone)";
    }
    return "";
}

const char* Input::profileName(Profile p) {
    switch (p) {
    case Profile::XboxGuitar: return "Xbox 360 guitar";
    case Profile::XboxGuitarOld: return "Xbox guitar (old layout)";
    case Profile::Ps2Guitar: return "PS2 guitar (adapter)";
    case Profile::RockBand: return "Rock Band guitar";
    case Profile::Joypad: return "Gamepad";
    case Profile::Keyboard: return "Keyboard";
    case Profile::Midi: return "Generic MIDI";
    }
    return "";
}

// The default bindings (universal_mechanisms.md 1.1.4): the doc's keyboard
// and XInput tables; the guitars as GH2's layouts; Generic MIDI starts empty
// (the player binds it). kPad_* -> SDL: kPad_X A (south), kPad_Tri B (east),
// kPad_Circle Y (north), kPad_Square X (west) on Xbox pads and guitars [I,
// see input.h]; PlayStation-style devices (the PS2 guitar adapters) by their
// own symbols (Cross south, Circle east, Triangle north, Square west).
// Select and the gyro trigger are Star Power in a song (force_mercury
// kPad_Select [C]).
Input::Bindings Input::defaults(Profile p) {
    Bindings b;
    auto set = [&](Control c, std::vector<Source> s) { b[size_t(c)] = std::move(s); };
    // Start, Select and the menu directions of a pad: the same buttons in
    // both sections; the strum bar the D-pad (Start: kPad_Start, pause [I]).
    auto padCommon = [&] {
        set(C::Start, {btn(SDL_GAMEPAD_BUTTON_START)});
        set(C::GuitarStart, {btn(SDL_GAMEPAD_BUTTON_START)});
        set(C::Select, {btn(SDL_GAMEPAD_BUTTON_BACK)});
        set(C::GuitarSelect, {btn(SDL_GAMEPAD_BUTTON_BACK)});
        set(C::MenuUp, {btn(SDL_GAMEPAD_BUTTON_DPAD_UP)});
        set(C::MenuDown, {btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN)});
        set(C::StrumUp, {btn(SDL_GAMEPAD_BUTTON_DPAD_UP)});
        set(C::StrumDown, {btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN)});
    };
    switch (p) {
    case Profile::XboxGuitar:
    case Profile::XboxGuitarOld:
    case Profile::RockBand:
        // hx_guitar_xbox_new: kPad_X kPad_Tri kPad_Circle kPad_Square kPad_L1
        // = A B Y X LB [C: beatmatch_controller.dta]; hx_guitar_xbox (GH2's
        // old_guitar setting, and the debug-only ro_guitar_xbox_old pads):
        // kPad_X kPad_Tri kPad_Square kPad_Circle kPad_L1 = A B X Y LB,
        // yellow and blue swapped [C]. The guitars select and go back with
        // the green and red frets (UiManager::action).
        padCommon();
        set(C::Green, {btn(SDL_GAMEPAD_BUTTON_SOUTH)});
        set(C::Red, {btn(SDL_GAMEPAD_BUTTON_EAST)});
        set(C::Yellow, {btn(p == Profile::XboxGuitarOld ? SDL_GAMEPAD_BUTTON_WEST : SDL_GAMEPAD_BUTTON_NORTH)});
        set(C::Blue, {btn(p == Profile::XboxGuitarOld ? SDL_GAMEPAD_BUTTON_NORTH : SDL_GAMEPAD_BUTTON_WEST)});
        set(C::Orange, {btn(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)});
        // The strum bar: D-pad up / down, button ids 0xc / 0xe, and also 0x10
        // / 0x12 in the guitar controller 0x8234c538 [C] (Milo's
        // kPad_LStickUp / kPad_LStickDown by the kPad order [I]).
        set(C::StrumUp, {btn(SDL_GAMEPAD_BUTTON_DPAD_UP), axis(Kind::AxisNeg, SDL_GAMEPAD_AXIS_LEFTY)});
        set(C::StrumDown, {btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN), axis(Kind::AxisPos, SDL_GAMEPAD_AXIS_LEFTY)});
        // The whammy bar is the XInput guitar's right stick X (resting at
        // -32768) [I: the XInput guitar report; GH2's reader is not traced].
        set(C::Whammy, {axis(Kind::AxisAny, SDL_GAMEPAD_AXIS_RIGHTX)});
        // The gyro (Star Power): tilt, the XInput guitar's right stick Y [I],
        // and Back (force_mercury kPad_Select) [C]; the HID Rock Band
        // guitars' tilt bit is the right shoulder (kRockBandMappings) [I].
        // Tilting up is one way (+): taken either way from the rest, a
        // rest read before the guitar's first report (0, the guitar level
        // at -32768) held the tilt for good and Overdrive never deployed by
        // tilt (GD09-073, rb_od_guitar).
        if (p == Profile::RockBand)
            set(C::Gyro, {btn(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER), btn(SDL_GAMEPAD_BUTTON_BACK)});
        else
            set(C::Gyro, {axis(Kind::AxisPos, SDL_GAMEPAD_AXIS_RIGHTY), btn(SDL_GAMEPAD_BUTTON_BACK)});
        break;
    case Profile::Ps2Guitar:
        // GH2's `guitar`: kPad_R2 kPad_Circle kPad_Tri kPad_X kPad_Square [C],
        // green on R2 (a trigger axis through most adapters [I]).
        padCommon();
        set(C::Green, {axis(Kind::AxisPos, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)});
        set(C::Red, {btn(SDL_GAMEPAD_BUTTON_EAST)});
        set(C::Yellow, {btn(SDL_GAMEPAD_BUTTON_NORTH)});
        set(C::Blue, {btn(SDL_GAMEPAD_BUTTON_SOUTH)});
        set(C::Orange, {btn(SDL_GAMEPAD_BUTTON_WEST)});
        // The PS2 guitar's whammy is an analog stick axis; adapters differ [I].
        set(C::Whammy, {axis(Kind::AxisAny, SDL_GAMEPAD_AXIS_RIGHTX), axis(Kind::AxisAny, SDL_GAMEPAD_AXIS_LEFTX)});
        set(C::Gyro, {btn(SDL_GAMEPAD_BUTTON_BACK)});  // force_mercury kPad_Select [C]
        break;
    case Profile::Joypad:
        // The doc's XInput table, GH2's joypad_guitar: kPad_L2 kPad_L1 kPad_R1
        // kPad_R2 kPad_X = LT LB RB RT A [C: beatmatch_controller.dta], every
        // fret press a strum (the joypad watcher); A also selects and B goes
        // back in the menus (the built-in helpers, Input::update).
        padCommon();
        set(C::Green, {axis(Kind::AxisPos, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)});
        set(C::Red, {btn(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)});
        set(C::Yellow, {btn(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)});
        set(C::Blue, {axis(Kind::AxisPos, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)});
        set(C::Orange, {btn(SDL_GAMEPAD_BUTTON_SOUTH)});
        // Either stick bends the whammy [I: joypad.dta's sticks; GH2's reader not traced].
        set(C::Whammy, {axis(Kind::AxisAny, SDL_GAMEPAD_AXIS_LEFTX), axis(Kind::AxisAny, SDL_GAMEPAD_AXIS_RIGHTX)});
        set(C::Gyro, {btn(SDL_GAMEPAD_BUTTON_BACK)});  // force_mercury kPad_Select [C]
        break;
    case Profile::Keyboard:
        // The doc's keyboard table (an engine addition, [I]); Esc / Backspace,
        // Enter (when unbound) and the arrows also always work the menus (keyEvent).
        set(C::Start, {key(SDLK_RETURN)});
        set(C::GuitarStart, {key(SDLK_RETURN)});
        set(C::Select, {key(SDLK_TAB)});
        set(C::GuitarSelect, {key(SDLK_TAB)});
        set(C::MenuUp, {key(SDLK_UP)});
        set(C::MenuDown, {key(SDLK_DOWN)});
        set(C::StrumUp, {key(SDLK_UP)});
        set(C::StrumDown, {key(SDLK_DOWN)});
        set(C::Green, {key(SDLK_1), key(SDLK_F1)});
        set(C::Red, {key(SDLK_2), key(SDLK_F2)});
        set(C::Yellow, {key(SDLK_3), key(SDLK_F3)});
        set(C::Blue, {key(SDLK_4), key(SDLK_F4)});
        set(C::Orange, {key(SDLK_5), key(SDLK_F5)});
        set(C::Whammy, {key(SDLK_LSHIFT), key(SDLK_RSHIFT)});
        set(C::Gyro, {key(SDLK_TAB)});
        break;
    case Profile::Midi:  // nothing pre-selected
        return b;
    }
    // Wave 12: the Rock Band guitar, drum and vocal rows (docs/gamepad-profiles.md).
    if (p == Profile::Keyboard) {
        // universal_mechanisms.md 1.1.4; the yellow cymbal is Q (12-07 spec), blue / green W / E [I].
        set(C::SoloGreen, {key(SDLK_6), key(SDLK_F6)});
        set(C::SoloRed, {key(SDLK_7), key(SDLK_F7)});
        set(C::SoloYellow, {key(SDLK_8), key(SDLK_F8)});
        set(C::SoloBlue, {key(SDLK_9), key(SDLK_F9)});
        set(C::SoloOrange, {key(SDLK_0), key(SDLK_F10)});
        set(C::EffectUp, {key(SDLK_LEFT)});
        set(C::EffectDown, {key(SDLK_RIGHT)});
        set(C::DrumRed, {key(SDLK_1)});
        set(C::DrumYellow, {key(SDLK_2)});
        set(C::DrumBlue, {key(SDLK_3)});
        set(C::DrumGreen, {key(SDLK_4)});
        set(C::Kick, {key(SDLK_SPACE)});
        set(C::CymbalYellow, {key(SDLK_Q)});
        set(C::CymbalBlue, {key(SDLK_W)});
        set(C::CymbalGreen, {key(SDLK_E)});
        set(C::VoxConfirm, {key(SDLK_RETURN)});
        set(C::VoxCancel, {key(SDLK_ESCAPE), key(SDLK_BACKSPACE)});
        set(C::VoxStart, {key(SDLK_RETURN)});
        set(C::VoxSelect, {key(SDLK_TAB)});
        set(C::VoxUp, {key(SDLK_UP)});
        set(C::VoxDown, {key(SDLK_DOWN)});
        return b;
    }
    // A pad: the vocal buttons as any XInput pad (A confirm, B cancel).
    set(C::VoxConfirm, {btn(SDL_GAMEPAD_BUTTON_SOUTH)});
    set(C::VoxCancel, {btn(SDL_GAMEPAD_BUTTON_EAST)});
    set(C::VoxStart, {btn(SDL_GAMEPAD_BUTTON_START)});
    set(C::VoxSelect, {btn(SDL_GAMEPAD_BUTTON_BACK)});
    set(C::VoxUp, {btn(SDL_GAMEPAD_BUTTON_DPAD_UP)});
    set(C::VoxDown, {btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN)});
    if (p == Profile::Joypad) {  // the pads mirror the frets (docs/gamepad-profiles.md)
        set(C::DrumRed, b[size_t(C::Red)]);
        set(C::DrumYellow, b[size_t(C::Yellow)]);
        set(C::DrumBlue, b[size_t(C::Blue)]);
        set(C::DrumGreen, b[size_t(C::Green)]);
        set(C::Kick, b[size_t(C::Orange)]);
    } else {
        // A Rock Band Xbox 360 kit (vendor 0x1bad: an Xbox guitar here): A green,
        // B red, Y yellow, X blue, LB kick; the second pedal is the left stick
        // click. A pro kit's cymbal hits arrive on their colour button, so they
        // play their pad, as Rock Band 1 does. The guitar's solo frets send the
        // colour button too (with a flag): unbound here, the big frets play them.
        set(C::DrumGreen, {btn(SDL_GAMEPAD_BUTTON_SOUTH)});
        set(C::DrumRed, {btn(SDL_GAMEPAD_BUTTON_EAST)});
        set(C::DrumYellow, {btn(SDL_GAMEPAD_BUTTON_NORTH)});
        set(C::DrumBlue, {btn(SDL_GAMEPAD_BUTTON_WEST)});
        set(C::Kick, {btn(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), btn(SDL_GAMEPAD_BUTTON_LEFT_STICK)});
    }
    return b;
}

void Input::setRockBand(bool on) {
    rockBand_ = on;
    if (on && !rbMappings_) {  // SDL re-announces devices a new mapping covers
        rbMappings_ = true;
        for (const char* m : kRockBandMappings)
            if (SDL_AddGamepadMapping(m) < 0) SDL_Log("rock band mapping: %s", SDL_GetError());
    }
}

void Input::prepareSdl() {
    // Controllers keep sending while SDL thinks no window has the keyboard
    // (a window made again for another graphics API in the launcher): SDL
    // otherwise drops every joystick and gamepad event then (GD09-058).
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_getenv("SDL_GAMECONTROLLER_IGNORE_DEVICES") || SDL_getenv("SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT"))
        SDL_setenv_unsafe("SDL_GAMECONTROLLER_ALLOW_STEAM_VIRTUAL_GAMEPAD", "1", 0);  // read from the environment (SDL_gamepad.c)
}

SDL_JoystickID Input::attachVirtualPad(const std::string& spec) {
    unsigned vendor = 0, product = 0;
    if (std::sscanf(spec.c_str(), "%x:%x", &vendor, &product) != 2) {
        SDL_Log("virtual pad: expected <vendor>:<product>[:guitar] in hex, got '%s'", spec.c_str());
        return 0;
    }
    if (spec.find(":rbguitar") != std::string::npos) {
        // The owner's Harmonix Rock Band Guitar (Xbox 360, USB 1bad:0002) as
        // Linux's xpad reports it: a plain pad of 11 buttons, 6 axes and a
        // hat, the whammy (axis 3) and the triggers resting at -32768, with
        // the SDL mapping of his controller report (GD09-056). Only the GUID
        // differs (SDL's virtual bus).
        SDL_VirtualJoystickDesc d;
        SDL_INIT_INTERFACE(&d);
        d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        d.vendor_id = Uint16(vendor), d.product_id = Uint16(product);
        d.naxes = 6, d.nbuttons = 11, d.nhats = 1;
        d.name = "Harmonix Rock Band Guitar";
        const SDL_JoystickID jid = SDL_AttachVirtualJoystick(&d);
        if (!jid) {
            SDL_Log("virtual pad: %s", SDL_GetError());
            return 0;
        }
        char guid[64];
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(jid), guid, sizeof guid);
        const std::string m = std::string(guid) +
                              ",Harmonix Rock Band Guitar,a:b0,b:b1,x:b2,y:b3,back:b6,guide:b8,start:b7,leftstick:b9,"
                              "rightstick:b10,leftshoulder:b4,rightshoulder:b5,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,"
                              "leftx:a0,lefty:a1,rightx:a3,righty:a4,lefttrigger:a2,righttrigger:a5,";
        if (SDL_Joystick* j = SDL_OpenJoystick(jid)) {  // the resting axes, before the game opens it
            for (const int a : {2, 3, 5}) SDL_SetJoystickVirtualAxis(j, a, -32768);
            SDL_UpdateJoysticks();
        }
        if (SDL_AddGamepadMapping(m.c_str()) < 0) SDL_Log("virtual pad mapping: %s", SDL_GetError());
        return jid;
    }
    const bool guitar = spec.find(":guitar") != std::string::npos;
    // ":mic": a microphone that enumerates as a HID gamepad (isRockBandMic),
    // for the input self-test. It carries one button (its mute / select), so
    // the test can confirm it plays no guitar notes.
    const bool mic = spec.find(":mic") != std::string::npos;
    // ":dpadaxis=<v>": a pad whose D-pad left / right and up / down are its
    // axes 6 and 7 (as SDL's mappings give many adapters and guitars),
    // axis 6 resting at <v> (e.g. -32768: SDL would see left held).
    const size_t dpadAxis = spec.find(":dpadaxis");
    const int dpadRest = dpadAxis != std::string::npos && spec.find('=', dpadAxis) != std::string::npos
                             ? std::atoi(spec.c_str() + spec.find('=', dpadAxis) + 1) : 0;
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = guitar ? SDL_JOYSTICK_TYPE_GUITAR : SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.vendor_id = Uint16(vendor), desc.product_id = Uint16(product);
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT + (dpadAxis != std::string::npos ? 2 : 0), desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = guitar ? "Xbox 360 Guitar (virtual)" : mic ? "Rock Band Microphone (virtual)"
                : dpadAxis != std::string::npos ? "Adapter with a D-pad on axes (virtual)"
                : vendor == 0x054c ? "PLAYSTATION(R)3 Controller (virtual)" : "Xbox 360 Controller (virtual)";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    if (!id) {
        SDL_Log("virtual pad: %s", SDL_GetError());
        return 0;
    }
    if (dpadAxis != std::string::npos) {
        char guid[64];
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), guid, sizeof guid);
        std::string m = std::string(guid) + "," + desc.name +
                        ",a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,leftstick:b7,rightstick:b8,leftshoulder:b9,"
                        "rightshoulder:b10,dpleft:-a6,dpright:+a6,dpup:-a7,dpdown:+a7,leftx:a0,lefty:a1,rightx:a2,"
                        "righty:a3,lefttrigger:a4,righttrigger:a5,";
        if (SDL_AddGamepadMapping(m.c_str()) < 0) SDL_Log("virtual pad mapping: %s", SDL_GetError());
        if (SDL_Joystick* j = SDL_OpenJoystick(id)) {  // the resting axis, before the game opens it
            SDL_SetJoystickVirtualAxis(j, 6, Sint16(std::clamp(dpadRest, -32768, 32767)));
            SDL_UpdateJoysticks();
        }
    }
    if (guitar) {
        // SDL maps only virtual gamepads by themselves: the guitar gets the
        // XInput layout in SDL_GamepadButton / SDL_GamepadAxis order, as
        // SDL's own mapping of a real Xbox 360 guitar reads.
        char guid[64];
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), guid, sizeof guid);
        std::string m = std::string(guid) + "," + desc.name +
                        ",a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,leftstick:b7,rightstick:b8,leftshoulder:b9,"
                        "rightshoulder:b10,dpup:b11,dpdown:b12,dpleft:b13,dpright:b14,leftx:a0,lefty:a1,rightx:a2,"
                        // Unsigned triggers (the positive half, rest 0) like a real gamepad's: a
                        // full-range "a4" would rest at mid-scale (0.5), so a full pull is only
                        // 0.5 of travel - below the calibrated kAxisPress (0.75) axis-as-button.
                        "righty:a3,lefttrigger:+a4,righttrigger:+a5,";
        if (SDL_AddGamepadMapping(m.c_str()) < 0) SDL_Log("virtual pad mapping: %s", SDL_GetError());
    }
    if (mic) {
        // A plain gamepad mapping so SDL announces it as a gamepad with its
        // mic name; the game recognises it as a microphone by name (GUID
        // differs on SDL's virtual bus).
        char guid[64];
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), guid, sizeof guid);
        const std::string m = std::string(guid) + "," + desc.name +
                              ",a:b0,b:b1,x:b2,y:b3,back:b4,guide:b5,start:b6,leftstick:b7,rightstick:b8,leftshoulder:b9,"
                              "rightshoulder:b10,dpup:b11,dpdown:b12,dpleft:b13,dpright:b14,leftx:a0,lefty:a1,rightx:a2,"
                              "righty:a3,lefttrigger:a4,righttrigger:a5,";
        if (SDL_AddGamepadMapping(m.c_str()) < 0) SDL_Log("virtual pad mapping: %s", SDL_GetError());
    }
    return id;
}

Input::Input() = default;
Input::~Input() { close(); }

void Input::closeShake() {
    if (shakeSensor_) SDL_CloseSensor(shakeSensor_);
    shakeSensor_ = nullptr;
    shakeActive_ = false;
    shakeValue_ = 0;
}

void Input::close() {
    closeShake();
    while (!kernel_.empty()) closeKernel(kernel_.begin()->first);
    for (auto& [id, p] : pads_) SDL_CloseGamepad(p.pad);
    pads_.clear();
    midiDevs_.clear();
    midi_.reset();
}

void Input::emit(std::vector<InputEvent>& out, Action a, bool down, uint64_t ts, ControllerMode mode, int player, bool enterKey) {
    if (!inGame()) {  // the menus: one press from two devices at once acts once
        const int k = int(a);
        if (down) {
            Recent& r = recent_[size_t(k)];
            if (r.ns && ts >= r.ns && ts - r.ns < kSameNs && r.device != device_) {  // one press, two devices
                dropped_.insert({device_, k});
                return;
            }
            // A4: a bouncing strum / menu control double-advances a menu - two
            // Up-or-Down edges from one device within the strum window act once.
            // (The in-song judge has its own 52 ms strumRepeatMs; menus had none.)
            if ((a == Action::Up || a == Action::Down) && r.ns && ts >= r.ns && ts - r.ns < kMenuStrumDebounceNs && r.device == device_) {
                dropped_.insert({device_, k});
                return;
            }
            r = {ts, device_};
        } else if (dropped_.erase({device_, k})) {
            return;
        }
    }
    // TODO(multiplayer): per player; gd09 plays one player, fed by every slot.
    trace(std::string("  -> ") + actionName(a) + (down ? " down" : " up") + ", player " + std::to_string(player + 1) +
          (mode == ControllerMode::Guitar ? ", strummed (guitar)" : ", frets strum (joypad)") + (inGame() ? ", in a song" : ", menus"));
    lastMode_ = mode;
    out.push_back({a, down, ts, mode, player, a == Action::Whammy && curAnalog_, curJoypad_, enterKey});
}

// The keyboard's chosen player, else the lowest one no pad holds (none with two pads).
int Input::keyboardSlot() const {
    if (auto it = players_.find("keyboard"); it != players_.end()) return playerEnabled(it->second) ? it->second : -1;
    for (int s = 0; s < kPlayers; ++s) {
        if (!playerEnabled(s)) continue;
        bool taken = false;
        for (const auto& [id, p] : pads_) taken = taken || p.slot == s;
        for (const auto& [id, m] : midiDevs_) taken = taken || m.slot == s;
        for (const auto& [id, x] : kbs_) taken = taken || x.slot == s;
        if (!taken) return s;
    }
    // Every slot held by a pad (a Rock Band guitar left plugged in): the
    // keyboard still plays, for player 1, as gd02's one-player songs take
    // every device (GD09-050; the owner could not play with the keyboard).
    // GAMEPADS' None (-1) still turns it off.
    return 0;
}

// Held by another connected pad or MIDI port, or chosen for the keyboard.
bool Input::slotTaken(int slot, const Pad* except) const {
    for (const auto& [id, p] : pads_)
        if (&p != except && p.slot == slot) return true;
    for (const auto& [id, m] : midiDevs_)
        if (m.slot == slot) return true;
    for (const auto& [id, x] : kbs_)
        if (x.slot == slot) return true;
    auto kb = players_.find("keyboard");
    return kb != players_.end() && kb->second == slot;
}

bool Input::padConnected(int slot) const {
    if (splitKeyboard_ && slot < 2) return true;
    if (!playerEnabled(slot)) return false;
    for (const auto& [id, p] : pads_)
        if (p.slot == slot) return true;
    for (const auto& [id, m] : midiDevs_)
        if (m.slot == slot) return true;
    for (const auto& [id, x] : kbs_)
        if (x.slot == slot) return true;
    return keyboardSlot() == slot;
}

bool Input::padHasDevice(int slot) const {
    if (splitKeyboard_ && slot < 2) return true;
    if (!playerEnabled(slot)) return false;
    for (const auto& [id, p] : pads_)
        if (p.slot == slot) return true;
    for (const auto& [id, m] : midiDevs_)
        if (m.slot == slot) return true;
    for (const auto& [id, x] : kbs_)
        if (x.slot == slot) return true;
    return false;
}

void Input::setPlayerEnabled(int player, bool on) {
    if (player != 1 || p2Enabled_ == on) return;  // player 1 is always on
    p2Enabled_ = on;
    // Player 2's device works the menus only while it is off; it comes back when it is on.
    for (auto& [jid, p] : pads_)
        if (p.slot == 1 && !on) p.slot = -1;
    for (auto& [mid, m] : midiDevs_)
        if (m.slot == 1 && !on) m.slot = -1;
    for (auto& [kid, x] : kbs_)
        if (x.slot == 1 && !on) x.slot = -1;
    if (on) {
        for (auto& [jid, p] : pads_)
            if (auto it = players_.find(p.guid); p.slot < 0 && it != players_.end() && it->second == 1 && !slotTaken(1, &p)) p.slot = 1;
        for (auto& [mid, m] : midiDevs_)
            if (auto it = players_.find(m.guid); m.slot < 0 && it != players_.end() && it->second == 1 && !slotTaken(1, nullptr)) m.slot = 1;
        for (auto& [jid, p] : pads_)  // else a pad without a player takes it, as when it connected
            if (p.slot < 0 && !p.chosenSlot && !slotTaken(1, &p)) p.slot = 1;
    }
    save();
}

std::string Input::playerDevice(int player) const {
    if (!playerEnabled(player)) return "";
    for (const Device& d : devices())
        if (d.player == player && d.id != "touch") return d.id;
    return "";
}

// ----------------------------------------------------------- persistence

std::string Input::savePath(const char* file) const {
    const std::string dir = saveDir_.empty() ? prefDir() : saveDir_;
    return dir + file;
}

void Input::trace(const std::string& line) {
    const std::string l = std::to_string(double(SDL_GetTicksNS()) / 1e9).substr(0, 9) + " s  " + line;
    if (traceLog_) SDL_Log("input: %s", line.c_str());
    if (traceSink_) traceSink_(l);
    trace_.push_back(l);
    if (trace_.size() > 600) trace_.erase(trace_.begin(), trace_.begin() + 200);
}

void Input::load() {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");  // as prepareSdl (the launcher started SDL)
    if (const char* l = SDL_getenv("GD09_INPUTLOG")) traceLog_ = *l && *l != '0';
    loaded_ = true;
    std::ifstream in(savePath("controllers.json"));
    if (!in) return;
    Json root;
    try {
        root = Json::parse(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
    } catch (const std::exception& ex) {
        SDL_Log("controllers.json: %s", ex.what());
        return;
    }
    const bool v2 = root["version"].type == Json::Type::Number && root["version"].n >= 2;
    const Json& t = root["touch"];
    const char* const kTouchKeys[] = {"buttons", "swipe_up", "swipe_down", "pause_corner"};
    for (int i = 0; i < kTouchOptions; ++i)
        if (t[kTouchKeys[i]].type == Json::Type::Number) touchOpt_[size_t(i)] = std::clamp(int(t[kTouchKeys[i]].n), 0, 2);
    if (root["player2"].type == Json::Type::Bool) p2Enabled_ = root["player2"].b;
    for (size_t pl = 0; pl < mics_.size(); ++pl) mics_[pl] = root["mics"][std::to_string(pl)].str();
    for (const auto& [guid, d] : root["devices"].o) {
        if (d["player"].type == Json::Type::Number) players_[guid] = std::clamp(int(d["player"].n), -1, kPlayers - 1);
        if (d["rb_part"].str() == "drums") rbParts_[guid] = Instrument::Drums;
        if (d["rb_part"].str() == "vocals") rbParts_[guid] = Instrument::Vocals;
        if (d["require_strum"].type == Json::Type::Bool) requireStrum_[guid] = d["require_strum"].b;
        else if (guid == "keyboard" && d["frets_strum"].truthy()) requireStrum_[guid] = false;  // version 1
        for (int t = 0; t < kTypes; ++t)
            if (d["type"].str() == kTypeKeys[t]) types_[guid] = Profile(t);
        if (const NamedProfile* n = padProfile(d["profile"].str())) named_[guid] = n->key, types_[guid] = Profile(n->profile);
        if (d["bindings"].type != Json::Type::Object) continue;
        // A control saved empty stays unbound; one missing takes the default.
        // The defaults by the device's type are not known before it connects:
        // a missing control of a pad is unbound (the Gamepad menu saves all).
        const Bindings def = defaults(guid == "keyboard" ? Profile::Keyboard : Profile::Midi);
        Bindings b;
        auto readList = [&](const Json& list, Control c) {
            for (const Json& j : list.a)
                for (size_t k = 0; k < kKinds; ++k)
                    if (j["kind"].str() == kKindKeys[k] && j["index"].type == Json::Type::Number && b[size_t(c)].size() < kSlots)
                        b[size_t(c)].push_back({Kind(k), int(j["index"].n)});
        };
        const Json& bj = d["bindings"];
        if (v2) {
            for (size_t c = 0; c < size_t(Control::Count); ++c) {
                const Json& list = bj[controlKey(c)];
                if (list.type == Json::Type::Array) readList(list, Control(c));
                else b[c] = def[c];
            }
        } else {
            b = def;  // version 1: what carries over replaces the defaults
            for (const auto& [k, c] : kLegacyKeys)
                if (bj[k].type == Json::Type::Array) b[size_t(c)].clear();
            for (const auto& [k, c] : kLegacyKeys)
                if (bj[k].type == Json::Type::Array) readList(bj[k], c);
            // The old menu up / down were bound on pads only; strum up / down moved the menus too.
            if (bj["menu_up"].type != Json::Type::Array) b[size_t(C::MenuUp)] = b[size_t(C::StrumUp)];
            if (bj["menu_down"].type != Json::Type::Array) b[size_t(C::MenuDown)] = b[size_t(C::StrumDown)];
            b[size_t(C::GuitarSelect)] = b[size_t(C::Select)] = b[size_t(C::Gyro)];
            for (auto& list : b)  // two slots at most
                if (list.size() > kSlots) list.resize(kSlots);
        }
        overrides_[guid] = b;
    }
}

void Input::save() const {
    if (saveHeld_) return;  // Customize inputs: written on Save
    Json devs = Json::object();
    std::set<std::string> ids;
    for (const auto& [g, b] : overrides_) ids.insert(g);
    for (const auto& [g, p] : players_) ids.insert(g);
    for (const auto& [g, t] : types_) ids.insert(g);
    for (const auto& [g, t] : requireStrum_) ids.insert(g);
    for (const auto& [g, t] : rbParts_) ids.insert(g);
    for (const std::string& g : ids) {
        Json d = Json::object();
        if (auto it = rbParts_.find(g); it != rbParts_.end()) d.set("rb_part", Json::string(it->second == Instrument::Drums ? "drums" : "vocals"));
        if (auto it = requireStrum_.find(g); it != requireStrum_.end()) d.set("require_strum", Json::boolean(it->second));
        if (auto it = players_.find(g); it != players_.end()) d.set("player", Json::number(it->second));
        if (auto it = types_.find(g); it != types_.end()) d.set("type", Json::string(kTypeKeys[size_t(it->second)]));
        if (auto it = named_.find(g); it != named_.end()) d.set("profile", Json::string(it->second));
        for (const auto& [id, p] : pads_)
            if (p.guid == g) d.set("name", Json::string(p.name));
        for (const auto& [id, m] : midiDevs_)
            if (m.guid == g) d.set("name", Json::string(m.name));
        if (auto it = overrides_.find(g); it != overrides_.end()) {
            Json bj = Json::object();
            for (size_t c = 0; c < size_t(Control::Count); ++c) {
                Json list = Json::array();
                for (const Source& s : it->second[c]) {
                    Json sj = Json::object();
                    sj.set("kind", Json::string(kKindKeys[size_t(s.kind)]));
                    sj.set("index", Json::number(s.index));
                    list.a.push_back(sj);
                }
                bj.set(controlKey(c), list);
            }
            d.set("bindings", bj);
        }
        devs.set(g, d);
    }
    Json root = Json::object();
    root.set("version", Json::number(2));
    root.set("player2", Json::boolean(p2Enabled_));
    Json mics = Json::object();
    for (size_t pl = 0; pl < mics_.size(); ++pl)
        if (!mics_[pl].empty()) mics.set(std::to_string(pl), Json::string(mics_[pl]));
    root.set("mics", mics);
    root.set("devices", devs);
    Json t = Json::object();
    const char* const kTouchKeys[] = {"buttons", "swipe_up", "swipe_down", "pause_corner"};
    for (int i = 0; i < kTouchOptions; ++i) t.set(kTouchKeys[i], Json::number(touchOpt_[size_t(i)]));
    root.set("touch", t);
    std::ofstream out(savePath("controllers.json"));
    out << root.dump(2) << "\n";
    if (!out) SDL_Log("could not save controllers.json");
}

const Input::Bindings& Input::bindingsFor(const std::string& guid, Profile p) const {
    if (auto it = overrides_.find(guid); it != overrides_.end()) return it->second;
    static const std::array<Bindings, 7> kDefaults = {defaults(Profile::XboxGuitar), defaults(Profile::XboxGuitarOld),
                                                      defaults(Profile::Ps2Guitar), defaults(Profile::RockBand),
                                                      defaults(Profile::Joypad), defaults(Profile::Keyboard),
                                                      defaults(Profile::Midi)};
    return kDefaults[size_t(p)];
}

// ----------------------------------------------------------- events

void Input::handle(const SDL_Event& e, std::vector<InputEvent>& out) {
    if (!loaded_) load();
    if (raw_.size() > kRawEvents) raw_.erase(raw_.begin(), raw_.begin() + long(raw_.size() - kRawEvents));
    switch (e.type) {
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
    case SDL_EVENT_JOYSTICK_BUTTON_UP:
        raw_.push_back({e.jbutton.timestamp, e.jbutton.which, 'b', e.jbutton.button, e.jbutton.down ? 1 : 0});
        ++eventCounts_[e.jbutton.which][0];
        trace("raw controller " + std::to_string(e.jbutton.which) + " button " + std::to_string(e.jbutton.button) + " = " +
              (e.jbutton.down ? "1" : "0") + " (t " + std::to_string(e.jbutton.timestamp / 1000000) + " ms)");
        break;
    case SDL_EVENT_JOYSTICK_HAT_MOTION:
        raw_.push_back({e.jhat.timestamp, e.jhat.which, 'h', e.jhat.hat, e.jhat.value});
        ++eventCounts_[e.jhat.which][0];
        trace("raw controller " + std::to_string(e.jhat.which) + " hat " + std::to_string(e.jhat.hat) + " = " + std::to_string(e.jhat.value) +
              (e.jhat.value & SDL_HAT_UP ? " (up)" : e.jhat.value & SDL_HAT_DOWN ? " (down)" : e.jhat.value == SDL_HAT_CENTERED ? " (centred)" : "") +
              " (t " + std::to_string(e.jhat.timestamp / 1000000) + " ms)");
        break;
    case SDL_EVENT_JOYSTICK_AXIS_MOTION: {
        // Axes report constantly: kept when they move a sixth of their range from the last one kept.
        int last = 0;
        for (auto r = raw_.rbegin(); r != raw_.rend(); ++r)
            if (r->id == e.jaxis.which && r->kind == 'a' && r->index == e.jaxis.axis) {
                last = r->value;
                break;
            }
        ++eventCounts_[e.jaxis.which][0];
        if (std::abs(int(e.jaxis.value) - last) > 10000) {
            raw_.push_back({e.jaxis.timestamp, e.jaxis.which, 'a', e.jaxis.axis, e.jaxis.value});
            trace("raw controller " + std::to_string(e.jaxis.which) + " axis " + std::to_string(e.jaxis.axis) + " = " + std::to_string(e.jaxis.value) +
                  " (t " + std::to_string(e.jaxis.timestamp / 1000000) + " ms)");
        }
        // A button the mapping reads from this axis: from the axis's rest.
        if (auto it = pads_.find(e.jaxis.which); it != pads_.end() && !it->second.axisButtons.empty()) {
            Pad& p = it->second;
            const int a = e.jaxis.axis;
            if (a < 0 || a >= int(p.joyAxes.size())) break;
            p.joyAxes[size_t(a)] = e.jaxis.value;
            if (e.jaxis.timestamp < p.settleNs) {
                p.joyRest[size_t(a)] = e.jaxis.value;
                break;
            }
            bool changed = false;
            const std::string id = "pad:" + std::to_string(it->first);
            for (const Pad::AxisButton& ab : p.axisButtons) {
                if (ab.axis != a) continue;
                const int d = (p.joyAxes[size_t(a)] - p.joyRest[size_t(a)]) * ab.dir;
                const bool now = d > (p.buttons[size_t(ab.button)] ? 10000 : 16000);
                if (now == p.buttons[size_t(ab.button)]) continue;
                p.buttons[size_t(ab.button)] = now;
                changed = true;
                device_ = int64_t(it->first);
                if (now) touchUsed_ = false;
                if (now && (detectFrom(id) || captureFrom(id, btn(SDL_GamepadButton(ab.button))))) changed = false;
            }
            if (changed && !(capturing_ && captureId_ == id)) update(p, e.jaxis.timestamp, out);
        }
        break;
    }
    case SDL_EVENT_JOYSTICK_ADDED:
        // A controller SDL has no gamepad mapping for (some PS2 adapters,
        // guitars, arcade sticks) gets a generic one, so it shows in the
        // Gamepads screen and its buttons can be bound; SDL then announces it
        // as a gamepad.
        if (!SDL_IsGamepad(e.jdevice.which)) addGenericMapping(e.jdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_ADDED: {
        SDL_JoystickID id = e.gdevice.which;
        if (pads_.count(id)) break;
        // A PS3 Guitar Hero guitar's yellow / blue come swapped through SDL's
        // PS3 driver: its mapping is made the Xbox guitar's first (W12F-35).
        core::normalizeGuitarLayout(id);
        SDL_Gamepad* pad = SDL_OpenGamepad(id);
        if (!pad) break;
        Profile profile = Profile::Joypad;
        if (rockBand_ && isHidRockBandGuitar(id)) profile = Profile::RockBand;
        else if (isXboxGuitar(id) || isSantrollerGuitar(pad)) profile = Profile::XboxGuitar;
        else if (isPs2Guitar(pad)) profile = Profile::Ps2Guitar;
        Pad np;
        np.pad = pad, np.profile = np.detected = profile;
        char guid[64];
        SDL_GUIDToString(SDL_GetGamepadGUIDForID(id), guid, sizeof guid);
        np.guid = guid;
        // Tests: GD09_TEST_PAD_GUID gives a virtual controller a real device's
        // GUID (SDL's virtual bus has its own), so a saved controllers.json
        // of that device applies to it as to the real one (GD09-058).
        if (const char* g = SDL_getenv("GD09_TEST_PAD_GUID"); g && *g && SDL_IsJoystickVirtual(id)) np.guid = g;
        np.name = SDL_GetGamepadName(pad) ? SDL_GetGamepadName(pad) : "Gamepad";
        // A guitar / drum kit behind a generic Xbox 360 id: show its own name
        // ("CRKD Guitar"), not a second "Xbox 360 Controller".
        if (const std::string usb = usbProduct(id); usb.find("guitar") != std::string::npos || usb.find("drum") != std::string::npos)
            np.name = usbProduct(id, true);
        // A microphone that reaches SDL as a HID device: a first-class Vocals
        // seat, guarded so it never plays (or misses) guitar notes as a dead
        // gamepad (its instrument defaults to Vocals below).
        np.mic = isRockBandMic(id, np.name.c_str());
        np.kit = !np.mic && gd::core::inputs::detectProfile(gd::core::inputs::identify(id)) == gd::core::inputs::ProfileId::XInputDrums;
        {  // the default profile it is (gdcore_inputs' detection), or this game's own type
            const core::ProfileId cp = core::detectProfile(core::identify(id));
            const char* k = profile == Profile::RockBand ? "rock_band_hid" : profile == Profile::Ps2Guitar ? "ps2_guitar"
                            : profile == Profile::XboxGuitarOld ? "xbox_guitar_old"
                            : profile == Profile::XboxGuitar ? (cp == core::ProfileId::CrkdGuitar ? "crkd_guitar" : "xinput_guitar")
                            : (cp == core::ProfileId::XInput8BitDo ? "xinput_8bitdo" : "xinput_gamepad");
            np.namedDetected = k;
        }
        if (auto n = named_.find(np.guid); n != named_.end()) np.named = n->second;
        if (auto t = types_.find(np.guid); t != types_.end()) np.profile = profile = t->second;  // chosen in GAMEPADS
        // The axes' rest values as connected (a whammy bar rests at -32768).
        for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a) np.axes[size_t(a)] = np.rest[size_t(a)] = SDL_GetGamepadAxis(pad, SDL_GamepadAxis(a));
        // The buttons the mapping reads from an axis, and that axis's rest.
        int nb = 0;
        if (SDL_GamepadBinding** bs = SDL_GetGamepadBindings(pad, &nb)) {
            for (int k = 0; k < nb; ++k) {
                const SDL_GamepadBinding* b = bs[k];
                if (b->input_type == SDL_GAMEPAD_BINDTYPE_AXIS && b->output_type == SDL_GAMEPAD_BINDTYPE_BUTTON &&
                    b->output.button >= 0 && b->output.button < SDL_GAMEPAD_BUTTON_COUNT)
                    np.axisButtons.push_back({int(b->output.button), b->input.axis.axis, b->input.axis.axis_max >= b->input.axis.axis_min ? 1 : -1});
            }
            SDL_free(bs);
        }
        if (SDL_Joystick* j = SDL_GetGamepadJoystick(pad)) {
            const int n = std::max(0, SDL_GetNumJoystickAxes(j));
            np.joyAxes.resize(size_t(n)), np.joyRest.resize(size_t(n));
            for (int a = 0; a < n; ++a) np.joyAxes[size_t(a)] = np.joyRest[size_t(a)] = SDL_GetJoystickAxis(j, a);
        }
        // A button held as it connects rests "down" until it is released.
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
            np.stuck[size_t(b)] = !np.axisButton(b) && SDL_GetGamepadButton(pad, SDL_GamepadButton(b));
        // Some report zeros until their first report: the rest values settle first.
        np.settleNs = SDL_GetTicksNS() + 300000000;
        // Its chosen player unless a connected device holds it, else the
        // lowest free one, else none (a third pad works the menus only).
        np.slot = -1;
        auto chosen = players_.find(np.guid);
        if (chosen != players_.end() && (chosen->second < 0 || (!slotTaken(chosen->second, nullptr) && playerEnabled(chosen->second))))
            np.slot = chosen->second, np.chosenSlot = true;
        else
            for (int s = 0; s < kPlayers && np.slot < 0; ++s)
                if (!slotTaken(s, nullptr) && playerEnabled(s)) np.slot = s;
        pads_[id] = np;
#if defined(__linux__)
        if (const char* path = SDL_GetGamepadPath(pad); path && SDL_strncmp(path, "/dev/input/event", 16) == 0) {
            KernelProbe k;
            k.path = path;
            k.fd = ::open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            kernel_[id] = k;
        }
#endif
        SDL_Log("Controller connected: %s (%04x:%04x, %s, %s)", np.name.c_str(), SDL_GetGamepadVendorForID(id),
                SDL_GetGamepadProductForID(id), np.mic ? "microphone (Vocals)" : profileName(profile),
                np.slot < 0 ? "no player" : np.slot == 0 ? "player 1" : "player 2");
        break;
    }
    case SDL_EVENT_GAMEPAD_REMOVED:
        if (auto it = pads_.find(e.gdevice.which); it != pads_.end()) {
            // What it held is released: the menus' key repeat would go on
            // moving a direction held as it went away (a wireless pad asleep).
            device_ = int64_t(it->first);
            releaseAll(it->second, e.gdevice.timestamp, out);
            closeKernel(it->first);
            SDL_CloseGamepad(it->second.pad);
            pads_.erase(it);
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        ++eventCounts_[e.gbutton.which][1];
        trace(std::string("gamepad ") + std::to_string(e.gbutton.which) + " " + SDL_GetGamepadStringForButton(SDL_GamepadButton(e.gbutton.button)) +
              (e.gbutton.down ? " down" : " up") + (pads_.count(e.gbutton.which) ? "" : " (not an open pad: ignored)"));
        if (auto it = pads_.find(e.gbutton.which); it != pads_.end() && e.gbutton.button < SDL_GAMEPAD_BUTTON_COUNT) {
            Pad& p = it->second;
            const size_t b = e.gbutton.button;
            if (p.axisButton(int(b))) break;  // read from its axis (SDL_EVENT_JOYSTICK_AXIS_MOTION)
            if (e.gbutton.timestamp < p.settleNs) p.stuck[b] = e.gbutton.down;
            if (p.stuck[b]) {  // held since it connected: nothing until released
                if (!e.gbutton.down) p.stuck[b] = false;
                trace("  ignored: held since the controller connected (counts after its release)");
                break;
            }
            p.buttons[b] = e.gbutton.down;
            device_ = int64_t(it->first);
            if (e.gbutton.down) touchUsed_ = false;
            if (e.gbutton.down && detectFrom("pad:" + std::to_string(it->first))) break;
            if (e.gbutton.down && captureFrom("pad:" + std::to_string(it->first), btn(SDL_GamepadButton(e.gbutton.button)))) break;
            if (capturing_ && captureId_ == "pad:" + std::to_string(it->first)) break;
            update(p, e.gbutton.timestamp, out);
        }
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (auto it = pads_.find(e.gaxis.which); it != pads_.end() && e.gaxis.axis < SDL_GAMEPAD_AXIS_COUNT) {
            Pad& p = it->second;
            const int a = e.gaxis.axis;
            p.axes[size_t(a)] = e.gaxis.value;
            device_ = int64_t(it->first);
            const std::string id = "pad:" + std::to_string(it->first);
            if (capturing_ && captureId_ == id) {
                // The menus' controls (Start, Select, Up, Down) take buttons
                // only: a guitar's tilt or a drifting stick moved while one
                // waited would hold it for good.
                const bool menuControl = captureControl_ <= C::GuitarSelect;
                int d = int(e.gaxis.value) - int(captureRest_[size_t(a)]);
                if (!menuControl && std::abs(d) > 20000) {
                    // The whammy takes the axis either way; the others (the gyro's tilt too, GD09-073) its direction.
                    Kind k = captureControl_ == C::Whammy ? Kind::AxisAny : d > 0 ? Kind::AxisPos : Kind::AxisNeg;
                    captureFrom(id, axis(k, SDL_GamepadAxis(a)));
                }
                break;
            }
            update(p, e.gaxis.timestamp, out);
        }
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        device_ = -2;
        if (touch_) touchEvent(e.tfinger, e.type == SDL_EVENT_FINGER_DOWN, out);
        break;
    case SDL_EVENT_FINGER_MOTION:
        if (touch_) touchMotion(e.tfinger);
        break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        device_ = -1;
        if (e.key.down) touchUsed_ = false;
        if (!e.key.repeat) keyEvent(e.key, out);
        break;
    default: break;
    }
}

// The pad's default profile (docs/gamepad-profiles.md): the chosen one, the
// first profile of a type chosen another way (the Instrument dropdown, an old
// controllers.json), else "Auto (<detected>)".
std::string Input::deviceType(const std::string& id) const {
    const Pad* p = padById(id);
    if (!p) return "";
    if (types_.count(p->guid))
        if (const NamedProfile* n = padProfileOf(int(p->profile), p->named.empty() ? p->namedDetected : p->named)) return n->name;
    const NamedProfile* d = padProfile(p->namedDetected);
    return std::string("Auto (") + (d ? d->name : std::string(profileName(p->detected))) + ")";
}

void Input::releaseAll(Pad& p, uint64_t ts, std::vector<InputEvent>& out) {
    const bool joypad = p.profile == Profile::Joypad;
    const auto was = p.down;
    p.down = {};
    p.whammyAxis = 0;
    curGuitar_ = !joypad, curJoypad_ = joypad, curAnalog_ = p.analogWhammy;
    const ControllerMode mode = requireStrum("pad:" + std::to_string(SDL_GetGamepadID(p.pad))) ? ControllerMode::Guitar : ControllerMode::Joypad;
    controlEdges(was, p.down, mode, p.slot, joypad, ts, out);
    static constexpr Action kHelp[4] = {Action::Left, Action::Right, Action::Confirm, Action::Back};
    for (size_t k = 0; k < 4; ++k)
        if (p.helper[k]) p.helper[k] = false, emit(out, kHelp[k], false, ts, ControllerMode::Joypad, std::max(p.slot, 0));
    curGuitar_ = curJoypad_ = curAnalog_ = false;
}

void Input::cycleDeviceType(const std::string& id, int dir) {
    Pad* p = padById(id);
    if (!p) return;
    // Auto, then the profiles (docs/gamepad-profiles.md).
    const auto& list = padProfiles();
    const int n = int(list.size()) + 1;
    int i = 0;
    if (types_.count(p->guid))
        if (const NamedProfile* cur = padProfileOf(int(p->profile), p->named.empty() ? p->namedDetected : p->named))
            i = int(cur - list.data()) + 1;
    i = (i + (dir < 0 ? n - 1 : 1)) % n;
    if (i == 0) {
        types_.erase(p->guid), named_.erase(p->guid);
        p->named.clear(), p->profile = p->detected;
    } else {
        const NamedProfile& np = list[size_t(i - 1)];
        named_[p->guid] = p->named = np.key;
        types_[p->guid] = p->profile = Profile(np.profile);
    }
    p->down = {};  // the controls start released under the new type
    resync(id);
    save();
}

std::string Input::reportPath() const { return savePath("controllers-report.txt"); }

std::string Input::gh2Type(const std::string& id) const {
    // [I] the keyboard and MIDI as either watcher (Require Strum)
    if (id == "keyboard" || midiById(id)) return requireStrum(id) ? "guitar" : "joypad_guitar";
    const Pad* p = padById(id);
    if (!p) return "";
    const bool lefty = p->slot >= 0 && lefty_[size_t(p->slot & 1)];
    switch (p->profile) {
    case Profile::XboxGuitar: case Profile::RockBand: return lefty ? "hx_guitar_xbox_new (lefty)" : "hx_guitar_xbox_new";
    case Profile::XboxGuitarOld: return lefty ? "hx_guitar_xbox (lefty)" : "hx_guitar_xbox";
    case Profile::Ps2Guitar: return lefty ? "lefty_guitar" : "guitar";
    case Profile::Joypad: return lefty ? "lefty_joypad_guitar" : "joypad_guitar";
    case Profile::Keyboard: case Profile::Midi: break;
    }
    return "";
}

bool Input::writeReport() const {
    drainKernel();
    std::ofstream out(reportPath());
    if (!out) return false;
    const int v = SDL_GetVersion();
    out << app::kProgram << " " << app::kVersion << " controller report (send this file with a bug report)\n"
        << "System: " << SDL_GetPlatform() << ", SDL " << SDL_VERSIONNUM_MAJOR(v) << "." << SDL_VERSIONNUM_MINOR(v) << "."
        << SDL_VERSIONNUM_MICRO(v) << "\nTouch controls: " << (touch_ ? "on" : "off") << ", gamepad play: "
        << (gamepadPlay_ ? "on" : "off") << ", Rock Band guitars: " << (rockBand_ ? "on" : "off") << "\n\n";
    out << "Keyboard: player " << keyboardSlot() + 1 << (requireStrum("keyboard") ? "" : ", frets also strum") << ", GH2 type "
        << gh2Type("keyboard") << "\n";
    out << "Player 2: " << (p2Enabled_ ? "on" : "off") << "\nMIDI: " << midiBackend() << "\n";
    for (const auto& [id, m] : midiDevs_)
        out << "  MIDI " << m.name << ", player " << (m.slot < 0 ? std::string("none") : std::to_string(m.slot + 1)) << "\n";
    out << "\n";
    auto hex4 = [](unsigned x) {
        char b[8];
        std::snprintf(b, sizeof b, "%04x", x & 0xffff);
        return std::string(b);
    };
    for (const auto& [id, p] : pads_) {
        const std::string sid = "pad:" + std::to_string(id);
        SDL_Joystick* j = SDL_GetGamepadJoystick(p.pad);
        out << "Controller " << id << ": " << p.name << "\n"
            << "  USB id " << hex4(SDL_GetGamepadVendor(p.pad)) << ":" << hex4(SDL_GetGamepadProduct(p.pad))
            << ", GUID " << p.guid << ", SDL type " << (SDL_GetGamepadStringForType(SDL_GetGamepadType(p.pad)) ? SDL_GetGamepadStringForType(SDL_GetGamepadType(p.pad)) : "?")
            << ", " << (j ? SDL_GetNumJoystickButtons(j) : 0) << " buttons, " << (j ? SDL_GetNumJoystickAxes(j) : 0) << " axes, "
            << (j ? SDL_GetNumJoystickHats(j) : 0) << " hats\n"
            << "  Type: " << deviceType(sid) << ", GH2 type " << gh2Type(sid) << ", player "
            << (p.slot < 0 ? std::string("none") : std::to_string(p.slot + 1)) << "\n";
        if (auto k = kernel_.find(id); k != kernel_.end()) {
            const auto c = eventCounts_.find(id);
            const uint64_t sdl = c == eventCounts_.end() ? 0 : c->second[0];  // joystick events: one per kernel event
            out << "  Kernel device " << k->second.path << ": "
                << (k->second.fd < 0 ? std::string("cannot be read")
                                     : std::to_string(k->second.events) + " events from the controller" +
                                           (k->second.dropped ? " (" + std::to_string(k->second.dropped) + " buffer overflows)" : ""))
                << ", SDL joystick events " << sdl << "\n";
            if (k->second.fd >= 0 && !k->second.events)
                out << "  -> The controller sent nothing to the system while the game ran (its cable / USB port, the\n"
                       "     guitar itself, or the xpad driver): not a setting of the game.\n";
            else if (k->second.events && !sdl)
                out << "  -> The system had the controller's events but SDL gave the game none.\n";
        }
        if (char* m = SDL_GetGamepadMapping(p.pad)) {
            out << "  SDL mapping: " << m << "\n";
            SDL_free(m);
        }
        const Bindings& b = bindingsFor(p.guid, p.profile);
        out << "  Bindings:";
        for (size_t c = 0; c < size_t(Control::Count); ++c) {
            std::string what;
            for (const Source& x : b[c]) what += (what.empty() ? "" : "/") + sourceName(sid, x);
            out << " " << controlName(Control(c)) << "=" << (what.empty() ? "-" : what) << ";";
        }
        out << "\n\n";
    }
    int n = 0;
    if (SDL_JoystickID* all = SDL_GetJoysticks(&n)) {
        for (int k = 0; k < n; ++k)
            if (!pads_.count(all[k]))
                out << "Joystick " << all[k] << " (not a gamepad): " << (SDL_GetJoystickNameForID(all[k]) ? SDL_GetJoystickNameForID(all[k]) : "?")
                    << ", USB id " << hex4(SDL_GetJoystickVendorForID(all[k])) << ":" << hex4(SDL_GetJoystickProductForID(all[k])) << "\n";
        SDL_free(all);
    }
    out << "\nEvents seen this session (joystick / gamepad), by controller:";
    if (eventCounts_.empty()) out << " none";
    for (const auto& [id, c] : eventCounts_) out << "  " << id << ": " << c[0] << " / " << c[1];
    out << "\nSDL: keyboard focus " << (SDL_GetKeyboardFocus() ? "on a window" : "none") << ", joystick events "
        << (SDL_JoystickEventsEnabled() ? "on" : "off") << ", gamepad events " << (SDL_GamepadEventsEnabled() ? "on" : "off")
        << ", background events " << (SDL_GetHintBoolean(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, false) ? "on" : "off") << "\n";
    out << "\nLast input lines (raw events and what the game did with them):\n";
    for (const std::string& l : trace_) out << "  " << l << "\n";
    out << "\nLast raw events (the device's own button / axis / hat numbers):\n";
    for (const RawEvent& r : raw_)
        out << "  " << double(r.ns) / 1e9 << " s  controller " << r.id << "  "
            << (r.kind == 'b' ? "button " : r.kind == 'a' ? "axis " : "hat ") << r.index << " = " << r.value << "\n";
    return bool(out);
}

void Input::keyEvent(const SDL_KeyboardEvent& k, std::vector<InputEvent>& out) {
    const bool down = k.down;
    const uint64_t ts = k.timestamp;
    if (!k.repeat) trace(std::string("key ") + SDL_GetKeyName(k.key) + (down ? " down" : " up"));
    if (kbs_.find(k.which) == kbs_.end()) addKeyboard(k.which, SDL_GetKeyboardNameForID(k.which));
    ExtraKeyboard* xk = nullptr;
    if (auto it = kbs_.find(k.which); it != kbs_.end() && multiKeyboard()) xk = &it->second;
    if (detect_ >= 0 && down) {  // Bind to: Detect... (Esc cancels); with several keyboards, this one
        if (k.key == SDLK_ESCAPE) detect_ = -1;
        else detectFrom(xk ? xk->id : "keyboard");
        return;
    }
    if (xk && capturing_ && captureId_ == xk->id) {  // Customize inputs of this keyboard
        if (down && k.key == SDLK_ESCAPE) capturing_ = false;
        else if (down && k.key == SDLK_DELETE) clearBinding(captureId_, captureControl_, captureSlot_);
        else if (down) captureFrom(xk->id, Source{Kind::Key, int(k.key)});
        return;
    }
    if (xk && xk->slot >= 0 && !capturing_) return updateKeyboard(*xk, k, out);  // a player's own keyboard
    if (capturing_) {
        if (down && k.key == SDLK_ESCAPE) {  // Esc cancels any capture
            capturing_ = false;
            return;
        }
        if (down && k.key == SDLK_DELETE) {  // Delete leaves the slot empty
            clearBinding(captureId_, captureControl_, captureSlot_);
            return;
        }
        if (captureId_ == "keyboard") {
            if (down) captureFrom("keyboard", key(k.key));
            if (down) keysDown_.insert(k.key);
            else keysDown_.erase(k.key);
            return;
        }
    }
    if (splitKeyboard_) {  // player 2's half of the keyboard
        auto p2 = [&](Action a) { emit(out, a, down, ts, ControllerMode::Guitar, 1); };
        switch (k.key) {
        case SDLK_H: p2(Action::Fret0); return;
        case SDLK_J: p2(Action::Fret1); return;
        case SDLK_K: p2(Action::Fret2); return;
        case SDLK_L: p2(Action::Fret3); return;
        case SDLK_SEMICOLON: p2(Action::Fret4); return;
        case SDLK_N: p2(Action::Up), p2(Action::Strum); return;
        case SDLK_M: p2(Action::Down), p2(Action::Strum); return;
        case SDLK_B: p2(Action::StarPower); return;
        case SDLK_O: p2(Action::Start); return;
        default: break;
        }
    }
    if (down) keysDown_.insert(k.key);
    else keysDown_.erase(k.key);
    const Bindings& b = bindingsFor("keyboard", Profile::Keyboard);
    const int kb = splitKeyboard_ ? 0 : keyboardSlot();
    bool bound = false;
    auto was = keyControls_;
    for (size_t c = 0; c < size_t(Control::Count); ++c) {
        bool now = false;
        if (!controlActive("keyboard", c)) {  // not this instrument's control
            keyControls_[c] = false;
            continue;
        }
        // The effect selector acts in songs only: its arrows stay menu helpers.
        const bool effect = Control(c) == C::EffectUp || Control(c) == C::EffectDown;
        for (const Source& s : b[c]) {
            const bool is = s.kind == Kind::Key && SDL_Keycode(s.index) == k.key;
            bound = bound || (is && !effect);
            now = now || (s.kind == Kind::Key && keysDown_.count(SDL_Keycode(s.index)));
        }
        keyControls_[c] = now;
    }
    // Require Strum off: the keyboard plays like the original's joypad (frets also strum).
    const ControllerMode mode = requireStrum("keyboard") ? ControllerMode::Guitar : ControllerMode::Joypad;
    controlEdges(was, keyControls_, mode, kb, false, ts, out);
    if (bound) return;
    // Esc / Backspace, Enter and the arrows work the menus whatever the
    // bindings (or the keyboard's player) are, unless bound to something
    // else. Enter, unbound, strums in a song (gd09's keyboard before 0.1.8,
    // when Start was Tab).
    Action a;
    switch (k.key) {
    case SDLK_ESCAPE: case SDLK_BACKSPACE: case SDLK_AC_BACK: a = Action::Back; break;  // AC_BACK: Android's back button
    case SDLK_RETURN: case SDLK_KP_ENTER:
        if (inGame()) {
            if (down) emit(out, Action::Strum, true, ts, mode, std::max(kb, 0));
            else emit(out, Action::Strum, false, ts, mode, std::max(kb, 0));
            return;
        }
        // Confirm; on a text entry (the band's name) the menus take it as
        // Start (UiManager::action), so the keyboard can finish the name.
        if (const size_t n = out.size(); emit(out, Action::Confirm, down, ts, mode, std::max(kb, 0)), out.size() > n)
            out.back().enterKey = true;
        return;
    case SDLK_UP: a = Action::Up; break;
    case SDLK_DOWN: a = Action::Down; break;
    case SDLK_LEFT: a = Action::Left; break;
    case SDLK_RIGHT: a = Action::Right; break;
    default: return;
    }
    emit(out, a, down, ts, mode, std::max(kb, 0));
}

// A1: an axis bound as a button is active past kAxisPress of full travel, and
// released below kAxisRelease (hysteresis). Pure and named so the self-test can
// pin the press/release points from the constants.
bool Input::axisButtonActive(Source::Kind kind, int delta, bool wasDown) {
    const int th = int((wasDown ? kAxisRelease : kAxisPress) * kAxisFull);
    return kind == Source::Kind::AxisPos ? delta > th : kind == Source::Kind::AxisNeg ? delta < -th : std::abs(delta) > th;
}

// A2: an axis past the tilt threshold in its bound direction (AxisAny keeps the
// legacy either-way read; gd09's XboxGuitar default binds the tilt AxisPos).
bool Input::tiltPast(Source::Kind kind, int delta) {
    const int th = int(kTiltThreshold * kAxisFull);
    return kind == Source::Kind::AxisPos ? delta > th : kind == Source::Kind::AxisNeg ? delta < -th : std::abs(delta) > th;
}

// A2: the tilt-hold state machine (one extra per-pad int). Returns true only
// once the tilt has stayed active kTiltHoldFrames consecutive frames, then
// stays true while held; inactive resets it.
bool Input::tiltDeploy(bool active, int& frames) {
    if (!active) {
        frames = 0;
        return false;
    }
    if (frames < kTiltHoldFrames) ++frames;
    return frames >= kTiltHoldFrames;
}

// A5: the digital-whammy deadzone, as a named 0..1 mapping.
float Input::whammyDeadzone(float raw01) {
    raw01 = std::clamp(raw01, 0.0f, 1.0f);
    return raw01 < kWhammyDeadzone ? 0.0f : (raw01 - kWhammyDeadzone) / (1.0f - kWhammyDeadzone);
}

bool Input::sourceActive(const Pad& p, const Source& s, bool wasDown) const {
    if (s.kind == Kind::Button) return s.index >= 0 && s.index < SDL_GAMEPAD_BUTTON_COUNT && p.buttons[size_t(s.index)];
    if (s.kind == Kind::Key || s.index < 0 || s.index >= SDL_GAMEPAD_AXIS_COUNT) return false;
    // A1: calibrated axis-as-button, kAxisPress / kAxisRelease (was 0.49 / 0.31).
    return axisButtonActive(s.kind, int(p.axes[size_t(s.index)]) - int(p.rest[size_t(s.index)]), wasDown);
}

void Input::update(Pad& p, uint64_t ts, std::vector<InputEvent>& out) {
    const Bindings& b = bindingsFor(p.guid, p.profile);
    if (ts < p.settleNs) {  // just connected: its axes' rest is what they report now; nothing is pressed yet
        p.rest = p.axes;
        return;
    }
    const bool joypad = p.profile == Profile::Joypad;
    // The analog whammy: the bound axes, from their rest (a bar resting at
    // -32768 spans the whole range; a centred stick either way). GH2's value
    // range is open (FINDINGS question 6); 0..1 is what Player expects [I].
    p.whammyAxis = 0;
    p.analogWhammy = false;
    for (const Source& s : b[size_t(C::Whammy)]) {
        if (s.kind == Kind::Button || s.kind == Kind::Key) continue;
        p.analogWhammy = true;
        const int rest = p.rest[size_t(s.index)], v = p.axes[size_t(s.index)];
        float x = rest < -30000 ? float(v - rest) / 65535.0f : std::abs(float(v - rest)) / 32767.0f;
        p.whammyAxis = std::max(p.whammyAxis, whammyDeadzone(x));  // A5: named deadzone
    }
    auto was = p.down;
    // A2: an axis-bound Gyro (gd09's XboxGuitar tilt) is driven per frame by
    // poll()'s tilt debounce - a held tilt sends no events - so this event pass
    // leaves it alone. A digital Gyro (a button, gd09's BACK) stays instant here.
    bool gyroAxis = false;
    for (const Source& s : b[size_t(C::Gyro)])
        gyroAxis = gyroAxis || s.kind == Kind::AxisPos || s.kind == Kind::AxisNeg || s.kind == Kind::AxisAny;
    for (size_t c = 0; c < size_t(Control::Count); ++c) {
        bool now = false;
        for (const Source& s : b[c]) now = now || sourceActive(p, s, was[c]);
        if (Control(c) == C::Whammy && p.whammyAxis > kWhammyAction) now = true;  // A5: named action threshold
        if (Control(c) == C::Gyro && gyroAxis) now = was[c];
        p.down[c] = now && controlActive("pad:" + std::to_string(SDL_GetGamepadID(p.pad)), c);
    }
    curGuitar_ = !joypad, curJoypad_ = joypad, curAnalog_ = p.analogWhammy;
    // A microphone is the Vocals seat (its voice is judged from the audio
    // input, not here): it never emits guitar actions (frets, strum, whammy,
    // Star Power), so a buttonless or stray-HID mic is never a dead guitar
    // that strums or misses. Menu helpers below still let any mic button work
    // the menus.
    if (p.mic) {
        p.whammyAxis = 0, p.analogWhammy = false;
    } else {
        controlEdges(was, p.down, requireStrum("pad:" + std::to_string(SDL_GetGamepadID(p.pad))) ? ControllerMode::Guitar : ControllerMode::Joypad,
                     p.slot, joypad, ts, out);
    }
    // The built-in menu helpers: d-pad left / right; a gamepad's south (select) and east (back).
    const std::array<bool, 4> help = {p.buttons[SDL_GAMEPAD_BUTTON_DPAD_LEFT], p.buttons[SDL_GAMEPAD_BUTTON_DPAD_RIGHT],
                                      joypad && p.buttons[SDL_GAMEPAD_BUTTON_SOUTH], joypad && p.buttons[SDL_GAMEPAD_BUTTON_EAST]};
    static constexpr Action kHelp[4] = {Action::Left, Action::Right, Action::Confirm, Action::Back};
    for (size_t k = 0; k < 4; ++k)
        if (help[k] != p.helper[k]) {
            p.helper[k] = help[k];
            if (p.slot >= 0 || !inGame() || onePlayerSong_ || kHelp[k] == Action::Back) emit(out, kHelp[k], help[k], ts, ControllerMode::Joypad, std::max(p.slot, 0));
        }
    curGuitar_ = curJoypad_ = curAnalog_ = false;
}

// The actions a device's held controls give, each at most once: a guitar's
// strum also moves the menus (the other way round when lefty); Select and
// the gyro are Star Power; a gamepad's frets take the lefty_joypad order.
// A device without a player works the menus as player 1; in a song it only
// pauses, unless the song has one player (D34, GD09-056: plays it).
Input::ActionSet Input::actionsOf(const std::array<bool, size_t(Control::Count)>& held, bool joypad, int player) const {
    ActionSet a;
    const bool lefty = lefty_[size_t(std::max(player, 0) & 1)];
    const bool play = !joypad || gamepadPlay_;
    for (size_t c = 0; c < size_t(Control::Count); ++c) {
        if (!held[c]) continue;
        if (player < 0 && inGame() && !onePlayerSong_ && C(c) != C::Start && C(c) != C::GuitarStart) continue;
        auto on = [&](Action x) { a.on[size_t(x)] = true; };
        switch (C(c)) {
        case C::Green: case C::Red: case C::Yellow: case C::Blue: case C::Orange: {
            int fret = int(c) - int(C::Green);
            if (lefty && joypad) fret = 4 - fret;  // lefty_joypad_guitar: kPad_X R2 R1 L1 L2 [C]
            // In the menus the frets are kPad buttons (UiManager::action):
            // green selects and red goes back, as gd01's App::uiButton does.
            if (play) on(Action(int(Action::Fret0) + fret));
            break;
        }
        case C::StrumUp: on(lefty && curGuitar_ ? Action::Down : Action::Up), on(Action::Strum), ++a.strums; break;
        case C::StrumDown: on(lefty && curGuitar_ ? Action::Up : Action::Down), on(Action::Strum), ++a.strums; break;
        case C::Whammy: if (play) on(Action::Whammy); break;
        case C::Select: case C::GuitarSelect: case C::Gyro: on(Action::StarPower); break;
        case C::Start: case C::GuitarStart: on(Action::Start); break;
        case C::MenuUp: on(Action::Up); break;
        case C::MenuDown: on(Action::Down); break;
        // Rock Band guitar: the solo frets play as their frets (RB reads the
        // colour bits); the effect selector has no consumer in this port yet.
        case C::SoloGreen: case C::SoloRed: case C::SoloYellow: case C::SoloBlue: case C::SoloOrange:
            if (play) on(Action(int(Action::Fret0) + int(c) - int(C::SoloGreen)));
            break;
        case C::EffectUp: case C::EffectDown: break;
        // Drums: the faithful DrumPlayer reads a kit's pads as frets (App's
        // kFretToLane: green fret0, red 1, yellow 2, blue 3, kick fret4). Rock
        // Band 1 has no cymbals: a cymbal plays its colour's pad.
        case C::DrumGreen: case C::CymbalGreen: on(Action::Fret0); break;
        case C::DrumRed: on(Action::Fret1); break;
        case C::DrumYellow: case C::CymbalYellow: on(Action::Fret2); break;
        case C::DrumBlue: case C::CymbalBlue: on(Action::Fret3); break;
        case C::Kick: on(Action::Fret4); break;
        // Vocals: the singer's buttons on any other input.
        case C::VoxConfirm: on(Action::Confirm); break;
        case C::VoxCancel: on(Action::Back); break;
        case C::VoxStart: on(Action::Start); break;
        case C::VoxSelect: on(Action::StarPower); break;
        case C::VoxUp: on(Action::Up); break;
        case C::VoxDown: on(Action::Down); break;
        case C::Count: break;
        }
    }
    return a;
}

// The actions that changed between two states of one device's controls: an
// action goes down when the first control giving it is pressed and up when
// the last is let go (never twice for one press). Strum is a pulse per strum
// control pressed. The keyboard's Start in the menus is select (enterKey:
// Start on a text entry, UiManager::action).
void Input::controlEdges(const std::array<bool, size_t(Control::Count)>& was, const std::array<bool, size_t(Control::Count)>& now,
                         ControllerMode mode, int player, bool joypad, uint64_t ts, std::vector<InputEvent>& out) {
    const ActionSet before = actionsOf(was, joypad, player), after = actionsOf(now, joypad, player);
    if (player < 0 && inGame() && !onePlayerSong_ && was != now)
        trace("  ignored: the controller has no player (GAMEPADS None) in a song with more players; only Start counts");
    const int pl = std::max(player, 0);
    const bool keyboardStart = device_ == -1 && !inGame();
    for (size_t k = 0; k < after.on.size(); ++k) {
        const Action a = Action(k);
        if (a == Action::Strum) continue;
        if (before.on[k] == after.on[k]) continue;
        if (a == Action::Start && keyboardStart) emit(out, Action::Confirm, after.on[k], ts, mode, pl, true);
        else emit(out, a, after.on[k], ts, mode, pl);
    }
    // Strum: one more strum control held strums again (release first if one was already down).
    const size_t s = size_t(Action::Strum);
    if (after.strums > before.strums) {
        if (before.on[s]) emit(out, Action::Strum, false, ts, mode, pl);
        emit(out, Action::Strum, true, ts, mode, pl);
    } else if (before.on[s] && !after.on[s]) {
        emit(out, Action::Strum, false, ts, mode, pl);
    }
}

float Input::whammyValue(int player) const {
    float w = 0;
    for (const auto& [id, p] : pads_)
        if (player < 0 || p.slot == player) w = std::max(w, p.whammyAxis);
    for (const auto& [id, m] : midiDevs_)
        if (player < 0 || m.slot == player) w = std::max(w, m.whammyAxis);
    // Shake-to-whammy joins the max for player 0 (the phone itself).
    if (player == 0) w = std::max(w, shakeWhammyValue());
    return w;
}

bool Input::analogWhammy(int player) const {
    for (const auto& [id, p] : pads_) {
        if (player >= 0 && p.slot != player) continue;
        for (const Source& s : bindingsFor(p.guid, p.profile)[size_t(C::Whammy)])
            if (s.kind != Kind::Button && s.kind != Kind::Key) return true;
    }
    for (const auto& [id, m] : midiDevs_) {
        if (player >= 0 && m.slot != player) continue;
        for (const Source& s : bindingsFor(m.guid, Profile::Midi)[size_t(C::Whammy)])
            if (s.kind == Kind::MidiCc) return true;
    }
    return false;
}

// ----------------------------------------------------------- the Gamepad menu

Input::Pad* Input::padById(const std::string& id) {
    if (id.rfind("pad:", 0) != 0) return nullptr;
    auto it = pads_.find(SDL_JoystickID(std::strtoul(id.c_str() + 4, nullptr, 10)));
    return it == pads_.end() ? nullptr : &it->second;
}

const Input::Pad* Input::padById(const std::string& id) const { return const_cast<Input*>(this)->padById(id); }

Input::MidiDev* Input::midiById(const std::string& id) {
    auto it = midiDevs_.find(id);
    return it == midiDevs_.end() ? nullptr : &it->second;
}

const Input::MidiDev* Input::midiById(const std::string& id) const { return const_cast<Input*>(this)->midiById(id); }

// The device's model, which its saved settings are kept by.
std::string Input::guidOf(const std::string& id) const {
    if (const Pad* p = padById(id)) return p->guid;
    if (const MidiDev* m = midiById(id)) return m->guid;
    if (const ExtraKeyboard* x = kbById(id)) return x->guid;
    return id == "keyboard" || id == "touch" ? id : "";
}

void Input::addKeyboard(SDL_KeyboardID id, const char* name) {
    const std::string n = name ? name : "";
    if (id == 0 || !gd::core::inputs::isPhysicalKeyboard(n) || kbs_.count(id)) return;
    ExtraKeyboard x;
    x.id = "kbd:" + std::to_string(id), x.name = n, x.guid = "keyboard:" + n;
    if (auto it = players_.find(x.guid); it != players_.end() && playerEnabled(it->second) && !slotTaken(it->second, nullptr))
        x.slot = it->second;
    kbs_[id] = x;
}

// The keyboards SDL reports now, kept in step (wave 12, multiple keyboards).
void Input::refreshKeyboards() {
    int n = 0;
    SDL_KeyboardID* ids = SDL_GetKeyboards(&n);
    std::set<SDL_KeyboardID> now;
    for (int i = 0; i < n; ++i) now.insert(ids[i]), addKeyboard(ids[i], SDL_GetKeyboardNameForID(ids[i]));
    SDL_free(ids);
    for (auto it = kbs_.begin(); it != kbs_.end();)
        it = (it->first < 0x40000000u && !now.count(it->first)) ? kbs_.erase(it) : std::next(it);  // 0x4...: the self-test's
}

Input::ExtraKeyboard* Input::kbById(const std::string& id) {
    for (auto& [kid, x] : kbs_)
        if (x.id == id) return &x;
    return nullptr;
}
const Input::ExtraKeyboard* Input::kbById(const std::string& id) const {
    for (const auto& [kid, x] : kbs_)
        if (x.id == id) return &x;
    return nullptr;
}

// A player's own keyboard: its keys drive its bindings for its player; the
// menu helpers (Esc / Backspace, Enter, arrows) work on it as on "keyboard".
void Input::updateKeyboard(ExtraKeyboard& x, const SDL_KeyboardEvent& k, std::vector<InputEvent>& out) {
    if (k.down) x.keys.insert(k.key);
    else x.keys.erase(k.key);
    const Bindings& b = bindingsFor(x.guid, Profile::Keyboard);
    bool bound = false;
    auto was = x.down;
    for (size_t c = 0; c < size_t(Control::Count); ++c) {
        bool now = false;
        for (const Source& s : b[c]) {
            bound = bound || (s.kind == Kind::Key && SDL_Keycode(s.index) == k.key && !(Control(c) == Control::EffectUp || Control(c) == Control::EffectDown));
            now = now || (s.kind == Kind::Key && x.keys.count(SDL_Keycode(s.index)));
        }
        x.down[c] = now && controlActive(x.id, c);
    }
    const ControllerMode mode = requireStrum(x.id) ? ControllerMode::Guitar : ControllerMode::Joypad;
    controlEdges(was, x.down, mode, x.slot, false, k.timestamp, out);
    if (bound) return;
    Action a;
    switch (k.key) {
    case SDLK_ESCAPE: case SDLK_BACKSPACE: a = Action::Back; break;
    case SDLK_RETURN: case SDLK_KP_ENTER: a = Action::Confirm; break;
    case SDLK_UP: a = Action::Up; break;
    case SDLK_DOWN: a = Action::Down; break;
    case SDLK_LEFT: a = Action::Left; break;
    case SDLK_RIGHT: a = Action::Right; break;
    default: return;
    }
    emit(out, a, k.down, k.timestamp, mode, x.slot);
}

std::vector<Input::Device> Input::devices() const {
    std::vector<Device> d;
    d.push_back({"keyboard", "Keyboard", profileName(Profile::Keyboard), keyboardSlot()});
    if (touch_) d.push_back({"touch", "Touch Screen", "Touch: taps, lanes, swipes, on-screen buttons", 0});
    std::vector<SDL_JoystickID> ids;
    for (const auto& [id, p] : pads_) ids.push_back(id);
    std::sort(ids.begin(), ids.end());
    for (SDL_JoystickID id : ids) {
        const Pad& p = pads_.at(id);
        d.push_back({"pad:" + std::to_string(id), p.name, profileName(p.profile), p.slot});
    }
    for (const auto& [id, m] : midiDevs_) d.push_back({id, m.name, profileName(Profile::Midi), m.slot});
    if (multiKeyboard())  // two or more keyboards: each can be a player's own
        for (const auto& [kid, x] : kbs_) d.push_back({x.id, "Keyboard: " + x.name, profileName(Profile::Keyboard), x.slot});
    return d;
}

void Input::setPlayer(const std::string& id, int player) {
    if (id == "touch") return;  // the touch screen always plays as player 1
    player = std::clamp(player, -1, kPlayers - 1);
    if (player >= 0 && !playerEnabled(player)) return;
    Pad* mine = padById(id);
    MidiDev* midi = midiById(id);
    ExtraKeyboard* xkb = kbById(id);
    if (!mine && !midi && !xkb && id != "keyboard") return;
    if (id == "keyboard") {
        // The keyboard shares its player with a pad that has it (keyboardSlot
        // falls back the same way): taking player 1 for the keyboard left the
        // owner's guitar at None (his controllers.json, GD09-058).
        players_["keyboard"] = player;
        save();
        return;
    }
    if (player >= 0) {  // one device per player: the one that had it swaps to this one's old player
        const int old = mine ? mine->slot : midi ? midi->slot : xkb ? xkb->slot : keyboardSlot();
        for (auto& [kid, x] : kbs_)
            if (&x != xkb && x.slot == player) x.slot = old, players_[x.guid] = old;
        if (id != "keyboard" && keyboardSlot() == player) players_["keyboard"] = old;
        for (auto& [jid, p] : pads_)
            if (&p != mine && p.slot == player) p.slot = old, p.chosenSlot = true, players_[p.guid] = old;
        for (auto& [mid, m] : midiDevs_)
            if (&m != midi && m.slot == player) m.slot = old, players_[m.guid] = old;
        // Disconnected devices saved with it choose again when they come back.
        for (auto it = players_.begin(); it != players_.end();) {
            bool connected = it->first == "keyboard";
            for (const auto& [jid, p] : pads_) connected = connected || p.guid == it->first;
            for (const auto& [mid, m] : midiDevs_) connected = connected || m.guid == it->first;
            for (const auto& [kid, x] : kbs_) connected = connected || x.guid == it->first;
            it = !connected && it->second == player ? players_.erase(it) : std::next(it);
        }
    }
    if (mine) mine->slot = player, mine->chosenSlot = true, players_[mine->guid] = player;
    else if (midi) midi->slot = player, players_[midi->guid] = player;
    else if (xkb) xkb->slot = player, players_[xkb->guid] = player;
    else players_["keyboard"] = player;
    save();
}

// Bind to: Detect... - the device whose button, key or note this is takes the player.
bool Input::detectFrom(const std::string& id) {
    if (detect_ < 0) return false;
    const int player = detect_;
    detect_ = -1;
    SDL_Log("Gamepad menu: %s detected for player %d", id.c_str(), player + 1);
    setPlayer(id, player);
    return true;
}

bool Input::requireStrum(const std::string& id) const {
    const std::string g = guidOf(id);
    if (auto it = requireStrum_.find(g); it != requireStrum_.end()) return it->second;
    if (id == "keyboard" || kbById(id)) return true;
    if (const Pad* p = padById(id)) return p->profile != Profile::Joypad;  // guitars strum; gamepads' frets also strum
    return false;  // touch and MIDI
}

void Input::setRequireStrum(const std::string& id, bool on) {
    const std::string g = guidOf(id);
    if (g.empty()) return;
    requireStrum_[g] = on;
    save();
}

const Input::Bindings& Input::bindings(const std::string& id) const {
    if (const Pad* p = padById(id)) return bindingsFor(p->guid, p->profile);
    if (const MidiDev* m = midiById(id)) return bindingsFor(m->guid, Profile::Midi);
    if (const ExtraKeyboard* x = kbById(id)) return bindingsFor(x->guid, Profile::Keyboard);
    return bindingsFor("keyboard", Profile::Keyboard);
}

std::string Input::sourceName(const std::string& id, const Source& s) const {
    if (s.kind == Kind::Key) return SDL_GetKeyName(SDL_Keycode(s.index));
    if (s.kind == Kind::MidiNote) {
        static const char* const kNotes[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        return std::string("Note ") + kNotes[size_t(s.index % 12)] + std::to_string(s.index / 12 - 1) + " (" + std::to_string(s.index) + ")";
    }
    if (s.kind == Kind::MidiCc) return "CC " + std::to_string(s.index);
    if (s.kind == Kind::Button) {
        static const char* const kButtons[] = {"A", "B", "X", "Y", "Back", "Guide", "Start", "Left Stick", "Right Stick",
                                               "LB", "RB", "D-Pad Up", "D-Pad Down", "D-Pad Left", "D-Pad Right", "Misc",
                                               "Paddle 1", "Paddle 2", "Paddle 3", "Paddle 4", "Touchpad", "Misc 2",
                                               "Misc 3", "Misc 4", "Misc 5", "Misc 6"};
        // PlayStation-style pads show their face-button symbols' names.
        if (const Pad* p = padById(id); p && s.index <= SDL_GAMEPAD_BUTTON_NORTH) {
            SDL_GamepadButtonLabel l = SDL_GetGamepadButtonLabel(p->pad, SDL_GamepadButton(s.index));
            if (l == SDL_GAMEPAD_BUTTON_LABEL_CROSS) return "Cross";
            if (l == SDL_GAMEPAD_BUTTON_LABEL_CIRCLE) return "Circle";
            if (l == SDL_GAMEPAD_BUTTON_LABEL_SQUARE) return "Square";
            if (l == SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE) return "Triangle";
        }
        return s.index >= 0 && s.index < int(std::size(kButtons)) ? kButtons[s.index] : "Button " + std::to_string(s.index);
    }
    static const char* const kAxes[] = {"Left Stick X", "Left Stick Y", "Right Stick X", "Right Stick Y", "LT", "RT"};
    std::string n = s.index >= 0 && s.index < 6 ? kAxes[s.index] : "Axis " + std::to_string(s.index);
    if (s.index >= 4) return n;  // triggers: one way
    return n + (s.kind == Kind::AxisPos ? " +" : s.kind == Kind::AxisNeg ? " -" : "");
}

bool Input::controlDown(const std::string& id, Control c) const {
    if (const Pad* p = padById(id)) return p->down[size_t(c)];
    if (const MidiDev* m = midiById(id)) return m->down[size_t(c)];
    if (const ExtraKeyboard* x = kbById(id)) return x->down[size_t(c)];
    return id == "keyboard" && keyControls_[size_t(c)];
}

std::vector<std::string> Input::rawPressed(const std::string& id) const {
    std::vector<std::string> v;
    if (const Pad* p = padById(id)) {
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
            if (p->buttons[size_t(b)]) v.push_back(sourceName(id, btn(SDL_GamepadButton(b))));
    } else if (const MidiDev* m = midiById(id)) {
        for (int n = 0; n < 128; ++n)
            if (m->notes[size_t(n)]) v.push_back(sourceName(id, {Kind::MidiNote, n}));
    } else if (const ExtraKeyboard* x = kbById(id)) {
        for (SDL_Keycode k : x->keys) v.push_back(SDL_GetKeyName(k));
    } else if (id == "keyboard") {
        for (SDL_Keycode k : keysDown_) v.push_back(SDL_GetKeyName(k));
    }
    return v;
}

std::vector<std::pair<std::string, float>> Input::rawAxes(const std::string& id) const {
    std::vector<std::pair<std::string, float>> v;
    if (const Pad* p = padById(id))
        for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a)
            v.push_back({sourceName(id, axis(Kind::AxisAny, SDL_GamepadAxis(a))), float(p->axes[size_t(a)]) / 32767.0f});
    if (const MidiDev* m = midiById(id))
        for (int c = 0; c < 128; ++c)
            if (m->cc[size_t(c)]) v.push_back({sourceName(id, {Kind::MidiCc, c}), float(m->cc[size_t(c)]) / 127.0f});
    return v;
}

void Input::beginCapture(const std::string& id, Control c, size_t slot) {
    capturing_ = true;
    captureId_ = id;
    captureControl_ = c;
    captureSlot_ = std::min(slot, kSlots - 1);
    if (const Pad* p = padById(id)) captureRest_ = p->axes;
}

bool Input::captureFrom(const std::string& id, const Source& s) {
    if (!capturing_ || id != captureId_) return false;
    capturing_ = false;
    std::vector<Source> list = bindings(id)[size_t(captureControl_)];
    list.resize(kSlots, Source{Kind::Key, int(SDLK_UNKNOWN)});
    list[captureSlot_] = s;
    // The other slot keeps its source unless it is the same one.
    const size_t other = captureSlot_ ^ 1;
    if (list[other] == s) list[other] = Source{Kind::Key, int(SDLK_UNKNOWN)};
    std::vector<Source> kept;
    for (const Source& x : list)
        if (!(x.kind == Kind::Key && x.index == int(SDLK_UNKNOWN))) kept.push_back(x);
    // Slot 2 alone moves to slot 1 when slot 1 is empty (the list has no holes).
    setBinding(id, captureControl_, kept);
    return true;
}

void Input::clearBinding(const std::string& id, Control c, size_t slot) {
    if (capturing_ && captureId_ == id && captureControl_ == c) capturing_ = false;
    std::vector<Source> list = bindings(id)[size_t(c)];
    if (slot < list.size()) list.erase(list.begin() + long(slot));
    setBinding(id, c, list);
}

void Input::clearBinding(const std::string& id, Control c) {
    if (capturing_ && captureId_ == id && captureControl_ == c) capturing_ = false;
    setBinding(id, c, {});
}

void Input::setBinding(const std::string& id, Control c, std::vector<Source> s) {
    std::string guid = "keyboard";
    Profile profile = Profile::Keyboard;
    if (const Pad* p = padById(id)) guid = p->guid, profile = p->profile;
    else if (const MidiDev* m = midiById(id)) guid = m->guid, profile = Profile::Midi;
    else if (id != "keyboard") return;
    Bindings b = bindingsFor(guid, profile);
    if (s.size() > kSlots) s.resize(kSlots);
    b[size_t(c)] = std::move(s);
    overrides_[guid] = b;
    save();
    resync(id);
}

// After the bindings change: the controls take the device's current state without an action.
void Input::resync(const std::string& id) {
    if (Pad* p = padById(id)) {
        const Bindings& b = bindingsFor(p->guid, p->profile);
        for (size_t c = 0; c < size_t(Control::Count); ++c) {
            bool now = false;
            for (const Source& x : b[c]) now = now || sourceActive(*p, x, p->down[c]);
            p->down[c] = now;
        }
    } else if (MidiDev* m = midiById(id)) {
        m->down = {};
    } else if (id == "keyboard") {
        const Bindings& b = bindingsFor("keyboard", Profile::Keyboard);
        for (size_t c = 0; c < size_t(Control::Count); ++c) {
            bool now = false;
            for (const Source& x : b[c]) now = now || (x.kind == Kind::Key && keysDown_.count(SDL_Keycode(x.index)));
            keyControls_[c] = now && controlActive("keyboard", c);
        }
    }
}

void Input::resetBindings(const std::string& id) {
    const std::string g = guidOf(id);
    overrides_.erase(g);
    requireStrum_.erase(g);
    resync(id);
    save();
}

void Input::beginEdit(const std::string& id) {
    if (editing()) commitEdit();
    editId_ = id, editGuid_ = guidOf(id);
    auto o = overrides_.find(editGuid_);
    auto r = requireStrum_.find(editGuid_);
    edit_ = {o != overrides_.end(), r != requireStrum_.end(), r != requireStrum_.end() && r->second, o != overrides_.end() ? o->second : Bindings{}};
    saveHeld_ = true;
}

void Input::commitEdit() {
    if (!editing()) return;
    capturing_ = false;
    saveHeld_ = false;
    editId_.clear();
    save();
}

void Input::discardEdit() {
    if (!editing()) return;
    capturing_ = false;
    if (edit_.hadOverride) overrides_[editGuid_] = edit_.bindings;
    else overrides_.erase(editGuid_);
    if (edit_.hadStrum) requireStrum_[editGuid_] = edit_.strum;
    else requireStrum_.erase(editGuid_);
    resync(editId_);
    saveHeld_ = false;
    editId_.clear();
}

Input::Instrument Input::instrument(const std::string& id) const {
    if (auto it = rbParts_.find(guidOf(id)); it != rbParts_.end()) return it->second;
    if (midiById(id)) return Instrument::Midi;
    if (const Pad* p = padById(id)) {
        if (p->mic) return Instrument::Vocals;  // a microphone sings by default (isRockBandMic)
        if (p->kit) return Instrument::Drums;   // a drum kit drums by default (wave 12)
        return p->profile == Profile::Joypad ? Instrument::Gamepad : Instrument::Guitar;
    }
    return Instrument::Guitar;  // the keyboard and touch play the guitar part
}

std::vector<Input::Instrument> Input::instruments(const std::string& id) const {
    if (midiById(id)) return {Instrument::Midi, Instrument::Drums};
    // A microphone defaults to Vocals; Gamepad stays available in case SDL
    // mis-identified a real controller as a mic.
    if (const Pad* p = padById(id); p && p->mic) return {Instrument::Vocals, Instrument::Gamepad};
    if (padById(id)) return {Instrument::Guitar, Instrument::Gamepad, Instrument::Drums, Instrument::Vocals};
    return {Instrument::Guitar, Instrument::Drums, Instrument::Vocals};
}

bool Input::controlActive(const std::string& id, size_t c) const {
    namespace in = gd::core::inputs;
    // Rock Band: 4 players, drums, vocals, the Rock Band guitar rows.
    static const in::GameCaps kCaps{4, true, true, true, false};
    static const std::vector<bool> kMasks[5] = {
        in::activeControls(in::InstrumentType::Guitar5, kCaps), in::activeControls(in::InstrumentType::Gamepad, kCaps),
        in::activeControls(in::InstrumentType::Midi, kCaps), in::activeControls(in::InstrumentType::Drums, kCaps),
        in::activeControls(in::InstrumentType::Vocals, kCaps)};
    return c < in::kControls && kMasks[size_t(instrument(id))][c];  // Instrument order: Guitar, Gamepad, Midi, Drums, Vocals
}

std::string Input::micDevice(int player) const { return player >= 0 && player < 4 ? mics_[size_t(player)] : std::string(); }
void Input::setMicDevice(int player, const std::string& device) {
    if (player < 0 || player >= 4) return;
    mics_[size_t(player)] = device;
    save();
}

void Input::setInstrument(const std::string& id, Instrument i) {
    // Rock Band's parts: the player's instrument in the menus (the drum
    // kit, a microphone) [I: the port's choice; RB asks the controller].
    if (i == Instrument::Drums || i == Instrument::Vocals) {
        rbParts_[guidOf(id)] = i;
        save();
        return;
    }
    rbParts_.erase(guidOf(id));
    Pad* p = padById(id);
    // Overriding a mic to a real controller type (SDL mis-identified it):
    // drop the mic flag so it plays as that type and is not forced to Vocals.
    if (p && p->mic) p->mic = false;
    if (!p || i == Instrument::Midi || instrument(id) == i) return;
    // A guitar: the detected guitar type, else a PS2 guitar (adapter), as
    // gd01; the exact guitar type stays a choice (deviceType / cycleDeviceType).
    Profile to = i == Instrument::Gamepad ? Profile::Joypad : p->detected != Profile::Joypad ? p->detected : Profile::Ps2Guitar;
    if (to == p->detected) types_.erase(p->guid);
    else types_[p->guid] = to;
    p->profile = to;
    p->down = {};
    resync(id);
    save();
}

bool Input::exportTo(const std::string& file) const {
    std::ifstream in(savePath("controllers.json"));
    std::string text = in ? std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()) : "{}\n";
    std::ofstream out(file);
    out << text;
    return bool(out);
}

bool Input::importFrom(const std::string& file) {
    std::ifstream in(file);
    if (!in) return false;
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    try {
        if (Json::parse(text).type != Json::Type::Object) return false;
    } catch (const std::exception& ex) {
        SDL_Log("import controllers %s: %s", file.c_str(), ex.what());
        return false;
    }
    {
        std::ofstream out(savePath("controllers.json"));
        out << text;
        if (!out) return false;
    }
    overrides_.clear(), players_.clear(), types_.clear(), requireStrum_.clear();
    p2Enabled_ = true;
    load();
    for (auto& [jid, p] : pads_) {  // the connected pads take their imported type and player
        auto t = types_.find(p.guid);
        p.profile = t != types_.end() ? t->second : p.detected;
        if (auto pl = players_.find(p.guid); pl != players_.end()) p.slot = playerEnabled(pl->second) ? pl->second : -1, p.chosenSlot = true;
        p.down = {};
    }
    for (auto& [mid, m] : midiDevs_)
        if (auto pl = players_.find(m.guid); pl != players_.end()) m.slot = playerEnabled(pl->second) ? pl->second : -1;
    return true;
}

bool Input::midiAvailable() const { return midi_ && midi_->available(); }
std::string Input::midiBackend() const { return midi_ ? midi_->backend() : MidiIn().backend(); }

void Input::addGenericMapping(SDL_JoystickID id) {
    SDL_Joystick* j = SDL_OpenJoystick(id);
    if (!j) return;
    const int buttons = SDL_GetNumJoystickButtons(j), axes = SDL_GetNumJoystickAxes(j), hats = SDL_GetNumJoystickHats(j);
    std::string name = SDL_GetJoystickName(j) ? SDL_GetJoystickName(j) : "Controller";
    char guid[64];
    SDL_GUIDToString(SDL_GetJoystickGUID(j), guid, sizeof guid);
    SDL_CloseJoystick(j);
    if (buttons <= 0) return;  // sensors and the like
    for (char& c : name)
        if (c == ',') c = ' ';
    // Buttons and axes in order; the first hat is the d-pad. The Gamepads
    // screen rebinds anything (captured from this mapping).
    static const char* const kButtons[] = {"a", "b", "x", "y", "leftshoulder", "rightshoulder", "back", "start",
                                           "leftstick", "rightstick", "guide", "misc1", "paddle1", "paddle2",
                                           "paddle3", "paddle4", "misc2", "misc3", "misc4", "misc5", "misc6", "touchpad"};
    static const char* const kAxes[] = {"leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger"};
    std::string m = std::string(guid) + "," + name + " (generic)";
    for (int b = 0; b < buttons && b < int(std::size(kButtons)); ++b) m += std::string(",") + kButtons[b] + ":b" + std::to_string(b);
    for (int a = 0; a < axes && a < int(std::size(kAxes)); ++a) m += std::string(",") + kAxes[a] + ":a" + std::to_string(a);
    if (hats > 0) m += ",dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8";
    m += ",";
    if (SDL_AddGamepadMapping(m.c_str()) < 0) SDL_Log("generic mapping for %s: %s", name.c_str(), SDL_GetError());
    else SDL_Log("Controller without a known mapping: %s (%d buttons, %d axes, %d hats), generic mapping added", name.c_str(), buttons, axes, hats);
}

// ------------------------------------------------------------------- touch

const char* Input::touchOptionName(int i) {
    static const char* const kNames[] = {"On-Screen Buttons", "Two-Finger Swipe Up (in a song)",
                                         "Two-Finger Swipe Down (in a song)", "Pause Corner (in a song)"};
    return i >= 0 && i < kTouchOptions ? kNames[i] : "";
}

std::string Input::touchOptionValue(int i) const {
    static const char* const kValues[kTouchOptions][3] = {{"When touched", "Always", "Off"},
                                                          {"Star Power", "Pause", "Nothing"},
                                                          {"Star Power", "Pause", "Nothing"},
                                                          {"Top right", "Top left", "None"}};
    return i >= 0 && i < kTouchOptions ? kValues[i][touchOpt_[size_t(i)]] : "";
}

void Input::cycleTouchOption(int i, int dir) {
    if (i < 0 || i >= kTouchOptions) return;
    touchOpt_[size_t(i)] = (touchOpt_[size_t(i)] + (dir < 0 ? 2 : 1)) % 3;
    save();
}

void Input::resetTouchOptions() {
    touchOpt_ = {0, 0, 1, 0};
    save();
}

std::vector<Input::TouchButton> Input::touchButtons() const {
    std::vector<TouchButton> b;
    if (!touch_ || touchOpt_[0] == 2 || (touchOpt_[0] == 0 && !touchUsed_)) return b;
    if (inGame()) {
        if (touchOpt_[3] == 0) b.push_back({Action::Start, 1280 - 42, 46, kPauseR});
        if (touchOpt_[3] == 1) b.push_back({Action::Start, 42, 46, kPauseR});
        return b;
    }
    b.push_back({Action::Up, kButtonX, 300, kButtonR});
    b.push_back({Action::Down, kButtonX, 386, kButtonR});
    b.push_back({Action::Start, kButtonX, 472, kButtonR});
    return b;
}

// A two-finger swipe: in a song what the settings say, in the menus Up / Down.
void Input::touchGesture(bool up, bool game, uint64_t ts, std::vector<InputEvent>& out) {
    Action a = up ? Action::Up : Action::Down;
    if (game) {
        const int what = touchOpt_[up ? 1 : 2];
        if (what == 2) return;
        a = what == 0 ? Action::StarPower : Action::Start;
    }
    emit(out, a, true, ts, ControllerMode::Joypad, 0);
    emit(out, a, false, ts, ControllerMode::Joypad, 0);
}

void Input::touchMotion(const SDL_TouchFingerEvent& f) {
    auto it = fingers_.find(f.fingerID);
    if (it == fingers_.end() || !toMenu_) return;
    Finger& fg = it->second;
    toMenu_(f.x, f.y, fg.mx, fg.my);
    if (std::abs(fg.mx - fg.x0) > kSlide || std::abs(fg.my - fg.y0) > kSlide) fg.moved = true;
}

void Input::touchEvent(const SDL_TouchFingerEvent& f, bool down, std::vector<InputEvent>& out) {
    const uint64_t ts = f.timestamp;
    const bool game = inGame();
    if (!down) {  // lifted or cancelled
        auto it = fingers_.find(f.fingerID);
        if (it == fingers_.end()) return;
        Finger fg = it->second;
        fingers_.erase(it);
        if (toMenu_) toMenu_(f.x, f.y, fg.mx, fg.my);
        if (std::abs(fg.mx - fg.x0) > kSlide || std::abs(fg.my - fg.y0) > kSlide) fg.moved = true;
        if (fg.button >= 0) return emit(out, Action(fg.button), false, ts, ControllerMode::Joypad, 0);
        if (fg.fret >= 0) return emit(out, Action(int(Action::Fret0) + fg.fret), false, ts, ControllerMode::Joypad, fg.player);
        if (fg.done) return;
        // With its partner finger (landed together, not on a lane or button):
        // both slid the same way up or down -> a swipe; neither slid -> in a
        // song, a two-finger tap (Star Power).
        for (auto& [id, o] : fingers_) {
            if (o.fret >= 0 || o.button >= 0 || o.done || !fg.multi || !o.multi) continue;
            if (fg.downNs > o.downNs ? fg.downNs - o.downNs > kTwoFingerNs : o.downNs - fg.downNs > kTwoFingerNs) continue;
            const float dy = fg.my - fg.y0, ody = o.my - o.y0;
            if (std::abs(dy) > kSwipe && std::abs(ody) > kSwipe && (dy < 0) == (ody < 0) && std::abs(dy) > std::abs(fg.mx - fg.x0)) {
                touchGesture(dy < 0, game, ts, out);
                o.done = true;
            } else if (game && !fg.moved && !o.moved) {
                emit(out, Action::StarPower, true, ts, ControllerMode::Joypad, 0);
                emit(out, Action::StarPower, false, ts, ControllerMode::Joypad, 0);
                o.done = true;
            }
            break;
        }
        // The menus: a lone finger that did not slide is a click where it landed.
        if (!game && !fg.multi && !fg.moved) menuTaps_.push_back({fg.x0, fg.y0});
        return;
    }
    touchUsed_ = true;
    float mx = 0, my = 0;
    if (toMenu_) toMenu_(f.x, f.y, mx, my);
    Finger fg{0, -1, mx, my, ts, mx, my};
    // An on-screen button: held while the finger stays down.
    for (const TouchButton& b : touchButtons())
        if (std::hypot(mx - b.x, my - b.y) <= b.r * 1.3f) {
            fg.button = int(b.action);
            fingers_[f.fingerID] = fg;
            return emit(out, b.action, true, ts, ControllerMode::Joypad, 0);
        }
    // Landing with another free finger (within 250 ms): a two-finger tap or swipe.
    for (auto& [id, o] : fingers_)
        if (o.fret < 0 && o.button < 0 && ts - o.downNs < kTwoFingerNs) o.multi = fg.multi = true;
    if (!game) {
        fingers_[f.fingerID] = fg;
        return;
    }
    const bool corner = touchOpt_[3] == 0 ? mx >= kPauseX0 && my <= kPauseY1 : touchOpt_[3] == 1 && mx <= 1280 - kPauseX0 && my <= kPauseY1;
    if (corner) {
        emit(out, Action::Start, true, ts, ControllerMode::Joypad, 0);
        emit(out, Action::Start, false, ts, ControllerMode::Joypad, 0);
        return;
    }
    // The nearest lane at the finger's height, within 0.6 of the lane spacing.
    float best = 1e9f;
    for (int p = 0; p < kPlayers; ++p) {
        const TouchLanes& l = lanes_[size_t(p)];
        if (!l.active) continue;
        float dy = l.farY[2] - l.nearY[2];
        if (std::abs(dy) < 1) continue;
        float u = (my - l.nearY[2]) / dy;
        if (u > 1) continue;  // above the highway's far end
        auto laneX = [&](int k) { return l.nearX[size_t(k)] + (l.farX[size_t(k)] - l.nearX[size_t(k)]) * std::max(u, 0.0f); };
        float spacing = std::abs(laneX(1) - laneX(0));
        for (int k = 0; k < 5; ++k) {
            float d = std::abs(mx - laneX(k));
            if (d < best && d < spacing * 0.6f) best = d, fg.fret = k, fg.player = p;
        }
    }
    if (fg.fret >= 0) {
        fg.multi = false;
        emit(out, Action(int(Action::Fret0) + fg.fret), true, ts, ControllerMode::Joypad, fg.player);
        PendingStrum& s = strum_[size_t(fg.player)];
        if (!s.on) s.on = true, s.dueNs = ts + kChordNs;
        s.ts = ts;  // strum with the chord's last finger
        fingers_[f.fingerID] = fg;
        return;
    }
    // Off the lanes: a tap on the Star Power meter deploys at once.
    if (mx >= kMeterX0 && mx <= kMeterX1 && my >= kMeterY0 && !fg.multi) {
        emit(out, Action::StarPower, true, ts, ControllerMode::Joypad, 0);
        emit(out, Action::StarPower, false, ts, ControllerMode::Joypad, 0);
        fg.done = true;
    }
    fingers_[f.fingerID] = fg;
}

// MIDI: the ports are looked for every 2 s; each one is a device like a pad
// (its id "midi:<port>", its model the port's name without ALSA's client
// numbers). A note is a button; a controller is pressed past half way and
// gives the whammy its value.
void Input::pollMidi(uint64_t nowNs, std::vector<InputEvent>& out) {
#ifdef __ANDROID__
    (void)nowNs, (void)out;
#else
    if (!midi_) midi_ = std::make_unique<MidiIn>();
    if (!midi_->available()) return;
    if (nowNs >= midiRefreshNs_) {
        midiRefreshNs_ = nowNs + 2000000000ull;
        midi_->refresh();
        const auto ports = midi_->ports();
        for (auto it = midiDevs_.begin(); it != midiDevs_.end();) {
            if (std::find(ports.begin(), ports.end(), it->second.name) != ports.end()) {
                ++it;
                continue;
            }
            std::array<bool, size_t(Control::Count)> none{};  // gone: it releases everything it held
            device_ = int64_t(std::hash<std::string>{}(it->first) | 1);
            controlEdges(it->second.down, none, ControllerMode::Guitar, it->second.slot, false, nowNs, out);
            it = midiDevs_.erase(it);
        }
        for (const std::string& name : ports) {
            const std::string id = "midi:" + name;
            if (midiDevs_.count(id)) continue;
            MidiDev m;
            m.id = id, m.name = name, m.guid = "midi:" + name;
            // ALSA names end with the client and port numbers ("... 20:0"), which change.
            if (size_t sp = m.guid.find_last_of(' '); sp != std::string::npos && m.guid.find(':', sp) != std::string::npos) m.guid.resize(sp);
            if (auto pl = players_.find(m.guid); pl != players_.end() && pl->second >= 0 && playerEnabled(pl->second) && !slotTaken(pl->second, nullptr))
                m.slot = pl->second;
            midiDevs_[id] = m;
        }
    }
    for (const MidiIn::Event& e : midi_->take()) {
        MidiDev* m = midiById("midi:" + e.port);
        if (!m) continue;
        const std::string id = m->id;
        device_ = int64_t(std::hash<std::string>{}(id) | 1);
        if (e.note) m->notes[size_t(e.index)] = uint8_t(e.value);
        else m->cc[size_t(e.index)] = uint8_t(e.value);
        const bool press = e.note ? e.value > 0 : e.value >= 64;
        if (press && detectFrom(id)) continue;
        if (capturing_ && captureId_ == id) {
            if (press) captureFrom(id, {e.note ? Kind::MidiNote : Kind::MidiCc, e.index});
            continue;
        }
        if (press) touchUsed_ = false;
        updateMidi(*m, e.ns, out);
    }
#endif
}

void Input::updateMidi(MidiDev& m, uint64_t ts, std::vector<InputEvent>& out) {
    const Bindings& b = bindingsFor(m.guid, Profile::Midi);
    m.whammyAxis = 0;
    for (const Source& s : b[size_t(C::Whammy)])
        if (s.kind == Kind::MidiCc) m.whammyAxis = std::max(m.whammyAxis, float(m.cc[size_t(s.index & 127)]) / 127.0f);
    auto was = m.down;
    for (size_t c = 0; c < size_t(Control::Count); ++c) {
        bool now = false;
        for (const Source& s : b[c]) {
            if (s.kind == Kind::MidiNote) now = now || m.notes[size_t(s.index & 127)] > 0;
            if (s.kind == Kind::MidiCc) now = now || m.cc[size_t(s.index & 127)] >= (was[c] ? 40 : 64);
        }
        if (Control(c) == C::Whammy && m.whammyAxis > kWhammyAction) now = true;  // A5: named action threshold
        m.down[c] = now && controlActive(m.id, c);
    }
    curAnalog_ = m.whammyAxis > 0;
    controlEdges(was, m.down, requireStrum(m.id) ? ControllerMode::Guitar : ControllerMode::Joypad, m.slot, false, ts, out);
    curAnalog_ = false;
}

// ----------------------------------------------------------- shake-to-whammy
//
// Phone shake -> the existing Whammy path, Android only. There is no shake
// function in gd09's original game; this adds one, and
// only for Whammy — Tilt/Gyro (Star Power) is never touched by shaking.
//
// How it works, and why it holds like a bar: every frame poll() samples the
// SDL accelerometer, low-passes it to estimate gravity (so slowly rotating
// the phone does not count as a shake), and measures the dynamic part
// |a - gravity|. Two strong samples within 250 ms arm the shake (a single
// bump, e.g. one footstep, does not); every further strong sample extends
// the hold by 300 ms, so shaking continuously keeps Whammy down and stops
// when shaking stops. While active, Input emits Action::Whammy down/up
// (App turns that into Player::setWhammy, i.e. whammyHeld_ -> whammying()
// true, exactly like holding Shift) and whammyValue() reports a varying
// 0..1 value from the shake strength, so setWhammyValue() also sees the bar
// moving. Physical bars, Shift and touch are untouched: whammyValue() takes
// the max of all sources, and the Whammy event is only an extra down/up
// edge, never a replacement.
//
// Tuning (env, read once, for on-device tuning without a rebuild):
//   GD09_SHAKE_THRESHOLD — dynamic accel (m/s^2) counting as strong.
//     Default 4.0: walking is typically 1-2, a real hand shake 5-15. Lower
//     = easier to trigger, more false positives; higher = harder.
//   GD09_SHAKE_HOLD_MS — hold after the last strong sample. Default 300.
//   GD09_SHAKE_FORCE — set to 1 to also try on non-Android (still needs a
//     real SDL accelerometer; on a desktop without one it stays a no-op).
void Input::pollShake(uint64_t nowNs, std::vector<InputEvent>& out) {
    auto release = [&] {
        if (!shakeActive_) return;
        shakeActive_ = false;
        shakeValue_ = 0;
        emit(out, Action::Whammy, false, nowNs, ControllerMode::Guitar, 0);
        SDL_Log("shake whammy: off");
    };
    // Only in a song: in menus a Whammy edge is harmless, but there is
    // nothing to whammy, so do not arm there and release on leaving a song.
    // Enhanced Settings > Shake for Whammy turns it off.
    if (!inGame() || !shakeOn_) {
        release();
        return;
    }
    const char* platform = SDL_GetPlatform();
    const bool force = SDL_getenv("GD09_SHAKE_FORCE") != nullptr;
    if (!force && (!platform || std::string(platform) != "Android")) return;
    if (!shakeTried_) {
        shakeTried_ = true;
        if (!SDL_InitSubSystem(SDL_INIT_SENSOR)) {
            SDL_Log("shake whammy: SDL_INIT_SENSOR failed: %s", SDL_GetError());
            return;
        }
        int count = 0;
        SDL_SensorID* ids = SDL_GetSensors(&count);
        if (ids) {
            for (int i = 0; i < count && !shakeSensor_; ++i) {
                // The phone's own accelerometer only: not a Joy-Con / Wii
                // accelerometer (ACCEL_L/R), which would belong to a pad.
                if (SDL_GetSensorTypeForID(ids[i]) == SDL_SENSOR_ACCEL)
                    shakeSensor_ = SDL_OpenSensor(ids[i]);
            }
            SDL_free(ids);
        }
        if (shakeSensor_) SDL_Log("shake whammy: accelerometer open (%s)", SDL_GetSensorName(shakeSensor_));
        else SDL_Log("shake whammy: no accelerometer sensor found");
    }
    if (!shakeSensor_) return;
    SDL_UpdateSensors();
    float a[3] = {0, 0, 0};
    if (!SDL_GetSensorData(shakeSensor_, a, 3)) return;
    if (!shakeGravInit_) {
        shakeGrav_[0] = a[0], shakeGrav_[1] = a[1], shakeGrav_[2] = a[2];
        shakeGravInit_ = true;
        shakeLastSampleNs_ = nowNs;
        return;
    }
    shakeLastSampleNs_ = nowNs;
    // Gravity estimate: slow low-pass, so a slow rotation of the phone
    // (gravity vector moving) is absorbed, while a shake is not.
    for (int i = 0; i < 3; ++i) shakeGrav_[i] = shakeGrav_[i] * 0.92f + a[i] * 0.08f;
    float dyn2 = 0;
    for (int i = 0; i < 3; ++i) {
        float d = a[i] - shakeGrav_[i];
        dyn2 += d * d;
    }
    const float dyn = std::sqrt(dyn2);
    static const float kThreshold = [] {
        if (const char* v = SDL_getenv("GD09_SHAKE_THRESHOLD")) {
            float f = std::strtof(v, nullptr);
            if (f > 0) return f;
        }
        return 4.0f;
    }();
    static const uint64_t kHoldNs = [] {
        if (const char* v = SDL_getenv("GD09_SHAKE_HOLD_MS")) {
            long ms = std::strtol(v, nullptr, 10);
            if (ms > 0) return uint64_t(ms) * 1000000ull;
        }
        return 300000000ull;
    }();
    if (dyn > kThreshold) {
        if (nowNs - shakeLastStrongNs_ > 250000000u) shakeStrongCount_ = 0;
        shakeLastStrongNs_ = nowNs;
        ++shakeStrongCount_;
        // Varying strength (not a flat value) keeps setWhammyValue() seeing
        // the bar move, which keeps whammyMoving() true while shaking.
        shakeValue_ = std::clamp((dyn - kThreshold) / 8.0f, 0.15f, 1.0f);
        if (!shakeActive_ && shakeStrongCount_ >= 2) {
            shakeActive_ = true;
            emit(out, Action::Whammy, true, nowNs, ControllerMode::Guitar, 0);
            SDL_Log("shake whammy: on (dyn=%.1f)", dyn);
        }
        if (shakeActive_) shakeActiveUntilNs_ = nowNs + kHoldNs;
    } else if (shakeActive_ && nowNs > shakeActiveUntilNs_) {
        release();
    }
}

void Input::drainKernel() const {
#if defined(__linux__)
    for (auto& [id, k] : kernel_) {
        input_event e[64];
        for (ssize_t n; k.fd >= 0 && (n = read(k.fd, e, sizeof e)) > 0;)
            for (ssize_t i = 0; i < n / ssize_t(sizeof(input_event)); ++i) {
                if (e[i].type == EV_SYN && e[i].code == SYN_DROPPED) ++k.dropped;
                else if (e[i].type != EV_SYN && e[i].type != EV_MSC) ++k.events;
            }
    }
#endif
}

void Input::closeKernel(SDL_JoystickID id) {
#if defined(__linux__)
    if (auto it = kernel_.find(id); it != kernel_.end()) {
        if (it->second.fd >= 0) ::close(it->second.fd);
        kernel_.erase(it);
    }
#else
    kernel_.erase(id);
#endif
}

void Input::poll(uint64_t nowNs, std::vector<InputEvent>& out) {
    if (nowNs >= kbRefreshNs_) kbRefreshNs_ = nowNs + 2000000000ull, refreshKeyboards();
    drainKernel();
    pollShake(nowNs, out);
    pollMidi(nowNs, out);
    // A2: an axis-bound Gyro's tilt debounce, sampled per frame because a held
    // tilt sends no SDL events. Star Power deploys only after the tilt stays
    // past kTiltThreshold in one direction for kTiltHoldFrames frames; a flick
    // or a wrong-way tilt never deploys. gd09's XboxGuitar default binds Gyro to
    // BOTH an axis (RIGHTY) and a button (BACK), so this loop also owns that
    // button part - it stays instant (one poll frame) while the axis is held.
    // A Gyro with no axis source keeps the instant event-pass path (poll skips).
    for (auto& [jid, p] : pads_) {
        if (nowNs < p.settleNs) continue;
        const Bindings& b = bindingsFor(p.guid, p.profile);
        bool gyroAxis = false, tiltActive = false, gyroBtn = false;
        for (const Source& s : b[size_t(C::Gyro)]) {
            if (s.kind == Kind::AxisPos || s.kind == Kind::AxisNeg || s.kind == Kind::AxisAny) {
                gyroAxis = true;
                if (s.index >= 0 && s.index < SDL_GAMEPAD_AXIS_COUNT)
                    tiltActive = tiltActive || tiltPast(s.kind, int(p.axes[size_t(s.index)]) - int(p.rest[size_t(s.index)]));
            } else if (s.kind == Kind::Button) {
                gyroBtn = gyroBtn || (s.index >= 0 && s.index < SDL_GAMEPAD_BUTTON_COUNT && p.buttons[size_t(s.index)]);
            }
        }
        if (!gyroAxis) {  // no axis tilt: the event pass owns the Gyro (instant)
            p.gyroFrames = 0;
            continue;
        }
        const bool nowSp = tiltDeploy(tiltActive, p.gyroFrames) || gyroBtn;
        if (nowSp == p.down[size_t(C::Gyro)]) continue;
        auto was = p.down;
        p.down[size_t(C::Gyro)] = nowSp;
        device_ = int64_t(jid);
        const bool joypad = p.profile == Profile::Joypad;
        const ControllerMode mode = requireStrum("pad:" + std::to_string(jid)) ? ControllerMode::Guitar : ControllerMode::Joypad;
        controlEdges(was, p.down, mode, p.slot, joypad, nowNs, out);
    }
    for (int p = 0; p < kPlayers; ++p) {
        PendingStrum& s = strum_[size_t(p)];
        if (!s.on || nowNs < s.dueNs) continue;
        s.on = false;
        emit(out, Action::Strum, true, s.ts, ControllerMode::Joypad, p);
        emit(out, Action::Strum, false, s.ts, ControllerMode::Joypad, p);
    }
    if (!lanes_[0].active && !lanes_[1].active) {  // left the game: no fret stays held
        for (auto& [id, fg] : fingers_) fg.fret = -1;
    }
}
