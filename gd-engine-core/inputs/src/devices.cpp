// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "gd/core/inputs/devices.h"

#include <cctype>
#include <fstream>
#include <vector>

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_properties.h>
#include <SDL3/SDL_stdinc.h>

namespace gd::core::inputs {

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

}  // namespace

std::string usbProductString(SDL_JoystickID id) {
#if defined(__linux__) && !defined(__ANDROID__)
    const char* p = SDL_GetJoystickPathForID(id);
    const std::string path = p ? p : "";
    if (path.rfind("/dev/input/", 0) != 0) return "";
    // /sys/class/input/eventN/device is the input device; the USB device (the
    // folder with idVendor and product) is a few levels up.
    std::string dir = "/sys/class/input/" + path.substr(11) + "/device";
    for (int up = 0; up < 8; ++up, dir += "/..") {
        if (!std::ifstream(dir + "/idVendor")) continue;
        std::ifstream f(dir + "/product");
        std::string s;
        std::getline(f, s);
        return s;
    }
#else
    (void)id;
#endif
    return "";
}

DeviceIdentity identify(SDL_JoystickID id) {
    DeviceIdentity d;
    d.vendor = SDL_GetJoystickVendorForID(id);
    d.product = SDL_GetJoystickProductForID(id);
    d.version = SDL_GetJoystickProductVersionForID(id);
    const char* n = SDL_GetJoystickNameForID(id);
    d.sdlName = n ? n : "";
    d.usbProduct = usbProductString(id);
    d.joystickType = int(SDL_GetJoystickTypeForID(id));
    return d;
}

ProfileId detectProfile(const DeviceIdentity& d) {
    const std::string name = lower(d.sdlName), usb = lower(d.usbProduct);
    const bool drum = d.joystickType == SDL_JOYSTICK_TYPE_DRUM_KIT || has(name, "drum") || has(usb, "drum");
    if (drum) return ProfileId::XInputDrums;  // the player picks "+ Cymbals" for a pro kit
    const bool guitar = d.joystickType == SDL_JOYSTICK_TYPE_GUITAR || has(name, "guitar") || has(usb, "guitar") ||
                        d.vendor == 0x1bad || d.vendor == 0x1430;  // Harmonix / RedOctane
    if (guitar) return has(usb, "crkd") || has(name, "crkd") ? ProfileId::CrkdGuitar : ProfileId::XInputGuitar;
    if (d.vendor == 0x2dc8) return ProfileId::XInput8BitDo;
    return ProfileId::XInputGamepad;
}

bool swapsYellowBlue(uint16_t vendor, uint16_t product) { return vendor == 0x12ba && product == 0x0100; }

std::string swapMappingXY(const std::string& mapping) {
    // guid, name, then "target:source" fields; the name may hold no comma.
    std::vector<std::string> f;
    for (size_t a = 0;;) {
        const size_t b = mapping.find(',', a);
        f.push_back(mapping.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    for (size_t i = 2; i < f.size(); ++i) {
        if (f[i].rfind("x:", 0) == 0) f[i][0] = 'y';
        else if (f[i].rfind("y:", 0) == 0) f[i][0] = 'x';
    }
    std::string out;
    for (size_t i = 0; i < f.size(); ++i) out += (i ? "," : "") + f[i];
    return out;
}

bool normalizeGuitarLayout(SDL_JoystickID id) {
    if (!swapsYellowBlue(SDL_GetJoystickVendorForID(id), SDL_GetJoystickProductForID(id)) || !SDL_IsGamepad(id)) return false;
    char guid[64];
    SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), guid, sizeof guid);
    // Once a process (the mapping stays with SDL until SDL_Quit, as this mark
    // in its global properties): a reconnect must not swap it back.
    const std::string mark = std::string("gd.inputs.yellow_blue_swapped.") + guid;
    const SDL_PropertiesID props = SDL_GetGlobalProperties();
    if (SDL_GetBooleanProperty(props, mark.c_str(), false)) return true;
    char* m = SDL_GetGamepadMappingForID(id);
    if (!m) return false;
    const std::string swapped = swapMappingXY(m);
    SDL_free(m);
    if (SDL_AddGamepadMapping(swapped.c_str()) < 0) {
        SDL_Log("guitar layout: %s", SDL_GetError());
        return false;
    }
    SDL_SetBooleanProperty(props, mark.c_str(), true);
    SDL_Log("PS3 Guitar Hero guitar: yellow / blue fret buttons swapped to the Xbox guitar layout (%s)", guid);
    return true;
}

std::string displayName(const DeviceIdentity& d) {
    const std::string usb = lower(d.usbProduct);
    if (!d.usbProduct.empty() && (has(usb, "guitar") || has(usb, "drum"))) return d.usbProduct;
    return d.sdlName.empty() ? "Gamepad" : d.sdlName;
}

bool isPhysicalKeyboard(const std::string& sdlName) {
    const std::string n = lower(sdlName);
    if (n.empty()) return false;
    for (const char* v : {"virtual core", "xtest", "xwayland", "(seat", "virtual keyboard"})
        if (has(n, v)) return false;
    return true;
}

void hidePhysicalControllersForTests() {
    if (SDL_getenv("GD_TEST_REAL_PADS")) return;
    // SDL_ShouldIgnoreGamepad (every real backend, through
    // SDL_ShouldIgnoreJoystick): with an include list, a device not on it is
    // ignored. 0x0000/0x0000 is no real device.
    SDL_SetHintWithPriority(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0x0000/0x0000", SDL_HINT_OVERRIDE);
    SDL_Log("test mode: physical controllers hidden (GD_TEST_REAL_PADS=1 keeps them)");
}

void hidePhysicalControllersIfTestRun(int argc, char** argv, const char* keysEnv) {
    bool test = keysEnv && SDL_getenv(keysEnv);
    for (int i = 1; i < argc && !test; ++i) {
        const std::string a = argv[i] ? argv[i] : "";
        test = a.size() > 6 && a.rfind("--", 0) == 0 && a.compare(a.size() - 4, 4, "test") == 0;
    }
    if (test) hidePhysicalControllersForTests();
}

}  // namespace gd::core::inputs
