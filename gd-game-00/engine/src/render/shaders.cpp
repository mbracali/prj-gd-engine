// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
//
// Every gd00 shader, in the gd shader dialect (gd-engine-core/docs/render.md
// section 3). gdcore_spirv_shaders() compiles each k<Name>Vs / k<Name>Fs pair
// of this file to SPIR-V at build time (gd00_spirv.h); the GL backend
// compiles the same text at run time.
#include "render/shaders.h"

namespace gd00::shaders {

// --------------------------------------------------------------- sprites
// One program for all 2D / tilted-3D UI. Per vertex: position (canvas units,
// z for the 3D tilt), uv, colour, and two parameter vectors whose x picks the
// kind (see render/gfx.h kKind*).
const char* kSpriteVs = R"(
GD_ATTR(0) vec3 aPos;
GD_ATTR(1) vec2 aUv;
GD_ATTR(2) vec4 aColor;
GD_ATTR(3) vec4 aP0;
GD_ATTR(4) vec4 aP1;
GD_UNIFORMS(0, Draw) { mat4 uMvp; vec4 uParams; };
GD_OUT(0) vec2 vUv;
GD_OUT(1) vec4 vColor;
GD_OUT(2) vec4 vP0;
GD_OUT(3) vec4 vP1;
void main() {
    vUv = aUv;
    vColor = aColor;
    vP0 = aP0;
    vP1 = aP1;
    gl_Position = gd_clip(uMvp * vec4(aPos, 1.0));
}
)";

const char* kSpriteFs = R"(
GD_IN(0) vec2 vUv;
GD_IN(1) vec4 vColor;
GD_IN(2) vec4 vP0;
GD_IN(3) vec4 vP1;
GD_SAMPLER2D(0, uTex);
GD_FRAG_OUT(0) vec4 fragColor;
float boxDist(vec2 p, vec2 halfSize, float r) {
    vec2 q = abs(p) - halfSize + vec2(r);
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
}
void main() {
    int kind = int(vP0.x + 0.5);
    vec4 c = vColor;
    if (kind == 0) {                       // textured (straight alpha)
        c *= texture(uTex, vUv);
    } else if (kind == 1) {                // rounded rect: uv = local px from centre
        float d = boxDist(vUv, vP0.yz, vP0.w);
        float aa = max(fwidth(d), 0.0001);
        c.a *= 1.0 - smoothstep(-aa, aa, d);
    } else if (kind == 2) {                // soft glow / shadow around a rounded rect
        float d = boxDist(vUv, vP0.yz, vP0.w);
        float g = 1.0 - clamp(d / max(vP1.x, 1.0), 0.0, 1.0);
        c.a *= g * g * (d > 0.0 ? 1.0 : vP1.y);
    } else if (kind == 3) {                // SDF text (R8 atlas, edge at 0.5)
        float d = texture(uTex, vUv).r;
        float w = max(fwidth(d) * 0.75, 0.0001) + vP0.y;
        if (vP0.z > 0.0) {                 // glow: a wide soft falloff
            float g = smoothstep(0.5 - vP0.z, 0.5, d);
            c.a *= g * g;
        } else {
            c.a *= smoothstep(0.5 - w, 0.5 + w, d);
        }
    } else {                               // 4: image with sepia / dim (album covers)
        vec4 t = texture(uTex, vUv);
        float l = dot(t.rgb, vec3(0.299, 0.587, 0.114));
        vec3 sep = vec3(l * 1.07, l * 0.86, l * 0.62);
        t.rgb = mix(t.rgb, sep, vP1.y);
        c *= t;
    }
    fragColor = c;
}
)";

// --------------------------------------------------------- fullscreen passes
// A triangle over the viewport from the vertex id; uv (0,0) = top-left.
const char* kBlurVs = R"(
GD_OUT(0) vec2 vUv;
void main() {
    vec2 p = vec2(float((GD_VERTEX_ID << 1) & 2), float(GD_VERTEX_ID & 2));
    vUv = p;
    gl_Position = gd_clip(vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0));
}
)";
// Separable 9-tap Gaussian (linear-sampled: 5 fetches) along uDir.xy (texel steps).
const char* kBlurFs = R"(
GD_IN(0) vec2 vUv;
GD_UNIFORMS(0, Blur) { vec4 uDir; };
GD_SAMPLER2D(0, uSrc);
GD_FRAG_OUT(0) vec4 fragColor;
void main() {
    vec2 d = uDir.xy;
    vec4 s = texture(uSrc, vUv) * 0.2270270270;
    s += (texture(uSrc, vUv + d * 1.3846153846) + texture(uSrc, vUv - d * 1.3846153846)) * 0.3162162162;
    s += (texture(uSrc, vUv + d * 3.2307692308) + texture(uSrc, vUv - d * 3.2307692308)) * 0.0702702703;
    fragColor = s;
}
)";

// Bright pass for bloom: soft-knee threshold.
const char* kBrightVs = R"(
GD_OUT(0) vec2 vUv;
void main() {
    vec2 p = vec2(float((GD_VERTEX_ID << 1) & 2), float(GD_VERTEX_ID & 2));
    vUv = p;
    gl_Position = gd_clip(vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0));
}
)";
const char* kBrightFs = R"(
GD_IN(0) vec2 vUv;
GD_UNIFORMS(0, Bright) { vec4 uThr; };
GD_SAMPLER2D(0, uSrc);
GD_FRAG_OUT(0) vec4 fragColor;
void main() {
    vec3 c = texture(uSrc, vUv).rgb;
    float br = max(c.r, max(c.g, c.b));
    float soft = clamp(br - uThr.x + uThr.y, 0.0, 2.0 * uThr.y);
    soft = soft * soft / (4.0 * uThr.y + 0.0001);
    float k = max(soft, br - uThr.x) / max(br, 0.0001);
    fragColor = vec4(c * k, 1.0);
}
)";

// Copy a texture over the target, multiplied by uTint (layer compositing).
const char* kCopyVs = R"(
GD_OUT(0) vec2 vUv;
void main() {
    vec2 p = vec2(float((GD_VERTEX_ID << 1) & 2), float(GD_VERTEX_ID & 2));
    vUv = p;
    gl_Position = gd_clip(vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0));
}
)";
const char* kCopyFs = R"(
GD_IN(0) vec2 vUv;
GD_UNIFORMS(0, Copy) { vec4 uTint; };
GD_SAMPLER2D(0, uSrc);
GD_FRAG_OUT(0) vec4 fragColor;
void main() { fragColor = texture(uSrc, vUv) * uTint; }
)";

// The final look: FXAA (lite), bloom add, cinematic curve, sepia grade,
// chromatic aberration, vignette and animated film grain.
const char* kPostVs = R"(
GD_OUT(0) vec2 vUv;
void main() {
    vec2 p = vec2(float((GD_VERTEX_ID << 1) & 2), float(GD_VERTEX_ID & 2));
    vUv = p;
    gl_Position = gd_clip(vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0));
}
)";
const char* kPostFs = R"(
GD_IN(0) vec2 vUv;
GD_UNIFORMS(0, Post) { vec4 uRes; vec4 uA; vec4 uB; vec4 uC; };
GD_SAMPLER2D(0, uScene);
GD_SAMPLER2D(1, uBloom);
GD_FRAG_OUT(0) vec4 fragColor;
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
vec3 sceneAt(vec2 uv) {
    if (uB.w < 0.5) return texture(uScene, uv).rgb;
    // FXAA lite: blend along the local edge where contrast is high.
    vec2 px = uRes.zw;
    vec3 cM = texture(uScene, uv).rgb;
    float lM = luma(cM);
    float lN = luma(texture(uScene, uv + vec2(0.0, -px.y)).rgb);
    float lS = luma(texture(uScene, uv + vec2(0.0, px.y)).rgb);
    float lE = luma(texture(uScene, uv + vec2(px.x, 0.0)).rgb);
    float lW = luma(texture(uScene, uv + vec2(-px.x, 0.0)).rgb);
    float range = max(max(max(lN, lS), max(lE, lW)), lM) - min(min(min(lN, lS), min(lE, lW)), lM);
    if (range < max(0.0312, 0.125 * lM)) return cM;
    vec2 dir = vec2(-((lN + lS) - 2.0 * lM), (lE + lW) - 2.0 * lM);
    dir = normalize(dir + vec2(1e-5)) * px;
    vec3 a = 0.5 * (texture(uScene, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(uScene, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    return mix(cM, a, 0.75);
}
void main() {
    vec2 uv = vUv;
    float t = uA.x;
    // chromatic aberration: radial RGB split
    vec2 off = (uv - 0.5) * uA.w * 0.0035;
    vec3 c;
    if (uA.w > 0.0) {
        c.r = sceneAt(uv + off).r;
        c.g = sceneAt(uv).g;
        c.b = sceneAt(uv - off).b;
    } else {
        c = sceneAt(uv);
    }
    c += texture(uBloom, uv).rgb * uB.x;
    if (uB.z > 0.5) {                      // cinematic: filmic S-curve, cool shadows, warm highs
        c = c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14);
        float l = luma(c);
        c = mix(c * vec3(0.92, 0.98, 1.08), c * vec3(1.06, 1.0, 0.9), smoothstep(0.2, 0.8, l));
    }
    if (uB.y > 0.0) {                      // sepia grade (Good old days)
        float l = luma(c);
        c = mix(c, vec3(l * 1.07, l * 0.86, l * 0.62), uB.y);
    }
    vec2 v = uv - 0.5;                     // vignette
    c *= mix(1.0, smoothstep(0.85, 0.2, length(v * vec2(1.0, uRes.y * uRes.z))), uA.z);
    float n = hash(uv * uRes.xy + vec2(fract(t * 7.13) * 91.0, fract(t * 3.7) * 47.0)) - 0.5;
    c += n * uA.y * (0.35 + 0.65 * (1.0 - luma(c)));   // film grain, stronger in shadows
    fragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

}  // namespace gd00::shaders
