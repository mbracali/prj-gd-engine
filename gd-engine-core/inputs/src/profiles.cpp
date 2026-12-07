// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "gd/core/inputs/profiles.h"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keycode.h>

#include "gd/core/inputs/drums.h"

namespace gd::core::inputs {

namespace {

using K = Source::Kind;
using C = Control;

const char* const kKindKeys[kSourceKinds] = {"button", "axis_pos", "axis_neg", "axis_any", "key",
                                             "midi_note", "midi_cc", "drum_hit", "solo_fret"};

const ProfileInfo kInfos[kProfiles] = {
    {ProfileId::Keyboard, "keyboard", "Keyboard (Frets on Fire like)", "Connected keyboard", InstrumentType::Guitar5, true},
    {ProfileId::XInputGamepad, "xinput_gamepad", "XInput Gamepad", "Xbox 360 controller (wired)", InstrumentType::Gamepad, false},
    {ProfileId::XInput8BitDo, "xinput_8bitdo", "XInput 8BitDo", "8BitDo Ultimate (2.4 GHz, XInput)", InstrumentType::Gamepad, false},
    {ProfileId::XInputGuitar, "xinput_guitar", "XInput Guitar (Harmonix 1)", "Rock Band 1 Xbox 360 guitar", InstrumentType::Guitar5, true},
    {ProfileId::CrkdGuitar, "crkd_guitar", "CRKD Guitar", "CRKD guitar (late-2026 firmware)", InstrumentType::Guitar5, true},
    {ProfileId::XInputDrums, "xinput_drums", "XInput 4 Pad Drums", "Rock Band 1 Xbox 360 drums", InstrumentType::Drums, false},
    {ProfileId::XInputDrumsCymbals, "xinput_drums_cymbals", "XInput 4 Pad Drums + Cymbals", "Rock Band 2 Xbox 360 drums (pro cymbals)",
     InstrumentType::Drums, false},
    {ProfileId::Touch, "touch", "Touch Controls", "Touch screen", InstrumentType::Guitar5, false},
    {ProfileId::GenericMidi, "generic_midi", "Generic MIDI", "Any MIDI input", InstrumentType::Midi, true},
};

Source btn(SDL_GamepadButton b) { return {K::Button, int(b)}; }
Source axis(K k, SDL_GamepadAxis a) { return {k, int(a)}; }
Source key(SDL_Keycode k) { return {K::Key, int(k)}; }
Source hit(DrumHit h) { return {K::DrumHit, int(h)}; }
Source solo(int fret) { return {K::SoloFret, fret}; }

// Start, Select and the menu directions of any XInput pad: the d-pad moves,
// Back is Select, A / B confirm / cancel the vocals.
void padCommon(Bindings& b) {
    auto set = [&](C c, std::vector<Source> s) { b[size_t(c)] = std::move(s); };
    set(C::Start, {btn(SDL_GAMEPAD_BUTTON_START)});
    set(C::Select, {btn(SDL_GAMEPAD_BUTTON_BACK)});
    set(C::MenuUp, {btn(SDL_GAMEPAD_BUTTON_DPAD_UP)});
    set(C::MenuDown, {btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN)});
    set(C::GuitarStart, {btn(SDL_GAMEPAD_BUTTON_START)});
    set(C::GuitarSelect, {btn(SDL_GAMEPAD_BUTTON_BACK)});
    set(C::StrumUp, {btn(SDL_GAMEPAD_BUTTON_DPAD_UP)});
    set(C::StrumDown, {btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN)});
    set(C::VoxConfirm, {btn(SDL_GAMEPAD_BUTTON_SOUTH)});
    set(C::VoxCancel, {btn(SDL_GAMEPAD_BUTTON_EAST)});
    set(C::VoxStart, {btn(SDL_GAMEPAD_BUTTON_START)});
    set(C::VoxSelect, {btn(SDL_GAMEPAD_BUTTON_BACK)});
    set(C::VoxUp, {btn(SDL_GAMEPAD_BUTTON_DPAD_UP)});
    set(C::VoxDown, {btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN)});
}

}  // namespace

const char* sourceKindKey(Source::Kind k) { return size_t(k) < kSourceKinds ? kKindKeys[size_t(k)] : ""; }
bool sourceKindFromKey(const std::string& key, Source::Kind& out) {
    for (size_t i = 0; i < kSourceKinds; ++i)
        if (key == kKindKeys[i]) return out = Source::Kind(i), true;
    return false;
}

const ProfileInfo& profileInfo(ProfileId p) { return kInfos[size_t(p) < kProfiles ? size_t(p) : size_t(ProfileId::XInputGamepad)]; }
bool profileFromKey(const std::string& key, ProfileId& out) {
    for (const ProfileInfo& p : kInfos)
        if (key == p.key) return out = p.id, true;
    return false;
}

Bindings defaults(ProfileId p) {
    Bindings b;
    auto set = [&](C c, std::vector<Source> s) { b[size_t(c)] = std::move(s); };
    switch (p) {
    case ProfileId::Keyboard:
        // universal_mechanisms.md 1.1.4 "Keyboard"; the yellow cymbal is Q
        // (12-07 spec). Blue / green cymbal W / E follow it [I: the spec
        // table lists the yellow cymbal only]. Esc / Backspace, Enter and the
        // arrows also always work the menus as fixed helpers.
        set(C::Start, {key(SDLK_RETURN)});
        set(C::Select, {key(SDLK_TAB)});
        set(C::MenuUp, {key(SDLK_UP)});
        set(C::MenuDown, {key(SDLK_DOWN)});
        set(C::GuitarStart, {key(SDLK_RETURN)});
        set(C::GuitarSelect, {key(SDLK_TAB)});
        set(C::StrumUp, {key(SDLK_UP)});
        set(C::StrumDown, {key(SDLK_DOWN)});
        set(C::Green, {key(SDLK_1), key(SDLK_F1)});
        set(C::Red, {key(SDLK_2), key(SDLK_F2)});
        set(C::Yellow, {key(SDLK_3), key(SDLK_F3)});
        set(C::Blue, {key(SDLK_4), key(SDLK_F4)});
        set(C::Orange, {key(SDLK_5), key(SDLK_F5)});
        set(C::Whammy, {key(SDLK_LSHIFT), key(SDLK_RSHIFT)});
        set(C::Gyro, {key(SDLK_TAB)});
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
        break;
    case ProfileId::XInputGamepad:
    case ProfileId::XInput8BitDo:
        // Guitar Hero 1's joypad mode (the doc's XInput table): L2 L1 R1 R2
        // and Cross are the five frets, whammy on either stick. The drums
        // mirror the frets (green pad L2, red L1, yellow R1, blue R2, kick
        // Cross) [I: GH1 had no drums; same hand positions as the frets].
        padCommon(b);
        set(C::Green, {axis(K::AxisPos, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)});
        set(C::Red, {btn(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)});
        set(C::Yellow, {btn(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)});
        set(C::Blue, {axis(K::AxisPos, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)});
        set(C::Orange, {btn(SDL_GAMEPAD_BUTTON_SOUTH)});
        set(C::Whammy, {axis(K::AxisAny, SDL_GAMEPAD_AXIS_LEFTX), axis(K::AxisAny, SDL_GAMEPAD_AXIS_RIGHTX)});
        set(C::Gyro, {btn(SDL_GAMEPAD_BUTTON_BACK)});
        set(C::DrumRed, {btn(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)});
        set(C::DrumYellow, {btn(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)});
        set(C::DrumBlue, {axis(K::AxisPos, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)});
        set(C::DrumGreen, {axis(K::AxisPos, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)});
        set(C::Kick, {btn(SDL_GAMEPAD_BUTTON_SOUTH)});
        break;
    case ProfileId::XInputGuitar:
    case ProfileId::CrkdGuitar:
        // Rock Band 1's Xbox 360 guitar: A B Y X LB the frets, d-pad strum,
        // right stick X whammy, right stick Y tilt (and Back as the Star Power
        // button). The solo frets are the colour buttons with the solo flag.
        // [I] The CRKD keeps the XInput guitar layout in its XInput mode; its
        // pickup switch / effect selector is not mapped by default.
        padCommon(b);
        set(C::Green, {btn(SDL_GAMEPAD_BUTTON_SOUTH)});
        set(C::Red, {btn(SDL_GAMEPAD_BUTTON_EAST)});
        set(C::Yellow, {btn(SDL_GAMEPAD_BUTTON_NORTH)});
        set(C::Blue, {btn(SDL_GAMEPAD_BUTTON_WEST)});
        set(C::Orange, {btn(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)});
        set(C::Whammy, {axis(K::AxisAny, SDL_GAMEPAD_AXIS_RIGHTX)});
        set(C::Gyro, {axis(K::AxisAny, SDL_GAMEPAD_AXIS_RIGHTY), btn(SDL_GAMEPAD_BUTTON_BACK)});  // as gd04 [I]
        if (p == ProfileId::XInputGuitar)
            for (int f = 0; f < 5; ++f) b[size_t(C::SoloGreen) + size_t(f)] = {solo(f)};
        break;
    case ProfileId::XInputDrums:
    case ProfileId::XInputDrumsCymbals:
        padCommon(b);
        set(C::DrumRed, {hit(DrumHit::RedPad)});
        set(C::DrumYellow, {hit(DrumHit::YellowPad)});
        set(C::DrumBlue, {hit(DrumHit::BluePad)});
        set(C::DrumGreen, {hit(DrumHit::GreenPad)});
        set(C::Kick, {hit(DrumHit::Kick)});
        if (p == ProfileId::XInputDrumsCymbals) {
            set(C::CymbalYellow, {hit(DrumHit::YellowCymbal)});
            set(C::CymbalBlue, {hit(DrumHit::BlueCymbal)});
            set(C::CymbalGreen, {hit(DrumHit::GreenCymbal)});
        }
        // In the menus the pads are the guitar's frets (green confirms, red cancels).
        set(C::Green, {btn(SDL_GAMEPAD_BUTTON_SOUTH)});
        set(C::Red, {btn(SDL_GAMEPAD_BUTTON_EAST)});
        set(C::Yellow, {btn(SDL_GAMEPAD_BUTTON_NORTH)});
        set(C::Blue, {btn(SDL_GAMEPAD_BUTTON_WEST)});
        set(C::Orange, {btn(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)});
        break;
    case ProfileId::Touch:        // on-screen buttons, drawn by the game
    case ProfileId::GenericMidi:  // nothing pre-selected
    case ProfileId::Count:
        break;
    }
    return b;
}

}  // namespace gd::core::inputs
