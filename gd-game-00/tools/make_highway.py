#!/usr/bin/env python3
"""Guitar Dream highway concepts (gd-game-00): fully transparent highways.
Writes, per style, a flat tileable texture (5 lanes x 256 px, one measure = 4 beats)
and a perspective mock-up over a sample venue with gems on it.
Usage: make_highway.py <out_dir>             -> gd00_highway.png (the chosen style)
       make_highway.py <out_dir> <gems_dir>  -> every style + mock-ups (gems_dir: make_gems.py <dir> all)"""
import math, os, sys
import numpy as np
import cv2
import cairocffi as cairo

LANES, LW = 5, 256
TW, TH = LANES * LW, 1024           # one measure
LANE_RGB = [(0.20, 0.72, 0.34), (0.86, 0.20, 0.20), (0.95, 0.78, 0.22), (0.22, 0.48, 0.92), (0.95, 0.50, 0.16)]

def vline(cr, x, rgba, w):
    cr.move_to(x, 0); cr.line_to(x, TH); cr.set_source_rgba(*rgba); cr.set_line_width(w); cr.stroke()

def hline(cr, y, rgba, w, x0=0, x1=TW):
    cr.move_to(x0, y); cr.line_to(x1, y); cr.set_source_rgba(*rgba); cr.set_line_width(w); cr.stroke()

def glow_rail(cr, x, a=1.0):
    for k, (w, al) in enumerate(((22, 0.05), (14, 0.08), (8, 0.15), (3, 0.9))):
        vline(cr, x, (1, 1, 1, al * a), w)

def beats(cr, measure_a, beat_a, w=3):
    hline(cr, 1, (1, 1, 1, measure_a), w + 1)
    for b in (1, 2, 3): hline(cr, b * TH / 4, (1, 1, 1, beat_a), w)

def style_rails(cr):    # only light: two glowing rails, faint dividers, beat lines
    for i in range(1, LANES): vline(cr, i * LW, (1, 1, 1, 0.10), 2)
    beats(cr, 0.45, 0.18)
    glow_rail(cr, 4); glow_rail(cr, TW - 4)

def style_glass(cr):    # smoked glass sheet: very light tint, bright frame
    cr.rectangle(0, 0, TW, TH); cr.set_source_rgba(0.04, 0.05, 0.08, 0.28); cr.fill()
    for i in range(1, LANES): vline(cr, i * LW, (1, 1, 1, 0.16), 2)
    beats(cr, 0.40, 0.15)
    for x in (3, TW - 3): vline(cr, x, (0.85, 0.88, 0.95, 0.8), 4)

def style_lanes(cr):    # lane-coloured light strips (tintable per lane), no sheet
    for i, c in enumerate(LANE_RGB):
        x = i * LW
        g = cairo.LinearGradient(x, 0, x + LW, 0)
        for o, a in ((0, 0.0), (0.5, 0.10), (1, 0.0)): g.add_color_stop_rgba(o, *c, a)
        cr.rectangle(x, 0, LW, TH); cr.set_source(g); cr.fill()
        vline(cr, x + LW / 2, (*c, 0.35), 2)
    beats(cr, 0.30, 0.10, 2)
    for x in (3, TW - 3): vline(cr, x, (1, 1, 1, 0.55), 3)

def style_ticks(cr):    # minimal: rails as ticks, beat crosses at each divider
    for b in range(4):
        y, big = b * TH / 4, b == 0
        for i in range(LANES + 1):
            x = i * LW; s = 28 if big else 16
            hline(cr, y + 1, (1, 1, 1, 0.75 if big else 0.4), 3, x - s, x + s)
            cr.move_to(x, y - s); cr.line_to(x, y + s); cr.stroke()
    for x in (3, TW - 3):
        for k in range(16): hline(cr, 0, (0, 0, 0, 0), 0); cr.rectangle(x - 2, k * TH / 16, 4, TH / 32); cr.set_source_rgba(1, 1, 1, 0.5); cr.fill()

STYLES = {"rails": style_rails, "glass": style_glass, "lanes": style_lanes, "ticks": style_ticks}

def texture(style):
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, TW, TH)
    STYLES[style](cairo.Context(s)); return s

def premul(s):  # cairo surface -> premultiplied float RGBA (RGB order)
    a = np.frombuffer(s.get_data(), np.uint8).reshape(s.get_height(), s.get_width(), 4).astype(np.float32) / 255
    return a[..., [2, 1, 0, 3]].copy()

def load_png(p):  # straight RGBA -> premultiplied float
    im = cv2.imread(p, cv2.IMREAD_UNCHANGED).astype(np.float32) / 255
    im = im[..., [2, 1, 0, 3]]; im[..., :3] *= im[..., 3:4]; return im

def over(dst, src, x, y):  # premultiplied src over dst at integer x, y (clipped)
    h, w = src.shape[:2]; H, W = dst.shape[:2]
    x0, y0, x1, y1 = max(x, 0), max(y, 0), min(x + w, W), min(y + h, H)
    if x0 >= x1 or y0 >= y1: return
    s = src[y0 - y:y1 - y, x0 - x:x1 - x]
    dst[y0:y1, x0:x1] = s + dst[y0:y1, x0:x1] * (1 - s[..., 3:4])

def venue(W, H):  # sample backdrop so transparency is visible
    rng = np.random.default_rng(7)
    yy = np.linspace(0, 1, H)[:, None]
    img = np.zeros((H, W, 3), np.float32)
    img[:] = (0.05 + 0.06 * yy)[..., None] * np.array([0.7, 0.8, 1.2])
    for _ in range(9):  # stage lights
        cx, cy, r = rng.uniform(0, W), rng.uniform(0, H * 0.55), rng.uniform(60, 180)
        col = np.array(rng.choice([[0.9, 0.3, 0.8], [0.2, 0.6, 1.0], [1.0, 0.6, 0.2], [0.3, 1.0, 0.6]]))
        Y, X = np.ogrid[:H, :W]
        img += np.exp(-((X - cx) ** 2 + (Y - cy) ** 2) / (2 * r * r))[..., None] * col * 0.35
    out = np.ones((H, W, 4), np.float32); out[..., :3] = np.clip(img, 0, 1); return out

def mockup(style, gems_dir, path):
    W, H = 1280, 720
    measures = 3
    tex = np.concatenate([premul(texture(style))] * measures, 0)   # far (top) .. near (bottom)
    th = tex.shape[0]
    near_w, far_w, near_y, far_y = 980, 250, H + 40, 150
    src = np.float32([[0, 0], [TW, 0], [TW, th], [0, th]])
    dst = np.float32([[W / 2 - far_w / 2, far_y], [W / 2 + far_w / 2, far_y], [W / 2 + near_w / 2, near_y], [W / 2 - near_w / 2, near_y]])
    M = cv2.getPerspectiveTransform(src, dst)
    warped = cv2.warpPerspective(tex, M, (W, H), flags=cv2.INTER_AREA, borderMode=cv2.BORDER_CONSTANT)
    fade = np.clip((np.arange(H) - far_y) / 160.0, 0, 1)[:, None, None]  # fade into the distance
    warped *= fade
    img = venue(W, H)
    img = warped + img * (1 - warped[..., 3:4])
    def P(x, y):
        v = M @ np.array([x, y, 1.0]); return v[:2] / v[2]
    names = ["green", "red", "yellow", "blue", "orange"]
    chart = [(1, 2.85, "note"), (3, 2.85, "note"), (0, 2.55, "note"), (2, 2.55, "note"), (1, 2.3, "hopo"), (2, 2.05, "hopo"), (3, 1.8, "note"),
             (4, 1.55, "note"), (0, 1.3, "note"), (3, 1.05, "hopo"), (1, 0.8, "note"), (4, 0.55, "note")]
    for lane, m, kind in sorted(chart, key=lambda c: c[1]):  # far first
        y = m * TH
        cx, cy = P(lane * LW + LW / 2, y)
        lx, _ = P(lane * LW, y); rx, _ = P(lane * LW + LW, y)
        sc = (rx - lx) / LW
        g = load_png(os.path.join(gems_dir, f"gd00_{kind}_{names[lane]}.png"))
        gw, gh = max(int(g.shape[1] * sc), 2), max(int(g.shape[0] * sc), 2)
        g = cv2.resize(g, (gw, gh), interpolation=cv2.INTER_AREA) * float(np.clip((cy - far_y) / 160.0, 0, 1))
        over(img, g, int(cx - gw / 2), int(cy - gh * 0.62))
    rgb = np.clip(img[..., :3], 0, 1)
    cv2.imwrite(path, (rgb[..., ::-1] * 255 + 0.5).astype(np.uint8))

HIGHWAY = "glass"  # chosen 12-16

def main(out, gems_dir=None):
    os.makedirs(out, exist_ok=True)
    if gems_dir is None:  # final asset only
        texture(HIGHWAY).write_to_png(os.path.join(out, "gd00_highway.png")); return
    shots = []
    for st in STYLES:
        texture(st).write_to_png(os.path.join(out, f"gd00_highway_{st}.png"))
        p = os.path.join(out, f"gd00_highway_{st}_mockup.png"); mockup(st, gems_dir, p)
        im = cv2.resize(cv2.imread(p), (640, 360), interpolation=cv2.INTER_AREA)
        cv2.putText(im, st, (14, 30), cv2.FONT_HERSHEY_SIMPLEX, 0.8, (255, 255, 255), 2, cv2.LINE_AA)
        shots.append(im)
    cv2.imwrite(os.path.join(out, "gd00_highway_concepts.png"), np.vstack([np.hstack(shots[:2]), np.hstack(shots[2:])]))

if __name__ == "__main__":
    main(*sys.argv[1:3])
