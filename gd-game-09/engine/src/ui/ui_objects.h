// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "render/ui_view.h"
#include "script/script.h"
#include "ui/ui_manager.h"

namespace scene {
class Object;
}

// The script objects of the UI (ui_manager.h): panels (UIPanel / PanelDir),
// screens (GHScreen), the components of a panel's milo, and the classes'
// factories (script_classes.cpp).
namespace ui {

class PanelObj;

// One object of a panel's milo, as scripts see it ({tip.lbl set_text ...},
// {ss_song.lst selected_pos}, {splash.view animate ...}). Components hold
// the state their class keeps (list selection and provider, slider
// position, check box, text entry).
class ComponentObj : public ScriptObject {
public:
    ComponentObj(PanelObj* panel, const scene::Object* object, const std::string& name);
    PanelObj* panel;
    const scene::Object* object;  // nullptr: not in the milo (logged once)
    bool directory = false;       // the panel's milo itself (a RndDir: its animatables)
    // A player slot's own copy (PanelObj::scopedComponent): its directory
    // ("slot<N>"), and the key its view state is kept under (UiView::scopedKey).
    std::string scope, key;

    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override;
    Value getProp(Interp& in, const std::string& key) override;
    void setProp(Interp& in, const std::string& key, const Value& v) override;

    bool isButton() const;
    bool isList() const;
    bool isSlider() const;
    bool isCheck() const;
    bool isTextEntry() const;
    scene::UiState state() const;
    void setState(scene::UiState s);

    // C12: an InstrumentDifficultyDisplay's instrument_type set by a script.
    std::map<std::string, std::string> iddInst_;
    // UIList
    ScriptObject* provider = nullptr;
    int selected = 0;  // provider data index
    int storedSelected = -1;  // UIList store: the position undo goes back to
    std::unique_ptr<ScriptObject> dataList;  // UIList set_data (<sym> ...): the list's own provider
    int numDisplay_ = 5;  // RB set_num_display
    void refreshList();
    // UISlider
    std::vector<std::string> faders;  // an Sfx's faders (add_fader)
    int current = 0, steps = 10;
    bool sliderSelected = false;
    int storedCurrent = -1;  // UISlider store / undo (options_audio.dta)
    // CheckBox
    bool checked = false;
    // BandTextEntry (0x821433B0)
    std::string entered;
    int charIndex = 0;
    bool done = false;
    std::string charset = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!'. ";
    int maxLength = 8;
    void initTextEntry();
    void updateTextEntry();
    // A typed key on a text entry (0x82143880).
    bool keyChar(int code);
    // Handles a button for the focused component (true: handled).
    bool buttonDown(int button, int player);

private:
    void setText(const std::string& s);
};

// A UIPanel (GHPanel, UIPanel and the native panel classes): the milo
// named by its (file ...) (evaluated when loaded) drawn by gfx::UiView, its
// lifecycle (load enter exit poll finish_load unload) and PanelDir's
// focus, navigation and selection.
class PanelObj : public ScriptObject {
public:
    PanelObj(UiManager& ui, const std::string& name, const std::string& cls);
    UiManager& ui;
    // shared: RB2's sub-panels draw from their owner's milo (set_loaded_dir_shared)
    std::shared_ptr<gfx::UiView> view;
    std::string path;  // the loaded milo
    // C37 (GAP-052): the (file ...) as it evaluated at the load; a panel
    // whose file is an expression (splash.dta first_time_instrument_panel:
    // first_time_<controller_type>.milo) loads again when it changed.
    std::string loadedFile;
    bool fileChanged();
    // C37 (GAP-013): the milo a (file ...) names, in the archive, as load()
    // finds it; staticArkPath: the panel's own when its file is not an
    // expression, '' otherwise (UiManager's warm-up of the next screens).
    std::string arkPathOf(const std::string& file) const;
    std::string staticArkPath();
    PanelObj* sharedOwner = nullptr;  // RB2: the panel whose milo this one draws from (set_loaded_dir_shared)
    bool loaded = false, up = false, paused = false, showing = true;
    std::string focus, lastFocus;
    // The player slots' own focus (RB's MultiFocusScreen): per slot directory, a component of it.
    std::map<std::string, std::string> scopeFocus;
    std::set<std::string> disabled;  // component keys (ComponentObj::key)
    // {$this add_sink <panel>} (calibration.dta CAL_BASIC_PANEL: the screen's
    // panel hands its button messages to cal_background_panel) [C data: the
    // call; I: the messages forwarded are the button ones the panel leaves].
    std::vector<std::string> sinks;
    // {<button> set nav_down <button>} (pause.dta set_up_buttons): the
    // script's links over the milo's, by component name ('' none).
    std::map<std::string, std::string> navDownSet, navRightSet;
    // Selection in progress (select_frames): the component and when it ends.
    std::string selecting;
    double selectEndMs = 0;
    int selectPlayer = 0;  // the player whose button selected (the Beatles' SELECT_MSG $user)
    // C27: a BandButton selected at once keeps its selecting look until
    // then (the title's PRESS START: yellow through the logo's fade).
    std::string selectLook;
    double selectLookEndMs = 0;

    // The component `name` (a milo object, or a known component the panel
    // keeps state for); nullptr when the panel has no such object.
    virtual ComponentObj* component(const std::string& name);
    // A component of the inline directory `scope` (a player slot's own
    // copy), named as the scripts name it; nullptr when that has none.
    ComponentObj* scopedComponent(const std::string& scope, const std::string& name);
    bool acceptsAnyName() const { return anyComponent_; }
    ComponentObj* focused() { return focus.empty() ? nullptr : component(focus); }
    void setFocus(const std::string& name, bool notify);
    // A slot directory's focus (its own component `name`); notify routes component_focus.
    void setScopeFocus(const std::string& scope, const std::string& name, bool notify);
    // The component a key names ("<scope>/<name>" or a plain name).
    ComponentObj* componentByKey(const std::string& key);
    // PanelDir's navigation (0x82374160) inside a slot directory ("" the panel's own).
    void navigate(int button, const std::string& scope);
    void enable(const std::string& name);
    void disable(const std::string& name, int navButton);
    bool isDisabled(const std::string& name) const { return disabled.count(name) != 0; }
    // {panel enter} / {panel exit} from a script: UIPanel's Enter / Exit
    // (the panel's enter / exit below, which call its script handlers):
    // tutorials.dta's {game exit} ... {game enter} reloads the song,
    // endgame.dta's {unlock_guitar_panel exit} {... enter} the next award
    // [I: the dispatch order; the scripts expect the panel reloaded].
    bool nativeFirst(const std::string& msg) const override { return msg == "enter" || msg == "exit"; }

    // The milo to load: the (file ...) value, evaluated ("" for none).
    virtual std::string fileName();
    virtual void load();
    virtual void enter();
    virtual void exit();
    virtual void poll(double dtMs);
    virtual void unload();
    // PanelDir's button_down: the focused component, then navigation.
    virtual bool buttonDown(int button, int player);
    virtual bool buttonUp(int button, int player);
    // The port's native panels: true while back belongs to the panel (an
    // open pop-up), not to the screen's auto back (ScreenObj::nativeButtonDown).
    virtual bool claimsBack() const { return false; }
    // Draws the panel (its view through its camera).
    virtual void draw();
    virtual bool drawsSomething() const { return view != nullptr; }
    // Mouse support (UiManager::mouse): the panel's components under (x, y)
    // (menu units) from its view's last draw: hovering focuses, a click
    // selects; the port's own panels test their rows. True when hit.
    virtual bool mouse(float x, float y, bool click);
    // The port's lists (the Custom songs overlay, W12F-12): the wheel scrolls
    // the panel's own list (false: an Up / Down press, UiManager::wheel), the
    // left button's release lets a dragged scrollbar go, and while it is held
    // the pointer goes to the panel first. listScroll: the list's offset, its
    // most and the cursor row, for the walks.
    virtual bool wheel(int /*dir*/) { return false; }
    virtual void mouseUp() {}
    virtual bool mouseCaptured() const { return false; }
    virtual bool listScroll(float& /*offset*/, float& /*most*/, int& /*cursor*/) const { return false; }
    // The help bar's items (HelpBarPanel); false for the others.
    // RB's help bar (meta.dta HELPBAR_HANDLERS, a UIPanel): a click on an
    // action (its label or its icon) presses that action's button, as the
    // universal mechanisms' clickable help items (universal_mechanisms.md 1.1.3).
    virtual bool helpMouse(float x, float y, bool click);
    // Joypad repeat overrides ((joypad (hold_ms) (repeat_ms))).
    bool repeatTiming(float& holdMs, float& repeatMs) const;

    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override;
    Value getProp(Interp& in, const std::string& key) override;

    // The focus can move (up / down or left / right), or the panel moves
    // its own (the port's GAMEPADS and Enhanced Options): the help bar's UP /
    // DOWN access button (universal_mechanisms.md 1.1.3).
    bool navigable();

    void selectStart(ComponentObj* c, int button, int player);
    void pollSelect();
    void navigate(int button);
    void applyStates();

protected:
    std::map<std::string, std::unique_ptr<ComponentObj>> components_;
    std::map<std::string, std::unique_ptr<ComponentObj>> scoped_;  // scopedComponent's
    // The panel's milo is the program's (the HUD, the track): any name is
    // one of its components, kept as a name only.
    bool anyComponent_ = false;
};

// A GHScreen (UIScreen): its panels, focus panel and flags; back screen.
class ScreenObj : public ScriptObject {
public:
    ScreenObj(UiManager& ui, const std::string& name, const std::string& cls);
    UiManager& ui;
    ScreenObj* back = nullptr;  // the port's screens only (GAMEPADS): RB's come from (back ...)
    bool backSet = false;
    // RB's back screen: the screen's (back <screen>) evaluated (UIScreen
    // SetTypeDef 0x8225B470 keeps it at +0x34) [C], else the port's `back`.
    ScreenObj* backTarget();
    PanelObj* focusOverride = nullptr;  // set_focus_panel (cleared as the screen enters)
    std::vector<PanelObj*> panels() const;
    PanelObj* focusPanel() const;
    bool flag(const std::string& key, bool def) const;
    bool hasPanel(const PanelObj* p) const;
    bool inBackChain(const ScreenObj* s) const;  // 0x8229E8E0
    bool handleNative(Interp& in, const std::string& msg, std::vector<Value>& args, Value& r) override;
    // RB's UIScreen button_down (0x8225AEE8): kPad_Tri goes to (back ...).
    virtual bool nativeButtonDown(int button, int player);
    // The screen class's own handling of a routed message (UIManager
    // Handle), before the screen's script as Milo's natives come first
    // (MultiSelectScreen 0x822978C0); false: not handled.
    virtual bool routeNative(const std::string& /*msg*/, std::vector<Value>& /*args*/, Value& /*r*/) { return false; }
    // The screen class's Enter, before its panels enter (MultiSelectScreen
    // 0x82296EF8), and once they have, before the screen's script.
    virtual void nativeEnter() {}
    virtual void nativeEntered() {}
};

// The UIPanel class factories for `new` (script_classes.cpp).
void registerUiClasses(UiManager& ui, Interp& interp);

}  // namespace ui
