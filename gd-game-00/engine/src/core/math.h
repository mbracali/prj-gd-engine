// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// Small maths for gd00: 2D points, colours and a column-major 4x4 matrix
// (GL convention: m[col * 4 + row], clip space y up). UI coordinates are the
// canvas: x right, y DOWN, in canvas units (see render/gfx.h).
#include <algorithm>
#include <cmath>

namespace gd00 {

constexpr float kPi = 3.14159265358979f;

struct Vec2 {
    float x = 0, y = 0;
};

struct Color {
    float r = 1, g = 1, b = 1, a = 1;
    constexpr Color() = default;
    constexpr Color(float r_, float g_, float b_, float a_ = 1) : r(r_), g(g_), b(b_), a(a_) {}
    constexpr Color alpha(float k) const { return {r, g, b, a * k}; }
    static constexpr Color hex(unsigned rgb, float a = 1) {
        return {((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, a};
    }
};

inline float clampf(float v, float lo, float hi) { return std::min(hi, std::max(lo, v)); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline Color lerp(const Color& a, const Color& b, float t) {
    return {lerpf(a.r, b.r, t), lerpf(a.g, b.g, t), lerpf(a.b, b.b, t), lerpf(a.a, b.a, t)};
}
// Frame-rate independent exponential approach: move `cur` toward `target`
// with a half-life of `halfLife` seconds.
inline float approach(float cur, float target, float dt, float halfLife) {
    if (halfLife <= 0) return target;
    return target + (cur - target) * std::exp2(-dt / halfLife);
}
inline float easeOutCubic(float t) { t = clampf(t, 0, 1); return 1 - (1 - t) * (1 - t) * (1 - t); }
inline float easeInOutCubic(float t) {
    t = clampf(t, 0, 1);
    return t < 0.5f ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3.f) / 2;
}

struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    static Mat4 identity() { return {}; }
    static Mat4 translate(float x, float y, float z) {
        Mat4 r;
        r.m[12] = x, r.m[13] = y, r.m[14] = z;
        return r;
    }
    static Mat4 scale(float x, float y, float z) {
        Mat4 r;
        r.m[0] = x, r.m[5] = y, r.m[10] = z;
        return r;
    }
    static Mat4 rotateY(float a) {
        Mat4 r;
        float c = std::cos(a), s = std::sin(a);
        r.m[0] = c, r.m[2] = -s, r.m[8] = s, r.m[10] = c;
        return r;
    }
    static Mat4 rotateX(float a) {
        Mat4 r;
        float c = std::cos(a), s = std::sin(a);
        r.m[5] = c, r.m[6] = s, r.m[9] = -s, r.m[10] = c;
        return r;
    }
    static Mat4 rotateZ(float a) {
        Mat4 r;
        float c = std::cos(a), s = std::sin(a);
        r.m[0] = c, r.m[1] = s, r.m[4] = -s, r.m[5] = c;
        return r;
    }
    // Canvas (x right, y down, 0..w x 0..h) to clip space.
    static Mat4 ortho(float w, float h) {
        Mat4 r;
        r.m[0] = 2 / w, r.m[5] = -2 / h, r.m[10] = -0.001f;
        r.m[12] = -1, r.m[13] = 1;
        return r;
    }
    Mat4 operator*(const Mat4& b) const {
        Mat4 r;
        for (int c = 0; c < 4; ++c)
            for (int rr = 0; rr < 4; ++rr) {
                float s = 0;
                for (int k = 0; k < 4; ++k) s += m[k * 4 + rr] * b.m[c * 4 + k];
                r.m[c * 4 + rr] = s;
            }
        return r;
    }
    // (x, y, z, 1) transformed, before the divide.
    void apply(float x, float y, float z, float out[4]) const {
        for (int r = 0; r < 4; ++r) out[r] = m[r] * x + m[4 + r] * y + m[8 + r] * z + m[12 + r];
    }
};

// A canvas-space transform that tilts what is drawn around (pivotX, pivotY)
// in 3D and puts it back in perspective, still in canvas units: draw with
// Gfx::setTransform(canvasProjection * tilt(...)) where tilt maps canvas
// points to canvas points (with depth). `focal` is the camera distance in
// canvas units (smaller = stronger perspective).
inline Mat4 tiltTransform(float pivotX, float pivotY, float yawRad, float pitchRad, float focal = 1800.f) {
    // Pivot to the origin, rotate, perspective (w = 1 + z / focal), then the
    // pivot back. translate * persp gives x' = x + pivot * w, so after the
    // divide the pivot is added unscaled: the pivot itself stays in place.
    Mat4 toOrigin = Mat4::translate(-pivotX, -pivotY, 0);
    Mat4 rot = Mat4::rotateY(yawRad) * Mat4::rotateX(pitchRad);
    Mat4 persp;
    persp.m[11] = 1.f / focal;
    return Mat4::translate(pivotX, pivotY, 0) * persp * rot * toOrigin;
}

// Projects a canvas point through a canvas-space transform (tiltTransform)
// to the canvas point where it is drawn (for mouse hit-testing).
inline Vec2 projectPoint(const Mat4& t, float x, float y) {
    float o[4];
    t.apply(x, y, 0, o);
    float w = std::fabs(o[3]) < 1e-6f ? 1e-6f : o[3];
    return {o[0] / w, o[1] / w};
}

// True when canvas point p lies inside the convex quad a-b-c-d (any winding).
inline bool pointInQuad(Vec2 p, Vec2 a, Vec2 b, Vec2 c, Vec2 d) {
    auto side = [](Vec2 s, Vec2 e, Vec2 q) { return (e.x - s.x) * (q.y - s.y) - (e.y - s.y) * (q.x - s.x); };
    float s1 = side(a, b, p), s2 = side(b, c, p), s3 = side(c, d, p), s4 = side(d, a, p);
    bool neg = s1 < 0 || s2 < 0 || s3 < 0 || s4 < 0;
    bool pos = s1 > 0 || s2 > 0 || s3 > 0 || s4 > 0;
    return !(neg && pos);
}

}  // namespace gd00
