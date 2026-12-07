// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "gd/core/inputs/controls.h"

namespace gd::core::inputs {

namespace {

struct ControlDef {
    const char* name;
    const char* key;
    Section section;
};
// The order of Control. The first 15 keys are the ones controllers.json has
// always used (gd01's kControlKeys): never rename them.
const ControlDef kDefs[kControls] = {
    {"Start", "start", Section::General},
    {"Select", "select", Section::General},
    {"Up", "menu_up", Section::General},
    {"Down", "menu_down", Section::General},
    {"Start", "guitar_start", Section::Guitar5},
    {"Select", "guitar_select", Section::Guitar5},
    {"Strum Up", "strum_up", Section::Guitar5},
    {"Strum Down", "strum_down", Section::Guitar5},
    {"Green Fret", "green", Section::Guitar5},
    {"Red Fret", "red", Section::Guitar5},
    {"Yellow Fret", "yellow", Section::Guitar5},
    {"Blue Fret", "blue", Section::Guitar5},
    {"Orange Fret", "orange", Section::Guitar5},
    {"Whammy", "whammy", Section::Guitar5},
    {"Gyro Special Trigger", "gyro", Section::Guitar5},
    {"Small Green Fret", "solo_green", Section::RockBandGuitar},
    {"Small Red Fret", "solo_red", Section::RockBandGuitar},
    {"Small Yellow Fret", "solo_yellow", Section::RockBandGuitar},
    {"Small Blue Fret", "solo_blue", Section::RockBandGuitar},
    {"Small Orange Fret", "solo_orange", Section::RockBandGuitar},
    {"Effect Selector Up", "effect_up", Section::RockBandGuitar},
    {"Effect Selector Down", "effect_down", Section::RockBandGuitar},
    {"Red Drumpad", "drum_red", Section::Drums},
    {"Yellow Drumpad", "drum_yellow", Section::Drums},
    {"Blue Drumpad", "drum_blue", Section::Drums},
    {"Green Drumpad", "drum_green", Section::Drums},
    {"Kick Drum", "kick", Section::Drums},
    {"Yellow Cymbal", "cymbal_yellow", Section::Drums},
    {"Blue Cymbal", "cymbal_blue", Section::Drums},
    {"Green Cymbal", "cymbal_green", Section::Drums},
    {"Confirm Button", "vox_confirm", Section::Vocals},
    {"Cancel Button", "vox_cancel", Section::Vocals},
    {"Start Button", "vox_start", Section::Vocals},
    {"Select Button", "vox_select", Section::Vocals},
    {"Up Button", "vox_up", Section::Vocals},
    {"Down Button", "vox_down", Section::Vocals},
};

bool sectionShown(Section s, InstrumentType t, const GameCaps& caps) {
    switch (s) {
    case Section::General: return t != InstrumentType::Vocals;  // vocals carry their own buttons
    case Section::Guitar5: return t == InstrumentType::Guitar5 || t == InstrumentType::Gamepad || t == InstrumentType::Midi;
    case Section::RockBandGuitar: return caps.rockBandGuitar && (t == InstrumentType::Guitar5 || t == InstrumentType::Midi);
    case Section::Drums: return caps.drums && (t == InstrumentType::Drums || t == InstrumentType::Midi);
    case Section::Vocals: return caps.vocals && t == InstrumentType::Vocals;
    }
    return false;
}

}  // namespace

const char* controlName(Control c) { return size_t(c) < kControls ? kDefs[size_t(c)].name : ""; }
const char* controlKey(Control c) { return size_t(c) < kControls ? kDefs[size_t(c)].key : ""; }
Section sectionOf(Control c) { return size_t(c) < kControls ? kDefs[size_t(c)].section : Section::General; }

bool controlFromKey(const std::string& key, Control& out) {
    for (size_t i = 0; i < kControls; ++i)
        if (key == kDefs[i].key) return out = Control(i), true;
    return false;
}

const char* sectionTitle(Section s) {
    switch (s) {
    case Section::General: return "GENERAL CONTROL BINDINGS";
    case Section::Guitar5: return "5 FRET GUITAR BINDINGS";
    case Section::RockBandGuitar: return "ROCK BAND GUITAR BINDINGS";
    case Section::Drums: return "DRUMS";
    case Section::Vocals: return "VOCALS";
    }
    return "";
}

const char* instrumentTypeName(InstrumentType t) {
    switch (t) {
    case InstrumentType::Guitar5: return "5 Fret Guitar";
    case InstrumentType::Drums: return "Drums";
    case InstrumentType::Vocals: return "Vocals";
    case InstrumentType::Gamepad: return "Gamepad";
    case InstrumentType::Midi: return "Generic MIDI";
    }
    return "";
}

const char* instrumentTypeKey(InstrumentType t) {
    switch (t) {
    case InstrumentType::Guitar5: return "guitar";
    case InstrumentType::Drums: return "drums";
    case InstrumentType::Vocals: return "vocals";
    case InstrumentType::Gamepad: return "gamepad";
    case InstrumentType::Midi: return "midi";
    }
    return "";
}

bool instrumentTypeFromKey(const std::string& key, InstrumentType& out) {
    for (InstrumentType t : {InstrumentType::Guitar5, InstrumentType::Drums, InstrumentType::Vocals, InstrumentType::Gamepad,
                             InstrumentType::Midi})
        if (key == instrumentTypeKey(t)) return out = t, true;
    return false;
}

std::vector<InstrumentType> instrumentsOffered(const GameCaps& caps) {
    std::vector<InstrumentType> v{InstrumentType::Guitar5};
    if (caps.drums) v.push_back(InstrumentType::Drums);
    if (caps.vocals) v.push_back(InstrumentType::Vocals);
    v.push_back(InstrumentType::Gamepad);
    v.push_back(InstrumentType::Midi);
    return v;
}

std::vector<Row> mappingRows(InstrumentType t, const GameCaps& caps) {
    std::vector<Row> v;
    for (Section s : {Section::General, Section::Guitar5, Section::RockBandGuitar, Section::Drums, Section::Vocals}) {
        if (!sectionShown(s, t, caps)) continue;
        v.push_back({Row::Kind::Heading, s, Control::Start});
        if (s == Section::Vocals) v.push_back({Row::Kind::MicSelect, s, Control::Start});
        for (size_t c = 0; c < kControls; ++c)
            if (kDefs[c].section == s) v.push_back({Row::Kind::Binding, s, Control(c)});
    }
    return v;
}

std::vector<bool> activeControls(InstrumentType t, const GameCaps& caps) {
    std::vector<bool> on(kControls, false);
    for (const Row& r : mappingRows(t, caps))
        if (r.kind == Row::Kind::Binding) on[size_t(r.control)] = true;
    return on;
}

}  // namespace gd::core::inputs
