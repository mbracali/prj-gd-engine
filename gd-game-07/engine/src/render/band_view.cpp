// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/band_view.h"

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <set>

#include "data/qbkey.h"
#include "render/camera.h"
#include "render/rmath.h"
#include "render/venue_view.h"

namespace {
// The band receives the shadow map (GH3's DynamicShadowReciever technique of
// the character shaders [C]); the speckles of the owner's 2026-11-04 report
// were the missing depth bias (VenueStage::shadowPass). GD07_NO_BAND_SHADOWS=1
// turns it off (development aid).
bool noBandShadows() {
    static const bool off = SDL_getenv("GD07_NO_BAND_SHADOWS") != nullptr;
    return off;
}

constexpr uint32_t K(const char* s) { return qbkey::key(s); }
constexpr int kMaxLights = 16;

using Vtx = gh3shader::Vertex;
const gfx::VertexLayout& layout() { return gh3shader::vertexLayout(); }

const char* kVertex = R"(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 3) in vec2 aUv;
layout(std140) uniform GdBandFrame {
    mat4 uViewProj;
    vec4 uEye;
    vec4 uParams;  // x: exposure, y: dynamic light scale, z: fill
};
out vec3 vPos;
out vec3 vNormal;
out vec2 vUv;
void main() {
    vPos = aPos;
    vNormal = aNormal;
    vUv = aUv;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)";

// The approximation of GH3's character templates (docs/band.md "Drawing"):
// colour map x (the group's ambient + its lights with N.L and the venue's
// fall-off and cones + a small fill).
// The material's cull: back faces culled unless its flags hold 8 or 256
// (docs/spec/gd07_hose_material.md 3, gd07_cas_hair_mouth.md 7-8), D3D's
// counter-clockwise back faces as the venue draws them. Drawn two-sided, the
// alpha-cut holes of a cut-out (Matty's ripped shirt, the hair cards) showed
// the dark inside faces (card 39). GD07_CUTOUT_LEGACY=1: both sides, always.
gfx::Cull cutoutCull(uint32_t matFlags) {
    static const bool legacy = SDL_getenv("GD07_CUTOUT_LEGACY") != nullptr;
    if (legacy || (matFlags & 0x108)) return gfx::Cull::None;
    return gfx::Cull::CounterClockwise;
}

// Card 274: a view drawn upside down (flipY: the crowd's atlas) turns the
// triangles' screen winding over, so the culled side turns too; culling the
// unflipped side there kept the far half's inside faces (lit from behind:
// the near-black peds with only a rim). GD07_CROWD_LIGHT_LEGACY=1: unturned.
gfx::Cull flipCull(gfx::Cull c, bool flipY) {
    static const bool legacy = [] {
        const char* e = SDL_getenv("GD07_CROWD_LIGHT_LEGACY");
        return e && e[0] == '1';
    }();
    if (!flipY || legacy || c == gfx::Cull::None) return c;
    return c == gfx::Cull::CounterClockwise ? gfx::Cull::Clockwise : gfx::Cull::CounterClockwise;
}

const char* kFragment = R"(
in vec3 vPos;
in vec3 vNormal;
in vec2 vUv;
layout(std140) uniform GdBandFrame {
    mat4 uViewProj;
    vec4 uEye;
    vec4 uParams;
};
layout(std140) uniform GdBandLights {
    vec4 uInfo;
    vec4 uAmbient;
    vec4 uL[64];
};
layout(std140) uniform GdBandMat {
    vec4 uMat;  // x: alpha reference, y: unlit
};
uniform sampler2D sDiffuse;
out vec4 fragColor;
void main() {
    vec4 tex = texture(sDiffuse, vUv);
    if (tex.a < uMat.x) discard;
    if (uMat.y > 0.5) {
        fragColor = tex;
        return;
    }
    vec3 n = normalize(vNormal);
    vec3 v = normalize(uEye.xyz - vPos);
    if (dot(n, v) < 0.0) n = -n;
    vec3 lit = uAmbient.rgb + vec3(uParams.z) * (0.6 + 0.4 * max(dot(n, v), 0.0));
    int count = int(uInfo.x);
    for (int i = 0; i < 16; ++i) {
        if (i >= count) break;
        vec4 p = uL[i * 4];
        vec4 d = uL[i * 4 + 1];
        vec4 c = uL[i * 4 + 2];
        vec4 cone = uL[i * 4 + 3];
        vec3 toL = p.xyz - vPos;
        float dist = length(toL);
        float att = 1.0 - smoothstep(d.w, max(c.w, d.w + 0.001), dist);
        vec3 l = p.w < 1.5 ? -d.xyz : toL / max(dist, 0.0001);
        float ndl = max(dot(n, l), 0.0);
        if (p.w > 2.5) {
            float cs = dot(-l, d.xyz);
            att *= smoothstep(cone.y, cone.x, cs);
        }
        lit += c.rgb * (ndl * att * uParams.y);
    }
    fragColor = vec4(tex.rgb * lit * uParams.x, tex.a);
}
)";

struct FrameUniforms {
    float viewProj[16];
    float eye[4];
    float params[4];
};
struct LightUniforms {
    float info[4];
    float ambient[4];
    float l[kMaxLights * 4][4];
};
struct MatUniforms {
    float mat[4];
};

float envFloat(const char* name, float fallback) {
    const char* v = SDL_getenv(name);
    return v ? float(std::atof(v)) : fallback;
}

}  // namespace

BandView::Look BandView::defaultLook() {
    Look l;
    l.exposure = envFloat("GD07_BAND_EXPOSURE", l.exposure);
    l.dyn = envFloat("GD07_BAND_DYN", l.dyn);
    l.fill = envFloat("GD07_BAND_FILL", l.fill);
    return l;
}

BandView::~BandView() { shutdown(); }

gfx::ProgramDesc BandView::programDesc() {
    gfx::ProgramDesc d;
    d.name = "band";
    d.vertex = kVertex;
    d.fragment = kFragment;
    d.uniformBlocks = {"GdBandFrame", "GdBandLights", "GdBandMat"};
    d.samplers = {"sDiffuse"};
    return d;
}

void BandView::shutdown() {
    if (!dev_) return;
    for (Member& m : members_) {
        if (m.vb) dev_->destroyBuffer(m.vb);
        if (m.ib) dev_->destroyBuffer(m.ib);
        for (gfx::TextureId t : m.textures) dev_->destroyTexture(t);
    }
    members_.clear();
    mats_.clear();
    gh3_.shutdown();
    if (program_) dev_->destroyProgram(program_);
    program_ = {};
    dev_ = nullptr;
}

void BandView::remove(int member) {
    if (!dev_ || member < 0 || size_t(member) >= members_.size()) return;
    Member& m = members_[size_t(member)];
    if (m.vb) dev_->destroyBuffer(m.vb);
    if (m.ib) dev_->destroyBuffer(m.ib);
    for (gfx::TextureId t : m.textures) dev_->destroyTexture(t);
    m = Member{};
}

bool BandView::prepare(gfx::RenderDevice& dev, const band::Model& model, std::unordered_map<uint32_t, gfx::TextureId>& made, double budgetMs) {
    if (dev_ && dev_ != &dev) return true;  // add() reports it
    dev_ = &dev;
    const uint64_t t0 = SDL_GetTicksNS();
    auto spent = [&] { return double(SDL_GetTicksNS() - t0) / 1e6 >= budgetMs; };
    if (!program_) {
        std::string error;
        program_ = dev.createProgram(programDesc(), error);
        if (!program_) return true;  // add() reports it
        if (lib_) gh3_.init(dev, lib_);
        if (spent()) return false;
    }
    for (const auto& [key, t] : model.textures) {
        if (made.count(key) || (t.usage != 0 && !gh3_.ready())) continue;
        std::string err;
        auto levels = t.texLevels();
        made[key] = dev.createTexture(t.desc(), levels.data(), err);  // a failed one stays 0: add() skips it
        if (spent()) return false;
    }
    // The programs (one GL link each, the first time a template is used).
    if (gh3_.ready())
        for (const band::Part& part : model.parts)
            for (const scene::Material& mat : part.scene.materials) {
                if (gh3_.has(mat.shader) && gh3_.has(mat.shader, matlib::DynamicShadowReceiver)) continue;
                // Asked ahead and settled a slice a frame (no-stutter rule):
                // compiled here at once they took 0.75 s for a CAS band.
                gh3_.request(mat.shader);
                gh3_.request(mat.shader, matlib::DynamicShadowReceiver);
            }
    return !gh3_.ready() || gh3_.settle();
}

int BandView::add(gfx::RenderDevice& dev, const band::Model& model, std::string& error,
                  const std::unordered_map<uint32_t, gfx::TextureId>* made) {
    if (dev_ && dev_ != &dev) {
        error = "band view: another device";
        return -1;
    }
    dev_ = &dev;
    if (!program_) {
        program_ = dev.createProgram(programDesc(), error);
        if (!program_) return -1;
        if (lib_) gh3_.init(dev, lib_);
    }
    Member mem;
    std::unordered_map<uint32_t, gfx::TextureId> tex, all;  // colour maps; every texture (GH3's shaders)
    for (const auto& [key, t] : model.textures) {
        if (t.usage != 0 && !gh3_.ready()) continue;  // the approximation: colour maps only [I: class 0]
        if (made)
            if (auto m = made->find(key); m != made->end()) {
                if (!m->second) continue;
                if (t.usage == 0) tex.emplace(key, m->second);
                all.emplace(key, m->second);
                mem.textures.push_back(m->second);
                continue;
            }
        std::string err;
        auto levels = t.texLevels();
        if (const gfx::TextureId id = dev.createTexture(t.desc(), levels.data(), err)) {
            if (t.usage == 0) tex.emplace(key, id);
            all.emplace(key, id);
            mem.textures.push_back(id);
        }
    }
    stats_.textures += tex.size();
    // Development aid: GD07_TEXDUMP=<hex key> writes that texture's top level
    // (PC blocks / texels as stored) to GD07_TEXDUMP_DIR/<key>_<w>x<h>_<fmt>.bin.
    if (const char* want = SDL_getenv("GD07_TEXDUMP"))
        for (const auto& [key, t] : model.textures)
            if (key == uint32_t(std::strtoul(want, nullptr, 16)) && !t.levels.empty()) {
                const char* dir = SDL_getenv("GD07_TEXDUMP_DIR");
                char path[512];
                std::snprintf(path, sizeof path, "%s/%08x_%dx%d_%s.bin", dir ? dir : ".", key, t.width, t.height, t.sourceFormat.c_str());
                if (std::FILE* f = std::fopen(path, "wb")) {
                    std::fwrite(t.levels[0].data(), 1, t.levels[0].size(), f);
                    std::fclose(f);
                }
            }
    std::vector<uint32_t> idx;
    for (const band::Part& part : model.parts) {
        const scene::Scene& sc = part.scene;
        for (const scene::Mesh& m : sc.meshes) {
            if (m.positions.empty() || m.indices.empty()) continue;
            const uint32_t base = uint32_t(mem.src.size());
            for (size_t k = 0; k < m.positions.size(); ++k) {
                SrcVertex v{};
                for (int j = 0; j < 3; ++j) {
                    v.pos[j] = m.positions[k][size_t(j)];
                    v.nrm[j] = k < m.normals.size() ? m.normals[k][size_t(j)] : 0.0f;
                    v.tan[j] = k < m.tangents[0].size() ? m.tangents[0][k][size_t(j)] : 0.0f;
                    v.bin[j] = k < m.binormals[0].size() ? m.binormals[0][k][size_t(j)] : 0.0f;
                }
                for (int ts = 0; ts < 7; ++ts)
                    if (k < m.texcoords[ts].size()) v.uv[ts][0] = m.texcoords[ts][k][0], v.uv[ts][1] = m.texcoords[ts][k][1];
                if (k < m.colors.size()) std::memcpy(v.col, m.colors[k].data(), 4);
                else v.col[0] = v.col[1] = v.col[2] = v.col[3] = 255;
                const auto& bi = k < m.blendIndices.size() ? m.blendIndices[k] : std::array<uint8_t, 4>{0, 0, 0, 0};
                const auto& bw = k < m.blendWeights.size() ? m.blendWeights[k] : std::array<float, 4>{1, 0, 0, 0};
                for (int j = 0; j < 3; ++j)
                    if (bw[size_t(j)] > 0) {
                        v.bones[v.count] = bi[size_t(j)];
                        v.weights[v.count] = bw[size_t(j)];
                        ++v.count;
                    }
                mem.src.push_back(v);
            }
            Mesh out;
            out.firstIndex = uint32_t(idx.size());
            for (const auto& t : m.triangles())
                for (uint32_t c : t) idx.push_back(base + c);
            out.indexCount = uint32_t(idx.size()) - out.firstIndex;
            if (!out.indexCount) continue;
            const scene::Material* mat = nullptr;
            for (const scene::Material& mm : sc.materials)
                if (mm.key == m.material) mat = &mm;
            if (const char* hide = SDL_getenv("GD07_HIDEMAT"); hide && mat && qbkey::name(mat->key).find(hide) != std::string::npos)
                continue;  // development aid: GD07_HIDEMAT=<name part> drops those meshes (card 25d)
            // Development aid (card 43): GD07_CHARLIGHT_DUMP=1, each mesh's vertex-colour range.
            if (static const bool dumpc = SDL_getenv("GD07_CHARLIGHT_DUMP") != nullptr; dumpc) {
                int lo[4] = {255, 255, 255, 255}, hi[4] = {0, 0, 0, 0};
                double sum[4] = {};
                for (size_t k = base; k < mem.src.size(); ++k)
                    for (int j = 0; j < 4; ++j) lo[j] = std::min<int>(lo[j], mem.src[k].col[j]), hi[j] = std::max<int>(hi[j], mem.src[k].col[j]), sum[j] += mem.src[k].col[j];
                const double nv = double(mem.src.size() - base);
                SDL_Log("charlight: vcol %-28s has %d verts %.0f r %d-%d/%.0f g %d-%d/%.0f b %d-%d/%.0f a %d-%d/%.0f", mat ? qbkey::name(mat->key).c_str() : "?", int(!m.colors.empty()), nv,
                        lo[0], hi[0], sum[0] / nv, lo[1], hi[1], sum[1] / nv, lo[2], hi[2], sum[2] / nv, lo[3], hi[3], sum[3] / nv);
            }
            if (mat) {
                // The colour map: the first class-0 texture (character templates put
                // the normal map first, a class-3 map last) [C data: the class bytes].
                bool any = false;
                for (uint32_t k : mat->textures) {
                    auto it = tex.find(k);
                    if (it != tex.end()) {
                        out.diffuse = it->second;
                        break;
                    }
                    if (model.textures.count(k)) any = true;
                }
                if (!out.diffuse && !any && !mat->textures.empty()) ++stats_.missingTextures;
                out.alphaRef = float(mat->e8 >> 24) / 255.0f;
                out.stencil = (mat->cc & 0x80) ? -1 : int8_t(mat->dc & 1);
                if (std::getenv("GD07_BANDMATLOG")) {
                    static std::set<uint32_t> seenM;
                    if (seenM.insert(mat->key).second) {
                        std::string tl;
                        for (uint32_t k : mat->textures) {
                            auto t = model.textures.find(k);
                            tl += " " + qbkey::name(k) + (t == model.textures.end() ? std::string("(missing)")
                                                                                     : "(" + t->second.sourceFormat + " u" + std::to_string(t->second.usage) + " " +
                                                                                           std::to_string(t->second.width) + "x" + std::to_string(t->second.height) + ")");
                        }
                        SDL_Log("bandmat: [%s] %s shader %s d8 %u cc 0x%x dc %u d0 0x%x d4 %.4f e8 0x%x ec 0x%x f0 0x%x c8 0x%x verts %zu tex%s",
                                model.member.profileName.c_str(), qbkey::name(mat->key).c_str(),
                                lib_ && lib_->find(mat->shader) ? lib_->find(mat->shader)->name.c_str() : "?", mat->d8, mat->cc, mat->dc, mat->d0, mat->d4, mat->e8,
                                mat->ec, mat->f0, mat->c8, m.positions.size(), tl.c_str());
                        for (size_t ci = 0; ci < mat->constsA.size(); ++ci)
                            SDL_Log("bandmat:   A%zu (%.3f %.3f %.3f %.3f)", ci, mat->constsA[ci][0], mat->constsA[ci][1], mat->constsA[ci][2], mat->constsA[ci][3]);
                        for (size_t ci = 0; ci < mat->constsB.size(); ++ci)
                            SDL_Log("bandmat:   B%zu (%.3f %.3f %.3f %.3f)", ci, mat->constsB[ci][0], mat->constsB[ci][1], mat->constsB[ci][2], mat->constsB[ci][3]);
                    }
                }
                // 823DC180: the blend from +0xd8 alone (+0xcc & 8 is cull none, which
                // the band always is); +0xcc & 0x40 turns the alpha test off [C].
                out.mode = mat->d8 == 1 ? Mode::Add : mat->d8 == 0 ? Mode::Opaque : Mode::Blend;
                if (mat->cc & 0x40) out.alphaRef = 0;
                out.blendMode = mat->d8, out.matFlags = mat->cc;
                // GH3's template: material constants and its textures in sampler order.
                if (gh3_.ready())
                    if (const gh3shader::Program* gp = gh3_.get(mat->shader)) {
                        out.receiver = gh3_.get(mat->shader, matlib::DynamicShadowReceiver);
                        if (SDL_getenv("GD07_BANDLIGHTLOG") && out.receiver) {
                            static std::set<uint32_t> seen;
                            if (seen.insert(mat->shader).second) {
                                const matlib::Template* tp = lib_ ? lib_->find(mat->shader) : nullptr;
                                SDL_Log("bandshader: %s base samplers 0x%04x cubes 0x%04x, receiver samplers 0x%04x cubes 0x%04x, textures %zu",
                                        tp ? tp->name.c_str() : "?", gp->samplers, gp->cubes, out.receiver->samplers, out.receiver->cubes, mat->textures.size());
                            }
                        }
                        Mat mm;
                        const float ref = out.mode == Mode::Opaque ? out.alphaRef : std::max(out.alphaRef, 0.02f);
                        gh3shader::fillMaterialConstants(*mat, ref > 0 ? ref : -1.0f, mm.consts);
                        for (size_t ti = 0; ti < mat->textures.size() && ti < 16; ++ti) {
                            auto it = all.find(mat->textures[ti]);
                            if (it != all.end()) mm.tex[ti] = it->second;
                        }
                        for (int k = 0; k < 16; ++k)
                            if ((gp->samplers >> k & 1) && !mm.tex[k]) mm.tex[k] = (gp->cubes >> k & 1) ? gh3_.whiteCube() : gh3_.white();
                        out.gh3 = gp;
                        out.mat = int(mats_.size());
                        mats_.push_back(mm);
                        ++stats_.gh3Meshes;
                    }
            }
            stats_.triangles += out.indexCount / 3;
            ++stats_.meshes;
            mem.meshes.push_back(out);
        }
    }
    if (mem.src.empty() || idx.empty()) {
        error = "band view: no geometry";
        return -1;
    }
    stats_.vertices += mem.src.size();
    mem.vb = dev.createBuffer(gfx::BufferKind::Vertex, mem.src.size() * sizeof(Vtx), nullptr, true);
    mem.ib = dev.createBuffer(gfx::BufferKind::Index, idx.size() * sizeof(uint32_t), idx.data(), false);
    // Opaque meshes first, then the blended ones (hair, lashes).
    std::stable_sort(mem.meshes.begin(), mem.meshes.end(), [](const Mesh& a, const Mesh& b) {
        return (a.mode != Mode::Opaque) < (b.mode != Mode::Opaque);
    });
    members_.push_back(std::move(mem));
    return int(members_.size() - 1);
}

void BandView::draw(const venue::CamPose& cam, const std::vector<Instance>& instances, const venue::Venue& v,
                    const std::vector<venue::LightState>& lights, const venue::LightShow& show) {
    if (!dev_ || !program_) return;
    gfx::RenderDevice& d = *dev_;
    const venue::Vec3 fwd = venue::rotate(cam.rot, {0, 0, 1});
    const venue::Vec3 up = venue::rotate(cam.rot, {0, 1, 0});
    const venue::Vec3 right = venue::rotate(cam.rot, {-1, 0, 0});
    gfx::Mat4 view;
    const venue::Vec3 rows[3] = {right, up, {-fwd[0], -fwd[1], -fwd[2]}};
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) view.at(r, c) = rows[r][size_t(c)];
        view.at(r, 3) = -(rows[r][0] * cam.pos[0] + rows[r][1] * cam.pos[1] + rows[r][2] * cam.pos[2]);
    }
    const float aspect = aspect_;
    const float hfov = cam.fov * 3.14159265f / 180.0f;
    const float yfov = 2.0f * std::atan(std::tan(hfov * 0.5f) / aspect);
    gfx::Mat4 proj = gfx::Mat4::perspective(yfov, aspect, 0.05f, 4000.0f, d.info().clipDepthZeroToOne);
    if (flipY_) proj.at(1, 1) = -proj.at(1, 1);
    proj.at(0, 2) -= VenueView::lensShiftX;  // the Enhanced backdrop's lens shift (0 otherwise)
    const gfx::Mat4 vp = proj * view;
    FrameUniforms fu{};
    std::memcpy(fu.viewProj, vp.m, sizeof fu.viewProj);
    fu.eye[0] = cam.pos[0], fu.eye[1] = cam.pos[1], fu.eye[2] = cam.pos[2];
    fu.params[0] = look_.exposure, fu.params[1] = look_.dyn, fu.params[2] = look_.fill;
    const gfx::UniformData frame = d.stageUniforms(&fu, sizeof fu);
    // GH3's shaders: the camera's engine constants (world = identity: the
    // vertices are skinned into world space).
    gfx::UniformData gframe;
    gh3shader::Globals globals;
    std::vector<gfx::UniformData> matVs(mats_.size()), matPs(mats_.size());
    if (!mats_.empty()) {
        if (shadowPass_) globals = *shadowPass_;
        else {
            gfx::Mat4 viewM;
            VenueView::cameraGlobals(cam, d.info().clipDepthZeroToOne, seconds_, globals, nullptr, aspect_, flipY_, &viewM);
            gh3shader::setShadowGlobals(globals, shadow_, viewM);  // as VenueView::draw's receivers
        }
        gframe = d.stageUniforms(&globals, sizeof globals);
    } else if (shadowPass_) {
        return;  // the approximation casts no shadows
    }

    gfx::DrawCall c;
    c.program = program_;
    c.layout = &layout();
    c.indices32 = true;
    c.uniforms[0] = frame;
    c.samplers[0] = {gfx::Filter::Trilinear, gfx::Wrap::Repeat, 0};
    c.state.cull = gfx::Cull::None;
    c.state.depthTest = true;
    c.state.depthFunc = gfx::CompareFunc::LessEqual;
    c.state.alphaWrite = writeAlpha_;
    size_t draws = 0;
    for (const Instance& in : instances) {
        if (in.member < 0 || size_t(in.member) >= members_.size() || !in.skin) continue;
        Member& m = members_[size_t(in.member)];
        // The member's lights, packed as the venue packs a group's [I: GH3's lightgroup per model].
        LightUniforms lu{};
        int n = 0;
        for (size_t i = 0; i < v.lights.size() && i < lights.size(); ++i) {
            const venue::Light& l = v.lights[i];
            const uint32_t grp = l.group ? l.group : K("none");
            if (std::find(in.lightGroups.begin(), in.lightGroups.end(), grp) == in.lightGroups.end() || l.vertexBake) continue;
            if (!l.createdAtStart && !(l.createdOn && show.flag(l.createdOn))) continue;
            const venue::LightState& s = lights[i];
            if (s.intensity <= 0) continue;
            if (l.type == venue::LightType::Prt) continue;  // its SH terms only reach GH3's shaders
            if (l.type == venue::LightType::Ambient) {
                for (size_t k = 0; k < 3; ++k) lu.ambient[k] += s.color[k] * s.intensity;
                continue;
            }
            if (n >= kMaxLights) continue;
            float* p = lu.l[n * 4];
            p[0] = l.pos[0], p[1] = l.pos[1], p[2] = l.pos[2];
            p[3] = l.type == venue::LightType::Directional ? 1.0f : l.type == venue::LightType::Point ? 2.0f : 3.0f;
            float* dd = lu.l[n * 4 + 1];
            dd[0] = l.dir[0], dd[1] = l.dir[1], dd[2] = l.dir[2], dd[3] = s.attenStart;
            float* cc = lu.l[n * 4 + 2];
            cc[0] = s.color[0] * s.intensity, cc[1] = s.color[1] * s.intensity, cc[2] = s.color[2] * s.intensity, cc[3] = s.attenEnd;
            float* cone = lu.l[n * 4 + 3];
            cone[0] = std::cos(l.hotspot * 0.5f * 3.14159265f / 180.0f);
            cone[1] = std::cos(std::max(l.field, l.hotspot + 0.1f) * 0.5f * 3.14159265f / 180.0f);
            ++n;
        }
        lu.info[0] = float(n);
        c.uniforms[1] = d.stageUniforms(&lu, sizeof lu);
        gfx::UniformData objData;
        if (!mats_.empty()) {
            std::vector<gh3shader::LightIn> lin;
            for (size_t i = 0; i < v.lights.size() && i < lights.size(); ++i) {
                const venue::Light& l = v.lights[i];
                bool serves = false;
                for (uint32_t gk : in.lightGroups) serves = serves || gh3shader::groupLights(l.group, gk);
                if (!serves) continue;
                if (!l.createdAtStart && !(l.createdOn && show.flag(l.createdOn))) continue;
                lin.push_back(gh3shader::lightIn(l, lights[i], &v));
                // Development aid (card 43): GD07_CHARLIGHT_FORCE=<name part>[,...] or "*" makes those lights candidates everywhere.
                if (static const char* force = SDL_getenv("GD07_CHARLIGHT_FORCE"); force) {
                    const std::string nm = qbkey::names().get(l.name), f = force;
                    size_t a = 0;
                    while (a <= f.size()) {
                        const size_t b = std::min(f.find(',', a), f.size());
                        const std::string part = f.substr(a, b - a);
                        if (part == "*" || (!part.empty() && nm.find(part) != std::string::npos)) lin.back().dynamic = true;
                        a = b + 1;
                    }
                }
            }
            if (lin.empty()) {
                // No venue (portraits): a neutral key light from the camera and an ambient fill.
                gh3shader::LightIn amb;
                amb.type = gh3shader::LightIn::Ambient;
                amb.color = {look_.portraitAmbient, look_.portraitAmbient, look_.portraitAmbient};
                gh3shader::LightIn keyl;
                keyl.type = gh3shader::LightIn::Directional;
                keyl.dir = gfx::normalize(gfx::Vec3{fwd[0], fwd[1] - 0.5f, fwd[2]});
                keyl.color = {look_.portraitKey, look_.portraitKey, look_.portraitKey};
                lin = {amb, keyl};
            }
            gh3shader::ObjectConstants obj;
            obj.setMatrix(gh3shader::kRegWorld, gfx::Mat4::identity(), 4);
            for (int r = 0; r < 4; ++r) {
                std::memcpy(obj.reg(gh3shader::kRegWorldView + r), globals.reg(gh3shader::kRegView + r), 16);
                std::memcpy(obj.reg(gh3shader::kRegWorldViewProj + r), globals.reg(gh3shader::kRegViewProj + r), 16);
            }
            // A model's query point: its origin (823E4F20: the world matrix's translation) [C].
            const bandanim::Vec centre = bandanim::xform(in.root, {0, 0, 0});
            gh3shader::lightObject(lin.data(), lin.size(), {centre.x, centre.y, centre.z}, obj);
            // Development aid (cards 32, 44): GD07_CHARLIGHT_ONLY=<term>[,<term>...] keeps those terms of the
            // rockers' light (key = key diffuse, sh, vert, spec = the 4 specular colours); "nospec" = all but spec.
            if (const char* only = SDL_getenv("GD07_CHARLIGHT_ONLY")) {
                const std::string o = only;
                const bool all = o == "nospec";
                auto keep = [&](const char* t) { return all ? std::strcmp(t, "spec") != 0 : ("," + o + ",").find(std::string(",") + t + ",") != std::string::npos; };
                auto zero = [&](int from, int to) {
                    for (int r = from; r < to; ++r) obj.set(r, 0, 0, 0, 0);
                };
                if (!keep("spec"))
                    for (int k = 0; k < 4; ++k) zero(gh3shader::kRegDirLight0 + 2 + 2 * k, gh3shader::kRegDirLight0 + 3 + 2 * k);
                if (!keep("key")) zero(gh3shader::kRegDirLight0 + 1, gh3shader::kRegDirLight0 + 2);
                if (!keep("sh")) zero(gh3shader::kRegShLight0, gh3shader::kRegShLight0 + 4);
                if (!keep("vert")) {
                    for (int i = 0; i < 4; ++i) obj.set(gh3shader::kRegPointLight + 4 * i + 1, 0, 0, 0, 0);
                    for (int i = 0; i < 5; ++i) obj.set(gh3shader::kRegSpotLight + 4 * i + 2, 0, 0, 0, 0);
                }
            }
            // Development aid (card 66): GD07_BANDSPOT_LOG=1, each member's light registers next to the
            // spec's table (ambient c160, SH c172..175, key c162, point colours c177+4i, spot rows c192..c211), every ~1 s.
            if (static const bool lg = SDL_getenv("GD07_BANDSPOT_LOG") != nullptr; lg) {
                static uint64_t last = 0;
                static std::set<int> seen;
                const uint64_t now = SDL_GetTicks();
                if (now - last > 1000) last = now, seen.clear();
                if (seen.insert(in.member).second) {
                    auto f = [&](int r) { return obj.reg(r); };
                    std::string t;
                    char b[160];
                    std::snprintf(b, sizeof b, "amb %.3f %.3f %.3f sh0 %.3f %.3f %.3f sh1-3 %.3f %.3f %.3f key %.3f %.3f %.3f", f(160)[0], f(160)[1], f(160)[2],
                                  f(172)[0], f(172)[1], f(172)[2], f(173)[0] + f(173)[1] + f(173)[2], f(174)[0] + f(174)[1] + f(174)[2],
                                  f(175)[0] + f(175)[1] + f(175)[2], f(162)[0], f(162)[1], f(162)[2]);
                    t += b;
                    for (int i = 0; i < 4; ++i)
                        if (const float* c = f(177 + 4 * i); c[0] || c[1] || c[2]) std::snprintf(b, sizeof b, " PT%d(%.3f %.3f %.3f)", i, c[0], c[1], c[2]), t += b;
                    for (int i = 0; i < 5; ++i) {
                        const float *p = f(193 + 4 * i), *c = f(194 + 4 * i), *a = f(195 + 4 * i);
                        if (!c[0] && !c[1] && !c[2]) continue;
                        std::snprintf(b, sizeof b, " S%d pos(%.2f %.2f %.2f) col(%.3f %.3f %.3f) p(%.1f %.4f %.3f %.1f)", i, p[0], p[1], p[2], c[0], c[1], c[2], a[0], a[1], a[2], a[3]);
                        t += b;
                    }
                    SDL_Log("bandspot: %u ms member %d at (%.2f %.2f %.2f) %s", unsigned(now), in.member, centre.x, centre.y, centre.z, t.c_str());
                }
            }
            // Development aid: GD07_BANDLIGHTLOG=1, each member's lights (every ~2 s).
            if (static const bool lg = SDL_getenv("GD07_BANDLIGHTLOG") != nullptr; lg) {
                static int frame = 0;
                if (in.member == 0) ++frame;
                if (frame % 120 == 1) {
                    std::string sline;
                    for (const auto& li : lin)
                        sline += " " + std::to_string(int(li.type)) + ":" + std::to_string(li.intensity).substr(0, 4) + "x" + std::to_string(li.color.x).substr(0, 4) + "," + std::to_string(li.color.y).substr(0, 4) +
                                 "," + std::to_string(li.color.z).substr(0, 4);
                    float amb[4], pl[4];
                    std::memcpy(amb, obj.reg(gh3shader::kRegAmbient), 16);
                    std::memcpy(pl, obj.reg(gh3shader::kRegAmbient + 1), 16);
                    SDL_Log("bandlight: member %d at (%.1f %.1f %.1f) lights %zu ambient reg (%.2f %.2f %.2f) next (%.2f %.2f %.2f):%s", in.member, centre.x,
                            centre.y, centre.z, lin.size(), amb[0], amb[1], amb[2], pl[0], pl[1], pl[2], sline.c_str());
                }
            }
            // Development aid (card 32): GD07_CHARLIGHT_DUMP=1, every member's light inputs
            // and the registers lightObject filled (key c161..163, specular slots, SH
            // c172..175, point / spot slots), every ~2 s.
            if (static const bool dump = SDL_getenv("GD07_CHARLIGHT_DUMP") != nullptr; dump) {
                static uint64_t last = 0;
                static int memberSeen = -1;
                const uint64_t now = SDL_GetTicks();
                if (now - last > 2000 || (memberSeen != in.member && now - last < 50)) {
                    if (now - last > 2000) last = now;
                    memberSeen = in.member;
                    SDL_Log("charlight: member %d at (%.2f %.2f %.2f), %zu lights, camera (%.2f %.2f %.2f) fwd (%.2f %.2f %.2f), root z (%.2f %.2f %.2f)", in.member, centre.x, centre.y, centre.z, lin.size(), cam.pos[0], cam.pos[1], cam.pos[2], fwd[0], fwd[1], fwd[2], in.root.m[2], in.root.m[6], in.root.m[10]);
                    size_t li = 0;
                    for (size_t i = 0; i < v.lights.size() && i < lights.size(); ++i) {
                        const venue::Light& l = v.lights[i];
                        bool serves = false;
                        for (uint32_t gk : in.lightGroups) serves = serves || gh3shader::groupLights(l.group, gk);
                        if (!serves || (!l.createdAtStart && !(l.createdOn && show.flag(l.createdOn)))) continue;
                        const gh3shader::LightIn& x = lin[li++];
                        const bool inBox = x.dynamic || (std::fabs(centre.x - x.boxCenter.x) <= x.boxHalf.x && std::fabs(centre.y - x.boxCenter.y) <= x.boxHalf.y &&
                                                         std::fabs(centre.z - x.boxCenter.z) <= x.boxHalf.z);
                        SDL_Log("charlight:   %-36s grp %-10s t%d i %.3f sp %.3f shd %.3f gs %.3f col %.3f %.3f %.3f dir %.2f %.2f %.2f pos %.2f %.2f %.2f vl %d nosh %d dyn %d sl %d box (%.2f %.2f %.2f)+-(%.2f %.2f %.2f) in %d",
                                qbkey::names().get(l.name).c_str(), qbkey::names().get(l.group).c_str(), int(x.type), x.intensity, x.specular, x.shadow, x.groupScale, x.color.x,
                                x.color.y, x.color.z, x.dir.x, x.dir.y, x.dir.z, x.pos.x, x.pos.y, x.pos.z, int(x.vertexLight), int(x.noSh),
                                int(x.dynamic), int(x.shadowLight), x.boxCenter.x, x.boxCenter.y, x.boxCenter.z, x.boxHalf.x, x.boxHalf.y, x.boxHalf.z, int(inBox));
                    }
                    std::set<std::string> progs;
                    for (const Mesh& mesh : m.meshes)
                        if (mesh.gh3) progs.insert(mesh.gh3->name + (mesh.receiver ? " / " + mesh.receiver->name : std::string()));
                    for (const std::string& pn : progs) SDL_Log("charlight:   program %s", pn.c_str());
                    std::set<int> matsSeen;
                    for (const Mesh& mesh : m.meshes) {
                        if (!mesh.gh3 || mesh.mat < 0 || !matsSeen.insert(mesh.mat).second) continue;
                        const float(*ps)[4] = mats_[size_t(mesh.mat)].consts.ps;
                        std::string t;
                        char b[64];
                        for (int k = 0; k < 16; ++k) {
                            std::snprintf(b, sizeof b, " c%d(%.2f %.2f %.2f %.2f)", k, ps[k][0], ps[k][1], ps[k][2], ps[k][3]);
                            t += b;
                        }
                        for (int k = 0; k < 3; ++k) t += mats_[size_t(mesh.mat)].tex[k].id == gh3_.white().id ? " s" + std::to_string(k) + "=WHITE" : "";
                        SDL_Log("charlight:   mat %d %s:%s", mesh.mat, mesh.gh3->name.c_str(), t.c_str());
                    }
                    for (int r = gh3shader::kRegAmbient; r < gh3shader::kRegSpotLight + 20; ++r) {
                        const float* f = obj.reg(r);
                        if (f[0] != 0 || f[1] != 0 || f[2] != 0 || f[3] != 0) SDL_Log("charlight:   c%d %.3f %.3f %.3f %.3f", r, f[0], f[1], f[2], f[3]);
                    }
                }
            }
            objData = d.stageUniforms(&obj, sizeof obj);
        }

        // CPU skinning into world space (once a frame: a second pass reuses it).
        const std::vector<bandanim::Mat34>& sk = *in.skin;
        if (!reuseSkin_) {
            scratch_.resize(m.src.size() * (sizeof(Vtx) / sizeof(float)));
            Vtx* out = reinterpret_cast<Vtx*>(scratch_.data());
            for (size_t i = 0; i < m.src.size(); ++i) {
                const SrcVertex& s = m.src[i];
                bandanim::Vec p{}, nn{}, tt{}, bb{};
                for (int j = 0; j < s.count; ++j) {
                    const size_t b = s.bones[j];
                    if (b >= sk.size()) continue;
                    const bandanim::Vec pj = bandanim::xform(sk[b], {s.pos[0], s.pos[1], s.pos[2]});
                    const bandanim::Vec nj = bandanim::xformDir(sk[b], {s.nrm[0], s.nrm[1], s.nrm[2]});
                    const float w = s.weights[j];
                    p.x += pj.x * w, p.y += pj.y * w, p.z += pj.z * w;
                    nn.x += nj.x * w, nn.y += nj.y * w, nn.z += nj.z * w;
                    if (!mats_.empty()) {
                        const bandanim::Vec tj = bandanim::xformDir(sk[b], {s.tan[0], s.tan[1], s.tan[2]});
                        const bandanim::Vec bj = bandanim::xformDir(sk[b], {s.bin[0], s.bin[1], s.bin[2]});
                        tt.x += tj.x * w, tt.y += tj.y * w, tt.z += tj.z * w;
                        bb.x += bj.x * w, bb.y += bj.y * w, bb.z += bj.z * w;
                    }
                }
                p = bandanim::xform(in.root, p);
                nn = bandanim::xformDir(in.root, nn);
                Vtx& o = out[i];
                o.pos[0] = p.x, o.pos[1] = p.y, o.pos[2] = p.z;
                o.nrm[0] = nn.x, o.nrm[1] = nn.y, o.nrm[2] = nn.z;
                if (!mats_.empty()) {
                    tt = bandanim::xformDir(in.root, tt);
                    bb = bandanim::xformDir(in.root, bb);
                    o.tan[0] = tt.x, o.tan[1] = tt.y, o.tan[2] = tt.z;
                    o.bin[0] = bb.x, o.bin[1] = bb.y, o.bin[2] = bb.z;
                }
                std::memcpy(o.col, s.col, 4);
                std::memcpy(o.uv, s.uv, sizeof o.uv);
            }
            d.updateBuffer(m.vb, 0, out, m.src.size() * sizeof(Vtx));
        }
        c.vertices = m.vb;
        c.indices = m.ib;
        for (const Mesh& mesh : m.meshes) {
            c.first = int(mesh.firstIndex);
            c.count = int(mesh.indexCount);
            if (shadowPass_ && (!mesh.gh3 || mesh.mode != Mode::Opaque)) continue;
            if (mesh.gh3) {
                gfx::DrawCall gc;
                gc.program = mesh.gh3->id;
                gc.layout = &layout();
                gc.vertices = m.vb;
                gc.indices = m.ib;
                gc.indices32 = true;
                gc.first = c.first, gc.count = c.count;
                const size_t mi = size_t(mesh.mat);
                if (!matVs[mi].staged) {
                    matVs[mi] = d.stageUniforms(mats_[mi].consts.vs, sizeof mats_[mi].consts.vs);
                    matPs[mi] = d.stageUniforms(mats_[mi].consts.ps, sizeof mats_[mi].consts.ps);
                }
                gc.uniforms[0] = gframe;
                gc.uniforms[1] = matVs[mi];
                gc.uniforms[2] = matPs[mi];
                gc.uniforms[3] = objData;
                for (int k = 0; k < 16; ++k) {
                    gc.textures[k] = mats_[mi].tex[k];
                    gc.samplers[k] = {gfx::Filter::Trilinear, gfx::Wrap::Repeat, 0};
                }
                if (shadow_ && !shadowPass_ && mesh.receiver && mesh.mode == Mode::Opaque && !noBandShadows()) {
                    gc.program = mesh.receiver->id;
                    for (int k = 0; k < 14; ++k)
                        if ((mesh.receiver->samplers >> k & 1) && !gc.textures[k]) gc.textures[k] = gh3_.white();
                    gc.textures[14] = shadow_.tex[0], gc.textures[15] = shadow_.tex[1];  // g_sampShadowMap0 / 1
                    if (SDL_getenv("GD07_BANDSHADOW_WHITE")) gc.textures[14] = gc.textures[15] = gh3_.white();  // development aid
                    gc.samplers[14] = gc.samplers[15] = {gfx::Filter::Nearest, gfx::Wrap::Clamp, 0};
                }
                gc.state.depthTest = true;
                gc.state.depthFunc = gfx::CompareFunc::LessEqual;
                gc.state.alphaWrite = writeAlpha_;
                gc.state.stencilTest = mesh.stencil >= 0 && !shadowPass_;
                gc.state.stencilFunc = gfx::CompareFunc::Always;
                gc.state.stencilRef = uint8_t(std::max<int>(0, mesh.stencil));
                gc.state.stencilWriteMask = gc.state.stencilTest ? 0xFF : 0;
                gc.state.stencilReplace = gc.state.stencilTest;
                {
                    // GH3's state for the material: its blend mode, and depth
                    // written unless +0xcc & 0x20 (the hair layers) [C 823DC180].
                    gfx::PipelineState ms = gc.state;
                    gh3shader::materialState(mesh.blendMode, mesh.matFlags, ms);
                    gc.state.blend = ms.blend, gc.state.src = ms.src, gc.state.dst = ms.dst, gc.state.op = ms.op;
                    gc.state.depthWrite = ms.depthWrite;
                    gc.state.depthFunc = ms.depthFunc;
                    gc.state.cull = shadowPass_ ? gfx::Cull::None : flipCull(cutoutCull(mesh.matFlags), flipY_);
                }
                d.draw(gc);
                ++draws;
                continue;
            }
            c.textures[0] = mesh.diffuse;
            MatUniforms mu{{mesh.mode == Mode::Opaque ? std::max(mesh.alphaRef, 0.0f) : std::max(mesh.alphaRef, 0.02f),
                            mesh.mode == Mode::Add ? 1.0f : 0.0f, 0, 0}};
            c.uniforms[2] = {&mu, sizeof mu};
            {
                gfx::PipelineState ms = c.state;
                gh3shader::materialState(mesh.blendMode, mesh.matFlags, ms);
                c.state.blend = ms.blend, c.state.src = ms.src, c.state.dst = ms.dst, c.state.op = ms.op;
                c.state.depthWrite = ms.depthWrite, c.state.depthFunc = ms.depthFunc;
                c.state.cull = shadowPass_ ? gfx::Cull::None : flipCull(cutoutCull(mesh.matFlags), flipY_);
            }
            d.draw(c);
            ++draws;
        }
    }
    stats_.drawsLastFrame = draws;
}
