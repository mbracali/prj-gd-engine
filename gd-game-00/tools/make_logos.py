#!/usr/bin/env python3
"""The Jam! (gd-game-00) logo concepts: gritty chrome / brushed metal, slanted plates,
red-orange accents. Fonts (SIL OFL, from github.com/google/fonts): Anton, Black Ops One,
Bebas Neue, Russo One, installed in ~/.fonts. Usage: make_logos.py <out_dir>  -> gd00_logo.png + gd00_logo_base.png (tint) + gd00_logo_overlay.png
       make_logos.py <out_dir> [all | name,name,... | ember_fills | the_styles]  -> concept PNGs + preview"""
import math, os, sys
import numpy as np
import cairocffi as cairo

W, H = 1600, 640
RNG = np.random.default_rng(14)
SKEW = -0.16  # forward lean

def lin(x0, y0, x1, y1, stops):
    g = cairo.LinearGradient(x0, y0, x1, y1)
    for o, c in stops: g.add_color_stop_rgba(o, *(c if len(c) == 4 else (*c, 1)))
    return g

CHROME = [(0, (1, 1, 1)), (0.38, (0.80, 0.82, 0.86)), (0.48, (0.42, 0.44, 0.48)), (0.52, (0.20, 0.21, 0.24)),
          (0.70, (0.62, 0.64, 0.68)), (1, (0.95, 0.96, 0.98))]
EMBER = [(0, (1, 0.86, 0.55)), (0.45, (1, 0.45, 0.10)), (0.55, (0.78, 0.12, 0.05)), (1, (1, 0.40, 0.12))]
RED = (0.85, 0.16, 0.08)

def brushed(w, h, lo, hi):  # horizontal brushed-metal streaks as a cairo surface
    n = RNG.normal(0, 1, (h, w // 8 + 1)).astype(np.float32)
    n = np.repeat(n, 8, 1)[:, :w]
    k = np.ones(31, np.float32) / 31  # smear along x
    n = np.apply_along_axis(lambda r: np.convolve(r, k, "same"), 1, n)
    n = (n - n.min()) / (n.max() - n.min())
    v = lo + (hi - lo) * n
    v = np.clip(v + np.linspace(0.12, -0.12, h)[:, None], 0, 1)
    px = (v * 255).astype(np.uint8)
    bgra = np.dstack([px, px, px, np.full_like(px, 255)])
    return cairo.ImageSurface.create_for_data(bytearray(bgra.tobytes()), cairo.FORMAT_ARGB32, w, h)

def text_path(cr, txt, font, size, x, y, bold=False, track=0.0):
    cr.select_font_face(font, cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_BOLD if bold else cairo.FONT_WEIGHT_NORMAL)
    cr.set_font_size(size)
    for ch in txt:
        cr.move_to(x, y); cr.text_path(ch)
        x += cr.text_extents(ch)[4] + track
    return x

def measure(cr, txt, font, size, track=0.0):
    cr.select_font_face(font); cr.set_font_size(size)
    return sum(cr.text_extents(c)[4] + track for c in txt) - track

def skewed(cr, cx, cy):
    cr.translate(cx, cy); cr.transform(cairo.Matrix(1, 0, SKEW, 1, 0, 0)); cr.translate(-cx, -cy)

def drop_shadow(cr, path_fn, off=10, a=0.55):
    for i in range(6):
        cr.save(); cr.translate(off * 0.4, off); path_fn()
        cr.set_source_rgba(0, 0, 0, a / 6); cr.set_line_width(4 + i * 5); cr.stroke_preserve(); cr.fill(); cr.restore()

def chrome_text(cr, path_fn, y0, y1, fill=CHROME, edge=(0.08, 0.08, 0.10), edge_w=10, inner=True):
    path_fn(); cr.set_source_rgb(*edge); cr.set_line_width(edge_w); cr.set_line_join(cairo.LINE_JOIN_ROUND); cr.stroke()
    path_fn(); cr.set_source(lin(0, y0, 0, y1, [(0, (0.95, 0.95, 0.97)), (1, (0.35, 0.36, 0.40))])); cr.set_line_width(edge_w * 0.45); cr.stroke()
    path_fn(); cr.set_source(lin(0, y0, 0, y1, fill)); cr.fill()
    if inner:  # top bevel highlight
        cr.save(); path_fn(); cr.clip()
        path_fn(); cr.translate(0, 0); cr.set_source(lin(0, y0, 0, y0 + (y1 - y0) * 0.3, [(0, (1, 1, 1, 0.7)), (1, (1, 1, 1, 0))]))
        cr.set_line_width(6); cr.stroke(); cr.restore()

def grit(surf, amount=0.35, seed=3):  # erode alpha with scratches and specks
    a = np.frombuffer(surf.get_data(), np.uint8).reshape(H, W, 4).copy()
    r = np.random.default_rng(seed)
    m = np.ones((H, W), np.float32)
    sp = r.random((H, W)) < 0.004 * amount
    m[sp] = 0.15
    for _ in range(int(160 * amount)):  # thin scratches
        x, y, L, ang = r.uniform(0, W), r.uniform(0, H), r.uniform(20, 120), r.uniform(-0.4, 0.4)
        for t in np.linspace(0, L, int(L)):
            xi, yi = int(x + t * math.cos(ang)), int(y + t * math.sin(ang))
            if 0 <= xi < W and 0 <= yi < H: m[yi, xi] = 0.35
    a = (a.astype(np.float32) * m[..., None]).astype(np.uint8)
    return cairo.ImageSurface.create_for_data(bytearray(a.tobytes()), cairo.FORMAT_ARGB32, W, H)

def plate(cr, x, y, w, h, slant, fill, edge_rgb=(0.85, 0.86, 0.9)):
    pts = [(x + slant, y), (x + w, y), (x + w - slant, y + h), (x, y + h)]
    def p():
        cr.move_to(*pts[0]); [cr.line_to(*q) for q in pts[1:]]; cr.close_path()
    for i in range(5):
        cr.save(); cr.translate(6, 10); p(); cr.set_source_rgba(0, 0, 0, 0.12); cr.set_line_width(i * 6); cr.stroke_preserve(); cr.fill(); cr.restore()
    p(); cr.set_source(fill) if not isinstance(fill, tuple) else cr.set_source_rgb(*fill); cr.fill()
    p(); cr.set_source(lin(0, y, 0, y + h, [(0, (*edge_rgb, 1)), (0.5, (0.3, 0.3, 0.34, 1)), (1, (*edge_rgb, 0.8))])); cr.set_line_width(4); cr.stroke()
    return p

# ---------------- concepts ----------------
def logo_chrome(cr):  # 1: big chrome JAM!, THE on a red tag, red slash plate behind
    cx, base = W / 2, 470
    cr.save(); skewed(cr, cx, base)
    plate(cr, 210, 380, 1180, 70, 40, lin(0, 380, 0, 450, [(0, (0.95, 0.25, 0.10)), (1, (0.55, 0.06, 0.03))]))
    wj = measure(cr, "JAM!", "Anton", 360, 6)
    x0 = cx - wj / 2 + 40
    p = lambda: text_path(cr, "JAM!", "Anton", 360, x0, base, track=6)
    drop_shadow(cr, p); chrome_text(cr, p, base - 300, base, edge_w=12)
    tp = plate(cr, x0 - 70, 95, 250, 78, 22, (0.10, 0.10, 0.12))
    q = lambda: text_path(cr, "THE", "Black Ops One", 64, x0 - 30, 158, track=6)
    q(); cr.set_source(lin(0, 100, 0, 160, CHROME)); cr.fill()
    cr.restore()

def logo_plate(cr):  # 2: brushed steel plate, white stencil type, red stripe
    cr.save(); skewed(cr, W / 2, 320)
    steel = cairo.SurfacePattern(brushed(W, H, 0.18, 0.42))
    plate(cr, 170, 150, 1260, 330, 90, steel)
    plate(cr, 230, 452, 700, 26, 10, (*RED,), edge_rgb=(1, 0.6, 0.5))
    tw = measure(cr, "THE JAM!", "Black Ops One", 200, 4)
    x0 = W / 2 - tw / 2 + 10
    p = lambda: text_path(cr, "THE JAM!", "Black Ops One", 200, x0, 390, track=4)
    drop_shadow(cr, p, 8, 0.7)
    chrome_text(cr, p, 220, 390, fill=[(0, (1, 1, 1)), (0.5, (0.90, 0.91, 0.93)), (1, (0.70, 0.72, 0.76))], edge_w=8)
    cr.restore()

SOFT = [(0, (1, 0.80, 0.45)), (0.5, (1, 0.55, 0.15)), (1, (0.95, 0.35, 0.08))]
EMBER_FILLS = {  # readability variations (name: stops, edge rgb, edge width, inner white line, THE above JAM)
    "ember":  (EMBER, (0.12, 0.04, 0.02), 14, False, False),
    "soft":   (SOFT, (0.12, 0.04, 0.02), 14, False, False),
    "flat":   ([(0, (1, 0.62, 0.20)), (0.45, (1, 0.50, 0.12)), (1, (0.92, 0.38, 0.08))], (0.10, 0.03, 0.01), 16, False, False),
    "bright": ([(0, (1, 0.92, 0.55)), (0.6, (1, 0.62, 0.15)), (1, (1, 0.45, 0.10))], (0.10, 0.03, 0.01), 18, True, False),
    "clear":  (SOFT, (0.10, 0.03, 0.01), 16, False, True),
}
EMBER_FILL = "ember"
THE_STYLE = "chrome"  # how "THE" is drawn in logo_ember: see draw_the()
THE_STYLES = ["chrome", "white", "light_chrome", "red", "tag", "white_glow"]

def draw_the(cr, t, ty, style, x, w):
    dark = (0.05, 0.05, 0.06)
    if style == "tag":  # white on a dark slanted tag
        plate(cr, x - 22, ty - 100, w + 52, 116, 24, (0.10, 0.10, 0.12))
        t(); cr.set_source_rgb(1, 1, 1); cr.fill(); return
    if style == "white_glow":
        for i in range(8, 0, -1): t(); cr.set_source_rgba(1, 0.4, 0.06, 0.04); cr.set_line_width(i * 5); cr.stroke()
    t(); cr.set_source_rgb(*dark); cr.set_line_width(12 if style != "chrome" else 8); cr.stroke()
    if style == "chrome": t(); cr.set_source(lin(0, ty - 85, 0, ty, CHROME)); cr.fill()
    elif style == "light_chrome":
        t(); cr.set_source(lin(0, ty - 85, 0, ty, [(0, (1, 1, 1)), (0.5, (0.88, 0.89, 0.92)), (1, (0.72, 0.74, 0.78))])); cr.fill()
    elif style == "red": t(); cr.set_source_rgb(0.92, 0.20, 0.10); cr.fill()
    else: t(); cr.set_source_rgb(1, 1, 1); cr.fill()

def logo_ember(cr):  # 3: hot ember fill with dark rim and glow (fill set by EMBER_FILL)
    stops, edge, ew, inner_line, the_above = EMBER_FILLS[EMBER_FILL]
    cx, base = W / 2, 455
    cr.save(); skewed(cr, cx, base)
    wt = measure(cr, "THE", "Bebas Neue", 120, 10); wj = measure(cr, "JAM!", "Anton", 330, 4)
    x0 = cx - (wt + 30 + wj) / 2
    if the_above: x0 = cx - wj / 2
    t = lambda: text_path(cr, "THE", "Bebas Neue", 120, x0 + (20 if the_above else 0), base - (268 if the_above else 200), track=10)
    j = lambda: text_path(cr, "JAM!", "Anton", 330, x0 + (0 if the_above else wt * 0.15), base, track=4)
    for i in range(10, 0, -1):  # glow
        j(); cr.set_source_rgba(1, 0.35, 0.05, 0.018); cr.set_line_width(i * 9); cr.stroke()
    drop_shadow(cr, j)
    chrome_text(cr, j, base - 280, base, fill=stops, edge=edge, edge_w=ew)
    if inner_line:  # thin white keyline just inside the letters
        cr.save(); j(); cr.clip(); j(); cr.set_source_rgba(1, 1, 1, 0.85); cr.set_line_width(5); cr.stroke(); cr.restore()
    ty = base - (268 if the_above else 200)
    draw_the(cr, t, ty, THE_STYLE, x0 + (20 if the_above else 0), wt)
    cr.restore()

def bang_path(cr, bx, top, bot, w=70):  # "!" = tapered stem + guitar-pick dot; bot = baseline
    h = bot - top; st = top + h * 0.62
    cr.move_to(bx, top); cr.line_to(bx + w, top); cr.line_to(bx + w * 0.83, st); cr.line_to(bx + w * 0.17, st); cr.close_path()
    pt, pc = bot - h * 0.27, bx + w / 2
    cr.move_to(pc, bot); cr.curve_to(pc - w * 0.64, bot - h * 0.1, pc - w * 0.6, pt, pc, pt)
    cr.curve_to(pc + w * 0.6, pt, pc + w * 0.64, bot - h * 0.1, pc, bot); cr.close_path()

def pick_path(cr, cx, cy, s):  # guitar pick outline, point down
    cr.move_to(cx, cy + s * 0.62)
    cr.curve_to(cx - s * 0.95, cy + s * 0.05, cx - s * 0.75, cy - s * 0.55, cx, cy - s * 0.55)
    cr.curve_to(cx + s * 0.75, cy - s * 0.55, cx + s * 0.95, cy + s * 0.05, cx, cy + s * 0.62); cr.close_path()

def logo_stamp(cr):  # 4: stacked, worn chrome; "!" stem plus a pick as its dot
    cx = W / 2
    cr.save(); skewed(cr, cx, 420)
    p = lambda: text_path(cr, "THE", "Russo One", 110, cx - 330, 175, track=18)
    p(); cr.set_source_rgb(*RED); cr.fill()
    rr = lambda: text_path(cr, "JAM", "Anton", 330, cx - 360, 500, track=8)
    wj = measure(cr, "JAM", "Anton", 330, 8)
    bx = cx - 360 + wj + 30
    def bang():  # stem + pick-shaped dot
        cr.move_to(bx, 205); cr.line_to(bx + 70, 205); cr.line_to(bx + 58, 395); cr.line_to(bx + 12, 395); cr.close_path()
        cr.move_to(bx + 35, 500); cr.curve_to(bx - 10, 470, bx - 6, 418, bx + 35, 418); cr.curve_to(bx + 76, 418, bx + 80, 470, bx + 35, 500); cr.close_path()
    allp = lambda: (rr(), bang())
    drop_shadow(cr, allp); chrome_text(cr, allp, 200, 500, edge_w=12)
    bang(); cr.set_source(lin(0, 205, 0, 500, EMBER)); cr.fill()
    cr.restore()

def logo_ember_stamp(cr):  # 5: stamp layout, ember JAM, chrome pick-bang
    cx = W / 2
    cr.save(); skewed(cr, cx, 420)
    t = lambda: text_path(cr, "THE", "Russo One", 110, cx - 330, 175, track=18)
    t(); cr.set_source_rgb(0.06, 0.06, 0.07); cr.set_line_width(10); cr.stroke(); t(); cr.set_source(lin(0, 90, 0, 175, CHROME)); cr.fill()
    j = lambda: text_path(cr, "JAM", "Anton", 330, cx - 360, 500, track=8)
    bx = cx - 360 + measure(cr, "JAM", "Anton", 330, 8) + 30
    b = lambda: bang_path(cr, bx, 205, 500)
    for i in range(10, 0, -1): j(); cr.set_source_rgba(1, 0.35, 0.05, 0.016); cr.set_line_width(i * 9); cr.stroke()
    drop_shadow(cr, lambda: (j(), b()))
    chrome_text(cr, j, 220, 500, fill=EMBER, edge=(0.12, 0.04, 0.02), edge_w=14)
    chrome_text(cr, b, 205, 500, edge_w=12)
    cr.restore()

def logo_pick_badge(cr):  # 6: the whole logo inside a dark-steel guitar pick
    cx, cy, ps = W / 2, 318, 360
    cr.save()
    for i in range(6): cr.save(); cr.translate(8, 14); pick_path(cr, cx, cy, ps + i * 4); cr.set_source_rgba(0, 0, 0, 0.08); cr.fill(); cr.restore()
    pick_path(cr, cx, cy, ps); cr.set_source(cairo.SurfacePattern(brushed(W, H, 0.10, 0.30))); cr.fill()
    pick_path(cr, cx, cy, ps); cr.set_source(lin(0, cy - ps * 0.55, 0, cy + ps * 0.62, CHROME)); cr.set_line_width(12); cr.stroke()
    pick_path(cr, cx, cy, ps - 24); cr.set_source_rgba(*RED, 0.9); cr.set_line_width(4); cr.stroke()
    skewed(cr, cx, 380)
    wt = measure(cr, "THE", "Bebas Neue", 80, 14)
    t = lambda: text_path(cr, "THE", "Bebas Neue", 80, cx - wt / 2, 245, track=14)
    t(); cr.set_source_rgb(0.05, 0.05, 0.06); cr.set_line_width(8); cr.stroke(); t(); cr.set_source(lin(0, 190, 0, 245, CHROME)); cr.fill()
    wj = measure(cr, "JAM!", "Anton", 190, 4)
    j = lambda: text_path(cr, "JAM!", "Anton", 190, cx - wj / 2, 425, track=4)
    drop_shadow(cr, j, 8)
    chrome_text(cr, j, 280, 425, fill=EMBER, edge=(0.12, 0.04, 0.02), edge_w=12)
    cr.restore()

def logo_amp(cr):  # 7: chrome JAM, ember pick-bang, glowing amp-light bar under it
    cx = W / 2
    cr.save(); skewed(cr, cx, 470)
    wj = measure(cr, "JAM", "Anton", 330, 8); x0 = cx - (wj + 100) / 2
    for i in range(14, 0, -1):  # amp light
        cr.rectangle(x0 - 40 - i * 4, 492 - i * 2, wj + 180 + i * 8, 10 + i * 4); cr.set_source_rgba(1, 0.4, 0.06, 0.02); cr.fill()
    cr.rectangle(x0 - 40, 492, wj + 180, 10); cr.set_source(lin(0, 492, 0, 502, [(0, (1, 0.85, 0.5)), (1, (1, 0.35, 0.05))])); cr.fill()
    t = lambda: text_path(cr, "THE", "Black Ops One", 80, x0 + 6, 150, track=8)
    t(); cr.set_source_rgb(*RED); cr.fill()
    j = lambda: text_path(cr, "JAM", "Anton", 330, x0, 470, track=8)
    b = lambda: bang_path(cr, x0 + wj + 30, 175, 470)
    drop_shadow(cr, lambda: (j(), b()))
    chrome_text(cr, j, 190, 470, edge_w=12)
    chrome_text(cr, b, 175, 470, fill=EMBER, edge=(0.12, 0.04, 0.02), edge_w=12)
    cr.restore()

def logo_scorched(cr):  # 8: worn ember with charred edges, chrome THE tag on a slash
    cx, base = W / 2, 480
    cr.save(); skewed(cr, cx, base)
    wj = measure(cr, "JAM", "Anton", 340, 6); x0 = cx - (wj + 110) / 2
    plate(cr, x0 - 30, 80, 260, 74, 24, lin(0, 80, 0, 154, [(0, (0.95, 0.25, 0.10)), (1, (0.55, 0.06, 0.03))]))
    t = lambda: text_path(cr, "THE", "Black Ops One", 60, x0 + 22, 138, track=8)
    t(); cr.set_source(lin(0, 90, 0, 140, CHROME)); cr.fill()
    j = lambda: text_path(cr, "JAM", "Anton", 340, x0, base, track=6)
    b = lambda: bang_path(cr, x0 + wj + 32, 178, base)
    drop_shadow(cr, lambda: (j(), b()))
    scorch = [(0, (1, 0.80, 0.35)), (0.35, (1, 0.48, 0.10)), (0.7, (0.75, 0.14, 0.04)), (1, (0.30, 0.05, 0.02))]
    chrome_text(cr, j, 180, base, fill=scorch, edge=(0.06, 0.02, 0.01), edge_w=16, inner=False)
    chrome_text(cr, b, 178, base, fill=scorch, edge=(0.06, 0.02, 0.01), edge_w=16, inner=False)
    cr.restore()

# ---------------- final logo (chosen 12-16: ember JAM!, light-chrome THE) ----------------
LOGO_GREY = [(0, (1.0, 1.0, 1.0)), (0.45, (0.78, 0.78, 0.78)), (0.55, (0.52, 0.52, 0.52)), (1, (0.88, 0.88, 0.88))]

def logo_layers():
    """Tintable logo: base (greyscale JAM! fill + glow, multiplied by the tint) and
    overlay (shadow, outlines, highlight, THE; drawn untinted on top)."""
    sb = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); b = cairo.Context(sb)
    so = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); o = cairo.Context(so)
    for c in (b, o): c.set_line_join(cairo.LINE_JOIN_ROUND)
    cx, base = W / 2, 455
    wt = measure(b, "THE", "Bebas Neue", 120, 10); wj = measure(b, "JAM!", "Anton", 330, 4)
    x0 = cx - (wt + 30 + wj) / 2
    for c in (b, o): c.save(); skewed(c, cx, base)
    jb = lambda: text_path(b, "JAM!", "Anton", 330, x0 + wt * 0.15, base, track=4)
    jo = lambda: text_path(o, "JAM!", "Anton", 330, x0 + wt * 0.15, base, track=4)
    t = lambda: text_path(o, "THE", "Bebas Neue", 120, x0, base - 200, track=10)
    for i in range(10, 0, -1):  # glow (tinted)
        jb(); b.set_source_rgba(1, 1, 1, 0.018); b.set_line_width(i * 9); b.stroke()
    jb(); b.set_source(lin(0, base - 280, 0, base, LOGO_GREY)); b.fill()  # letter fill (tinted)
    drop_shadow(o, jo)
    o.save(); o.set_operator(cairo.OPERATOR_CLEAR); jo(); o.fill(); o.restore()  # no shadow over the letters
    jo(); o.set_source_rgb(0.12, 0.04, 0.02); o.set_line_width(14); o.stroke()
    jo(); o.set_source(lin(0, base - 280, 0, base, [(0, (0.95, 0.95, 0.97)), (1, (0.35, 0.36, 0.40))])); o.set_line_width(6.3); o.stroke()
    o.save(); jo(); o.clip(); jo(); o.set_source(lin(0, base - 280, 0, base - 196, [(0, (1, 1, 1, 0.7)), (1, (1, 1, 1, 0))])); o.set_line_width(6); o.stroke(); o.restore()
    draw_the(o, t, base - 200, "light_chrome", x0, wt)
    for c in (b, o): c.restore()
    return sb, so

LOGO_TINT = (1.0, 0.45, 0.10)  # default orange

def final(out):
    global EMBER_FILL, THE_STYLE
    EMBER_FILL, THE_STYLE = "ember", "light_chrome"
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); c = cairo.Context(s); c.set_line_join(cairo.LINE_JOIN_ROUND)
    logo_ember(c); s.write_to_png(os.path.join(out, "gd00_logo.png"))
    sb, so = logo_layers()
    sb.write_to_png(os.path.join(out, "gd00_logo_base.png")); so.write_to_png(os.path.join(out, "gd00_logo_overlay.png"))

CONCEPTS = {"chrome": (logo_chrome, 0.0), "plate": (logo_plate, 0.25), "ember": (logo_ember, 0.0), "stamp": (logo_stamp, 0.45),
            "ember_stamp": (logo_ember_stamp, 0.2), "pick_badge": (logo_pick_badge, 0.15),
            "amp": (logo_amp, 0.0), "scorched": (logo_scorched, 0.55)}

def main(out, names=None):
    global EMBER_FILL, THE_STYLE
    os.makedirs(out, exist_ok=True)
    if names is None: final(out); return
    shots = []
    if names == "ember_fills":  # one PNG per ember fill variation
        jobs = [(f"ember_{k}", "ember", k, "chrome") for k in EMBER_FILLS]
    elif names == "the_styles":  # one PNG per "THE" treatment, original ember fill
        jobs = [(f"ember_the_{k}", "ember", "ember", k) for k in THE_STYLES]
    else:
        jobs = [(n, n, "ember", "chrome") for n in (CONCEPTS if names == "all" else names.split(","))]
    for name, concept, fill, the in jobs:
        EMBER_FILL, THE_STYLE = fill, the
        fn, g = CONCEPTS[concept]
        s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); c = cairo.Context(s)
        c.set_line_join(cairo.LINE_JOIN_ROUND); fn(c)  # round joins: no miter spikes in glows/shadows
        if g: s = grit(s, g)
        s.write_to_png(os.path.join(out, f"gd00_logo_{name}.png")); shots.append(s)
    # preview: 2x2 at half size on a smoky dark backdrop
    rows = (len(shots) + 1) // 2
    sheet = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, rows * H // 2)
    cr = cairo.Context(sheet)
    g = cairo.RadialGradient(W / 2, rows * H / 4, 50, W / 2, rows * H / 4, W * 0.7)
    g.add_color_stop_rgb(0, 0.20, 0.14, 0.12); g.add_color_stop_rgb(1, 0.03, 0.03, 0.04); cr.set_source(g); cr.paint()
    for i, s in enumerate(shots):
        cr.save(); cr.translate((i % 2) * W / 2, (i // 2) * H / 2); cr.scale(0.5, 0.5)
        cr.set_source_surface(s, 0, 0); cr.paint(); cr.restore()
    sheet.write_to_png(os.path.join(out, "gd00_logos_preview.png"))

if __name__ == "__main__":
    main(*sys.argv[1:3])
