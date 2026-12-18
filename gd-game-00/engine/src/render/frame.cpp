// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/frame.h"

#include <SDL3/SDL.h>

#include <algorithm>

#include "gd/core/image/decoder.h"
#include "gd00_spirv.h"
#include "render/shaders.h"

namespace gd00 {

namespace {
constexpr rd::Format kFmt = rd::Format::RGBA8;
}

bool Frame::init(rd::Device* device, Gfx* gfx, std::string& error) {
    dev_ = device;
    gfx_ = gfx;
    auto shader = [&](const char* name, const char* vs, const char* fs, const char* block, const uint32_t* svs,
                      size_t svsBytes, const uint32_t* sfs, size_t sfsBytes, const char* s0, const char* s1) {
        rd::ShaderDesc d;
        d.name = name;
        d.glslVertex = vs, d.glslFragment = fs;
        d.spirvVertex = svs, d.spirvVertexBytes = svsBytes;
        d.spirvFragment = sfs, d.spirvFragmentBytes = sfsBytes;
        d.uniformBlocks[0] = block;
        d.uniformStages[0] = rd::kFragmentStage;
        d.samplers[0] = s0;
        if (s1) d.samplers[1] = s1;
        return dev_->createShader(d);
    };
    blurSh_ = shader("gd00_blur", shaders::kBlurVs, shaders::kBlurFs, "Blur", kBlurVsSpirv, sizeof kBlurVsSpirv,
                     kBlurFsSpirv, sizeof kBlurFsSpirv, "uSrc", nullptr);
    brightSh_ = shader("gd00_bright", shaders::kBrightVs, shaders::kBrightFs, "Bright", kBrightVsSpirv,
                       sizeof kBrightVsSpirv, kBrightFsSpirv, sizeof kBrightFsSpirv, "uSrc", nullptr);
    copySh_ = shader("gd00_copy", shaders::kCopyVs, shaders::kCopyFs, "Copy", kCopyVsSpirv, sizeof kCopyVsSpirv,
                     kCopyFsSpirv, sizeof kCopyFsSpirv, "uSrc", nullptr);
    postSh_ = shader("gd00_post", shaders::kPostVs, shaders::kPostFs, "Post", kPostVsSpirv, sizeof kPostVsSpirv,
                     kPostFsSpirv, sizeof kPostFsSpirv, "uScene", "uBloom");
    if (!blurSh_ || !brightSh_ || !copySh_ || !postSh_) {
        error = "post shaders: " + dev_->lastError();
        return false;
    }
    auto pipeline = [&](rd::Shader sh, int blend, const char* label) {
        rd::PipelineDesc pd;
        pd.shader = sh;
        pd.primitive = rd::Primitive::Triangles;
        pd.colorFormats[0] = kFmt;
        pd.colorCount = 1;
        pd.label = label;
        if (blend == 1) {  // alpha
            pd.blend[0].enable = true;
            pd.blend[0].srcColor = rd::BlendFactor::SrcAlpha;
            pd.blend[0].dstColor = rd::BlendFactor::OneMinusSrcAlpha;
        } else if (blend == 2) {  // additive
            pd.blend[0].enable = true;
            pd.blend[0].srcColor = rd::BlendFactor::One;
            pd.blend[0].dstColor = rd::BlendFactor::One;
            pd.blend[0].srcAlpha = rd::BlendFactor::Zero;
            pd.blend[0].dstAlpha = rd::BlendFactor::One;
        }
        return dev_->createPipeline(pd);
    };
    blurPipe_ = pipeline(blurSh_, 0, "gd00_blur");
    brightPipe_ = pipeline(brightSh_, 0, "gd00_bright");
    copyPipe_ = pipeline(copySh_, 0, "gd00_copy");
    copyAddPipe_ = pipeline(copySh_, 2, "gd00_copy_add");
    postPipe_ = pipeline(postSh_, 0, "gd00_post");
    if (!blurPipe_ || !brightPipe_ || !copyPipe_ || !copyAddPipe_ || !postPipe_) {
        error = "post pipelines: " + dev_->lastError();
        return false;
    }
    rd::SamplerDesc s;
    s.mipFilter = rd::MipFilter::None;
    s.wrapU = s.wrapV = s.wrapW = rd::Wrap::ClampToEdge;
    clampLinear_ = dev_->createSampler(s);
    return true;
}

void Frame::shutdown() {
    if (!dev_) return;
    for (Target* t : {&scene_, &final_, &bgA_, &bgB_, &bloomA_, &bloomB_, &streak_}) freeTarget(*t);
    for (rd::Pipeline p : {blurPipe_, brightPipe_, copyPipe_, copyAddPipe_, postPipe_})
        if (p) dev_->destroyPipeline(p);
    for (rd::Shader s : {blurSh_, brightSh_, copySh_, postSh_})
        if (s) dev_->destroyShader(s);
    dev_ = nullptr;
}

void Frame::configure(int internalH, int ssaa) {
    internalH_ = std::max(240, internalH);
    ssaa_ = std::clamp(ssaa, 1, 2);
    winW_ = 0;  // force ensureTargets to rebuild
}

Frame::Target Frame::makeTarget(int w, int h, const char* label) {
    Target t;
    rd::TextureDesc d;
    d.format = kFmt;
    d.width = std::max(1, w), d.height = std::max(1, h);
    d.usage = rd::kSampledTexture | rd::kColorTarget;
    d.label = label;
    t.tex = dev_->createTexture(d);
    t.w = d.width, t.h = d.height;
    return t;
}

void Frame::freeTarget(Target& t) {
    if (t.tex) dev_->destroyTexture(t.tex);
    t = {};
}

void Frame::ensureTargets() {
    int ww = 0, wh = 0;
    dev_->drawableSize(ww, wh);
    if (ww <= 0 || wh <= 0) ww = 1280, wh = 720;
    if (ww == winW_ && wh == winH_ && scene_.tex) return;
    winW_ = ww, winH_ = wh;
    // Internal resolution keeps the window's aspect; SSAA doubles it within the GPU's limit.
    int maxTex = std::max(2048, dev_->caps().maxTextureSize);
    int h = internalH_ * ssaa_;
    int w = int(float(h) * float(ww) / float(wh) + 0.5f);
    if (w > maxTex) {
        h = int(float(h) * float(maxTex) / float(w));
        w = maxTex;
    }
    for (Target* t : {&scene_, &final_, &bgA_, &bgB_, &bloomA_, &bloomB_, &streak_}) freeTarget(*t);
    sceneW_ = w, sceneH_ = h;
    scene_ = makeTarget(w, h, "gd00_scene");
    int fw = w / ssaa_, fh = h / ssaa_;
    final_ = makeTarget(fw, fh, "gd00_final");
    bgA_ = makeTarget(w / 2, h / 2, "gd00_bg_a");
    bgB_ = makeTarget(w / 2, h / 2, "gd00_bg_b");
    bloomA_ = makeTarget(fw / 4, fh / 4, "gd00_bloom_a");
    bloomB_ = makeTarget(fw / 4, fh / 4, "gd00_bloom_b");
    streak_ = makeTarget(fw / 4, fh / 4, "gd00_streak");
}

void Frame::fullscreen(rd::Pipeline pipe, const Target& dst, bool clear, const void* u, size_t us,
                       const rd::TextureBinding* tex, int texCount) {
    rd::PassDesc pass;
    pass.colorCount = 1;
    pass.colors[0].texture = dst.tex;
    pass.colors[0].load = clear ? rd::LoadOp::Clear : rd::LoadOp::Load;
    pass.label = "gd00_fullscreen";
    dev_->beginPass(pass);
    dev_->bindPipeline(pipe);
    if (u) dev_->pushUniforms(0, u, us);
    dev_->bindTextures(0, tex, texCount);
    dev_->draw(3);
    dev_->endPass();
}

void Frame::blur(Target& a, Target& b, float sx, float sy) {
    float h[4] = {sx / float(a.w), 0, 0, 0};
    rd::TextureBinding ta{a.tex, clampLinear_};
    fullscreen(blurPipe_, b, true, h, sizeof h, &ta, 1);
    float v[4] = {0, sy / float(b.h), 0, 0};
    rd::TextureBinding tb{b.tex, clampLinear_};
    fullscreen(blurPipe_, a, true, v, sizeof v, &tb, 1);
}

void Frame::render(const PostParams& p, const std::function<void(Gfx&)>& background,
                   const std::function<void(Gfx&)>& ui, const std::function<void(Gfx&)>& overlay) {
    dev_->beginFrame();
    ensureTargets();

    // 1. background layer at half resolution, blurred by the bokeh level
    gfx_->setTargetSize(bgA_.w, bgA_.h);
    gfx_->beginLayer(bgA_.tex, kFmt, true, {0.035f, 0.032f, 0.03f, 1});
    if (background) background(*gfx_);
    gfx_->endLayer();
    for (int i = 0; i < p.bokehLevel; ++i) blur(bgA_, bgB_, 1.0f + float(i), 1.0f + float(i));

    // 2. scene: the background stretched under the UI
    float white[4] = {1, 1, 1, 1};
    rd::TextureBinding tbg{bgA_.tex, clampLinear_};
    fullscreen(copyPipe_, scene_, true, white, sizeof white, &tbg, 1);
    gfx_->setTargetSize(scene_.w, scene_.h);
    gfx_->beginLayer(scene_.tex, kFmt, false);
    if (ui) ui(*gfx_);
    gfx_->endLayer();

    // 3. bloom + anamorphic streaks (quarter of the final size)
    bool glowOn = p.bloom > 0 || p.streaks > 0;
    if (glowOn) {
        float thr[4] = {0.72f, 0.25f, 0, 0};
        rd::TextureBinding ts{scene_.tex, clampLinear_};
        fullscreen(brightPipe_, bloomA_, true, thr, sizeof thr, &ts, 1);
        if (p.streaks > 0) {
            rd::TextureBinding ta{bloomA_.tex, clampLinear_};
            float cp[4] = {1, 1, 1, 1};
            fullscreen(copyPipe_, streak_, true, cp, sizeof cp, &ta, 1);
            for (int i = 0; i < 3; ++i) {  // wide horizontal-only blurs
                float h[4] = {(2.0f + 4.0f * float(i)) / float(streak_.w), 0, 0, 0};
                rd::TextureBinding t1{streak_.tex, clampLinear_};
                fullscreen(blurPipe_, bloomB_, true, h, sizeof h, &t1, 1);
                rd::TextureBinding t2{bloomB_.tex, clampLinear_};
                fullscreen(blurPipe_, streak_, true, h, sizeof h, &t2, 1);
            }
        }
        blur(bloomA_, bloomB_, 1.0f, 1.0f);
        blur(bloomA_, bloomB_, 2.0f, 2.0f);
        if (p.streaks > 0) {
            float k = p.streaks * 0.45f;
            float tint[4] = {k * 1.0f, k * 0.75f, k * 0.55f, 1};  // warm streaks
            rd::TextureBinding t{streak_.tex, clampLinear_};
            fullscreen(copyAddPipe_, bloomA_, false, tint, sizeof tint, &t, 1);
        }
    }

    // 4. post into the final target
    struct {
        float res[4], a[4], b[4], c[4];
    } u{{float(final_.w), float(final_.h), 1.f / float(final_.w), 1.f / float(final_.h)},
        {p.time, p.grain * 0.11f, p.vignette, p.chroma},
        {glowOn ? p.bloom * 1.1f + p.streaks * 0.5f : 0.f, p.sepia, p.cinematic ? 1.f : 0.f, p.fxaa ? 1.f : 0.f},
        {0, 0, 0, 0}};
    rd::TextureBinding tp[2] = {{scene_.tex, clampLinear_}, {glowOn ? bloomA_.tex : scene_.tex, clampLinear_}};
    fullscreen(postPipe_, final_, true, &u, sizeof u, tp, 2);

    // 5. overlay, never graded (FPS counter, debug)
    gfx_->setTargetSize(final_.w, final_.h);
    gfx_->beginLayer(final_.tex, kFmt, false);
    if (overlay) overlay(*gfx_);
    gfx_->endLayer();

    if (!shotPath_.empty()) {
        rd::Readback rb = dev_->readTexture(final_.tex, {0, 0, final_.w, final_.h});
        gd::core::image::Image img;
        img.width = final_.w, img.height = final_.h;
        img.pixels.resize(size_t(final_.w) * final_.h * 4);
        std::vector<uint8_t> png;
        std::string err;
        auto enc = gd::core::image::createDecoder("stb");
        if (rb && dev_->readbackData(rb, img.pixels.data(), img.pixels.size()) && enc &&
            enc->encode(img, gd::core::image::FileFormat::PNG, png, err) &&
            SDL_SaveFile(shotPath_.c_str(), png.data(), png.size())) {
            SDL_Log("gd00: screenshot %s (%dx%d)", shotPath_.c_str(), final_.w, final_.h);
            shotWritten_ = true;
        } else {
            SDL_Log("gd00: screenshot failed: %s", err.c_str());
        }
        shotPath_.clear();
    }
    dev_->present(final_.tex, {0, 0, final_.w, final_.h}, rd::Filter::Linear);
    dev_->endFrame();
}

}  // namespace gd00
