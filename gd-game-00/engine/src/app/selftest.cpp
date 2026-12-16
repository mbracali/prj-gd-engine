// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include <SDL3/SDL.h>

#include <vector>

#include "app/registry.h"
#include "settings/settings.h"

namespace gd00 {

namespace {
struct Entry {
    const char* name;
    std::function<bool()> fn;
};
std::vector<Entry>& tests() {
    static std::vector<Entry> t;
    return t;
}
}  // namespace

SelfTest::SelfTest(const char* name, std::function<bool()> fn) { tests().push_back({name, std::move(fn)}); }

bool runSelfTests() {
    int failed = 0;
    for (const auto& t : tests()) {
        bool ok = t.fn();
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", t.name);
        if (!ok) ++failed;
    }
    std::printf("gd00 selftest: %d test(s), %d failed\n", int(tests().size()), failed);
    return failed == 0;
}

// ---- settings checks -------------------------------------------------------------
namespace {
SelfTest tDefaults("settings: owner defaults", [] {
    Settings s;
    return s.get("max_fps") == "60" && s.on("fps_counter") && s.on("mouse") && s.get("bokeh") == "medium" &&
           s.get("light_dust") == "2x" && s.get("more_lights") == "none" && s.get("resolution") == "1080" &&
           s.get("screen_mode") == "fullscreen" && s.get("ai_upscaling") == "none" && !s.on("cinematic_color") &&
           s.on("shadows_all");
});
SelfTest tInvalid("settings: invalid values refused, not-built choices refused", [] {
    Settings s;
    return !s.set("bloom", "ultra") && !s.set("ai_upscaling", "dlss") && !s.set("nope", "on") &&
           s.get("bloom") == "medium";
});
SelfTest tModes("settings: modes apply their presets", [] {
    Settings s;
    s.applyMode("mode_potato");
    bool potato = s.get("bloom") == "none" && s.get("resolution") == "720" && s.get("max_fps") == "60";
    s.applyMode("mode_max_4k");
    bool max4k = s.get("bloom") == "stronger" && s.get("resolution") == "2160" && s.get("max_fps") == "240";
    s.applyMode("mode_good_old_days");
    bool old = s.get("color_grade") == "sepia" && s.get("resolution") == "448";
    s.applyMode("mode_comfort_plus");
    bool plus = s.get("max_fps") == "120" && s.get("color_grade") == "off";
    s.applyMode("mode_comfort");
    bool comfort = s.get("bloom") == "medium" && s.get("max_fps") == "60";
    return potato && max4k && old && plus && comfort;
});
SelfTest tStep("settings: step clamps and skips not-built choices", [] {
    Settings s;
    s.set("ai_upscaling", "none");
    s.step("ai_upscaling", +1);  // every other choice is not built
    s.set("bloom", "stronger");
    s.step("bloom", +1);
    s.step("fps_counter", +1);
    return s.get("ai_upscaling") == "none" && s.get("bloom") == "stronger" && !s.on("fps_counter");
});
SelfTest tDraft("settings: a draft changes nothing until adopted", [] {
    Settings real;
    int calls = 0;
    real.onChange([&](const std::string& k) { calls += k == "*"; });
    Settings draft = real;
    draft.detach();
    draft.set("bloom", "none");
    draft.applyMode("mode_max_4k");
    bool untouched = real.get("bloom") == "medium" && real.get("resolution") == "1080" && calls == 0 && !draft.sameValues(real);
    real.adopt(draft);
    return untouched && real.get("resolution") == "2160" && calls == 1 && draft.sameValues(real);
});
}  // namespace

}  // namespace gd00
