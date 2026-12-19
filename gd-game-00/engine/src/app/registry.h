// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// The seams between the App and the features (each defined by its feature):
//   makeMainMenu      ui/main_menu.cpp   the root screen (background + widgets)
//   shutdownServices  app/services.cpp   stops audio / network threads before the device goes
//   startWalk / updateWalk  app/walks.cpp  scripted menu drives (--walk)
//   runSelfTests      app/selftest.cpp   headless checks (--selftest)
// Self-tests register themselves from any file:
//   static gd00::SelfTest t("name", [] { return true; });
#include <functional>
#include <memory>
#include <string>

namespace gd00 {

class App;
class Screen;

std::unique_ptr<Screen> makeMainMenu(App& app);
void shutdownServices(App& app);
void startWalk(App& app, const std::string& name);
void updateWalk(App& app, float dt);
bool runSelfTests();

// Features that own threads / devices (music, news) register their shutdown here.
void onShutdown(std::function<void()> fn);

struct SelfTest {
    SelfTest(const char* name, std::function<bool()> fn);
};

}  // namespace gd00
