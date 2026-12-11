// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/gh3_shader.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <exception>
#include <mutex>

#include "data/disc.h"
#include "data/qbkey.h"

namespace gh3shader {

std::shared_ptr<const matlib::Library> library(const Disc& disc) {
    static std::mutex mutex;
    static std::string cachedPath;
    static std::shared_ptr<const matlib::Library> cached;
    std::lock_guard<std::mutex> lock(mutex);
    if (cached && cachedPath == disc.path()) return cached;
    cached.reset();
    cachedPath = disc.path();
    // fxfiles\MaterialLibrary.bin.xen (Function_82384668) [C]; the disc
    // also holds a compressed copy under DATA/COMPRESSED/FXFILES.
    for (const char* path : {"DATA/FXFILES/MaterialLibrary.bin.xen", "DATA/COMPRESSED/FXFILES/MaterialLibrary.bin.xen"}) {
        if (!disc.exists(path)) continue;
        try {
            const Bytes b = disc.read(path);
            auto lib = std::make_shared<matlib::Library>();
            lib->parse(b.data(), b.size());
            using ull = unsigned long long;
            SDL_Log("material library: %llu templates, %llu shaders", ull(lib->templates().size()), ull(lib->shaderCount()));
            cached = lib;
            return cached;
        } catch (const std::exception& ex) {
            SDL_Log("material library %s: %s", path, ex.what());
        }
    }
    return nullptr;
}

void Globals::setMatrix(int r, const gfx::Mat4& m, int rows) {
    for (int i = 0; i < rows; ++i) set(r + i, m.at(0, i), m.at(1, i), m.at(2, i), m.at(3, i));
}

namespace {
// The engine's globals behind c134 and c140 (setShadowDir etc.) [M:
// research/floor_r5_answers.md Q1].
gfx::Vec3 g_shadowDir{-0.57735027f, -0.57735027f, 0.57735027f};
float g_lightMapOverlay[4] = {2, 2, -0.2f, 0.3f};
}  // namespace

gfx::Vec3 shadowDir() { return g_shadowDir; }

void setShadowDir(const gfx::Vec3& v) {
    const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (l < 1e-6f) return;
    const gfx::Vec3 n{v.x / l, v.y / l, v.z / l};
    constexpr float kEps = 1e-4f;  // "a small epsilon" [M; its value I]
    if (std::fabs(n.x - g_shadowDir.x) <= kEps && std::fabs(n.y - g_shadowDir.y) <= kEps && std::fabs(n.z - g_shadowDir.z) <= kEps) return;
    g_shadowDir = n;
    if (SDL_getenv("GD06_SHADOW_LOG")) SDL_Log("shadow dir S = %.4f %.4f %.4f", n.x, n.y, n.z);
}

void setShadowDirFromLight(const gfx::Vec3& lightDir) { setShadowDir(lightDir); }

void setShadowDirHeadingPitch(float headingDeg, float pitchDeg) {
    // The direction from heading (about y, from +z towards +x) and pitch (up
    // from the horizontal), negated: a positive pitch shines down [I: the
    // axis convention is not measured; an up-facing receiver sees N . c140 =
    // sin pitch whatever the heading].
    const float h = headingDeg * 3.14159265f / 180.0f, p = pitchDeg * 3.14159265f / 180.0f;
    const gfx::Vec3 d{std::cos(p) * std::sin(h), std::sin(p), std::cos(p) * std::cos(h)};
    setShadowDir({-d.x, -d.y, -d.z});
}

void setLightMapOverlayParams(const float* lo, const float* hi) {
    if (lo) g_lightMapOverlay[2] = *lo;
    if (hi) g_lightMapOverlay[3] = *hi;
}

void setShadowGlobals(Globals& g, const DynamicShadow& s, const gfx::Mat4& view) {
    // g_lightMapOverlayScale: uploaded every frame (c134.zw: the receivers'
    // smoothstep of N . c140 from z to w) [M: (2, 2, -0.2, 0.3) on every draw].
    g.set(kRegLightMapOverlay, g_lightMapOverlay[0], g_lightMapOverlay[1], g_lightMapOverlay[2], g_lightMapOverlay[3]);
    if (!s) return;
    // g_shadowDirWorldSpace = (-S, 1), pixel and vertex [M: c140 = (0.5774,
    // 0.5774, -0.5774, 1) at z_MaxsKC from a fresh boot]. It was 0: the
    // receivers' overlay term divided 0 by 0 and their shadow term was 0.
    g.set(kRegShadowDir, -g_shadowDir.x, -g_shadowDir.y, -g_shadowDir.z, 1);
    const gfx::Mat4 inv = view.inverseAffine();
    g.setMatrix(kRegViewToLight0, s.vp[0] * inv, 4);
    g.setMatrix(kRegViewToLight1, s.vp[1] * inv, 4);
    g.set(kRegShadowMapConstants, s.blend[0], s.blend[1], s.fadeStart, s.fadeEnd);
    // g_shadowLevel z, w = (i, 1 - i): the receivers' light = lit x z + w, so
    // a fully shadowed pixel keeps 1 - i = 0.65 of it [M: c142 = (0.19,
    // 0.81, 0.35, 0.65) at z_MaxsKC during the song, lighting_r2_answers 2;
    // it was (1 - i, i): shadow 0.35, and the venue receivers, whose shadow
    // term reads 0 here (see VenueView::draw), drew the stage floor at a
    // third of its light]. xy = (si, 1 - si): the skin shaders' own level
    // (0.81 + 0.19 x the term); SetDynamicShadowIntensity's `si` is never
    // passed, so it keeps its startup (0.19, 0.81) [M].
    g.set(kRegShadowLevel, 0.19f, 0.81f, s.intensity, 1.0f - s.intensity);
    if (const char* o = SDL_getenv("GD06_SHADOWLEVEL")) {  // development aid: "z,w"
        float z = 0, w = 0;
        if (std::sscanf(o, "%f,%f", &z, &w) == 2) g.set(kRegShadowLevel, 0.19f, 0.81f, z, w);
    }
    g.set(kRegShadowMapSize, s.size[0], s.size[1], 1.0f / s.size[0], 1.0f / s.size[1]);
}

gfx::ProgramDesc programDesc(const xenos::Program& p, const std::string& name, bool clipZeroToOne) {
    gfx::ProgramDesc d;
    d.name = "gh3:" + name;
    d.vertex = p.vertex;
    d.fragment = p.fragment;
    if (clipZeroToOne) d.defines = "#define GD_CLIP_ZO 1\n";
    d.uniformBlocks = {"GdXG", "GdXVM", "GdXPM", "GdXO"};
    for (int k = 0; k < 16; ++k) d.samplers.push_back("sT" + std::to_string(k));
    return d;
}

void Programs::init(gfx::RenderDevice& dev, std::shared_ptr<const matlib::Library> lib) {
    shutdown();
    dev_ = &dev;
    lib_ = std::move(lib);
    const uint8_t px[4] = {255, 255, 255, 255};
    std::string err;
    gfx::TexLevel l{px, 4};
    white_ = dev.createTexture({1, 1, 1, gfx::TexFormat::RGBA8, gfx::TexKind::Tex2D}, &l, err);
    gfx::TexLevel faces[6] = {l, l, l, l, l, l};
    whiteCube_ = dev.createTexture({1, 1, 1, gfx::TexFormat::RGBA8, gfx::TexKind::Cube}, faces, err);
}

void Programs::shutdown() {
    if (!dev_) return;
    for (auto& [k, p] : programs_)
        if (p && p->id) dev_->destroyProgram(p->id);
    programs_.clear();
    for (auto& [k, p] : named_)
        if (p && p->id) dev_->destroyProgram(p->id);
    named_.clear();
    if (white_) dev_->destroyTexture(white_);
    if (whiteCube_) dev_->destroyTexture(whiteCube_);
    white_ = {}, whiteCube_ = {};
    dev_ = nullptr;
    lib_.reset();
}

std::unique_ptr<Program> Programs::make(int vs, int ps, const std::string& name) {
    std::unique_ptr<Program> out;
    xenos::Program x = xenos::translate(lib_->shader(vs), lib_->shader(ps));
    if (!x.ok) {
        SDL_Log("gh3 shader %s: not translated: %s", name.c_str(), x.error.c_str());
        return out;
    }
    if (SDL_getenv("GD06_TEXVIEW") && name.find('.') == std::string::npos) {  // development aid (xenos_glsl.cpp texView); not the screen filters
        const size_t at = x.fragment.find("    fragColor = e0;\n");
        if (at != std::string::npos) x.fragment.insert(at + 20, "    fragColor = vec4(gdTexView.rgb, 1.0);\n");
    }
    if (SDL_getenv("GD06_XENOS_DUMP")) SDL_Log("gh3 shader %s\n--- vertex\n%s\n--- pixel\n%s", name.c_str(), x.vertex.c_str(), x.fragment.c_str());
    std::string err;
    const gfx::ProgramId pid = dev_->createProgram(programDesc(x, name, dev_->info().clipDepthZeroToOne), err);
    if (!pid) {
        SDL_Log("gh3 shader %s: %s", name.c_str(), err.c_str());
        return out;
    }
    out = std::make_unique<Program>();
    out->id = pid;
    out->samplers = x.samplers, out->cubes = x.cubes, out->attribs = x.attribs;
    out->name = name;
    return out;
}

const Program* Programs::get(uint32_t key, matlib::Technique t) {
    if (!dev_ || !lib_) return nullptr;
    const uint64_t id = uint64_t(key) << 8 | t;
    auto it = programs_.find(id);
    if (it != programs_.end()) return it->second.get();
    std::unique_ptr<Program> out;
    const matlib::Template* tp = lib_->find(key);
    if (tp && tp->vs[t] >= 0 && tp->ps[t] >= 0) out = make(tp->vs[t], tp->ps[t], tp->name);
    const Program* r = out.get();
    programs_[id] = std::move(out);
    return r;
}

const Program* Programs::get(uint32_t key, const std::string& technique) {
    if (!dev_ || !lib_) return nullptr;
    const std::string id = std::to_string(key) + ":" + technique;
    auto it = named_.find(id);
    if (it != named_.end()) return it->second.get();
    std::unique_ptr<Program> out;
    const matlib::Template* tp = lib_->find(key);
    const matlib::TechniqueRef* tr = tp ? tp->technique(technique) : nullptr;
    if (tr && tr->vs[0] >= 0 && tr->ps[0] >= 0) out = make(tr->vs[0], tr->ps[0], tp->name + "." + technique);
    const Program* r = out.get();
    named_[id] = std::move(out);
    return r;
}

void fillMaterialConstants(const scene::Material& m, float alphaRef, MaterialConstants& out) {
    out = MaterialConstants{};
    for (size_t i = 0; i < m.constsA.size() && i < 63; ++i)
        for (size_t k = 0; k < 4; ++k) out.vs[i][k] = m.constsA[i][k];
    for (size_t i = 0; i < m.constsB.size() && i < 63; ++i)
        for (size_t k = 0; k < 4; ++k) out.ps[i][k] = m.constsB[i][k];
    out.ps[63][0] = alphaRef;
    out.vs[63][0] = -1.0f;
}

LightIn lightIn(const venue::Light& l, const venue::LightState& s) {
    LightIn li;
    li.type = l.type == venue::LightType::Ambient ? LightIn::Ambient : l.type == venue::LightType::Directional ? LightIn::Directional
              : l.type == venue::LightType::Point ? LightIn::Point : l.type == venue::LightType::Prt ? LightIn::Prt : LightIn::Spot;
    for (int k = 0; k < 4; ++k) li.prt[k] = {l.prt[k][0], l.prt[k][1], l.prt[k][2]};
    li.pos = {l.pos[0], l.pos[1], l.pos[2]};
    li.dir = {l.dir[0], l.dir[1], l.dir[2]};
    li.color = {s.color[0], s.color[1], s.color[2]};
    li.intensity = s.intensity, li.specular = s.specular, li.shadow = s.shadow;
    if (li.type == LightIn::Point || li.type == LightIn::Spot) {
        // Linear in the squared distance between attenstart and attenend:
        // end^2 rounded to float, then start^2 subtracted with one rounding
        // (fused), so start == end leaves the rounding residual (possibly
        // negative: such a light lights nothing) (lighting_r2_answers 1.3).
        const float e2 = l.attenEnd * l.attenEnd;
        li.attA = e2;
        li.attB = 1.0f / (std::fmaf(-l.attenStart, l.attenStart, e2) + 0.0001f);
    }
    li.name = l.name;
    li.dynamic = l.dynamic, li.shadowLight = l.shadowLight;
    li.boxCenter = {l.boxCenter[0], l.boxCenter[1], l.boxCenter[2]};
    li.boxHalf = {l.boxHalf[0], l.boxHalf[1], l.boxHalf[2]};
    return li;
}

bool groupLights(uint32_t lightGroup, uint32_t objectGroup) {
    static const uint32_t kDefault = qbkey::key("defaultgroup"), kBand = qbkey::key("band"), kAlt = qbkey::key("alt_band");
    if (!lightGroup) lightGroup = kDefault;
    if (!objectGroup) objectGroup = kDefault;
    return lightGroup == objectGroup || lightGroup == kDefault || (lightGroup == kBand && objectGroup == kAlt);
}

namespace {
thread_local uint32_t tKeyLight = 0;
}

uint32_t lastKeyLight() { return tKeyLight; }

void lightObject(const LightIn* lights, size_t count, const gfx::Vec3& p, ObjectConstants& out) {
    for (int r = kRegAmbient; r < kRegAmbient + 16; ++r) out.set(r, 0, 0, 0, 0);
    struct Cand {
        const LightIn* l;
        float scale, inten, att, score;
    };
    Cand cand[32];
    int n = 0;
    // The level lights in node order, then the dynamic ones (answers 1.3).
    for (int pass = 0; pass < 2; ++pass)
        for (size_t i = 0; i < count && n < 32; ++i) {
            const LightIn& l = lights[i];
            if (l.dynamic != (pass == 1)) continue;
            if (!l.dynamic && (std::fabs(p.x - l.boxCenter.x) > l.boxHalf.x || std::fabs(p.y - l.boxCenter.y) > l.boxHalf.y ||
                               std::fabs(p.z - l.boxCenter.z) > l.boxHalf.z))
                continue;
            const float a = l.groupScale;
            const float inten = l.intensity * a;
            const gfx::Vec3 d = l.pos - p;
            const float att = std::clamp((l.attA - (gfx::dot(d, d) + 0.0001f)) * l.attB, 0.0f, 1.0f);
            const float lum = l.color.x * 0.299f + l.color.y * 0.587f + l.color.z * 0.114f;
            cand[n++] = {&l, a, inten, att, lum * inten * (l.shadowLight ? 50000.0f : 1.0f) * att};
        }
    // An exchange sort: position i against every later j, swapped when j
    // scores strictly more; one "swapped" flag for the whole sort, checked
    // only after position 0 (answers 1.4).
    bool swapped = false;
    for (int i = 0; i + 1 < n; ++i) {
        for (int j = i + 1; j < n; ++j)
            if (cand[j].score > cand[i].score) std::swap(cand[i], cand[j]), swapped = true;
        if (i == 0 && !swapped) break;
    }
    gfx::Vec3 amb{}, sh[4]{};
    const Cand* slot[4] = {};
    int ndir = 0;
    auto addSh = [&](const gfx::Vec3& c, const gfx::Vec3& travel) {
        // 823DA668: SH0 += C x 4/17, SH1..3 += C x 8/17 x l (l = towards the light) [C].
        const gfx::Vec3 l = travel * -1.0f;
        sh[0] = sh[0] + c * (4.0f / 17.0f);
        sh[1] = sh[1] + c * (8.0f / 17.0f * l.x);
        sh[2] = sh[2] + c * (8.0f / 17.0f * l.y);
        sh[3] = sh[3] + c * (8.0f / 17.0f * l.z);
    };
    auto norm = [](const gfx::Vec3& v) {
        const float len = std::sqrt(gfx::dot(v, v));
        return len > 0 ? v * (1.0f / len) : gfx::Vec3{0, 0, 0};
    };
    for (int i = 0; i < n; ++i) {
        const Cand& c = cand[i];
        const LightIn& l = *c.l;
        switch (l.type) {
        case LightIn::Directional:
            if (ndir > 0) addSh(l.color * c.inten, norm(l.dir));
            if (ndir < 4) slot[ndir++] = &c;
            break;
        case LightIn::Point:
            if (ndir > 0) addSh(l.color * (c.inten * c.att), norm(p - l.pos));
            if (ndir < 4) slot[ndir++] = &c;
            break;
        case LightIn::Spot: {
            const float along = std::clamp(gfx::dot(p - l.pos, l.dir), 0.0f, 1.0f);
            addSh(l.color * (c.inten * along), norm(p - l.pos));
            break;
        }
        case LightIn::Ambient: amb = amb + l.color * c.inten; break;
        case LightIn::Prt:
            // 823DAFA8: SH0..3 += coeff0..3 x the candidate's intensity (no
            // colour, no slot; for objects whose record has the SH bit, as
            // the characters') [C].
            for (int k = 0; k < 4; ++k) sh[k] = sh[k] + l.prt[k] * c.inten;
            break;
        }
    }
    out.set(kRegAmbient, amb.x, amb.y, amb.z, 1);
    tKeyLight = ndir > 0 ? slot[0]->l->name : 0;
    for (int k = 0; k < ndir; ++k) {
        const LightIn& l = *slot[k]->l;
        const float a = slot[k]->scale;
        // Slots 0 and 1: a point light's direction from it to the object;
        // slots 2 and 3 always the light's own direction (as coded) [C 823DB168].
        const gfx::Vec3 dir = (k < 2 && l.type != LightIn::Directional) ? norm(p - l.pos) : l.dir;
        const gfx::Vec3 spec = l.color * (l.specular * a);
        if (k == 0) {
            const gfx::Vec3 col = l.color * (l.intensity * a);
            out.set(kRegDirLight0, dir.x, dir.y, dir.z, 0);
            out.set(kRegDirLight0 + 1, col.x, col.y, col.z, l.shadow);
            out.set(kRegDirLight0 + 2, spec.x, spec.y, spec.z, 0);
        } else {
            out.set(kRegDirLight0 + 1 + 2 * k, dir.x, dir.y, dir.z, 0);
            out.set(kRegDirLight0 + 2 + 2 * k, spec.x, spec.y, spec.z, 0);
        }
    }
    for (int k = 0; k < 4; ++k) out.set(kRegShLight0 + k, sh[k].x, sh[k].y, sh[k].z, 0);
}

const gfx::VertexLayout& vertexLayout() {
    static const gfx::VertexLayout l = [] {
        gfx::VertexLayout r;
        r.stride = sizeof(Vertex);
        const auto F = gfx::AttribType::Float;
        r.attribs[0] = {0, 3, F, uint16_t(offsetof(Vertex, pos))};
        r.attribs[1] = {1, 3, F, uint16_t(offsetof(Vertex, nrm))};
        r.attribs[2] = {2, 4, gfx::AttribType::UNorm8, uint16_t(offsetof(Vertex, col))};
        r.attribs[3] = {3, 2, F, uint16_t(offsetof(Vertex, uv))};
        r.attribs[4] = {5, 3, F, uint16_t(offsetof(Vertex, tan))};
        r.attribs[5] = {6, 2, F, uint16_t(offsetof(Vertex, uv) + 8)};
        r.attribs[6] = {7, 3, F, uint16_t(offsetof(Vertex, bin))};
        r.attribs[7] = {8, 2, F, uint16_t(offsetof(Vertex, uv) + 16)};
        r.attribs[8] = {9, 2, F, uint16_t(offsetof(Vertex, uv) + 24)};
        r.attribs[9] = {12, 3, F, uint16_t(offsetof(Vertex, pos2))};
        r.attribs[10] = {13, 2, F, uint16_t(offsetof(Vertex, uv) + 32)};
        r.attribs[11] = {14, 2, F, uint16_t(offsetof(Vertex, uv) + 40)};
        r.attribs[12] = {15, 2, F, uint16_t(offsetof(Vertex, uv) + 48)};
        return r;
    }();
    return l;
}

void materialState(uint32_t blendMode, uint32_t flags, gfx::PipelineState& out) {
    using F = gfx::BlendFactor;
    using O = gfx::BlendOp;
    // The Xenos blend control word per mode (colour: src bits 0-4, op 5-7, dst 8-12).
    static const uint32_t kControl[13] = {0x10001,   0x1060106, 0x1860186, 0x7060706, 0x6000600, 0x1080108, 0x10008,
                                          0x1010101, 0x10706,   0x10701,   0x10108,   0x10189,   0x1810181};
    const uint32_t w = blendMode < 13 ? kControl[blendMode] : kControl[0];
    auto factor = [](uint32_t f) {
        switch (f) {
        case 0: return F::Zero;
        case 1: return F::One;
        case 4: return F::SrcColor;
        case 5: return F::InvSrcColor;
        case 6: return F::SrcAlpha;
        case 7: return F::InvSrcAlpha;
        case 8: return F::DstColor;
        case 9: return F::InvDstColor;
        case 10: return F::DstAlpha;
        case 11: return F::InvDstAlpha;
        default: return F::One;
        }
    };
    const uint32_t src = w & 31, op = (w >> 5) & 7, dst = (w >> 8) & 31;
    out.blend = !(src == 1 && dst == 0 && op == 0);
    out.src = factor(src), out.dst = factor(dst);
    out.op = op == 1 ? O::Subtract : op == 4 ? O::ReverseSubtract : O::Add;
    out.depthWrite = (flags & 0x20) == 0;
    out.depthTest = true;
    out.depthFunc = (flags & 0x10) ? gfx::CompareFunc::Always : gfx::CompareFunc::LessEqual;
}

}  // namespace gh3shader
