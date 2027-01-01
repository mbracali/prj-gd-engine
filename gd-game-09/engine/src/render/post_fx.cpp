// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#include "render/post_fx.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "render/renderer.h"
#include "scene/world_objects.h"

namespace gfx {
namespace {

// The passes' shared constants (std140, vec4 members only).
struct PostBlock {
    float dof[4];          // x 1 / (zf - zb), y -zf / (zf - zb), z least blur, w most blur
    float bloom[4];        // x bloom intensity, y the UI plane (no post at or nearer this depth)
    float thresholds[4];   // gBloomColor: the bloom mask's weights (rgb) and offset (w)
    float colorXfm[3][4];  // rows: rgb select, w bias
    float noisePhase[4];
    float noiseScale[4];   // xy base scale, z the second layer's extra scale, w intensity
    float source[4];       // xy the source's texel size, z debug view
    float taps[16][4];     // blur taps: xy offset (uv), z weight
    float fog[4];          // the spotlight beams: gFogDensity.xy, gFogRange.x (FOG)
    float poster[4];       // x num_levels, y min_intensity (POSTERIZE)
    float mirror[4];       // x mirror, y mode (1 A: u > m, 0 B: u < m) (MIRROR)
    float trail[4];        // x threshold, y this frame's fade dt / duration (TRAILS)
    float hall[4];         // x scale s = 1 - 0.05 rate, y offset 0.025 rate, z mix, w solid (HALL)
    float hallColor[4];    // rgb, a 1 (HALL)
};

// GH2's DoPost sets the UI plane to 0.1 every frame [C] (0x82303E68: rnd
// +0x2b0 = 0x3dcccccd, then constant c28).
constexpr float kUiPlane = 0.1f;
// The DOF blur (0x82302308) [C]: 7 taps (0x827469F4) weighted 1/7, at
// these offsets times 0.666 (0x827469F0) low-resolution texels, across
// then down; the low-resolution buffer is 640x320 at 1280x720.
constexpr float kDofTaps[7] = {-2.5f, -1.5f, 0.0f, 1.5f, 2.5f, 3.5f, -3.5f};
constexpr float kDofSpread = 0.666f;
constexpr float kDofLowW = 640, kDofLowH = 320;

const char* kVertex = R"(
layout(location = 0) in vec2 aPos;
out vec2 vUv;
void main() {
    vUv = aPos * 0.5 + 0.5;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
)";

// Our GLSL for RB's postprocess / bloom / blur / downsample shaders.
const char* kFragment = R"(
in vec2 vUv;
out vec4 fragColor;
layout(std140) uniform GdPost {
    vec4 uDof;
    vec4 uBloom;
    vec4 uThresholds;
    vec4 uColorXfm[3];
    vec4 uNoisePhase;
    vec4 uNoiseScale;
    vec4 uSource;
    vec4 uTaps[16];
    vec4 uFog;
    vec4 uPoster;
    vec4 uMirror;
    vec4 uTrail;
    vec4 uHall;
    vec4 uHallColor;
};
const vec3 kLuminance = vec3(0.2125, 0.7154, 0.0721);

#if PASS_COLLAPSE
// The HDR buffer, unpacked (x 4) and box-filtered to the DOF buffer.
uniform sampler2D sSrc;
void main() {
    vec2 d = 0.5 * uSource.xy;
    vec3 sum = texture(sSrc, vUv + vec2(-d.x, -d.y)).rgb + texture(sSrc, vUv + vec2(d.x, -d.y)).rgb +
               texture(sSrc, vUv + vec2(-d.x, d.y)).rgb + texture(sSrc, vUv + vec2(d.x, d.y)).rgb;
    // gd09 C20: z -1, a float world buffer clamped as GH2's 10-bit one (each tap at 1).
    if (uSource.z < -0.5)
        sum = min(texture(sSrc, vUv + vec2(-d.x, -d.y)).rgb, vec3(1.0)) + min(texture(sSrc, vUv + vec2(d.x, -d.y)).rgb, vec3(1.0)) +
              min(texture(sSrc, vUv + vec2(-d.x, d.y)).rgb, vec3(1.0)) + min(texture(sSrc, vUv + vec2(d.x, d.y)).rgb, vec3(1.0));
    // (sum / 4) unpacked: x 4 for the world's buffer, x 1 for a panel's (C39).
    fragColor = vec4(sum * ((uSource.w > 0.0 ? uSource.w : 4.0) * 0.25), 0.0);
}
#elif PASS_BRIGHT
// RB's "bloom" pass (rgb x the bloom mask) on each full-size texel under
// this half-size pixel, averaged (RB then halves twice with a 2x2 box). The
// mask, sat(gBloomColor . (rgb, 1)), is what RB's scene shaders write in
// alpha from their unclamped colour; the stored colour is clamped [I].
uniform sampler2D sSrc;
vec3 bright(vec2 uv) {
    vec3 c = texture(sSrc, uv).rgb * (uSource.w > 0.0 ? uSource.w : 4.0);
    if (uThresholds.w < -150.0) return min(c, vec3(1.0)) * clamp(dot(uThresholds.rgb, c), 0.0, 1.0);  // gd09 C16: luminance / T
    if (uThresholds.w < -50.0) return min(c, vec3(1.0)) * uThresholds.rgb;  // rev 30's tinted bloom (bloomTint)
    float m = clamp(dot(uThresholds.rgb, c) + uThresholds.w, 0.0, 1.0);
    return min(c, vec3(1.0)) * m;
}
void main() {
    vec2 d = 0.5 * uSource.xy;
    fragColor = vec4(0.25 * (bright(vUv + vec2(-d.x, -d.y)) + bright(vUv + vec2(d.x, -d.y)) +
                             bright(vUv + vec2(-d.x, d.y)) + bright(vUv + vec2(d.x, d.y))), 1.0);
}
#elif PASS_BRIGHT4
// gd09 C18 (r10 3.2): level 0 of the pyramid, the scene to a quarter each
// way. Four bilinear taps at the 4x4 footprint's corners (each the mean of
// a 2x2 block, its rgb and its alpha), each tap's rgb times that tap's
// alpha, averaged. The alpha is the mask the scene shaders write,
// sat(rgb . (0.3, 0.59, 0.11) / T), from the unclamped colour; the stored
// rgb is clamped [I]. Here from 16 point fetches (the same means).
uniform sampler2D sSrc;
void main() {
    vec2 t = uSource.xy;
    float unpack = uSource.w > 0.0 ? uSource.w : 4.0;
    vec3 sum = vec3(0.0);
    for (int cy = 0; cy < 2; ++cy)
        for (int cx = 0; cx < 2; ++cx) {
            vec2 corner = vUv + vec2(cx == 0 ? -1.0 : 1.0, cy == 0 ? -1.0 : 1.0) * t;
            vec3 rgb = vec3(0.0);
            float a = 0.0;
            for (int j = 0; j < 4; ++j) {
                vec2 o = vec2((j & 1) == 0 ? -0.5 : 0.5, (j & 2) == 0 ? -0.5 : 0.5) * t;
                vec4 t4 = texture(sSrc, corner + o);
                vec3 c = t4.rgb * unpack;
                // gd09 C20 (r13 1.3): -300, the mask the scene's draws stored in alpha.
                float m = uThresholds.w < -250.0 ? t4.a : uThresholds.w < -150.0 ? clamp(dot(uThresholds.rgb, c), 0.0, 1.0) : 1.0;
                rgb += min(c, vec3(1.0));
                a += m;
            }
            sum += (rgb * 0.25) * (a * 0.25);
        }
    fragColor = vec4(sum * 0.25, 1.0);
}
#elif PASS_COMBINE
// gd09 C18 (r10 3.3): B = L0 + L1 + L2 (weight 1 each), times K =
// bloom_color.rgb x bloom_intensity (uThresholds.rgb, w 1); the composite
// screens it over the scene. (w 0: C16's levels averaged, times the
// normalised colour, the composite's gain x 3 summing them.)
uniform sampler2D sSrc;
uniform sampler2D sSrc2;
uniform sampler2D sSrc3;
void main() {
    vec3 s = texture(sSrc, vUv).rgb + texture(sSrc2, vUv).rgb + texture(sSrc3, vUv).rgb;
    fragColor = vec4(s * (uThresholds.w > 0.5 ? 1.0 : 1.0 / 3.0) * uThresholds.rgb, 1.0);
}
#elif PASS_COPY
uniform sampler2D sSrc;
void main() {
    fragColor = vec4(texture(sSrc, vUv).rgb, 1.0);
}
#elif PASS_DOWNSAMPLE
// A 2x2 box: one bilinear fetch between the four texels.
uniform sampler2D sSrc;
void main() {
    fragColor = texture(sSrc, vUv);
}
#elif PASS_BLUR
uniform sampler2D sSrc;
void main() {
    vec4 sum = vec4(0.0);
    for (int i = 0; i < NUM_TAPS + 1; ++i) sum += uTaps[i].z * texture(sSrc, vUv + uTaps[i].xy);
    fragColor = sum;
}
#else
// The final pass (RB's postprocess): unpack, then the world's effects in
// RB's order (docs/spec/gd09_postproc_fx.md section 2): the mirror on the
// sampling coordinate, the scene, DOF and bloom, posterize, the grain, then
// trails or the hall of time against the previous output, and the ColorXfm
// last.
uniform sampler2D sHdr;
uniform sampler2D sDofLow;
uniform sampler2D sDepth;
uniform sampler2D sBloom;
uniform sampler2D sLum;
uniform sampler2D sNoise;
uniform sampler2D sBeams;
uniform sampler2D sDensity;
uniform sampler2D sPrev;
vec3 colorXfm(vec3 c) {
#if COLORXFM
    return vec3(dot(uColorXfm[0].xyz, c) + uColorXfm[0].w, dot(uColorXfm[1].xyz, c) + uColorXfm[1].w,
                dot(uColorXfm[2].xyz, c) + uColorXfm[2].w);
#else
    return c;
#endif
}
void main() {
    vec2 uv = vUv;
#if MIRROR
    // Horizontal only, on u (section 2.3): mode A (m > 0.5) reflects the
    // part right of m, mode B (m <= 0.5) the part left of it, about x = m.
    // Everything below samples at the mirrored coordinate.
    {
        float m = uMirror.x;
        bool flip = uMirror.y > 0.5 ? uv.x > m : uv.x < m;
        if (flip) uv.x = 2.0 * m - uv.x;
    }
#endif
    vec4 c = texture(sHdr, uv);
    c.rgb *= uSource.w > 0.0 ? uSource.w : 4.0;  // the world's colours / 4; a panel's (beginUi) as they are
#if !HDR_OUT
    c.rgb = min(c.rgb, vec3(1.0));  // RB's world buffer holds 8 bits a channel [I]
#endif
    float z = texture(sDepth, uv).r;
    float blur = 0.0, lumFactor = 1.0;
    float outA = 1.0;
    if (z > uBloom.y) {
#if DOF
        blur = clamp(abs(z * uDof.x + uDof.y), uDof.z, uDof.w);
        c = mix(c, texture(sDofLow, uv), blur);
#endif
#if BLOOM
        if (uBloom.z > 0.5) {
            // gd09 C18 (r10 3.3): a screen blend, 1 - (1 - scene)(1 - B K)
            // (the same for a scene above 1 in HDR: what B K adds, x (1 - min(scene, 1))).
            vec3 bk = texture(sBloom, uv).rgb;
            c.rgb = c.rgb + bk * (1.0 - min(c.rgb, vec3(1.0)));
        } else {
            c.rgb += texture(sBloom, uv).rgb * uBloom.x;
        }
#endif
#if FOG
        // The spotlight beams (RB's postprocess variants with gFogDepth,
        // #2381 / #2397): the beam buffer (s12) x (gFogDensity.x +
        // gFogDensity.y x the density map's x (s6)) x gFogRange.x, added
        // after the bloom, before the grain and the ColorXfm [C].
        c.rgb += texture(sBeams, uv).rgb * (uFog.x + uFog.y * texture(sDensity, uv).x) * uFog.z;
#endif
#if POSTERIZE && !(HALL && POSTER_AFTER_HALL)
        // RB2's posterize (section 2.2) [C]: on the RGB vector's length, the
        // hue kept; lengths under min_intensity go down to a step of 1 / L.
        // (Test aids, uPoster.w: 1 quantises the lengths at or above
        // min_intensity instead, 2 each channel to floor(c L + z) / L.)
        if (uPoster.w > 1.5) {
            c.rgb = floor(clamp(c.rgb, 0.0, 1.0) * uPoster.x + uPoster.z) / uPoster.x;
        } else {
            float len = length(c.rgb);
            bool q = uPoster.w > 0.5 ? len >= uPoster.y : len < uPoster.y;
            if (len > 0.0 && q) c.rgb *= (floor(len * uPoster.x) / uPoster.x) / len;
        }
#endif
#if HALL
        // The hall of time (section 2.5) [C]: the previous output zoomed in
        // about the centre; "subject" pixels (something drawn into the depth
        // buffer [I: section 7.1]) show the scene, the rest the trail; the
        // ColorXfm then goes over both, so each older band has had it once
        // more. SOLID: the last subject area becomes the colour C; MIX: the
        // zoomed picture moves by mix towards C each step.
        {
            vec4 H = clamp(texture(sPrev, uv * uHall.x + uHall.y), 0.0, 1.0);
            vec4 C = vec4(uHallColor.rgb, 1.0);
            bool subject = z < 0.99999;
            if (uHall.w > 0.5) {
                vec3 trail = mix(C.rgb, H.rgb, H.a);
                c.rgb = subject ? c.rgb : trail;
                outA = subject ? 0.0 : 1.0;
            } else {
                vec4 trail = mix(H, C, uHall.z);
                c.rgb = subject ? c.rgb : trail.rgb;
                outA = subject ? 1.0 : trail.a;
            }
        }
#endif
#if POSTERIZE && HALL && POSTER_AFTER_HALL
        // C38 (PostProc spec rev 3, traced on video_02's tiger shots): with
        // hall of time, posterize runs on the picked value, so trail pixels
        // are quantised again every step (then the grain, the ColorXfm).
        // RB2's posterize (section 2.2) [C]: on the RGB vector's length, the
        // hue kept; lengths under min_intensity go down to a step of 1 / L.
        // (Test aids, uPoster.w: 1 quantises the lengths at or above
        // min_intensity instead, 2 each channel to floor(c L + z) / L.)
        if (uPoster.w > 1.5) {
            c.rgb = floor(clamp(c.rgb, 0.0, 1.0) * uPoster.x + uPoster.z) / uPoster.x;
        } else {
            float len = length(c.rgb);
            bool q = uPoster.w > 0.5 ? len >= uPoster.y : len < uPoster.y;
            if (len > 0.0 && q) c.rgb *= (floor(len * uPoster.x) / uPoster.x) / len;
        }
#endif
#if NOISE
        // C36 (rev 2, traced): after the hall-of-time choice, so trail
        // pixels get the grain too, then the ColorXfm.
        // The film grain: two layers of the noise map multiplied, then an
        // overlay blend (2cn below half, 1 - 2(1 - c)(1 - n) above) mixed
        // in by the intensity (postprocess 0x16).
        vec3 n0 = texture(sNoise, (uv + uNoisePhase.xy) * uNoiseScale.xy).rgb;
        vec3 n1 = texture(sNoise, (uv + uNoisePhase.zw) * uNoiseScale.xy * uNoiseScale.z).rgb;
        vec3 n = n0 * n1;
        vec3 over = mix(2.0 * c.rgb * n, 1.0 - 2.0 * (1.0 - c.rgb) * (1.0 - n), step(vec3(0.5), c.rgb));
        c.rgb = mix(c.rgb, over, uNoiseScale.w);
#endif
        c.rgb = colorXfm(c.rgb);
#if TRAILS
        // Trails (section 2.4) [C]: the previous output at this coordinate,
        // faded linearly (dt / duration), held where it is brighter than
        // this frame's (after the ColorXfm) and above the threshold.
        {
            vec3 cur = clamp(c.rgb, 0.0, 1.0);
            vec3 p = texture(sPrev, uv).rgb - uTrail.y;
            float pb = (p.r + p.g + p.b) / 3.0;
            if (pb <= uTrail.x) pb = 0.0;
            float cb = (cur.r + cur.g + cur.b) / 3.0;
            if (pb > cb) {
                c.rgb = p;
                outA = 1.0;
            } else {
                c.rgb = cur;
                outA = 0.0;
            }
        }
#endif
#if LUMMAP
        // A tone curve over luminance / 4; above 1 it is divided out, so
        // the brightest white stays neutral.
        float l = dot(c.rgb, kLuminance) * 0.25;
        lumFactor = texture(sLum, vec2(l, 0.5)).r;
        if (l > 1.0) lumFactor /= l;
        c.rgb *= lumFactor;
#endif
    }
#if DEBUG
    int view = int(uSource.z + 0.5);
    if (view == 1) {
        c = vec4(texture(sBloom, vUv).rgb, 1.0);
    } else if (view == 2) {
        c = vec4(vec3(blur), 1.0);
    } else if (view == 3) {
        c = vec4(vec3(lumFactor * 0.5), 1.0);
    } else {
        c = texture(sDofLow, vUv);
    }
#endif
#if HDR_OUT
    fragColor = vec4(max(c.rgb, 0.0), outA);  // Enhanced > HDR: highlights above 1.0 go on to the port's tone map
#else
    fragColor = vec4(clamp(c.rgb, 0.0, 1.0), outA);  // alpha: the next frame's history mask (trails, hall of time)
#endif
}
#endif
)";

const VertexLayout& triangleLayout() {
    static const VertexLayout layout = [] {
        VertexLayout l;
        l.stride = 8;
        l.attribs[0] = {0, 2, AttribType::Float, 0};
        return l;
    }();
    return layout;
}

}  // namespace

namespace {
bool uiBloomLegacy() {
    static const bool v = SDL_getenv("GD09_UIBLOOM_LEGACY") != nullptr;
    return v;
}
}  // namespace

PostProcState postProcState(const scene::PostProc& pp, const std::function<TextureId(const std::string&)>& texture) {
    PostProcState s;
    s.bloomColor = pp.bloomColor;
    s.bloomThreshold = pp.bloomThreshold;
    s.bloomSize = pp.bloomSize;
    s.bloomIntensity = pp.bloomIntensity;
    s.luminanceMap = pp.luminanceMap.empty() ? TextureId{} : texture(pp.luminanceMap);
    s.colorXfm = pp.colorXfm;
    s.hasParams = true;
    s.hue = pp.hue, s.saturation = pp.saturation, s.lightness = pp.lightness, s.contrast = pp.contrast, s.brightness = pp.brightness;
    s.levels = pp.levels;
    // The ColorXfm's switch (docs/spec/gd09_postproc_fx.md section 2) [C]:
    // on when hue, saturation, lightness, contrast or brightness is not 0, or
    // the levels (quantised to 8 bits) are not in 0..1 -> out 0..1; then the
    // stored matrix is used as stored (section 3; the game rebuilds it only
    // when a property is set, and the stored ones match that rebuild).
    {
        auto q = [](float v) { return int(std::lround(double(v) * 255.0)); };
        bool levels = false;
        for (size_t c = 0; c < 3; ++c)
            levels = levels || q(pp.levels[0][c]) != 0 || q(pp.levels[1][c]) != 255 || q(pp.levels[2][c]) != 0 || q(pp.levels[3][c]) != 255;
        s.xfmOn = pp.hue != 0 || pp.saturation != 0 || pp.lightness != 0 || pp.contrast != 0 || pp.brightness != 0 || levels;
    }
    // C36 (rev 2, section 3): no per-look exception. A venue PropAnim key on
    // a colour parameter rebuilt the matrix (scene::rebuildColorXfm; video_
    // 01's [verse] at 0.00 s turns musicvideo1_standard's stored grey gain
    // 4.85 into identity); the transform stays on then, so the flicker
    // still scales it (the trace: identity x 0.90 .. 0.98).
    if (pp.xfmRebuilt) s.xfmOn = true;
    if (!s.xfmOn) s.colorXfm = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    s.flickerIntensity = pp.flickerIntensity;
    s.flickerSecs = pp.flickerSecs;
    s.noiseBaseScale = pp.noiseBaseScale;
    s.noiseTopScale = pp.noiseTopScale;
    s.noiseIntensity = pp.noiseIntensity;
    s.noiseStationary = pp.noiseStationary;
    s.noiseMap = pp.noiseMap.empty() ? TextureId{} : texture(pp.noiseMap);
    s.emulateFps = pp.emulateFps;
    s.posterLevels = pp.posterLevels, s.posterMin = pp.posterMin;
    s.mirror = pp.mirror;
    s.trailThreshold = pp.trailThreshold, s.trailDuration = pp.trailDuration;
    s.hallRate = pp.hallRate, s.hallMix = pp.hallMix, s.hallSolid = pp.hallSolid;
    s.hallColor = {pp.hallColor[0], pp.hallColor[1], pp.hallColor[2]};
    // The Beatles' rev 30 (scene/world_objects.cpp readPostProc30): its
    // bloom tinted, at a blur size of ours (10) and twice the record's
    // intensity [I: fitted on the main menu against ref_07_main_menu: the
    // region means' mean difference 26.8 without the bloom, 13.9 at x1,
    // 5.2 at x2, 11.2 at x3; the record's size field is not identified].
    // GD09_BLOOM30_SIZE=<n> / GD09_BLOOM30_GAIN=<x> try others.
    // gd09 C16 (r9 5.2): rev 30's bloom is the pyramid; GD09_BLOOM30_LEGACY=1: the fitted tinted bloom below.
    static const bool bloomFitLegacy = SDL_getenv("GD09_BLOOM30_LEGACY") != nullptr;
    if (pp.version == 30 && !bloomFitLegacy) s.bloomPyramid = true;
    if (pp.version == 30 && bloomFitLegacy) {
        static const float size30 = SDL_getenv("GD09_BLOOM30_SIZE") ? float(SDL_atof(SDL_getenv("GD09_BLOOM30_SIZE"))) : 10.0f;
        static const float gain30 = SDL_getenv("GD09_BLOOM30_GAIN") ? float(SDL_atof(SDL_getenv("GD09_BLOOM30_GAIN"))) : 2.0f;
        s.bloomTint = true;
        s.bloomSize = size30;
        s.bloomIntensity *= gain30;
        s.bloomGain30 = gain30;
        // C10: a threshold above the main menu's 8 blooms nothing: the story
        // chapter screens' 02testC.pp (threshold 10, intensity 6) blew the
        // Cavern out in yellow; without its bloom the chapter select and its
        // song list match xref 40 / 41 [I: measured, whole-frame mean difference 88.5 / 21.8
        // with it, 1.4 / 1.5 without]. GD09_BLOOM30_THRESH_LEGACY=1: it blooms.
        static const bool threshLegacy = SDL_getenv("GD09_BLOOM30_THRESH_LEGACY") != nullptr;
        if (!threshLegacy && pp.bloomThreshold > 8.0f) s.bloomIntensity = 0;
    }
    return s;
}

// PostProcBlendTask's lerp (RB 0x82209D08): every number but the bloom
// threshold, the stationary flag and the maps (the destination's).
PostProcState blendPostProc(const PostProcState& from, const PostProcState& to, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto mix = [t](float a, float b) { return a + (b - a) * t; };
    PostProcState s = to;
    for (size_t i = 0; i < s.bloomColor.size(); ++i) s.bloomColor[i] = mix(from.bloomColor[i], to.bloomColor[i]);
    s.bloomSize = mix(from.bloomSize, to.bloomSize);
    s.bloomIntensity = mix(from.bloomIntensity, to.bloomIntensity);
    for (size_t i = 0; i < s.colorXfm.size(); ++i) s.colorXfm[i] = mix(from.colorXfm[i], to.colorXfm[i]);
    for (size_t i = 0; i < s.noiseBaseScale.size(); ++i) s.noiseBaseScale[i] = mix(from.noiseBaseScale[i], to.noiseBaseScale[i]);
    s.noiseTopScale = mix(from.noiseTopScale, to.noiseTopScale);
    s.noiseIntensity = mix(from.noiseIntensity, to.noiseIntensity);
    s.emulateFps = mix(from.emulateFps, to.emulateFps);
    s.xfmOn = to.xfmOn || (t < 1 && from.xfmOn);
    return s;
}

// gd09 C22 (docs/spec/gd09_r14_dreamscape_rules.md section 1) [C]: the
// Beatles director's postproc_interp(from, to, t): every number lerped (the
// colour transform's stored 3x4, the bloom's colour / intensity /
// threshold, the flicker, the grain, the frame rate, posterize, the mirror,
// trails, the hall of time); every other field (maps, flags, the colour
// transform's switch) is `to`'s once t > 0, else `from`'s.
//
// gd09 C23 (docs/spec/gd09_r15_postproc_blend_triggers.md section 1) [C:
// two traced frames]: the colour transform's PARAMETERS (hue, saturation,
// lightness, contrast, brightness, the four level colours) are lerped and
// the matrix rebuilt from them (scene::buildColorXfm), not the stored
// matrices lerped; the bloom threshold is not written (the director's
// sticky one, section 2); bloom colour and intensity are lerped apart (K
// = colour x intensity in the pass); the hall of time is `from`'s (rate 0
// when `from` has none), not lerped. GD09_PPPARAMBLEND_LEGACY=1: C22's lerp.
PostProcState interpPostProc(const PostProcState& from, const PostProcState& to, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    if (t <= 0) return from;
    static const bool paramLegacy = SDL_getenv("GD09_PPPARAMBLEND_LEGACY") != nullptr;
    auto mix = [t](float a, float b) { return a + (b - a) * t; };
    PostProcState s = to;
    for (size_t i = 0; i < s.bloomColor.size(); ++i) s.bloomColor[i] = mix(from.bloomColor[i], to.bloomColor[i]);
    s.bloomThreshold = paramLegacy ? mix(from.bloomThreshold, to.bloomThreshold) : from.bloomThreshold;
    s.bloomSize = mix(from.bloomSize, to.bloomSize);
    s.bloomIntensity = mix(from.bloomIntensity, to.bloomIntensity);
    if (!paramLegacy && from.hasParams && to.hasParams) {
        s.hue = mix(from.hue, to.hue), s.saturation = mix(from.saturation, to.saturation), s.lightness = mix(from.lightness, to.lightness);
        s.contrast = mix(from.contrast, to.contrast), s.brightness = mix(from.brightness, to.brightness);
        for (size_t l = 0; l < 4; ++l)
            for (size_t c = 0; c < 4; ++c) s.levels[l][c] = mix(from.levels[l][c], to.levels[l][c]);
        std::array<float, 9> A;
        std::array<float, 3> b;
        scene::buildColorXfm(s.hue, s.saturation, s.lightness, s.contrast, s.brightness, s.levels[0], s.levels[1], s.levels[2], s.levels[3], A, b);
        for (size_t i = 0; i < 9; ++i) s.colorXfm[i] = A[i];
        for (size_t i = 0; i < 3; ++i) s.colorXfm[9 + i] = b[i];
        // The switch from the lerped parameters (postProcState's rule), or
        // either side's forced-on transform (a keyed rebuild).
        auto q = [](float v) { return int(std::lround(double(v) * 255.0)); };
        bool levels = false;
        for (size_t c = 0; c < 3; ++c)
            levels = levels || q(s.levels[0][c]) != 0 || q(s.levels[1][c]) != 255 || q(s.levels[2][c]) != 0 || q(s.levels[3][c]) != 255;
        s.xfmOn = s.hue != 0 || s.saturation != 0 || s.lightness != 0 || s.contrast != 0 || s.brightness != 0 || levels || from.xfmOn || to.xfmOn;
    } else {
        // A transform that is off draws as identity (postProcState), so the
        // lerp runs between what each side shows.
        for (size_t i = 0; i < s.colorXfm.size(); ++i) s.colorXfm[i] = mix(from.colorXfm[i], to.colorXfm[i]);
        // The switch is to's, but a transform on either side must still draw
        // while it fades (the identity side contributes identity) [I].
        s.xfmOn = to.xfmOn || from.xfmOn;
    }
    for (size_t i = 0; i < 2; ++i) {
        s.flickerIntensity[i] = mix(from.flickerIntensity[i], to.flickerIntensity[i]);
        s.flickerSecs[i] = mix(from.flickerSecs[i], to.flickerSecs[i]);
        s.noiseBaseScale[i] = mix(from.noiseBaseScale[i], to.noiseBaseScale[i]);
    }
    s.noiseTopScale = mix(from.noiseTopScale, to.noiseTopScale);
    s.noiseIntensity = mix(from.noiseIntensity, to.noiseIntensity);
    s.emulateFps = mix(from.emulateFps, to.emulateFps);
    s.posterLevels = mix(from.posterLevels, to.posterLevels), s.posterMin = mix(from.posterMin, to.posterMin);
    s.mirror = mix(from.mirror, to.mirror);
    s.trailThreshold = mix(from.trailThreshold, to.trailThreshold), s.trailDuration = mix(from.trailDuration, to.trailDuration);
    if (paramLegacy) {
        s.hallRate = mix(from.hallRate, to.hallRate), s.hallMix = mix(from.hallMix, to.hallMix);
        for (size_t i = 0; i < 3; ++i) s.hallColor[i] = mix(from.hallColor[i], to.hallColor[i]);
    } else if (from.hallRate == 0) {
        s.hallRate = 0;
    } else {
        s.hallRate = from.hallRate, s.hallMix = from.hallMix, s.hallColor = from.hallColor, s.hallSolid = from.hallSolid;
    }
    return s;
}

// Rnd::SetDOF, DX 0x82302728 [C]: on when max_blur > 0; blur_depth at least
// 0.001; the focus and the point focus * (1 - blur_depth) become depth
// buffer values (0 when nearer than the near plane).
DofState DofState::fromShot(float focusDistance, float blurDepth, float maxBlur, float nearPlane, float farPlane) {
    DofState d;
    d.on = maxBlur > 0;
    d.focusDistance = focusDistance;
    d.blurDepth = std::max(blurDepth, 0.001f);
    d.maxBlur = maxBlur;
    d.nearPlane = nearPlane, d.farPlane = farPlane;
    return d;
}

PostFx::PostFx(Renderer& renderer) : renderer_(renderer), device_(renderer.device()) {
    const char* off = SDL_getenv("GD09_POST");  // development aid: GD09_POST=0 draws the world without post-processing
    disabled_ = off && std::strcmp(off, "0") == 0;
    // Development aid: GD09_POST_DEBUG=bloom|dof|lum|doflow shows the bloom
    // buffer, the DOF blend, the luminance map's factor (x 0.5) or the DOF
    // buffer instead of the world.
    if (const char* d = SDL_getenv("GD09_POST_DEBUG")) {
        const std::string v = d;
        debug_ = v == "bloom" ? 1 : v == "dof" ? 2 : v == "lum" ? 3 : v == "doflow" ? 4 : 0;
    }
    const float tri[6] = {-1, -1, 3, -1, -1, 3};
    triangle_ = device_.createBuffer(BufferKind::Vertex, sizeof tri, tri, false);
    // The renderer's noise map (GH2's own, rnd +0x29c, is not on the disc
    // [I]): 64x64 white noise.
    std::vector<uint8_t> px(64 * 64 * 4);
    uint32_t r = 0x9e3779b9u;
    for (uint8_t& v : px) {
        r ^= r << 13, r ^= r >> 17, r ^= r << 5;
        v = uint8_t(r >> 24);
    }
    stationaryPhase_ = {random(), random()};
    TexLevel level{px.data(), px.size()};
    std::string error;
    noise_ = device_.createTexture({64, 64, 1, TexFormat::RGBA8, TexKind::Tex2D}, &level, error);
}

PostFx::~PostFx() {
    destroyTargets();
    for (auto& [key, p] : programs_)
        if (p) device_.destroyProgram(p);
    if (triangle_) device_.destroyBuffer(triangle_);
    if (noise_) device_.destroyTexture(noise_);
}

void PostFx::destroyTargets() {
    historyValid_ = false;
    for (TargetId* t : {&hdr_, &dofA_, &dofB_, &bloomHalf_, &bloomA_, &bloomB_, &bloomL2a_, &bloomL2b_, &bloomL3a_, &bloomL3b_, &bloomSum_, &ldr_, &ldrPrev_}) {
        if (*t) device_.destroyTarget(*t);
        *t = {};
    }
    w_ = h_ = 0;
}

bool PostFx::ensureTargets(int w, int h) {
    const bool f16 = settings_.hdr != 0;
    if (hdr_ && w == w_ && h == h_ && f16 == worldF16_) return true;
    destroyTargets();
    std::string error;
    // Enhanced > HDR: the world and depth-of-field buffers in floating point
    // (the same colours / 4, kept above 1.0 and finer).
    worldF16_ = f16;
    if (f16) {
        hdr_ = device_.createTarget(TargetDesc{w, h, true, TargetFormat::RGBA16F}, error);
        if (!hdr_) SDL_Log("post: no RGBA16F world buffer for HDR (%s); using GH2's", error.c_str());
    }
    // gd09 C20 (r13 1.3): the stored bloom mask needs an alpha of 8 bits or
    // more: RGBA16F, its colours clamped at 1 where they are read (the
    // composite, the DOF collapse, the bloom's level 0), as GH2's 10-bit
    // buffer clamps them. GD09_BLOOMMASK_LEGACY=1: GH2's buffer, the mask
    // from the colour.
    static const bool maskLegacy = SDL_getenv("GD09_BLOOMMASK_LEGACY") != nullptr;
    storedMask_ = false;
    if (!hdr_ && !maskLegacy) {
        hdr_ = device_.createTarget(TargetDesc{w, h, true, TargetFormat::RGBA16F}, error);
        if (!hdr_) SDL_Log("post: no RGBA16F world buffer for the bloom mask (%s); the mask from the colour", error.c_str());
    }
    if (hdr_ && !maskLegacy) storedMask_ = true;
    // GH2's buffer is 2:10:10:10 [C] (colours / 4 by the HDR key); RGBA8
    // keeps the same scale where 10-bit targets fail.
    if (!hdr_) hdr_ = device_.createTarget(TargetDesc{w, h, true, TargetFormat::RGB10A2}, error);
    hdr10_ = bool(hdr_);
    if (!hdr_) {
        SDL_Log("post: no 10-bit HDR buffer (%s); using 8 bits", error.c_str());
        hdr_ = device_.createTarget(TargetDesc{w, h, true, TargetFormat::RGBA8}, error);
    }
    const int hw = std::max(1, w / 2), hh = std::max(1, h / 2), qw = std::max(1, w / 4), qh = std::max(1, h / 4);
    // The DOF and bloom buffers are 8-bit in GH2 (the screen's format, 0x821D5E30) [I]: they clamp at 1.
    const TargetFormat dofFormat = f16 ? TargetFormat::RGBA16F : TargetFormat::RGBA8;
    // gd09 C16 (r9 5.1): the DOF buffer is a quarter of the picture
    // (W/4 x H/4). GD09_DOF_LEGACY=1: half (640 x 320 at 720p's scale).
    static const bool dofLegacy = SDL_getenv("GD09_DOF_LEGACY") != nullptr;
    const int dw = dofLegacy ? hw : qw, dh = dofLegacy ? hh : qh;
    dofW_ = dw, dofH_ = dh;
    dofA_ = device_.createTarget(TargetDesc{dw, dh, false, dofFormat}, error);
    dofB_ = device_.createTarget(TargetDesc{dw, dh, false, dofFormat}, error);
    if (f16 && (!dofA_ || !dofB_)) {
        if (dofA_) device_.destroyTarget(dofA_);
        if (dofB_) device_.destroyTarget(dofB_);
        dofA_ = device_.createTarget(TargetDesc{dw, dh, false, TargetFormat::RGBA8}, error);
        dofB_ = device_.createTarget(TargetDesc{dw, dh, false, TargetFormat::RGBA8}, error);
    }
    bloomHalf_ = device_.createTarget(TargetDesc{hw, hh, false, TargetFormat::RGBA8}, error);
    bloomA_ = device_.createTarget(TargetDesc{qw, qh, false, TargetFormat::RGBA8}, error);
    bloomB_ = device_.createTarget(TargetDesc{qw, qh, false, TargetFormat::RGBA8}, error);
    {
        const int w16 = std::max(1, w / 16), h16 = std::max(1, h / 16), w64 = std::max(1, w / 64), h64 = std::max(1, h / 64);
        bloomL2a_ = device_.createTarget(TargetDesc{w16, h16, false, TargetFormat::RGBA8}, error);
        bloomL2b_ = device_.createTarget(TargetDesc{w16, h16, false, TargetFormat::RGBA8}, error);
        bloomL3a_ = device_.createTarget(TargetDesc{w64, h64, false, TargetFormat::RGBA8}, error);
        bloomL3b_ = device_.createTarget(TargetDesc{w64, h64, false, TargetFormat::RGBA8}, error);
        bloomSum_ = device_.createTarget(TargetDesc{qw, qh, false, TargetFormat::RGBA8}, error);
    }
    if (!hdr_ || !dofA_ || !dofB_ || !bloomHalf_ || !bloomA_ || !bloomB_) {
        SDL_Log("post: cannot make the buffers (%s); post-processing off", error.c_str());
        destroyTargets();
        return false;
    }
    w_ = w, h_ = h;
    return true;
}

ProgramDesc PostFx::describe(Pass pass, uint32_t key) {
    ProgramDesc d;
    d.vertex = kVertex;
    d.fragment = kFragment;
    d.uniformBlocks = {"GdPost"};
    auto def = [&](const char* name, int v) { d.defines += std::string("#define ") + name + " " + std::to_string(v) + "\n"; };
    // Every switch is defined (OpenGL ES rejects undefined names in #if).
    def("PASS_COLLAPSE", pass == Pass::Collapse);
    def("PASS_BRIGHT", pass == Pass::Bright);
    def("PASS_DOWNSAMPLE", pass == Pass::Downsample);
    def("PASS_BLUR", pass == Pass::Blur7 || pass == Pass::Blur15);
    def("PASS_COPY", pass == Pass::Copy);
    def("PASS_COMBINE", pass == Pass::Combine);
    def("PASS_BRIGHT4", pass == Pass::Bright4);
    switch (pass) {
    case Pass::Bright4:
        d.name = "bloom_level0";
        d.samplers = {"sSrc"};
        return d;
    case Pass::Collapse:
        d.name = "downsample_collapse";
        d.samplers = {"sSrc"};
        return d;
    case Pass::Bright:
        d.name = "bloom";
        d.samplers = {"sSrc"};
        return d;
    case Pass::Downsample:
        d.name = "downsample";
        d.samplers = {"sSrc"};
        return d;
    case Pass::Copy:
        d.name = "post_copy";
        d.samplers = {"sSrc"};
        return d;
    case Pass::Combine:
        d.name = "bloom_combine";
        d.samplers = {"sSrc", "sSrc2", "sSrc3"};
        return d;
    case Pass::Blur7:
    case Pass::Blur15: {
        const int taps = pass == Pass::Blur7 ? 7 : 15;
        char name[32];
        SDL_snprintf(name, sizeof name, "blur_%x", unsigned(taps - 1) << postkey::NumTapsShift);
        d.name = name;
        def("NUM_TAPS", taps - 1);
        d.samplers = {"sSrc"};
        return d;
    }
    case Pass::Composite:
    case Pass::Debug:
        break;
    }
    d.name = pass == Pass::Debug ? "postprocess_debug" : "postprocess_" + keyName(key);
    def("COLORXFM", (key & postkey::ColorXfm) ? 1 : 0);
    def("NOISE", (key & postkey::Noise) ? 1 : 0);
    def("DOF", (key & postkey::Dof) ? 1 : 0);
    def("BLOOM", (key & postkey::Bloom) ? 1 : 0);
    def("LUMMAP", (key & postkey::LumMap) ? 1 : 0);
    def("DEBUG", pass == Pass::Debug ? 1 : 0);
    def("HDR_OUT", (key & postkey::HdrOut) ? 1 : 0);
    def("FOG", (key & postkey::Fog) ? 1 : 0);
    def("POSTERIZE", (key & postkey::Posterize) ? 1 : 0);
    def("MIRROR", (key & postkey::Mirror) ? 1 : 0);
    def("TRAILS", (key & postkey::Trails) ? 1 : 0);
    def("HALL", (key & postkey::Hall) ? 1 : 0);
    // C38: GD09_POSTER_HALL_LEGACY=1 posterizes before the hall-of-time choice (rev 2).
    def("POSTER_AFTER_HALL", SDL_getenv("GD09_POSTER_HALL_LEGACY") ? 0 : 1);
    d.samplers = {"sHdr", "sDofLow", "sDepth", "sBloom", "sLum", "sNoise", "sBeams", "sDensity", "sPrev"};
    return d;
}

std::string PostFx::keyName(uint32_t key) {
    char name[16];
    SDL_snprintf(name, sizeof name, "%x", key);
    return name;
}

uint32_t PostFx::compositeKey(const PostProcState& s, bool dof) {
    uint32_t k = 0;
    // NgPostProc::DoPost (RB 0x827DA600) [C]: NOISE with a noise map and an
    // intensity != 0, LUMMAP with a luminance texture, BLOOM as bloomOn, DOF
    // from the camera; an identity ColorXfm is skipped here (same result).
    if (s.colorXfmOn()) k |= postkey::ColorXfm;
    if (s.noiseOn()) k |= postkey::Noise;
    if (dof) k |= postkey::Dof;
    if (s.bloomOn()) k |= postkey::Bloom;
    if (s.luminanceMap) k |= postkey::LumMap;
    if (s.posterOn()) k |= postkey::Posterize;
    if (s.mirrorOn()) k |= postkey::Mirror;
    // Trails and the hall of time never share a permutation (section 2).
    if (s.hallOn()) k |= postkey::Hall;
    else if (s.trailsOn()) k |= postkey::Trails;
    return k;
}

std::vector<ProgramDesc> PostFx::allPrograms() {
    std::vector<ProgramDesc> all;
    for (Pass p : {Pass::Collapse, Pass::Bright, Pass::Downsample, Pass::Blur7, Pass::Blur15, Pass::Debug, Pass::Copy, Pass::Combine, Pass::Bright4})
        all.push_back(describe(p, postkey::All));
    const uint32_t bits[7] = {postkey::ColorXfm, postkey::Noise, postkey::Dof, postkey::Bloom, postkey::LumMap, postkey::HdrOut, postkey::Fog};
    for (uint32_t m = 0; m < 128; ++m) {
        uint32_t key = 0;
        for (int b = 0; b < 7; ++b)
            if (m & (1u << b)) key |= bits[b];
        all.push_back(describe(Pass::Composite, key));
    }
    // RB2's rev 20 permutations (posterize, mirror, trails / hall of time).
    for (uint32_t extra : {postkey::Posterize | postkey::Mirror | postkey::Trails, postkey::Posterize | postkey::Mirror | postkey::Hall})
        all.push_back(describe(Pass::Composite, postkey::All | extra));
    return all;
}

// A program, compiled on first use; a composite that fails falls back to
// fewer effects (logged once), so the world never goes black.
ProgramId PostFx::program(Pass pass, uint32_t key) {
    const uint32_t id = (uint32_t(pass) << 24) | key;
    if (auto it = programs_.find(id); it != programs_.end()) return it->second;
    std::string error;
    ProgramId p = device_.createProgram(describe(pass, key), error);
    if (!p) {
        SDL_Log("post: %s does not compile: %s", describe(pass, key).name.c_str(), error.c_str());
        if (pass == Pass::Composite && key) {
            for (uint32_t bit : {postkey::Hall, postkey::Trails, postkey::Mirror, postkey::Posterize, postkey::Noise, postkey::LumMap, postkey::ColorXfm, postkey::Dof, postkey::Bloom})
                if (key & bit) {
                    p = program(pass, key & ~bit);
                    break;
                }
        }
    }
    programs_[id] = p;
    return p;
}

void PostFx::quad(TargetId target, ProgramId p, const TextureId* tex, const SamplerState* samp, int slots, const void* block, size_t size) {
    if (!p) return;
    if (target) device_.setTarget(target);
    DrawCall c;
    c.program = p;
    c.state.alphaWrite = bool(target);
    c.layout = &triangleLayout();
    c.vertices = triangle_;
    c.count = 3;
    for (int i = 0; i < slots; ++i) c.textures[i] = tex[i], c.samplers[i] = samp[i];
    c.uniforms[0] = UniformData{block, size, 0};
    device_.draw(c);
}

bool PostFx::begin(const float clear[4]) {
    capturing_ = false;
    if (disabled_ || !triangle_) return false;
    int x, y, w, h;
    renderer_.pictureRect(x, y, w, h);
    // The port's chain draws the world at its render scale (SSAA, FSR 1).
    if (settings_.any() && !(enhanced_ && enhanced_->failed())) {
        const float k = settings_.renderScale();
        w = std::max(1, int(std::lround(float(w) * k))), h = std::max(1, int(std::lround(float(h) * k)));
    }
    if (!ensureTargets(w, h) || !program(Pass::Composite, 0)) {
        disabled_ = true;
        return false;
    }
    device_.setTarget(hdr_);
    // gd09 C20 (r13 1.3): the stored bloom mask starts at 0 each frame.
    const float c[4] = {clear[0] * 0.25f, clear[1] * 0.25f, clear[2] * 0.25f, storedMask_ ? 0.0f : clear[3]};  // the clear colour / 4 [C] (0x823055E8)
    device_.clear(c, true);
    capturing_ = true;
    maskFrame_ = false;
    updateBloomMask();
    return true;
}

bool PostFx::beginUi(const PostProcState& s) {
    if (capturing_ || disabled_ || !triangle_) return false;
    int x, y, w, h;
    renderer_.pictureRect(x, y, w, h);
    if (!ensureTargets(w, h) || !program(Pass::Composite, 0)) {
        disabled_ = true;
        return false;
    }
    uiPrevTarget_ = device_.currentTarget();
    device_.currentViewport(uiPrevVp_[0], uiPrevVp_[1], uiPrevVp_[2], uiPrevVp_[3]);
    uiSaved_ = state_;
    state_ = s;
    // gd09 C21 (a3 item 1; a spec gap: r9 5.2 / r10 3 / r13 1.3 cover the
    // world's lit shaders only): a panel's rev 30 bloom. Every panel pixel
    // feeds the pyramid's level 0 at mask 1 (end()), as if the panel's unlit
    // shaders wrote alpha 1; a threshold above 8 blooms nothing (C10: the
    // story chapter screens' 02testC.pp, threshold 10) [I: measured against
    // the original, the main menu 1.0 / story hub 1.2 / song list 1.3 from
    // 23.1 / 29.4 / 14.5 with luminance / T]. GD09_UIBLOOM_LEGACY=1: the
    // world's luminance / T mask in panels too (C16..C20).
    if (state_.bloomPyramid && !uiBloomLegacy() && state_.bloomThreshold > 8.0f) state_.bloomIntensity = 0, state_.bloomColor[3] = 0;
    device_.setTarget(hdr_);
    device_.setViewport(0, 0, w, h);
    const float c[4] = {0, 0, 0, 0};
    device_.clear(c, true);
    capturing_ = ui_ = true;
    uiDof_ = {};
    return true;
}

void PostFx::endUi() {
    if (!capturing_ || !ui_) return;
    end();
    ui_ = false;
    state_ = uiSaved_;
    device_.setTarget(uiPrevTarget_);
    device_.setViewport(uiPrevVp_[0], uiPrevVp_[1], uiPrevVp_[2], uiPrevVp_[3]);
}

void PostFx::updateBloomMask() {
    MaterialRenderer& mr = renderer_.materials();
    const bool on = capturing_ && !ui_ && storedMask_ && state_.bloomPyramid;
    mr.bloomMaskTarget = on ? hdr_ : TargetId{};
    mr.bloomMaskInvT = on ? 1.0f / std::max(state_.bloomThreshold, 1.0f) : 0.0f;
    if (on) maskFrame_ = true;
}

void PostFx::end() {
    if (!capturing_) return;
    capturing_ = false;
    updateBloomMask();  // off: nothing after the world writes the mask
    const bool maskFrame = maskFrame_ && !ui_;
    maskFrame_ = false;
    if (!ui_) ++worldDraws_;
    // Remove All Effects: none of GH2's own either (its default PostProc
    // draws the world as it is). Bokeh: None skips GH2's depth of field;
    // Medium is the original; Light blurs less; Strong and Stronger focus
    // nearer, blur sooner and wider (gd01's levels).
    const PostProcState saved = state_;
    const DofState savedDof = dof_;
    if (ui_) dof_ = uiDof_;  // C39: a panel's own (none unless its shot asks)
    if (!settings_.original) state_ = PostProcState{};
    float dofSpread = kDofSpread;
    if (settings_.bokeh != 2) {
        static constexpr float kBlur[5] = {1, 0.65f, 1, 1.25f, 1.5f}, kDepth[5] = {1, 1.3f, 1, 0.8f, 0.6f}, kFocus[5] = {1, 1, 1, 0.92f, 0.85f},
                               kSpread[5] = {1, 0.7f, 1, 1.4f, 1.8f};
        const size_t lv = size_t(std::clamp(settings_.bokeh, 0, 4));
        dof_.maxBlur = std::min(1.0f, dof_.maxBlur * kBlur[lv]);
        dof_.blurDepth = std::max(0.001f, dof_.blurDepth * kDepth[lv]);
        dof_.focusDistance *= kFocus[lv];
        dofSpread *= kSpread[lv];
    }
    static const bool uiDofLegacy = SDL_getenv("GD09_UIDOF_LEGACY") != nullptr;  // GD09_UIDOF_LEGACY=1: no panel DOF (before C39)
    const bool dof = (!ui_ || !uiDofLegacy) && settings_.original && settings_.bokeh > 0 && dof_.on && dof_.maxBlur > 0 && dof_.farPlane > dof_.nearPlane;
    const bool bloom = state_.bloomOn();
    const SamplerState point{Filter::Nearest, Wrap::Clamp, 0}, linear{Filter::Linear, Wrap::Clamp, 0};

    PostBlock b{};
    // Depth of field (DoPost's constant c24 from Rnd::SetDOF's depths).
    if (dof) {
        const float n = dof_.nearPlane, f = dof_.farPlane;
        auto depthAt = [&](float d) { return d < n ? 0.0f : (f - f * n / d) / (f - n); };
        float zf = depthAt(dof_.focusDistance);
        const float zb = depthAt(dof_.focusDistance * (1 - std::max(dof_.blurDepth, 0.001f)));
        // gd09 C16 (r9 5.1): zFocus at least zEdge + 0.001 (GD09_DOF_LEGACY=1: only the span guard).
        static const bool dofLegacy = SDL_getenv("GD09_DOF_LEGACY") != nullptr;
        if (!dofLegacy) zf = std::max(zf, zb + 0.001f);
        float span = zf - zb;
        if (std::fabs(span) < 1e-7f) span = 1e-7f;
        // gd09 C9 (r6 5.2 item 1): the world's composite clamps the blur to
        // [min_blur, max_blur] too (Budokan / Shea 0, Cavern 0.1-0.3, Abbey
        // Road 0.2) [I: the clamp uses it]. GD09_DOFMIN_LEGACY=1: 0 in the world.
        static const bool minLegacy = SDL_getenv("GD09_DOFMIN_LEGACY") != nullptr;
        b.dof[0] = 1 / span, b.dof[1] = -zf / span, b.dof[2] = (ui_ || !minLegacy) ? std::min(dof_.minBlur, dof_.maxBlur) : 0.0f, b.dof[3] = dof_.maxBlur;
    }
    b.bloom[0] = state_.bloomIntensity;
    b.bloom[1] = ui_ ? -1.0f : kUiPlane;  // a panel's PostProc: every pixel
    b.source[3] = ui_ ? 1.0f : 4.0f;      // the buffer's unpack scale
    b.poster[0] = std::max(state_.posterLevels, 1.0f), b.poster[1] = state_.posterMin;
    // Test aids: GD09_POSTER_MODE=above (quantise lengths >= min_intensity,
    // the spec's alternative reading) or channel:<offset> (the old
    // per-channel floor(c L + offset) / L).
    {
        static const std::string pm = SDL_getenv("GD09_POSTER_MODE") ? SDL_getenv("GD09_POSTER_MODE") : "";
        if (pm == "above") b.poster[3] = 1;
        else if (pm.rfind("channel", 0) == 0) b.poster[3] = 2, b.poster[2] = pm.size() > 8 ? float(SDL_atof(pm.c_str() + 8)) : 0.0f;
    }
    // gBloomColor (RB 0x827D8C18) [C]: bloom_color / (4 - threshold), offset
    // -threshold / (4 - threshold); all 0 from a threshold of 4.
    {
        const float thr = state_.bloomThreshold, k = thr >= 4 ? 0.0f : 1.0f / (4 - thr);
        for (int i = 0; i < 3; ++i) b.thresholds[i] = state_.bloomColor[size_t(i)] * k;
        b.thresholds[3] = -thr * k;
        // A panel's PostProc (beginUi): the shaders of a panel write alpha 1
        // and the mask is sat(gBloomColor . (rgb x 4, 1) - threshold / (4 -
        // threshold) + bloom_alpha): the whole of shell_main_menu.pp's panel
        // (bloom colour 1, alpha 1, threshold 1) blooms, practice_space.pp's
        // (alpha 20, threshold 80: gBloomColor 0 from a threshold of 4, the
        // offset and bloom_alpha with it) not at all [I, C33: measured on
        // every front-end and tour screen against the original: the tour's
        // practice space, hub, lobby, creator, gig guide and difficulty were
        // 10-25 levels too bright with every pixel blooming (05_band_sel
        // frame mean 46.2 against 35.3, now 32.8; 19_hub 43.0 against 33.6,
        // now 32.3; 21_gig_guide 59.5 against 50.0, now 39.1); the main menu
        // and submenus are unchanged (main MAD 17.4, options 13.3 > 13.2)].
        // GD09_UI_BLOOM_MASK=panel: every panel pixel blooms (C29's rule);
        // =colour: the world's rule.
        static const std::string maskRule = SDL_getenv("GD09_UI_BLOOM_MASK") ? SDL_getenv("GD09_UI_BLOOM_MASK") : "";
        if (state_.bloomPyramid) {
            // gd09 C16 (r9 5.2): (0.3, 0.59, 0.11) / T, T = max(threshold, 1).
            // The mask is sat(luminance / T) [I: the curve; the constant is C].
            // Test aid: GD09_BLOOM9_PASS=lum (T ignored: the main menu 9.0
            // against 2.8 fitted, but Rooftop's sky goes orange) or full (every pixel).
            static const std::string pm = SDL_getenv("GD09_BLOOM9_PASS") ? SDL_getenv("GD09_BLOOM9_PASS") : "";
            const float T = pm == "lum" ? 1.0f : std::max(thr, 1.0f);
            b.thresholds[0] = 0.3f / T, b.thresholds[1] = 0.59f / T, b.thresholds[2] = 0.11f / T;
            b.thresholds[3] = -200;  // the bright pass's luminance marker
            // gd09 C20 (r13 1.3): level 0 reads the stored mask (the world buffer's alpha).
            if (maskFrame && state_.bloomPyramid) b.thresholds[3] = -300;
            if (pm == "full") b.thresholds[0] = b.thresholds[1] = b.thresholds[2] = 1, b.thresholds[3] = -100;
            // gd09 C21: a panel's pixels all bloom (beginUi).
            if (ui_ && !uiBloomLegacy()) b.thresholds[0] = b.thresholds[1] = b.thresholds[2] = 1, b.thresholds[3] = -100;
        } else if (state_.bloomTint) {
            for (int i = 0; i < 3; ++i) b.thresholds[i] = state_.bloomColor[size_t(i)];
            b.thresholds[3] = -100;  // the bright pass's tint marker
        } else if (ui_ && maskRule == "panel") {
            b.thresholds[0] = b.thresholds[1] = b.thresholds[2] = 0, b.thresholds[3] = 1;
        } else if (ui_ && maskRule != "colour") {
            for (int i = 0; i < 3; ++i) b.thresholds[i] = 4 * state_.bloomColor[size_t(i)] * k;
            b.thresholds[3] = thr >= 4 ? 0.0f : state_.bloomColor[3] - thr * k;
        }
    }
    // The ColorXfm, its 3x3 times the flicker (RB 0x827D93D8) [C].
    const uint64_t nowNs = SDL_GetTicksNS();
    // A test aid (the rb_look walk's pause check, GD09-089): GD09_POST_FREEZE=1
    // holds the flicker and the grain's phases, so two pictures of a paused
    // world differ only by what is drawn over it.
    const char* fz = SDL_getenv("GD09_POST_FREEZE");
    const bool frozen = fz && *fz == '1';
    // dt (section 2.1): real seconds since the last update, 0..1.
    const float dt = lastNs_ && !frozen ? std::clamp(float(double(nowNs - lastNs_) / 1e9), 0.0f, 1.0f) : 0.0f;
    updateFlicker(dt);
    lastNs_ = nowNs;
    // RB2's rev 20 effects (docs/spec/gd09_postproc_fx.md section 2).
    b.mirror[0] = state_.mirror, b.mirror[1] = state_.mirror > 0.5f ? 1.0f : 0.0f;
    b.trail[0] = state_.trailThreshold, b.trail[1] = state_.trailDuration > 0 ? dt / state_.trailDuration : 1.0f;
    b.hall[0] = 1 - 0.05f * state_.hallRate, b.hall[1] = 0.025f * state_.hallRate, b.hall[2] = state_.hallMix, b.hall[3] = state_.hallSolid ? 1.0f : 0.0f;
    b.hallColor[0] = state_.hallColor[0], b.hallColor[1] = state_.hallColor[1], b.hallColor[2] = state_.hallColor[2], b.hallColor[3] = 1;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) b.colorXfm[r][c] = state_.colorXfm[size_t(r * 3 + c)] * flicker_;
        b.colorXfm[r][3] = state_.colorXfm[size_t(9 + r)];
    }
    // The grain (RB 0x827D9190) [C]: four random phases each time the world
    // is drawn (c112) and the scales (c113: base x / y, top, intensity); a
    // stationary PostProc keeps its own phase and no top scale.
    if (state_.noiseStationary) {
        b.noisePhase[0] = b.noisePhase[2] = stationaryPhase_[0];
        b.noisePhase[1] = b.noisePhase[3] = stationaryPhase_[1];
    } else if (frozen && frozenPhaseSet_) {
        for (int i = 0; i < 4; ++i) b.noisePhase[i] = frozenPhase_[size_t(i)];
    } else {
        for (float& v : b.noisePhase) v = random();
        for (int i = 0; i < 4; ++i) frozenPhase_[size_t(i)] = b.noisePhase[i];
        frozenPhaseSet_ = true;
    }
    b.noiseScale[0] = state_.noiseBaseScale[0], b.noiseScale[1] = state_.noiseBaseScale[1];
    b.noiseScale[2] = state_.noiseStationary ? 1.0f : state_.noiseTopScale, b.noiseScale[3] = state_.noiseIntensity;
    b.source[2] = float(debug_);

    const TextureId hdrTex = device_.targetTexture(hdr_);
    if (dof) {
        // The HDR buffer, unpacked, to the low-resolution buffer, blurred
        // across then down.
        PostBlock s = b;
        s.source[0] = 1.0f / float(w_), s.source[1] = 1.0f / float(h_);
        s.source[2] = storedMask_ && !worldF16_ ? -1.0f : 0.0f;  // gd09 C20: the float buffer clamped at 1
        quad(dofA_, program(Pass::Collapse, 0), &hdrTex, &linear, 1, &s, sizeof s);
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i < 7; ++i) {
                const float o = kDofTaps[i] * dofSpread;
                // gd09 C16 (r9 5.1): uv step = tap x 0.666 x (W/4) / 204800 across and
                // x (H/4) / 64800 down (0.666/640, 0.666/360 at 720p).
                static const bool dofLegacy = SDL_getenv("GD09_DOF_LEGACY") != nullptr;
                const float sx = dofLegacy ? 1.0f / kDofLowW : float(dofW_) / 204800.0f, sy = dofLegacy ? 1.0f / kDofLowH : float(dofH_) / 64800.0f;
                s.taps[i][0] = pass == 0 ? o * sx : 0;
                s.taps[i][1] = pass == 0 ? 0 : o * sy;
                s.taps[i][2] = 1.0f / 7;
            }
            const TextureId src = device_.targetTexture(pass == 0 ? dofA_ : dofB_);
            quad(pass == 0 ? dofB_ : dofA_, program(Pass::Blur7, 0), &src, &linear, 1, &s, sizeof s);
        }
    }
    if (bloom) {
        // RB's bloom pass (to half size), a 2x2 box to a quarter, then the
        // 15-tap blur (0x827D8970) [C]: taps at +-(i + 0.5) * bloom_size / 7
        // of 1/180 of the picture's height (the first pass, down) or 1/320
        // of its width (across), weight exp(ln 0.1 * i^2 / 49); the centre
        // tap and the normalisation [I].
        PostBlock s = b;
        s.source[0] = 1.0f / float(w_), s.source[1] = 1.0f / float(h_);
        // gd09 C18 (r10 3.2 / 3.3): level 0 straight from the scene with the
        // per-tap mask, the levels summed x bloom colour x intensity, screened
        // in the composite. GD09_BLOOMPYR_LEGACY=1: C16's pyramid (bright pass
        // to half, 2x2 box, the levels averaged x 3, added).
        static const bool pyrLegacy = SDL_getenv("GD09_BLOOMPYR_LEGACY") != nullptr;
        const bool pyr18 = state_.bloomPyramid && !pyrLegacy;
        if (pyr18) {
            quad(bloomA_, program(Pass::Bright4, 0), &hdrTex, &point, 1, &s, sizeof s);
        } else {
            quad(bloomHalf_, program(Pass::Bright, 0), &hdrTex, &point, 1, &s, sizeof s);
            const TextureId half = device_.targetTexture(bloomHalf_);
            quad(bloomA_, program(Pass::Downsample, 0), &half, &linear, 1, &s, sizeof s);
        }
        if (state_.bloomPyramid) {
            // gd09 C16 (r9 5.2): levels W/4, W/16, W/64, each from the one
            // before, blurred with the 15-tap gaussian (offsets -6.5 .. 7.5
            // texels of the level, across then down), then summed.
            static constexpr float kW[15] = {.01593f, .02708f, .04242f, .06125f, .08151f, .09997f, .11299f, .1177f,
                                             .11299f, .09997f, .08151f, .06125f, .04242f, .02708f, .01593f};
            auto blur = [&](TargetId a, TargetId bt, int lw, int lh) {
                for (int pass = 0; pass < 2; ++pass) {
                    for (int i = 0; i < 15; ++i) {
                        const float o = float(i) - 6.5f;
                        s.taps[i][0] = pass == 0 ? o / float(lw) : 0;
                        s.taps[i][1] = pass == 0 ? 0 : o / float(lh);
                        s.taps[i][2] = kW[i];
                    }
                    const TextureId src = device_.targetTexture(pass == 0 ? a : bt);
                    quad(pass == 0 ? bt : a, program(Pass::Blur15, 0), &src, &linear, 1, &s, sizeof s);
                }
            };
            const int qw = std::max(1, w_ / 4), qh = std::max(1, h_ / 4), w16 = std::max(1, w_ / 16), h16 = std::max(1, h_ / 16),
                      w64 = std::max(1, w_ / 64), h64 = std::max(1, h_ / 64);
            blur(bloomA_, bloomB_, qw, qh);
            // A 4x reduction: four bilinear fetches one source texel off the centre.
            PostBlock dn = s;
            dn.source[3] = 1;
            dn.source[0] = 2.0f / float(qw), dn.source[1] = 2.0f / float(qh);
            const TextureId l1 = device_.targetTexture(bloomA_);
            quad(bloomL2a_, program(Pass::Collapse, 0), &l1, &linear, 1, &dn, sizeof dn);
            blur(bloomL2a_, bloomL2b_, w16, h16);
            dn.source[0] = 2.0f / float(w16), dn.source[1] = 2.0f / float(h16);
            const TextureId l2 = device_.targetTexture(bloomL2a_);
            quad(bloomL3a_, program(Pass::Collapse, 0), &l2, &linear, 1, &dn, sizeof dn);
            blur(bloomL3a_, bloomL3b_, w64, h64);
            // The colour constant bloom_color.rgb x bloom_intensity, split into its
            // direction (here) and its largest channel (the composite's gain).
            float col[3], mx = 0;
            for (int i = 0; i < 3; ++i) col[i] = std::max(0.0f, state_.bloomColor[size_t(i)] * state_.bloomIntensity), mx = std::max(mx, col[i]);
            PostBlock cb = s;
            // The levels summed [Q: the combine; summed is closer on the main menu
            // and Budokan s90 than averaged]; test aid GD09_BLOOM9_AVG=1 averages them.
            static const float levelGain = SDL_getenv("GD09_BLOOM9_AVG") ? 1.0f : 3.0f;
            for (int i = 0; i < 3; ++i) cb.thresholds[i] = mx > 0 ? col[i] / mx : 0.0f;
            mx *= levelGain;
            cb.thresholds[3] = 0;
            if (pyr18) {
                for (int i = 0; i < 3; ++i) cb.thresholds[i] = col[i];
                cb.thresholds[3] = 1;
            }
            const TextureId lv[3] = {device_.targetTexture(bloomA_), device_.targetTexture(bloomL2a_), device_.targetTexture(bloomL3a_)};
            const SamplerState ls[3] = {linear, linear, linear};
            quad(bloomSum_, program(Pass::Combine, 0), lv, ls, 3, &cb, sizeof cb);
            b.bloom[0] = pyr18 ? 1.0f : mx;
            b.bloom[2] = pyr18 ? 1.0f : 0.0f;
        }
        const float step = state_.bloomSize / 7.0f, fall = std::log(0.1f) / 49.0f;
        float sum = 1;
        for (int i = 1; i < 8; ++i) sum += 2 * std::exp(fall * float(i * i));
        for (int pass = 0; pass < 2 && !state_.bloomPyramid; ++pass) {
            const float dx = pass == 0 ? 0 : step / 320.0f, dy = pass == 0 ? step / 180.0f : 0;
            s.taps[0][0] = s.taps[0][1] = 0;
            s.taps[0][2] = 1 / sum;
            for (int i = 1; i < 8; ++i) {
                const float w = std::exp(fall * float(i * i)) / sum, o = float(i) + 0.5f;
                s.taps[i][0] = o * dx, s.taps[i][1] = o * dy, s.taps[i][2] = w;
                s.taps[i + 7][0] = -o * dx, s.taps[i + 7][1] = -o * dy, s.taps[i + 7][2] = w;
            }
            const TextureId src = device_.targetTexture(pass == 0 ? bloomA_ : bloomB_);
            quad(pass == 0 ? bloomB_ : bloomA_, program(Pass::Blur15, 0), &src, &linear, 1, &s, sizeof s);
        }
    }

    // The final pass into the picture, or into the buffer the port's chain
    // takes (Enhanced Options) or the paced world is held in.
    int x, y, pw, ph;
    renderer_.pictureRect(x, y, pw, ph);
    // The spotlight beams (render/spotlight_view.h, GD09-093): unused slots
    // get the noise texture. A panel's too (C59: the practice space's
    // drawer, gfx::UiView::drawSpotlights).
    const bool fog = fog_.on && fog_.beams && fog_.density;
    if (fog) b.fog[0] = fog_.c82x, b.fog[1] = fog_.c82y, b.fog[2] = fog_.c91x;
    TextureId tex[9] = {hdrTex, device_.targetTexture(dofA_), device_.targetDepth(hdr_), device_.targetTexture(bloom && state_.bloomPyramid ? bloomSum_ : bloomA_),
                        state_.luminanceMap, state_.noiseMap ? state_.noiseMap : noise_, fog ? fog_.beams : noise_, fog ? fog_.density : noise_, noise_};
    // The noise map (s13, 0x827D9190): Function_8246AC70(13, 1) sets the
    // fetch constant's mag / min filter linear and its mip filter (bits 23-24)
    // linear, 8246ACF8(13, 0) wraps it [C]: noise_mono.tex (512 x 512, six
    // levels) at noise_base_scale 8 x 4.5 is 3.2 texels a pixel across RB's
    // 1280 x 720 and is read from its smaller levels (GD09-095, D92).
    const SamplerState samp[9] = {point, linear, point, linear, linear, SamplerState{Filter::Trilinear, Wrap::Repeat, 0}, linear, linear, linear};
    PostProcState keyed = state_;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) keyed.colorXfm[size_t(r * 3 + c)] *= flicker_;
    lastKey_ = compositeKey(keyed, dof) | (fog ? postkey::Fog : 0), lastDof_ = dof;
    fog_ = {};
    // Development aid: GD09_PPLOG=1 logs the post constants every 30th world draw.
    static const bool ppLog = SDL_getenv("GD09_PPLOG") != nullptr;
    if (ppLog && !ui_ && worldDraws_ % 30 == 1)
        SDL_Log("pplog key %x xfm r(%.3f %.3f %.3f %.3f) g(%.3f %.3f %.3f %.3f) b(%.3f %.3f %.3f %.3f) flick %.3f poster %g/%g noise %g hall %g %g (%.2f %.2f %.2f) %d mirror %g trail %g/%g fps %g",
                lastKey_, b.colorXfm[0][0], b.colorXfm[0][1], b.colorXfm[0][2], b.colorXfm[0][3], b.colorXfm[1][0], b.colorXfm[1][1], b.colorXfm[1][2],
                b.colorXfm[1][3], b.colorXfm[2][0], b.colorXfm[2][1], b.colorXfm[2][2], b.colorXfm[2][3], flicker_, state_.posterLevels, state_.posterMin,
                state_.noiseIntensity, state_.hallRate, state_.hallMix, state_.hallColor[0], state_.hallColor[1], state_.hallColor[2], int(state_.hallSolid),
                state_.mirror, state_.trailThreshold, state_.trailDuration, state_.emulateFps);
    // Development aid: GD09_PPDUMP=<dir> saves the scene buffer (x 4, before
    // the post pass) every 120th world draw.
    static const char* ppDump = SDL_getenv("GD09_PPDUMP");
    if (ppDump && !ui_ && worldDraws_ % 120 == 0) {
        std::string err;
        const TargetId tmp = device_.createTarget(TargetDesc{w_, h_, false, TargetFormat::RGBA8}, err);
        if (tmp) {
            PostBlock pb{};
            pb.source[3] = 4.0f, pb.bloom[1] = kUiPlane;
            quad(tmp, program(Pass::Composite, 0), tex, samp, 9, &pb, sizeof pb);
            if (SDL_Surface* sf = device_.readTarget(tmp, 0, 0, w_, h_)) {
                SDL_SaveBMP(sf, (std::string(ppDump) + "/scene_" + std::to_string(worldDraws_) + ".bmp").c_str());
                SDL_DestroySurface(sf);
            }
            device_.destroyTarget(tmp);
        }
    }
    const ProgramId p = debug_ ? program(Pass::Debug, postkey::All) : program(Pass::Composite, lastKey_);
    state_ = saved, dof_ = savedDof;
    const bool chain = !ui_ && settings_.any() && !debug_ && !(enhanced_ && enhanced_->failed());
    if (chain && !enhanced_) enhanced_ = std::make_unique<EnhancedFx>(device_);
    bool held = false;  // this picture went through ldr_
    if (!ui_) held_ = false;
    // Trails and the hall of time read the previous post output (section
    // 2.4 / 2.5): this frame draws into ldr_ and the last one is ldrPrev_.
    const bool history = !ui_ && !debug_ && (lastKey_ & (postkey::Trails | postkey::Hall));
    if (chain || (paced_ && !ui_) || history) {
        std::string error;
        // Enhanced > HDR: the pass writes RGBA16F, unclamped (HDR_OUT), for the port's tone map.
        const bool hdr = chain && settings_.hdr != 0 && !history;
        if (ldr_ && ldrF16_ != hdr) device_.destroyTarget(ldr_), ldr_ = {};
        if (ldrPrev_ && ldrF16_ != hdr) device_.destroyTarget(ldrPrev_), ldrPrev_ = {}, historyValid_ = false;
        if (!ldr_) {
            if (hdr) ldr_ = device_.createTarget(TargetDesc{w_, h_, false, TargetFormat::RGBA16F}, error);
            ldrF16_ = bool(ldr_) && hdr;
            if (!ldr_) ldr_ = device_.createTarget(TargetDesc{w_, h_, false, TargetFormat::RGBA8}, error);
        }
        if (history && ldr_) {
            if (!ldrPrev_) ldrPrev_ = device_.createTarget(TargetDesc{w_, h_, false, ldrF16_ ? TargetFormat::RGBA16F : TargetFormat::RGBA8}, error);
            if (ldrPrev_) {
                // The last post output becomes the history, whichever look
                // drew it (the paced music-video venues draw every picture
                // through ldr_; its alpha is 1 outside trails / hall of
                // time). Without one it is black with mask 1, as after the
                // intro's black [I: C34, video_04's black backgrounds around
                // the bands; a 0 mask filled them with the hall colour].
                std::swap(ldr_, ldrPrev_);
                if (!historyValid_) {
                    const float black[4] = {0, 0, 0, 1};
                    device_.setTarget(ldrPrev_);
                    device_.clear(black, false);
                }
                tex[8] = device_.targetTexture(ldrPrev_);
            }
        }
        if (ldr_) {
            const ProgramId pc = ldrF16_ && !debug_ ? program(Pass::Composite, lastKey_ | postkey::HdrOut) : p;
            quad(ldr_, pc ? pc : p, tex, samp, 9, &b, sizeof b);
            held_ = held = true;
            present(x, y, pw, ph);
        }
    }
    if (!ui_) historyValid_ = held && !ldrF16_;
    if (!held) {
        device_.setTarget({});
        device_.setViewport(x, y, pw, ph);
        quad({}, p, tex, samp, 9, &b, sizeof b);
    }
    device_.setTarget({});
    device_.setViewport(x, y, pw, ph);
}

// The held picture (ldr_, the size of the world buffer) into the picture:
// through the port's chain when it is on, else a copy.
void PostFx::present(int x, int y, int pw, int ph) {
    bool chained = false;
    if (settings_.any() && !debug_ && enhanced_ && !enhanced_->failed()) {
        // True HDR: the display's headroom while it shows HDR (else tone mapped as Emulated).
        PostSettings ps = settings_;
        ps.hdrPeak = ps.hdr == 2 ? device_.hdrHeadroom() : 1.0f;
        chained = enhanced_->process(device_.targetTexture(ldr_), device_.targetDepth(hdr_), w_, h_, x, y, pw, ph, ps, frame_);
    }
    if (!chained) {
        device_.setTarget({});
        device_.setViewport(x, y, pw, ph);
        const TextureId t = device_.targetTexture(ldr_);
        const SamplerState linear{Filter::Linear, Wrap::Clamp, 0};
        PostBlock b{};
        quad({}, program(Pass::Copy, 0), &t, &linear, 1, &b, sizeof b);
    }
    device_.setTarget({});
    device_.setViewport(x, y, pw, ph);
}

float PostFx::random() {
    seed_ ^= seed_ << 13, seed_ ^= seed_ >> 17, seed_ ^= seed_ << 5;
    return float(seed_ >> 8) / 16777216.0f;
}

// RndPostProc's flicker (RB 0x8218E948) [C]: off (1) unless both secs and
// the upper intensity are > 0; else every random(secs) seconds a new target
// random(intensity) is eased to from the last (smoothstep), and the factor
// is 1 - that.
void PostFx::updateFlicker(float dt) {
    const PostProcState& s = state_;
    if (s.flickerSecs[0] <= 0 || s.flickerSecs[1] <= 0 || s.flickerIntensity[1] <= 0) {
        flicker_ = 1;
        return;
    }
    if (flickerPeriod_ <= flickerT_) {
        flickerT_ = 0;
        flickerFrom_ = flickerTo_;
        flickerTo_ = s.flickerIntensity[0] + random() * (s.flickerIntensity[1] - s.flickerIntensity[0]);
        flickerPeriod_ = s.flickerSecs[0] + random() * (s.flickerSecs[1] - s.flickerSecs[0]);
    }
    const float f = flickerT_ / flickerPeriod_;
    flickerT_ += dt;
    flicker_ = 1 - ((3 - 2 * f) * f * f * (flickerTo_ - flickerFrom_) + flickerFrom_);
}

// Rnd's world pacing (RB 0x8218EF80 with 0x8218EEA0) [C]: from emulate_fps
// (rounded, 1..60) 120 / fps half-frames rounded: a period of n = that / 2
// frames at 60 Hz, n + r and n alternating (r its remainder); the world is
// drawn in the period's first frames and shown again for the rest; n <= 1
// (40 fps and over) or no PostProc: every frame. The port counts 60 Hz
// ticks of the clock, so the pace holds at any display rate [I].
int PostFx::peekWorldFrame(bool& due) const {
    due = true;
    int fps = disabled_ || debug_ || !settings_.original ? 0 : int(std::lround(state_.emulateFps));
    if (const char* e = SDL_getenv("GD09_WORLD_FPS")) fps = std::atoi(e);
    if (fps <= 0) return 0;
    fps = std::min(fps, 60);
    if (fps != paceFps_) return int(std::lround(120.0 / fps)) >> 1 <= 1 ? 0 : fps;  // the pace restarts: drawn
    if (paceLen_ <= 1) return 0;
    if (!tickStartNs_) return fps;
    const uint64_t now = SDL_GetTicksNS();
    latchNs_ = now;
    if (now < tickStartNs_) return fps;
    const uint64_t ticks = (now - tickStartNs_) * 60 / 1000000000ull;
    bool d = !held_;
    int step = paceStep_, len = paceLen_, rem = paceRem_;
    for (uint64_t t = tick_; t < ticks && !d; ++t) {
        d = step == 0;
        if (++step >= len) step = 0, len += rem, rem = -rem;
    }
    due = d;
    return fps;
}

bool PostFx::hold() {
    // r68 H6: the time the hair's peek read this frame (GD09_HAIRRATE_LEGACY
    // / GD09_HAIR60_B9: no peek, the clock now).
    const uint64_t now = latchNs_ ? latchNs_ : SDL_GetTicksNS();
    latchNs_ = 0;
    int fps = disabled_ || debug_ || !settings_.original ? 0 : int(std::lround(state_.emulateFps));
    if (const char* e = SDL_getenv("GD09_WORLD_FPS")) fps = std::atoi(e);  // development aid: 0 every frame
    paced_ = false;
    if (fps <= 0) {
        paceFps_ = 0;
        return false;
    }
    fps = std::min(fps, 60);
    if (fps != paceFps_) {
        paceFps_ = fps;
        const int half = int(std::lround(120.0 / fps));
        paceLen_ = half >> 1, paceRem_ = half & 1;
        if (paceStep_ >= paceLen_) paceStep_ = 0;
    }
    if (paceLen_ <= 1) return false;
    paced_ = true;
    if (!tickStartNs_ || now < tickStartNs_) tickStartNs_ = now, tick_ = 0;
    const uint64_t ticks = (now - tickStartNs_) * 60 / 1000000000ull;
    bool due = !held_;
    for (; tick_ < ticks; ++tick_) {
        due = due || paceStep_ == 0;
        if (++paceStep_ >= paceLen_) {
            paceStep_ = 0;
            paceLen_ += paceRem_;
            paceRem_ = -paceRem_;
        }
    }
    if (due) return false;
    ++worldHolds_;
    int x, y, pw, ph;
    renderer_.pictureRect(x, y, pw, ph);
    present(x, y, pw, ph);
    return true;
}

}  // namespace gfx
