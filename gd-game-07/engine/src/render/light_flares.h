// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <vector>

#include "data/venue.h"
#include "render/device.h"
#include "render/rmath.h"

// The screen-space light flares (docs/spec/gd07_flares_dof.md): every frame,
// over the scene's lights that carry a light-volume material, at most 128
// radial-blur flares drawn additively over the picture. Separate from the
// lamp housings' own flare meshes (VenueView::drawFlare).
class LightFlares {
public:
    struct Light {
        venue::Vec3 pos{};
        float colour[3] = {};  // the light volume material's pass-0 colour, this frame
        float radius = 0;      // the light's radius (metres), for the blur's sample count
        uint32_t index = 0;    // the light's index in the scene (its fixed rotation)
        // #256: the facing strength m + |cos a| (1 - m) (spec gd07_light_flicker_glow), recomputed
        // every frame; < 0: the legacy flare (the depth visibility as the strength).
        float strength = -1;
    };
    ~LightFlares() { shutdown(); }
    // Begins the program (compiled in the driver's background where it can).
    void init(gfx::RenderDevice& dev);
    void shutdown();
    // Draws the flares into the bound target and viewport. `viewProj`/`view`:
    // the camera's (VenueView::cameraGlobals); `depth`: the scene's depth copy
    // (empty: every flare taken as visible; `white` is bound in its place).
    void draw(const std::vector<Light>& lights, const gfx::Mat4& viewProj, const gfx::Mat4& view, gfx::TextureId depth, gfx::TextureId white);
    // The flares drawn by the last draw (development log).
    int lastCount() const { return lastCount_; }

private:
    gfx::RenderDevice* dev_ = nullptr;
    gfx::ProgramId program_;
    bool ready_ = false;
    gfx::BufferId vb_, ib_;
    int lastCount_ = 0;
};
