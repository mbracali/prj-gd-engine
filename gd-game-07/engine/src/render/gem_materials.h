// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

class Globals;

// gh4's highway materials, built by script data (guitar_material.qb
// ingame_materials / global_materials): each a template with up to three
// passes, each pass a grey texture (z_in_game's basic_gems.tex) tinted by a
// colour; the colours come from the gem set (standard_gems, standard_stars,
// standard_fx) [C data]. The passes are drawn in order, alpha-blended (or
// added, blendmode add) [I: the 3Pass shaders' combine, MaterialLibrary not
// decoded].
namespace gemmat {

// GD07_HWFX_LEGACY=1: the highway effects as before card #272 (untinted hit
// flame, no flip-book sheet materials, no gem burst, script-only materials
// unresolved in the 2D particles).
bool hwfxLegacy();

struct Pass {
    uint32_t texture = 0;
    std::array<float, 4> color{1, 1, 1, 1};
};

struct Material {
    uint32_t name = 0, templ = 0;
    std::vector<Pass> passes;  // pass 0, 1, 2 (missing textures dropped)
    bool additive = false;
    float ucells = 1, vcells = 1, fps = 0;  // AnimatedTexture: a flip-book
};

// One lane's materials from button_models (green .. orange).
struct Lane {
    uint32_t gem = 0, hammer = 0, star = 0, starHammer = 0, spGem = 0, spHammer = 0, whammy = 0, spWhammy = 0;
    // The now-bar button (button_up_models, guitar_highway.qb): scale -1 mirrors [C data].
    uint32_t lip = 0, mid = 0, head = 0, headLit = 0, neck = 0, down = 0;
    float scale = 1;
    // GHWT drums: the lane's drum gem (a pad, or a cymbal for yellow and
    // orange), its star and Star Power gems (gem_material_drum,
    // star_material_drum, star_power_material_drum), and the five-pad kit's
    // now-bar button (material_5d_*, scale_5d) [C data guitar_gems.qb,
    // guitar_highway.qb; setup_highway's part = drum branch].
    uint32_t drumGem = 0, drumStar = 0, drumSp = 0;
    // A star phrase's gem while Star Power is on (star_power_star_material /
    // _drum: kept beside the others by the gem table builder [C 0x821330F8]).
    uint32_t spStar = 0, drumSpStar = 0;
    // An accent gem's (gem_material_drum_accent, star_material_drum_accent,
    // star_power_material_drum_accent), loaded by the gem table builder [C
    // 0x821338B0-0x821339B4] and picked by Create2DGem for a gem IsAccent
    // says is one [C 0x82137F84-0x82138188; I: which accent row goes with which plain one].
    uint32_t drumGemAccent = 0, drumStarAccent = 0, drumSpAccent = 0;
    uint32_t lip5 = 0, mid5 = 0, head5 = 0, headLit5 = 0, neck5 = 0, down5 = 0;
    float scale5 = 1;
};

class Library {
public:
    // Reads the globals; false when the gh4 tables are missing (GH3 data).
    bool load(const Globals& g);
    const Material* find(uint32_t name) const {
        auto it = byName_.find(name);
        return it == byName_.end() ? nullptr : &materials_[it->second];
    }
    const Lane& lane(int l) const { return lanes_[size_t(l)]; }
    // button_models' sixth entry, white: the kick drum's gems (Mat_Drum_Kickdrum ..) [C data].
    const Lane& kick() const { return kick_; }
    size_t size() const { return materials_.size(); }

private:
    std::vector<Material> materials_;
    std::unordered_map<uint32_t, size_t> byName_;
    std::array<Lane, 5> lanes_{};
    Lane kick_{};
};

}  // namespace gemmat
