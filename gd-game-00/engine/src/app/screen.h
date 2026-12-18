// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// A screen on the App's stack (main menu at the bottom; Enhanced, Gamepads,
// placeholders on top). The App updates every screen's animation but sends
// input only to the top one; it draws them bottom to top in the UI layer.
#include <string>
#include <vector>

#include "app/input.h"
#include "render/gfx.h"

namespace gd00 {

class App;

// One help-bar entry (bottom-left legend): a fret-colour pill + label;
// clicking it sends `action` to the top screen.
struct LegendItem {
    Action action = Action::None;
    std::string label;
};

class Screen {
public:
    virtual ~Screen() = default;
    // Pointer state is in app.pointer(); actions arrive in onAction.
    virtual void update(App& app, float dt) = 0;
    virtual void onAction(App& app, Action a) = 0;
    virtual void draw(App& app, Gfx& g) = 0;
    // Called before the frame's layers: create / update textures here.
    virtual void prepare(App& app) { (void)app; }
    virtual std::vector<LegendItem> legend() const { return {}; }
    // True for full-screen pages that hide the screens below (they still animate).
    virtual bool opaque() const { return false; }
    // 0..1 how far the screen is on (for fades); a screen asks the App to pop it
    // once its exit animation is done by setting closing_ and finished().
    virtual bool finished() const { return false; }
};

}  // namespace gd00
