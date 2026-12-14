// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

#include "data/matlib.h"
#include "data/scene.h"
#include "data/venue.h"
#include "render/venue_lights.h"
#include "render/device.h"
#include "render/rmath.h"
#include "render/xenos_glsl.h"

class Disc;

// GH3's own material shaders on the render device: the material library
// (data/matlib.h) read once per disc, each template's technique translated
// (render/xenos_glsl.h) and compiled on first use, and the engine constants
// c128..c255 the shaders read (gh3shader::Globals), laid out as GH3's
// shaders declare them [C: the constant tables, docs/venues.md "Shading"].
namespace gh3shader {

// The disc's material library (cached; nullptr when the disc has none or
// it does not parse, with the reason logged once).
std::shared_ptr<const matlib::Library> library(const Disc& disc);

// The engine's float constants c128..c255 (one block, both stages) [C:
// register numbers from the constant tables of all 4,981 shaders].
struct Globals {
    float c[128][4] = {};
    float* reg(int r) { return c[r - 128]; }
    void set(int r, float x, float y, float z, float w) {
        float* p = reg(r);
        p[0] = x, p[1] = y, p[2] = z, p[3] = w;
    }
    // A matrix as the shaders read it: row-vector convention (v * M), its
    // rows in `rows` consecutive registers; `m` is a column-vector matrix
    // (render/rmath.h), so row i of the shaders' matrix is column i of m.
    void setMatrix(int r, const gfx::Mat4& m, int rows = 4);
};

// The per-object registers: c176..c191 (the lights) in c[0..15] and
// c216..c227 (g_World, g_WorldView, g_WorldViewProj) in c[16..27].
struct ObjectConstants {
    float c[28][4] = {};
    float* reg(int r) { return c[r < 216 ? r - 176 : r - 200]; }
    void set(int r, float x, float y, float z, float w) {
        float* p = reg(r);
        p[0] = x, p[1] = y, p[2] = z, p[3] = w;
    }
    void setMatrix(int r, const gfx::Mat4& m, int rows = 4) {
        for (int i = 0; i < rows; ++i) set(r + i, m.at(0, i), m.at(1, i), m.at(2, i), m.at(3, i));
    }
};

enum : int {
    kRegLightMapOverlay = 134,       // g_lightMapOverlayScale
    kRegShadowLightIntensity = 137,  // g_shLightShadowIntensity
    kRegDistanceLodScaler = 138,     // g_distanceLODScaler
    kRegShadowDir = 140,             // g_shadowDirWorldSpace
    kRegShadowMapConstants = 141, kRegShadowLevel = 142, kRegShadowMapSize = 143,
    kRegViewToLight0 = 144, kRegViewToLight1 = 148,
    kRegInvProj = 152, kRegViewport = 154, kRegTime = 155, kRegTexProj0 = 156, kRegWibbleDir = 164,
    kRegAmbient = 176,               // g_ambientLightColor
    kRegDirLight0 = 177,             // g_dirLight<n>Dir 177 + 2n, Color 178, SpecColor 179 (+ 2n for 1..3: 181, 183, 185)
    kRegShLight0 = 188,              // g_shLight0..3Color: L1 spherical harmonics (constant, x, y, z)
    kRegWorld = 216, kRegWorldView = 220, kRegWorldViewProj = 224, kRegView = 232, kRegProjection = 236,
    kRegInvView = 240, kRegViewProj = 244,
};

// A light as the light manager sees it (the light record 822BE020 fills,
// with the light show's live values) [C: docs/venues.md "Lights"].
struct LightIn {
    enum Type : uint8_t { Ambient, Directional, Point, Spot, Prt } type = Directional;
    gfx::Vec3 pos, dir{0, -1, 0};  // dir: where the light shines
    gfx::Vec3 color{1, 1, 1};      // lightcolor (0..1), not scaled
    float intensity = 1, specular = 1, shadow = 1;
    // Directional / ambient: A 0, B -2000 (a factor of 1 beyond ~1.8 cm);
    // point / spot: attenend^2, 1 / (fl(attenend^2) - attenstart^2 + 0.0001)
    // with the subtraction fused (negative when start == end: lights nothing).
    float attA = 0, attB = -2000;
    uint32_t name = 0;             // the light's node name (dev logs)
    bool dynamic = false;          // a candidate everywhere (no box)
    bool shadowLight = false;      // ranked x 50000
    gfx::Vec3 boxCenter, boxHalf{1e9f, 1e9f, 1e9f};
    float groupScale = 1;          // the group's intensity x the fade weight x the modulation (1)
    gfx::Vec3 prt[4];              // Prt: its SH terms (coeff0..3)
};
LightIn lightIn(const venue::Light& l, const venue::LightState& s);
// The light group rule of the candidate query (822BB680): the object's
// group, `band` lights for an `alt_band` object, and `defaultgroup` (a
// light without a lightgroup) everywhere [C].
bool groupLights(uint32_t lightGroup, uint32_t objectGroup);

// The light registers (c176..c191) of an object at `p` (a mesh: its
// bounding sphere's centre; a model: its origin): 823DA990's light set and
// 823DB168's upload [C]. The candidates are the lights whose box holds `p`
// (and the dynamic ones after them), at most 32, in the given (node) order,
// scored by luminance x intensity x attenuation (x 50000 for shadow
// lights) and ranked by an exchange sort that stops after position 0 when
// nothing was swapped (so a list led by its top score stays in node
// order: research/lighting_r2_answers.md 1.3-1.4); the first
// directional / point light is the key light (c177..c179, not in the SH),
// the next three take the specular slots (c180..c185) and go into the L1
// spherical harmonics (4/17, 8/17 l) with every other directional, point
// (attenuated) and spot light (by the unnormalised axis distance); ambient
// lights sum into c176; a prt light adds its own coeff0..3 x intensity to
// the SH (no slot).
void lightObject(const LightIn* lights, size_t count, const gfx::Vec3& p, ObjectConstants& out);
// The key light's name of this thread's last lightObject (0: none; dev logs).
uint32_t lastKeyLight();

// The band's dynamic shadow for one frame (VenueStage::shadowPass), as the
// DynamicShadowReciever shaders read it [C: the microcode, 822B6E08]:
// g_ViewToLightProjection0 / 1 (c144 / c148: view space -> each cascade's
// Direct3D clip space), g_sampShadowMap0 / 1 (s14 / s15), g_shadowMapSize
// (c143.x / .y: cascade 0's / 1's texels), g_shadowMapConstants (c141: zw =
// the camera distance where the shadow fades out, smoothstepped) and
// g_shadowLevel (c142.zw = (i, 1 - i): light = lit x i + 1 - i [M]). A pixel takes cascade
// 0 where its coordinates are inside that map (0 < u, v < 1, depth < 1),
// else cascade 1.
struct DynamicShadow {
    gfx::TextureId tex[2];       // the cascades' depth maps; tex[0] empty: no shadow
    gfx::Mat4 vp[2];             // world -> the cascade's clip space (the receivers' bias in)
    float size[2] = {1024, 1024};
    float blend[2] = {0, 0};     // c141.xy (not read by the receivers seen)
    float fadeStart = 0, fadeEnd = 1e9f;
    float intensity = 0.35f;
    explicit operator bool() const { return bool(tex[0]); }
    // One map for both cascades (the menus' backdrop), no fade.
    static DynamicShadow single(gfx::TextureId depth, const gfx::Mat4& vp, int size, float intensity) {
        DynamicShadow s;
        s.tex[0] = s.tex[1] = depth;
        s.vp[0] = s.vp[1] = vp;
        s.size[0] = s.size[1] = float(size);
        s.intensity = intensity;
        return s;
    }
};
// c134 (always) and c140..c151 for a camera's `view` (world -> view) when `s` is on.
void setShadowGlobals(Globals& g, const DynamicShadow& s, const gfx::Mat4& view);

// The engine's global shadow direction S (where the shadow light shines):
// (-1, -1, 1) / sqrt 3 at startup; changed only by SetShadowDir /
// SetShadowDirFromLight (z_Fenway, z_JPPlay, z_Nipmuc's
// Reset_Transition_FXandLighting, the soundcheck scripts), never reset
// between venues; the receivers read c140 = (-S, 1)
// [M: research/floor_r5_answers.md Q1].
gfx::Vec3 shadowDir();
// Stored only when it differs from the current S by more than an epsilon.
void setShadowDir(const gfx::Vec3& s);
// SetShadowDirFromLight: the light's facing direction (a light with a
// target: normalize(target - position); no venue light has one).
void setShadowDirFromLight(const gfx::Vec3& lightDir);
// SetShadowDir {heading pitch} (degrees): the direction built from heading
// and pitch, negated.
void setShadowDirHeadingPitch(float headingDeg, float pitchDeg);
// SetLightMapOverlayParams {cutofflow cutoffhigh}: c134.z / .w (each only
// when given); c134 starts at (2, 2, -0.2, 0.3) and no script calls it [M].
void setLightMapOverlayParams(const float* cutoffLow, const float* cutoffHigh);

// One translated template.
struct Program {
    gfx::ProgramId id;
    uint16_t samplers = 0, cubes = 0, attribs = 0;
    std::string name;
};

// Programs of one device, by template key. Not thread-safe.
class Programs {
public:
    ~Programs() { shutdown(); }
    void init(gfx::RenderDevice& dev, std::shared_ptr<const matlib::Library> lib);
    void shutdown();
    bool ready() const { return lib_ != nullptr; }
    // The template's program for a technique (compiled on first use); null
    // when the template is unknown or its shaders cannot be translated.
    const Program* get(uint32_t templateKey, matlib::Technique t = matlib::Default);
    // Whether get() made (or failed) that program before: no GL work left.
    bool has(uint32_t templateKey, matlib::Technique t = matlib::Default) const {
        return programs_.count(uint64_t(templateKey) << 8 | t) != 0;
    }
    // A named technique of a template (the filter templates' passes, e.g.
    // ImmediateMode's "_2D_Cutoff"), its Default variant; null when missing
    // or not translated.
    const Program* get(uint32_t templateKey, const std::string& technique);
    const matlib::Library* library() const { return lib_.get(); }
    gfx::TextureId white() const { return white_; }
    gfx::TextureId whiteCube() const { return whiteCube_; }

private:
    gfx::RenderDevice* dev_ = nullptr;
    std::shared_ptr<const matlib::Library> lib_;
    std::unordered_map<uint64_t, std::unique_ptr<Program>> programs_;  // null entry: failed
    std::unordered_map<std::string, std::unique_ptr<Program>> named_;
    std::unique_ptr<Program> make(int vs, int ps, const std::string& name);
    gfx::TextureId white_, whiteCube_;
};

// The program description of a translated pair (shader test, Programs).
gfx::ProgramDesc programDesc(const xenos::Program& p, const std::string& name, bool clipZeroToOne);

// The per-material constant blocks: c0.. of each stage, the pixel block's
// c63.x the alpha test reference (< 0: none).
struct MaterialConstants {
    float vs[64][4] = {};
    float ps[64][4] = {};
};
void fillMaterialConstants(const scene::Material& m, float alphaRef, MaterialConstants& out);

// A material's render state as GH3 sets it (Function_823DC180) [C]: the
// blend control of +0xd8 (13 modes: 0 opaque, 1 SRC_ALPHA + ONE, 2 its
// reverse subtract, 3 SRC_ALPHA / INV_SRC_ALPHA, 4 ZERO / SRC_ALPHA, 5
// DST_COLOR + ONE, 6 DST_COLOR / ZERO, 7 ONE + ONE, 8 SRC_ALPHA /
// INV_SRC_ALPHA (alpha kept), 9 ONE / INV_SRC_ALPHA, 10 DST_COLOR + ONE,
// 11 ONE - DST_COLOR reverse subtract, 12 ONE reverse subtract), depth
// write unless +0xcc & 0x20, the depth test (LESSEQUAL) unless +0xcc &
// 0x10. Blended materials write depth unless they say not to (the band's
// hair and the venues' blended meshes drew without it: see-through hair,
// smoke over the band; owner 11-04 doc 1.2 / 1.3).
void materialState(uint32_t blendMode, uint32_t flags, gfx::PipelineState& out);

// The vertex layout every GH3-shader mesh uses (attribute locations of
// xenos::attribLocation).
struct Vertex {
    float pos[3];
    float nrm[3];
    float tan[3];
    float bin[3];
    uint8_t col[4];
    float uv[7][2];  // TEXCOORD0..6
    float pos2[3];   // POSITION1
};
const gfx::VertexLayout& vertexLayout();

}  // namespace gh3shader
