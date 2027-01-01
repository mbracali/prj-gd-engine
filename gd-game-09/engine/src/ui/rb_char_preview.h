// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>

#include "char/patch.h"
#include "scene/objects.h"

class BandView;
namespace gfx {
class UiView;
}
namespace chr {
class Character;
class ClipLibrary;
}

namespace ui {

class UiManager;

// A profile character drawn in a Rock Band menu (GD09-083, DECISIONS D83):
// RB's CharPanel (the Rock Shop's store.milo, its char0 CompositeCharacter)
// and the practice space's creator.trans (charcreator.dta's
// practice_space_panel) show the character being dressed or made in its
// look [C data: the milos' slots]. The port builds it as the band does
// (game/band.h rbOutfitMilos, rbSkin, char/deform.h) and plays its main
// driver's stand (a drummer: sit) group, the attitude's clip [I: RB's
// shell clips and the shots' cameras (select_cam) are not read: the
// panel's own camera].
class RbCharPreview {
public:
    struct Look {
        std::string gender = "male", instrument = "guitar";
        std::map<std::string, std::string> outfit;
        int skin = 0;
        uint32_t attitude = 0;
        float weight = 0.5f, height = 0.5f;
        std::map<std::string, chr::Patch> patches;  // tattoo location -> its patch (char/patch.h)
        // C61: the pieces' colour indices (category -> primary, secondary), a premade's; empty: the authored defaults.
        std::vector<std::pair<std::string, std::pair<int, int>>> colors;
        bool operator==(const Look&) const = default;
    };
    RbCharPreview();
    ~RbCharPreview();
    // Rebuilds the character when the look changed (false: it could not be built).
    bool set(UiManager& ui, const Look& look);
    void clear();
    // Audit 3 batch 4: plays a clip of the main driver's group `group` (else
    // the clip of that name) once per change of group or character; empty:
    // nothing. False when neither exists.
    bool playGroup(const std::string& group);
    // One poll of its clips (menu time: 120 beats a minute [I], as the GH2 char select).
    void poll(double dtMs);
    // Draws it at `at` through the view's camera and environment; the
    // meshes drawn (0 without a character).
    // `environ`: the Environ lighting the character (the panel's own when empty or not found).
    int draw(UiManager& ui, gfx::UiView& view, const scene::Xfm& at, const std::string& environName = {});
    chr::Character* character() { return ch_.get(); }
    // The preview drawn last (the walks' checks), or null.
    static RbCharPreview* drawnLast() { return last_; }
    // The pixels of the character's texture `tex` rendered at run time
    // (render/char_skin.h; RGBA, top row first), or null.
    SDL_Surface* readSkin(const std::string& tex);
    // Every preview's meshes drawn so far (the walks' check).
    static int totalMeshes() { return total_; }
    // The walks' pixel check: every preview hidden while set.
    static bool hidden;

private:
    Look look_;
    bool has_ = false;
    std::unique_ptr<chr::ClipLibrary> clips_;
    std::unique_ptr<chr::Character> ch_;
    std::unique_ptr<BandView> view_;
    double clock_ = 0;
    std::string shotGroup_;
    const chr::Character* shotGroupFor_ = nullptr;
    static int total_;
    static RbCharPreview* last_;
};

}  // namespace ui
