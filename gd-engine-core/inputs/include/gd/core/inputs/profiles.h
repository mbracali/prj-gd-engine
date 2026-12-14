// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
//
// The default profiles of the Gamepad menu (owner spec 2026-12-07 §1.1,
// docs/gamepad-profiles.md): a named, pre-configured mapping for each kind of
// peripheral, and the binding sources they are written in.
#pragma once

#include <array>
#include <string>
#include <vector>

#include "gd/core/inputs/controls.h"

namespace gd::core::inputs {

// A binding source. The same kinds (and file keys) every game used before
// wave 12, plus two decoded kinds for Rock Band XInput instruments whose
// inputs are button combinations (drums.h): DrumHit (a pad / cymbal / kick of
// a drum kit) and SoloFret (a small solo fret of a Rock Band guitar: the
// colour button with the solo flag).
struct Source {
    enum class Kind { Button, AxisPos, AxisNeg, AxisAny, Key, MidiNote, MidiCc, DrumHit, SoloFret } kind = Kind::Button;
    int index = 0;  // SDL_GamepadButton, SDL_GamepadAxis, SDL_Keycode, MIDI note / CC, DrumHit, or fret 0-4
    bool operator==(const Source& o) const { return kind == o.kind && index == o.index; }
};
constexpr size_t kSourceKinds = 9;
const char* sourceKindKey(Source::Kind k);  // "button", "axis_pos", ... "drum_hit"
bool sourceKindFromKey(const std::string& key, Source::Kind& out);

using Bindings = std::array<std::vector<Source>, kControls>;

enum class ProfileId {
    Keyboard,           // Keyboard (Frets on Fire like)
    XInputGamepad,      // Xbox 360 wired pad
    XInput8BitDo,       // 8BitDo Ultimate (2.4 GHz, XInput mode)
    XInputGuitar,       // Rock Band 1 Xbox 360 guitar (Harmonix)
    CrkdGuitar,         // CRKD guitar (XInput, late-2026 firmware)
    XInputDrums,        // Rock Band 1 Xbox 360 drums (4 pads)
    XInputDrumsCymbals, // Rock Band 2 Xbox 360 drums + cymbals (pro)
    Touch,              // on-screen controls
    GenericMidi,        // nothing pre-selected
    Count
};
constexpr size_t kProfiles = size_t(ProfileId::Count);

struct ProfileInfo {
    ProfileId id;
    const char* key;         // saved in controllers.json ("crkd_guitar")
    const char* name;        // shown in the menu ("CRKD Guitar")
    const char* peripheral;  // what it is based on
    InstrumentType type;     // the instrument type it sets by default
    bool requireStrum;       // the Require Strum default
};
const ProfileInfo& profileInfo(ProfileId p);
bool profileFromKey(const std::string& key, ProfileId& out);

// The default bindings of a profile (universal_mechanisms.md 1.1.4 + the
// 12-07 spec table). Gamepads keep Guitar Hero 1's joypad layout; guitars and
// drums keep Rock Band 1's. Touch has no bindings (on-screen buttons are drawn
// by the game); Generic MIDI starts empty.
Bindings defaults(ProfileId p);

}  // namespace gd::core::inputs
