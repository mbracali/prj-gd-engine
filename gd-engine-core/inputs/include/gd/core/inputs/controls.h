// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
//
// The universal controls of the Gamepad menu (docs/guidelines/universal-menus.md
// 1.2.1.2, docs/spec-gamepad-menu.md): every bindable control, the section it
// belongs to, and which INPUTS MAPPING rows a player sees for an instrument
// type in a given game. No SDL, no game types: games map controls to their own
// actions.
//
// The first 15 controls are the set every game shipped before wave 12, in the
// same order and with the same file keys, so existing controllers.json files
// load unchanged; the Rock Band guitar, drum and vocal controls follow.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace gd::core::inputs {

enum class Control {
    // SECTION: General control bindings
    Start, Select, MenuUp, MenuDown,
    // SECTION: 5 fret guitar bindings
    GuitarStart, GuitarSelect, StrumUp, StrumDown, Green, Red, Yellow, Blue, Orange, Whammy, Gyro,
    // SECTION: Rock Band guitar bindings (Rock Band games only)
    SoloGreen, SoloRed, SoloYellow, SoloBlue, SoloOrange, EffectUp, EffectDown,
    // SECTION: Drums
    DrumRed, DrumYellow, DrumBlue, DrumGreen, Kick, CymbalYellow, CymbalBlue, CymbalGreen,
    // SECTION: Vocals (the microphone itself is chosen by the Mic selection row)
    VoxConfirm, VoxCancel, VoxStart, VoxSelect, VoxUp, VoxDown,
    Count
};
constexpr size_t kControls = size_t(Control::Count);
constexpr size_t kLegacyControls = 15;  // Start .. Gyro: the pre-wave-12 set
constexpr size_t kSlots = 2;            // inputs per control ("Key 1", "Key 2")

enum class Section { General, Guitar5, RockBandGuitar, Drums, Vocals };

// The instrument types a device can be set to (universal_mechanisms.md 1.1.4).
enum class InstrumentType { Guitar5, Drums, Vocals, Gamepad, Midi };

const char* controlName(Control c);  // as shown in INPUTS MAPPING ("Green Fret")
const char* controlKey(Control c);   // as saved in controllers.json ("green")
bool controlFromKey(const std::string& key, Control& out);
Section sectionOf(Control c);
const char* sectionTitle(Section s);  // "5 FRET GUITAR BINDINGS"
const char* instrumentTypeName(InstrumentType t);
const char* instrumentTypeKey(InstrumentType t);
bool instrumentTypeFromKey(const std::string& key, InstrumentType& out);

// What a game has (drives which players, instruments and rows are offered).
struct GameCaps {
    int players = 2;             // the menu always lists 4; players past this are "not in this game"
    bool drums = false;          // the game has a drum part
    bool vocals = false;         // the game has a vocal part
    bool rockBandGuitar = false; // Rock Band games: solo frets + effect selector
    bool synth = false;          // Rock Band 3 only (not offered before gd18)
};

// The instrument types the Instrument dropdown offers in this game, in order.
std::vector<InstrumentType> instrumentsOffered(const GameCaps& caps);

// One row of INPUTS MAPPING: a section heading, a bindable control, or the
// vocals' microphone selector.
struct Row {
    enum class Kind { Heading, Binding, MicSelect } kind = Kind::Binding;
    Section section = Section::General;
    Control control = Control::Start;  // Binding rows
};

// The rows, in the spec's order, for a device of type `t` in a game with
// `caps`: General always; 5-fret for a guitar, a gamepad (it plays the guitar
// part) or MIDI; Rock Band guitar for a guitar or MIDI in a Rock Band game;
// Drums for drums or MIDI where the game has drums; Vocals (mic selection +
// buttons) for a vocals device.
std::vector<Row> mappingRows(InstrumentType t, const GameCaps& caps);

// The controls a device of type `t` can actually fire in this game (the
// Binding rows above). Controls outside it are ignored for that device, so a
// keyboard set to Drums never also strums with its "1" key.
std::vector<bool> activeControls(InstrumentType t, const GameCaps& caps);

}  // namespace gd::core::inputs
