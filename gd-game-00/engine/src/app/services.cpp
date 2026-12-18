// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include <vector>

#include "app/registry.h"

namespace gd00 {

namespace {
std::vector<std::function<void()>>& hooks() {
    static std::vector<std::function<void()>> h;
    return h;
}
}  // namespace

void onShutdown(std::function<void()> fn) { hooks().push_back(std::move(fn)); }

void shutdownServices(App&) {
    // last registered first (like destructors)
    for (auto it = hooks().rbegin(); it != hooks().rend(); ++it) (*it)();
    hooks().clear();
}

}  // namespace gd00
