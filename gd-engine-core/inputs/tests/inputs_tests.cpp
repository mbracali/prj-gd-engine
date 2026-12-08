// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keycode.h>

#include "gd/core/inputs/controls.h"
#include "gd/core/inputs/devices.h"
#include "gd/core/inputs/drums.h"
#include "gd/core/inputs/profiles.h"
#include "selftest.h"

namespace in = gd::core::inputs;
using C = in::Control;

namespace {
bool bound(const in::Bindings& b, C c, in::Source s) {
    for (const in::Source& x : b[size_t(c)])
        if (x == s) return true;
    return false;
}
int bindingRows(const std::vector<in::Row>& rows, in::Section s) {
    int n = 0;
    for (const in::Row& r : rows) n += r.kind == in::Row::Kind::Binding && r.section == s;
    return n;
}
}  // namespace

// The pre-wave-12 file keys must never change (old controllers.json files).
GDCORE_TEST(inputs_legacy_keys) {
    const char* legacy[] = {"start", "select", "menu_up", "menu_down", "guitar_start", "guitar_select", "strum_up",
                            "strum_down", "green", "red", "yellow", "blue", "orange", "whammy", "gyro"};
    for (size_t i = 0; i < in::kLegacyControls; ++i) GDCORE_CHECK(std::string(in::controlKey(C(i))) == legacy[i]);
    for (size_t i = 0; i < in::kControls; ++i) {
        C back{};
        GDCORE_CHECK(in::controlFromKey(in::controlKey(C(i)), back) && back == C(i));
    }
    in::Source::Kind k{};
    GDCORE_CHECK(in::sourceKindFromKey("axis_any", k) && k == in::Source::Kind::AxisAny);
    GDCORE_CHECK(in::sourceKindFromKey("drum_hit", k) && k == in::Source::Kind::DrumHit);
}

// The INPUTS MAPPING rows per instrument (universal-menus.md 1.2.1.2).
GDCORE_TEST(inputs_rows_per_instrument) {
    const in::GameCaps gh{2, false, false, false, false};
    const in::GameCaps rb{4, true, true, true, false};
    auto guitarGh = in::mappingRows(in::InstrumentType::Guitar5, gh);
    GDCORE_CHECK(bindingRows(guitarGh, in::Section::General) == 4);
    GDCORE_CHECK(bindingRows(guitarGh, in::Section::Guitar5) == 11);
    GDCORE_CHECK(bindingRows(guitarGh, in::Section::RockBandGuitar) == 0);  // owner 12-07: Rock Band games only
    auto guitarRb = in::mappingRows(in::InstrumentType::Guitar5, rb);
    GDCORE_CHECK(bindingRows(guitarRb, in::Section::RockBandGuitar) == 7);
    GDCORE_CHECK(bindingRows(guitarRb, in::Section::Drums) == 0);
    auto drums = in::mappingRows(in::InstrumentType::Drums, rb);
    GDCORE_CHECK(bindingRows(drums, in::Section::Drums) == 8 && bindingRows(drums, in::Section::Guitar5) == 0);
    auto midi = in::mappingRows(in::InstrumentType::Midi, rb);
    GDCORE_CHECK(bindingRows(midi, in::Section::Guitar5) == 11 && bindingRows(midi, in::Section::Drums) == 8);
    auto vox = in::mappingRows(in::InstrumentType::Vocals, rb);
    GDCORE_CHECK(bindingRows(vox, in::Section::Vocals) == 6 && bindingRows(vox, in::Section::General) == 0);
    GDCORE_CHECK(vox.size() >= 2 && vox[1].kind == in::Row::Kind::MicSelect);
    GDCORE_CHECK(in::instrumentsOffered(gh).size() == 3);  // guitar, gamepad, MIDI
    GDCORE_CHECK(in::instrumentsOffered(rb).size() == 5);
    auto on = in::activeControls(in::InstrumentType::Drums, rb);
    GDCORE_CHECK(on[size_t(C::Kick)] && !on[size_t(C::Green)] && on[size_t(C::Start)]);
}

// The 12-07 spec's keyboard table: frets 1-5, pads 1-4, kick Space, yellow cymbal Q.
GDCORE_TEST(inputs_keyboard_defaults) {
    const in::Bindings b = in::defaults(in::ProfileId::Keyboard);
    const in::Source::Kind K = in::Source::Kind::Key;
    GDCORE_CHECK(bound(b, C::Green, {K, int(SDLK_1)}) && bound(b, C::Orange, {K, int(SDLK_5)}));
    GDCORE_CHECK(bound(b, C::DrumRed, {K, int(SDLK_1)}) && bound(b, C::DrumGreen, {K, int(SDLK_4)}));
    GDCORE_CHECK(bound(b, C::Kick, {K, int(SDLK_SPACE)}) && bound(b, C::CymbalYellow, {K, int(SDLK_Q)}));
    for (size_t c = 0; c < in::kControls; ++c) GDCORE_CHECK(b[c].size() <= in::kSlots);
    for (size_t p = 0; p < in::kProfiles; ++p) {
        const in::Bindings d = in::defaults(in::ProfileId(p));
        for (size_t c = 0; c < in::kControls; ++c) GDCORE_CHECK(d[c].size() <= in::kSlots);
    }
    GDCORE_CHECK(in::defaults(in::ProfileId::GenericMidi)[size_t(C::Green)].empty());
}

// The owner's connected pads (measured 2026-12-07, docs/gamepad-profiles.md).
GDCORE_TEST(inputs_detect_owner_pads) {
    in::DeviceIdentity crkd{0x045e, 0x028e, 0x0572, "Xbox 360 Controller", "CRKD Guitar", 1};
    in::DeviceIdentity x360{0x045e, 0x028e, 0x0114, "Xbox 360 Controller", "Controller", 1};
    in::DeviceIdentity rb1{0x1bad, 0x0002, 0x0103, "Harmonix Rock Band Guitar", "Harmonix Guitar for Xbox 360", 1};
    in::DeviceIdentity bitdo{0x2dc8, 0x310b, 0x0114, "8BitDo Ultimate 2 Wireless Controller", "8BitDo Ultimate 2 Wireless Controller for PC", 1};
    in::DeviceIdentity drums{0x1bad, 0x0003, 0x0100, "Xbox 360 Controller", "Harmonix Drum Kit for Xbox 360", 1};
    GDCORE_CHECK(in::detectProfile(crkd) == in::ProfileId::CrkdGuitar);
    GDCORE_CHECK(in::detectProfile(x360) == in::ProfileId::XInputGamepad);
    GDCORE_CHECK(in::detectProfile(rb1) == in::ProfileId::XInputGuitar);
    GDCORE_CHECK(in::detectProfile(bitdo) == in::ProfileId::XInput8BitDo);
    GDCORE_CHECK(in::detectProfile(drums) == in::ProfileId::XInputDrums);
    GDCORE_CHECK(in::displayName(crkd) == "CRKD Guitar" && in::displayName(x360) == "Xbox 360 Controller");
    // The keyboards SDL listed on the owner's machine (Wayland / XWayland): none is a player's own.
    for (const char* v : {"Virtual core keyboard (seat0)", "Virtual core keyboard", "Virtual core XTEST keyboard", "xwayland-keyboard:11"})
        GDCORE_CHECK(!in::isPhysicalKeyboard(v));
    GDCORE_CHECK(in::isPhysicalKeyboard("Logitech K380s") && in::isPhysicalKeyboard("AT Translated Set 2 keyboard"));
}

GDCORE_TEST(inputs_drum_decoding) {
    using H = in::DrumHit;
    in::DrumButtons b;
    b.y = true;  // Rock Band 1 kit: a pad
    GDCORE_CHECK(in::hitHeld(in::decodeDrums(b, false), H::YellowPad));
    b.rightShoulder = b.dpadUp = true;  // pro: yellow cymbal
    auto bits = in::decodeDrums(b, true);
    GDCORE_CHECK(in::hitHeld(bits, H::YellowCymbal) && !in::hitHeld(bits, H::YellowPad));
    b = {};
    b.y = b.rightStick = true;  // pro: yellow pad
    GDCORE_CHECK(in::hitHeld(in::decodeDrums(b, true), H::YellowPad));
    b = {};
    b.a = b.rightShoulder = true;  // green cymbal
    GDCORE_CHECK(in::hitHeld(in::decodeDrums(b, true), H::GreenCymbal));
    b = {};
    b.y = b.x = b.rightShoulder = b.rightStick = b.dpadDown = true;  // yellow pad + blue cymbal
    bits = in::decodeDrums(b, true);
    GDCORE_CHECK(in::hitHeld(bits, H::YellowPad) && in::hitHeld(bits, H::BlueCymbal));
    b = {};
    b.leftShoulder = true;
    GDCORE_CHECK(in::hitHeld(in::decodeDrums(b, true), H::Kick));
    in::GuitarButtons g;
    g.b = g.leftStick = true;
    uint32_t big = 0;
    GDCORE_CHECK(in::decodeSoloFrets(g, &big) == 2u && big == 0u);
}
