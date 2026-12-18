// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/gfx.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <cstring>
#include <memory>

#include "gd/core/image/decoder.h"
#include "gd00_spirv.h"
#include "render/shaders.h"

namespace gd00 {

namespace {

constexpr float kKindTex = 0, kKindRound = 1, kKindGlow = 2, kKindSepia = 4;

gd::core::image::Decoder* decoder() {
    static std::unique_ptr<gd::core::image::Decoder> d = gd::core::image::createDecoder("stb");
    return d.get();
}

}  // namespace

uint32_t Gfx::pack(Color c) {
    auto b = [](float v) { return uint32_t(clampf(v, 0, 1) * 255.f + 0.5f); };
    return b(c.r) | (b(c.g) << 8) | (b(c.b) << 16) | (b(c.a) << 24);
}

bool Gfx::init(rd::Device* device, std::string& error) {
    device_ = device;
    rd::ShaderDesc sd;
    sd.name = "gd00_sprite";
    sd.glslVertex = shaders::kSpriteVs;
    sd.glslFragment = shaders::kSpriteFs;
    sd.spirv(kSpriteVsSpirv, kSpriteFsSpirv);
    sd.uniformBlocks[0] = "Draw";
    sd.uniformStages[0] = rd::kVertexStage;
    sd.samplers[0] = "uTex";
    sprite_ = device_->createShader(sd);
    if (!sprite_) {
        error = "sprite shader: " + device_->lastError();
        return false;
    }
    const uint32_t px = 0xffffffffu;
    Image w = createImage(1, 1, &px, false);
    white_ = w.tex;
    rd::SamplerDesc s;
    s.wrapU = s.wrapV = s.wrapW = rd::Wrap::ClampToEdge;
    s.maxAnisotropy = 4;
    linear_ = device_->createSampler(s);
    verts_.reserve(6 * 4096);
    return true;
}

void Gfx::shutdown() {
    if (!device_) return;
    for (auto& p : pipes_) device_->destroyPipeline(p.pipe);
    pipes_.clear();
    if (white_) device_->destroyTexture(white_);
    if (sprite_) device_->destroyShader(sprite_);
    white_ = {};
    sprite_ = {};
    device_ = nullptr;
}

void Gfx::setTargetSize(int w, int h) {
    targetW_ = w > 0 ? w : 1;
    targetH_ = h > 0 ? h : 1;
    canvasW_ = kCanvasH * float(targetW_) / float(targetH_);
    pixelScale_ = float(targetH_) / kCanvasH;
    proj_ = Mat4::ortho(canvasW_, kCanvasH);
}

rd::Pipeline Gfx::pipelineFor(rd::Format format, bool additive) {
    for (auto& p : pipes_)
        if (p.format == format && p.additive == additive) return p.pipe;
    rd::PipelineDesc pd;
    pd.shader = sprite_;
    pd.layout.bufferCount = 1;
    pd.layout.buffers[0].stride = sizeof(Vertex);
    auto attr = [&](uint8_t loc, rd::VertexFormat f, uint32_t off) {
        auto& a = pd.layout.attributes[pd.layout.attributeCount++];
        a.location = loc, a.buffer = 0, a.format = f, a.offset = off;
    };
    attr(0, rd::VertexFormat::Float3, offsetof(Vertex, x));
    attr(1, rd::VertexFormat::Float2, offsetof(Vertex, u));
    attr(2, rd::VertexFormat::UByte4Norm, offsetof(Vertex, rgba));
    attr(3, rd::VertexFormat::Float4, offsetof(Vertex, p0));
    attr(4, rd::VertexFormat::Float4, offsetof(Vertex, p1));
    pd.primitive = rd::Primitive::Triangles;
    auto& b = pd.blend[0];
    b.enable = true;
    b.srcColor = rd::BlendFactor::SrcAlpha;
    b.dstColor = additive ? rd::BlendFactor::One : rd::BlendFactor::OneMinusSrcAlpha;
    b.srcAlpha = rd::BlendFactor::One;
    b.dstAlpha = rd::BlendFactor::OneMinusSrcAlpha;
    pd.colorFormats[0] = format;
    pd.colorCount = 1;
    pd.label = additive ? "gd00_sprite_add" : "gd00_sprite";
    rd::Pipeline pipe = device_->createPipeline(pd);
    if (!pipe) SDL_Log("gd00: sprite pipeline failed: %s", device_->lastError().c_str());
    pipes_.push_back({format, additive, pipe});
    return pipe;
}

void Gfx::beginLayer(rd::Texture target, rd::Format format, bool clear, Color clearColor) {
    rd::PassDesc pass;
    pass.colorCount = 1;
    pass.colors[0].texture = target;
    pass.colors[0].load = clear ? rd::LoadOp::Clear : rd::LoadOp::Load;
    pass.colors[0].clear[0] = clearColor.r, pass.colors[0].clear[1] = clearColor.g;
    pass.colors[0].clear[2] = clearColor.b, pass.colors[0].clear[3] = clearColor.a;
    pass.label = "gd00_layer";
    device_->beginPass(pass);
    inLayer_ = true;
    layerFormat_ = format;
    xform_ = Mat4::identity();
    additive_ = false;
    clips_.clear();
    batchTex_ = {};
    verts_.clear();
}

void Gfx::endLayer() {
    flush();
    device_->endPass();
    inLayer_ = false;
}

void Gfx::setTransform(const Mat4& t) {
    flush();
    xform_ = t;
}

void Gfx::setAdditive(bool on) {
    if (on == additive_) return;
    flush();
    additive_ = on;
}

void Gfx::pushClip(float x, float y, float w, float h) {
    flush();
    if (!clips_.empty()) {
        const ClipRect& p = clips_.back();
        float x1 = std::min(x + w, p.x + p.w), y1 = std::min(y + h, p.y + p.h);
        x = std::max(x, p.x), y = std::max(y, p.y);
        w = std::max(0.f, x1 - x), h = std::max(0.f, y1 - y);
    }
    clips_.push_back({x, y, w, h});
}

void Gfx::popClip() {
    flush();
    if (!clips_.empty()) clips_.pop_back();
}

void Gfx::applyScissor() {
    rd::Rect r{0, 0, targetW_, targetH_};
    if (!clips_.empty()) {
        const ClipRect& c = clips_.back();
        r.x = int(std::floor(c.x * pixelScale_));
        r.y = int(std::floor(c.y * pixelScale_));
        r.w = std::max(0, int(std::ceil((c.x + c.w) * pixelScale_)) - r.x);
        r.h = std::max(0, int(std::ceil((c.y + c.h) * pixelScale_)) - r.y);
        r.x = std::max(0, r.x), r.y = std::max(0, r.y);
    }
    device_->setScissor(r);
}

void Gfx::flush() {
    if (verts_.empty() || !inLayer_) {
        verts_.clear();
        return;
    }
    rd::Pipeline pipe = pipelineFor(layerFormat_, additive_);
    if (pipe) {
        struct {
            Mat4 mvp;
            float params[4];
        } u{proj_ * xform_, {canvasW_, kCanvasH, 0, 0}};
        rd::BufferRange vb = device_->allocTransient(rd::kVertexBuffer, verts_.data(), verts_.size() * sizeof(Vertex));
        device_->bindPipeline(pipe);
        applyScissor();
        device_->pushUniforms(0, &u, sizeof u);
        rd::TextureBinding tb{batchTex_ ? batchTex_ : white_, linear_};
        device_->bindTextures(0, &tb, 1);
        device_->bindVertexBuffers(0, &vb, 1);
        device_->draw(uint32_t(verts_.size()));
    }
    verts_.clear();
}

void Gfx::quad(rd::Texture tex, const Vertex v[4]) {
    if (!inLayer_) return;
    rd::Texture t = tex ? tex : white_;
    if (t != batchTex_) {
        flush();
        batchTex_ = t;
    }
    verts_.push_back(v[0]);
    verts_.push_back(v[1]);
    verts_.push_back(v[2]);
    verts_.push_back(v[0]);
    verts_.push_back(v[2]);
    verts_.push_back(v[3]);
}

namespace {
Gfx::Vertex vtx(float x, float y, float u, float v, uint32_t c, const float p0[4], const float p1[4]) {
    Gfx::Vertex o{x, y, 0, u, v, c, {p0[0], p0[1], p0[2], p0[3]}, {p1[0], p1[1], p1[2], p1[3]}};
    return o;
}
}  // namespace

void Gfx::rect(float x, float y, float w, float h, Color c) { rectGradient(x, y, w, h, c, c); }

void Gfx::rectGradient(float x, float y, float w, float h, Color top, Color bottom) {
    const float p0[4] = {kKindTex, 0, 0, 0}, p1[4] = {0, 0, 0, 0};
    uint32_t a = pack(top), b = pack(bottom);
    Vertex v[4] = {vtx(x, y, 0, 0, a, p0, p1), vtx(x + w, y, 1, 0, a, p0, p1), vtx(x + w, y + h, 1, 1, b, p0, p1),
                   vtx(x, y + h, 0, 1, b, p0, p1)};
    quad(white_, v);
}

void Gfx::rectGradientH(float x, float y, float w, float h, Color left, Color right) {
    const float p0[4] = {kKindTex, 0, 0, 0}, p1[4] = {0, 0, 0, 0};
    uint32_t a = pack(left), b = pack(right);
    Vertex v[4] = {vtx(x, y, 0, 0, a, p0, p1), vtx(x + w, y, 1, 0, b, p0, p1), vtx(x + w, y + h, 1, 1, b, p0, p1),
                   vtx(x, y + h, 0, 1, a, p0, p1)};
    quad(white_, v);
}

void Gfx::roundRect(float x, float y, float w, float h, float radius, Color c) {
    float hw = w * 0.5f, hh = h * 0.5f;
    radius = std::min(radius, std::min(hw, hh));
    const float p0[4] = {kKindRound, hw, hh, radius}, p1[4] = {0, 0, 0, 0};
    uint32_t k = pack(c);
    // 1 unit of padding so the anti-aliased edge is not cut.
    float pad = 1.5f;
    Vertex v[4] = {vtx(x - pad, y - pad, -hw - pad, -hh - pad, k, p0, p1),
                   vtx(x + w + pad, y - pad, hw + pad, -hh - pad, k, p0, p1),
                   vtx(x + w + pad, y + h + pad, hw + pad, hh + pad, k, p0, p1),
                   vtx(x - pad, y + h + pad, -hw - pad, hh + pad, k, p0, p1)};
    quad(white_, v);
}

void Gfx::glow(float x, float y, float w, float h, float radius, float spread, Color c, float inside) {
    float hw = w * 0.5f, hh = h * 0.5f;
    radius = std::min(radius, std::min(hw, hh));
    const float p0[4] = {kKindGlow, hw, hh, radius}, p1[4] = {spread, inside, 0, 0};
    uint32_t k = pack(c);
    float e = spread;
    Vertex v[4] = {vtx(x - e, y - e, -hw - e, -hh - e, k, p0, p1), vtx(x + w + e, y - e, hw + e, -hh - e, k, p0, p1),
                   vtx(x + w + e, y + h + e, hw + e, hh + e, k, p0, p1), vtx(x - e, y + h + e, -hw - e, hh + e, k, p0, p1)};
    quad(white_, v);
}

void Gfx::roundRectOutline(float x, float y, float w, float h, float radius, float t, Color c) {
    // Four bars plus rounded corners approximated by the SDF trick: draw the
    // outer box and punch nothing; for UI frames thin bars read fine.
    if (radius <= 0.5f) {
        rect(x, y, w, t, c);
        rect(x, y + h - t, w, t, c);
        rect(x, y + t, t, h - 2 * t, c);
        rect(x + w - t, y + t, t, h - 2 * t, c);
        return;
    }
    rect(x + radius, y, w - 2 * radius, t, c);
    rect(x + radius, y + h - t, w - 2 * radius, t, c);
    rect(x, y + radius, t, h - 2 * radius, c);
    rect(x + w - t, y + radius, t, h - 2 * radius, c);
    // corners: small arcs from line segments
    const int seg = 6;
    struct Corner {
        float cx, cy, a0;
    } corners[4] = {{x + radius, y + radius, kPi},
                    {x + w - radius, y + radius, 1.5f * kPi},
                    {x + w - radius, y + h - radius, 0},
                    {x + radius, y + h - radius, 0.5f * kPi}};
    float r = radius - t * 0.5f;
    for (auto& cn : corners)
        for (int i = 0; i < seg; ++i) {
            float a = cn.a0 + (kPi * 0.5f) * float(i) / seg, b = cn.a0 + (kPi * 0.5f) * float(i + 1) / seg;
            line(cn.cx + std::cos(a) * r, cn.cy + std::sin(a) * r, cn.cx + std::cos(b) * r, cn.cy + std::sin(b) * r, t, c);
        }
}

void Gfx::line(float x0, float y0, float x1, float y1, float t, Color c) {
    float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-4f) return;
    float nx = -dy / len * t * 0.5f, ny = dx / len * t * 0.5f;
    const float p0[4] = {kKindTex, 0, 0, 0}, p1[4] = {0, 0, 0, 0};
    uint32_t k = pack(c);
    Vertex v[4] = {vtx(x0 + nx, y0 + ny, 0, 0, k, p0, p1), vtx(x1 + nx, y1 + ny, 1, 0, k, p0, p1),
                   vtx(x1 - nx, y1 - ny, 1, 1, k, p0, p1), vtx(x0 - nx, y0 - ny, 0, 1, k, p0, p1)};
    quad(white_, v);
}

void Gfx::image(const Image& img, float x, float y, float w, float h, Color tint, float u0, float v0, float u1, float v1) {
    if (!img.valid()) return;
    const float p0[4] = {kKindTex, 0, 0, 0}, p1[4] = {0, 0, 0, 0};
    uint32_t k = pack(tint);
    Vertex v[4] = {vtx(x, y, u0, v0, k, p0, p1), vtx(x + w, y, u1, v0, k, p0, p1), vtx(x + w, y + h, u1, v1, k, p0, p1),
                   vtx(x, y + h, u0, v1, k, p0, p1)};
    quad(img.tex, v);
}

void Gfx::imageSepia(const Image& img, float x, float y, float w, float h, float sepia, Color tint) {
    if (!img.valid()) return;
    const float p0[4] = {kKindSepia, 0, 0, 0}, p1[4] = {0, sepia, 0, 0};
    uint32_t k = pack(tint);
    Vertex v[4] = {vtx(x, y, 0, 0, k, p0, p1), vtx(x + w, y, 1, 0, k, p0, p1), vtx(x + w, y + h, 1, 1, k, p0, p1),
                   vtx(x, y + h, 0, 1, k, p0, p1)};
    quad(img.tex, v);
}

// ---- resources -----------------------------------------------------------------

Image Gfx::createImage(int w, int h, const void* rgba8, bool mipmaps) {
    Image img;
    rd::TextureDesc d;
    d.format = rd::Format::RGBA8;
    d.width = w, d.height = h;
    d.mips = mipmaps ? 0 : 1;
    d.usage = rd::kSampledTexture;
    d.label = "gd00_image";
    img.tex = device_->createTexture(d);
    if (!img.tex) return {};
    img.w = w, img.h = h;
    device_->updateTexture({img.tex, 0, 0, 0, 0}, w, h, rgba8);
    if (mipmaps) device_->generateMipmaps(img.tex);
    return img;
}

Image Gfx::createImageR8(int w, int h, const void* r8) {
    Image img;
    rd::TextureDesc d;
    d.format = rd::Format::R8;
    d.width = w, d.height = h;
    d.mips = 1;
    d.usage = rd::kSampledTexture;
    d.label = "gd00_atlas";
    img.tex = device_->createTexture(d);
    if (!img.tex) return {};
    img.w = w, img.h = h;
    if (r8) device_->updateTexture({img.tex, 0, 0, 0, 0}, w, h, r8);
    return img;
}

void Gfx::updateImageR8(const Image& img, int x, int y, int w, int h, const void* r8) {
    if (!img.valid() || w <= 0 || h <= 0) return;
    device_->updateTexture({img.tex, 0, 0, x, y}, w, h, r8);
}

void Gfx::destroyImage(Image& img) {
    if (img.tex && device_) device_->destroyTexture(img.tex);
    img = {};
}

Image Gfx::loadImageMemory(const void* data, size_t size, std::string* error) {
    gd::core::image::Image out;
    std::string err;
    if (!decoder() || !decoder()->decode(data, size, out, err) || out.empty() ||
        out.format != gd::core::image::PixelFormat::RGBA8) {
        if (error) *error = err.empty() ? "decode failed" : err;
        return {};
    }
    return createImage(out.width, out.height, out.pixels.data(), true);
}

Image Gfx::loadImage(const std::string& path, std::string* error) {
    size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);
    if (!data) {
        if (error) *error = std::string("cannot read ") + path;
        return {};
    }
    Image img = loadImageMemory(data, size, error);
    SDL_free(data);
    return img;
}

}  // namespace gd00
