// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
// The scroll of a port list (the Custom songs overlay, W12F-12 / #174): the
// cursor keeps itself in view (the pad and keys), and the mouse wheel and a
// dragged scrollbar move the view on their own, without moving the cursor
// (so scrolling starts no song preview). A cursor moved by a button again
// brings the view back to it. The same file in every game with custom songs.
#pragma once

#include <algorithm>

struct ListScroll {
    static constexpr int kWheelRows = 3;      // rows a wheel step scrolls
    static constexpr float kMinThumb = 30;    // the thumb's least height (menu units)
    static constexpr float kGrabSlack = 6;    // the bar takes the pointer this far either side

    float pos = 0;          // the drawn offset (eases to target)
    float target = 0;       // where the view goes
    bool free = false;      // moved by the wheel / the bar: the cursor does not pull it back
    bool dragging = false;  // the thumb held by the left button
    float grab = 0;         // where on the thumb it was taken

    void reset() { pos = target = 0, free = dragging = false; }
    static float maxOf(float content, float view) { return std::max(0.f, content - view); }
    static float thumbH(float content, float view) { return std::max(kMinThumb, view * view / content); }
    // The thumb's top for the drawn offset.
    float thumbY(float top, float content, float view) const {
        const float m = maxOf(content, view);
        return top + (view - thumbH(content, view)) * (m > 0 ? std::clamp(pos, 0.f, m) / m : 0.f);
    }

    // Each frame: the cursor's row in view unless the view was moved freely,
    // then eased (held under the pointer while dragged).
    void update(int cursor, float rowH, int rows, float view, float dtMs) {
        const float content = float(rows) * rowH;
        if (!free) {
            const float cy = float(cursor) * rowH;
            if (cy < target) target = cy;
            if (cy + rowH > target + view) target = cy + rowH - view;
        }
        target = std::clamp(target, 0.f, maxOf(content, view));
        if (dragging) pos = target;
        else pos += (target - pos) * std::min(1.0f, dtMs / 60.f);
    }
    // A button moved the cursor: the view follows it again.
    void follow() { free = false; }

    // A wheel step (-1 up, +1 down): kWheelRows rows, the cursor stays.
    void wheel(int dir, float rowH, int rows, float view) {
        target = std::clamp(target + float(dir * kWheelRows) * rowH, 0.f, maxOf(float(rows) * rowH, view));
        free = true;
    }

    // A left press at (x, y): on the bar (barX0 .. barX1, top .. top + view) it
    // takes the thumb (on the track, the thumb jumps there, centred), true.
    bool press(float x, float y, float barX0, float barX1, float top, float rowH, int rows, float view) {
        const float content = float(rows) * rowH;
        if (content <= view || x < barX0 - kGrabSlack || x > barX1 + kGrabSlack || y < top || y > top + view) return false;
        const float th = thumbH(content, view), ty = thumbY(top, content, view);
        grab = (y >= ty && y <= ty + th) ? y - ty : th * 0.5f;
        dragging = free = true;
        drag(y, top, rowH, rows, view);
        return true;
    }
    // The pointer moved with the thumb held: the view follows it at once.
    void drag(float y, float top, float rowH, int rows, float view) {
        const float content = float(rows) * rowH, th = thumbH(content, view);
        const float t = view - th > 0 ? (y - grab - top) / (view - th) : 0.f;
        target = pos = std::clamp(t, 0.f, 1.f) * maxOf(content, view);
    }
    void release() { dragging = false; }
};
