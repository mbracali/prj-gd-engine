// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/light_flares.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace {

// docs/spec/gd07_flares_dof.md, the engine config's defaults [C].
constexpr int kMaxFlares = 128;           // flares a frame
constexpr float kBurn = 0.3f;             // burn (0..1 colour units)
constexpr float kBlurRadius = 3.0f;       // blur radius
constexpr float kSampleFactor = 0.6f;     // sample factor (applied only with fill-burst off)
constexpr bool kFillBurst = true;         // fill-burst on
constexpr float kMaxSamples = 20.0f;      // max samples
constexpr float kShrinkDepth = 6.0f;      // shrink threshold (metres)
constexpr float kMinColour = 0.01f;       // a candidate's colour must exceed it
constexpr float kMinVisibility = 0.01f;   // drawn only while the visibility stays above it
// The flare size: the spec's flare size vector is UNKNOWN (reads 0 in the
// image, no writer found). [I] calibrated against the original's captures
// (card 16c: z_soundcheck's menu lamp, frathouse's rear spots): the source
// disc's radius as a share of the viewport height at full strength.
// GD07_FLARE_SIZE overrides it (development aid).
constexpr float kFlareSize = 0.021f;

const char* kVertex = R"(
layout(location = 0) in vec4 aCorner;  // corner xy (-1..1), centre ndc xy
layout(location = 1) in vec4 aLight;   // depth z/w, source radius (ndc y), depth strength, rotation
layout(location = 2) in vec4 aColour;  // rgb, samples
layout(std140) uniform GdFlareFrame {
    vec4 uScreen;  // viewport w, h, 1/w, 1/h
    vec4 uParams;  // burn, blur radius, has depth, min visibility
    vec4 uMode;    // x: 1 = #256's facing strength (aLight.z = strength x the depth part; occlusion dims, not shrinks)
};
out vec2 vLocal;          // in source radii, from the centre
flat out vec4 vCentre;    // centre uv (rows top-down), depth z/w, depth strength
flat out vec4 vColour;    // rgb, samples
flat out float vRadiusPx; // source radius in pixels
void main() {
    float c = cos(aLight.w), s = sin(aLight.w);
    vec2 k = aCorner.xy * (uParams.y + 0.05);  // the blurred flare reaches blur radius x the source radius
    vLocal = k;
    vec2 r = vec2(c * k.x - s * k.y, s * k.x + c * k.y);
    vec2 ndc = aCorner.zw + r * aLight.y * vec2(uScreen.y * uScreen.z, 1.0);
    vCentre = vec4(0.5 + 0.5 * aCorner.z, 0.5 - 0.5 * aCorner.w, aLight.x, aLight.z);
    vColour = aColour;
    vRadiusPx = aLight.y * 0.5 * uScreen.y;
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)";

const char* kFragment = R"(
in vec2 vLocal;
flat in vec4 vCentre;
flat in vec4 vColour;
flat in float vRadiusPx;
layout(std140) uniform GdFlareFrame {
    vec4 uScreen;
    vec4 uParams;
    vec4 uMode;
};
uniform sampler2D sDepth;
out vec4 fragColor;
void main() {
    // Visibility: the depth-tested share of the flare's source disc (at full
    // size), as the housings' flare queries measure theirs [C 823C0698; I:
    // here a 5 x 5 grid of depth samples over the disc].
    float vis = 1.0;
    if (uParams.z > 0.5) {
        vec2 step = vec2(vRadiusPx * 0.5) * uScreen.zw * vec2(1.0, -1.0);
        float n = 0.0, all = 0.0;
        for (int y = -2; y <= 2; ++y)
            for (int x = -2; x <= 2; ++x) {
                if (x * x + y * y > 4) continue;
                all += 1.0;
                n += vCentre.z <= texture(sDepth, vCentre.xy + vec2(x, y) * step).r ? 1.0 : 0.0;
            }
        vis = n / all;
    }
    // #256 (uMode.x): the strength is the CPU's facing x depth part (the size); the depth
    // test only takes light away (the original counts its occluded samples per pixel).
    bool facing = uMode.x > 0.5;
    float strength = facing ? vCentre.w : vis * vCentre.w;
    if ((facing ? vis <= 0.0 : vis <= uParams.w) || strength <= 0.0) discard;
    float gain = facing ? vis : 1.0;
    // The radial blur of the light's disc: `samples` copies scaled from 1 to
    // the blur radius, each weighted 1 / samples; the disc shrinks with the strength.
    float rad = vRadiusPx * strength;
    float rho = length(vLocal) / strength;
    int n = int(vColour.w);
    float acc = 0.0, core = 0.0;
    for (int i = 0; i < 20; ++i) {
        if (i >= n) break;
        float sc = 1.0 + (uParams.y - 1.0) * (n > 1 ? float(i) / float(n - 1) : 0.0);
        float a = clamp((sc - rho) * rad / sc + 0.5, 0.0, 1.0);  // one pixel's soft edge
        acc += a;
        if (i == 0) core = a;
    }
    acc /= float(n);
    // The burn (0..1 colour units): added where the light's own disc is [I: its use].
    fragColor = vec4((vColour.rgb * acc + vec3(uParams.x * core)) * gain, 0.0);
}
)";

struct FrameUniforms {
    float screen[4];
    float params[4];
    float mode[4];
};

}  // namespace

void LightFlares::init(gfx::RenderDevice& dev) {
    shutdown();
    dev_ = &dev;
    gfx::ProgramDesc d;
    d.name = "light_flares";
    d.vertex = kVertex;
    d.fragment = kFragment;
    d.uniformBlocks = {"GdFlareFrame"};
    d.samplers = {"sDepth"};
    std::string err;
    program_ = dev.beginProgram(d, err);
    if (!program_) SDL_Log("light flares: program failed: %s", err.c_str());
    std::vector<uint32_t> idx;
    idx.reserve(kMaxFlares * 6);
    for (uint32_t q = 0; q < kMaxFlares; ++q)
        for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) idx.push_back(q * 4 + k);
    ib_ = dev.createBuffer(gfx::BufferKind::Index, idx.size() * sizeof(uint32_t), idx.data(), false);
    const std::vector<float> zero(size_t(kMaxFlares) * 4 * 12, 0.0f);
    vb_ = dev.createBuffer(gfx::BufferKind::Vertex, zero.size() * sizeof(float), zero.data(), true);
}

void LightFlares::shutdown() {
    if (!dev_) return;
    if (program_) dev_->destroyProgram(program_);
    if (vb_) dev_->destroyBuffer(vb_);
    if (ib_) dev_->destroyBuffer(ib_);
    program_ = {}, vb_ = {}, ib_ = {};
    ready_ = false;
    dev_ = nullptr;
}

void LightFlares::draw(const std::vector<Light>& lights, const gfx::Mat4& viewProj, const gfx::Mat4& view, gfx::TextureId depth, gfx::TextureId white) {
    lastCount_ = 0;
    if (!dev_ || !program_ || !vb_ || lights.empty()) return;
    gfx::RenderDevice& d = *dev_;
    if (!ready_) {
        std::string err;
        const int st = d.programStatus(program_, err);
        if (st < 0) {
            SDL_Log("light flares: program failed: %s", err.c_str());
            program_ = {};
            return;
        }
        if (st == 0) return;
        ready_ = true;
    }
    static const float size = SDL_getenv("GD07_FLARE_SIZE") ? float(std::atof(SDL_getenv("GD07_FLARE_SIZE"))) : kFlareSize;
    int vx = 0, vy = 0, vw = 0, vh = 0;
    d.currentViewport(vx, vy, vw, vh);
    if (vw <= 0 || vh <= 0) return;
    std::vector<float> data;
    data.reserve(kMaxFlares * 4 * 12);
    int count = 0;
    bool facing = false;
    for (const Light& l : lights) {
        if (count >= kMaxFlares) break;
        // #256: a candidate when (r² + g² + b²) x a² > 0.01 (a = 1: the volume colour has no alpha
        // [I]); drawn when the facing strength > 0.01. Legacy: the brightest channel > 0.01.
        const bool fs = l.strength >= 0;
        if (fs) {
            facing = true;
            if (l.colour[0] * l.colour[0] + l.colour[1] * l.colour[1] + l.colour[2] * l.colour[2] <= kMinColour) continue;
            if (l.strength <= kMinVisibility) continue;
        } else if (std::max({l.colour[0], l.colour[1], l.colour[2]}) <= kMinColour)
            continue;
        const float* p = l.pos.data();
        float clip[4];
        for (int r = 0; r < 4; ++r) clip[r] = viewProj.at(r, 0) * p[0] + viewProj.at(r, 1) * p[1] + viewProj.at(r, 2) * p[2] + viewProj.at(r, 3);
        const float ze = view.at(2, 0) * p[0] + view.at(2, 1) * p[1] + view.at(2, 2) * p[2] + view.at(2, 3);  // view depth (metres)
        if (clip[3] <= 1e-4f || ze <= 0) continue;
        const float nx = clip[0] / clip[3], ny = clip[1] / clip[3], nz = clip[2] / clip[3];
        if (nz < 0 || nz > 1) continue;
        // Strength's depth part: min(depth / 6 m, 1) (the visibility is the shader's).
        float depthStrength = std::min(ze / kShrinkDepth, 1.0f);
        if (depthStrength <= 0) continue;
        if (fs) depthStrength *= l.strength;  // size x strength x min(depth / 6 m, 1)
        const float rNdc = size * 2.0f;  // the source radius, ndc y (2 = the viewport height)
        // Off screen by more than the blurred flare's reach: skipped.
        const float reachY = rNdc * kBlurRadius, reachX = reachY * float(vh) / float(vw);
        if (nx < -1 - reachX || nx > 1 + reachX || ny < -1 - reachY || ny > 1 + reachY) continue;
        // Samples = (screen pixels / depth) x radius x 0.2 x 0.2 (x 0.6 with fill-burst off), at most 20.
        float samples = float(vh) / ze * l.radius * 0.2f * 0.2f;
        if (!kFillBurst) samples *= kSampleFactor;
        samples = std::clamp(std::floor(samples), 1.0f, kMaxSamples);
        // A fixed rotation from a hash of the light's index: 0..255 over a full turn.
        const float rot = float((l.index * 2654435761u) >> 24) / 256.0f * 6.28318531f;
        static const float kCorner[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (const auto& c : kCorner) {
            const float cs = fs ? l.strength : 1.0f;  // colour x strength (x the colour alpha, 1)
            const float v[12] = {c[0], c[1], nx, ny, nz, rNdc, depthStrength, rot, l.colour[0] * cs, l.colour[1] * cs, l.colour[2] * cs, samples};
            data.insert(data.end(), v, v + 12);
        }
        ++count;
    }
    if (!count) return;
    d.updateBuffer(vb_, 0, data.data(), data.size() * sizeof(float));
    static const gfx::VertexLayout layout = [] {
        gfx::VertexLayout lo;
        lo.stride = 48;
        lo.attribs[0] = {0, 4, gfx::AttribType::Float, 0};
        lo.attribs[1] = {1, 4, gfx::AttribType::Float, 16};
        lo.attribs[2] = {2, 4, gfx::AttribType::Float, 32};
        return lo;
    }();
    FrameUniforms fu{{float(vw), float(vh), 1.0f / float(vw), 1.0f / float(vh)}, {kBurn, kBlurRadius, depth ? 1.0f : 0.0f, kMinVisibility}, {facing ? 1.0f : 0.0f, 0, 0, 0}};
    gfx::DrawCall c;
    c.program = program_;
    c.layout = &layout;
    c.vertices = vb_;
    c.indices = ib_;
    c.indices32 = true;
    c.first = 0, c.count = uint32_t(count * 6);
    c.uniforms[0] = d.stageUniforms(&fu, sizeof fu);
    c.textures[0] = depth ? depth : white;
    c.samplers[0] = {gfx::Filter::Nearest, gfx::Wrap::Clamp, 0};
    // Additive (RGBA add), over the picture: no depth test or write.
    c.state.blend = true;
    c.state.src = gfx::BlendFactor::One, c.state.dst = gfx::BlendFactor::One, c.state.op = gfx::BlendOp::Add;
    c.state.depthTest = false, c.state.depthWrite = false;
    c.state.cull = gfx::Cull::None;
    d.draw(c);
    lastCount_ = count;
}
