// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// gd00's immediate-mode drawing on gd-engine-core's render Device.
//
// The CANVAS: every UI coordinate is in canvas units, x right, y down. The
// canvas is always 1080 units tall; its width follows the window's aspect
// (1920 at 16:9, 1728 at 16:10). Lay out with Gfx::canvasW() / canvasH():
// anchor right-side widgets to canvasW().
//
// Drawing happens between beginLayer() and endLayer() (the App opens the
// layers: background, UI, overlay; see render/frame.h). Draw calls batch
// quads; the batch flushes when the texture or the transform changes.
// Textures can only be created / updated OUTSIDE a layer (in update()).
#include <cstdint>
#include <string>
#include <vector>

#include "core/math.h"
#include "gd/core/render/device.h"

namespace gd00 {

namespace rd = gd::core::render;

// A texture the game owns (image files, covers, the font atlases).
struct Image {
    rd::Texture tex;
    int w = 0, h = 0;
    bool valid() const { return tex.id != 0; }
};

class Gfx {
public:
    static constexpr float kCanvasH = 1080.f;

    bool init(rd::Device* device, std::string& error);
    void shutdown();
    rd::Device* device() const { return device_; }

    // Called by the frame code with the size of the target being drawn.
    void setTargetSize(int w, int h);
    float canvasW() const { return canvasW_; }
    float canvasH() const { return kCanvasH; }
    // Target pixels per canvas unit.
    float pixelScale() const { return pixelScale_; }

    // ---- layers (frame code only) -------------------------------------------
    void beginLayer(rd::Texture target, rd::Format format, bool clear, Color clearColor = {0, 0, 0, 1});
    void endLayer();

    // ---- state ----------------------------------------------------------------
    // A canvas-space transform applied to what follows (e.g. tiltTransform for
    // the 3D menu). Identity by default; reset at every layer.
    void setTransform(const Mat4& canvasToCanvas);
    void resetTransform() { setTransform(Mat4::identity()); }
    const Mat4& transform() const { return xform_; }
    // Clip to a canvas rectangle (axis aligned, untransformed); nested clips intersect.
    void pushClip(float x, float y, float w, float h);
    void popClip();
    // Additive blending for what follows (glows, light); off by default.
    void setAdditive(bool on);

    // ---- primitives (canvas units) -------------------------------------------
    void rect(float x, float y, float w, float h, Color c);
    // Vertical gradient.
    void rectGradient(float x, float y, float w, float h, Color top, Color bottom);
    // Horizontal gradient.
    void rectGradientH(float x, float y, float w, float h, Color left, Color right);
    void roundRect(float x, float y, float w, float h, float radius, Color c);
    // A soft glow / drop shadow around (x, y, w, h): fades over `spread` units
    // outside; `inside` (0..1) is how much of it shows under the box itself.
    void glow(float x, float y, float w, float h, float radius, float spread, Color c, float inside = 0.f);
    // A rounded outline of `thickness` units.
    void roundRectOutline(float x, float y, float w, float h, float radius, float thickness, Color c);
    void line(float x0, float y0, float x1, float y1, float thickness, Color c);
    void image(const Image& img, float x, float y, float w, float h, Color tint = {},
               float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1);
    // An image with a sepia / desaturate amount (0..1): album covers.
    void imageSepia(const Image& img, float x, float y, float w, float h, float sepia, Color tint = {});
    // Low level: one quad, corners in order top-left, top-right, bottom-right,
    // bottom-left, with its texture and kind parameters (see shaders.cpp).
    struct Vertex {
        float x, y, z, u, v;
        uint32_t rgba;
        float p0[4];
        float p1[4];
    };
    void quad(rd::Texture tex, const Vertex v[4]);

    // ---- resources ------------------------------------------------------------
    Image createImage(int w, int h, const void* rgba8, bool mipmaps = true);
    Image createImageR8(int w, int h, const void* r8);
    void updateImageR8(const Image& img, int x, int y, int w, int h, const void* r8);
    void destroyImage(Image& img);
    // Decodes a PNG / JPEG / BMP / TGA file (stb); empty Image on failure.
    Image loadImage(const std::string& path, std::string* error = nullptr);
    Image loadImageMemory(const void* data, size_t size, std::string* error = nullptr);
    rd::Texture white() const { return white_; }
    rd::Sampler linearSampler() const { return linear_; }

    // Pipelines exist per target format; the frame code asks for them.
    rd::Shader spriteShader() const { return sprite_; }
    static uint32_t pack(Color c);

private:
    void flush();
    rd::Pipeline pipelineFor(rd::Format format, bool additive);
    void applyScissor();

    rd::Device* device_ = nullptr;
    rd::Shader sprite_;
    rd::Texture white_;
    rd::Sampler linear_;
    struct PipeKey {
        rd::Format format;
        bool additive;
        rd::Pipeline pipe;
    };
    std::vector<PipeKey> pipes_;

    std::vector<Vertex> verts_;
    rd::Texture batchTex_;
    Mat4 xform_;
    Mat4 proj_;
    bool additive_ = false;
    bool inLayer_ = false;
    rd::Format layerFormat_ = rd::Format::RGBA8;
    int targetW_ = 1920, targetH_ = 1080;
    float canvasW_ = 1920.f, pixelScale_ = 1.f;
    struct ClipRect {
        float x, y, w, h;
    };
    std::vector<ClipRect> clips_;
};

}  // namespace gd00
