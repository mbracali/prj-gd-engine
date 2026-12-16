// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// TEMPORARY first-light screen: replaced by the real main menu.
#include "app/app.h"
#include "app/registry.h"
#include "render/font.h"

namespace gd00 {

namespace {
class FirstLight : public Screen {
public:
    explicit FirstLight(App& app) { logo_ = app.gfx().loadImage(app.resDir() + "/logo/gd00_logo.png"); }
    void update(App&, float dt) override { t_ += dt; }
    void onAction(App& app, Action a) override {
        if (a == Action::Back) app.rootBack();
    }
    void draw(App&, Gfx& g) override {
        g.image(logo_, g.canvasW() - 900, 10, 800, 320);
        TextStyle st;
        st.size = 96, st.color = Color::hex(0xf2f0ea);
        fonts().title.draw(g, "CAREER", 120, 300, st);
        st.size = 64;
        st.color = Color::hex(0xf27a1a);
        fonts().bold.draw(g, "QUICKPLAY", 120, 420, st);
        st.glow = 0.35f;
        fonts().bold.draw(g, "QUICKPLAY", 120, 420, st);
        st.glow = 0, st.size = 80;
        fonts().icons.draw(g, fonts().icon("play_arrow") + fonts().icon("pause") + fonts().icon("skip_next"), 120, 520, st);
        g.glow(700, 520, 400, 120, 16, 40, Color::hex(0xf27a1a, 0.6f));
        g.roundRect(700, 520, 400, 120, 16, Color::hex(0x2a2522));
    }
    std::vector<LegendItem> legend() const override {
        return {{Action::Confirm, "SELECT"}, {Action::Back, "BACK"}, {Action::Gamepads, "GAMEPADS"}};
    }
    float t_ = 0;
    Image logo_;
};
}  // namespace

std::unique_ptr<Screen> makeMainMenu(App& app) { return std::make_unique<FirstLight>(app); }

}  // namespace gd00
