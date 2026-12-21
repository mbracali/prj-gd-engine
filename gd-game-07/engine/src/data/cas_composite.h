// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <string>
#include <vector>

#include "data/texture.h"

// The CAS cap compositor (docs/spec/gd07_cas_materials.md 8, 10-13): a new
// texture the size of the cap's base texture, its layers drawn in order.
namespace cascomp {

struct Layer {
    const gh3tex::Texture* tex = nullptr;  // nullptr: skipped (a font layer [I])
    uint8_t r = 250, g = 250, b = 250, a = 255;
    int flags = 0;  // 4: texture-alpha shader (drawn as colour x texture [I]), 8/16 mirror X/Y
    bool transform = false;
    float xTrans = 0, yTrans = 0, xScale = 1, yScale = 1, rot = 0, xSkew = 0, ySkew = 0;
};

// RGBA8 rows of `t`'s first level (BC1/BC3/BC5 decoded); false and `error` when it can't.
bool toRgba(const gh3tex::Texture& t, std::vector<uint8_t>& out, std::string& error);

// The composite: RGBA8 with a full box-filtered mip chain, `base`'s size.
bool composite(const gh3tex::Texture& base, const std::vector<Layer>& layers, gh3tex::Texture& out, std::string& error);

}  // namespace cascomp
