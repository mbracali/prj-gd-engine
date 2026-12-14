// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "input/input.h"
#include "ui/port_draw.h"
#include "ui/port_settings.h"

class Canvas;
class FrontEnd;
struct SongInfo;

// The port's own screens (not in the original game; guidelines/
// universal_launcher.md "GAMEPADS screen, Enhanced menu and mouse"): the
// GAMEPADS screen (ui/port_gamepads.cpp) and Enhanced Options
// (ui/port_enhanced.cpp). GH3's menus are QScript screen elements; these are
// native pages the app draws instead of them while one is open (GH3's
// scripts are paused meanwhile). Reached from GH3's own screens through
// items the port adds to their help bars (drawItems):
//   main_menu_fs: the yellow fret / Y button, or a click on "GAMEPADS";
//   options_select_option_fs: the blue fret / X button, or a click on
//   "ENHANCED" (agents/DECISIONS.md D-entry "Enhanced Options' entry").
// Back closes a screen, back to the one it came from.

// What a screen reaches: the input layer, GH3's fonts (UiSystem), its sound
// events (FrontEnd), the Enhanced settings and the screens' stack.
class PortScreens;
struct PortContext {
    Input& input;
    FrontEnd& fe;
    EnhancedStore& store;
    PortScreens& screens;
    // A change of an Enhanced setting, applied by the app at once.
    std::function<void(const std::string& key)> changed;
    // Export / Load User Files: the app's dialog (`action` export,
    // load_settings, load_progress); its outcome lands in `status`.
    std::function<void(const std::string& action)> action;
    std::string status;
    // Enhanced > Graphics / Audio Backend: the backend running now for the
    // key (after any fallback), and Restart Now (the app ends and starts again).
    std::function<std::string(const std::string& key)> backendNow;
    std::function<void()> restart;
    // Additive songs (wave 2): the foreign songs to list in the Custom Songs
    // overlay, and starting the chosen one (App sets up the SongRequest and
    // plays it through the normal song path).
    std::function<std::vector<const SongInfo*>()> foreignSongs;
    std::function<void(uint32_t checksum)> startForeign;
    // Preview the hovered foreign song (loads its audio and loops a slice on a
    // menu buss), and stop any preview (the overlay closing, or the focus
    // landing on a folder header). App owns the mixer.
    std::function<void(uint32_t checksum)> previewForeign;
    std::function<void()> stopPreview;
    // gd01's sound names: toggle (a move), select, back, error.
    void sound(const char* what) const;
};

// A screen's buttons: the menu's own (gd01's kPad_* roles).
enum class PortButton { Up, Down, Left, Right, Select, Back };

class PortScreen {
public:
    virtual ~PortScreen() = default;
    virtual void enter() {}
    virtual void exit() {}
    // false: not taken (Back then closes the screen).
    virtual bool button(PortButton b) = 0;
    // (x, y) in menu units; `click` a left click, else a hover. true: on something.
    virtual bool mouse(float x, float y, bool click) = 0;
    // A screen's own list (the Custom Songs overlay, W12F-12): the wheel
    // scrolls it (false: an Up / Down press), the left button's release lets a
    // dragged scrollbar go, and while it is held the pointer goes to the
    // screen first. listScroll: the list's offset, its most and the focus row
    // (the walks).
    virtual bool wheel(int dir) { (void)dir; return false; }
    virtual void mouseUp() {}
    virtual bool mouseCaptured() const { return false; }
    virtual bool listScroll(float& offset, float& most, int& focus) const { (void)offset, (void)most, (void)focus; return false; }
    virtual void update(double dtMs) { (void)dtMs; }
    virtual void draw(PortDraw& d) = 0;
};

std::unique_ptr<PortScreen> makeGamepadScreen(PortContext& ctx);
std::unique_ptr<PortScreen> makeEnhancedScreen(PortContext& ctx);
// The Custom Songs overlay (additive songs, wave 2): the shared games' songs
// as collapsible folders, opened with the yellow fret on the quick-play setlist.
std::unique_ptr<PortScreen> makeCustomSongsScreen(PortContext& ctx);
// For walks: the centre of an Enhanced setting's row (false: not shown), and
// of the open dropdown's option k.
bool enhancedRowCenter(PortScreen& enhanced, const std::string& key, float& x, float& y);
bool enhancedOptionCenter(PortScreen& enhanced, int k, float& x, float& y);
// The Restart Now / Later pop-up (after a backend change): button b's centre
// (0 Restart Now, 1 Later; false: closed), and whether it is open.
bool enhancedAskCenter(PortScreen& enhanced, int b, float& x, float& y);
bool enhancedAsking(PortScreen& enhanced);

class PortScreens {
public:
    enum class Id { Gamepads, Enhanced, CustomSongs };
    PortScreens(Input& input, FrontEnd& fe, EnhancedStore& store, std::function<void(const std::string&)> changed);
    ~PortScreens();

    void open(Id id);
    void back();
    bool isOpen() const { return !stack_.empty(); }
    // The open screen as walks name it: "port_gamepads", "port_enhanced", "".
    std::string current() const;
    PortScreen* screen(Id id) const;

    // An action from the input layer while a screen is open.
    void handle(const InputEvent& e);
    // The mouse while a screen is open: button 0 hover, 1 left click, 3 right
    // click (Back), 6 the left button let go (mouseUp).
    void mouse(float x, float y, int button);
    // The wheel (-1 up, +1 down) while a screen is open: true when its own
    // list took it (else the app moves the focus as Up / Down).
    bool wheel(int dir);
    void mouseUp();
    void update(double dtMs);
    void draw(Canvas& c);

    // The port's items on GH3's own help bars (main menu: GAMEPADS;
    // options: ENHANCED), drawn over GH3's screen; `flowState` is GH3's.
    void drawItems(Canvas& c, const std::string& flowState);
    // The item under (x, y) on that screen: "gamepads", "enhanced" or "".
    std::string itemAt(float x, float y, const std::string& flowState) const;
    // The item's bounds (walks click it).
    void ensureItem(const std::string& flowState);
    bool itemRect(const std::string& flowState, float& x0, float& y0, float& x1, float& y1) const;

    PortContext& context() { return ctx_; }
    // The help bar's item k (0 select, 1 back, 2 up / down) on the port's
    // screens: the whole pill as drawn, ends included (the mouse; walks).
    void helpRect(int k, float& x0, float& y0, float& x1, float& y1) const;

private:
    PortContext ctx_;
    std::unique_ptr<PortScreen> gamepads_, enhanced_, customSongs_;
    std::vector<Id> stack_;
    double transMs_ = 1e9;  // since the last screen change
    bool transBack_ = false;
};
