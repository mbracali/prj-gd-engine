// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// One frame of gd00: the render targets and the pass chain.
//
//   background layer (half res) -> bokeh blur -> scene: background + UI layer
//   -> bloom / anamorphic streaks (quarter res) -> post (grain, vignette,
//   chromatic, sepia, cinematic, FXAA) -> overlay layer (FPS counter, never
//   graded) -> present.
#include <functional>
#include <string>

#include "render/gfx.h"

namespace gd00 {

struct PostParams {
    float time = 0;
    float grain = 0;      // 0..1
    float vignette = 0.8f;
    float chroma = 0;     // 0..1
    float bloom = 0;      // 0..1
    float streaks = 0;    // 0..1
    float sepia = 0;      // 0..1
    bool cinematic = false;
    bool fxaa = false;
    int bokehLevel = 0;   // 0..4: blur passes over the background layer
};

class Frame {
public:
    bool init(rd::Device* device, Gfx* gfx, std::string& error);
    void shutdown();
    // The internal resolution (before SSAA) and the SSAA factor (1 or 2).
    void configure(int internalH, int ssaa);
    // Draws one frame and presents it.
    void render(const PostParams& p, const std::function<void(Gfx&)>& background,
                const std::function<void(Gfx&)>& ui, const std::function<void(Gfx&)>& overlay);
    // Saves the next frame as a PNG (dev aid --shot); true once written.
    void requestShot(const std::string& path) { shotPath_ = path; shotWritten_ = false; }
    bool shotWritten() const { return shotWritten_; }
    int sceneW() const { return sceneW_; }
    int sceneH() const { return sceneH_; }

private:
    struct Target {
        rd::Texture tex;
        int w = 0, h = 0;
    };
    Target makeTarget(int w, int h, const char* label);
    void freeTarget(Target& t);
    void ensureTargets();
    void fullscreen(rd::Pipeline pipe, const Target& dst, bool clear, const void* uniforms, size_t uniformSize,
                    const rd::TextureBinding* tex, int texCount);
    void blur(Target& a, Target& b, float stepX, float stepY);

    rd::Device* dev_ = nullptr;
    Gfx* gfx_ = nullptr;
    rd::Shader blurSh_, brightSh_, copySh_, postSh_;
    rd::Pipeline blurPipe_, brightPipe_, copyPipe_, copyAddPipe_, postPipe_;
    rd::Sampler clampLinear_;
    int internalH_ = 1080, ssaa_ = 1;
    int sceneW_ = 0, sceneH_ = 0, winW_ = 0, winH_ = 0;
    std::string shotPath_;
    bool shotWritten_ = false;
    Target scene_, final_, bgA_, bgB_, bloomA_, bloomB_, streak_;
};

}  // namespace gd00
