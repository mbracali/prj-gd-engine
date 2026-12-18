// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The Jam!'s controllers: the keyboard and every SDL gamepad (guitars and drum
// kits included), the four player slots, and each device's bindings, on
// gdcore_inputs (the universal Control list, default profiles, detection and
// Rock Band drum decoding: gd-engine-core/inputs). gd-game-10's Input is the
// model (docs/spec-gamepad-menu.md, universal_mechanisms.md 1.1.4 / 1.2.1).
//
// Menus: every keyboard key / pad button event goes through handle(), which
// turns it into the menu Actions the App sends. A device's sources are merged
// before anything is emitted (no double inputs): the fixed helpers (arrows,
// Enter, Esc, the d-pad, A / B ...) always work and win over a binding of the
// same source; a guitar or drum kit's bound frets and strum add the rest
// (green Confirm, red Back, yellow Gamepads, blue, orange, strum Up / Down).
// A gamepad's bound frets drive the menus too (owner 12-17), except on a helper button.
//
// Binding: beginEdit() copies a device's bindings; beginCapture() takes the
// next key / button / axis / drum hit of that device into a slot (Esc
// cancels, mouse buttons never bind); commitEdit() saves controllers.json
// (SDL pref dir, gd-engine/gd00/), discardEdit() drops the copy.
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "app/input.h"
#include "gd/core/inputs/controls.h"
#include "gd/core/inputs/profiles.h"

namespace gd00 {

namespace gi = gd::core::inputs;

class Pads {
public:
    static constexpr int kPlayers = 4;
    static constexpr size_t kSlots = gi::kSlots;
    static constexpr const char* kKeyboard = "keyboard";

    struct Edge {
        Action action;
        bool down;
    };

    // Opens the connected pads and reads controllers.json from saveDir.
    void start(const std::string& saveDir);
    void stop();

    // Every SDL event: menu action edges go to `out`. True when the event was
    // the Pads' own (a key, a pad button / axis, a pad added or removed).
    bool handle(const SDL_Event& e, std::vector<Edge>& out);
    // Each frame: the test view's hold-to-leave.
    void update(float dt, std::vector<Edge>& out);

    // The game's capabilities (the Instrument choices and mapping sections).
    static gi::GameCaps caps();
    static std::vector<gi::InstrumentType> instrumentsOffered();

    // Devices: the keyboard first, then the connected pads.
    std::vector<std::string> devices() const;
    std::string name(const std::string& id) const;
    bool connected(const std::string& id) const;
    gi::ProfileId profile(const std::string& id) const;

    // Players.
    bool playerOn(int p) const { return p == 0 || (p > 0 && p < kPlayers && on_[size_t(p)]); }
    void setPlayerOn(int p, bool on);
    const std::string& playerDevice(int p) const { return player_[size_t(p & 3)]; }
    // Binds a device to a player ("" unbinds); a device has one player at most.
    void setPlayerDevice(int p, const std::string& id);
    int playerOf(const std::string& id) const;
    void beginDetect(int p) { detect_ = p; }
    void cancelDetect() { detect_ = -1; }
    int detecting() const { return detect_; }

    gi::InstrumentType instrument(const std::string& id) const;
    void setInstrument(const std::string& id, gi::InstrumentType t);

    // Bindings (the edit copy while editing that device).
    const gi::Bindings& bindings(const std::string& id) const;
    bool requireStrum(const std::string& id) const;
    void setRequireStrum(const std::string& id, bool on);
    std::string sourceName(const std::string& id, const gi::Source& s) const;

    void beginEdit(const std::string& id);
    void commitEdit();
    void discardEdit();
    bool editing() const { return !editId_.empty(); }
    const std::string& editId() const { return editId_; }
    bool editDirty() const;
    void beginCapture(gi::Control c, size_t slot);
    void cancelCapture() { capturing_ = false; }
    bool capturing() const { return capturing_; }
    bool capturingSlot(gi::Control c, size_t slot) const { return capturing_ && captureControl_ == c && captureSlot_ == slot; }
    void clearBinding(gi::Control c, size_t slot);
    void resetBindings();
    // Set when a capture ends: the control and whether it took a source.
    bool takeCaptured(gi::Control& c, bool& bound);

    // Live state (the test view and the pictures' lit controls).
    bool controlDown(const std::string& id, gi::Control c) const;
    float controlValue(const std::string& id, gi::Control c) const;  // 0..1 (whammy)
    std::vector<std::string> rawPressed(const std::string& id) const;
    std::vector<std::pair<std::string, float>> rawAxes(const std::string& id) const;
    bool rawButton(const std::string& id, int button) const;
    float rawAxis(const std::string& id, int axis) const;  // -1..1
    // The device that produced the last key / button press.
    const std::string& lastDevice() const { return lastDevice_; }

    // The test view: keys and pads do not drive the menus (Esc and the mouse
    // still do); holding Start or Select for a second sends Back.
    void setMenuInput(bool on);
    float exitHold() const { return exitHold_; }

    bool save() const;
    const std::string& path() const { return path_; }

    // Self-tests: a device added without SDL (a fake pad of this profile).
    std::string addFakeDevice(const std::string& id, gi::ProfileId p);
    void reset();

private:
    struct Dev {
        std::string id, name;
        SDL_Gamepad* pad = nullptr;
        SDL_JoystickID jid = 0;
        gi::ProfileId profile = gi::ProfileId::XInputGamepad;
        bool keyboard = false;
        std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
        std::array<int16_t, SDL_GAMEPAD_AXIS_COUNT> axes{};
        std::set<SDL_Keycode> keys;
        uint32_t menu = 0;  // the menu Actions held (bit per Action)
        // Sources held when a capture or detect ended: no menu action until released.
        std::vector<gi::Source> muted;
    };
    struct Conf {
        bool hasProfile = false, hasType = false, hasStrum = false, hasBindings = false;
        gi::ProfileId profile = gi::ProfileId::XInputGamepad;
        gi::InstrumentType type = gi::InstrumentType::Guitar5;
        bool requireStrum = true;
        gi::Bindings bindings;
        std::string name;
    };

    Dev* dev(const std::string& id);
    const Dev* dev(const std::string& id) const;
    Dev* devByJoystick(SDL_JoystickID jid);
    void open(SDL_JoystickID jid);
    void load();
    void autoAssign(const std::string& id);
    bool sourceHeld(const Dev& d, const gi::Source& s) const;
    bool sourceHeldAt(const Dev& d, const gi::Source& s, float threshold) const;
    uint32_t menuMask(const Dev& d) const;
    void refresh(Dev& d, std::vector<Edge>& out);
    void muteHeld(Dev& d);
    void releaseMuted(Dev& d);
    void endInputGrab(std::vector<Edge>& out);
    bool tryCapture(Dev& d, const gi::Source& s);
    uint32_t drumBits(const Dev& d) const;
    uint32_t soloBits(const Dev& d) const;
    bool isDrums(const Dev& d) const;

    std::vector<Dev> devs_;
    std::map<std::string, Conf> conf_;
    std::array<std::string, kPlayers> player_{kKeyboard, "", "", ""};
    std::array<bool, kPlayers> on_{true, true, false, false};
    std::string path_;
    int detect_ = -1;
    bool assignSaved_ = false;  // players were chosen (controllers.json or the menu)
    bool menuInput_ = true;
    float exitHold_ = 0;
    bool exitSent_ = false;
    std::string lastDevice_;

    std::string editId_;
    gi::Bindings edit_;
    bool editStrum_ = true;
    bool capturing_ = false;
    gi::Control captureControl_ = gi::Control::Green;
    size_t captureSlot_ = 0;
    std::array<int16_t, SDL_GAMEPAD_AXIS_COUNT> captureRest_{};
    uint32_t captureDrums_ = 0;
    float captureDrumWait_ = -1;  // a drum kit's hit settling
    int captureButton_ = 0;
    bool captured_ = false, capturedBound_ = false;
    gi::Control capturedControl_ = gi::Control::Green;
};

Pads& pads();

}  // namespace gd00
