// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// gfx::RenderDevice over gd::core::render::Device (render/core_backend.h):
// gd09's device interface on gd-engine-core's opengl3, sdl3 and vulkan
// backends (gd-engine-core/docs/render.md section 6e, "gd-game-09 on the
// core"), the only one since D71. "local" below is gd09's own OpenGL device
// it was written against (removed with D71, the reference for its pixels).
//
// How gd09's GL-shaped calls map onto the core's explicit ones:
// - Pictures are stored as local's are (GL style, row 0 at the bottom): every
//   vertex shader ends with gl_Position's y negated before the core's
//   gd_clip, so on opengl3 the core's own flip cancels it and the rasteriser
//   sees exactly local's coordinates (gd01's CoreRenderer does the same in
//   its MVPs). gd09's top-left viewports become y = height - y - h, the cull
//   winding is mirrored, the frame is presented flipped and readPixels flips
//   its rows, as local does.
// - Pipelines (gd09's DrawCall carries its whole state) are made on first
//   use and cached per program, state, vertex layout, primitive and target.
// - setTarget only notes the target; the pass begins at the first draw. A
//   clear of the whole target before any draw is the pass's load op, any
//   other clear a quad (local's glClear is scissored to the viewport).
// - Resource updates inside a pass end it (the next draw loads the target
//   again). Dynamic buffers (the canvas, particles, lights...) live in the
//   frame's transient memory instead: each updateBuffer is a new slice.
// - Uniform blocks are pushed per draw; stageUniforms keeps a copy for the
//   frame.
#include <gd/core/render/device.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "platform/paths.h"
#include "render/core_backend.h"
#include "render/device.h"
#include "render/spirv_compile.h"
#include "render/texture_codec.h"

namespace gfx {
namespace {

namespace core = gd::core::render;

// C52: handles carry a generation (bits 20..30) besides the slot (bits
// 0..19, 1-based), so a handle kept after its object was destroyed no
// longer names whatever later reused the slot. Before, a texture destroyed
// twice (or looked up stale) hit the next texture made in that slot: the
// practice space's Fender amp and its speaker cones drew with the white
// fallback in some runs (their textures freed through a stale handle).
// GD09_SLOTGEN_LEGACY=1: plain slot numbers, as before.
inline bool slotGenLegacy() {
    static const bool l = SDL_getenv("GD09_SLOTGEN_LEGACY") != nullptr;
    return l;
}
template <typename T>
class Slots {
public:
    static constexpr uint32_t kIndexBits = 20, kIndexMask = (1u << kIndexBits) - 1;
    uint32_t add(T v) {
        uint32_t i;
        if (!free_.empty()) {
            i = free_.back();
            free_.pop_back();
            items_[i] = std::move(v), used_[i] = true;
        } else {
            items_.push_back(std::move(v)), used_.push_back(true), gens_.push_back(0);
            i = uint32_t(items_.size() - 1);
        }
        if (slotGenLegacy()) return i + 1;
        return (i + 1) | ((gens_[i] & 0x7ffu) << kIndexBits);
    }
    T* get(uint32_t id) { return valid(id) ? &items_[(id & kIndexMask) - 1] : nullptr; }
    const T* get(uint32_t id) const { return valid(id) ? &items_[(id & kIndexMask) - 1] : nullptr; }
    // A handle whose slot is in use by a later object (its generation moved on).
    bool stale(uint32_t id) const {
        const uint32_t i = id & kIndexMask;
        return id && i && i <= items_.size() && !valid(id);
    }
    void remove(uint32_t id) {
        if (!get(id)) return;
        const uint32_t i = (id & kIndexMask) - 1;
        used_[i] = false;
        items_[i] = T{};
        ++gens_[i];
        free_.push_back(i);
    }
    template <typename F>
    void forEach(F f) {
        for (size_t i = 0; i < items_.size(); ++i)
            if (used_[i]) f(items_[i]);
    }

private:
    bool valid(uint32_t id) const {
        const uint32_t i = slotGenLegacy() ? id : (id & kIndexMask);
        if (!id || !i || i > items_.size() || !used_[i - 1]) return false;
        return slotGenLegacy() || (id >> kIndexBits) == (gens_[i - 1] & 0x7ffu);
    }
    std::vector<T> items_;
    std::vector<bool> used_;
    std::vector<uint32_t> gens_;
    std::vector<uint32_t> free_;
};

struct CTexture {
    core::Texture tex;
    int w = 0, h = 0;
    TexFormat format = TexFormat::RGBA8;
    bool cube = false, owned = true;
};
// A gd09 buffer: static ones are core buffers; dynamic ones are a CPU copy
// whose writes become slices of the frame's transient memory.
struct CBuffer {
    BufferKind kind = BufferKind::Vertex;
    bool dynamic = false;
    core::Buffer buf;  // static
    size_t size = 0;
    std::vector<uint8_t> shadow;  // dynamic
    struct Slice {
        size_t lo = 0, hi = 0;
        core::BufferRange range;
    };
    std::vector<Slice> slices;  // this frame's
    uint64_t frame = 0;
};
struct CProgram {
    core::Shader shader;
    std::string name;
    bool samplerUsed[kMaxTextureSlots] = {};
};
struct CTarget {
    TextureId color, depth;
    core::Format format = core::Format::RGBA8;
    int w = 0, h = 0;
};

core::BlendFactor blendFactor(BlendFactor f) {
    switch (f) {
    case BlendFactor::Zero: return core::BlendFactor::Zero;
    case BlendFactor::One: return core::BlendFactor::One;
    case BlendFactor::SrcColor: return core::BlendFactor::SrcColor;
    case BlendFactor::InvSrcColor: return core::BlendFactor::OneMinusSrcColor;
    case BlendFactor::SrcAlpha: return core::BlendFactor::SrcAlpha;
    case BlendFactor::InvSrcAlpha: return core::BlendFactor::OneMinusSrcAlpha;
    case BlendFactor::DstColor: return core::BlendFactor::DstColor;
    case BlendFactor::InvDstColor: return core::BlendFactor::OneMinusDstColor;
    case BlendFactor::DstAlpha: return core::BlendFactor::DstAlpha;
    case BlendFactor::InvDstAlpha: return core::BlendFactor::OneMinusDstAlpha;
    }
    return core::BlendFactor::One;
}

core::CompareOp compareOp(CompareFunc f) {
    switch (f) {
    case CompareFunc::Never: return core::CompareOp::Never;
    case CompareFunc::Less: return core::CompareOp::Less;
    case CompareFunc::Equal: return core::CompareOp::Equal;
    case CompareFunc::LessEqual: return core::CompareOp::LessEqual;
    case CompareFunc::Greater: return core::CompareOp::Greater;
    case CompareFunc::NotEqual: return core::CompareOp::NotEqual;
    case CompareFunc::GreaterEqual: return core::CompareOp::GreaterEqual;
    case CompareFunc::Always: return core::CompareOp::Always;
    }
    return core::CompareOp::LessEqual;
}

// The clear quad (a clear inside a pass or of part of a target): the whole
// viewport at depth 1 (window depth), in the core's dialect.
const char* kClearVertex = R"(
void main() {
    vec2 p = vec2((GD_VERTEX_ID & 1) != 0 ? 3.0 : -1.0, (GD_VERTEX_ID & 2) != 0 ? 3.0 : -1.0);
    gl_Position = gd_clip(vec4(p, 1.0, 1.0));
}
)";
const char* kClearFragment = R"(
GD_UNIFORMS(0, GdClear) {
    vec4 uColor;
};
GD_FRAG_OUT(0) vec4 fragColor;
void main() {
    fragColor = uColor;
}
)";

class CoreDevice final : public RenderDevice {
public:
    CoreDevice(Backend backend, SDL_Window* window) : backend_(backend), window_(window) {}
    ~CoreDevice() override;
    bool init(std::string& error);

    const DeviceInfo& info() const override { return info_; }
    TextureId createTexture(const TextureDesc& desc, const TexLevel* levels, std::string& error) override;
    void destroyTexture(TextureId t) override;
    void updateTexture(TextureId t, const void* data, size_t pitch) override;
    BufferId createBuffer(BufferKind kind, size_t size, const void* data, bool dynamic) override;
    void updateBuffer(BufferId b, size_t offset, const void* data, size_t size) override;
    void destroyBuffer(BufferId b) override;
    ProgramId createProgram(const ProgramDesc& desc, std::string& error) override;
    void destroyProgram(ProgramId p) override;
    TargetId createTarget(int width, int height, bool depth, std::string& error) override {
        return createTarget(TargetDesc{width, height, depth, TargetFormat::RGBA8}, error);
    }
    TargetId createTarget(const TargetDesc& desc, std::string& error) override;
    TextureId targetTexture(TargetId t) const override {
        const CTarget* p = targets_.get(t.id);
        return p ? p->color : TextureId{};
    }
    TextureId targetDepth(TargetId t) const override {
        const CTarget* p = targets_.get(t.id);
        return p ? p->depth : TextureId{};
    }
    void destroyTarget(TargetId t) override;
    void beginFrame() override;
    void setTarget(TargetId t) override;
    void setViewport(int x, int y, int w, int h) override;
    TargetId currentTarget() const override { return target_; }
    void currentViewport(int& x, int& y, int& w, int& h) const override { x = vp_[0], y = vp_[1], w = vp_[2], h = vp_[3]; }
    void clear(const float* rgba, bool depth) override;
    void draw(const DrawCall& call) override;
    UniformData stageUniforms(const void* data, size_t size) override;
    void drawableSize(int& w, int& h) const override;
    SDL_Surface* readPixels(int x, int y, int w, int h) override;
    SDL_Surface* readTarget(TargetId t, int x, int y, int w, int h) override;
    void endFrame() override;
    void setFrameCap(int fps) override;
    void setInternalHeight(int height) override { internalH_ = std::max(0, height); }
    void setOutputGamma(float gamma) override { gamma_ = gamma > 0 ? gamma : 0.0f; }
    int hdrSurface() const override { return hdrSurface_; }
    std::string hdrReason() const override;
    void hdrStateChanged() override { hdrDirty_ = true; }
    float hdrHeadroom() const override { return hdrSurface_ && hdrOn_ ? hdrHeadroom_ : 1.0f; }
    std::string hdrStatus() const override;
    DevicePerf takePerf() override {
        DevicePerf p = perf_;
        perf_ = {};
        return p;
    }

private:
    const CTarget* boundTarget() const;  // the target drawn into now (the frame for none)
    void endPass();
    void ensurePass();
    void applyViewport();
    core::Pipeline pipeline(const DrawCall& c, const CTarget& t);
    core::Sampler sampler(const SamplerState& s);
    core::BufferRange dynamicRange(CBuffer& b, size_t offset);
    core::Shader makeShader(const std::string& name, const std::string& vertex, const std::string& fragment, const std::string& defines,
                            const std::vector<std::string>& blocks, const std::vector<std::string>& samplers, bool dialect, std::string& error);

    Backend backend_;
    SDL_Window* window_;
    std::unique_ptr<core::Device> dev_;
    DeviceInfo info_;
    DevicePerf perf_;
    Slots<CTexture> textures_;
    Slots<CBuffer> buffers_;
    Slots<CProgram> programs_;
    Slots<CTarget> targets_;
    TextureId white_;
    core::Sampler whiteSampler_;
    std::vector<std::pair<SamplerState, core::Sampler>> samplers_;
    std::map<std::string, core::Pipeline> pipelines_;
    core::Shader clearShader_;
    uint64_t frame_ = 1;

    // The frame: every picture is drawn into this target (the window's size,
    // or the internal resolution's) and presented scaled.
    int internalH_ = 0;
    TargetId frameTarget_;
    // The output pass: the frame through setOutputGamma's curve and, on an
    // HDR swapchain, converted for it, into outputTarget_, which is presented
    // (none: the frame itself).
    float gamma_ = 0;
    TargetId outputTarget_;
    ProgramId outputProgram_;
    BufferId outputTriangle_;
    bool outputTried_ = false;
    TargetId applyOutput();
    // True HDR (Enhanced > HDR, DeviceCreateInfo::hdrOutput): the swapchain's
    // colour space (0 SDR, 1 scRGB, 2 PQ) and the window's HDR state. With
    // one, the frame is RGBA16F (sRGB-encoded, paper white at 1.0).
    int hdrSurface_ = 0;
    bool hdrDirty_ = true, hdrOn_ = false;
    float hdrWhite_ = 1, hdrHeadroom_ = 1;  // scRGB units (1 = 80 nits); headroom in paper whites
    std::string hdrLogged_;
    void updateHdr();
    int frameW_ = 0, frameH_ = 0;

    // Pass state.
    TargetId target_;
    bool inPass_ = false;
    bool clearColor_ = false, clearDepth_ = false;
    float clearRgba_[4] = {0, 0, 0, 0};
    int vp_[4] = {};
    std::vector<uint8_t> staged_;  // stageUniforms' copies, this frame

    // Frame pacing (as local's: gd01 lesson L7).
    uint64_t paceNs_ = 0, nextFrameNs_ = 0;
};

CoreDevice::~CoreDevice() {
    if (!dev_) return;
    if (inPass_) dev_->endPass();
    for (auto& [k, p] : pipelines_) dev_->destroyPipeline(p);
    programs_.forEach([this](CProgram& p) { dev_->destroyShader(p.shader); });
    if (clearShader_) dev_->destroyShader(clearShader_);
    buffers_.forEach([this](CBuffer& b) {
        if (b.buf) dev_->destroyBuffer(b.buf);
    });
    textures_.forEach([this](CTexture& t) { dev_->destroyTexture(t.tex); });
    dev_.reset();
}

bool CoreDevice::init(std::string& error) {
    core::DeviceCreateInfo ci;
    ci.backend = backend_ == Backend::Sdl3 ? core::Backend::SdlGpu : backend_ == Backend::Vulkan ? core::Backend::Vulkan : core::Backend::OpenGL3;
    ci.window = window_;
    ci.presentMode = core::PresentMode::Vsync;
    ci.hdrOutput = hdrRequested();  // Vulkan's HDR swapchain; the others stay SDR
    // The pref folder (as enhanced.json's): the Vulkan backend's pipeline cache.
    const char* saveDir = SDL_getenv("GD09_SAVE_DIR");
    ci.cacheDir = saveDir && *saveDir ? std::string(saveDir) : prefDir();
#if GD09_MODULE
    // A launcher module: the context is the module's (the shim tracks it and
    // its swap), as gd01's (gd-engine-core/docs/render.md section 5).
    ci.gl.createContext = [](SDL_Window* w) -> void* { return SDL_GL_CreateContext(w); };
    ci.gl.destroyContext = [](void* c) { SDL_GL_DestroyContext(static_cast<SDL_GLContext>(c)); };
    ci.gl.swapWindow = [](SDL_Window* w) { return SDL_GL_SwapWindow(w); };
#endif
    dev_ = core::createDevice(ci, error);
    if (!dev_) return false;
    const core::Caps& caps = dev_->caps();
    info_.api = caps.api;
    info_.version = caps.version;
    info_.gpu = caps.gpu;
    info_.es = caps.es;
    const bool forceDecode = SDL_getenv("GD09_DECODE_TEXTURES") != nullptr;
    info_.s3tc = !forceDecode && caps.supports(core::Format::BC1, core::kSampled | core::kFiltered) &&
                 caps.supports(core::Format::BC3, core::kSampled | core::kFiltered);
    info_.rgtc = !forceDecode && caps.supports(core::Format::BC5, core::kSampled | core::kFiltered);
    info_.clipDepthZeroToOne = false;  // GL's -1..1: the core's gd_clip maps it
    SDL_Log("render: %s %s on %s, gd-engine-core %s backend (BC1/BC3 %s, BC5 %s)", info_.api.c_str(), info_.version.c_str(),
            info_.gpu.c_str(), backendId(backend_), info_.s3tc ? "native" : "CPU-decoded", info_.rgtc ? "native" : "CPU-decoded");

    const uint8_t whitePixel[4] = {255, 255, 255, 255};
    TexLevel level{whitePixel, 4};
    white_ = createTexture({1, 1, 1, TexFormat::RGBA8, TexKind::Tex2D}, &level, error);
    if (!white_) return false;
    whiteSampler_ = sampler(SamplerState{Filter::Linear, Wrap::Repeat, 0});
    clearShader_ = makeShader("clear", kClearVertex, kClearFragment, "", {"GdClear"}, {}, true, error);
    if (!clearShader_) return false;
    setFrameCap(60);
    return true;
}

// ---- resources

TextureId CoreDevice::createTexture(const TextureDesc& desc, const TexLevel* levels, std::string& error) {
    ++perf_.created;
    if (desc.width <= 0 || desc.height <= 0 || desc.mips < 1) {
        error = "texture: bad size";
        return {};
    }
    const bool native = desc.format == TexFormat::RGBA8 || desc.format == TexFormat::R8 || (desc.format == TexFormat::BC5 ? info_.rgtc : info_.s3tc);
    core::Format f = core::Format::RGBA8;
    if (native && desc.format == TexFormat::BC1) f = core::Format::BC1;
    if (native && desc.format == TexFormat::BC3) f = core::Format::BC3;
    if (native && desc.format == TexFormat::BC5) f = core::Format::BC5;
    if (desc.format == TexFormat::R8) f = core::Format::R8;
    core::TextureDesc td;
    td.type = desc.kind == TexKind::Cube ? core::TextureType::Cube : core::TextureType::Tex2D;
    td.format = f;
    td.width = desc.width, td.height = desc.height;
    td.mips = desc.mips;
    td.usage = core::kSampledTexture;
    if (inPass_) endPass();  // uploads happen outside passes
    core::Texture t = dev_->createTexture(td);
    if (!t) {
        error = "texture: " + dev_->lastError();
        return {};
    }
    const int faces = desc.kind == TexKind::Cube ? 6 : 1;
    std::vector<uint8_t> rgba;
    for (int face = 0; face < faces; ++face) {
        for (int level = 0; level < desc.mips; ++level) {
            const int w = std::max(1, desc.width >> level), h = std::max(1, desc.height >> level);
            const TexLevel& l = levels[face * desc.mips + level];
            if (l.size < levelSize(desc.format, w, h) || !l.data) {
                error = "texture: level " + std::to_string(level) + " is too small";
                dev_->destroyTexture(t);
                return {};
            }
            core::TextureRegion r{t, level, face, 0, 0};
            if (f == core::Format::RGBA8 && desc.format != TexFormat::RGBA8) {
                decodeToRgba8(desc.format, static_cast<const uint8_t*>(l.data), l.size, w, h, rgba);
                dev_->updateTexture(r, w, h, rgba.data());
            } else {
                dev_->updateTexture(r, w, h, l.data);
            }
            perf_.textureBytes += l.size;
        }
    }
    CTexture ct;
    ct.tex = t, ct.w = desc.width, ct.h = desc.height, ct.format = desc.format, ct.cube = desc.kind == TexKind::Cube;
    return {textures_.add(ct)};
}

void CoreDevice::destroyTexture(TextureId id) {
    // C52 debug: GD09_TEXDESTROYLOG=1 logs destroys through stale handles.
    if (static const bool dlog = SDL_getenv("GD09_TEXDESTROYLOG") != nullptr; dlog && textures_.stale(id.id)) {
        static int n = 0;
        if (++n <= 50) SDL_Log("texture destroy through a stale handle %u (slot %u)", id.id, id.id & 0xfffffu);
    }
    if (CTexture* t = textures_.get(id.id)) {
        if (t->owned) dev_->destroyTexture(t->tex);
        textures_.remove(id.id);
    }
}

void CoreDevice::updateTexture(TextureId id, const void* data, size_t pitch) {
    CTexture* t = textures_.get(id.id);
    if (!t || t->cube || (t->format != TexFormat::RGBA8 && t->format != TexFormat::R8)) return;
    if (inPass_) endPass();
    dev_->updateTexture(core::TextureRegion{t->tex, 0, 0, 0, 0}, t->w, t->h, data, pitch);
    perf_.textureBytes += uint64_t(t->w) * uint64_t(t->h) * (t->format == TexFormat::R8 ? 1u : 4u);
}

BufferId CoreDevice::createBuffer(BufferKind kind, size_t size, const void* data, bool dynamic) {
    ++perf_.created;
    CBuffer b;
    b.kind = kind, b.dynamic = dynamic, b.size = size;
    if (dynamic) {
        b.shadow.assign(size, 0);
        if (data) std::memcpy(b.shadow.data(), data, size);
    } else {
        if (inPass_) endPass();
        core::BufferDesc d;
        d.size = std::max<size_t>(size, 4);
        d.usage = kind == BufferKind::Index ? core::kIndexBuffer : core::kVertexBuffer;
        b.buf = dev_->createBuffer(d, nullptr);
        if (b.buf && data && size) dev_->updateBuffer(b.buf, 0, data, size);
    }
    return {buffers_.add(std::move(b))};
}

void CoreDevice::updateBuffer(BufferId id, size_t offset, const void* data, size_t size) {
    CBuffer* b = buffers_.get(id.id);
    if (!b || size == 0) return;
    perf_.bufferBytes += size;
    if (!b->dynamic) {
        if (offset + size > b->size) {  // grow (contents not kept beyond this write, as local)
            if (inPass_) endPass();
            dev_->destroyBuffer(b->buf);
            b->size = std::max(offset + size, b->size * 2);
            core::BufferDesc d;
            d.size = b->size;
            d.usage = b->kind == BufferKind::Index ? core::kIndexBuffer : core::kVertexBuffer;
            b->buf = dev_->createBuffer(d, nullptr);
        }
        if (inPass_) endPass();
        dev_->updateBuffer(b->buf, offset, data, size);
        return;
    }
    if (offset + size > b->shadow.size()) b->shadow.resize(std::max(offset + size, b->shadow.size() * 2));
    std::memcpy(b->shadow.data() + offset, data, size);
    if (b->frame != frame_) b->slices.clear(), b->frame = frame_;
    // Draws already made keep their slices (GL's rename: they see the old contents).
    CBuffer::Slice s;
    s.lo = offset, s.hi = offset + size;
    s.range = dev_->allocTransient(b->kind == BufferKind::Index ? core::kIndexBuffer : core::kVertexBuffer, data, size);
    b->slices.push_back(s);
}

// The transient slice holding `offset` of a dynamic buffer: the last write
// that covers it this frame, else (contents from an earlier frame) the whole
// copy, uploaded once this frame.
core::BufferRange CoreDevice::dynamicRange(CBuffer& b, size_t offset) {
    if (b.frame != frame_) b.slices.clear(), b.frame = frame_;
    for (auto it = b.slices.rbegin(); it != b.slices.rend(); ++it)
        if (offset >= it->lo && offset < it->hi) {
            core::BufferRange r = it->range;
            r.offset += offset - it->lo;
            r.size -= offset - it->lo;
            return r;
        }
    if (b.shadow.empty()) return {};
    CBuffer::Slice s;
    s.lo = 0, s.hi = b.shadow.size();
    s.range = dev_->allocTransient(b.kind == BufferKind::Index ? core::kIndexBuffer : core::kVertexBuffer, b.shadow.data(), b.shadow.size());
    b.slices.insert(b.slices.begin(), s);
    core::BufferRange r = s.range;
    r.offset += offset, r.size -= offset;
    return r;
}

void CoreDevice::destroyBuffer(BufferId id) {
    if (CBuffer* b = buffers_.get(id.id)) {
        if (b->buf) dev_->destroyBuffer(b->buf);
        buffers_.remove(id.id);
    }
}

core::Shader CoreDevice::makeShader(const std::string& name, const std::string& vertex, const std::string& fragment, const std::string& defines,
                                    const std::vector<std::string>& blocks, const std::vector<std::string>& samplers, bool dialect,
                                    std::string& error) {
    // gd09's vertex shaders end with gl_Position as local computes it; the
    // wrapper negates its y (pictures stored as local's, see the top) and
    // gives it to the core's gd_clip (on opengl3 the two flips cancel).
    std::string vs = vertex;
    if (!dialect)
        vs = "#define main gd09_vertex_main\n" + vertex +
             "\n#undef main\nvoid main() {\n    gd09_vertex_main();\n"
             "    gl_Position = gd_clip(vec4(gl_Position.x, -gl_Position.y, gl_Position.z, gl_Position.w));\n}\n";
    core::ShaderDesc d;
    d.name = name.c_str();
    d.defines = defines.c_str();
    for (size_t i = 0; i < blocks.size() && i < size_t(core::kMaxUniformSlots); ++i) d.uniformBlocks[i] = blocks[i].c_str();
    for (size_t i = 0; i < samplers.size() && i < size_t(core::kMaxTextureSlots); ++i) d.samplers[i] = samplers[i].c_str();
    d.glslVertex = vs.c_str();
    d.glslFragment = fragment.c_str();
    std::vector<uint32_t> spvV, spvF;
    if (backend_ != Backend::OpenGL3) {
        if (!compileSpirv(name, vs, fragment, defines, blocks, samplers, dialect, spvV, spvF, error)) return {};
        d.spirvVertex = spvV.data(), d.spirvVertexBytes = spvV.size() * 4;
        d.spirvFragment = spvF.data(), d.spirvFragmentBytes = spvF.size() * 4;
    }
    core::Shader s = dev_->createShader(d);
    if (!s) error = dev_->lastError();
    return s;
}

ProgramId CoreDevice::createProgram(const ProgramDesc& desc, std::string& error) {
    ++perf_.created;
    CProgram p;
    p.name = desc.name;
    p.shader = makeShader(desc.name, desc.vertex, desc.fragment, desc.defines, desc.uniformBlocks, desc.samplers, false, error);
    if (!p.shader) return {};
    for (size_t i = 0; i < desc.samplers.size() && i < size_t(kMaxTextureSlots); ++i) p.samplerUsed[i] = !desc.samplers[i].empty();
    return {programs_.add(std::move(p))};
}

void CoreDevice::destroyProgram(ProgramId id) {
    if (CProgram* p = programs_.get(id.id)) {
        const std::string prefix = std::to_string(p->shader.id) + ":";
        for (auto it = pipelines_.begin(); it != pipelines_.end();)
            if (it->first.compare(0, prefix.size(), prefix) == 0) dev_->destroyPipeline(it->second), it = pipelines_.erase(it);
            else ++it;
        dev_->destroyShader(p->shader);
        programs_.remove(id.id);
    }
}

TargetId CoreDevice::createTarget(const TargetDesc& desc, std::string& error) {
    ++perf_.created;
    if (desc.width <= 0 || desc.height <= 0) {
        error = "render target: bad size";
        return {};
    }
    const core::Format f = desc.format == TargetFormat::RGB10A2 ? core::Format::RGB10A2
                           : desc.format == TargetFormat::RGBA16F ? core::Format::RGBA16F
                                                                  : core::Format::RGBA8;
    if (!dev_->caps().supports(f, core::kRenderable | core::kSampled)) {
        error = "render target " + std::to_string(desc.width) + "x" + std::to_string(desc.height) + ": format not renderable here";
        return {};
    }
    if (inPass_) endPass();
    auto make = [&](core::Format fmt, uint8_t usage) {
        core::TextureDesc td;
        td.format = fmt, td.width = desc.width, td.height = desc.height, td.usage = usage;
        core::Texture t = dev_->createTexture(td);
        if (!t) return TextureId{};
        CTexture ct;
        ct.tex = t, ct.w = desc.width, ct.h = desc.height;
        return TextureId{textures_.add(ct)};
    };
    CTarget t;
    t.w = desc.width, t.h = desc.height, t.format = f;
    t.color = make(f, core::kSampledTexture | core::kColorTarget);
    if (desc.depth) t.depth = make(core::Format::D24, core::kSampledTexture | core::kDepthTarget);
    if (!t.color || (desc.depth && !t.depth)) {
        error = "render target " + std::to_string(desc.width) + "x" + std::to_string(desc.height) + ": " + dev_->lastError();
        destroyTexture(t.color);
        destroyTexture(t.depth);
        return {};
    }
    return {targets_.add(t)};
}

void CoreDevice::destroyTarget(TargetId id) {
    if (CTarget* t = targets_.get(id.id)) {
        if (inPass_ && target_.id == id.id) endPass();
        destroyTexture(t->color);
        destroyTexture(t->depth);
        targets_.remove(id.id);
    }
}

core::Sampler CoreDevice::sampler(const SamplerState& s) {
    for (auto& [state, smp] : samplers_)
        if (state == s) return smp;
    core::SamplerDesc d;
    d.minFilter = d.magFilter = s.filter == Filter::Nearest ? core::Filter::Nearest : core::Filter::Linear;
    d.mipFilter = s.filter == Filter::Trilinear ? core::MipFilter::Linear : core::MipFilter::None;
    core::Wrap w = core::Wrap::Repeat;
    // No border colour (OpenGL ES 3.0, SDL_GPU): those clamp to the edge, as local on ES.
    const bool border = (s.wrap == Wrap::BorderBlack || s.wrap == Wrap::BorderWhite) && dev_->caps().clampToBorder && !info_.es;
    if (s.wrap == Wrap::Clamp || ((s.wrap == Wrap::BorderBlack || s.wrap == Wrap::BorderWhite) && !border)) w = core::Wrap::ClampToEdge;
    if (s.wrap == Wrap::Mirror) w = core::Wrap::MirroredRepeat;
    if (border) {
        w = core::Wrap::ClampToBorder;
        d.border = s.wrap == Wrap::BorderWhite ? core::BorderColor::OpaqueWhite : core::BorderColor::TransparentBlack;
    }
    d.wrapU = d.wrapV = d.wrapW = w;
    if (!info_.es) d.lodBias = s.lodBias;  // as local: no LOD bias on ES
    core::Sampler smp = dev_->createSampler(d);
    samplers_.emplace_back(s, smp);
    return smp;
}

// ---- frames and passes

void CoreDevice::drawableSize(int& w, int& h) const {
    if (frameW_ > 0 && frameH_ > 0) {
        w = frameW_, h = frameH_;
        return;
    }
    dev_->drawableSize(w, h);
}

const CTarget* CoreDevice::boundTarget() const {
    if (const CTarget* t = targets_.get(target_.id)) return t;
    return targets_.get(frameTarget_.id);
}

void CoreDevice::beginFrame() {
    ++frame_;
    staged_.clear();
    dev_->beginFrame();
    // The swapchain's colour space can change when it is made again.
    if (const int hdr = dev_->hdrSurface(); hdr != hdrSurface_) hdrSurface_ = hdr, hdrDirty_ = true;
    if (hdrSurface_) updateHdr();
    const TargetFormat format = hdrSurface_ ? TargetFormat::RGBA16F : TargetFormat::RGBA8;
    int ww = 0, wh = 0;
    dev_->drawableSize(ww, wh);
    ww = std::max(ww, 1), wh = std::max(wh, 1);
    const bool scaled = internalH_ > 0 && internalH_ != wh;
    const int w = scaled ? std::max(1, int(std::lround(double(ww) * internalH_ / wh))) : ww, h = scaled ? internalH_ : wh;
    const CTarget* f = targets_.get(frameTarget_.id);
    if (!f || f->w != w || f->h != h || f->format != (hdrSurface_ ? core::Format::RGBA16F : core::Format::RGBA8)) {
        if (f) destroyTarget(frameTarget_);
        std::string error;
        frameTarget_ = createTarget(TargetDesc{w, h, true, format}, error);
        if (!frameTarget_) SDL_Log("render: frame %dx%d: %s", w, h, error.c_str());
    }
    frameW_ = w, frameH_ = h;
    setTarget({});
}

void CoreDevice::setTarget(TargetId id) {
    if (!inPass_ && (clearColor_ || clearDepth_)) ensurePass();  // a clear made before switching: its pass, empty
    if (inPass_) endPass();
    const CTarget* t = targets_.get(id.id);
    target_ = t ? id : TargetId{};
    clearColor_ = clearDepth_ = false;
    const CTarget* b = boundTarget();
    setViewport(0, 0, b ? b->w : 0, b ? b->h : 0);
}

void CoreDevice::applyViewport() {
    const CTarget* t = boundTarget();
    if (!t) return;
    // gd09's rectangles are top-left; the pictures are stored bottom-up (GL style).
    const core::Rect r{vp_[0], t->h - vp_[1] - vp_[3], vp_[2], vp_[3]};
    dev_->setViewport(r);
    dev_->setScissor(r);
}

void CoreDevice::setViewport(int x, int y, int w, int h) {
    vp_[0] = x, vp_[1] = y, vp_[2] = w, vp_[3] = h;
    if (inPass_) applyViewport();
}

void CoreDevice::endPass() {
    if (!inPass_) return;
    dev_->endPass();
    inPass_ = false;
}

void CoreDevice::ensurePass() {
    if (inPass_) return;
    const CTarget* t = boundTarget();
    if (!t) return;
    core::PassDesc p;
    p.colorCount = 1;
    p.colors[0].texture = textures_.get(t->color.id)->tex;
    p.colors[0].load = clearColor_ ? core::LoadOp::Clear : core::LoadOp::Load;
    std::memcpy(p.colors[0].clear, clearRgba_, sizeof clearRgba_);
    if (const CTexture* d = textures_.get(t->depth.id)) {
        p.depth.texture = d->tex;
        p.depth.load = clearDepth_ ? core::LoadOp::Clear : core::LoadOp::Load;
        p.depth.stencilLoad = core::LoadOp::DontCare;
        p.depth.clearDepth = 1;
    }
    dev_->beginPass(p);
    inPass_ = true;
    clearColor_ = clearDepth_ = false;
    applyViewport();
}

void CoreDevice::clear(const float* rgba, bool depth) {
    const CTarget* t = boundTarget();
    if (!t || (!rgba && !depth)) return;
    const bool whole = vp_[0] <= 0 && vp_[1] <= 0 && vp_[0] + vp_[2] >= t->w && vp_[1] + vp_[3] >= t->h;
    if (!inPass_ && whole) {  // the next pass's load op
        if (rgba) clearColor_ = true, std::memcpy(clearRgba_, rgba, sizeof clearRgba_);
        if (depth) clearDepth_ = true;
        return;
    }
    ensurePass();
    core::PipelineDesc d;
    d.shader = clearShader_;
    d.primitive = core::Primitive::Triangles;
    d.colorFormats[0] = t->format;
    d.depthFormat = t->depth ? core::Format::D24 : core::Format::Undefined;
    d.blend[0].writeMask = rgba ? core::kWriteAll : 0;
    d.depthStencil.depthTest = depth && t->depth;
    d.depthStencil.depthWrite = depth && t->depth;
    d.depthStencil.depthCompare = core::CompareOp::Always;
    const std::string key = "clear:" + std::to_string(int(t->format)) + ":" + std::to_string(t->depth ? 1 : 0) + ":" +
                            std::to_string(rgba ? 1 : 0) + std::to_string(depth ? 1 : 0);
    core::Pipeline& pl = pipelines_[key];
    if (!pl) pl = dev_->createPipeline(d);
    if (!pl) return;
    const float zero[4] = {0, 0, 0, 0};
    dev_->bindPipeline(pl);
    dev_->pushUniforms(0, rgba ? rgba : zero, 16);
    dev_->draw(3);
    ++perf_.draws;
}

UniformData CoreDevice::stageUniforms(const void* data, size_t size) {
    UniformData u{data, size, 0};
    if (data && size) {
        const size_t at = staged_.size();
        staged_.resize(at + size);
        std::memcpy(staged_.data() + at, data, size);
        u.staged = at + 1;
    }
    return u;
}

core::Pipeline CoreDevice::pipeline(const DrawCall& c, const CTarget& t) {
    const CProgram* prog = programs_.get(c.program.id);
    const PipelineState& s = c.state;
    // The key: shader, state, layout, primitive, target.
    std::string key = std::to_string(prog->shader.id) + ":";
    const uint8_t st[] = {uint8_t(s.blend), uint8_t(s.src), uint8_t(s.dst), uint8_t(s.op), uint8_t(s.depthTest), uint8_t(s.depthWrite),
                          uint8_t(s.depthFunc), uint8_t(s.cull), uint8_t(s.colorWrite), uint8_t(s.alphaWrite), uint8_t(s.alphaMax), uint8_t(c.primitive),
                          uint8_t(t.format), uint8_t(t.depth ? 1 : 0)};
    key.append(reinterpret_cast<const char*>(st), sizeof st);
    key.append(reinterpret_cast<const char*>(&c.layout->stride), sizeof c.layout->stride);
    for (const VertexAttrib& a : c.layout->attribs) {
        const uint8_t ab[] = {a.location, a.components, uint8_t(a.type)};
        key.append(reinterpret_cast<const char*>(ab), sizeof ab);
        key.append(reinterpret_cast<const char*>(&a.offset), sizeof a.offset);
    }
    auto it = pipelines_.find(key);
    if (it != pipelines_.end()) return it->second;

    core::PipelineDesc d;
    d.shader = prog->shader;
    d.label = prog->name.c_str();
    d.primitive = c.primitive == Primitive::Lines ? core::Primitive::Lines : core::Primitive::Triangles;
    d.layout.bufferCount = 1;
    d.layout.buffers[0].stride = c.layout->stride;
    for (const VertexAttrib& a : c.layout->attribs) {
        if (!a.components) continue;
        core::VertexAttribute& va = d.layout.attributes[d.layout.attributeCount++];
        va.location = a.location;
        va.buffer = 0;
        va.offset = a.offset;
        if (a.type == AttribType::Float) {
            va.format = a.components == 1 ? core::VertexFormat::Float1
                        : a.components == 2 ? core::VertexFormat::Float2
                        : a.components == 3 ? core::VertexFormat::Float3
                                            : core::VertexFormat::Float4;
        } else {
            va.format = core::VertexFormat::UByte4Norm;  // gd09's UNorm8 attributes are RGBA colours and weights
        }
    }
    // Cull: stated on a y-down screen (render/device.h); local makes GL's
    // front face CW for Cull::Clockwise and culls the back. The y negation
    // (see the top) mirrors the winding the core sees, so the core's front
    // face is the other one; on opengl3 the core swaps it back to local's.
    if (s.cull != Cull::None) {
        d.raster.cull = core::CullMode::Back;
        d.raster.frontFace = s.cull == Cull::Clockwise ? core::FrontFace::CounterClockwise : core::FrontFace::Clockwise;
    }
    // GL writes no depth while its test is off, and a target without depth has none.
    d.depthStencil.depthTest = s.depthTest && t.depth;
    d.depthStencil.depthWrite = s.depthTest && s.depthWrite && t.depth;
    d.depthStencil.depthCompare = compareOp(s.depthFunc);
    core::BlendState& b = d.blend[0];
    b.enable = s.blend;
    b.srcColor = blendFactor(s.src), b.dstColor = blendFactor(s.dst);
    b.colorOp = s.op == BlendOp::Subtract ? core::BlendOp::Subtract : s.op == BlendOp::ReverseSubtract ? core::BlendOp::ReverseSubtract : core::BlendOp::Add;
    // Local's glBlendFuncSeparate(src, dst, ONE, ONE_MINUS_SRC_ALPHA), one equation.
    b.srcAlpha = core::BlendFactor::One, b.dstAlpha = core::BlendFactor::OneMinusSrcAlpha;
    b.alphaOp = b.colorOp;
    if (s.alphaMax) b.srcAlpha = core::BlendFactor::One, b.dstAlpha = core::BlendFactor::One, b.alphaOp = core::BlendOp::Max;
    b.writeMask = uint8_t((s.colorWrite ? core::kWriteRGB : 0) | (s.alphaWrite ? core::kWriteA : 0));
    d.colorFormats[0] = t.format;
    d.colorCount = 1;
    d.depthFormat = t.depth ? core::Format::D24 : core::Format::Undefined;
    core::Pipeline p = dev_->createPipeline(d);
    if (!p) SDL_Log("render: pipeline for %s: %s", prog->name.c_str(), dev_->lastError().c_str());
    pipelines_[key] = p;
    return p;
}

void CoreDevice::draw(const DrawCall& c) {
    const CProgram* prog = programs_.get(c.program.id);
    CBuffer* vb = buffers_.get(c.vertices.id);
    if (!prog && vb && c.count > 0) shaderaudit::note("draw without a program", backendId(backend_));
    if (!prog || !vb || !c.layout || c.count <= 0) return;
    const CTarget* t = boundTarget();
    if (!t) return;
    // Slices of dynamic buffers are allocated before the pass when possible.
    core::BufferRange vr;
    if (vb->dynamic) vr = dynamicRange(*vb, c.vertexOffset);
    else vr = core::BufferRange{vb->buf, c.vertexOffset, vb->size > c.vertexOffset ? vb->size - c.vertexOffset : 0};
    CBuffer* ib = buffers_.get(c.indices.id);
    core::BufferRange ir;
    const size_t indexSize = c.indices32 ? 4 : 2;
    uint32_t firstIndex = uint32_t(c.first);
    if (ib) {
        if (ib->dynamic) {
            ir = dynamicRange(*ib, size_t(c.first) * indexSize);
            firstIndex = 0;
        } else {
            ir = core::BufferRange{ib->buf, 0, ib->size};
        }
    }
    if (!vr || (ib && !ir)) return;
    const core::Pipeline pl = pipeline(c, *t);
    if (!pl) return shaderaudit::note("pipeline failed", prog->name);
    ensurePass();
    dev_->bindPipeline(pl);
    dev_->bindVertexBuffers(0, &vr, 1);
    if (ib) dev_->bindIndexBuffer(ir, c.indices32 ? core::IndexType::U32 : core::IndexType::U16);
    core::TextureBinding tb[kMaxTextureSlots];
    int count = 0;
    for (int i = 0; i < kMaxTextureSlots; ++i) {
        const CTexture* tex = textures_.get(c.textures[i].id);
        if (tex) tb[i] = {tex->tex, sampler(c.samplers[i])}, count = i + 1;
        else if (prog->samplerUsed[i]) tb[i] = {textures_.get(white_.id)->tex, whiteSampler_}, count = i + 1;  // local binds white
    }
    if (count) dev_->bindTextures(0, tb, count);
    for (int i = 0; i < kMaxUniformBlocks; ++i) {
        const UniformData& u = c.uniforms[i];
        if (!u.size) continue;
        const void* data = u.staged ? static_cast<const void*>(staged_.data() + (u.staged - 1)) : u.data;
        if (!data) continue;
        dev_->pushUniforms(i, data, u.size);
        perf_.uniformBytes += u.size;
    }
    ++perf_.draws;
    if (ib) dev_->drawIndexed(uint32_t(c.count), 1, firstIndex, 0);
    else dev_->draw(uint32_t(c.count), 1, uint32_t(c.first));
}

SDL_Surface* CoreDevice::readPixels(int x, int y, int w, int h) {
    const CTarget* f = targets_.get(frameTarget_.id);
    if (w <= 0 || h <= 0 || !f) return nullptr;
    if (inPass_) endPass();
    // The frame is stored bottom-up: the rectangle from the bottom, rows flipped.
    // An RGBA16F frame (True HDR) is converted to RGBA8 first (clamped, as
    // glReadPixels' conversion).
    core::Texture src = textures_.get(f->color.id)->tex, rgba8;
    core::Rect rect{x, f->h - y - h, w, h};
    if (f->format != core::Format::RGBA8) {
        core::TextureDesc d;
        d.width = w, d.height = h, d.format = core::Format::RGBA8, d.usage = core::kSampledTexture | core::kColorTarget;
        rgba8 = dev_->createTexture(d);
        if (!rgba8) return nullptr;
        dev_->blit(core::TextureRegion{src, 0, 0, rect.x, rect.y}, w, h, core::TextureRegion{rgba8, 0, 0, 0, 0}, w, h, core::Filter::Nearest);
        src = rgba8, rect = core::Rect{0, 0, w, h};
    }
    const core::Readback r = dev_->readTexture(src, rect);
    std::vector<uint8_t> rows(size_t(w) * size_t(h) * 4);
    const bool read = r && dev_->readbackData(r, rows.data(), rows.size());
    if (rgba8) dev_->destroyTexture(rgba8);
    if (!read) return nullptr;
    SDL_Surface* s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (!s) return nullptr;
    for (int row = 0; row < h; ++row)
        std::memcpy(static_cast<uint8_t*>(s->pixels) + size_t(row) * size_t(s->pitch), &rows[size_t(h - 1 - row) * size_t(w) * 4], size_t(w) * 4);
    applyOutputGamma(s, gamma_);
    return s;
}

SDL_Surface* CoreDevice::readTarget(TargetId id, int x, int y, int w, int h) {
    const CTarget* t = targets_.get(id.id);
    if (w <= 0 || h <= 0 || !t || t->format != core::Format::RGBA8) return nullptr;
    if (inPass_) endPass();
    // Stored bottom-up, as the frame (readPixels).
    const core::Readback r = dev_->readTexture(textures_.get(t->color.id)->tex, core::Rect{x, t->h - y - h, w, h});
    std::vector<uint8_t> rows(size_t(w) * size_t(h) * 4);
    if (!r || !dev_->readbackData(r, rows.data(), rows.size())) return nullptr;
    SDL_Surface* s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
    if (!s) return nullptr;
    for (int row = 0; row < h; ++row)
        std::memcpy(static_cast<uint8_t*>(s->pixels) + size_t(row) * size_t(s->pitch), &rows[size_t(h - 1 - row) * size_t(w) * 4], size_t(w) * 4);
    return s;
}

// The output pass's shader: the frame (sRGB-encoded, paper white at 1.0, True
// HDR highlights above it) through the Xbox's output to a TV (setOutputGamma,
// outputCurve) and, on an HDR swapchain, to linear scRGB (1.0 = 80 nits)
// scaled to the display's paper white, or BT.2020 PQ.
const char* const kOutputVertex = R"(layout(location = 0) in vec2 aPos;
out vec2 vUv;
void main() {
    vUv = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";
const char* const kOutputFragment = R"(
in vec2 vUv;
out vec4 fragColor;
layout(std140) uniform GdOutput {
    vec4 uOut;  // x paper white (scRGB units), y 1: PQ, z the gamma ramp's exponent (0: none), w 1: SDR (the ramp only)
};
uniform sampler2D sTex;
void main() {
    vec3 c = texture(sTex, vUv).rgb;
    if (uOut.w > 0.5) {
        fragColor = vec4(gdOutputCurve(c, uOut.z), 1.0);
        return;
    }
    c = max(c, 0.0);
    if (uOut.z > 0.0) c = gdOutputCurve(c, uOut.z);
    vec3 lin = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c)) * uOut.x;
    if (uOut.y > 0.5) {
        const mat3 toBt2020 = mat3(0.6274, 0.0691, 0.0164, 0.3293, 0.9195, 0.0880, 0.0433, 0.0114, 0.8956);
        vec3 y = clamp(toBt2020 * lin * (80.0 / 10000.0), 0.0, 1.0);
        vec3 p = pow(y, vec3(0.1593017578125));
        lin = pow((0.8359375 + 18.8515625 * p) / (1.0 + 18.6875 * p), vec3(78.84375));
    }
    fragColor = vec4(lin, 1.0);
}
)";

// The output pass into outputTarget_, presented instead of the frame. Empty:
// present the frame (no ramp, SDR).
TargetId CoreDevice::applyOutput() {
    const CTarget* f = targets_.get(frameTarget_.id);
    if ((gamma_ <= 0 && !hdrSurface_) || !f) return {};
    if (!outputTried_) {
        outputTried_ = true;
        ProgramDesc d;
        d.name = "output";
        d.vertex = kOutputVertex;
        d.fragment = std::string(kOutputCurveGlsl) + kOutputFragment;
        d.uniformBlocks = {"GdOutput"};
        d.samplers = {"sTex"};
        std::string error;
        outputProgram_ = createProgram(d, error);
        const float tri[6] = {-1, -1, 3, -1, -1, 3};
        outputTriangle_ = createBuffer(BufferKind::Vertex, sizeof tri, tri, false);
        if (!outputProgram_ || !outputTriangle_) SDL_Log("render: output shader: %s; showing the frame unconverted", error.c_str());
    }
    if (!outputProgram_ || !outputTriangle_) return {};
    const core::Format format = hdrSurface_ ? core::Format::RGBA16F : core::Format::RGBA8;
    const CTarget* g = targets_.get(outputTarget_.id);
    if (!g || g->w != f->w || g->h != f->h || g->format != format) {
        if (g) destroyTarget(outputTarget_);
        std::string error;
        outputTarget_ = createTarget(TargetDesc{f->w, f->h, false, hdrSurface_ ? TargetFormat::RGBA16F : TargetFormat::RGBA8}, error);
        if (!outputTarget_) return {};
    }
    static VertexLayout layout = [] {
        VertexLayout l;
        l.stride = 8;
        l.attribs[0] = {0, 2, AttribType::Float, 0};
        return l;
    }();
    setTarget(outputTarget_);
    const float block[4] = {hdrWhite_, hdrSurface_ == 2 ? 1.0f : 0.0f, gamma_, hdrSurface_ ? 0.0f : 1.0f};
    DrawCall c;
    c.program = outputProgram_;
    c.state.alphaWrite = true;
    c.layout = &layout;
    c.vertices = outputTriangle_;
    c.count = 3;
    c.textures[0] = targetTexture(frameTarget_);
    c.samplers[0] = SamplerState{Filter::Nearest, Wrap::Clamp, 0};
    c.uniforms[0] = UniformData{block, sizeof block, 0};
    draw(c);
    if (inPass_) endPass();
    return outputTarget_;
}

// The window's HDR state (SDL's properties, re-read after hdrStateChanged).
void CoreDevice::updateHdr() {
    if (!hdrDirty_) return;
    hdrDirty_ = false;
    const SDL_PropertiesID props = SDL_GetWindowProperties(window_);
    hdrOn_ = SDL_GetBooleanProperty(props, SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN, false);
    hdrWhite_ = std::max(1.0f, SDL_GetFloatProperty(props, SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT, 1.0f));
    hdrHeadroom_ = std::max(1.0f, SDL_GetFloatProperty(props, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1.0f));
    if (!hdrOn_ || hdrHeadroom_ <= 1.0f) {
        hdrOn_ = false, hdrHeadroom_ = 1;
        if (hdrSurface_ == 2) hdrWhite_ = 203.0f / 80.0f;  // a PQ surface is absolute: SDR white at BT.2408's 203 nits
    }
    const std::string st = hdrStatus();
    if (st != hdrLogged_) SDL_Log("hdr: %s", (hdrLogged_ = st).c_str());
}

std::string CoreDevice::hdrReason() const {
    if (backend_ != Backend::Vulkan) return std::string("True HDR is not on the ") + backendId(backend_) + " graphics backend yet";
    const std::string why = dev_ ? dev_->hdrReason() : std::string();
    return why.empty() ? "no HDR swapchain" : why;
}

std::string CoreDevice::hdrStatus() const {
    if (!hdrSurface_) return "off: " + hdrReason();
    if (!hdrOn_) return "off: HDR is off for this display (turn it on in the system's display settings)";
    char buf[160];
    std::snprintf(buf, sizeof buf, "%s output, paper white %.0f nits, peak %.0f nits", hdrSurface_ == 2 ? "PQ (BT.2020)" : "scRGB",
                  double(hdrWhite_ * 80), double(hdrWhite_ * hdrHeadroom_ * 80));
    return buf;
}

// The frame cap, as local's setFrameCap: vsync where the
// display's rate is a whole multiple of the cap, software pacing otherwise;
// headless runs are not paced.
void CoreDevice::setFrameCap(int fps) {
    if (fps <= 0) {
        dev_->setPresentMode(core::PresentMode::Immediate);
        paceNs_ = 0, nextFrameNs_ = 0;
        return;
    }
    fps = std::max(fps, 30);
    int interval = 0;
    if (const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_)); m && m->refresh_rate > 0) {
        const float n = m->refresh_rate / float(fps);
        if (n >= 0.95f && std::fabs(n - std::round(n)) < 0.05f) interval = int(std::round(n));
    }
    const char* driver = SDL_GetCurrentVideoDriver();
    const bool headless = driver && std::strcmp(driver, "offscreen") == 0;
    dev_->setPresentMode(interval > 0 ? core::PresentMode::Vsync : core::PresentMode::Immediate);
    paceNs_ = headless || interval == 1 ? 0 : 1000000000ull / uint64_t(fps);
    nextFrameNs_ = 0;
}

void CoreDevice::endFrame() {
    const uint64_t start = SDL_GetTicksNS();
    if (inPass_) endPass();
    if (paceNs_) {
        uint64_t now = SDL_GetTicksNS();
        if (nextFrameNs_ > now && nextFrameNs_ - now <= paceNs_) SDL_DelayPrecise(nextFrameNs_ - now);
        perf_.paceNs += SDL_GetTicksNS() - now;
        now = SDL_GetTicksNS();
        nextFrameNs_ = nextFrameNs_ + paceNs_ >= now ? nextFrameNs_ + paceNs_ : now + paceNs_;
    }
    const TargetId ramped = applyOutput();
    if (const CTarget* f = targets_.get((ramped ? ramped : frameTarget_).id)) {
        // Stored bottom-up (GL style): presented flipped, scaled as local's blit.
        dev_->present(textures_.get(f->color.id)->tex, core::Rect{0, 0, f->w, f->h}, core::Filter::Linear, true);
    }
    dev_->endFrame();
    target_ = {};
    perf_.presentNs += SDL_GetTicksNS() - start;
    ++perf_.frames;
}

}  // namespace

float outputCurve(float c, float gamma) {
    const double x = std::pow(std::clamp(double(c), 0.0, 1.0), double(gamma));
    const double lin = x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);  // RB 0x8253DCC8
    return float(lin < 0.018 ? lin * 4.5 : 1.099 * std::pow(lin, 0.45) - 0.099);      // RB 0x8253DD78
}

const char* const kOutputCurveGlsl = R"(
vec3 gdOutputCurve(vec3 c, float gamma) {
    c = pow(clamp(c, 0.0, 1.0), vec3(gamma));
    vec3 lin = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
    return mix(lin * 4.5, 1.099 * pow(lin, vec3(0.45)) - 0.099, step(0.018, lin));
}
)";

void applyOutputGamma(SDL_Surface* s, float gamma) {
    if (!s || gamma <= 0) return;
    uint8_t lut[256];
    for (int i = 0; i < 256; ++i) lut[i] = uint8_t(std::lround(double(outputCurve(float(i / 255.0), gamma)) * 255.0));
    for (int y = 0; y < s->h; ++y) {
        uint8_t* p = static_cast<uint8_t*>(s->pixels) + size_t(y) * size_t(s->pitch);
        for (int x = 0; x < s->w; ++x, p += 4) p[0] = lut[p[0]], p[1] = lut[p[1]], p[2] = lut[p[2]];
    }
}

std::unique_ptr<RenderDevice> createCoreDevice(Backend b, SDL_Window* window, std::string& error) {
    auto device = std::make_unique<CoreDevice>(b, window);
    if (!device->init(error)) return nullptr;
    return device;
}

}  // namespace gfx
